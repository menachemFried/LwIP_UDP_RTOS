/*
 * rtg_main.h
 *
 * Application entry point and non-blocking logging macro.
 * Called from MX_FREERTOS_Init() (USER CODE BEGIN Init) in Core/Src/freertos.c.
 */

#ifndef INC_RTG_MAIN_H_
#define INC_RTG_MAIN_H_

#include <stdio.h>
#include <stdint.h>
#include "FreeRTOS.h"
#include "cmsis_os2.h"
#include "uart_log.h"

#if (USE_SEGGER_SW == 1)
	#include "SEGGER_SYSVIEW.h"
	extern volatile uint8_t sysview_init;
#endif

/* Route all RTG_PRINTF calls through our non-blocking DMA logger (plus SystemView) */
#define RTG_PRINTF(...)    UartLog_Printf(__VA_ARGS__)

void rtg_main(void);

#endif /* INC_RTG_MAIN_H_ */
