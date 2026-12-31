#include <unistd.h>

#include <boost/asio.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/interprocess/creation_tags.hpp>
#include <boost/interprocess/interprocess_fwd.hpp>
#include <boost/interprocess/ipc/message_queue.hpp>
#include <boost/system/detail/error_code.hpp>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <thread>

#include "connection.hpp"
#include "definitions.hpp"
#include "manage-configuration.hpp"
#include "message_structs.hpp"

void cleanup_stale_queues(const std::string& prefix = "iec_") {
    namespace fs = std::filesystem;
    const fs::path shm_dir{"/dev/shm"};

    if (!fs::exists(shm_dir)) return;

    for (const auto& entry : fs::directory_iterator(shm_dir)) {
        std::string name = entry.path().filename().string();
        if (name.rfind(prefix, 0) == 0) {  // starts with prefix
            std::cout << "Removing stale queue: " << name << '\n';
            boost::interprocess::message_queue::remove(name.c_str());
        }
    }
}

int main(int argc, char* argv[]) {
    // std::string host = (argc > 1) ? argv[1] : "127.0.0.1";
    // int port = (argc > 2) ? std::atoi(argv[2]) : 2404;
    std::string config_file = (argc > 1) ? argv[1] : "default.toml";
    std::string b_end_server_mq_id = (argc > 2) ? argv[2] : "iec_server_default_in";
    std::string p_identifer = (argc > 3) ? argv[3] : std::to_string(getpid());

    std::vector<rtu_config> rtu_c = {};
    std::vector<std::unique_ptr<Connection>> conn_arr;

    get_config(config_file, rtu_c);
    // cleanup_stale_queues();

    // create message queues for sending message to client backend and frontend
    {
        boost::interprocess::message_queue mq_tway(
            boost::interprocess::open_or_create, b_end_server_mq_id.c_str(),
            Definitions::max_messages, sizeof(MessageQueueData));
    }
    boost::system::error_code ec;
    for (auto i : rtu_c) {
        // create a message queue for each connection so that we can cleanly work
        // later change it to something smaller
        std::string con_identifier =
            "iec_" + p_identifer + std::to_string(generate_connection_id(i.ip_addr, ec));

        boost::interprocess::message_queue mq(boost::interprocess::create_only,
                                              con_identifier.c_str(), Definitions::max_messages,
                                              sizeof(MessageQueueData));
    }

    std::vector<std::jthread> conn_threads;
    conn_threads.reserve(rtu_c.size());

    if (rtu_c.empty()) {
        std::cerr << "No RTU connections configured.\n";
        return 1;
    }

    std::vector<std::jthread> workers;
    workers.reserve(rtu_c.size());

    for (const auto& i : rtu_c) {
        boost::system::error_code local_ec;
        std::string con_identifier =
            "iec_" + p_identifer + std::to_string(generate_connection_id(i.ip_addr, local_ec));

        workers.emplace_back([i, con_identifier, b_end_server_mq_id](std::stop_token st) {
            boost::asio::io_context io_c;
            Connection con(i.ip_addr, i.port, io_c, con_identifier, b_end_server_mq_id, i.pconfig.k,
                           i.pconfig.w, i.pconfig.t_ack, i.pconfig.t_delayed_ack,
                           i.pconfig.t_idle_conn_test);

            while (!st.stop_requested()) {
                con.single_loop();
                io_c.poll();
                if (io_c.stopped()) {
                    io_c.restart();
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        });
    }

    {
        MessageQueueData send_dat = {};
        boost::interprocess::message_queue mq_tway(boost::interprocess::open_only,
                                                   b_end_server_mq_id.c_str());
        mq_tway.send(&send_dat,sizeof(send_dat),1);

        // allow server to start doing stuff
    }

    for (auto& worker : workers) {
        worker.join();
    }
}