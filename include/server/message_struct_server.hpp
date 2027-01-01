#include <cstdint>
enum class MessageTypeWebSocket : uint8_t { SEND_ASDU, RECV_ASDU, SEND_GI };

#pragma pack(push,1)
struct MessageWebSocket{
    MessageTypeWebSocket ms_type;
    union{
        uint8_t data[255];
    };
};
#pragma pack(pop)