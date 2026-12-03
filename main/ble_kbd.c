// BLE HID keyboard (device role) using Bluedroid + esp_hid.

#include "ble_kbd.h"

#include <string.h>
#include "esp_log.h"
#include "esp_bt.h"
#include "esp_bt_main.h"
#include "esp_gap_ble_api.h"
#include "esp_gatts_api.h"
#include "esp_hidd.h"
#include "esp_hid_common.h"

static const char *TAG = "ble_kbd";

#define REPORT_ID_KEYBOARD 1

// Standard keyboard report map with report ID 1.
// Input : [modifiers][reserved][6 keycodes]   (8 bytes, same layout as USB boot report)
// Output: [LEDs: Num, Caps, Scroll, Compose, Kana + 3 padding bits]
// Key usage range is 0x00-0xFF so Korean keys (LANG1 0x90 = Han/Eng, LANG2 0x91 = Hanja)
// are passed through untouched.
static const uint8_t s_report_map[] = {
    0x05, 0x01,       // Usage Page (Generic Desktop)
    0x09, 0x06,       // Usage (Keyboard)
    0xA1, 0x01,       // Collection (Application)
    0x85, REPORT_ID_KEYBOARD, //   Report ID (1)
    0x05, 0x07,       //   Usage Page (Keyboard/Keypad)
    0x19, 0xE0,       //   Usage Minimum (Left Control)
    0x29, 0xE7,       //   Usage Maximum (Right GUI)
    0x15, 0x00,       //   Logical Minimum (0)
    0x25, 0x01,       //   Logical Maximum (1)
    0x75, 0x01,       //   Report Size (1)
    0x95, 0x08,       //   Report Count (8)
    0x81, 0x02,       //   Input (Data, Var, Abs)      modifiers
    0x95, 0x01,       //   Report Count (1)
    0x75, 0x08,       //   Report Size (8)
    0x81, 0x01,       //   Input (Const)               reserved
    0x95, 0x05,       //   Report Count (5)
    0x75, 0x01,       //   Report Size (1)
    0x05, 0x08,       //   Usage Page (LEDs)
    0x19, 0x01,       //   Usage Minimum (Num Lock)
    0x29, 0x05,       //   Usage Maximum (Kana)
    0x91, 0x02,       //   Output (Data, Var, Abs)     LEDs
    0x95, 0x01,       //   Report Count (1)
    0x75, 0x03,       //   Report Size (3)
    0x91, 0x01,       //   Output (Const)              padding
    0x95, 0x06,       //   Report Count (6)
    0x75, 0x08,       //   Report Size (8)
    0x15, 0x00,       //   Logical Minimum (0)
    0x26, 0xFF, 0x00, //   Logical Maximum (255)
    0x05, 0x07,       //   Usage Page (Keyboard/Keypad)
    0x19, 0x00,       //   Usage Minimum (0)
    0x2A, 0xFF, 0x00, //   Usage Maximum (255)
    0x81, 0x00,       //   Input (Data, Array)         keycodes
    0xC0,             // End Collection
};

static esp_hid_raw_report_map_t s_report_maps[] = {
    { .data = s_report_map, .len = sizeof(s_report_map) },
};

static esp_hidd_dev_t *s_dev;
static volatile bool s_connected;
static ble_kbd_led_cb_t s_led_cb;

// 0x1812 (HID service) as a 128-bit UUID, for the advertising packet
static uint8_t s_hid_service_uuid128[] = {
    0xfb, 0x34, 0x9b, 0x5f, 0x80, 0x00, 0x00, 0x80,
    0x00, 0x10, 0x00, 0x00, 0x12, 0x18, 0x00, 0x00,
};

static esp_ble_adv_data_t s_adv_data = {
    .set_scan_rsp = false,
    .include_name = true,
    .include_txpower = false, // not included: keeps adv packet under 31 bytes
    // Preferred connection interval is left out of the adv packet (0 = not included):
    // flags(3) + appearance(4) + HID UUID16(4) + name(18) = 29 of 31 bytes.
    .min_interval = 0,
    .max_interval = 0,
    .appearance = ESP_HID_APPEARANCE_KEYBOARD,
    .manufacturer_len = 0,
    .p_manufacturer_data = NULL,
    .service_data_len = 0,
    .p_service_data = NULL,
    .service_uuid_len = sizeof(s_hid_service_uuid128),
    .p_service_uuid = s_hid_service_uuid128,
    .flag = ESP_BLE_ADV_FLAG_GEN_DISC | ESP_BLE_ADV_FLAG_BREDR_NOT_SPT,
};

static esp_ble_adv_params_t s_adv_params = {
    .adv_int_min = 0x20,  // 20ms
    .adv_int_max = 0x30,  // 30ms
    .adv_type = ADV_TYPE_IND,
    .own_addr_type = BLE_ADDR_TYPE_PUBLIC,
    .channel_map = ADV_CHNL_ALL,
    .adv_filter_policy = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY,
};

static void start_advertising(void)
{
    esp_err_t err = esp_ble_gap_start_advertising(&s_adv_params);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "start advertising failed: %s", esp_err_to_name(err));
    } else {
        ESP_LOGI(TAG, "advertising");
    }
}

static void gap_event_handler(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *param)
{
    switch (event) {
    case ESP_GAP_BLE_SEC_REQ_EVT:
        // "Just Works" pairing: accept the security request from the iPad
        esp_ble_gap_security_rsp(param->ble_security.ble_req.bd_addr, true);
        break;
    case ESP_GAP_BLE_AUTH_CMPL_EVT:
        if (param->ble_security.auth_cmpl.success) {
            ESP_LOGI(TAG, "paired/encrypted");
            esp_gap_conn_params_t cp;
            if (esp_ble_get_current_conn_params(param->ble_security.auth_cmpl.bd_addr, &cp) == ESP_OK) {
                // interval unit 1.25 ms, timeout unit 10 ms
                ESP_LOGI(TAG, "conn params: interval %.2f ms, latency %d, timeout %d ms",
                         cp.interval * 1.25, cp.latency, cp.timeout * 10);
            }
        } else {
            ESP_LOGW(TAG, "pairing failed, reason 0x%x", param->ble_security.auth_cmpl.fail_reason);
        }
        break;
    case ESP_GAP_BLE_UPDATE_CONN_PARAMS_EVT:
        // Logged whenever the iPad (or we) change the connection parameters
        ESP_LOGI(TAG, "conn params updated (status %d): interval %.2f ms, latency %d, timeout %d ms",
                 param->update_conn_params.status,
                 param->update_conn_params.conn_int * 1.25,
                 param->update_conn_params.latency,
                 param->update_conn_params.timeout * 10);
        break;
    case ESP_GAP_BLE_ADV_START_COMPLETE_EVT:
        if (param->adv_start_cmpl.status != ESP_BT_STATUS_SUCCESS) {
            ESP_LOGE(TAG, "advertising start failed");
        }
        break;
    default:
        break;
    }
}

static void hidd_event_handler(void *handler_args, esp_event_base_t base, int32_t id, void *event_data)
{
    esp_hidd_event_t event = (esp_hidd_event_t)id;
    esp_hidd_event_data_t *param = (esp_hidd_event_data_t *)event_data;

    switch (event) {
    case ESP_HIDD_START_EVENT:
        // HID GATT service is registered; safe to start advertising now
        start_advertising();
        break;
    case ESP_HIDD_CONNECT_EVENT:
        ESP_LOGI(TAG, "connected");
        s_connected = true;
        break;
    case ESP_HIDD_DISCONNECT_EVENT:
        ESP_LOGI(TAG, "disconnected (reason 0x%x)", param->disconnect.reason);
        s_connected = false;
        start_advertising();
        break;
    case ESP_HIDD_OUTPUT_EVENT:
        // LED state from the host (Caps Lock etc.)
        if (param->output.report_id == REPORT_ID_KEYBOARD && param->output.length >= 1 && s_led_cb) {
            s_led_cb(param->output.data[0]);
        }
        break;
    default:
        break;
    }
}

static void set_security_params(void)
{
    esp_ble_auth_req_t auth_req = ESP_LE_AUTH_REQ_SC_BOND; // bond, no MITM (no display/keypad)
    esp_ble_io_cap_t iocap = ESP_IO_CAP_NONE;
    uint8_t key_size = 16;
    uint8_t init_key = ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK;
    uint8_t rsp_key = ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK;

    esp_ble_gap_set_security_param(ESP_BLE_SM_AUTHEN_REQ_MODE, &auth_req, sizeof(auth_req));
    esp_ble_gap_set_security_param(ESP_BLE_SM_IOCAP_MODE, &iocap, sizeof(iocap));
    esp_ble_gap_set_security_param(ESP_BLE_SM_MAX_KEY_SIZE, &key_size, sizeof(key_size));
    esp_ble_gap_set_security_param(ESP_BLE_SM_SET_INIT_KEY, &init_key, sizeof(init_key));
    esp_ble_gap_set_security_param(ESP_BLE_SM_SET_RSP_KEY, &rsp_key, sizeof(rsp_key));
}

void ble_kbd_init(const char *device_name, ble_kbd_led_cb_t led_cb)
{
    s_led_cb = led_cb;

    esp_bt_controller_config_t bt_cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_bt_controller_init(&bt_cfg));
    ESP_ERROR_CHECK(esp_bt_controller_enable(ESP_BT_MODE_BLE));
    ESP_ERROR_CHECK(esp_bluedroid_init());
    ESP_ERROR_CHECK(esp_bluedroid_enable());
    ESP_ERROR_CHECK(esp_ble_gap_register_callback(gap_event_handler));

    ESP_ERROR_CHECK(esp_ble_gap_set_device_name(device_name));
    ESP_ERROR_CHECK(esp_ble_gap_config_adv_data(&s_adv_data));
    set_security_params();

    ESP_ERROR_CHECK(esp_ble_gatts_register_callback(esp_hidd_gatts_event_handler));

    esp_hid_device_config_t hid_config = {
        .vendor_id = 0x16C0,
        .product_id = 0x05DF,
        .version = 0x0100,
        .device_name = device_name,
        .manufacturer_name = "DIY",
        .serial_number = "0001",
        .report_maps = s_report_maps,
        .report_maps_len = 1,
    };
    ESP_ERROR_CHECK(esp_hidd_dev_init(&hid_config, ESP_HID_TRANSPORT_BLE, hidd_event_handler, &s_dev));
}

bool ble_kbd_is_connected(void)
{
    return s_connected;
}

void ble_kbd_send(const uint8_t report[8])
{
    if (!s_connected || s_dev == NULL) {
        return;
    }
    esp_err_t err = esp_hidd_dev_input_set(s_dev, 0, REPORT_ID_KEYBOARD, (uint8_t *)report, 8);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "send failed: %s", esp_err_to_name(err));
    }
}
