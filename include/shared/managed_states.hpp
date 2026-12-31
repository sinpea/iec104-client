#include <cstdint>
enum class GI_STATES : uint8_t {
    GI_SENT,   // GI sent from client to RTU
    GI_ACKED,  // Acknowledgement packet sent from RTU
    GI_TERM,   // Termination packet sent from RTU
};