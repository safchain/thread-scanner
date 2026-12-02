#include "wifi_scan.h"

#include <stdlib.h>
#include <string.h>

#include "esp_log.h"
#include "esp_wifi.h"

#define WIFI_MAX_APS 64

static const char *TAG = "wifi_scan";

void wifi_scan_init(void)
{
    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init_cfg));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_LOGI(TAG, "WiFi up in STA mode (scan only, never connects)");
}

esp_err_t wifi_scan_run(wifi_scan_result_t *out)
{
    out->aps = NULL;
    out->count = 0;

    wifi_scan_config_t scan_cfg = {
        .channel = 0, /* all channels */
        .show_hidden = true, /* hidden APs are seen but dropped below (empty SSID) */
        .scan_type = WIFI_SCAN_TYPE_ACTIVE,
    };
    esp_err_t err = esp_wifi_scan_start(&scan_cfg, true);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "esp_wifi_scan_start: %s", esp_err_to_name(err));
        return err;
    }

    uint16_t num = 0;
    ESP_ERROR_CHECK(esp_wifi_scan_get_ap_num(&num));
    if (num > WIFI_MAX_APS) {
        num = WIFI_MAX_APS;
    }
    wifi_ap_record_t *recs = calloc(num ? num : 1, sizeof(wifi_ap_record_t));
    if (recs == NULL) {
        return ESP_ERR_NO_MEM;
    }
    ESP_ERROR_CHECK(esp_wifi_scan_get_ap_records(&num, recs));

    out->aps = calloc(num ? num : 1, sizeof(wifi_ap_info_t));
    if (out->aps == NULL) {
        free(recs);
        return ESP_ERR_NO_MEM;
    }
    uint16_t kept = 0;
    for (uint16_t i = 0; i < num; i++) {
        if (recs[i].ssid[0] == '\0') {
            continue; /* hidden AP: no SSID -> ignore */
        }
        wifi_ap_info_t *a = &out->aps[kept++];
        memcpy(a->ssid, recs[i].ssid, sizeof(recs[i].ssid));
        a->ssid[sizeof(a->ssid) - 1] = '\0';
        memcpy(a->bssid, recs[i].bssid, sizeof(a->bssid));
        a->channel = recs[i].primary;
        a->rssi = recs[i].rssi;
        a->authmode = (uint8_t)recs[i].authmode;
    }
    out->count = kept;
    free(recs);
    return ESP_OK;
}
