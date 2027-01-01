#pragma once
#include <netdb.h>
#include <sys/socket.h>

#include <atomic>
#include <boost/asio/error.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/address.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/asio/write.hpp>
#include <boost/interprocess/creation_tags.hpp>
#include <boost/interprocess/interprocess_fwd.hpp>
#include <boost/interprocess/ipc/message_queue.hpp>
#include <boost/lockfree/policies.hpp>
#include <boost/lockfree/spsc_queue.hpp>
#include <boost/system/detail/error_category.hpp>
#include <boost/system/detail/error_code.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <deque>
#include <iomanip>
#include <iostream>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "manage-configuration.hpp"
#include "message_structs.hpp"
#include "packet-proc.hpp"

#define BUF_SIZE 4096

class PacketDB {};

class Connection {
   public:
    std::string addr_str;

    std::string ui_mq_id;
    std::string client_mq_id;

    int port_addr;

    boost::lockfree::spsc_queue<unsigned char, boost::lockfree::capacity<BUF_SIZE>> read_q;

    boost::asio::ip::tcp::socket sock;
    boost::asio::ip::tcp::endpoint endpoint;

    boost::interprocess::message_queue ui_mq;
    boost::interprocess::message_queue client_mq;

    // READ_BUFR STUFF
    APCI active_apci;
    uint8_t apci_parse_state =
        0;  // make private later [0x01 -> parsing asdu | 0x00 -> parsing apci]

    // WRITE_BUFR STUFF
    std::deque<std::vector<unsigned char>> write_q;

    // IEC104 Connection State
    uint16_t ssn = 0;  // send sequence no.
    uint16_t rsn = 0;  // receive sequence no.

    uint16_t updt_s = 0;  // sent sequence no. upto which it has been ack'ed
    uint16_t updt_r = 0;  // receive sequence no. upto which we have sent ack
    // connection state - [STARTDT-act sent][STARTDT-con recvd][GI sent][GI recvd] LSB->MSB
    uint8_t connection_state = 0;

    boost::asio::steady_timer t1;
    boost::asio::steady_timer t2;
    boost::asio::steady_timer t3;

    uint t1_time;
    uint t2_time;
    uint t3_time;

    uint k;
    uint w;

    Connection(std::string addr_str_f, int port_addr_f, boost::asio::io_context &io_c,
               std::string client_mq_id_, std::string ui_mq_id_, uint k_, uint w_, uint t1_,
               uint t2_, uint t3_)
        : addr_str(addr_str_f),
          ui_mq_id(ui_mq_id_),
          client_mq_id(client_mq_id_),
          port_addr(port_addr_f),
          sock(io_c),
          ui_mq(
              boost::interprocess::message_queue(boost::interprocess::open_only, ui_mq_id.c_str())),
          client_mq(boost::interprocess::message_queue(boost::interprocess::open_only,
                                                       client_mq_id.c_str())),
          t1(io_c),
          t2(io_c),
          t3(io_c),
          t1_time(t1_),
          t2_time(t2_),
          t3_time(t3_),
          k(k_),
          w(w_),
          un_ack_count(0),
          is_alive_(std::make_shared<std::atomic<bool>>(true)),
          init_(std::make_shared<std::atomic<bool>>(true)),
          is_reading_(std::make_shared<std::atomic<bool>>(false)){};

    ~Connection() {
        *is_alive_ = false;

        t1.cancel();
        t2.cancel();
        t3.cancel();
    }

    int initiate_conn() {
        boost::system::error_code ec;
        if (sock.is_open()) {
            sock.close(ec);
        }
        auto addr = boost::asio::ip::make_address(addr_str, ec);

        if (!ec) {
            endpoint = boost::asio::ip::tcp::endpoint(addr, port_addr);
            try {
                sock.connect(endpoint);
            } catch (const boost::system::system_error &) {
                sock.close(ec);
                return 1;
            }
        } else {
            // Handle error: addr is default-constructed (unspecified 0.0.0.0)
            return 1;  // ERROR CODE FOR CONNECTION DIDN'T EVEN TAKE PLACE
        }
        sock.non_blocking(true);
        return 0;
    }

    void notify_ui_event(MessageType type) {
        boost::system::error_code ec;
        MessageQueueData dat{};
        dat.message_type = type;
        dat.timestamp_ns = get_unix_time();
        dat.connection_id = generate_connection_id(addr_str, ec);
        dat.length = 0;
        ui_mq.send(&dat, sizeof(MessageQueueData), 1);
    }

    void close_connection(bool notify_fail) {
        t1.cancel();
        t2.cancel();
        t3.cancel();
        t1_running_ = false;
        t2_running_ = false;

        boost::system::error_code ec;
        if (sock.is_open()) {
            sock.shutdown(boost::asio::ip::tcp::socket::shutdown_both, ec);
            sock.close(ec);
        }

        {
            std::lock_guard<std::mutex> lock(mtx_wrq);
            write_q.clear();
            is_writing = false;
        }

        while (!read_q.empty()) {
            read_q.pop();
        }
        apci_parse_state = 0x00U;
        active_apci = {};

        {
            std::lock_guard<std::mutex> lock_s(mtx_ssn);
            std::lock_guard<std::mutex> lock_r(mtx_rsn);
            std::lock_guard<std::mutex> lock_u(mtx_unacked);
            ssn = 0;
            rsn = 0;
            updt_s = 0;
            updt_r = 0;
            un_ack_count = 0;
        }

        connection_state = 0x00U;
        is_reading_->store(false, std::memory_order_relaxed);
        init_->store(true, std::memory_order_relaxed);
        next_reconnect_time_ = std::chrono::steady_clock::now() + std::chrono::seconds(2);

        if (notify_fail) {
            notify_ui_event(MessageType::CONN_FAIL);
        }
    }

    void increment_un_acked() {
        std::lock_guard<std::mutex> lock(mtx_unacked);
        un_ack_count++;
    }

    void decrement_un_acked() {
        std::lock_guard<std::mutex> lock(mtx_unacked);
        un_ack_count--;
    }

    void read_buffer() {
        if (!sock.is_open()) {
            is_reading_->store(false);
            return;
        }
        is_reading_->store(true);
        sock.async_read_some(
            boost::asio::buffer(buf_),
            [this, alive = is_alive_](boost::system::error_code ec, std::size_t bytes) {
                if (!*alive) {
                    return;
                }
                if (!ec) {
                    for (std::size_t i = 0; i < bytes; i++) {
                        read_q.push(buf_[i]);
                    }
                } else if (ec == boost::asio::error::would_block ||
                           ec == boost::asio::error::try_again) {
                    is_reading_->store(false);
                    return;
                } else if (ec == boost::asio::error::operation_aborted) {
                    is_reading_->store(false);
                    return;
                } else {
                    std::cerr << "[ERROR] Socket read failed: " << ec.message() << "\n";
                    is_reading_->store(false);
                    close_connection(!stopped_);
                    return;
                }
                read_buffer();
            });
    }

    void flush_write_buffer() {
        std::lock_guard<std::mutex> lock(mtx_wrq);
        flush_write_buffer_locked();
    }
    bool check_if_iframe(unsigned char *buf) { return ((uint8_t)buf[1] > 4); }

    void flush_write_buffer_locked() {
        if (is_writing || write_q.empty()) {
            return;
        }

        is_writing = true;

        auto buf = write_q.front().data();
        size_t n_bytes = write_q.front().size();

        auto buf_s = boost::asio::buffer(buf, n_bytes);
        boost::asio::async_write(
            sock, buf_s,
            [this, alive = is_alive_](const boost::system::error_code &ec,
                                      std::size_t bytes_written) {
                if (!*alive) {
                    return;
                }
                {
                    std::unique_lock<std::mutex> lock(mtx_wrq);
                    if (ec) {
                        std::cerr << "Async write failed: " << ec.message() << "\n";
                        write_q.clear();  // clear the write_q if error is encountered.
                        is_writing = false;
                        lock.unlock();
                        if (ec != boost::asio::error::operation_aborted) {
                            close_connection(!stopped_);
                        }
                        return;
                    } else {
                        std::cout << "Sent " << bytes_written << " bytes.\n";
                    }

                    write_q.pop_front();
                    is_writing = false;

                    flush_write_buffer_locked();
                }

                t3.cancel();
                handle_t3_timeout();
            });
    }

    void send_write_buffer(const unsigned char buf[], int n_bytes) {
        // buf is guaranteed to be shared
        std::lock_guard<std::mutex> lock(mtx_wrq);
        std::vector<unsigned char> push_buf(buf, buf + n_bytes);
        write_q.push_back(push_buf);
    }

    int initiate_conn_iec104() {
        // this function is synchornus -- it is blocking for the main thread as it is the entrypoint
        int status = initiate_conn();
        if (status != 0) {
            return status;  // failed connection.
        }
        // connection success
        // send startdt and wait for startdt-con
        send_write_buffer(BUFFER_DAT_IEC104::startdt_act, 6);
        flush_write_buffer();
        return 0;
    }

    bool process_packet_asdu() {
        size_t n_bytes = active_apci.length - 4;
        boost::system::error_code ec;
        if (n_bytes > read_q.read_available()) {
            return false;
        }
        MessageQueueData *dat = new MessageQueueData();

        dat->message_type = MessageType::ASDU_RECV;
        dat->timestamp_ns = get_unix_time();
        dat->connection_id = generate_connection_id(addr_str, ec);
        dat->length = n_bytes;
        dat->message_id = 0;  // TODO: setup later

        std::cout << "ASDU (" << n_bytes << " bytes): ";
        for (size_t i = 0; i < n_bytes; i++) {
            dat->data[i] = read_q.front();
            read_q.pop();
            std::cout << std::hex << std::setw(2) << std::setfill('0')
                      << static_cast<unsigned int>(dat->data[i]) << " ";
        }

        std::cout << std::dec << "\n";
        ui_mq.send(dat, sizeof(MessageQueueData), 1);  // TODO: Setting priority -- message sent
        // send the buf data structure to the
        // re-initialize the active_apci
        active_apci = {};

        delete dat;
        return true;
    }

    void process_packet_apci() {
        // PROCESSES FRAMES.

        // READ NON PARSABLE STUFF
        if ((apci_parse_state & 0x01U) != 0) {
            // apci has been parsed and it is an I-Frame
            if (!process_packet_asdu()) {
                return;
            }
            apci_parse_state = 0x00U;  // reset the parser state
        } else {
            while (!read_q.empty() && (uint8_t)read_q.front() != 0x68U) {
                read_q.pop();
            }
        }

        // Front of it has been reached.
        // Check if at least ACPI can be read
        if (read_q.read_available() < 6) {
            // not enough for APCI to be parsed
        } else {
            // take APCI out and parse.
            read_q.pop();  // pop out header

            uint8_t len = read_q.front();  // LENGTH OF PACKET FOLLOWING APCI
            read_q.pop();

            uint8_t ctrl[4];

            ctrl[0] = read_q.front();
            read_q.pop();
            ctrl[1] = read_q.front();
            read_q.pop();
            ctrl[2] = read_q.front();
            read_q.pop();
            ctrl[3] = read_q.front();
            read_q.pop();

            if (len > 4) {
                // I-Frame
                
                active_apci.start = '\x68';
                active_apci.length = len;
                memcpy(active_apci.control, ctrl, 4 * sizeof(uint8_t));

                // check for piggy backing

                bool sync_ok = false;
                bool all_i_frame_ack_ = true;
                {
                    // these three are in a very scary position
                    std::lock_guard<std::mutex> lock(mtx_ssn);
                    std::lock_guard<std::mutex> lock2(mtx_rsn);
                    std::lock_guard<std::mutex> lock3(mtx_unacked);

                    // CHECK THIS LATER
                    uint16_t n_s = (ctrl[1] << 7) + (ctrl[0] >> 1);
                    uint16_t n_r = (ctrl[3] << 7) + (ctrl[2] >> 1);

                    if (n_s != rsn) {
                        
                    } else {
                        if (((n_r - updt_s) & 0x7FFFU) <= ((ssn - updt_s) & 0x7FFFU)) {
                            // successful communication.
                            // updt_r = n_r;
                            sync_ok = true;
                            all_i_frame_ack_ = (ssn == n_r);
                            uint16_t delta = (n_r - updt_s) & 0x7FFFU; // no. of packets that got validated
                            
                            updt_s = n_r;
                            
                            un_ack_count = un_ack_count - delta; // delta is always smaller than un_ack_count
                            
                            // okay sync worked.
                            // restart timer
                            // 
                            rsn = (rsn + 1) & 0x7FFFU;
                            apci_parse_state = 0x01U;  // apci_parse_state | 0x01U
                        }
                    }
                }

                if (!sync_ok) {
                    std::cout << "[ERROR] Synchronization error\n";
                    read_q.consume_all([](const auto&) {}); // Clear it all out
                    notify_ui_event(MessageType::PROT_ERR);
                    close_connection(true);
                    return;
                } else {
                    // restart the timer on t1.
                    
                    if (!all_i_frame_ack_) {
                        t1.cancel();
                        handle_t1_timeout();
                    }
                    else{
                        t1.cancel();
                        t1_running_ = false;
                    }

                    t3.cancel();
                    handle_t3_timeout();
                    if (!t2_running_) {
                        handle_t2_timeout();
                    }
                }
                return;
            } else {
                // S-frame or U-frame
                if ((ctrl[0] & 0x02U) != 0 && (ctrl[0] & 0x01U) != 0) {
                    // U frame
                    if (ctrl[0] == '\x0B') {
                        // STARTDT-CON is received
                        connection_state = connection_state | 0x02U;
                        t1.cancel();
                        t1_running_ = false;
                        handle_t3_timeout();
                        notify_ui_event(MessageType::CONN_UP);

                    } else if (ctrl[0] == '\x13') {
                        // STOPDT-ACT received from RTU
                        craft_and_send_stopdt_con();
                        connection_state &= ~0x02U;
                        t2.cancel();
                        t2_running_ = false;
                        t3.cancel();
                    } else if (ctrl[0] == '\x23') {
                        // STOPDT-CON received
                        std::cout << "[INFO] STOPDT-CON received, closing connection.\n";
                        apci_parse_state = 0x00U;
                        close_connection(false);
                        return;
                    } else if (ctrl[0] == '\x43') {
                        // test-act received
                        craft_and_send_testfrcon();
                        // t1.cancel();
                        // handle_t1_timeout();
                        t3.cancel();
                        handle_t3_timeout();
                    } else if (ctrl[0] == (uint8_t)'\x83') {
                        // test-con received
                        decrement_un_acked();

                        {
                            std::lock_guard<std::mutex> lock(mtx_unacked);
                            if (un_ack_count == 0) {
                                t1.cancel();
                                t1_running_ = false;
                            }
                        }

                        // need to know if there are some unacked packets remaining
                        t3.cancel();
                        handle_t3_timeout();
                    }

                } else {
                    // S frame
                    // UPDATE THE COUNTS

                    bool sync_ok = false;
                    {
                        std::lock_guard<std::mutex> lock_s(mtx_ssn);
                        std::lock_guard<std::mutex> lock_u(mtx_unacked);
                        uint16_t n_r = (ctrl[3] << 7) + (ctrl[2] >> 1);

                        //if (n_r <= (ssn & 0x7FFFU)) {
                        if(((n_r - updt_s) & 0x7FFFU) <= ((ssn - updt_s) & 0x7FFFU)){
                            // successful communication.
                            sync_ok = true;

                            // Fix this part
                            uint16_t delta = (n_r - updt_s) & 0x7FFFU;
                            updt_s = n_r;
                            un_ack_count = un_ack_count - delta; // delta is always smaller than un_ack_count
                        }
                    }

                    if (sync_ok) {
                        if(un_ack_count == 0){
                            t1.cancel();
                            // t1_running_ = false;
                        }
                        else{
                            t1.cancel();
                            handle_t1_timeout();
                        }
                        // handle_t1_timeout();
                        t3.cancel();
                        handle_t3_timeout();
                    } else {
                        std::cout << "[ERROR] Synchronization error\n";
                        notify_ui_event(MessageType::PROT_ERR);
                    }
                }

                apci_parse_state = 0x00U;  // no need to look at following elements unless ASDU

                // sets rsn to rsn + 1
                // uint16_t rsn_old = rsn.fetch_add(1,std::memory_order_acq_rel);
                /*
                {
                    std::lock_guard<std::mutex> lock(mtx_rsn);
                    rsn = rsn + 1;
                }*/
            }
        }
    }

    void craft_and_send_s_frame() {
        // create the frame and push it to buffer I guess
        std::lock_guard<std::mutex> lock(mtx_rsn);
        uint8_t buf[] = {0x68, 0x04, 0x01, 0x00, 0x00, 0x00};
        {
            // move lock to here if deadlock is encountered.
            uint16_t rsn_dat = (rsn & 0x7FFFU) << 1;
            // a b c | d e f g -> a b c d | e f g 0
            uint8_t b1_rsn = (uint8_t)(rsn_dat & 0x00FEU);
            uint8_t b2_rsn = (uint8_t)((rsn_dat & 0xFF00U) >> 8);

            buf[4] = b1_rsn;
            buf[5] = b2_rsn;
            updt_r = rsn;
        }

        send_write_buffer((unsigned char *)buf, 6);
        flush_write_buffer();
    }

    void craft_and_send_testfract() {
        // std::lock_guard<std::mutex> lock(mtx_rsn);

        send_write_buffer(BUFFER_DAT_IEC104::testfr_act, 6);
        flush_write_buffer();

        increment_un_acked();
    }

    void craft_and_send_testfrcon() {
        // std::lock_guard<std::mutex> lock(mtx_rsn);

        send_write_buffer(BUFFER_DAT_IEC104::testfr_con, 6);
        flush_write_buffer();
    }

    void craft_and_send_stopdt_act() {
        send_write_buffer(BUFFER_DAT_IEC104::stopdt_act, 6);
        flush_write_buffer();

        increment_un_acked();
    }

    void craft_and_send_stopdt_con() {
        send_write_buffer(BUFFER_DAT_IEC104::stopdt_con, 6);
        flush_write_buffer();
    }

    void craft_and_send_i_frame(std::vector<uint8_t> &asdu) {
        // craft apci
        APCI_I *apci = new APCI_I();

        apci->start = 0x68;
        apci->length = asdu.size() + 4;

        uint16_t iframe_n_s;
        uint16_t iframe_n_r;
        {
            std::lock_guard<std::mutex> lock_s(mtx_ssn);
            iframe_n_s = ((ssn & 0x7FFFU) << 1);
            ssn = (ssn + 1) & 0x7FFFU;
        }

        increment_un_acked();

        {
            std::lock_guard<std::mutex> lock(mtx_rsn);
            iframe_n_r = ((rsn & 0x7FFFU) << 1);
            updt_r = rsn;
        }
        t2.cancel();
        t2_running_ = false;

        apci->control_1 = iframe_n_s;
        apci->control_2 = iframe_n_r;

        unsigned char *buf = new unsigned char[asdu.size() + 6];
        unsigned char *apci_uchar_ptr = (unsigned char *)apci;

        for (int i = 0; i < 6; i++) {
            buf[i] = apci_uchar_ptr[i];
        }

        for (int i = 0; i < asdu.size(); i++) {
            buf[i + 6] = (unsigned char)asdu[i];
        }

        send_write_buffer(buf, asdu.size() + 6);
        flush_write_buffer();

        delete[] buf;
        delete apci;
    }

    void handle_t1_timeout() {
        t1_running_ = true;
        uint64_t gen = ++t1_gen_;
        t1.expires_after(std::chrono::seconds(t1_time));
        t1.async_wait([this, alive = is_alive_, init = init_,gen](const boost::system::error_code &ec) {
            if (!*alive || gen != t1_gen_) {
                return;
            }
            t1_running_ = false;
            if (!ec) {
                // close connection.
                std::cout << "[ERROR] T1 expired\n";
                close_connection(!stopped_);
                return;
            } else {
                if (ec == boost::asio::error::operation_aborted) {
                    // we cool.
                }
            }
        });
    }

    void handle_t2_timeout() {
        t2_running_ = true;
        uint64_t gen = ++t2_gen_;
        t2.expires_after(std::chrono::seconds(t2_time));
        t2.async_wait([this, alive = is_alive_, init = init_,gen](const boost::system::error_code &ec) {
            if (!*alive || gen != t2_gen_) {
                return;
            }
            t2_running_ = false;
            if (!ec) {
                craft_and_send_s_frame();
                // handle_t1_timeout();
            } else {
                if (ec == boost::asio::error::operation_aborted) {
                    // send s frame and start new timer
                    // if (!*init) handle_t2_timeout();
                }
            }
        });
    }

    void handle_t3_timeout(bool all_i_frame_acked_ = false) {
        t3.expires_after(std::chrono::seconds(t3_time));
        t3.async_wait([this, alive = is_alive_](const boost::system::error_code &ec) {
            if (!*alive) {
                return;
            }

            if (!ec) {
                // timer expired
                // send TESTFR-act
                // set a status bit saying it is waiting for TESTFR timeout.
                craft_and_send_testfract();
                // check if unacked I-Frames exist
                t1.cancel();
                handle_t1_timeout();
            } else {
                if (ec == boost::asio::error::operation_aborted) {
                    // ehh chill
                }
            }
        });
    }

    void process_client_mq() {
        size_t n_msg = client_mq.get_num_msg();
        if (n_msg == 0) {
            return;
        }

        auto timeout = std::chrono::system_clock::now() + std::chrono::milliseconds(500);
        uint priority;
        size_t recvd_size;
        std::vector<MessageQueueData> mdat(n_msg);

        for (size_t i = 0; i < n_msg; i++) {
            bool recvd = client_mq.timed_receive(&mdat[i], sizeof(MessageQueueData), recvd_size,
                                                 priority, timeout);
            if (!recvd) {
                continue;
            }

            if (mdat[i].message_type == MessageType::SEND_ASDU) {
                if ((connection_state & 0x02U) != 0 && !stopped_) {
                    std::vector<uint8_t> send_m(mdat[i].data, mdat[i].data + mdat[i].length);
                    craft_and_send_i_frame(send_m);
                    if (!t1_running_) {
                        handle_t1_timeout();
                    }
                }
            } else if (mdat[i].message_type == MessageType::SEND_STOPDT) {
                stopped_ = true;
                if ((connection_state & 0x02U) != 0 && (connection_state & 0x04U) == 0) {
                    connection_state = (connection_state & ~0x02U) | 0x04U;
                    craft_and_send_stopdt_act();
                    t1.cancel();
                    handle_t1_timeout();
                } else if ((connection_state & 0x04U) == 0) {
                    close_connection(false);
                }
            } else if (mdat[i].message_type == MessageType::SEND_STARTDT) {
                stopped_ = false;
                next_reconnect_time_ = std::chrono::steady_clock::time_point::min();
            }
        }
    }

    void single_loop() {
        process_client_mq();

        if (stopped_ && (connection_state & 0x04U) == 0) {
            return;
        }

        if ((connection_state & 0x01U) == 0 && !stopped_) {
            if (std::chrono::steady_clock::now() < next_reconnect_time_) {
                return;
            }
            // STARTDT-act not sent
            int status = initiate_conn_iec104();
            if (status != 0) {
                next_reconnect_time_ = std::chrono::steady_clock::now() + std::chrono::seconds(2);
                notify_ui_event(MessageType::CONN_FAIL);
                return;
            }
            connection_state = connection_state | 0x01U;
            init_->store(false);  // init_ stores the status if we are init-ing the whole conn --
                                  // primarily for cancelling t2
            t1.cancel();
            handle_t1_timeout();
        }

        if (is_reading_->load(std::memory_order_relaxed) != true && sock.is_open()) {
            read_buffer();
        }
        process_packet_apci();

        bool send_s_frame_early = false;
        {
            std::lock_guard<std::mutex> lock(mtx_rsn);
            // check if update_r -> wait if we have exceeded k without any
            if (((rsn - updt_r) & 0x7FFFU) >= w) {  // or maybe w
                // now if k is greater -- that is n packets are sent,
                // wait for the rsn to come. (no need to send any ssn stuff)
                // SEND ACKNOWLEDGEMENT
                send_s_frame_early = true;
            }
        }

        if (send_s_frame_early) {
            craft_and_send_s_frame();
            t2.cancel();
            t2_running_ = false;
        }
    }

   private:
    bool is_writing = false;  // used by the async write stuff.
    bool t2_running_ = false;
    bool t1_running_ = false;
    bool stopped_ = false;
    
    uint64_t t1_gen_ = 0;
    uint64_t t2_gen_ = 0;
    
    std::chrono::steady_clock::time_point next_reconnect_time_{};

    std::mutex mtx_rsn;
    std::mutex mtx_ssn;
    std::mutex mtx_wrq;  // write deque mutex
    std::mutex mtx_unacked;

    std::uint32_t un_ack_count;

    // boolean - is_alive
    std::shared_ptr<std::atomic<bool>> is_alive_;
    std::shared_ptr<std::atomic<bool>> init_;
    std::shared_ptr<std::atomic<bool>> is_reading_;

    std::array<unsigned char, BUF_SIZE> buf_;
};