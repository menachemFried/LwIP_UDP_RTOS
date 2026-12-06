#ifndef EVENTPACKET_H
#define EVENTPACKET_H

#include <QRandomGenerator>
#include <QString>
#include <cstdint>
#include <cstdio>

constexpr int EVENT_PACKET_SIZE = 100;

// אריזה צפופה של 1 בית (ללא רווחי יישור נסתרים מהקומפיילר)
#pragma pack(push, 1)
struct EventPacket
{
    uint8_t  department;   // בית 0: 1=Police, 2=Fire, 3=Ambulance, 4=Maintenance
    uint8_t  severity;     // בית 1: 1=Critical, 2=Warning, 3=Notice
    char     address[80];  // בתים 2..81: כתובת ASCII מרופדת באפסים ('\0')
    uint16_t padding[9];   // בתים 82..99: 9 מילים של 0xFFFF (סה"כ 18 בתים)
};
#pragma pack(pop)

// אימות בזמן קומפילציה שהגודל הוא בדיוק 100 בתים
static_assert(sizeof(EventPacket) == 100, "EventPacket must be exactly 100 bytes!");

// המרת מספרי המחלקה והחומרה לשמות קריאים עבור הטבלה והלוג
inline QString departmentName(uint8_t dept)
{
    switch (dept) {
    case 1:  return "Police";
    case 2:  return "Fire";
    case 3:  return "Ambulance";
    case 4:  return "Maintenance";
    default: return "Unknown";
    }
}

inline QString severityName(uint8_t sev)
{
    switch (sev) {
    case 1:  return "Critical";
    case 2:  return "Warning";
    case 3:  return "Notice";
    default: return "Unknown";
    }
}

// הגרלת הודעה רנדומלית מלאה (100 בתים)
inline EventPacket createRandomEvent()
{
    static const char* const kAddresses[] = {
        "Herzl St 42, Haifa",
        "Horev Center 15, Haifa",
        "Ben Gurion Ave 8, Haifa",
        "HaNassi Blvd 102, Haifa",
        "Moriah Ave 55, Haifa",
        "HaAtzmaut Rd 30, Haifa",
        "Rothschild Blvd 22, Tel Aviv",
        "Jaffa St 97, Jerusalem"
    };
    constexpr int kAddressCount = sizeof(kAddresses) / sizeof(kAddresses[0]);

    EventPacket pkt{}; // מאפס את כל 100 הבתים ל-0x00

    // bounded(min, max) מגריל מספר מ-min (כולל) עד max (לא כולל)
    pkt.department = static_cast<uint8_t>(QRandomGenerator::global()->bounded(1, 5)); // 1..4
    pkt.severity   = static_cast<uint8_t>(QRandomGenerator::global()->bounded(1, 4)); // 1..3

    int addrIdx = QRandomGenerator::global()->bounded(kAddressCount);
    std::snprintf(pkt.address, sizeof(pkt.address), "%s", kAddresses[addrIdx]);

    for (int i = 0; i < 9; ++i) {
        pkt.padding[i] = 0xFFFF;
    }

    return pkt;
}

#endif // EVENTPACKET_H