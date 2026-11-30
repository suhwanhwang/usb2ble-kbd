#pragma once

#include <stdbool.h>
#include <stdint.h>

// report: 8-byte boot keyboard report [modifiers, reserved, key1..key6]
typedef void (*usb_kbd_report_cb_t)(const uint8_t report[8]);
// attached: true when a keyboard is connected, false when removed
typedef void (*usb_kbd_attach_cb_t)(bool attached);

void usb_kbd_init(usb_kbd_report_cb_t report_cb, usb_kbd_attach_cb_t attach_cb);

// Forward LED state (from iPad) to the USB keyboard. Safe to call from any task.
void usb_kbd_set_leds(uint8_t leds);
