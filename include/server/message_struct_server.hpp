#include <cstdint>
enum class MessageTypeWebSocket : uint8_t { SEND_ASDU, RECV_ASDU, SEND_GI };

struct MessageWebSocket{
    MessageTypeWebSocket ms_type;
    uint8_t data[255];
};