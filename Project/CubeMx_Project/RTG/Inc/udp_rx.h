/*
 * udp_rx.h
 *
 * LwIP Netconn UDP receiver task (Port 7) + 100-byte packet validation.
 */

#ifndef INC_UDP_RX_H_
#define INC_UDP_RX_H_

#include <stdint.h>

/* Matches default port in PC Qt CityDispatchSender */
#define DISPATCH_UDP_PORT       7U

typedef struct {
    uint32_t validPackets;
    uint32_t invalidPackets;
    uint32_t droppedPoolFull;
    uint32_t droppedQueueFull;
} UdpRxStats_t;

/* Spawn UdpRxTask (call from StartDefaultTask AFTER MX_LWIP_Init completes) */
void UdpRx_Start(void);

/* Read snapshot of UDP RX counters (for CLI 'stats') */
void UdpRx_GetStats(UdpRxStats_t *outStats);

/* Reset UDP RX counters (for CLI 'clear') */
void UdpRx_ResetStats(void);

#endif /* INC_UDP_RX_H_ */
