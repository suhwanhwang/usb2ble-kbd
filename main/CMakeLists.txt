idf_component_register(
    SRCS "main.c" "usb_kbd.c" "ble_kbd.c" "status_led.c"
    INCLUDE_DIRS "."
    REQUIRES bt esp_hid nvs_flash esp_hw_support
)
