/*
 * utilities_common.h
 *
 * Minimal standalone definitions required by ST's unmodified stm_queue.c
 * without pulling in BLE/WPAN app_conf.h dependencies.
 */

#ifndef UTILITIES_COMMON_H
#define UTILITIES_COMMON_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stddef.h>
#include <string.h>

#ifndef FALSE
#define FALSE                   0
#endif

#ifndef TRUE
#define TRUE                    (!0)
#endif

#ifndef MIN
#define MIN(x, y)               (((x) < (y)) ? (x) : (y))
#endif

#ifndef MAX
#define MAX(x, y)               (((x) > (y)) ? (x) : (y))
#endif

#ifdef __cplusplus
}
#endif

#endif /* UTILITIES_COMMON_H */
