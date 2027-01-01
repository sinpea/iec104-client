#pragma once
#include <vector>
#include "asdu.hpp"

struct HandlerMessageData{
    ASDU asdu;
    uint32_t connection_id;
    std::vector<iec104_info_obj_t> info_obj;
};