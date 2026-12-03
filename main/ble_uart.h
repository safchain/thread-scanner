#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* Start BLE: advertise as "thread-scanner" with a Nordic UART Service (NUS).
 * JSONL lines are pushed as notifications on the NUS TX characteristic. */
void ble_uart_init(void);

/* Push one JSONL line (without trailing newline) to the connected BLE client,
 * chunked to the negotiated MTU. No-op when no client is connected. */
void ble_uart_send(const char *line);

#ifdef __cplusplus
}
#endif
