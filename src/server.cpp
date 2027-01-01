#include <crow.h>
#include <crow/app.h>
#include <crow/websocket.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <boost/interprocess/creation_tags.hpp>
#include <boost/interprocess/exceptions.hpp>
#include <boost/interprocess/interprocess_fwd.hpp>
#include <boost/interprocess/ipc/message_queue.hpp>
#include <boost/lockfree/policies.hpp>
#include <boost/lockfree/spsc_queue.hpp>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <memory>
#include <mutex>
#include <sstream>
#include <stop_token>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "asdu.hpp"
#include "definitions.hpp"
#include "handler_message.hpp"
#include "manage-configuration.hpp"
#include "managed_states.hpp"
#include "message_struct_server.hpp"
#include "message_structs.hpp"

std::unordered_map<std::string, std::unique_ptr<std::atomic<bool>>> run_handlers;
std::unordered_map<
    std::string,
    std::unique_ptr<boost::lockfree::spsc_queue<
        HandlerMessageData, boost::lockfree::capacity<Definitions::lockfree_queue_size>>>>
    run_queues;

std::mutex q_mtx;

std::unordered_set<crow::websocket::connection *> active_ws_conns;
std::mutex ws_mtx;

std::vector<rtu_config> rtu_c = {};
std::unordered_map<std::uint32_t, int> rtu_id_to_idx;
std::unordered_map<std::uint32_t, std::string> rtu_status;
std::mutex status_mtx;
std::string g_p_identifier;

void cleanup_stale_queues(const std::string &prefix = "iec_") {
    namespace fs = std::filesystem;
    const fs::path shm_dir{"/dev/shm"};

    if (!fs::exists(shm_dir)) return;

    for (const auto &entry : fs::directory_iterator(shm_dir)) {
        std::string name = entry.path().filename().string();
        if (name.rfind(prefix, 0) == 0) {  // starts with prefix
            std::cout << "Removing stale queue: " << name << '\n';
            boost::interprocess::message_queue::remove(name.c_str());
        }
    }
}

std::string generate_work_id(const std::string &td, uint32_t conn_id) {
    return std::format("{}_{}", td, conn_id);
}

bool send_asdu_to_rtu(uint32_t conn_id, const uint8_t *payload, uint8_t len) {
    if (!payload || len == 0 || !rtu_id_to_idx.contains(conn_id)) {
        return false;
    }

    std::string mq_name = "iec_" + g_p_identifier + std::to_string(conn_id);
    try {
        boost::interprocess::message_queue mq(boost::interprocess::open_only, mq_name.c_str());

        MessageQueueData mq_dt{};
        mq_dt.timestamp_ns = get_unix_time();
        mq_dt.message_type = MessageType::SEND_ASDU;
        mq_dt.connection_id = conn_id;
        mq_dt.length = len;
        std::memcpy(mq_dt.data, payload, len);

        mq.send(&mq_dt, sizeof(mq_dt), 1);
        return true;
    } catch (const boost::interprocess::interprocess_exception &e) {
        std::cerr << "[ERROR] Failed to send ASDU to " << mq_name << ": " << e.what() << '\n';
        return false;
    }
}

std::string serialize_ws_status_packet(MessageTypeWebSocket type, uint32_t conn_id) {
    MessageWebSocket msg{};
    msg.ms_type = type;
    std::memcpy(msg.data, &conn_id, sizeof(uint32_t));
    return std::string(reinterpret_cast<const char *>(&msg),
                       sizeof(MessageTypeWebSocket) + sizeof(uint32_t));
}

void update_rtu_status(uint32_t conn_id, const std::string &status) {
    std::lock_guard<std::mutex> lock(status_mtx);
    rtu_status[conn_id] = status;
}

std::string serialize_ws_asdu_packet(uint32_t conn_id, const uint8_t *asdu_bytes, uint8_t len) {
    MessageWebSocket msg{};
    msg.ms_type = MessageTypeWebSocket::RECV_ASDU;

    size_t copy_len = std::min<size_t>(len, sizeof(msg.data) - sizeof(uint32_t) - sizeof(uint8_t));
    std::memcpy(msg.data, &conn_id, sizeof(uint32_t));
    msg.data[sizeof(uint32_t)] = static_cast<uint8_t>(copy_len);
    if (copy_len > 0 && asdu_bytes) {
        std::memcpy(msg.data + sizeof(uint32_t) + 1, asdu_bytes, copy_len);
    }

    size_t total_len = sizeof(MessageTypeWebSocket) + sizeof(uint32_t) + 1 + copy_len;
    return std::string(reinterpret_cast<const char *>(&msg), total_len);
}

bool send_ws_binary(crow::websocket::connection *conn, const std::string &payload) {
    if (!conn) return false;
    std::lock_guard<std::mutex> lock(ws_mtx);
    if (!active_ws_conns.contains(conn)) {
        return false;
    }
    conn->send_binary(payload);
    return true;
}

void broadcast_ws_binary(const std::string &payload) {
    std::lock_guard<std::mutex> lock(ws_mtx);
    for (auto *conn : active_ws_conns) {
        if (conn) {
            conn->send_binary(payload);
        }
    }
}

void notify_handlers(std::unique_ptr<MessageQueueData> mq_dt) {
    HandlerMessageData hm_dt = {};
    parse_asdu(*mq_dt, rtu_c, rtu_id_to_idx, hm_dt.info_obj, hm_dt.asdu);
    hm_dt.connection_id = mq_dt->connection_id;

    bool routed_to_handler = false;

    if (is_gi_asdu(hm_dt.asdu)) {
        std::string td = "gi";
        std::string id = generate_work_id(td, hm_dt.connection_id);

        std::lock_guard<std::mutex> lock(q_mtx);
        if (run_queues.find(id) != run_queues.end() &&
            run_handlers.find(id) != run_handlers.end()) {
            if (run_queues[id]->write_available() > 0) {
                run_queues[id]->push(std::move(hm_dt));
                run_handlers[id]->store(true);
                routed_to_handler = true;
            }
        }
    }

    if (!routed_to_handler) {
        broadcast_ws_binary(
            serialize_ws_asdu_packet(mq_dt->connection_id, mq_dt->data, mq_dt->length));
    }
}

void consumer_t(std::stop_token st, std::string b_end_server_mq_id) {
    boost::interprocess::message_queue mq(boost::interprocess::open_only,
                                          b_end_server_mq_id.c_str());

    while (!st.stop_requested()) {
        auto timeout = std::chrono::system_clock::now() + std::chrono::milliseconds(200);
        auto msg = init_instance_ptr();
        size_t recvd_size = 0;
        unsigned int priority = 0;

        bool recvd =
            mq.timed_receive(msg.get(), sizeof(MessageQueueData), recvd_size, priority, timeout);
        if (!recvd) {
            continue;
        }

        switch (msg->message_type) {
            case MessageType::ASDU_RECV:
                notify_handlers(std::move(msg));
                break;
            case MessageType::CONN_FAIL:
                std::cout << "[INFO] Connection failed for RTU " << msg->connection_id << '\n';
                update_rtu_status(msg->connection_id, "DISCONNECTED");
                broadcast_ws_binary(
                    serialize_ws_status_packet(MessageTypeWebSocket::CONN_FAIL, msg->connection_id));
                break;
            case MessageType::CONN_UP:
                std::cout << "[INFO] Connection up for RTU " << msg->connection_id << '\n';
                update_rtu_status(msg->connection_id, "CONNECTED");
                broadcast_ws_binary(
                    serialize_ws_status_packet(MessageTypeWebSocket::CONN_UP, msg->connection_id));
                break;
            case MessageType::PROT_ERR:
                std::cout << "[WARN] Protocol error for RTU " << msg->connection_id << '\n';
                broadcast_ws_binary(
                    serialize_ws_status_packet(MessageTypeWebSocket::PROT_ERR, msg->connection_id));
                break;
            default:
                break;
        }
    }
}

void handle_send_asdu(crow::websocket::connection *conn, uint32_t conn_id, const uint8_t *asdu_data,
                      uint8_t asdu_len) {
    if (!send_asdu_to_rtu(conn_id, asdu_data, asdu_len)) {
        std::cerr << "[ERROR] Failed to forward SEND_ASDU for connection " << conn_id << '\n';
        if (conn) {
            send_ws_binary(conn, serialize_ws_asdu_packet(conn_id, nullptr, 0));
        }
    }
}

void handle_gi(crow::websocket::connection *conn, uint32_t conn_id) {
    if (!rtu_id_to_idx.contains(conn_id)) {
        std::cerr << "[ERROR] Unknown RTU connection_id for GI: " << conn_id << '\n';
        return;
    }

    std::string id_ = generate_work_id("gi", conn_id);

    {
        std::lock_guard<std::mutex> lock(q_mtx);
        if (run_handlers.find(id_) != run_handlers.end() ||
            run_queues.find(id_) != run_queues.end()) {
            std::cout << "[WARN] GI already in progress for " << id_ << '\n';
            return;
        }
        run_handlers[id_] = std::make_unique<std::atomic<bool>>(false);
        run_queues[id_] = std::make_unique<boost::lockfree::spsc_queue<
            HandlerMessageData, boost::lockfree::capacity<Definitions::lockfree_queue_size>>>();
    }

    auto cleanup = [&]() {
        std::lock_guard<std::mutex> lock(q_mtx);
        run_queues.erase(id_);
        run_handlers.erase(id_);
    };

    const auto &cfg = rtu_c[rtu_id_to_idx[conn_id]].asdu_conf;
    std::vector<uint8_t> gi_asdu = craft_gi_asdu(cfg);
    if (!send_asdu_to_rtu(conn_id, gi_asdu.data(), static_cast<uint8_t>(gi_asdu.size()))) {
        cleanup();
        return;
    }

    auto gi_ack_timeout = std::chrono::system_clock::now() + std::chrono::milliseconds(1000);
    auto gi_ter_timeout = gi_ack_timeout + std::chrono::milliseconds(6000);

    bool gi_proc_finned = false;
    GI_STATES gi_state = GI_STATES::GI_SENT;

    while (!gi_proc_finned) {
        auto wait_until = (gi_state == GI_STATES::GI_SENT) ? gi_ack_timeout : gi_ter_timeout;

        while (!run_handlers[id_]->load(std::memory_order_acquire)) {
            if (std::chrono::system_clock::now() > wait_until) {
                if (gi_state == GI_STATES::GI_SENT) {
                    std::cerr << "[ERROR] GI activation confirmation timeout for " << id_ << '\n';
                } else {
                    std::cerr << "[ERROR] GI termination timeout for " << id_ << '\n';
                }
                cleanup();
                return;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        run_handlers[id_]->store(false, std::memory_order_relaxed);

        boost::lockfree::spsc_queue<HandlerMessageData,
                                    boost::lockfree::capacity<Definitions::lockfree_queue_size>>
            *queue_ptr = nullptr;
        {
            std::lock_guard<std::mutex> lock(q_mtx);
            auto it = run_queues.find(id_);
            if (it == run_queues.end()) {
                return;
            }
            queue_ptr = it->second.get();
        }

        if (queue_ptr->read_available() < 1) {
            continue;
        }

        queue_ptr->consume_all([&](HandlerMessageData &msg) {
            if (msg.asdu.type_id == IEC104::TypeIDs::C_IC_NA_1) {
                if (gi_state == GI_STATES::GI_SENT && msg.asdu.cot == IEC104::COT::ACTIVATION_CON) {
                    gi_state = GI_STATES::GI_ACKED;
                    uint8_t status_payload[2] = {IEC104::TypeIDs::C_IC_NA_1,
                                                 IEC104::COT::ACTIVATION_CON};
                    send_ws_binary(conn, serialize_ws_asdu_packet(conn_id, status_payload, 2));
                } else if (gi_state == GI_STATES::GI_ACKED &&
                           msg.asdu.cot == IEC104::COT::ACTIVATION_TERM) {
                    gi_state = GI_STATES::GI_TERM;
                    gi_proc_finned = true;
                    uint8_t status_payload[2] = {IEC104::TypeIDs::C_IC_NA_1,
                                                 IEC104::COT::ACTIVATION_TERM};
                    send_ws_binary(conn, serialize_ws_asdu_packet(conn_id, status_payload, 2));
                }
            } else {
                for (const auto &obj : msg.info_obj) {
                    uint8_t buf[16]{};
                    size_t len = serialize_info_obj(msg.asdu, obj, buf, sizeof(buf));
                    if (len > 0) {
                        send_ws_binary(conn, serialize_ws_asdu_packet(conn_id, buf,
                                                                      static_cast<uint8_t>(len)));
                    }
                }
            }
        });
    }

    cleanup();
}

int main(int argc, char *argv[]) {
    struct sigaction sa {};
    sa.sa_handler = SIG_IGN;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_NOCLDWAIT;  // Explicit flag to prevent zombies
    sigaction(SIGCHLD, &sa, nullptr);

    cleanup_stale_queues();

    std::string config_file = (argc > 1) ? argv[1] : "default.toml";
    std::string b_end_server_mq_id = "iec_server_default_in";
    g_p_identifier = std::to_string(getpid());

    get_config(config_file, rtu_c);

    for (size_t i = 0; i < rtu_c.size(); i++) {
        boost::system::error_code ec;
        uint32_t cid = generate_connection_id(rtu_c[i].ip_addr, ec);
        rtu_id_to_idx[cid] = static_cast<int>(i);
        rtu_status[cid] = "CONNECTING";
    }

    pid_t pid = fork();
    if (pid == -1) {
        std::cout << "[ERROR] Main process could not be started\n";
        return 1;
    } else if (pid == 0) {
        execl("./iec104", "./iec104", config_file.c_str(), b_end_server_mq_id.c_str(),
              g_p_identifier.c_str(), nullptr);

        perror("execl failed");
        return 1;
    }

    {
        boost::interprocess::message_queue mq(boost::interprocess::open_or_create,
                                              b_end_server_mq_id.c_str(), Definitions::max_messages,
                                              sizeof(MessageQueueData));

        MessageQueueData mq_dt;
        size_t recv_sz;
        unsigned int priority;
        mq.receive(&mq_dt, sizeof(MessageQueueData), recv_sz,
                   priority);  // WAIT HERE TILL IEC104 STARTS UP (initializes threads)
    }

    std::jthread consumer_thread(consumer_t, b_end_server_mq_id);

    crow::SimpleApp app;

    CROW_ROUTE(app, "/")([]() {
        std::ifstream file("web/index.html");
        if (!file.is_open()) {
            file.open("../web/index.html");
        }
        if (!file.is_open()) {
            return crow::response(404, "web/index.html not found");
        }
        std::ostringstream ss;
        ss << file.rdbuf();
        crow::response res(ss.str());
        res.set_header("Content-Type", "text/html; charset=utf-8");
        return res;
    });

    CROW_ROUTE(app, "/api/rtus")([]() {
        crow::json::wvalue::list rtus_json;
        std::lock_guard<std::mutex> lock(status_mtx);
        for (const auto &r : rtu_c) {
            boost::system::error_code ec;
            uint32_t cid = generate_connection_id(r.ip_addr, ec);
            crow::json::wvalue item;
            item["ip_addr"] = r.ip_addr;
            item["port"] = r.port;
            item["connection_id"] = cid;
            item["status"] = rtu_status.contains(cid) ? rtu_status[cid] : "UNKNOWN";
            rtus_json.push_back(std::move(item));
        }
        crow::json::wvalue result;
        result["rtus"] = std::move(rtus_json);
        return result;
    });

    CROW_WEBSOCKET_ROUTE(app, "/ws")
        .onopen([&](crow::websocket::connection &conn) {
            std::cout << "opened conn From : " << conn.get_remote_ip() << "\n";
            std::lock_guard<std::mutex> lock(ws_mtx);
            active_ws_conns.insert(&conn);
        })
        .onclose([&](crow::websocket::connection &conn, const std::string &reason, uint16_t) {
            std::cout << "closed conn From : " << conn.get_remote_ip() << " (" << reason << ")\n";
            std::lock_guard<std::mutex> lock(ws_mtx);
            active_ws_conns.erase(&conn);
        })
        .onmessage([&](crow::websocket::connection &conn, const std::string &data, bool is_bin) {
            if (!is_bin || data.size() < sizeof(MessageTypeWebSocket)) {
                return;  // we only expect valid binary data
            }

            MessageWebSocket dat{};
            std::memcpy(&dat, data.data(), std::min(data.size(), sizeof(MessageWebSocket)));

            size_t payload_size = data.size() - sizeof(MessageTypeWebSocket);

            auto extract_conn_id = [&]() -> uint32_t {
                if (payload_size >= sizeof(uint32_t)) {
                    uint32_t cid = 0;
                    std::memcpy(&cid, dat.data, sizeof(uint32_t));
                    return cid;
                }
                if (!rtu_c.empty()) {
                    boost::system::error_code ec;
                    return generate_connection_id(rtu_c[0].ip_addr, ec);
                }
                return 0;
            };

            switch (dat.ms_type) {
                case MessageTypeWebSocket::SEND_ASDU: {
                    if (payload_size <= sizeof(uint32_t)) {
                        std::cerr << "[Error] SEND_ASDU payload too small\n";
                        break;
                    }
                    uint32_t conn_id = extract_conn_id();
                    const uint8_t *asdu_ptr = dat.data + sizeof(uint32_t);
                    uint8_t asdu_len = static_cast<uint8_t>(
                        std::min<size_t>(payload_size - sizeof(uint32_t), 251));
                    handle_send_asdu(&conn, conn_id, asdu_ptr, asdu_len);
                    break;
                }
                case MessageTypeWebSocket::SEND_GI: {
                    uint32_t conn_id = extract_conn_id();
                    std::thread([&conn, conn_id]() { handle_gi(&conn, conn_id); }).detach();
                    break;
                }
                default:
                    std::cout << "[Error] Invalid Message type from client : "
                              << conn.get_remote_ip() << "\n";
                    break;
            }
        });

    app.port(5000).multithreaded().run();
}
