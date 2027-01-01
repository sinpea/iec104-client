#include "manage-configuration.hpp"

#include <toml++/impl/node_view.hpp>
#include <toml++/impl/parser.hpp>
#include <toml++/impl/table.hpp>
#include <toml++/toml.hpp>

void get_config(const std::string &file_pth, std::vector<rtu_config> &r_config) {
    toml::table tbl = toml::parse_file(file_pth);

    // get CLIENT configs
    auto client_cnf = tbl["client"].as_table();
    if (client_cnf) {
        // if it exists, use it later
    }

    // get RTU configs
    auto rtus = tbl["rtu"].as_array();
    if (rtus) {
        for (const auto &i : *rtus) {
            if (const auto *rtu_tbl = i.as_table()) {
                std::string ip_addr = (*rtu_tbl)["ip_addr"].value_or("127.0.0.1");
                int port = (*rtu_tbl)["port"].value_or(2404);
                uint16_t common_address = (*rtu_tbl)["common_address"].value_or(1);
                uint k = (*rtu_tbl)["k"].value_or(12);
                uint w = (*rtu_tbl)["w"].value_or(8);
                uint t1 = (*rtu_tbl)["t1"].value_or(15);
                uint t2 = (*rtu_tbl)["t2"].value_or(10);
                uint t3 = (*rtu_tbl)["t3"].value_or(20);

                uint8_t ioa_size = (*rtu_tbl)["asdu"]["ioa_sz"].value_or(3);
                uint8_t cot_size = (*rtu_tbl)["asdu"]["cot_sz"].value_or(2);
                uint8_t ca_size = (*rtu_tbl)["asdu"]["ca_sz"].value_or(2);
                uint8_t vsq_size = (*rtu_tbl)["asdu"]["vsq_sz"].value_or(1);
                uint8_t tid_size = (*rtu_tbl)["asdu"]["tid_sz"].value_or(1);

                rtu_config rfc = {ip_addr,
                                  port,
                                  common_address,
                                  {k, w, t1, t2, t3},
                                  {ioa_size, cot_size, ca_size, vsq_size, tid_size}};
                r_config.push_back(rfc);
            }
        }
    }
}