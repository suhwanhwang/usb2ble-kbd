// USB wired keyboard -> BLE keyboard bridge for ESP32-S3
//
//   keyboard --USB--> [ESP32-S3 USB host] --> [BLE HID device] --BLE--> iPad
//
// Status LED (GPIO48 WS2812):
//   blue blink : advertising, waiting for iPad
//   yellow     : iPad connected, no USB keyboard
//   green      : ready

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "nvs_flash.h"

#include "ble_kbd.h"
#include "usb_kbd.h"
#include "status_led.h"

#define DEVICE_NAME "USB2BLE Keyboard"

static const char *TAG = "main";
static volatile bool s_kbd_attached;

static void on_usb_report(const uint8_t report[8])
{
    ble_kbd_send(report);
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
    ESP_LOGI(TAG, "started");

    while (true) {
        if (!ble_kbd_is_connected()) {
            status_led_set(LED_STATE_ADVERTISING);
        } else if (!s_kbd_attached) {
            status_led_set(LED_STATE_NO_KEYBOARD);
        } else {
            status_led_set(LED_STATE_READY);
        }
        vTaskDelay(pdMS_TO_TICKS(200));
    }
}
