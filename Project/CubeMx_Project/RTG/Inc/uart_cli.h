/*
 * uart_cli.h
 *
 * USART3 RX Circular DMA + ReceiveToIdle + FreeRTOS-CLI command console.
 */

#ifndef INC_UART_CLI_H_
#define INC_UART_CLI_H_

#include <stddef.h>
#include <stdint.h>
#include "FreeRTOS.h"

/*
 * Hooks implemented by the Dispatch subsystem (dispatch_core.c) to populate live
 * per-department counters and reset statistics inside the 'stats' / 'clear' CLI commands.
 */
BaseType_t UartCli_FormatDeptRow(uint32_t stepIdx, char *buf, size_t bufLen);
void       UartCli_ResetStatsHook(void);

#endif /* INC_UART_CLI_H_ */
