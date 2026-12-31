#pragma once
#include <vector>
#include "asdu.hpp"

struct HandlerMessageData{
    ASDU asdu;
    std::vector<iec104_info_obj_t> info_obj;
};