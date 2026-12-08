/*
 * dispatch_core.h
 *
 * 4-Department Priority Dispatch Pipeline using 100% CMSIS-RTOS v2 API:
 *   Task 1 (DispatcherTask) -> 3 Priority Queues + newEventSem
 *   Task 2 (Dept_Task[4])   -> freeUnitsSem AND newEventSem -> Crit > Warn > Notice -> selectedQueue
 *   Task 3 (Fleet_Task[4])  -> Assign free unit slot -> UartLog -> osTimerStart(DEPT_MISSION_TIME_MS, osTimerOnce)
 *   Timer  (Tmr Svc)        -> finishQueue (timeout=0) + free slot + osSemaphoreRelease(freeUnitsSem)
 *   Task 4 (FinishTask)     -> Per-department counters + EventPool_Free
 */

#ifndef INC_DISPATCH_CORE_H_
#define INC_DISPATCH_CORE_H_

#include <stdint.h>
#include <stdbool.h>

/* Number of vehicles/workers (N) per department — change this single value to scale fleet size! */
#define DEPT_UNITS_COUNT        10U

/* Depth of each per-severity hardware queue (Critical, Warning, Notice) per department */
#define DEPT_PRIO_QUEUE_LEN     260U

/* Simulated mission handling duration per dispatched unit (in RTOS ticks / ms) */
#define DEPT_MISSION_TIME_MS    150U

/* Create all 4 departments' queues, counting semaphores, one-shot timers, and worker tasks */
void Dispatch_Init(void);

/* Toggle live per-dispatch UART log lines ON/OFF (returns new state: true = ON) */
bool Dispatch_ToggleVerboseLog(void);

#endif /* INC_DISPATCH_CORE_H_ */
