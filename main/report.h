#pragma once

#include <stdint.h>

#include "thread_scan.h"
#include "wifi_scan.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Build one unformatted JSON line (no trailing newline). Caller frees. */
char *report_build_json(uint32_t uptime_ms, const wifi_scan_result_t *wifi, const thread_scan_result_t *thread);

#ifdef __cplusplus
}
#endif
