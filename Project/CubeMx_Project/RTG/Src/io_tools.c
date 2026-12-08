/*
 * io_tools.c
 *
 * Safe stdio retargeting (__io_putchar, _write) overriding weak stubs in Core/Src/syscalls.c.
 * Routes any standard C printf/putchar output through the UartLog Gatekeeper so it never
 * collides with USART3 TX DMA.
 */
#include "uart_log.h"
#include <stddef.h>
#include <stdint.h>

int __io_putchar(int ch)
{
	char c = (char)ch;
	UartLog_WriteRaw(&c, 1U);
	return ch;
}

int _write(int file, char *ptr, int len)
{
	(void)file;
	if ((ptr != NULL) && (len > 0)) {
		UartLog_WriteRaw(ptr, (uint16_t)len);
	}
	return len;
}
