#include <crow.h>
#include <crow/app.h>
#include <crow/websocket.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <boost/interprocess/creation_tags.hpp>
#include <boost/interprocess/interprocess_fwd.hpp>
#include <boost/interprocess/ipc/message_queue.hpp>
#include <boost/lockfree/policies.hpp>
#include <boost/lockfree/spsc_queue.hpp>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <memory>
#include <mutex>
#include <string>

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
// maps from string ID to each handler

std::vector<rtu_config> rtu_c = {};
std::unordered_map<std::uint32_t, int> rtu_id_to_idx;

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

std::string generate_work_id(const std::string td, uint32_t conn_id) {
    return std::format("{}_{}", td, conn_id);
}

void notify_handlers(std::unique_ptr<MessageQueueData> mq_dt) {
    // handles which handlers to notify
    // SEE MESSAGE TYPE -> map to concerned map | the mapping string is created using connection_id

    // now once we get the message, we notify the handler
    // extract the type and set respective handler to true
    // GI
    HandlerMessageData hm_dt = {};
    parse_asdu(*mq_dt, rtu_c, rtu_id_to_idx, hm_dt.info_obj, hm_dt.asdu);
    hm_dt.connection_id = mq_dt.get()->connection_id;

    if (hm_dt.asdu.type_id == IEC104::TypeIDs::C_IC_NA_1) {
        // Interrogation Command Data
        std::string td = "gi";
        std::string id = generate_work_id(td, hm_dt.connection_id);

        {
            std::lock_guard<std::mutex> lock(q_mtx);
            if (run_queues.find(id) != run_queues.end() &&
                run_handlers.find(id) != run_handlers.end()) {
                // found
                if (run_queues[id]->write_available() > 0) {
                    run_queues[id]->push(std::move(hm_dt));
                    run_handlers[id]->store(true);
                }
            }
        }
    } else if ((hm_dt.asdu.type_id == IEC104::TypeIDs::M_SP_NA_1 ||
                hm_dt.asdu.type_id == IEC104::TypeIDs::M_DP_NA_1) &&
               (hm_dt.asdu.cot == IEC104::COT::INTERROGATED_BY_STATION)) {
        // single point data | double point data

        std::string td = "gi";
        std::string id = generate_work_id(td, hm_dt.connection_id);

        {
            std::lock_guard<std::mutex> lock(q_mtx);
            if (run_queues.find(id) != run_queues.end() &&
                run_handlers.find(id) != run_handlers.end()) {
                // found
                if (run_queues[id]->write_available() > 0) {
                    run_queues[id]->push(std::move(hm_dt));
                    run_handlers[id]->store(true);
                }
            }
        }
    }
};

void consumer_t() {
    std::string b_end_server_mq_id = "iec_server_default_in";  // later pickout from global config
    boost::interprocess::message_queue mq(boost::interprocess::open_only,
                                          b_end_server_mq_id.c_str());

    while (true) {
        // later add a setup for stopping it -- maybe SIGTERM

        /*
         enum class MessageType : uint8_t {
             SEND_ASDU,  // Send ASDU
             ASDU_RECV,  // ASDU received
             CONN_FAIL,  // Connection Fail
             CONN_UP,    // Connection Up
             PROT_ERR,   // Protocol Error
         };
         */
        auto timeout = std::chrono::system_clock::now() + std::chrono::milliseconds(500);
        size_t n_msg = mq.get_num_msg();

        uint priority;
        size_t recvd_size;
        // MessageQueueData *mdat = new MessageQueueData[n_msg];
        std::vector<std::unique_ptr<MessageQueueData>> mdat;
        mdat.reserve(n_msg);

        for (size_t i = 0; i < n_msg; i++) {
            mdat.push_back(init_instance_ptr());
            bool recvd = mq.timed_receive(mdat[i].get(), sizeof(MessageQueueData), recvd_size,
                                          priority, timeout);
            if (recvd) {
                // received data -- process
                switch (mdat[i].get()->message_type) {
                    // RECEIVED ASDU
                    case MessageType::ASDU_RECV:
                        notify_handlers(std::move(mdat[i]));
                        break;
                    case MessageType::CONN_FAIL:
                        break;
                    case MessageType::CONN_UP:
                        break;
                    case MessageType::PROT_ERR:
                        break;
                    default:
                };
            }
        }
    }
}
void handle_send_asdu(crow::websocket::connection &conn, std::string id_ = "thread_id");
void handle_gi(crow::websocket::connection &conn, std::string id_ = "gi_696969696969") {
    // send ASDU and wait until something happens ig.
    // REGISTER HANDLER
    // LOOP TILL EVERYTHING IS HANDLED -- send the occasional message
    // DEREGISTER HANDLER.
    // RETURN

    // LATER PULL FROM CONFIG
    auto gi_ack_timeout = std::chrono::system_clock::now() + std::chrono::milliseconds(1000);
    auto gi_ter_timeout = std::chrono::system_clock::now() + std::chrono::milliseconds(1000) +
                          std::chrono::milliseconds(6000);

    // REGISTER HANDLER
    if (run_handlers.find(id_) != run_handlers.end() ||
        run_queues.find(id_) != run_queues.find(id_)) {
        // already exist -- you may send a GI_IN_PROGRESS_MESSAGE
        return;
    }

    {
        std::lock_guard<std::mutex> lock(q_mtx);
        run_handlers[id_] = std::make_unique<std::atomic<bool>>(false);
        run_queues[id_] = std::make_unique<boost::lockfree::spsc_queue<
            HandlerMessageData, boost::lockfree::capacity<Definitions::lockfree_queue_size>>>();
    }
    // SEND GI HERE

    // COMPLETE STATUS
    bool gi_proc_finned = false;

    // INDIVIDUAL GI_STATE
    GI_STATES gi_state = GI_STATES::GI_SENT;

    while (!gi_proc_finned) {
        // get timeout
        auto timeout = std::chrono::system_clock::now() + std::chrono::milliseconds(500);
        while (run_handlers[id_]->load()) {  // replace with registered addr -- atomic bool
            if (std::chrono::system_clock::now() > timeout) {
                return;  // Timeout reached -- no more waiting possible
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        run_handlers[id_]->store(false, std::memory_order_relaxed);

        // execute actions
        if (gi_state == GI_STATES::GI_SENT) {
            // wait for time out till it is finished
            if (std::chrono::system_clock::now() > gi_ack_timeout) {
                // TODO: SEND MESSAGE TO FRONTEND CONN
                {
                    std::lock_guard<std::mutex> lock(q_mtx);
                    run_queues.erase(id_);
                    run_handlers.erase(id_);
                }
                return;  // Timeout reached for ack
            }
        } else if (gi_state == GI_STATES::GI_ACKED) {
            // handle each incoming packet
            if (std::chrono::system_clock::now() > gi_ter_timeout) {
                // TODO: SEND MESSAGE TO FRONTEND CONN
                {
                    std::lock_guard<std::mutex> lock(q_mtx);
                    run_queues.erase(id_);
                    run_handlers.erase(id_);
                }

                return;  // Timeout reached for it all -- TODO: Send a message to user
            }
        } else if (gi_state == GI_STATES::GI_TERM) {
            // exit
            gi_proc_finned = true;
            break;
        }

        if (run_queues.find(id_) == run_queues.end() ||
            run_handlers.find(id_) == run_handlers.end()) {
            return;  // some error happened
        }

        if (run_queues[id_].get()->read_available() < 1) {
            continue;
        }

        // there is something finally -- consume all elements.
        run_queues[id_].get()->consume_all([&](HandlerMessageData &msg) {
            // check messages here, update states and send message
            // extract different things now
            // write extraction script and cases here -> also write the command sending logic here.
            // update stuff too.
            if(msg.asdu.type_id == IEC104::TypeIDs::C_IC_NA_1){
                if(gi_state == GI_STATES::GI_SENT && msg.asdu.cot == IEC104::COT::ACTIVATION_CON){
                    gi_state = GI_STATES::GI_ACKED;
                }
                else if(gi_state == GI_STATES::GI_ACKED && msg.asdu.cot == IEC104::COT::ACTIVATION_TERM){
                    gi_state = GI_STATES::GI_TERM;
                }
            }

            else{
                // send message to host
            }
        });

        {
            std::lock_guard<std::mutex> lock(q_mtx);
            run_queues.erase(id_);
            run_handlers.erase(id_);
        }
    }
}

int main(int argc, char *argv[]) {
    // setup websocket server here.
    // Tell Linux kernel: automatically reap children when they die

    // TODO: Modify it later when setting up STOPDT and other actions.
    struct sigaction sa {};
    sa.sa_handler = SIG_IGN;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_NOCLDWAIT;  // Explicit flag to prevent zombies
    sigaction(SIGCHLD, &sa, nullptr);

    cleanup_stale_queues();

    // setup the different handler vectors.
    std::string config_file = (argc > 1) ? argv[1] : "default.toml";
    std::string b_end_server_mq_id = "iec_server_default_in";

    get_config(config_file,
               rtu_c);  // for now we get config like this | later, we will set up a route to
                        // provide custom configs.

    for (int i = 0; i < rtu_c.size(); i++) {
        boost::system::error_code ec;
        rtu_id_to_idx[generate_connection_id(rtu_c[i].ip_addr, ec)] = i;
    }

    // create a mapping from rtu_c name to its respective string

    pid_t pid = fork();
    if (pid == -1) {
        std::cout << "[ERROR] Main process could not be started\n";
        return 1;
    } else if (pid == 0) {
        // Child process: replace it with "/bin/ls -l"
        execl("./iec104", "./iec104", config_file.c_str(), nullptr);

        // execl only returns if an error occurred
        perror("execl failed");
        return 1;
    }

    // PARENT

    {
        boost::interprocess::message_queue mq(boost::interprocess::open_or_create,
                                              b_end_server_mq_id.c_str(), Definitions::max_messages,
                                              sizeof(MessageQueueData));

        // now wait for acknowledgement from main.exe
        MessageQueueData mq_dt;
        size_t recv_sz;
        unsigned int priority;
        mq.receive(&mq_dt, sizeof(MessageQueueData), recv_sz,
                   priority);  // WAIT HERE TILL IEC104 STARTS UP (initializes threads)
    }
    // TODO: add configurations for this later

    // start-up client here -- accept it via a configuration file >_<
    crow::SimpleApp app;
    // setup message queues

    CROW_WEBSOCKET_ROUTE(app, "/ws")
        .onopen([&](crow::websocket::connection &conn) {
            std::cout << "opened conn From : " << conn.get_remote_ip() << "\n";
            // REGISTER THE OPEN HANDLER SO THAT REQUIRED EVENTS CAN BE SENT VIA THE CONSUMER THREAD
        })
        .onmessage([&](crow::websocket::connection &conn, const std::string &data, bool is_bin) {
            if (!is_bin) {
                return;  // we only expect binary data
            }

            MessageWebSocket dat;
            std::memcpy(&dat, data.data(), sizeof(MessageWebSocket));

            switch (dat.ms_type) {
                case MessageTypeWebSocket::SEND_ASDU:
                    handle_send_asdu(conn);
                    break;
                case MessageTypeWebSocket::SEND_GI:
                    break;
                default:
                    std::cout << "[Error] Invalid Message type from client : "
                              << conn.get_remote_ip() << "\n";
                    break;
            };
        });

    app.port(5000).run();
}