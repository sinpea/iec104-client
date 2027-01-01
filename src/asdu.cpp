#include "asdu.hpp"

#include <cstdint>
#include <cstring>
#include <vector>

#include "definitions.hpp"

void parse_asdu(MessageQueueData &mq_dt, std::vector<rtu_config> &rtu_c,
                std::unordered_map<std::uint32_t, int> &id_idx_map,
                std::vector<iec104_info_obj_t> &out_obj, ASDU &asdu) {
    // FIND THE RTU_CONFIG

    int id = mq_dt.connection_id;
    if (id_idx_map.find(id) == id_idx_map.end()) {
        return;
    }

    int idx = id_idx_map[id];
    // from the rtu_config

    iec_parse_asdu(mq_dt.data, mq_dt.length, rtu_c[idx].asdu_conf, out_obj, asdu);
    // read from the asdu_config
    // tid is usually of smaller size
}

bool iec_parse_asdu(const uint8_t *asdu, size_t asdu_len, const asdu_config &cfg,
                    std::vector<iec104_info_obj_t> &out_objs, ASDU &asdu_out_) {
    out_objs.clear();
    if (!asdu || !asdu_config_valid(cfg)) return false;

    /* 1. Validate ASDU header length */
    size_t header_len = cfg.tid_size + cfg.vsq_size + cfg.cot_size + cfg.ca_size;
    if (asdu_len < header_len) return false;

    size_t pos = 0;

    /* 2. Read ASDU header */
    uint8_t type_id = static_cast<uint8_t>(read_le_var(&asdu[pos], cfg.tid_size));
    pos += cfg.tid_size;

    uint8_t vsq = static_cast<uint8_t>(read_le_var(&asdu[pos], cfg.vsq_size));
    pos += cfg.vsq_size;

    bool sq = (vsq & 0x80) != 0;
    uint8_t count = vsq & 0x7F;

    uint8_t cot = asdu[pos] & 0x3F;
    uint8_t orig = (cfg.cot_size == 2) ? asdu[pos + 1] : 0;
    pos += cfg.cot_size;

    uint16_t coa = static_cast<uint16_t>(read_le_var(&asdu[pos], cfg.ca_size));
    pos += cfg.ca_size;

    /* Send to ASDU header object */
    asdu_out_.type_id = type_id;
    asdu_out_.vsq = vsq;
    asdu_out_.sq = sq;
    asdu_out_.count = count;
    asdu_out_.cot = cot;
    asdu_out_.orig = orig;
    asdu_out_.coa = coa;

    /* 3. Parse Information Objects */
    out_objs.reserve(count);
    uint32_t current_ioa = 0;

    for (uint8_t i = 0; i < count; ++i) {
        iec104_info_obj_t obj{};
        obj.type_id = type_id;

        if (!sq || i == 0) {
            if (pos + cfg.ioa_size > asdu_len) {
                out_objs.clear();
                return false;
            }
            current_ioa = read_le_var(&asdu[pos], cfg.ioa_size);
            pos += cfg.ioa_size;
        } else {
            ++current_ioa;
        }
        obj.ioa = current_ioa;

        switch (type_id) {
            case IEC104::TypeIDs::M_SP_NA_1:  // M_SP_NA_1
                if (pos + 1 > asdu_len) {
                    out_objs.clear();
                    return false;
                }
                obj.element.sp.siq = asdu[pos++];
                break;

            case IEC104::TypeIDs::M_SP_TB_1:  // M_SP_TB_1
                if (pos + 8 > asdu_len) {
                    out_objs.clear();
                    return false;
                }
                obj.element.sp.siq = asdu[pos++];
                read_cp56time2a(&asdu[pos], &obj.timestamp);
                obj.has_time = true;
                pos += 7;
                break;

            case IEC104::TypeIDs::M_ME_NC_1:  // M_ME_NC_1
                if (pos + 5 > asdu_len) {
                    out_objs.clear();
                    return false;
                }
                obj.element.me_float.value = read_f32_le(&asdu[pos]);
                obj.element.me_float.qds = asdu[pos + 4];
                pos += 5;
                break;

            case IEC104::TypeIDs::M_ME_TF_1:  // M_ME_TF_1
                if (pos + 12 > asdu_len) {
                    out_objs.clear();
                    return false;
                }
                obj.element.me_float.value = read_f32_le(&asdu[pos]);
                obj.element.me_float.qds = asdu[pos + 4];
                read_cp56time2a(&asdu[pos + 5], &obj.timestamp);
                obj.has_time = true;
                pos += 12;
                break;

            default:
                out_objs.clear();
                return false;
        }

        out_objs.push_back(obj);
    }

    return true;
}

static void write_le_var(uint8_t *dst, uint32_t val, uint8_t size) {
    for (uint8_t i = 0; i < size; ++i) {
        dst[i] = static_cast<uint8_t>((val >> (8 * i)) & 0xFF);
    }
}

std::vector<uint8_t> craft_gi_asdu(const asdu_config &cfg, uint16_t ca, uint8_t qoi) {
    std::vector<uint8_t> asdu(
        cfg.tid_size + cfg.vsq_size + cfg.cot_size + cfg.ca_size + cfg.ioa_size + 1, 0);

    size_t pos = 0;
    write_le_var(&asdu[pos], IEC104::TypeIDs::C_IC_NA_1, cfg.tid_size);
    pos += cfg.tid_size;

    write_le_var(&asdu[pos], 0x01, cfg.vsq_size);
    pos += cfg.vsq_size;

    asdu[pos] = IEC104::COT::ACTIVATION;
    if (cfg.cot_size == 2) {
        asdu[pos + 1] = 0x00;
    }
    pos += cfg.cot_size;

    write_le_var(&asdu[pos], ca, cfg.ca_size);
    pos += cfg.ca_size;

    // IOA is 0 for C_IC_NA_1
    pos += cfg.ioa_size;

    asdu[pos] = qoi;
    return asdu;
}

std::vector<uint8_t> craft_sel_asdu_single_point(const asdu_config &cfg, uint16_t ca, uint8_t qoi) {
    std::vector<uint8_t> asdu(
        cfg.tid_size + cfg.vsq_size + cfg.cot_size + cfg.ca_size + cfg.ioa_size + 1, 0);

    size_t pos = 0;
    write_le_var(&asdu[pos], IEC104::TypeIDs::C_SC_NA_1, cfg.tid_size);
    pos += cfg.tid_size;

    write_le_var(&asdu[pos], 0x01, cfg.vsq_size);
    pos += cfg.vsq_size;

    asdu[pos] = IEC104::COT::ACTIVATION;
    if (cfg.cot_size == 2) {
        asdu[pos + 1] = 0x00;
    }
    pos += cfg.cot_size;

    write_le_var(&asdu[pos], ca, cfg.ca_size);
    pos += cfg.ca_size;

    // IOA is 0 for C_IC_NA_1
    pos += cfg.ioa_size;

    asdu[pos] = qoi;
    return asdu;
}

bool is_gi_asdu(const ASDU &asdu) {
    if (asdu.type_id == IEC104::TypeIDs::C_IC_NA_1) {
        return true;
    }
    return (asdu.type_id == IEC104::TypeIDs::M_SP_NA_1 ||
            asdu.type_id == IEC104::TypeIDs::M_DP_NA_1 ||
            asdu.type_id == IEC104::TypeIDs::M_ME_NC_1) &&
           asdu.cot == IEC104::COT::INTERROGATED_BY_STATION;
}

size_t serialize_info_obj(const ASDU &asdu, const iec104_info_obj_t &obj, uint8_t *out_buf,
                          size_t max_len) {
    if (!out_buf || max_len < 6) return 0;

    out_buf[0] = asdu.type_id;
    out_buf[1] = asdu.cot;
    std::memcpy(out_buf + 2, &obj.ioa, sizeof(uint32_t));
    size_t len = 6;

    if (obj.type_id == IEC104::TypeIDs::M_SP_NA_1 || obj.type_id == IEC104::TypeIDs::M_SP_TB_1) {
        if (len + 1 > max_len) return 0;
        out_buf[len++] = obj.element.sp.siq;
    } else if (obj.type_id == IEC104::TypeIDs::M_ME_NC_1 ||
               obj.type_id == IEC104::TypeIDs::M_ME_TF_1) {
        if (len + sizeof(float) + 1 > max_len) return 0;
        std::memcpy(out_buf + len, &obj.element.me_float.value, sizeof(float));
        len += sizeof(float);
        out_buf[len++] = obj.element.me_float.qds;
    }
    return len;
}