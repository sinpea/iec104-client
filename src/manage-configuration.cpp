#include "manage-configuration.hpp"
#include <arpa/inet.h>
#include <cstddef>
#include <cstring>
#include <iostream>
#include <netdb.h>
#include <glaze/json.hpp>
#include <netinet/in.h>
#include <sys/socket.h>

client_config* validate_load_iec104_config(std::string filepath){
    client_config_parse c_conf;
    auto r_err = glz::read_file_json(c_conf,filepath,std::string{});
    /*
    Vallidation Procedure: 
    - Check if the IP's are actually reachable.
    - If IP's are actually reachable    
    - If the ports can actually be bound to?
    */

    //TODO: later

    client_config* c_conf_f = new client_config();
    // memset(c_conf_f,0,sizeof(client_config)); // TODO: decide if this is needed.
    
    addrinfo hints,*res;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = c_conf.n_conf.addr_family;
    hints.ai_socktype = SOCK_STREAM;

    if(getaddrinfo(c_conf.n_conf.host_ip.c_str(),c_conf.n_conf.host_port.c_str(),&hints,&res) == 0){
        // copy data out
        socklen_t s_len = res->ai_addrlen;
        memcpy((void*)&(c_conf_f->n_conf.host_port),(void*)res->ai_addr,s_len); // copy address here
    }
    else{
        // ABORT TRANSACTION
        std::cout << "[ERROR] Abort Config Processing Transaction\n"; 
        return NULL;
    }

    std::cout << "[LOG] Generated n_conf\n";

    // copy the p_conf because it is identical (only protocol related data)
    memcpy((void*)&c_conf_f->p_conf,(void*)&c_conf.p_conf, sizeof(protocol_config));

    std::cout << "[LOG] Generated p_conf\n";
    // probably freeaddrinfo here

    // process each RTU configuration
    c_conf_f->rtus = {};
    
    for(int i = 0;i < c_conf.rtus.size();i++){
        addrinfo hints_rtu,*res_sock;
        //hints_rtu = 
        memset(&hints_rtu,0,sizeof hints_rtu);
        // getaddrinfo(c_conf.rtus[i].host_ip,);
        hints_rtu.ai_family = c_conf.rtus[i].addr_family;
        hints_rtu.ai_socktype = SOCK_STREAM;

        if(getaddrinfo(c_conf.rtus[i].host_ip.c_str(), c_conf.rtus[i].host_port.c_str(),&hints_rtu,&res_sock) == 0){
            c_conf_f->rtus.push_back({});
            c_conf_f->rtus[i].ca = c_conf.rtus[i].ca;
            c_conf_f->rtus[i].name = c_conf.rtus[i].name;
            
            c_conf_f->rtus[i].rtu_pt.assign(c_conf.rtus[i].rtu_pt.begin(),c_conf.rtus[i].rtu_pt.end());

            socklen_t s_len = res_sock->ai_addrlen;
            memcpy((void *)&c_conf_f->rtus[i].ip_port,(void *)res_sock->ai_addr,s_len);
        }
        else{
            // RTU_i skipped
            std::cout << "[ERROR] Abort Config Processing Transaction --  RTU Processing\n"; 
        }

        freeaddrinfo(res_sock);
    }

    std::cout << "[LOG] Generated rtu_conf\n";
    
    freeaddrinfo(res);
    std::cout << "[LOG] Generated c_conf_f\n";
    
    return c_conf_f;
    //c_conf_f.n_conf.host_port
    /*
    std::string pretty_json;
    auto error = glz::write<glz::opts{.prettify = true}>(c_conf, pretty_json);
    std::cout << pretty_json << "\n";
    */
}