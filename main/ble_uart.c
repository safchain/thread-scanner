#include "ble_uart.h"

#include "sdkconfig.h"
#if !CONFIG_BT_ENABLED
#error "Hevea Probe BLE needs CONFIG_BT_ENABLED=y (set in sdkconfig.defaults). Regenerate the config: rm -f sdkconfig && idf.py set-target esp32c6 && idf.py build"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_bt.h"
#include "esp_bt_main.h"
#include "esp_gap_ble_api.h"
#include "esp_gatt_common_api.h"
#include "esp_gatts_api.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#define TAG "ble_uart"

#define BLE_DEVICE_NAME "Hevea Probe"
#define BLE_APP_ID      0
#define NUS_NUM_HANDLES 8
#define BLE_LOCAL_MTU   517
#define LAST_LINE_MAX   1024

/* Nordic UART Service UUIDs, stored LSB-first as esp_bt_uuid_t expects.
 * Base: 6E40000x-B5A3-F393-E0A9-E50E24DCCA9E */
static const uint8_t NUS_SVC_UUID[16] = {
    0x9E, 0xCA, 0xDC, 0x24, 0x0E, 0xE5, 0xA9, 0xE0, 0x93, 0xF3, 0xA3, 0xB5, 0x01, 0x00, 0x40, 0x6E
};
static const uint8_t NUS_RX_UUID[16] = { /* 6E400002-... : write / write-no-resp */
    0x9E, 0xCA, 0xDC, 0x24, 0x0E, 0xE5, 0xA9, 0xE0, 0x93, 0xF3, 0xA3, 0xB5, 0x02, 0x00, 0x40, 0x6E
};
static const uint8_t NUS_TX_UUID[16] = { /* 6E400003-... : read / notify */
    0x9E, 0xCA, 0xDC, 0x24, 0x0E, 0xE5, 0xA9, 0xE0, 0x93, 0xF3, 0xA3, 0xB5, 0x03, 0x00, 0x40, 0x6E
};

static esp_gatt_if_t s_gatts_if = ESP_GATT_IF_NONE;
static uint16_t s_conn_id;
static uint16_t s_service_handle;
static uint16_t s_tx_handle;   /* TX characteristic value handle (notify) */
static uint16_t s_rx_handle;   /* RX characteristic value handle (write) */
static uint16_t s_cccd_handle; /* CCCD of the TX characteristic */
static volatile bool s_connected;
static volatile bool s_notify_enabled;
static volatile uint16_t s_mtu = 23;
static bool s_ble_ok;
static char s_last_line[LAST_LINE_MAX];
static SemaphoreHandle_t s_lock;
static ble_uart_status_cb_t s_status_cb;

void ble_uart_set_status_cb(ble_uart_status_cb_t cb)
{
    s_status_cb = cb;
}

static void emit_status(const char *event)
{
    if (s_status_cb == NULL) {
        return;
    }
    char line[128];
    snprintf(line, sizeof(line), "{\"type\":\"ble\",\"event\":\"%s\",\"device\":\"%s\"}", event, BLE_DEVICE_NAME);
    s_status_cb(line);
}

#define ADV_CONFIG_FLAG      (1 << 0)
#define SCAN_RSP_CONFIG_FLAG (1 << 1)
static uint8_t s_adv_config_done = 0;

static esp_ble_adv_data_t s_adv_data = {
    .set_scan_rsp = false,
    .include_name = true,
    .include_txpower = true,
    .min_interval = 0x0020,
    .max_interval = 0x0040,
    .appearance = 0x00,
    .manufacturer_len = 0,
    .p_manufacturer_data = NULL,
    .service_data_len = 0,
    .p_service_data = NULL,
    .service_uuid_len = 0,
    .p_service_uuid = NULL,
    .flag = (ESP_BLE_ADV_FLAG_GEN_DISC | ESP_BLE_ADV_FLAG_BREDR_NOT_SPT),
};
static esp_ble_adv_data_t s_scan_rsp_data = {
    .set_scan_rsp = true,
    .include_name = true,
    .include_txpower = true,
    .min_interval = 0x0020,
    .max_interval = 0x0040,
    .appearance = 0x00,
    .manufacturer_len = 0,
    .p_manufacturer_data = NULL,
    .service_data_len = 0,
    .p_service_data = NULL,
    .service_uuid_len = 0,
    .p_service_uuid = NULL,
    .flag = (ESP_BLE_ADV_FLAG_GEN_DISC | ESP_BLE_ADV_FLAG_BREDR_NOT_SPT),
};
static esp_ble_adv_params_t s_adv_params = {
    .adv_int_min = 0x20,
    .adv_int_max = 0x40,
    .adv_type = ADV_TYPE_IND,
    .own_addr_type = BLE_ADDR_TYPE_PUBLIC,
    .channel_map = ADV_CHNL_ALL,
    .adv_filter_policy = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY,
};

static void gap_event_handler(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *param)
{
    switch (event) {
    case ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT:
        s_adv_config_done &= ~ADV_CONFIG_FLAG;
        if (s_adv_config_done == 0) {
            esp_ble_gap_start_advertising(&s_adv_params);
        }
        break;
    case ESP_GAP_BLE_SCAN_RSP_DATA_SET_COMPLETE_EVT:
        s_adv_config_done &= ~SCAN_RSP_CONFIG_FLAG;
        if (s_adv_config_done == 0) {
            esp_ble_gap_start_advertising(&s_adv_params);
        }
        break;
    case ESP_GAP_BLE_ADV_START_COMPLETE_EVT:
        if (param->adv_start_cmpl.status != ESP_BT_STATUS_SUCCESS) {
            ESP_LOGE(TAG, "advertising start failed: %d", param->adv_start_cmpl.status);
            emit_status("adv_start_failed");
        } else {
            ESP_LOGI(TAG, "advertising started as '%s'", BLE_DEVICE_NAME);
            emit_status("advertising");
        }
        break;
    default:
        break;
    }
}

static void gatts_event_handler(esp_gatts_cb_event_t event, esp_gatt_if_t gatts_if,
                                esp_ble_gatts_cb_param_t *param)
{
    switch (event) {
    case ESP_GATTS_REG_EVT:
        s_gatts_if = gatts_if;
        esp_ble_gap_set_device_name(BLE_DEVICE_NAME);
        esp_ble_gap_config_adv_data(&s_adv_data);
        s_adv_config_done |= ADV_CONFIG_FLAG;
        esp_ble_gap_config_adv_data(&s_scan_rsp_data);
        s_adv_config_done |= SCAN_RSP_CONFIG_FLAG;
        {
            esp_gatt_srvc_id_t svc_id;
            memset(&svc_id, 0, sizeof(svc_id));
            svc_id.is_primary = true;
            svc_id.id.inst_id = 0;
            svc_id.id.uuid.len = ESP_UUID_LEN_128;
            memcpy(svc_id.id.uuid.uuid.uuid128, NUS_SVC_UUID, 16);
            esp_ble_gatts_create_service(gatts_if, &svc_id, NUS_NUM_HANDLES);
        }
        break;
    case ESP_GATTS_CREATE_EVT:
        s_service_handle = param->create.service_handle;
        esp_ble_gatts_start_service(s_service_handle);
        {
            esp_bt_uuid_t tx_uuid = { .len = ESP_UUID_LEN_128 };
            memcpy(tx_uuid.uuid.uuid128, NUS_TX_UUID, 16);
            esp_ble_gatts_add_char(s_service_handle, &tx_uuid, ESP_GATT_PERM_READ,
                                   ESP_GATT_CHAR_PROP_BIT_READ | ESP_GATT_CHAR_PROP_BIT_NOTIFY,
                                   NULL, NULL);
        }
        break;
    case ESP_GATTS_ADD_CHAR_EVT:
        if (s_tx_handle == 0) {
            /* first characteristic added = TX */
            s_tx_handle = param->add_char.attr_handle;
            esp_bt_uuid_t cccd_uuid = { .len = ESP_UUID_LEN_16, .uuid.uuid16 = ESP_GATT_UUID_CHAR_CLIENT_CONFIG };
            esp_ble_gatts_add_char_descr(s_service_handle, &cccd_uuid,
                                         ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE, NULL, NULL);
        } else if (s_rx_handle == 0) {
            s_rx_handle = param->add_char.attr_handle;
        }
        break;
    case ESP_GATTS_ADD_CHAR_DESCR_EVT:
        if (s_cccd_handle == 0) {
            s_cccd_handle = param->add_char_descr.attr_handle;
            /* second characteristic = RX, added after the TX CCCD */
            esp_bt_uuid_t rx_uuid = { .len = ESP_UUID_LEN_128 };
            memcpy(rx_uuid.uuid.uuid128, NUS_RX_UUID, 16);
            esp_ble_gatts_add_char(s_service_handle, &rx_uuid, ESP_GATT_PERM_WRITE,
                                   ESP_GATT_CHAR_PROP_BIT_WRITE | ESP_GATT_CHAR_PROP_BIT_WRITE_NR,
                                   NULL, NULL);
        }
        break;
    case ESP_GATTS_START_EVT:
        ESP_LOGI(TAG, "NUS service started, handle %d", param->start.service_handle);
        break;
    case ESP_GATTS_MTU_EVT:
        s_mtu = param->mtu.mtu;
        ESP_LOGI(TAG, "MTU exchanged: %d", s_mtu);
        break;
    case ESP_GATTS_CONNECT_EVT: {
        s_conn_id = param->connect.conn_id;
        s_connected = true;
        emit_status("connected");
        ESP_LOGI(TAG, "client connected, conn_id %d", s_conn_id);
        esp_ble_conn_update_params_t conn_params = {0};
        memcpy(conn_params.bda, param->connect.remote_bda, sizeof(esp_bd_addr_t));
        conn_params.latency = 0;
        conn_params.max_int = 0x20; /* 40 ms */
        conn_params.min_int = 0x10; /* 20 ms */
        conn_params.timeout = 400;  /* 4 s */
        esp_ble_gap_update_conn_params(&conn_params);
        break;
    }
    case ESP_GATTS_DISCONNECT_EVT:
        ESP_LOGI(TAG, "client disconnected, reason 0x%02x", param->disconnect.reason);
        s_connected = false;
        s_notify_enabled = false;
        s_mtu = 23;
        emit_status("disconnected");
        esp_ble_gap_start_advertising(&s_adv_params);
        break;
    case ESP_GATTS_WRITE_EVT:
        if (!param->write.is_prep) {
            if (param->write.handle == s_cccd_handle && param->write.len == 2) {
                s_notify_enabled = (param->write.value[0] & 0x01) != 0;
                ESP_LOGI(TAG, "notifications %s", s_notify_enabled ? "enabled" : "disabled");
            } else if (param->write.handle == s_rx_handle) {
                ESP_LOGI(TAG, "RX write (%d bytes) ignored", param->write.len);
            }
            if (param->write.need_rsp) {
                esp_ble_gatts_send_response(gatts_if, param->write.conn_id, param->write.trans_id,
                                            ESP_GATT_OK, NULL);
            }
        }
        break;
    case ESP_GATTS_READ_EVT: {
        if (param->read.handle == s_tx_handle && param->read.need_rsp) {
            /* answer with the last emitted line so a client can read current state */
            esp_gatt_rsp_t rsp;
            memset(&rsp, 0, sizeof(rsp));
            rsp.attr_value.handle = param->read.handle;
            xSemaphoreTake(s_lock, portMAX_DELAY);
            size_t n = strlen(s_last_line);
            uint16_t max_len = (s_mtu > 1) ? (s_mtu - 1) : 22;
            if (n > max_len) {
                n = max_len;
            }
            memcpy(rsp.attr_value.value, s_last_line, n);
            rsp.attr_value.len = n;
            xSemaphoreGive(s_lock);
            esp_ble_gatts_send_response(gatts_if, param->read.conn_id, param->read.trans_id,
                                        ESP_GATT_OK, &rsp);
        }
        break;
    }
    default:
        break;
    }
}

void ble_uart_init(void)
{
    s_lock = xSemaphoreCreateMutex();
    configASSERT(s_lock);

    /* Non-fatal on purpose: a BLE init failure must not abort the app (which
     * would kill the USB JSONL stream too). We log, emit a status line and
     * leave s_ble_ok = false so ble_uart_send() becomes a no-op. */
    esp_err_t ret;
    esp_bt_controller_config_t bt_cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    ret = esp_bt_controller_init(&bt_cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "controller init failed: %s", esp_err_to_name(ret));
        emit_status("init_failed");
        return;
    }
    ret = esp_bt_controller_enable(ESP_BT_MODE_BLE);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "controller enable failed: %s", esp_err_to_name(ret));
        emit_status("init_failed");
        return;
    }
    ret = esp_bluedroid_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "bluedroid init failed: %s", esp_err_to_name(ret));
        emit_status("init_failed");
        return;
    }
    ret = esp_bluedroid_enable();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "bluedroid enable failed: %s", esp_err_to_name(ret));
        emit_status("init_failed");
        return;
    }
    ret = esp_ble_gatt_set_local_mtu(BLE_LOCAL_MTU);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "set local MTU %d failed: %s (continuing with default)", BLE_LOCAL_MTU, esp_err_to_name(ret));
    }
    ret = esp_ble_gatts_register_callback(gatts_event_handler);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "gatts register failed: %s", esp_err_to_name(ret));
        emit_status("init_failed");
        return;
    }
    ret = esp_ble_gap_register_callback(gap_event_handler);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "gap register failed: %s", esp_err_to_name(ret));
        emit_status("init_failed");
        return;
    }
    ret = esp_ble_gatts_app_register(BLE_APP_ID);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "gatts app register failed: %s", esp_err_to_name(ret));
        emit_status("init_failed");
        return;
    }
    esp_bt_controller_mem_release(ESP_BT_MODE_CLASSIC_BT);
    s_ble_ok = true;
    ESP_LOGI(TAG, "BLE up, local MTU %d, advertising as '%s'", BLE_LOCAL_MTU, BLE_DEVICE_NAME);
}

bool ble_uart_is_connected(void)
{
    return s_ble_ok && s_connected;
}

void ble_uart_send(const char *line)
{
    if (!s_ble_ok || !s_connected || !s_notify_enabled) {
        return;
    }
    size_t len = strlen(line);
    if (len == 0) {
        return;
    }

    xSemaphoreTake(s_lock, portMAX_DELAY);
    snprintf(s_last_line, sizeof(s_last_line), "%s", line);
    xSemaphoreGive(s_lock);

    size_t total = len + 1; /* include '\n' */
    uint8_t *buf = malloc(total);
    if (buf == NULL) {
        return;
    }
    memcpy(buf, line, len);
    buf[len] = '\n';

    uint16_t chunk = s_mtu - 3; /* ATT notification header */
    if (chunk < 20) {
        chunk = 20;
    }
    if (chunk > BLE_LOCAL_MTU - 3) {
        chunk = BLE_LOCAL_MTU - 3;
    }

    size_t off = 0;
    while (off < total) {
        size_t n = total - off;
        if (n > chunk) {
            n = chunk;
        }
        esp_err_t err = esp_ble_gatts_send_indicate(s_gatts_if, s_conn_id, s_tx_handle,
                                                    n, buf + off, false);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "notify failed: %s", esp_err_to_name(err));
            break;
        }
        off += n;
    }
    free(buf);
}
