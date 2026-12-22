#include "connection.hpp"
#include <boost/asio.hpp>
#include <boost/asio/io_context.hpp>
#include <cstdlib>
#include <string>

int main(int argc, char *argv[]) {
    std::string host = (argc > 1) ? argv[1] : "127.0.0.1";
    int port = (argc > 2) ? std::atoi(argv[2]) : 2404;

    boost::asio::io_context io_c;
    uint k = 12;
    uint w = 8;
    Connection con(host, port, io_c, k, w);

    while (true) {
        con.single_loop();
        io_c.poll();
    }
}