#include "status_led.h"

#include <stdbool.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led_strip.h"

// On this board the WS2812 is wired to GPIO48 (through the "RGB" 0-ohm jumper).
#define LED_GPIO        48
#define LED_BRIGHTNESS  8   // 0-255, keep it low: it is bright and costs battery

static led_strip_handle_t s_strip;
static volatile led_state_t s_state = LED_STATE_ADVERTISING;

static void set_rgb(uint8_t r, uint8_t g, uint8_t b)
{
    led_strip_set_pixel(s_strip, 0, r, g, b);
    led_strip_refresh(s_strip);
}

static void led_task(void *arg)
{
    bool on = false;
    while (true) {
        switch (s_state) {
        case LED_STATE_ADVERTISING:
            on = !on;
            if (on) {
                set_rgb(0, 0, LED_BRIGHTNESS);
            } else {
                led_strip_clear(s_strip);
            }
            vTaskDelay(pdMS_TO_TICKS(500));
            break;
        case LED_STATE_NO_KEYBOARD:
            set_rgb(LED_BRIGHTNESS, LED_BRIGHTNESS / 2, 0);
            vTaskDelay(pdMS_TO_TICKS(200));
            break;
        case LED_STATE_READY:
            set_rgb(0, LED_BRIGHTNESS, 0);
            vTaskDelay(pdMS_TO_TICKS(200));
            break;
        case LED_STATE_OFF:
            led_strip_clear(s_strip);
            vTaskDelay(pdMS_TO_TICKS(200));
            break;
        }
    }
}

void status_led_init(void)
{
    led_strip_config_t strip_config = {
        .strip_gpio_num = LED_GPIO,
        .max_leds = 1,
        .led_pixel_format = LED_PIXEL_FORMAT_GRB,
        .led_model = LED_MODEL_WS2812,
        .flags.invert_out = false,
    };
    led_strip_rmt_config_t rmt_config = {
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = 10 * 1000 * 1000,
        .flags.with_dma = false,
    };
    ESP_ERROR_CHECK(led_strip_new_rmt_device(&strip_config, &rmt_config, &s_strip));
    led_strip_clear(s_strip);
    xTaskCreate(led_task, "led", 2048, NULL, 2, NULL);
}

void status_led_set(led_state_t state)
{
    s_state = state;
}
