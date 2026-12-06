# מסמך תכנון מערכת (Design) — City Dispatch על STM32 ו-CMSIS-RTOS v2

מסמך זה מסכם את הארכיטקטורה הסופית של צד הכרטיס (**NUCLEO-F756ZG**) עם **FreeRTOS (CMSIS v2)** ו-**LwIP UDP**, לפי **אופציה א' (ניהול זמני הפועלים באמצעות טיימרי מערכת ההפעלה `osTimerOnce`, ללא `Busy-Wait`)**.

---

## 1. מבט-על של כל המערכת

המערכת בנויה משני מסלולים נקיים:
1. **מסלול האירועים:** קליטת חבילות UDP של 100 בתים מה-PC ← הקצאת מגירה מ-`osMemoryPool` ← מיון במוקדן ל-4 המחלקות לפי חומרה ← הפעלת טיימר `300ms` לכל רכב/פועל שיצא למשימה ← ספירת משימות גמורות ושחרור הזיכרון.
2. **מסלול ה-UART והבקרה:** קליטה ב-DMA מעגלי אל **FreeRTOS-CLI** (להצגת מוני המחלקות), ושידור מסודר החוצה דרך טאסק שער יחיד (**UartTxTask**) ב-DMA רגיל.

```mermaid
flowchart TD
    PC["PC Qt Client - UDP 100B Packets"] -->|Ethernet LwIP| UdpRx["UdpRxTask"]
    UdpRx -->|osMemoryPoolAlloc + dispatcherInQueue| Disp["Task 1: DispatcherTask"]

    Disp -->|Dept 1| D1["Police Subsystem"]
    Disp -->|Dept 2| D2["Fire Subsystem"]
    Disp -->|Dept 3| D3["Ambulance Subsystem"]
    Disp -->|Dept 4| D4["Maintenance Subsystem"]

    D1 -->|finishQueue| Fin["Task 4: FinishTask - Counters + osMemoryPoolFree"]
    D2 -->|finishQueue| Fin
    D3 -->|finishQueue| Fin
    D4 -->|finishQueue| Fin

    YAT_RX["PC Terminal RX - Circular DMA + Idle IRQ"] --> CLI["UartCliTask - FreeRTOS-CLI"]
    CLI -.->|Read Counters| Fin
    CLI -->|uartTxQueue| UartTx["UartTxTask - Normal DMA"]
    D1 -.->|uartTxQueue| UartTx
    D2 -.->|uartTxQueue| UartTx
    D3 -.->|uartTxQueue| UartTx
    D4 -.->|uartTxQueue| UartTx
    UartTx --> YAT_TX["PC Terminal Display - YAT"]
```

*הערה:* שינוי קצב שליחת האירועים במקשי `+` ו-`-` (`10 ms`) מבוצע בצד ה-**PC (בתוכנית ה-Qt)**.

---

## 2. מבנה פנימי של מחלקה בודדת (משוכפל × 4 מחלקות)

כל מחלקה (`Police`, `Fire`, `Ambulance`, `Maintenance`) מנהלת `N` רכבים/פועלים (למשל `N = 3` או `N = 10` או יותר, מוגדר בקבוע `#define`) באמצעות סמפור פועלים פנויים ומערך טיימרים חד-פעמיים (`osTimerOnce`):

```mermaid
flowchart TD
    T1["Task 1: DispatcherTask"]

    subgraph PrioQueues ["3 תורי החומרה של המחלקה - צוברים הודעות בעומס"]
        QCrit["Critical Queue"]
        QWarn["Warning Queue"]
        QNot["Notice Queue"]
    end

    SemNew(("newEventSem - מתחיל מ-0"))
    SemFree(("freeUnitsSem - מתחיל מ-N פועלים פנויים"))

    T2["Task 2: DeptTask - מחכה לפועל פנוי ואז להודעה, ובוחר לפי חומרה"]
    QSel["Selected Queue - גודל N"]
    T3["Task 3: FleetTask - משבץ לתא פנוי, שולח שורת לוג ומפעיל osTimerStart 300ms"]

    Timers["N x osTimerOnce - מנוהלים ע״י Tmr Svc של מערכת ההפעלה"]

    QFin["finishQueue - משותף לכל 4 המחלקות"]
    T4["Task 4: FinishTask - מעדכן מונה מחלקה ומשחרר זיכרון"]

    T1 -->|"1. מכניס לתור המתאים"| PrioQueues
    T1 -->|"2. מוסיף 1+"| SemNew

    SemFree -->|"שינה א: יש פועל פנוי?"| T2
    SemNew -->|"שינה ב: יש הודעה?"| T2
    PrioQueues -->|"שליפה מיידית timeout=0"| T2

    T2 --> QSel
    QSel -->|"שינה על התור"| T3
    T3 -->|"osTimerStart 300ms - לא חוסם"| Timers

    Timers -->|"בסיום 300ms: שליחה עם timeout=0"| QFin
    Timers -->|"בסיום 300ms: החזרת 1+ פועל פנוי"| SemFree
    QFin --> T4
```

### על איזו פונקציה כל טאסק נכנס לישון (Blocking)?
- **`Task 1 (DispatcherTask)`:** ישן על `osMessageQueueGet(dispatcherInQueue, osWaitForever)`.
- **`Task 2 (DeptTask)`:** ישן על `osSemaphoreAcquire(freeUnitsSem)` ואחריו `osSemaphoreAcquire(newEventSem)` (תנאי `AND`: יש גם פועל פנוי וגם הודעה ממתינה). כל עוד כל הפועלים תפוסים — ההודעות מצטברות ב-3 תורי החומרה כך ש-`Critical` חדש עוקף `Warning` ו-`Notice` ישנים.
- **`Task 3 (FleetTask)`:** ישן על `osMessageQueueGet(selectedQueue, osWaitForever)` בלבד. מובטח שלכל הודעה שמגיעה אליו כבר שוריין פועל פנוי. הוא מפעיל `osTimerStart(300)` וחוזר מיד לישון כדי שיוכל לשגר פועלים נוספים ללא המתנה.
- **פונקציית ה-Callback של הטיימר (`Tmr Svc`):** רצה למיקרו-שניות בודדות ללא חסימה (`timeout = 0`): מעבירה את המצביע ל-`finishQueue`, מסמנת `slot->busy = false`, ומשחררת `+1` ל-`freeUnitsSem`.
- **`Task 4 (FinishTask)`:** ישן על `osMessageQueueGet(finishQueue, osWaitForever)`.

---

## 3. מחזור החיים של הזיכרון לאירוע בודד (`osMemoryPool`)

חבילת 100 הבתים מוקצית פעם אחת בלבד בקליטה מהרשת, ובכל התורים במערכת עובר **רק מצביע בן 4 בתים (`EventPacket_t *`)**:

```mermaid
sequenceDiagram
    participant Net as UdpRxTask
    participant Pool as osMemoryPool
    participant T1 as Task 1 - Dispatcher
    participant T2 as Task 2 - DeptTask
    participant T3 as Task 3 - FleetTask
    participant Tmr as osTimer Callback
    participant T4 as Task 4 - FinishTask

    Net->>Pool: osMemoryPoolAlloc() -> ptr
    Note over Net: העתקת 100 בתים מ-LwIP לתוך ptr
    Net->>T1: dispatcherInQueue (ptr)
    T1->>T2: Crit/Warn/Notice Queue (ptr) + newEventSem
    Note over T2: ממתין ל-freeUnitsSem ואז שולף לפי חומרה
    T2->>T3: selectedQueue (ptr)
    Note over T3: הדפסה ל-uartTxQueue + osTimerStart(300ms)
    Tmr->>T4: בתום 300ms -> finishQueue (ptr) + שחרור freeUnitsSem
    Note over T4: קידום מונה המחלקה
    T4->>Pool: osMemoryPoolFree(ptr)
```

---

## 4. ריכוז הטאסקים וסדרי העדיפויות (`CMSIS v2`)

| שם הטאסק | כמות | עדיפות (`osPriority_t`) | תפקיד מרכזי |
|---|---|---|---|
| `Tmr Svc` (של FreeRTOS) | 1 *(מובנה)* | **`40` (`osPriorityHigh`)** | מריץ את ה-Callbacks הקצרים של טיימרי ה-`300ms` בדיוק בזמן. |
| `UdpRxTask` | 1 | `osPriorityAboveNormal1` | קולט חבילת 100 בתים מ-LwIP, מקצה מגירה מ-`eventMemPool` ושולח ל-`dispatcherInQueue`. |
| `DispatcherTask` (Task 1) | 1 | `osPriorityAboveNormal` | ממיין כל אירוע ל-3 תורי החומרה של המחלקה המתאימה ומעלה את `newEventSem`. |
| `DeptTask` (Task 2) | 4 | `osPriorityNormal1` | אחד לכל מחלקה. משדך פועל פנוי להודעה החמורה ביותר ושולח ל-`selectedQueue`. |
| `FleetTask` (Task 3) | 4 | `osPriorityNormal1` | אחד לכל מחלקה. תופס תא פנוי, שולח לוג יציאה ומפעיל `osTimerStart(300)`. |
| `FinishTask` (Task 4) | 1 | `osPriorityNormal` | קורא מ-`finishQueue`, מקדם מונה מחלקה ומשחרר את הבלוק ב-`osMemoryPoolFree`. |
| `UartTxTask` | 1 | `osPriorityNormal` | שולף הודעות טקסט מ-`uartTxQueue` ומשדר ב-UART TX עם DMA רגיל. |
| `UartCliTask` | 1 | `osPriorityNormal` | קולט מ-UART RX (DMA מעגלי + `ReceiveToIdle`) ומפעיל **FreeRTOS-CLI** להדפסת המונים. |
| `HeartbeatTask` | 1 | `osPriorityBelowNormal` | מהבהב לד כל `500 ms` עם `osDelay(500)` (בתוך `defaultTask` אחרי `MX_LWIP_Init`). |

**סה"כ טאסקי אפליקציה:** 14 טאסקים בלבד (ללא תלות בכמות הפועלים `N` בכל מחלקה!).

---

## 5. הגדרות קריטיות ב-CubeMX (כדי שהכול יעבוד חלק)

בלשונית **`FreeRTOS -> Config parameters`** ב-CubeMX חשוב לעדכן 3 ערכים שקשורים ישירות ל-Design שלנו:

1. **`TOTAL_HEAP_SIZE`**: להגדיל מ-`49152` ל-**`65536` (`64 KB`)** או **`81920` (`80 KB`)** (כדי להכיל בנוחות את `eventMemPool` בעומס, התורים, הטיימרים והטאסקים).
2. **`TIMER_TASK_PRIORITY`**: לשנות מברירת המחדל הנמוכה של CubeMX (`2`!) אל **`40`** (`osPriorityHigh`) — אחרת `Tmr Svc` יישאר בעדיפות נמוכה מכל שאר הטאסקים והטיימרים של ה-`300ms` יתעכבו!
3. **`TIMER_QUEUE_LENGTH`**: להגדיל מ-`10` ל-**`32`** או **`64`** — כדי שגם אם נשגר עשרות רכבים ברצף מהיר, תור הפקודות הפנימי של הטיימרים לא יתמלא.
4. **בכל ה-Counting Semaphores של `newEventSem`:** לוודא שהערך ההתחלתי (**Initial Count**) הוא **`0`** (ואילו ב-`freeUnitsSem` הערך ההתחלתי הוא **`N`**, כמספר הפועלים במחלקה).

---

## 6. ראשי פרקים לתת-מערכת ה-UART (לשלב המימוש)

1. **קליטה (`UART RX`):** `HAL_UARTEx_ReceiveToIdle_DMA` במצב **Circular DMA** שמעיר את `UartCliTask` בסיום שורה/הפסקה.
2. **פענוח (`FreeRTOS-CLI`):** פקודה להדפסת מוני 4 המחלקות (ומונה חבילות שנזרקו אם המאגר התמלא בעומס קיצוני).
3. **שידור (`UART TX`):** `UartTxTask` שולף מ-`uartTxQueue`, קורא ל-`HAL_UART_Transmit_DMA` במצב **Normal DMA**, וממתין על סמפור בינארי מ-`HAL_UART_TxCpltCallback` לפני השורה הבאה.
