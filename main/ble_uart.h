#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Start BLE: advertise as "Hevea Probe" with a Nordic UART Service (NUS).
 * JSONL lines are pushed as notifications on the NUS TX characteristic. */
void ble_uart_init(void);

/* Push one JSONL line (without trailing newline) to the connected BLE client,
 * chunked to the negotiated MTU. No-op when no client is connected. */
void ble_uart_send(const char *line);

/* Optional callback receiving BLE status as JSON lines, e.g.
 * {"type":"ble","event":"advertising","device":"Hevea Probe"}.
 * Events: init_failed, advertising, connected, disconnected. */
typedef void (*ble_uart_status_cb_t)(const char *json_line);
void ble_uart_set_status_cb(ble_uart_status_cb_t cb);

/* True when a BLE client is currently connected. */
bool ble_uart_is_connected(void);

#ifdef __cplusplus
}
#endif
