#pragma once

#include <stdbool.h>
#include <stdint.h>

// Called when the host (iPad) changes the keyboard LEDs (bit0 NumLock, bit1 CapsLock, ...).
typedef void (*ble_kbd_led_cb_t)(uint8_t leds);

void ble_kbd_init(const char *device_name, ble_kbd_led_cb_t led_cb);
bool ble_kbd_is_connected(void);

// report: standard 8-byte boot keyboard report [modifiers, reserved, key1..key6]
void ble_kbd_send(const uint8_t report[8]);
