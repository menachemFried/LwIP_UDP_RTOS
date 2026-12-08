/*
 * uart_log.h
 *
 * Non-blocking UART3 TX logger using ST's stm_queue circular byte buffer + Normal DMA.
 *   - All tasks append raw text bytes into the circular buffer (elementSize = 1, no per-msg headers).
 *   - Single Gatekeeper task (StartUartTxTask) senses the maximum contiguous slice
 *     (from read pointer to write pointer, or read pointer to end-of-buffer then 0 to write pointer),
 *     transmits it via DMA, and removes those bytes ONLY after DMA completion.
 */

#ifndef INC_UART_LOG_H_
#define INC_UART_LOG_H_

#include <stdint.h>

/* Maximum characters formatted in a single UartLog_Printf / CLI line call (including NUL) */
#define UART_LOG_MAX_LEN        160U

/* Size of the 32-byte-aligned circular TX byte buffer in static SRAM (12 KB) */
#define UART_LOG_RING_SIZE      12288U

/* Initialize the stm_queue circular buffer, mutex, and data-ready semaphore (before osKernelStart) */
void UartLog_Init(void);

/* Append a NUL-terminated string to the circular TX buffer (timeout = 0, never blocks real-time tasks) */
void UartLog_Send(const char *str);

/* Append a NUL-terminated string with bounded wait (used by interactive CLI so 'stats' lines never drop) */
void UartLog_SendWait(const char *str, uint32_t timeoutMs);

/* Append a raw byte buffer of known length (used by _write stdio retargeting) */
void UartLog_WriteRaw(const char *buf, uint16_t len);

/* Format text and append into the circular TX buffer (timeout = 0) */
void UartLog_Printf(const char *fmt, ...);

/* Diagnostics for CLI stats/clear: number of log messages dropped if circular buffer was full */
uint32_t UartLog_GetDroppedCount(void);
void     UartLog_ResetDroppedCount(void);

/* Diagnostics for CLI stats: free bytes currently available in the circular TX buffer */
uint32_t UartLog_GetFreeBytes(void);

#endif /* INC_UART_LOG_H_ */
