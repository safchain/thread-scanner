#include "thread_scan.h"

#include <stdlib.h>
#include <string.h>

#include "esp_log.h"
#include "esp_openthread.h"
#include "esp_openthread_lock.h"
#include "esp_openthread_types.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "openthread/error.h"
#include "openthread/instance.h"
#include "openthread/link.h"

#define THREAD_CHANNEL_MASK     0x07FFF800u /* IEEE 802.15.4 channels 11..26 */
#define THREAD_SCAN_DURATION_MS 100
#define THREAD_SCAN_TIMEOUT_MS  (16 * THREAD_SCAN_DURATION_MS + 3000)
#define THREAD_MAX_NETWORKS     32
#define OT_TASK_STACK_SIZE      10240

static const char *TAG = "thread_scan";

static SemaphoreHandle_t s_scan_done;
static thread_net_t s_nets[THREAD_MAX_NETWORKS];
static size_t s_net_count;

static void active_scan_cb(otActiveScanResult *result, void *context)
{
    (void)context;
    if (result == NULL) {
        /* scan complete */
        xSemaphoreGive(s_scan_done);
        return;
    }
    if (s_net_count >= THREAD_MAX_NETWORKS) {
        return;
    }
    for (size_t i = 0; i < s_net_count; i++) {
        if (s_nets[i].channel == result->mChannel &&
            s_nets[i].pan_id == result->mPanId &&
            memcmp(s_nets[i].ext_pan_id, result->mExtendedPanId.m8, 8) == 0 &&
            memcmp(s_nets[i].coordinator, result->mExtAddress.m8, 8) == 0) {
            if (result->mRssi > s_nets[i].rssi) {
                s_nets[i].rssi = result->mRssi;
                s_nets[i].lqi = result->mLqi;
            }
            return;
        }
    }
    thread_net_t *n = &s_nets[s_net_count++];
    n->pan_id = result->mPanId;
    memcpy(n->ext_pan_id, result->mExtendedPanId.m8, 8);
    memcpy(n->coordinator, result->mExtAddress.m8, 8);
    n->channel = result->mChannel;
    n->rssi = result->mRssi;
    n->lqi = result->mLqi;
}

static void ot_task(void *arg)
{
    (void)arg;
    esp_openthread_platform_config_t config = {
        .radio_config = { .radio_mode = RADIO_MODE_NATIVE },
        .host_config = { .host_connection_mode = HOST_CONNECTION_MODE_NONE },
        .port_config = {
            .storage_partition_name = "nvs",
            .netif_queue_size = 10,
            .task_queue_size = 10,
        },
    };
    ESP_ERROR_CHECK(esp_openthread_init(&config));

    otInstance *inst = esp_openthread_get_instance();
    if (esp_openthread_lock_acquire(pdMS_TO_TICKS(5000))) {
        otLinkSetEnabled(inst, true);
        esp_openthread_lock_release();
    }
    ESP_LOGI(TAG, "OpenThread link up (scan-only, device never joins)");

    esp_openthread_launch_mainloop();
    vTaskDelete(NULL);
}

void thread_scan_init(void)
{
    s_scan_done = xSemaphoreCreateBinary();
    configASSERT(s_scan_done);
    xTaskCreate(ot_task, "ot_main", OT_TASK_STACK_SIZE, NULL, 5, NULL);
}

esp_err_t thread_scan_run(thread_scan_result_t *out)
{
    out->nets = NULL;
    out->count = 0;

    otInstance *inst = NULL;
    for (int i = 0; i < 100; i++) {
        inst = esp_openthread_get_instance();
        if (inst != NULL) {
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    if (inst == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    xSemaphoreTake(s_scan_done, 0);
    s_net_count = 0;

    if (!esp_openthread_lock_acquire(pdMS_TO_TICKS(1000))) {
        return ESP_ERR_TIMEOUT;
    }
    otError err = otLinkActiveScan(inst, THREAD_CHANNEL_MASK, THREAD_SCAN_DURATION_MS, active_scan_cb, NULL);
    esp_openthread_lock_release();
    if (err != OT_ERROR_NONE) {
        ESP_LOGW(TAG, "otLinkActiveScan failed: %d", (int)err);
        return ESP_FAIL;
    }
    if (xSemaphoreTake(s_scan_done, pdMS_TO_TICKS(THREAD_SCAN_TIMEOUT_MS)) != pdTRUE) {
        ESP_LOGW(TAG, "active scan timed out");
        return ESP_ERR_TIMEOUT;
    }

    out->nets = calloc(s_net_count ? s_net_count : 1, sizeof(thread_net_t));
    if (out->nets == NULL) {
        return ESP_ERR_NO_MEM;
    }
    memcpy(out->nets, s_nets, s_net_count * sizeof(thread_net_t));
    out->count = s_net_count;
    return ESP_OK;
}
