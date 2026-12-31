#include "message_structs.hpp"
#include <cstdint>
#include <boost/container_hash/hash.hpp>
#include <boost/asio/ip/address.hpp>
#include <memory>

uint64_t get_unix_time(){
    auto now = std::chrono::system_clock::now();
        return static_cast<uint64_t>(
            std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count()
        );
}

uint32_t generate_connection_id(std::string_view ip_str, boost::system::error_code& ec) {
    auto addr = boost::asio::ip::make_address(ip_str, ec);
    if (ec) {
        return 0; // Invalid IP format
    }

    // 1. IPv4: Exact, collision-free 32-bit integer
    if (addr.is_v4()) {
        return addr.to_v4().to_uint();
    }

    // 2. IPv6: Hash the normalized 16-byte representation and fold to 32-bit
    auto bytes = addr.to_v6().to_bytes();
    std::size_t full_hash = boost::hash_range(bytes.begin(), bytes.end());
    return static_cast<uint32_t>(full_hash ^ (full_hash >> 32));
}

std::unique_ptr<MessageQueueData> init_instance_ptr(){
    // initialize a blank
    return std::make_unique<MessageQueueData>();
}
// Usage: