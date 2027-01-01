#pragma once
#include <boost/system/detail/error_code.hpp>
#include <chrono>
#include <cstdint>
#include <memory>
#include <string_view>

#include "manage-configuration.hpp"

/*
 * MessageQueueData will be mainly used to transfer data -- as in packets. but i guess, i will leave
 * that for the frontend to decide the logic. its better to leave the stuff over there separate from
 * the decision making, instead making use of a separate process to communicate with it. i will let
 * the ASDUs transfer over to the client interface i guess.
 *
 * maybe, i can set up the server to be one using boost/beast and then connect to it using a
 * separate react frontend process.
 *
 */
enum class MessageType : uint8_t {
    UNKNOWN,
    SEND_ASDU,     // Send ASDU
    ASDU_RECV,     // ASDU received
    CONN_FAIL,     // Connection Fail
    CONN_UP,       // Connection Up
    PROT_ERR,      // Protocol Error
    SEND_STOPDT,   // Send STOPDT and stop connection until SEND_STARTDT
    SEND_STARTDT,  // Re-enable connection and send STARTDT
};

struct MessageQueueData {
    uint64_t timestamp_ns = 0;                        // TimeStamp (unix time ?)
    MessageType message_type = MessageType::UNKNOWN;  // Message type
    uint32_t connection_id = 0;  // Connection ID (RTU ID) -- only relevant to main_orchaestrator
    uint64_t message_id = 0;     // Message ID (keep it sequential with wrap around)
    uint8_t length = 0;          // length of data coming after it (max_val : 255)
    uint8_t data[255] = {};      // data to be sent / recvd
    asdu_config asdu_conf = {};  // only sent by the command to the parser.
};


// describe all methods that maybe needed for this
std::unique_ptr<MessageQueueData> init_instance_ptr();
uint64_t get_unix_time();
uint32_t generate_connection_id(std::string_view addr, boost::system::error_code &ec);