#pragma once

#include <stdbool.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Install the USB-Serial/JTAG CDC driver on the onboard USB port. */
void usb_jsonl_init(void);

/* Write one JSON object followed by '\n' to the USB CDC port. */
esp_err_t usb_jsonl_write_line(const char *line);

/* True when a USB host is attached (the port receives SOF packets),
 * i.e. the cable is plugged into a powered host. */
bool usb_jsonl_is_connected(void);

#ifdef __cplusplus
}
#endif
