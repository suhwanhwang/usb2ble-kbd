// USB wired keyboard -> BLE keyboard bridge for ESP32-S3
//
//   keyboard --USB--> [ESP32-S3 USB host] --> [BLE HID device] --BLE--> iPad
//
// Status LED (GPIO48 WS2812):
//   blue blink : advertising, waiting for iPad
//   yellow     : iPad connected, no USB keyboard
//   green      : ready
//
// Power: after IDLE_TIMEOUT without a key press (or ADV_TIMEOUT without an iPad
// connection) the chip goes to deep sleep with no wake source. Turn the power switch
// off and on (or press RST) to wake; it boots and reconnects to the bonded iPad in
// about a second.

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "nvs_flash.h"

#include "ble_kbd.h"
#include "usb_kbd.h"
#include "status_led.h"

#define DEVICE_NAME "USB2BLE Keyboard"

// Deep sleep timing (shorten while testing, e.g. 1 minute)
#define IDLE_TIMEOUT_MS   (10 * 60 * 1000) // connected, no key press
#define ADV_TIMEOUT_MS    (3 * 60 * 1000)  // advertising, no iPad connects

static const char *TAG = "main";
static volatile bool s_kbd_attached;
static volatile TickType_t s_last_activity; // last key report or BLE connect

static void on_usb_report(const uint8_t report[8])
{
    s_last_activity = xTaskGetTickCount();
    ble_kbd_send(report);
}

static void enter_deep_sleep(const char *reason)
{
    ESP_LOGI(TAG, "deep sleep (%s); power-cycle or press RST to wake", reason);

    static const uint8_t empty[8] = {0};
    ble_kbd_send(empty);              // make sure no key stays pressed on the iPad
    status_led_set(LED_STATE_OFF);
    vTaskDelay(pdMS_TO_TICKS(300));   // let the LED task clear and logs flush

    // No wake source: only a reset or power cycle brings it back
    esp_deep_sleep_start();
}

static void on_usb_attach(bool attached)
{
    s_kbd_attached = attached;
}

// LED bit 0 = Num Lock. Compact keyboards with an embedded keypad (U I O / J K L / M)
// switch those keys to numbers when the host turns Num Lock on, so K would type "2".
// iPad does not manage Num Lock, so its bit is dropped here; usb_kbd.c keeps its own
// Num Lock state, toggled by the keyboard's Num Lock key (off at start).
#define LED_NUM_LOCK 0x01

static void on_ble_leds(uint8_t leds)
{
    usb_kbd_set_leds(leds & ~LED_NUM_LOCK);
}

void app_main(void)
{
    // NVS keeps the BLE bonding keys, so the iPad reconnects automatically after reboot
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    status_led_init();
    ble_kbd_init(DEVICE_NAME, on_ble_leds);
    usb_kbd_init(on_usb_report, on_usb_attach);
    ESP_LOGI(TAG, "started (sleep after %d s idle / %d s unconnected)",
             IDLE_TIMEOUT_MS / 1000, ADV_TIMEOUT_MS / 1000);

    s_last_activity = xTaskGetTickCount();
    bool was_connected = false;

    while (true) {
        bool connected = ble_kbd_is_connected();
        if (connected != was_connected) {
            s_last_activity = xTaskGetTickCount(); // restart the timer on connect/disconnect
            was_connected = connected;
        }

        if (!connected) {
            status_led_set(LED_STATE_ADVERTISING);
        } else if (!s_kbd_attached) {
            status_led_set(LED_STATE_NO_KEYBOARD);
        } else {
            status_led_set(LED_STATE_READY);
        }

        TickType_t idle = xTaskGetTickCount() - s_last_activity;
        if (connected && idle > pdMS_TO_TICKS(IDLE_TIMEOUT_MS)) {
            enter_deep_sleep("no key press");
        } else if (!connected && idle > pdMS_TO_TICKS(ADV_TIMEOUT_MS)) {
            enter_deep_sleep("no connection");
        }
        vTaskDelay(pdMS_TO_TICKS(200));
    }
}
