#include "report.h"

#include <stdio.h>
#include <stdlib.h>

#include "cJSON.h"
#include "esp_wifi_types.h"

static void fmt_ext_addr(char dst[24], const uint8_t src[8])
{
    snprintf(dst, 24, "%02x:%02x:%02x:%02x:%02x:%02x:%02x:%02x",
             src[0], src[1], src[2], src[3], src[4], src[5], src[6], src[7]);
}

static void fmt_bssid(char dst[18], const uint8_t src[6])
{
    snprintf(dst, 18, "%02x:%02x:%02x:%02x:%02x:%02x",
             src[0], src[1], src[2], src[3], src[4], src[5]);
}

static void fmt_ext_pan_id(char dst[17], const uint8_t src[8])
{
    snprintf(dst, 17, "%02x%02x%02x%02x%02x%02x%02x%02x",
             src[0], src[1], src[2], src[3], src[4], src[5], src[6], src[7]);
}

static const char *wifi_band_str(uint8_t channel)
{
    if (channel >= 1 && channel <= 14) {
        return "2.4GHz";
    }
    if (channel >= 36 && channel <= 177) {
        return "5GHz";
    }
    return "unknown";
}

static const char *auth_mode_str(uint8_t mode)
{
    switch ((wifi_auth_mode_t)mode) {
    case WIFI_AUTH_OPEN:         return "open";
    case WIFI_AUTH_WEP:          return "wep";
    case WIFI_AUTH_WPA_PSK:      return "wpa_psk";
    case WIFI_AUTH_WPA2_PSK:     return "wpa2_psk";
    case WIFI_AUTH_WPA_WPA2_PSK: return "wpa_wpa2_psk";
    case WIFI_AUTH_ENTERPRISE:   return "enterprise";
    case WIFI_AUTH_WPA3_PSK:     return "wpa3_psk";
    case WIFI_AUTH_WPA2_WPA3_PSK: return "wpa2_wpa3_psk";
    case WIFI_AUTH_WAPI_PSK:     return "wapi_psk";
    case WIFI_AUTH_OWE:          return "owe";
    case WIFI_AUTH_WPA3_ENT_192: return "wpa3_ent_192";
    default:                     return "unknown";
    }
}

char *report_build_json(uint32_t uptime_ms, const wifi_scan_result_t *wifi, const thread_scan_result_t *thread)
{
    cJSON *root = cJSON_CreateObject();
    if (root == NULL) {
        return NULL;
    }
    cJSON_AddStringToObject(root, "type", "scan");
    cJSON_AddNumberToObject(root, "uptime_ms", uptime_ms);

    cJSON *jthread = cJSON_AddArrayToObject(root, "thread");
    for (size_t i = 0; i < thread->count; i++) {
        const thread_net_t *n = &thread->nets[i];
        char pan_id[8], ext_pan_id[17], coordinator[24];
        snprintf(pan_id, sizeof(pan_id), "0x%04x", n->pan_id);
        fmt_ext_pan_id(ext_pan_id, n->ext_pan_id);
        fmt_ext_addr(coordinator, n->coordinator);
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "pan_id", pan_id);
        cJSON_AddStringToObject(o, "ext_pan_id", ext_pan_id);
        cJSON_AddStringToObject(o, "coordinator", coordinator);
        cJSON_AddStringToObject(o, "band", "2.4GHz"); /* IEEE 802.15.4 channels 11-26 */
        cJSON_AddNumberToObject(o, "channel", n->channel);
        cJSON_AddNumberToObject(o, "rssi", n->rssi);
        cJSON_AddNumberToObject(o, "lqi", n->lqi);
        cJSON_AddItemToArray(jthread, o);
    }

    cJSON *jwifi = cJSON_AddArrayToObject(root, "wifi");
    for (uint16_t i = 0; i < wifi->count; i++) {
        const wifi_ap_info_t *a = &wifi->aps[i];
        char bssid[18];
        fmt_bssid(bssid, a->bssid);
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "ssid", a->ssid);
        cJSON_AddStringToObject(o, "bssid", bssid);
        cJSON_AddStringToObject(o, "band", wifi_band_str(a->channel));
        cJSON_AddNumberToObject(o, "channel", a->channel);
        cJSON_AddNumberToObject(o, "rssi", a->rssi);
        cJSON_AddStringToObject(o, "auth", auth_mode_str(a->authmode));
        cJSON_AddItemToArray(jwifi, o);
    }

    char *line = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return line;
}
