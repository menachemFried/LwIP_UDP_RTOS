/*
 * event_packet.h
 *
 * Binary 100-byte UDP EventPacket contract (shared with PC Qt CityDispatchSender)
 * and CMSIS-RTOS v2 Event Memory Pool interface.
 */

#ifndef INC_EVENT_PACKET_H_
#define INC_EVENT_PACKET_H_

#include <stdint.h>
#include <stdbool.h>

/* Binary packet layout constants */
#define EVENT_PACKET_SIZE           100U
#define EVENT_ADDRESS_MAX_LEN       80U
#define EVENT_PADDING_WORDS         9U
#define EVENT_PADDING_VALUE         0xFFFFU

/* Number of 100-byte blocks pre-allocated in static SRAM for eventMemPool (160 KB out of 320 KB SRAM) */
#define EVENT_MEM_POOL_BLOCKS       1600U

/* Department IDs (byte 0 of EventPacket_t) */
typedef enum {
    DEPT_POLICE      = 1U,
    DEPT_FIRE        = 2U,
    DEPT_AMBULANCE   = 3U,
    DEPT_MAINTENANCE = 4U
} DepartmentId_t;

#define DEPT_COUNT                  4U

/* Severity IDs (byte 1 of EventPacket_t: 1 = highest priority) */
typedef enum {
    SEV_CRITICAL = 1U,
    SEV_WARNING  = 2U,
    SEV_NOTICE   = 3U
} SeverityId_t;

#define SEV_COUNT                   3U

/*
 * Exact 100-byte wire format (1-byte packed, zero hidden compiler padding):
 *   Offset  0     (1 B) : department (1..4)
 *   Offset  1     (1 B) : severity   (1..3)
 *   Offset  2..81 (80 B): address    (ASCII, NUL-padded)
 *   Offset 82..99 (18 B): padding    (9 x 0xFFFF)
 */
#pragma pack(push, 1)
typedef struct {
    uint8_t  department;
    uint8_t  severity;
    char     address[EVENT_ADDRESS_MAX_LEN];
    uint16_t padding[EVENT_PADDING_WORDS];
} EventPacket_t;
#pragma pack(pop)

/* Compile-time guarantee that EventPacket_t is strictly 100 bytes */
_Static_assert(sizeof(EventPacket_t) == EVENT_PACKET_SIZE, "EventPacket_t must be exactly 100 bytes!");

/* Human-readable helpers for UART logs and CLI */
static inline const char *Event_GetDeptName(uint8_t dept)
{
    switch (dept) {
    case DEPT_POLICE:      return "Police";
    case DEPT_FIRE:        return "Fire";
    case DEPT_AMBULANCE:   return "Ambulance";
    case DEPT_MAINTENANCE: return "Maintenance";
    default:               return "Unknown";
    }
}

static inline const char *Event_GetSeverityName(uint8_t sev)
{
    switch (sev) {
    case SEV_CRITICAL: return "CRITICAL";
    case SEV_WARNING:  return "WARNING";
    case SEV_NOTICE:   return "NOTICE";
    default:           return "UNKNOWN";
    }
}

/*
 * Event Memory Pool API:
 * Encapsulating Alloc/Free in 3 tiny functions keeps UdpRxTask & FinishTask clean
 * (and in a native FreeRTOS project without CMSIS v2, only these 3 functions change!).
 */
void           EventPool_Init(void);
EventPacket_t *EventPool_Alloc(void);
void           EventPool_Free(EventPacket_t *pkt);
uint32_t       EventPool_GetFreeCount(void);

#endif /* INC_EVENT_PACKET_H_ */
