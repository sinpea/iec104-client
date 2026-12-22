#pragma once
#include <cstdint>
#include <string>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <vector>

struct network_config{
    sockaddr_storage host_port;
};

struct network_config_parse{
    std::string host_ip;
    std::string host_port;
    int addr_family;
};

struct protocol_config{
    // protocol related information
    uint8_t ioa_size;// possibly cant go much higher than 100 or something
    uint8_t cot_size;
    uint8_t ca_size;
    uint8_t vsq_size;
    uint8_t tid_size;

    // timing/no. of frames
    // could potentially reduce these but choosing not to.
    int k; // max number of unacknowledged i-frames
    int w; // acknowledgement threshold for RTU and Client
    int t_conn_est; // time taken to establish connection
    int t_ack; // maximum to wait for acknowledgement to come from receiver
    int t_delayed_ack; // if t_delayed_ack time passes before ack is sent after "w" I-frames, we send delayed ack and set counter to 0
    int t_idle_conn_test; // idle connection test timeout (using U frames)
};

struct rtu_point{
    std::string name;
    int ioa; 
    uint8_t type_id; // 0 - 255
};

struct rtu_config{
    std::string name;
    sockaddr_storage ip_port;
    std::vector<rtu_point> rtu_pt;
    int ca;
};

struct rtu_config_parse{
    std::string name;
    std::string host_ip;
    std::string host_port;
    int addr_family;
    std::vector<rtu_point> rtu_pt;
    int ca;
};

struct client_config{
    protocol_config p_conf;
    network_config n_conf;
    std::vector<rtu_config> rtus;
};

struct client_config_parse{
    protocol_config p_conf;
    network_config_parse n_conf;
    std::vector<rtu_config_parse> rtus;
};

client_config* validate_load_iec104_config(std::string filepath);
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