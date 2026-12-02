#pragma once

#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    char    ssid[33];
    uint8_t bssid[6];
    uint8_t channel;
    int8_t  rssi;
    uint8_t authmode;
} wifi_ap_info_t;

typedef struct {
    wifi_ap_info_t *aps;
    uint16_t        count;
} wifi_scan_result_t;

/* Initialize WiFi in STA mode (scan only, never connects). */
void wifi_scan_init(void);

/* Run one blocking active scan over all channels. Caller frees out->aps. */
esp_err_t wifi_scan_run(wifi_scan_result_t *out);

#ifdef __cplusplus
}
#endif
