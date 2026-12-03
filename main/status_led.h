#pragma once

typedef enum {
    LED_STATE_ADVERTISING,   // blue blink: waiting for iPad to pair/connect
    LED_STATE_NO_KEYBOARD,   // yellow: BLE connected, no USB keyboard
    LED_STATE_READY,         // green: BLE connected + keyboard attached
    LED_STATE_OFF,           // off: going to deep sleep
} led_state_t;

void status_led_init(void);
void status_led_set(led_state_t state);
