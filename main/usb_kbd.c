// USB host: read a wired keyboard in boot protocol (based on ESP-IDF peripherals/usb/host/hid example).

#include "usb_kbd.h"

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_log.h"
#include "esp_err.h"
#include "esp_intr_alloc.h"
#include "usb/usb_host.h"
#include "usb/hid_host.h"

static const char *TAG = "usb_kbd";

typedef enum {
    APP_EVT_HID_DEVICE,  // new HID interface found
    APP_EVT_SET_LEDS,    // LED update from BLE host
    APP_EVT_TOGGLE_NUMLOCK, // Num Lock key pressed on the keyboard
} app_evt_type_t;

typedef struct {
    app_evt_type_t type;
    union {
        struct {
            hid_host_device_handle_t handle;
            hid_host_driver_event_t event;
        } hid;
        uint8_t leds;
    };
} app_evt_t;

static QueueHandle_t s_queue;
static usb_kbd_report_cb_t s_report_cb;
static usb_kbd_attach_cb_t s_attach_cb;
static hid_host_device_handle_t s_kbd_handle; // only touched from app task / hid callbacks
// Keyboard LEDs = LEDs from the BLE host (Caps Lock etc., Num Lock bit masked by main.c)
// + Num Lock kept locally here, because iPad does not manage Num Lock.
#define KEY_NUM_LOCK 0x53   // HID usage: Keypad Num Lock
#define LED_NUM_LOCK 0x01
static uint8_t s_host_leds;
static bool s_num_lock;        // starts off; toggled by the Num Lock key
static uint8_t s_prev_report[8]; // last input report, for key-press edge detection

static bool report_has_key(const uint8_t report[8], uint8_t key)
{
    for (int i = 2; i < 8; i++) {
        if (report[i] == key) {
            return true;
        }
    }
    return false;
}

// App task only (blocking control transfer)
static void send_leds(void)
{
    if (s_kbd_handle == NULL) {
        return;
    }
    uint8_t leds = s_host_leds | (s_num_lock ? LED_NUM_LOCK : 0);
    ESP_LOGI(TAG, "LEDs -> keyboard: 0x%02x (num lock %s)", leds, s_num_lock ? "on" : "off");
    // Output report, boot protocol: 1 byte, no report ID
    hid_class_request_set_report(s_kbd_handle, HID_REPORT_TYPE_OUTPUT, 0, &leds, 1);
}

static void release_all_keys(void)
{
    static const uint8_t empty[8] = {0};
    if (s_report_cb) {
        s_report_cb(empty);
    }
}

// Called from the HID driver background task for each interface event
static void hid_interface_cb(hid_host_device_handle_t handle, const hid_host_interface_event_t event, void *arg)
{
    uint8_t data[64] = {0};
    size_t len = 0;

    switch (event) {
    case HID_HOST_INTERFACE_EVENT_INPUT_REPORT:
        if (hid_host_device_get_raw_input_report_data(handle, data, sizeof(data), &len) == ESP_OK && len > 0) {
            uint8_t report[8] = {0};
            memcpy(report, data, len < 8 ? len : 8);
            if (handle == s_kbd_handle) {
                // Num Lock newly pressed -> toggle in the app task (control transfer there)
                if (report_has_key(report, KEY_NUM_LOCK) && !report_has_key(s_prev_report, KEY_NUM_LOCK)) {
                    app_evt_t evt = { .type = APP_EVT_TOGGLE_NUMLOCK };
                    xQueueSend(s_queue, &evt, 0);
                }
                memcpy(s_prev_report, report, sizeof(s_prev_report));
            }
            if (s_report_cb) {
                s_report_cb(report);
            }
        }
        break;
    case HID_HOST_INTERFACE_EVENT_DISCONNECTED:
        ESP_LOGI(TAG, "keyboard removed");
        ESP_ERROR_CHECK(hid_host_device_close(handle));
        if (handle == s_kbd_handle) {
            s_kbd_handle = NULL;
            memset(s_prev_report, 0, sizeof(s_prev_report));
            release_all_keys();
            if (s_attach_cb) {
                s_attach_cb(false);
            }
        }
        break;
    case HID_HOST_INTERFACE_EVENT_TRANSFER_ERROR:
        ESP_LOGW(TAG, "transfer error");
        break;
    default:
        break;
    }
}

// Called from the HID driver background task when a HID interface appears.
// Hand it to the app task instead of doing control transfers here.
static void hid_driver_cb(hid_host_device_handle_t handle, const hid_host_driver_event_t event, void *arg)
{
    app_evt_t evt = {
        .type = APP_EVT_HID_DEVICE,
        .hid = { .handle = handle, .event = event },
    };
    xQueueSend(s_queue, &evt, 0);
}

static void open_hid_device(hid_host_device_handle_t handle)
{
    hid_host_dev_params_t params;
    ESP_ERROR_CHECK(hid_host_device_get_params(handle, &params));

    const hid_host_device_config_t dev_config = {
        .callback = hid_interface_cb,
        .callback_arg = NULL,
    };
    ESP_ERROR_CHECK(hid_host_device_open(handle, &dev_config));

    // Only the boot-keyboard interface is relayed. Extra interfaces
    // (media keys, mouse on combo receivers, ...) are opened but ignored.
    if (params.sub_class == HID_SUBCLASS_BOOT_INTERFACE && params.proto == HID_PROTOCOL_KEYBOARD) {
        ESP_ERROR_CHECK(hid_class_request_set_protocol(handle, HID_REPORT_PROTOCOL_BOOT));
        hid_class_request_set_idle(handle, 0, 0); // some keyboards stall this; ignore errors
        s_kbd_handle = handle;
        ESP_LOGI(TAG, "keyboard attached (iface %d)", params.iface_num);
        if (s_attach_cb) {
            s_attach_cb(true);
        }
    } else {
        ESP_LOGI(TAG, "ignoring HID iface %d (subclass %d, proto %d)",
                 params.iface_num, params.sub_class, params.proto);
    }
    ESP_ERROR_CHECK(hid_host_device_start(handle));

    // Always send the current LED state on attach (even 0): some keyboards power up
    // with Num Lock on, which turns their embedded keypad keys into numbers.
    if (handle == s_kbd_handle) {
        send_leds();
    }
}

static void usb_lib_task(void *arg)
{
    const usb_host_config_t host_config = {
        .skip_phy_setup = false,
        .intr_flags = ESP_INTR_FLAG_LEVEL1,
    };
    ESP_ERROR_CHECK(usb_host_install(&host_config));
    xTaskNotifyGive((TaskHandle_t)arg);

    while (true) {
        uint32_t flags;
        usb_host_lib_handle_events(portMAX_DELAY, &flags);
        if (flags & USB_HOST_LIB_EVENT_FLAGS_NO_CLIENTS) {
            usb_host_device_free_all();
        }
    }
}

static void app_task(void *arg)
{
    app_evt_t evt;
    while (true) {
        if (xQueueReceive(s_queue, &evt, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        switch (evt.type) {
        case APP_EVT_HID_DEVICE:
            if (evt.hid.event == HID_HOST_DRIVER_EVENT_CONNECTED) {
                open_hid_device(evt.hid.handle);
            }
            break;
        case APP_EVT_SET_LEDS:
            s_host_leds = evt.leds & ~LED_NUM_LOCK;
            send_leds();
            break;
        case APP_EVT_TOGGLE_NUMLOCK:
            s_num_lock = !s_num_lock;
            send_leds();
            break;
        }
    }
}

void usb_kbd_init(usb_kbd_report_cb_t report_cb, usb_kbd_attach_cb_t attach_cb)
{
    s_report_cb = report_cb;
    s_attach_cb = attach_cb;
    s_queue = xQueueCreate(10, sizeof(app_evt_t));

    // USB host library task; wait until it is installed
    xTaskCreatePinnedToCore(usb_lib_task, "usb_lib", 4096, xTaskGetCurrentTaskHandle(), 5, NULL, 0);
    ulTaskNotifyTake(pdFALSE, pdMS_TO_TICKS(1000));

    const hid_host_driver_config_t hid_config = {
        .create_background_task = true,
        .task_priority = 5,
        .stack_size = 4096,
        .core_id = 0,
        .callback = hid_driver_cb,
        .callback_arg = NULL,
    };
    ESP_ERROR_CHECK(hid_host_install(&hid_config));

    xTaskCreate(app_task, "usb_app", 4096, NULL, 4, NULL);
}

void usb_kbd_set_leds(uint8_t leds)
{
    app_evt_t evt = { .type = APP_EVT_SET_LEDS, .leds = leds };
    xQueueSend(s_queue, &evt, 0);
}
