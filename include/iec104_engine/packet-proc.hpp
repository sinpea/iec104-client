#pragma once
#include <cstdint>

enum class FrameType {
    IFRAME,
    S_U_FRAME,  // only has APCI
    SFRAME,
    UFRAME,
    INVALID
};

#pragma pack(push,1)
struct APCI {
    uint8_t start;
    uint8_t length;
    unsigned char control[4];
};

struct APCI_I {
    uint8_t start;
    uint8_t length;
    uint16_t control_1;
    uint16_t control_2;
};

struct APCI_U {
    uint8_t start;
    uint8_t length;
    uint8_t control1;
    unsigned char control_zeros[3];
};
#pragma pack(pop)

namespace BUFFER_DAT_IEC104 {

inline constexpr unsigned char startdt_act[] = {0x68, 0x04, 0x07, 0x00, 0x00, 0x00};

inline constexpr unsigned char startdt_con[] = {0x68, 0x04, 0x0B, 0x00, 0x00, 0x00};

inline constexpr unsigned char stopdt_act[] = {0x68, 0x04, 0x13, 0x00, 0x00, 0x00};

inline constexpr unsigned char stopdt_con[] = {0x68, 0x04, 0x23, 0x00, 0x00, 0x00};

inline constexpr unsigned char testfr_act[] = {0x68, 0x04, 0x43, 0x00, 0x00, 0x00};

inline constexpr unsigned char testfr_con[] = {0x68, 0x04, 0x83, 0x00, 0x00, 0x00};

}  // namespace BUFFER_DAT_IEC104