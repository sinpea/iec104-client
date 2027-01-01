#pragma once
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/types.h>

#include <cstdint>
#include <string>
#include <vector>


struct asdu_config{
    uint8_t ioa_size;  // possibly cant go higher than 3 bytes
    uint8_t cot_size;
    uint8_t ca_size;
    uint8_t vsq_size;
    uint8_t tid_size;
};

struct protocol_config {
    // protocol related information
    // timing/no. of frames
    // could potentially reduce these but choosing not to.
    uint k;                 // max number of unacknowledged i-frames
    uint w;                 // acknowledgement threshold for RTU and Client
    uint t_ack;             // (t1) maximum to wait for acknowledgement to come from receiver
    uint t_delayed_ack;     // (t2)
    uint t_idle_conn_test;  // (t3) idle connection test timeout (using U frames)
};

struct rtu_config {
    std::string ip_addr;
    int port;
    uint16_t common_address;
    protocol_config pconfig;
    asdu_config asdu_conf;
};

struct client_config{
    
};

void get_config(const std::string &file_pth, std::vector<rtu_config> &r_config);
/*
[server]
name = "ECU-1251"
reconnect_interval_ms = 3000
connection_timeout_ms = 5000

[[rtus]]
name = "RTU-01"
ip = "192.168.50.10"
port = 2404
common_address = 1

[rtus.protocol]
ioa_size = 3
cot_size = 2
ca_size = 2
k = 12
w = 8

[[rtus.points]]
name = "breaker_status"
ioa = 100
type = "M_DP_NA_1"

[[rtus.points]]
name = "transformer_temperature"
ioa = 101
type = "M_ME_NC_1"

[[rtus.points]]
name = "breaker_control"
ioa = 200
type = "C_SC_NA_1"
*/