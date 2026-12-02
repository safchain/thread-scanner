#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Install the USB-Serial/JTAG CDC driver on the onboard USB port. */
void usb_jsonl_init(void);

/* Write one JSON object followed by '\n' to the USB CDC port. */
esp_err_t usb_jsonl_write_line(const char *line);

#ifdef __cplusplus
}
#endif
