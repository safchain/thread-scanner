#include <stdlib.h>

#include "esp_err.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_vfs_eventfd.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"

#include "ble_uart.h"
#include "report.h"
#include "thread_scan.h"
#include "usb_jsonl.h"
#include "wifi_scan.h"

#define SCAN_PERIOD_MS        5000
#define SCANNER_TASK_STACK    8192

static const char *TAG = "app_main";

/* mirror BLE status events onto the USB JSONL stream */
static void ble_status_to_usb(const char *line)
{
    usb_jsonl_write_line(line);
}

static void scanner_task(void *arg)
{
    (void)arg;
    TickType_t last_wake = xTaskGetTickCount();
    while (1) {
        /* Scan only while a client is attached: a USB host on the CDC port or
         * a connected BLE client. Otherwise just poll every 500 ms. */
        if (!usb_jsonl_is_connected() && !ble_uart_is_connected()) {
            last_wake = xTaskGetTickCount();
            vTaskDelay(pdMS_TO_TICKS(500));
            continue;
        }
        wifi_scan_result_t wifi = {0};
        thread_scan_result_t thread = {0};

        esp_err_t wifi_err = wifi_scan_run(&wifi);
        esp_err_t thread_err = thread_scan_run(&thread);
        if (wifi_err != ESP_OK) {
            ESP_LOGW(TAG, "WiFi scan failed: %s", esp_err_to_name(wifi_err));
        }
        if (thread_err != ESP_OK) {
            ESP_LOGW(TAG, "Thread scan failed: %s", esp_err_to_name(thread_err));
        }

        char *line = report_build_json((uint32_t)(esp_timer_get_time() / 1000), &wifi, &thread);
        if (line != NULL) {
            usb_jsonl_write_line(line);
            ble_uart_send(line);
            free(line);
        }
        free(wifi.aps);
        free(thread.nets);
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(SCAN_PERIOD_MS));
    }
}

void app_main(void)
{
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    ESP_ERROR_CHECK(esp_netif_init());
    esp_vfs_eventfd_config_t eventfd_config = { .max_fds = 3 };
    ESP_ERROR_CHECK(esp_vfs_eventfd_register(&eventfd_config));

    usb_jsonl_init();
    /* announce ourselves on the stream right away, so watching the USB port
     * proves the firmware booted even if a later init step aborts */
    usb_jsonl_write_line("{\"type\":\"boot\",\"device\":\"Hevea Probe\",\"outputs\":[\"usb\",\"ble\"]}");
    ble_uart_set_status_cb(ble_status_to_usb);
    ble_uart_init();
    wifi_scan_init();
    thread_scan_init();

    xTaskCreate(scanner_task, "scanner", SCANNER_TASK_STACK, NULL, 5, NULL);
    ESP_LOGI(TAG, "Hevea Probe up: one JSONL line every %d ms on USB CDC and BLE NUS", SCAN_PERIOD_MS);
}
