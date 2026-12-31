#pragma once
#include <cstdint>
namespace Definitions {
const uint32_t max_messages = 100;
const uint32_t lockfree_queue_size = 1024;
};  // namespace Definitions

#pragma once
#include <cstdint>

namespace IEC104 {

// ============================================================================
// APCI: Application Protocol Control Information (TCP Framing & U/S/I Formats)
// ============================================================================
namespace APCI {
constexpr uint8_t START_BYTE = 0x68;
constexpr uint16_t DEFAULT_PORT = 2404;
constexpr uint8_t MAX_APDU_LEN = 253;
constexpr uint8_t APCI_LEN = 6;

// Frame Format Masks (Byte 2 of APCI)
constexpr uint8_t I_FORMAT_MASK = 0x01;  // Bit 0 == 0 -> I-Frame
constexpr uint8_t S_FORMAT = 0x01;       // Bits 1..0 == 01 -> S-Frame
constexpr uint8_t U_FORMAT_MASK = 0x03;  // Bits 1..0 == 11 -> U-Frame

// U-Frame Control Functions (Byte 2 of APCI)
constexpr uint8_t STARTDT_ACT = 0x07;
constexpr uint8_t STARTDT_CON = 0x0B;
constexpr uint8_t STOPDT_ACT = 0x13;
constexpr uint8_t STOPDT_CON = 0x23;
constexpr uint8_t TESTFR_ACT = 0x43;
constexpr uint8_t TESTFR_CON = 0x83;
}  // namespace APCI

// ============================================================================
// TypeIDs: ASDU Type Identification
// ============================================================================
namespace TypeIDs {
// Process Information in Monitor Direction
constexpr uint8_t M_SP_NA_1 = 1;   // Single-point information
constexpr uint8_t M_DP_NA_1 = 3;   // Double-point information
constexpr uint8_t M_ST_NA_1 = 5;   // Step position information
constexpr uint8_t M_BO_NA_1 = 7;   // Bitstring of 32 bits
constexpr uint8_t M_ME_NA_1 = 9;   // Measured value, normalized
constexpr uint8_t M_ME_NB_1 = 11;  // Measured value, scaled
constexpr uint8_t M_ME_NC_1 = 13;  // Measured value, short floating point
constexpr uint8_t M_IT_NA_1 = 15;  // Integrated totals
constexpr uint8_t M_PS_NA_1 = 20;  // Packed single-point with status change detection
constexpr uint8_t M_ME_ND_1 = 21;  // Measured value, normalized without quality

// Process Information in Monitor Direction with CP56Time2a (7-byte timestamp)
constexpr uint8_t M_SP_TB_1 = 30;  // Single-point with time tag
constexpr uint8_t M_DP_TB_1 = 31;  // Double-point with time tag
constexpr uint8_t M_ST_TB_1 = 32;  // Step position with time tag
constexpr uint8_t M_BO_TB_1 = 33;  // Bitstring of 32 bits with time tag
constexpr uint8_t M_ME_TD_1 = 34;  // Measured value, normalized with time tag
constexpr uint8_t M_ME_TE_1 = 35;  // Measured value, scaled with time tag
constexpr uint8_t M_ME_TF_1 = 36;  // Measured value, short float with time tag
constexpr uint8_t M_IT_TB_1 = 37;  // Integrated totals with time tag
constexpr uint8_t M_EP_TD_1 = 38;  // Event of protection equipment with time tag
constexpr uint8_t M_EP_TE_1 = 39;  // Packed start events of protection equipment
constexpr uint8_t M_EP_TF_1 = 40;  // Packed output circuit info of protection equipment

// Process Information in Control Direction
constexpr uint8_t C_SC_NA_1 = 45;  // Single command
constexpr uint8_t C_DC_NA_1 = 46;  // Double command
constexpr uint8_t C_RC_NA_1 = 47;  // Regulating step command
constexpr uint8_t C_SE_NA_1 = 48;  // Set-point command, normalized
constexpr uint8_t C_SE_NB_1 = 49;  // Set-point command, scaled
constexpr uint8_t C_SE_NC_1 = 50;  // Set-point command, short floating point
constexpr uint8_t C_BO_NA_1 = 51;  // Bitstring of 32 bits

// Process Information in Control Direction with CP56Time2a
constexpr uint8_t C_SC_TA_1 = 58;  // Single command with time tag
constexpr uint8_t C_DC_TA_1 = 59;  // Double command with time tag
constexpr uint8_t C_RC_TA_1 = 60;  // Regulating step command with time tag
constexpr uint8_t C_SE_TA_1 = 61;  // Set-point command, normalized with time tag
constexpr uint8_t C_SE_TB_1 = 62;  // Set-point command, scaled with time tag
constexpr uint8_t C_SE_TC_1 = 63;  // Set-point command, short float with time tag
constexpr uint8_t C_BO_TA_1 = 64;  // Bitstring of 32 bits with time tag

// System Information in Monitor Direction
constexpr uint8_t M_EI_NA_1 = 70;  // End of initialization

// System Information in Control Direction
constexpr uint8_t C_IC_NA_1 = 100;  // Interrogation command
constexpr uint8_t C_CI_NA_1 = 101;  // Counter interrogation command
constexpr uint8_t C_RD_NA_1 = 102;  // Read command
constexpr uint8_t C_CS_NA_1 = 103;  // Clock synchronization command
constexpr uint8_t C_TS_NA_1 = 104;  // Test command (IEC 101)
constexpr uint8_t C_RP_NA_1 = 105;  // Reset process command
constexpr uint8_t C_CD_NA_1 = 106;  // Delay acquisition command
constexpr uint8_t C_TS_TA_1 = 107;  // Test command with CP56Time2a (IEC 104)

// Parameter in Control Direction
constexpr uint8_t P_ME_NA_1 = 110;  // Parameter of measured values, normalized
constexpr uint8_t P_ME_NB_1 = 111;  // Parameter of measured values, scaled
constexpr uint8_t P_ME_NC_1 = 112;  // Parameter of measured values, short float
constexpr uint8_t P_AC_NA_1 = 113;  // Parameter activation

// File Transfer
constexpr uint8_t F_FR_NA_1 = 120;  // File ready
constexpr uint8_t F_SR_NA_1 = 121;  // Section ready
constexpr uint8_t F_SC_NA_1 = 122;  // Call directory, select/call file, call section
constexpr uint8_t F_LS_NA_1 = 123;  // Last section, last segment
constexpr uint8_t F_AF_NA_1 = 124;  // Ack file, ack section
constexpr uint8_t F_SG_NA_1 = 125;  // Segment
constexpr uint8_t F_DR_TA_1 = 126;  // Directory
constexpr uint8_t F_SC_NB_1 = 127;  // QueryLog - Request archive file
}  // namespace TypeIDs

// ============================================================================
// VSQ: Variable Structure Qualifier (1 byte)
// ============================================================================
namespace VSQ {
constexpr uint8_t SQ_SINGLE = 0x00;    // Bit 7 = 0: Each object has its own IOA
constexpr uint8_t SQ_SEQUENCE = 0x80;  // Bit 7 = 1: Sequential IOAs (only first IOA sent)
constexpr uint8_t SQ_MASK = 0x80;
constexpr uint8_t COUNT_MASK = 0x7F;  // Bits 0..6: Number of information objects (0..127)
}  // namespace VSQ

// ============================================================================
// COT: Cause of Transmission (Byte 1: T | P/N | 6-bit Cause, Byte 2: Originator)
// ============================================================================
namespace COT {
// Bitmasks & Flags (First Byte)
constexpr uint8_t CAUSE_MASK = 0x3F;        // Bits 0..5
constexpr uint8_t NEGATIVE_CONFIRM = 0x40;  // Bit 6: P/N (0 = Positive, 1 = Negative)
constexpr uint8_t TEST_FLAG = 0x80;         // Bit 7: T   (0 = Normal, 1 = Test)

// Standard Causes
constexpr uint8_t PERIODIC = 1;
constexpr uint8_t BACKGROUND_SCAN = 2;
constexpr uint8_t SPONTANEOUS = 3;
constexpr uint8_t INITIALIZED = 4;
constexpr uint8_t REQUEST = 5;
constexpr uint8_t ACTIVATION = 6;
constexpr uint8_t ACTIVATION_CON = 7;
constexpr uint8_t DEACTIVATION = 8;
constexpr uint8_t DEACTIVATION_CON = 9;
constexpr uint8_t ACTIVATION_TERM = 10;
constexpr uint8_t RETURN_INFO_REMOTE = 11;
constexpr uint8_t RETURN_INFO_LOCAL = 12;
constexpr uint8_t FILE_TRANSFER = 13;

// Interrogation Responses
constexpr uint8_t INTERROGATED_BY_STATION = 20;
constexpr uint8_t INTERROGATED_BY_GROUP_1 = 21;
constexpr uint8_t INTERROGATED_BY_GROUP_2 = 22;
constexpr uint8_t INTERROGATED_BY_GROUP_3 = 23;
constexpr uint8_t INTERROGATED_BY_GROUP_4 = 24;
constexpr uint8_t INTERROGATED_BY_GROUP_5 = 25;
constexpr uint8_t INTERROGATED_BY_GROUP_6 = 26;
constexpr uint8_t INTERROGATED_BY_GROUP_7 = 27;
constexpr uint8_t INTERROGATED_BY_GROUP_8 = 28;
constexpr uint8_t INTERROGATED_BY_GROUP_9 = 29;
constexpr uint8_t INTERROGATED_BY_GROUP_10 = 30;
constexpr uint8_t INTERROGATED_BY_GROUP_11 = 31;
constexpr uint8_t INTERROGATED_BY_GROUP_12 = 32;
constexpr uint8_t INTERROGATED_BY_GROUP_13 = 33;
constexpr uint8_t INTERROGATED_BY_GROUP_14 = 34;
constexpr uint8_t INTERROGATED_BY_GROUP_15 = 35;
constexpr uint8_t INTERROGATED_BY_GROUP_16 = 36;

// Counter Interrogation Responses
constexpr uint8_t REQUESTED_BY_GENERAL_COUNT = 37;
constexpr uint8_t REQUESTED_BY_GROUP_1_COUNT = 38;
constexpr uint8_t REQUESTED_BY_GROUP_2_COUNT = 39;
constexpr uint8_t REQUESTED_BY_GROUP_3_COUNT = 40;
constexpr uint8_t REQUESTED_BY_GROUP_4_COUNT = 41;

// Error / Unknown Causes
constexpr uint8_t UNKNOWN_TYPE_ID = 44;
constexpr uint8_t UNKNOWN_COT = 45;
constexpr uint8_t UNKNOWN_COMMON_ADDRESS = 46;
constexpr uint8_t UNKNOWN_IOA = 47;
}  // namespace COT

// ============================================================================
// QDS: Quality Descriptor (Bitmasks)
// ============================================================================
namespace QDS {
constexpr uint8_t GOOD = 0x00;
constexpr uint8_t OVERFLOW = 0x01;     // Bit 0 (OV)
constexpr uint8_t BLOCKED = 0x10;      // Bit 4 (BL)
constexpr uint8_t SUBSTITUTED = 0x20;  // Bit 5 (SB)
constexpr uint8_t NOT_TOPICAL = 0x40;  // Bit 6 (NT)
constexpr uint8_t INVALID = 0x80;      // Bit 7 (IV)
}  // namespace QDS

// ============================================================================
// QOI: Qualifier of Interrogation (used with C_IC_NA_1)
// ============================================================================
namespace QOI {
constexpr uint8_t STATION_GENERAL = 20;
constexpr uint8_t GROUP_1 = 21;
constexpr uint8_t GROUP_2 = 22;
constexpr uint8_t GROUP_3 = 23;
constexpr uint8_t GROUP_4 = 24;
constexpr uint8_t GROUP_5 = 25;
constexpr uint8_t GROUP_6 = 26;
constexpr uint8_t GROUP_7 = 27;
constexpr uint8_t GROUP_8 = 28;
constexpr uint8_t GROUP_9 = 29;
constexpr uint8_t GROUP_10 = 30;
constexpr uint8_t GROUP_11 = 31;
constexpr uint8_t GROUP_12 = 32;
constexpr uint8_t GROUP_13 = 33;
constexpr uint8_t GROUP_14 = 34;
constexpr uint8_t GROUP_15 = 35;
constexpr uint8_t GROUP_16 = 36;
}  // namespace QOI

// ============================================================================
// QCC: Qualifier of Counter Interrogation (used with C_CI_NA_1)
// ============================================================================
namespace QCC {
// Request (Bits 0..5)
constexpr uint8_t REQ_NO_COUNTER = 0x00;
constexpr uint8_t REQ_GROUP_1 = 0x01;
constexpr uint8_t REQ_GROUP_2 = 0x02;
constexpr uint8_t REQ_GROUP_3 = 0x03;
constexpr uint8_t REQ_GROUP_4 = 0x04;
constexpr uint8_t REQ_GENERAL = 0x05;

// Freeze (Bits 6..7)
constexpr uint8_t FRZ_READ = 0x00;               // Read (no freeze/reset)
constexpr uint8_t FRZ_FREEZE_NO_RESET = 0x40;    // Counter freeze without reset
constexpr uint8_t FRZ_FREEZE_WITH_RESET = 0x80;  // Counter freeze with reset
constexpr uint8_t FRZ_COUNTER_RESET = 0xC0;      // Counter reset
}  // namespace QCC

// ============================================================================
// QOC: Qualifier of Command (used in SCO, DCO, RCO)
// ============================================================================
namespace QOC {
// S/E Bit (Bit 7)
constexpr uint8_t EXECUTE = 0x00;
constexpr uint8_t SELECT = 0x80;

// QU: Qualifier (Bits 2..6)
constexpr uint8_t QU_NO_ADDITIONAL = 0x00;
constexpr uint8_t QU_SHORT_PULSE = 0x04;  // 1 << 2
constexpr uint8_t QU_LONG_PULSE = 0x08;   // 2 << 2
constexpr uint8_t QU_PERSISTENT = 0x0C;   // 3 << 2

// Command States (Bits 0..1)
constexpr uint8_t SCS_OFF = 0x00;     // Single Command: OFF
constexpr uint8_t SCS_ON = 0x01;      // Single Command: ON
constexpr uint8_t DCS_OFF = 0x01;     // Double Command: OFF
constexpr uint8_t DCS_ON = 0x02;      // Double Command: ON
constexpr uint8_t RCS_LOWER = 0x01;   // Regulating Step: Next step LOWER
constexpr uint8_t RCS_HIGHER = 0x02;  // Regulating Step: Next step HIGHER
}  // namespace QOC

// ============================================================================
// COI: Cause of Initialization (used with M_EI_NA_1)
// ============================================================================
namespace COI {
constexpr uint8_t LOCAL_POWER_ON = 0;
constexpr uint8_t LOCAL_MANUAL_RESET = 1;
constexpr uint8_t REMOTE_RESET = 2;
constexpr uint8_t PARAM_CHANGED_FLAG = 0x80;  // Bit 7: Initialization after change of local params
}  // namespace COI

}  // namespace IEC104