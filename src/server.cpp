#include <boost/beast.hpp>
#include <boost/interprocess/creation_tags.hpp>
#include <boost/interprocess/interprocess_fwd.hpp>
#include <boost/interprocess/ipc/message_queue.hpp>
#include <filesystem>
#include <iostream>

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

int main(){
    // setup websocket server here.
    cleanup_stale_queues();

    // setup message queues
    
    
}