#pragma once

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint16_t pan_id;
    uint8_t  ext_pan_id[8];
    uint8_t  coordinator[8];
    uint8_t  channel;
    int8_t   rssi;
    uint8_t  lqi;
} thread_net_t;

typedef struct {
    thread_net_t *nets;
    size_t        count;
} thread_scan_result_t;

/* Start the OpenThread stack (link layer only; the device never joins). */
void thread_scan_init(void);

/* Run one active scan over channels 11-26. Caller frees out->nets. */
esp_err_t thread_scan_run(thread_scan_result_t *out);

#ifdef __cplusplus
}
#endif
