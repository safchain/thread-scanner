#include "usb_jsonl.h"

#include <string.h>

#include "driver/usb_serial_jtag.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"

static const char *TAG = "usb_jsonl";

void usb_jsonl_init(void)
{
    usb_serial_jtag_driver_config_t cfg = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    cfg.tx_buffer_size = 2048;
    cfg.rx_buffer_size = 256;
    ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&cfg));
    ESP_LOGI(TAG, "USB-Serial/JTAG CDC port ready (JSONL stream)");
}

esp_err_t usb_jsonl_write_line(const char *line)
{
    size_t len = strlen(line);
    int written = usb_serial_jtag_write_bytes(line, len, pdMS_TO_TICKS(100));
    if (written < 0) {
        return ESP_FAIL;
    }
    if ((size_t)written < len) {
        return ESP_ERR_TIMEOUT;
    }
    usb_serial_jtag_write_bytes("\n", 1, pdMS_TO_TICKS(100));
    usb_serial_jtag_wait_tx_done(pdMS_TO_TICKS(200));
    return ESP_OK;
}

bool usb_jsonl_is_connected(void)
{
    return usb_serial_jtag_is_connected();
}
