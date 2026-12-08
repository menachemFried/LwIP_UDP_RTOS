/*
 * rtg_main.c
 *
 * System initialization (Memory Pools, SystemView) and StartDefaultTask
 * (LwIP startup + Heartbeat LED).
 */
#include <stdio.h>
#include "main.h"
#include "FreeRTOS.h"
#include "task.h"
#include "cmsis_os2.h"
#include "lwip.h"
#include "rtg_main.h"
#include "event_packet.h"
#include "udp_rx.h"
#include "dispatch_core.h"

#if (USE_SEGGER_SW == 1)
volatile uint8_t sysview_init = 0;
#endif

void rtg_main(void)
{
	/* Initialize Memory Pools and 4-Department Dispatch Pipeline before tasks start */
	UartLog_Init();
	EventPool_Init();
	Dispatch_Init();

	/* Before the scheduler runs, UartLog_Printf safely transmits in polling mode */
	RTG_PRINTF("\r\n=== City Dispatch Simulation Booting ===\r\n");

#if (USE_SEGGER_SW == 1)
	/* Initialize SEGGER SystemView before tasks are created in MX_FREERTOS_Init() */
	SEGGER_SYSVIEW_Conf();
	sysview_init = 1;
#endif
}

/*
 * Overrides __weak StartDefaultTask generated in Core/Src/freertos.c:
 * 1. Turns on Blue LED (LD2) to indicate scheduler is running.
 * 2. Initializes LwIP TCP/IP stack and UDP listener.
 * 3. Continues forever as the Heartbeat task (blinking Green LED LD1 every 500 ms).
 */
void StartDefaultTask(void *argument)
{
	(void)argument;
	char ip_str[16];

	HAL_GPIO_WritePin(LD2_GPIO_Port, LD2_Pin, GPIO_PIN_SET);

	MX_LWIP_Init();

	ip4addr_ntoa_r(netif_ip4_addr(&gnetif), ip_str, sizeof(ip_str));
	RTG_PRINTF("LwIP initialized. Static IP: %s\r\n", ip_str);
	RTG_PRINTF("UART3 TX DMA Gatekeeper active (0%% CPU wait).\r\n");

	UdpRx_Start();

#if (USE_SEGGER_SW == 1)
	// Wait until the SystemView host application starts Record mode so no messages are lost.
	while (SEGGER_SYSVIEW_IsStarted() == 0);
#endif



	/* Heartbeat loop: blinks Green LED (LD1) every 500ms to prove RTOS responsiveness */
	for (;;) {
		HAL_GPIO_TogglePin(LD1_GPIO_Port, LD1_Pin);
		osDelay(500U);
	}
}
