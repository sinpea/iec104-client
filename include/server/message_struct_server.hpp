#pragma once
#include <cstdint>

#include "asdu.hpp"

enum class MessageTypeWebSocket : uint8_t {
    SEND_ASDU,
    SEL_EXEC,
    RECV_ASDU,
    SEND_GI,
    CONN_UP,
    CONN_FAIL,
    PROT_ERR
};

#pragma pack(push, 1)
struct MessageWebSocket {
    MessageTypeWebSocket ms_type;
    uint32_t connection_id;
    uint8_t length;
    union {
        uint8_t data[255];
        struct {
            ASDU asdu;
            iec104_info_obj_t info_objs[127];
        } parsed;
    };
};
#pragma pack(pop)

static_assert(sizeof(ASDU) == 8, "Unexpected ASDU size");
static_assert(sizeof(iec104_info_obj_t) == 28, "Unexpected iec104_info_obj_t size");
// TODO : calculate and add it
// static_assert(sizeof(MessageWebSocket) == 6 + 255, "Unexpected MessageWebSocket size");
