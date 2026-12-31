#pragma once

#include "gt4r/base/types.h"

#include <string>

namespace gt4r::db {

// The parts types (the database's table ids) as the program's tables have them (0x6A7C28
// categories, 0x6A7C08 the stock part is a row, 0x44A218 reversible, 0x44A250 removable,
// 0x43F270 the first owned bit, the row's category byte, 0x44A2E0 the price column).
struct PartsType {
    int categories;
    bool stock_row, reversible, removable;
    int owned_from;   // -1: none
    int category_at;  // the row's byte; -1: none
    int price_at;     // -1: none
    int price_bytes;
    u32 slot;         // the equipment record's place of the part
};
inline constexpr PartsType kTypes[32] = {
    {0, false, false, false, -1, -1, -1, 0, 0x00},   // 0 the car
    {2, true, true, false, 0, 0x02, 0x00, 2, 0x20},  // 1 BRAKE
    {2, true, true, false, 2, 0x02, 0x00, 2, 0x28},  // 2 BRAKECONTROLLER
    {5, true, true, false, 4, 0x0E, 0x0C, 2, 0x50},  // 3 SUSPENSION
    {2, true, true, false, 9, 0x02, 0x00, 2, 0xE0},  // 4 ASCC
    {2, true, true, false, 11, 0x02, 0x00, 2, 0xE8}, // 5 TCSC
    {0, true, false, false, -1, -1, -1, 0, 0x30},    // 6 CHASSIS
    {0, true, false, false, -1, 0x0A, -1, 0, 0x80},  // 7 RACINGMODIFY
    {4, false, false, false, 13, 0x04, 0x02, 2, 0x78}, // 8 LIGHTWEIGHT
    {0, true, false, false, -1, -1, -1, 0, 0x70},    // 9 STEER
    {2, true, true, false, 17, 0x0E, 0x0C, 2, 0x40}, // 10 DRIVETRAIN
    {4, true, true, false, 19, 0x22, 0x20, 2, 0x48}, // 11 GEAR
    {0, true, false, false, -1, -1, -1, 0, 0x38},    // 12 ENGINE
    {4, false, true, true, 23, 0x08, 0x00, 4, 0xA8}, // 13 NATUNE
    {6, true, true, false, 27, 0x08, 0x00, 4, 0xB0}, // 14 TURBINEKIT
    {2, false, false, false, 33, 0x06, 0x04, 2, 0x88}, // 15 PORTPOLISH
    {2, false, false, false, 35, 0x06, 0x04, 2, 0x90}, // 16 ENGINEBALANCE
    {2, false, false, false, 37, 0x06, 0x04, 2, 0x98}, // 17 DISPLACEMENT
    {2, false, true, true, 39, 0x06, 0x04, 2, 0xA0},   // 18 COMPUTER
    {3, false, true, true, 41, 0x06, 0x04, 2, 0xD8},   // 19 INTERCOOLER
    {4, false, true, true, 44, 0x06, 0x04, 2, 0xD0},   // 20 MUFFLER
    {4, true, true, false, 48, 0x02, 0x00, 2, 0xC0},   // 21 CLUTCH
    {4, false, true, true, 52, 0x02, 0x00, 2, 0xB8},   // 22 FLYWHEEL
    {2, false, true, true, 56, 0x02, 0x00, 2, 0xC8},   // 23 PROPELLERSHAFT
    {6, true, true, false, 58, 0x02, 0x00, 2, 0x58},   // 24 LSD
    {13, true, true, false, 64, 0x3A, 0x38, 2, 0x60},  // 25 FRONTTIRE
    {13, true, true, false, 77, 0x38, -1, 0, 0x68},    // 26 REARTIRE
    {2, false, true, true, 90, 0x04, 0x02, 2, 0xF8},   // 27 NOS
    {2, false, true, true, 92, 0x06, 0x04, 2, 0x108},  // 28 SUPERCHARGER
    {0, false, false, false, -1, -1, -1, 0, 0xF0},     // 29 WHEEL
    {0, false, false, false, -1, -1, -1, 0, 0x100},    // 30 WING
    {2, false, false, false, 94, -1, -1, 0, 0x168},    // 31 the body's stiffness work
};

// A tune's parts (the tune shops' items of GT3 Revisited's files, "sus_semi_racing", "nat_2", "tir_soft") as parts types and
// categories of this game (a part's code is its type << 32 | its row; a type's categories count from 1 in the tune shop's
// order, the tires' from 0: Comfort N1 .. N3, Sports S1 .. S3, Racing R1 .. R5, dirt, snow). Its tires are front and rear.
struct TunePart {
    const char* item;
    int type, category;
};
inline constexpr TunePart kTuneParts[] = {
    {"bkt_racing", 1, 1}, {"bbl_on", 2, 1}, {"sus_sports", 3, 1}, {"sus_semi_racing", 3, 2}, {"sus_racing", 3, 3},
    {"sms_on", 4, 1}, {"tcs_on", 5, 1}, {"wtr_1", 8, 1}, {"wtr_2", 8, 2}, {"wtr_3", 8, 3}, {"tms_close", 11, 1},
    {"tms_super_close", 11, 2}, {"tms_variable", 11, 3}, {"nat_1", 13, 1}, {"nat_2", 13, 2}, {"nat_3", 13, 3},
    {"tbk_1", 14, 1}, {"tbk_2", 14, 2}, {"tbk_3", 14, 3}, {"tbk_4", 14, 4}, {"ptp_on", 15, 1}, {"egb_on", 16, 1},
    {"dsp_on", 17, 1}, {"cpu_on", 18, 1}, {"icl_sports", 19, 1}, {"icl_racing_big", 19, 2}, {"muf_sports", 20, 1},
    {"muf_semi_racing", 20, 2}, {"muf_racing", 20, 3}, {"clt_high", 21, 1}, {"clt_twin", 21, 2}, {"clt_triple", 21, 3},
    {"fly_light", 22, 1}, {"fly_cr_mo", 22, 2}, {"fly_light_cr_mo", 22, 3}, {"prp_on", 23, 1}, {"lsd_1", 24, 1},
    {"lsd_15", 24, 2}, {"lsd_2", 24, 3}, {"lsd_variable", 24, 4},
    // Tires: GT3 Revisited's names, then this game's grades.
    {"tir_sports", 25, 4}, {"tir_super_hard", 25, 6}, {"tir_hard", 25, 7}, {"tir_medium_hard", 25, 7}, {"tir_medium", 25, 8},
    {"tir_medium_soft", 25, 8}, {"tir_soft", 25, 9}, {"tir_super_soft", 25, 10}, {"tir_dirt", 25, 11}, {"tir_n1", 25, 0},
    {"tir_n2", 25, 1}, {"tir_n3", 25, 2}, {"tir_s1", 25, 3}, {"tir_s2", 25, 4}, {"tir_s3", 25, 5}, {"tir_r1", 25, 6},
    {"tir_r2", 25, 7}, {"tir_r3", 25, 8}, {"tir_r4", 25, 9}, {"tir_r5", 25, 10}, {"tir_snow", 25, 12},
};
inline const TunePart* tune_part(const std::string& item) {
    for (const TunePart& k : kTuneParts)
        if (item == k.item) return &k;
    return nullptr;
}

// Additional shop items outside the event editor's vocabulary.
inline constexpr TunePart kShopExtras[] = {{"sus_original", 3, 4}, {"vcd_on", 10, 1}, {"tbk_5", 14, 5},
                              {"lsd_ayc", 24, 5}, {"nos_on", 27, 1}, {"spc_on", 28, 1}};

} // namespace gt4r::db
