/*
 * udpecho.c
 *
 * UDP Echo Server using LwIP Netconn API on FreeRTOS (CMSIS-RTOS V2).
 * Listens on UDP port 7 and echoes every received datagram back to its sender.
 */
#include "lwip/opt.h"

#if LWIP_NETCONN && LWIP_UDP

#include <string.h>
#include "lwip/api.h"
#include "lwip/sys.h"
#include "lwip/ip_addr.h"
#include "lwip/pbuf.h"
#include "cmsis_os2.h"
#include "rtg_main.h"
#include "udpecho.h"

#define UDPECHO_PORT            7U
#define UDPECHO_THREAD_PRIO     osPriorityAboveNormal
#define UDPECHO_LOG_BUF_SIZE    128U

static void udpecho_thread(void *arg)
{
	struct netconn *conn;
	struct netbuf *rx_buf;
	struct netbuf *tx_buf;
	err_t err;
	char msg[UDPECHO_LOG_BUF_SIZE];
	char ip_str[16];

	LWIP_UNUSED_ARG(arg);

	conn = netconn_new(NETCONN_UDP);
	if (conn == NULL) {
		RTG_PRINTF("udpecho: netconn_new failed\r\n");
		osThreadExit();
		return;
	}

	err = netconn_bind(conn, IP_ADDR_ANY, UDPECHO_PORT);
	if (err != ERR_OK) {
		RTG_PRINTF("udpecho: netconn_bind failed (%d)\r\n", (int)err);
		netconn_delete(conn);
		osThreadExit();
		return;
	}

	RTG_PRINTF("udpecho: listening on UDP port %u\r\n", (unsigned int)UDPECHO_PORT);

	for (;;) {
		err = netconn_recv(conn, &rx_buf);
		if (err == ERR_OK) {
			u16_t tot_len = rx_buf->p->tot_len;
			u16_t copy_len = (tot_len < (UDPECHO_LOG_BUF_SIZE - 1U)) ? tot_len : (UDPECHO_LOG_BUF_SIZE - 1U);

			netbuf_copy(rx_buf, msg, copy_len);
			msg[copy_len] = '\0';
			ip4addr_ntoa_r(ip_2_ip4(netbuf_fromaddr(rx_buf)), ip_str, sizeof(ip_str));

			RTG_PRINTF("UDP RX from %s:%u (%u B): %s\r\n",
				ip_str,
				(unsigned int)netbuf_fromport(rx_buf),
				(unsigned int)tot_len,
				msg);

			/* Allocate TX netbuf from non-cacheable LwIP RAM heap (0x20048000) for D-Cache safe DMA TX */
			tx_buf = netbuf_new();
			if (tx_buf != NULL) {
				if (netbuf_alloc(tx_buf, tot_len) != NULL) {
					if (pbuf_copy(tx_buf->p, rx_buf->p) == ERR_OK) {
						err = netconn_sendto(conn, tx_buf, netbuf_fromaddr(rx_buf), netbuf_fromport(rx_buf));
						if (err != ERR_OK) {
							RTG_PRINTF("udpecho: netconn_sendto failed (%d)\r\n", (int)err);
						}
					}
				}
				netbuf_delete(tx_buf);
			}

			netbuf_delete(rx_buf);
		}
	}
}

void udpecho_init(void)
{
	sys_thread_new("udpecho", udpecho_thread, NULL, DEFAULT_THREAD_STACKSIZE, (int)UDPECHO_THREAD_PRIO);
}

#endif /* LWIP_NETCONN && LWIP_UDP */
