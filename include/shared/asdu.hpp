#pragma once
#include <cstdint>
#include <cstring>
#include <vector>
#include <unordered_map>
#include <cstddef> 
#include "definitions.hpp"
#include "manage-configuration.hpp"
#include "message_structs.hpp"

struct ASDU{
    uint8_t type_id;
    uint8_t vsq;
    bool sq;
    uint8_t count;
    uint8_t cot;
    uint8_t orig;
    uint16_t coa;
};

/* 7-byte CP56Time2a timestamp */
typedef struct {
    uint16_t milliseconds; // 0..59999
    uint8_t  minute;       // 0..59 (plus IV bit)
    uint8_t  hour;         // 0..23 (plus SU bit)
    uint8_t  day_of_month; // 1..31
    uint8_t  day_of_week;  // 1..7
    uint8_t  month;        // 1..12
    uint8_t  year;         // 0..99
} iec104_cp56time2a_t;

/* Example Information Elements */
typedef struct {
    uint8_t siq;           // Single-point info with quality (Type 1, 30)
} iec104_sp_t;

typedef struct {
    float   value;         // IEEE 754 short float (Type 13, 36)
    uint8_t qds;           // Quality descriptor
} iec104_me_float_t;

typedef struct {
    uint8_t sco;           // Single command (Type 45)
} iec104_sc_t;

typedef struct {
    uint32_t ioa;          // 24-bit Information Object Address (stored in 32-bit for alignment)
    uint8_t  type_id;      // Discriminator for the union below (copied from ASDU header)

    union {
        iec104_sp_t       sp;       // Type 1, 30 (M_SP_NA_1, M_SP_TB_1)
        iec104_me_float_t me_float; // Type 13, 36 (M_ME_NC_1, M_ME_TF_1)
        iec104_sc_t       sc;       // Type 45 (C_SC_NA_1)
        // Add other Type IDs you need here
    } element;

    bool                has_time;   // True for time-tagged types (e.g., 30, 36)
    iec104_cp56time2a_t timestamp;
} iec104_info_obj_t;

static constexpr asdu_config IEC104_DEFAULT_CFG{3, 2, 2, 1, 1};

static bool asdu_config_valid(const asdu_config& cfg) {
    return cfg.tid_size == 1 && cfg.vsq_size == 1 &&
           cfg.cot_size >= 1 && cfg.cot_size <= 2 &&
           cfg.ca_size  >= 1 && cfg.ca_size  <= 2 &&
           cfg.ioa_size >= 1 && cfg.ioa_size <= 3;
}

static uint32_t read_le_var(const uint8_t* p, uint8_t size) {
    uint32_t val = 0;
    for (uint8_t i = 0; i < size; ++i) {
        val |= (static_cast<uint32_t>(p[i]) << (8 * i));
    }
    return val;
}

static float read_f32_le(const uint8_t* p) {
    uint32_t raw = read_le_var(p, 4);
    float val;
    std::memcpy(&val, &raw, sizeof(val));
    return val;
}

static uint16_t read_u16_le(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static void read_cp56time2a(const uint8_t *p, iec104_cp56time2a_t *t) {
    t->milliseconds = read_u16_le(p);
    t->minute       = p[2] & 0x3F;
    t->hour         = p[3] & 0x1F;
    t->day_of_month = p[4] & 0x1F;
    t->day_of_week  = (p[4] >> 5) & 0x07;
    t->month        = p[5] & 0x0F;
    t->year         = p[6] & 0x7F;
}



/* Returns true on success, false on malformed/truncated ASDU */
bool iec_parse_asdu(const uint8_t* asdu, size_t asdu_len,
                    const asdu_config& cfg,
                    std::vector<iec104_info_obj_t>& out_objs,ASDU &asdu_out_);

void parse_asdu(MessageQueueData &mq_dt, std::vector<rtu_config> &rtu_c,
                std::unordered_map<std::uint32_t, int> &id_idx_map, std::vector<iec104_info_obj_t> &out_obj,ASDU &asdu);

std::vector<uint8_t> craft_gi_asdu(const asdu_config &cfg, uint16_t ca = 1,
                                   uint8_t qoi = IEC104::QOI::STATION_GENERAL);
bool is_gi_asdu(const ASDU &asdu);
size_t serialize_info_obj(const ASDU &asdu, const iec104_info_obj_t &obj,
                          uint8_t *out_buf, size_t max_len);