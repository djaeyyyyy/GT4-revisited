// The saved game: the scrambling of its files, the game data's blocks written and read back, a
// card folder saved, loaded and checked (save/).

#include "test_framework.h"

#include "gt4r/menu/game_settings.h"
#include "gt4r/campaign/library.h"
#include "gt4r/race/suspend_career.h"
#include "gt4r/menu/runtime.h"
#include "gt4r/save/campaign_files.h"
#include "gt4r/save/host_files.h"
#include "gt4r/save/save_library.h"
#include "gt4r/save/card_image.h"
#include "gt4r/save/codec.h"
#include "gt4r/save/game_data.h"
#include "gt4r/save/memory_card.h"
#include "gt4r/save/prologue_data.h"
#include "gt4r/save/save_edit.h"

#include "base/ee_float.h"
#include "race/custom_paints.h"
#include "formats/ps2/memcard.h"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <tuple>

using namespace gt4r;

namespace {

u32 word(ByteSpan b, size_t o) { return u32(b[o]) | u32(b[o + 1]) << 8 | u32(b[o + 2]) << 16 | u32(b[o + 3]) << 24; }

// Made-up codes: a label "car7" is row 7 of table 0, "course3" row 3 of table 0x22.
save::Codes made_up_codes() {
    return {[](u32 table, const std::string& label) -> u64 {
                const size_t digits = label.find_first_of("0123456789");
                if (digits == std::string::npos) return ~u64(0);
                const std::string kind = label.substr(0, digits);
                if ((table == 0 && kind == "car") || (table == 0x22 && kind == "course") || (table == 29 && kind == "wheel"))
                    return u64(table) << 32 | u64(std::stoul(label.substr(digits)));
                return ~u64(0);
            },
            [](u64 code) -> std::string {
                const u32 table = u32(code >> 32);
                if (code == ~u64(0)) return {};
                return (table == 0 ? "car" : table == 0x22 ? "course" : table == 29 ? "wheel" : "x") + std::to_string(u32(code));
            }};
}

menu::GameState a_game() {
    menu::GameState s;
    s.username = "Driver", s.money = 1'234'567, s.score = 42, s.total_prize_money = 98'000, s.total_prize_cars = 3;
    s.rank_counts = {1, 5, 4, 3, 2, 1, 0};
    for (int i = 0; i < 9; ++i) {
        menu::DayEvent e;
        e.type = u8(i % 9), e.b1 = u8(i), e.word = u32(60'000 + i), e.code = u64(0x23) << 32 | u32(100 + i);
        s.put_day(e);
    }
    menu::GarageEntry a, b;
    a.car = "car12", a.paint = 3, a.power = 28'000, a.weight = 1'180, a.day = s.today, a.odometer = 15'000, a.ride_rank = 0;
    a.record.emplace();
    a.record->set_odometer(123'456), a.record->set_active_sheet(1), a.record->set_owned(17, true), a.record->sheet(2)[0x12F] = 7;
    b.car = "car40", b.paint = 1, b.day = s.today - 3, b.ride_rank = 0x3FF;
    s.add_car(a), s.add_car(b);
    s.garage[1].used = false; // sold: the place keeps its car
    s.riding_car = 0, s.garage_key = 0xC0FFEE11, s.garage_serial = 5;
    s.race_units[10] = 0x00051231;
    s.available_cars = {"car12", "car3"}, s.available_courses = {"course9"};
    s.favorite_cars = {"car40", "car12"};
    s.presents[3] = 0x80000001;
    s.suspended_racecode = "pr_gtworld_1000", s.suspended = 1, s.suspended_session = 2;
    s.series = {"pr_gtworld_1000", 2, 10, {}}; // (its record as the game writes it: the last race's number, 9)
    s.options["race_laps"] = s32(5), s.options["game_zone"] = std::string("US");
    s.license_record[0x2C * 2] = 0x12;
    return s;
}

} // namespace

// The pieces of the scrambling: the standard CRC-32 and Mersenne Twister, the generator's
// floats, the round trips.
TEST(save_codec_pieces) {
    const char* digits = "123456789";
    CHECK(save::crc32(ByteSpan(reinterpret_cast<const u8*>(digits), 9)) == 0xCBF43926u);
    save::Mt19937 mt(5489);
    CHECK(mt.next() == 3499211612u && mt.next() == 581869302u);
    // below(n): the draw's top 24 significant bits as a fraction of 2^32, times n.
    save::Mt19937 a(1), b(1);
    for (int i = 0; i < 100; ++i) {
        const u32 v = a.next();
        int bits = 32;
        while (bits && !(v >> (bits - 1))) --bits;
        const u64 top = bits > 24 ? (u64(v) >> (bits - 24)) << (bits - 24) : v;
        CHECK(b.below(1000) == u32(top * 1000 >> 32));
    }
    // ... on the EE's multiplier: a product just above a whole number can come out one below it (the program's j of the bit
    // shuffle, read from the program run in the interpreter, for the seed `key + slot` of a garage slot and the draw for bit i).
    struct Draw {
        u32 seed, i, j;
    };
    for (const Draw& d : {Draw{0xE9E064EBu + 422, 7158, 4280}, Draw{0xBFA8DE34u + 173, 5364, 4206}, Draw{0x0FA3A624u + 201, 6308, 3256}}) {
        save::Mt19937 m(d.seed);
        u32 j = 0;
        for (u32 i = 0x500 * 8 - 1; i >= d.i; --i) j = m.below(i + 1);
        CHECK(j == d.j);
    }
    // A slot shuffled on the exact product (as an emulator without the EE's multiplier writes it) still reads, the other way.
    {
        Bytes record(0x4B8);
        for (size_t i = 0; i < record.size(); ++i) record[i] = u8(i * 13 + 1);
        const u32 key = 0xE9E064EB, slot = 422;
        Bytes coded = save::encode_slot(ByteSpan(record.data(), record.size()), key, slot, 0x751C9383);
        Bytes other = coded;
        save::unshuffle_bits(other.data(), other.size(), key + slot);
        save::shuffle_bits(other.data(), other.size(), key + slot, save::Product::Exact);
        CHECK(other != coded);
        for (const Bytes* b : {&coded, &other}) {
            const std::optional<Bytes> back = save::decode_slot(ByteSpan(b->data(), b->size()), key, slot);
            CHECK(back && std::memcmp(back->data(), record.data(), record.size()) == 0);
        }
    }
    save::Lcg lcg(0);
    CHECK(lcg.next() == (17u ^ (17u << 16)));
    // A file of a payload and back; one bit changed fails the CRC.
    Bytes payload(1000);
    for (size_t i = 0; i < payload.size(); ++i) payload[i] = u8(i * 7 + 3);
    const Bytes file = save::scramble(payload, 0, 0x12345678);
    CHECK(file.size() == 0x400 && std::memcmp(file.data() + 8, payload.data(), 16) != 0);
    const std::optional<Bytes> back = save::unscramble(file, 0);
    CHECK(back && back->size() == 0x3F8 && std::memcmp(back->data(), payload.data(), payload.size()) == 0);
    Bytes broken = file;
    broken[100] ^= 1;
    CHECK(!save::unscramble(broken, 0));
    CHECK(!save::unscramble(file, 1)); // another key
    // The garage file's header and a slot.
    u8 h[0x40] = {};
    for (int i = 0; i < 0x40; ++i) h[i] = u8(i * 3);
    u8 plain[0x40];
    std::memcpy(plain, h, 0x40);
    save::encode_header(h, 0xABCD1234);
    CHECK(std::memcmp(h, plain, 0x40) != 0);
    save::decode_header(h, 0xABCD1234);
    CHECK(std::memcmp(h, plain, 0x40) == 0);
    Bytes record(0x4B8);
    for (size_t i = 0; i < record.size(); ++i) record[i] = u8(i);
    const Bytes slot = save::encode_slot(record, 0xABCD1234, 7, 0x55AA);
    const std::optional<Bytes> rec = save::decode_slot(slot, 0xABCD1234, 7);
    CHECK(slot.size() == 0x500 && rec && std::memcmp(rec->data(), record.data(), record.size()) == 0);
    CHECK(!save::decode_slot(slot, 0xABCD1234, 8)); // another slot's shuffle
}

// The shuffles' draws, worked out in whole numbers, against the program's float steps: random draws of every size and the
// draws at each side of a whole number, where the EE's multiplier now and then gives one less, for a garage slot's counts and
// larger ones, on both products.
TEST(save_shuffle_draws) {
    namespace ee = gt3r::ee;
    const auto to_float = [](u32 v) {
        if (v < 0x80000000u) return ee::from_int(s32(v));
        const u32 half = ee::from_int(s32(v >> 1 | (v & 1)));
        return ee::add(half, half);
    };
    int wrong = 0, one_less = 0;
    const auto check = [&](u32 draw, u32 n) {
        const u32 f = ee::mul(to_float(draw), 0x2F800000u), count = to_float(n);
        const u32 console = u32(ee::to_int(ee::mul(f, count)));
        const u32 exact = u32(ee::to_double(f) * ee::to_double(count)); // (48 bits: exact, then cut)
        wrong += save::draw_below(draw, n) != console;
        wrong += save::draw_below(draw, n, save::Product::Exact) != exact;
        one_less += console != exact;
    };
    u32 r = 1;
    const auto random = [&r] { return r ^= r << 13, r ^= r >> 17, r ^= r << 5; };
    const auto check_count = [&](u32 n, int rounds) {
        for (u32 draw : {0u, 1u, 255u, 256u, 0x7FFFFFFFu, 0x80000000u, 0xFFFFFFFFu}) check(draw, n);
        for (int i = 0; i < rounds; ++i) {
            const u32 draw = random();
            check(draw, n), check(draw >> (random() % 32), n);
            const u64 whole = ((u64(random() % n) << 32) + n - 1) / n; // the first draw that gives this number
            for (int d : {-256, -1, 0, 1, 255, 256, 512}) check(u32(whole + u64(s64(d))), n);
        }
    };
    for (u32 n = 1; n <= 0x540 * 8; ++n) check_count(n, 20);
    for (u32 n : {0x7FFFFFu, 0x800000u, 0x800001u, 0xFFFFFFu, 0x1000001u, 0x7FFFFFFFu}) check_count(n, 1000);
    for (int i = 0; i < 2000; ++i) check_count(1 + (random() & 0x7FFFFFFF) % (1u << (1 + random() % 30)), 20);
    CHECK(wrong == 0);
    CHECK(one_less > 100); // (the draws the whole numbers alone would get wrong are among them)
}

// The bytes of every slot of a full garage, both releases' coding (the CRC-32 of the slots as the program's float steps
// make them), one in 20 read back and then refused with a bit changed; a draw of 0 on either product.
TEST(save_garage_slot_bytes) {
    for (const auto& [coding, size, check] : {std::tuple{save::Coding::Retail, 0x4B8, 0x0F11000Bu}, std::tuple{save::Coding::OnlineTest, 0x500, 0x969D0CCFu}}) {
        const u32 key = 0xE9E064EB;
        Bytes all;
        int unread = 0, taken = 0;
        for (u32 i = 0; i < 1000; ++i) {
            Bytes record(size_t(size), 0);
            for (size_t k = 0; k < record.size(); ++k) record[k] = u8(k * 13 + i * 7 + 1);
            Bytes slot = save::encode_slot(record, key, i, 0x751C9383 + i, coding);
            all.insert(all.end(), slot.begin(), slot.end());
            if (i % 20) continue;
            const std::optional<Bytes> back = save::decode_slot(slot, key, i);
            unread += !back || std::memcmp(back->data(), record.data(), record.size()) != 0;
            // (One bit of the record or its CRC; the slot's last 0x38 bytes are not checked, and a bit's place is the shuffle's.)
            save::unshuffle_bits(slot.data(), slot.size(), key + i);
            slot[4 + i % 0x4B0] ^= u8(1 << (i / 20 % 8));
            save::shuffle_bits(slot.data(), slot.size(), key + i);
            taken += save::decode_slot(slot, key, i).has_value();
        }
        CHECK(save::crc32(all) == check);
        CHECK(unread == 0 && taken == 0);
    }
    // The shuffle seeded 924340 draws a 0 (for bit 6522): bit 0 on either product.
    for (save::Product how : {save::Product::Console, save::Product::Exact}) {
        save::Mt19937 mt(924340);
        u32 draw = 1;
        for (u32 i = 0x500 * 8 - 1; i >= 6522; --i) draw = mt.next();
        CHECK(draw == 0);
        CHECK(save::draw_below(draw, 6523, how) == 0);
        Bytes record(0x4B8, 0x5A);
        Bytes slot = save::encode_slot(record, 924340 - 7, 7, 0x1234);
        save::unshuffle_bits(slot.data(), slot.size(), 924340);
        save::shuffle_bits(slot.data(), slot.size(), 924340, how);
        const std::optional<Bytes> back = save::decode_slot(slot, 924340 - 7, 7);
        CHECK(back && std::memcmp(back->data(), record.data(), record.size()) == 0);
    }
}

// The game data: a new game's payload is valid; a game written and read back is the same game.
TEST(save_game_data_round_trip) {
    const save::Codes codes = made_up_codes();
    const Bytes fresh = save::write_game(menu::GameState(), codes);
    CHECK(fresh.size() == save::kPayloadSize && save::valid_game(fresh));
    // The new game's blocks: today 2005-04-02, no car, the rankings empty.
    CHECK(fresh[0xB8D4] == 0xD6 && fresh[0xB8D5] == 0x6F && fresh[0xB8D6] == 0x25);
    CHECK(fresh[0xB8E0] == 0xFF && fresh[0xB8F8] == 0xFF && fresh[0xB8F9] == 0x03);
    CHECK(fresh[0x26BA8] == 15 && fresh[0x26BA9] == '-');
    const menu::GameState s = a_game();
    const Bytes payload = save::write_game(s, codes);
    CHECK(save::valid_game(payload));
    menu::GameState t;
    std::vector<int> wanted;
    CHECK(save::read_game(payload, t, codes, &wanted));
    CHECK(t.username == "Driver" && t.score == 42 && t.total_prize_money == 98'000 && t.total_prize_cars == 3 && t.rank_counts == s.rank_counts);
    CHECK(t.today == s.today && t.diary.size() == 9 && t.diary[4].b1 == 4 && t.diary[8].code == s.diary[8].code && t.diary[3].word == 60'003);
    CHECK(t.garage.size() == 2 && t.garage[0].car == "car12" && t.garage[0].paint == 3 && t.garage[0].power == 28'000 && t.garage[0].weight == 1'180);
    CHECK(t.garage[0].day == s.today && t.garage[0].odometer == 15'000 && t.garage[0].ride_rank == 0 && t.garage[0].used);
    CHECK(!t.garage[1].used && t.garage[1].car == "car40" && t.garage[1].day == s.today - 3 && !t.garage[1].record && wanted.empty());
    // The car driven's record is in the game data.
    CHECK(t.riding_car == 0 && t.garage[0].record && t.garage[0].record->odometer() == 123'456 && t.garage[0].record->active_sheet() == 1);
    CHECK(t.garage[0].record->owned(17) && !t.garage[0].record->owned(18) && t.garage[0].record->sheet(2)[0x12F] == 7);
    CHECK(t.garage_key == 0xC0FFEE11 && t.garage_serial == 5 && t.race_units[10] == 0x00051231 && t.race_units[11] == 0xFFF0);
    CHECK(t.available_cars == s.available_cars && t.available_courses == s.available_courses && t.favorite_cars == s.favorite_cars);
    CHECK(t.presents[3] == 0x80000001 && t.suspended_racecode == "pr_gtworld_1000" && t.suspended == 1 && t.suspended_session == 2);
    CHECK(t.option_int("race_laps") == 5 && t.option_text("game_zone") == "US" && t.license_record[0x58] == 0x12);
    // Written again it is the same bytes.
    CHECK(save::write_game(t, codes) == payload);
    // A championship left after two of its five races: its entrants and their points come back.
    menu::GameState c = s;
    c.series = {"jp_mazda_roadster_0500", 2, 5, {}};
    for (int k = 0; k < 6; ++k) c.series.entrants.push_back({(u64(0) << 32) | u64(100 + k), k, 20 - 3 * k});
    c.suspend_series(true);
    menu::GameState back;
    CHECK(save::read_game(save::write_game(c, codes), back, codes));
    CHECK(back.suspended == 1 && back.suspended_racecode == "jp_mazda_roadster_0500" && back.suspended_session == 2);
    CHECK(back.series.label == "jp_mazda_roadster_0500" && back.series.races_run == 2 && back.series.race_count == 5 && back.series.entrants.size() == 6);
    if (back.series.entrants.size() == 6) CHECK(back.series.entrants[5].code == 105 && back.series.entrants[5].paint == 5 && back.series.entrants[5].points == 5);
    // The record keeps the last race's number from 0 (0x3EF0E8: the count - 1); the count comes back from the label, also from
    // a save that holds the count in that byte.
    CHECK(save::write_game(c, codes)[0x38870 + 0x22] == 4);
    menu::GameState count_kept = c; // (the record's bytes as they are, the race count in that byte)
    count_kept.championship_rest.assign(0x66, 0), count_kept.championship_rest[0] = 5, count_kept.series = {};
    CHECK(save::read_game(save::write_game(count_kept, codes), back, codes) && back.series.race_count == 5);
    // Left with Exit before its first race (0x119618, 0x119BD8 whatever the races run): kept with the field drawn at its start.
    menu::GameState none_run = s;
    none_run.series = {"jp_mazda_roadster_0500", 0, 5, {}};
    for (int k = 0; k < 6; ++k) none_run.series.entrants.push_back({u64(200 + k), k + 1, 0});
    none_run.suspend_series(true);
    CHECK(none_run.suspended == 1 && none_run.suspended_session == 0);
    CHECK(save::read_game(save::write_game(none_run, codes), back, codes) && back.suspended == 1 && back.series.races_run == 0);
    CHECK(back.series.label == "jp_mazda_roadster_0500" && back.series.race_count == 5 && back.series.entrants.size() == 6);
    for (size_t k = 0; k < back.series.entrants.size(); ++k)
        CHECK(back.series.entrants[k].code == 200 + k && back.series.entrants[k].paint == s32(k) + 1 && back.series.entrants[k].points == 0);
    c.suspend_series(false);
    CHECK(save::read_game(save::write_game(c, codes), back, codes) && back.suspended == 0 && back.series.entrants.empty());
    // A series with no label (none started) is closed, not kept.
    menu::GameState unnamed = s;
    unnamed.suspended = 0, unnamed.suspended_racecode.clear(), unnamed.series = {};
    unnamed.suspend_series(true);
    CHECK(unnamed.suspended == 0 && unnamed.suspended_racecode.empty());
    // A save that keeps a championship without a race code reads as closed.
    unnamed.suspended = 1, unnamed.suspended_session = 1;
    CHECK(save::read_game(save::write_game(unnamed, codes), back, codes) && back.suspended == 0 && back.series.label.empty());
    // Not a game: another length or a broken CRC.
    Bytes bad = payload;
    bad[0x5000] ^= 0x40;
    CHECK(!save::valid_game(bad) && !save::read_game(bad, t, codes));
}

// The mods' courses' records are beside the save's folder: read back into the same game only, and gone with the save.
TEST(save_mod_course_records) {
    const std::string dir = (std::filesystem::temp_directory_path() / "gt4r-save-test-mod-courses").string();
    std::filesystem::remove_all(dir);
    save::GameSave card(dir, made_up_codes());
    menu::GameState s = a_game();
    const u64 course = 0x4000000040001234ull;
    const int unit = s.course_unit(course, true);
    CHECK(unit == int(menu::kCourseUnits));
    CHECK(card.save_new(s, "Game Data") == save::Result::Ok);
    const auto records = [&] {
        size_t n = 0;
        for (const auto& e : std::filesystem::directory_iterator(dir)) n += e.path().extension() == ".modcourses";
        return n;
    };
    CHECK(records() == 0); // (a unit without a record is not kept)
    s.course_record[size_t(unit) * menu::kCourseUnit + 0x20] ^= 0x5A;
    CHECK(card.save(s) == save::Result::Ok && records() == 1);
    CHECK(std::filesystem::file_size(card.folder() + "BASCUS-97328GAMEDATA") == 0x3A0C0); // (the game's own file as it was)
    menu::GameState t;
    CHECK(save::GameSave(dir, made_up_codes()).load(t) == save::Result::Ok);
    CHECK(t.course_record == s.course_record && t.course_unit(course, false) == unit);
    // The records of another game (another garage key) are not this one's.
    std::filesystem::path file;
    for (const auto& e : std::filesystem::directory_iterator(dir))
        if (e.path().extension() == ".modcourses") file = e.path();
    std::string text;
    { std::ifstream in(file); text.assign(std::istreambuf_iterator<char>(in), {}); }
    const size_t key = text.find("key ") + 4;
    text[key] = text[key] == '0' ? '1' : '0';
    { std::ofstream(file) << text; }
    menu::GameState u;
    CHECK(save::GameSave(dir, made_up_codes()).load(u) == save::Result::Ok && u.course_unit(course, false) == -1);
    CHECK(card.remove() == save::Result::Ok && records() == 0);
    std::filesystem::remove_all(dir);
}

// A card's folder: a new save, saved over, loaded into another game; the garage's cars come
// back from their slots and the credits from the garage file's header. An older game data file of
// the same game is loaded as the program loads it, taking the garage file's serial and credits;
// a garage file of another save is refused.
TEST(save_card_folder) {
    const std::string dir = (std::filesystem::temp_directory_path() / "gt4r-save-test-card").string();
    std::filesystem::remove_all(dir);
    save::GameSave card(dir, made_up_codes());
    CHECK(card.connected() && card.exists() == 1);
    menu::GameState s = a_game();
    s.garage[1].used = true, s.garage[1].record.emplace(), s.garage[1].record->set_odometer(777);
    CHECK(card.save_new(s, "Game Data") == save::Result::Ok);
    CHECK(card.exists() == 0 && s.garage_serial == 2);
    CHECK(std::filesystem::file_size(card.folder() + "BASCUS-97328GAMEDATA") == 0x3A0C0 && std::filesystem::file_size(card.folder() + "garage") == 0x40 + 1000 * 0x500);
    s.money = 5'000;
    CHECK(card.save(s) == save::Result::Ok && s.garage_serial == 3);
    save::GameSave other(dir, made_up_codes());
    menu::GameState t;
    CHECK(other.load(t) == save::Result::Ok);
    CHECK(t.money == 5'000 && t.username == "Driver" && t.garage_count() == 2 && t.garage[1].record && t.garage[1].record->odometer() == 777);
    CHECK(t.garage[0].record && t.garage[0].record->odometer() == 123'456 && t.garage_serial == 2 && t.garage_key == s.garage_key);
    // A slot with a changed byte (places 0 and 1 hold records): that car comes as its entry describes it, the other whole.
    {
        const auto flip = [&] { // (closed again each time: Windows does not let the game read a file open for writing)
            std::fstream garage(card.folder() + "garage", std::ios::in | std::ios::out | std::ios::binary);
            const std::streamoff at = 0x40 + 0x500 + 0x100;
            const int held = (garage.seekg(at), garage.get());
            garage.seekp(at), garage.put(char(held ^ 0xFF));
            return bool(garage.flush());
        };
        CHECK(flip());
        menu::GameState damaged;
        CHECK(save::GameSave(dir, made_up_codes()).load(damaged) == save::Result::Ok);
        CHECK(damaged.garage_count() == 2 && damaged.garage[0].record && !damaged.garage[1].record && !(damaged.garage[1].kept_flags & 2));
        CHECK(!card.read_garage_record(1, s.garage_key) && card.read_garage_record(0, s.garage_key));
        CHECK(flip());
    }
    // Saved again from the loaded game: still one save.
    t.money = 6'000;
    CHECK(other.save(t) == save::Result::Ok);
    menu::GameState u;
    CHECK(save::GameSave(dir, made_up_codes()).load(u) == save::Result::Ok && u.money == 6'000 && u.garage_serial == 2); // garage {2, 3}
    // This game data (serial 2) kept; three saves more make the garage file's serials {4, 5}. The kept game data beside it is
    // loaded with the file's first serial, and its next save is one with the file.
    const std::string data = card.folder() + "BASCUS-97328GAMEDATA";
    const std::string older = dir + "-older";
    std::filesystem::copy_file(data, older, std::filesystem::copy_options::overwrite_existing);
    u.money = 6'500;
    save::GameSave again(dir, made_up_codes());
    CHECK(again.save(u) == save::Result::Ok && u.garage_serial == 3); // {2, 3}
    CHECK(again.save(u) == save::Result::Ok && u.garage_serial == 4); // {4, 3}
    CHECK(again.save(u) == save::Result::Ok && u.garage_serial == 5); // {4, 5}
    std::filesystem::copy_file(older, data, std::filesystem::copy_options::overwrite_existing);
    menu::GameState w;
    save::GameSave kept(dir, made_up_codes());
    CHECK(kept.load(w) == save::Result::Ok && w.garage_serial == 4 && w.money == 6'500 && w.username == "Driver");
    CHECK(kept.save(w) == save::Result::Ok && w.garage_serial == 5);
    CHECK(save::GameSave(dir, made_up_codes()).load(w) == save::Result::Ok && w.garage_serial == 4);
    std::filesystem::remove(older);
    // A game data file of another save beside this garage file.
    menu::GameState stranger = a_game();
    stranger.garage_key = 0x1111;
    std::filesystem::remove_all(dir + "/x");
    save::GameSave elsewhere(dir + "/x", made_up_codes());
    CHECK(elsewhere.save_new(stranger, "Game Data") == save::Result::Ok);
    std::filesystem::copy_file(elsewhere.folder() + "BASCUS-97328GAMEDATA", card.folder() + "BASCUS-97328GAMEDATA", std::filesystem::copy_options::overwrite_existing);
    menu::GameState v;
    CHECK(save::GameSave(dir, made_up_codes()).load(v) == save::Result::DifferentMemoryCard && v.username.empty());
    std::filesystem::remove_all(dir);
}

// A memory card image: a saved game put into a new card image and into another card's image
// (that card's own save kept), read back from it file for file and loaded; an image dropped in
// the card's folder stands for the card when the folder has no game.
TEST(save_card_image) {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "gt4r-save-test-image";
    fs::remove_all(dir);
    save::GameSave card((dir / "a").string(), made_up_codes());
    menu::GameState s = a_game();
    s.money = 77'000;
    CHECK(card.save_new(s, "Game Data") == save::Result::Ok);
    std::string why;
    const Bytes image = save::export_card((dir / "a").string(), std::nullopt, &why);
    CHECK(save::is_card_image(image) && why.empty());
    // Another card with a save of another game: both on the card made from it.
    gt3r::ps2::McDir other;
    other.name = "BASCUS-97102GAMEDATA";
    other.files.push_back({"BASCUS-97102GAMEDATA", Bytes(5000, 0x5A)});
    const Bytes base = gt3r::ps2::make_card({other});
    const Bytes both = save::export_card((dir / "a").string(), ByteSpan(base), &why);
    const std::vector<gt3r::ps2::McDir> dirs = gt3r::ps2::read_card(both);
    CHECK(dirs.size() == 2 && dirs[0].name == "BASCUS-97102GAMEDATA" && dirs[1].name == "BASCUS-97328GAMEDATA");
    // The game's files in the order the game writes them.
    CHECK(dirs[1].files.size() >= 2 && dirs[1].files[0].name == "garage" && dirs[1].files[1].name == "BASCUS-97328GAMEDATA");
    // The same card as a 16 MB card (the superblock's cluster count gives the size) and as a
    // 32 MB one without its spare bytes, as emulators make them.
    auto larger = [&image](u32 clusters, bool spare) {
        Bytes big = image;
        big.resize(size_t(clusters) * 2 * 528, 0xFF);
        std::memcpy(&big[0x30], &clusters, 4);
        if (spare) return big;
        Bytes plain;
        for (size_t p = 0; p < big.size(); p += 528) plain.insert(plain.end(), big.begin() + std::ptrdiff_t(p), big.begin() + std::ptrdiff_t(p + 512));
        return plain;
    };
    const Bytes big = larger(16384, true), big_plain = larger(32768, false);
    CHECK(save::is_card_image(big) && big.size() == 0x1080000 && save::is_card_image(big_plain) && big_plain.size() == 0x2000000);
    for (const Bytes* from : {&image, &both, &big, &big_plain}) {
        fs::remove_all(dir / "b");
        const save::CardImageResult r = save::import_card(*from, (dir / "b").string());
        CHECK(r.ok);
        for (const char* f : {"BASCUS-97328GAMEDATA", "garage"}) {
            std::ifstream x(dir / "a" / "BASCUS-97328GAMEDATA" / f, std::ios::binary), y(dir / "b" / "BASCUS-97328GAMEDATA" / f, std::ios::binary);
            CHECK(Bytes((std::istreambuf_iterator<char>(x)), {}) == Bytes((std::istreambuf_iterator<char>(y)), {}));
        }
        menu::GameState t;
        CHECK(save::GameSave((dir / "b").string(), made_up_codes()).load(t) == save::Result::Ok && t.money == 77'000 && t.username == "Driver");
    }
    // Not a card, a card without the game.
    CHECK(!save::import_card(Bytes(100, 0), (dir / "c").string()).ok && !save::import_card(base, (dir / "c").string()).ok);
    // A card image dropped in an empty card folder.
    fs::create_directories(dir / "d");
    {
        std::ofstream out(dir / "d" / "Mcd001.ps2", std::ios::binary);
        out.write(reinterpret_cast<const char*>(both.data()), std::streamsize(both.size()));
    }
    CHECK(save::import_dropped_card((dir / "d").string()).ok && save::GameSave((dir / "d").string(), made_up_codes()).exists() == 0);
    CHECK(!save::import_dropped_card((dir / "d").string()).ok); // the folder has its game now
    fs::remove_all(dir);
}

// The options a game keeps beside the numbers: the race display's parts as bits of one word (a new
// game's 0x3FA, as the original's saved game has it), 16:9, the two screen settings of four
// numbers; and what the rest of the game reads of them (menu/game_settings.h).
TEST(save_options_display_picture) {
    const save::Codes codes = made_up_codes();
    menu::GameState fresh;
    fresh.option_defaults("us");
    const Bytes p = save::write_game(fresh, codes);
    auto word = [&p](size_t at) { return u32(p[at]) | u32(p[at + 1]) << 8 | u32(p[at + 2]) << 16 | u32(p[at + 3]) << 24; };
    CHECK(word(0x38928 + 0x1140) == 0x3FA && word(0x38928 + 0x1184) == 3 && word(0x38928 + 0x1194) == 0);
    menu::GameSettings d = menu::settings_of(fresh);
    CHECK(d.display.map && !d.display.steering && d.display.g_meter && !d.replay_display && d.race_picture[0] == 3 && d.velocity.factor < 1);
    CHECK(!d.display.config); // (bit 10: the lap's line without "L1/3" in a new game)
    CHECK(d.menu.music > 0.89f && d.menu.music < 0.9f && d.automatic && d.demo_after_s == 20);
    menu::GameState s = fresh;
    s.options["race_display_map"] = 0, s.options["race_display_steering"] = 1, s.options["wide_mode"] = 1, s.options["race_display_config"] = 1;
    s.options["race_color_correction"] = std::string("-2 1 4 -5"), s.options["menu_bgm"] = 0, s.options["race_se_volume_raw"] = 64;
    const Bytes q = save::write_game(s, codes);
    menu::GameState t;
    CHECK(save::read_game(q, t, codes));
    const menu::GameSettings e = menu::settings_of(t);
    CHECK(!e.display.map && e.display.steering && e.display.config && e.wide && e.race_picture == (std::array<int, 4>{-2, 1, 4, -5}) && e.replay_picture[0] == 0);
    CHECK(e.menu.music == 0 && e.race.effects == 0.5f);
    CHECK(save::write_game(t, codes) == q);
}

// Japan's game data (save/game_data.h Layout): the screen settings and the slide show's transition time where its options
// block keeps them, the blocks after it 0x20 later, the header for its length; and back. A Japanese card's folder is Gran
// Turismo 4's game data, not Prologue's.
TEST(save_japan_layout) {
    const save::Codes codes = made_up_codes();
    menu::GameState s;
    s.option_defaults("jp");
    s.username = "Driver";
    s.options["race_color_correction"] = std::string("-2 1 4 -5"), s.options["replay_color_correction"] = std::string("1 2 3 4");
    s.options["album_slide_transition_time"] = 7;
    s.major_menu_project = "gtmode";
    const Bytes us = save::write_game(s, codes);
    const Bytes jp = save::to_layout(us, save::Layout::Japan);
    constexpr size_t kOption = 0x38928;
    CHECK(jp.size() == 0x3A0A0 && word(jp, 4) == u32(-s32(0x3A0A0 - 0x10)) && word(jp, kOption + 8) == 0x11D8 && word(us, kOption + 8) == 0x11C0);
    CHECK(s32(word(jp, kOption + 0x1180)) == -2 && s32(word(jp, kOption + 0x118C)) == -5 && word(jp, kOption + 0x1190) == 1 && word(jp, kOption + 0x11A0) == 7);
    CHECK(s32(word(us, kOption + 0x1184)) == -2 && word(us, kOption + 0x1194) == 1 && word(us, kOption + 0x1180) == 7);
    CHECK(std::memcmp(jp.data() + 0x39AF0 + 0x20, us.data() + 0x39AF0, us.size() - 0x39AF0) == 0); // (the context's menu last)
    const std::optional<Bytes> back = save::from_layout(jp, save::Layout::Japan);
    CHECK(back && *back == us && !save::from_layout(us, save::Layout::Japan) && !save::from_layout(jp, save::Layout::Us));
    CHECK(save::layout_of_product("BISCPS-17001") == save::Layout::Japan && save::layout_of_product("BISCAJ-30007") == save::Layout::Japan && save::layout_of_product("BASCUS-97328") == save::Layout::Us);
    CHECK(save::is_prologue_product("BISCPS-15055") && !save::is_prologue_product("BISCPS-17001") && !save::is_prologue_product("BASCUS-97328"));
    // A Japanese card's save and load.
    const std::string dir = (std::filesystem::temp_directory_path() / "gt4r-save-test-japan").string();
    std::filesystem::remove_all(dir);
    save::GameSave card(dir, codes, {}, "BISCPS-17001");
    CHECK(card.save_new(s, "Game Data") == save::Result::Ok);
    CHECK(std::filesystem::file_size(card.folder() + "BISCPS-17001GAMEDATA") == 0x3A0C0 && std::filesystem::exists(card.folder() + "garage"));
    menu::GameState t;
    CHECK(save::GameSave(dir, codes, {}, "BISCPS-17001").load(t) == save::Result::Ok);
    CHECK(t.username == "Driver" && t.major_menu_project == "gtmode" && menu::settings_of(t).race_picture == (std::array<int, 4>{-2, 1, 4, -5}));
    std::filesystem::remove_all(dir);
}

// Japan's language_for_unit (Option +0x10, a u32 language; the US and European programs keep three unit bytes there): the
// units by it as Japan's cases give them (British English km/h with BHP), carried at this layout's +0x13 and written as
// Japan's word; read back, the language and the units by it. The US layout of a US game keeps its three units.
TEST(save_japan_language_for_unit) {
    const save::Codes codes = made_up_codes();
    CHECK(menu::japan_units(0) == (std::array<u8, 3>{0, 0, 0}) && menu::japan_units(1) == (std::array<u8, 3>{1, 1, 1}));
    CHECK(menu::japan_units(2) == (std::array<u8, 3>{0, 2, 0}) && menu::japan_units(3) == (std::array<u8, 3>{0, 3, 0}));
    CHECK(menu::japan_units(5) == (std::array<u8, 3>{0, 5, 0}) && menu::japan_units(7) == (std::array<u8, 3>{0, 5, 0}));
    CHECK(menu::japan_units(8) == (std::array<u8, 3>{0, 0, 0}) && menu::japan_units(11) == (std::array<u8, 3>{0, 0, 0}));
    menu::GameState s;
    s.unit_language = "JP";
    s.option_defaults("jp");
    CHECK(s.option_text("language_for_unit") == "JP" && s.option_text("unit_velocity") == "KMPH");
    s.options["language_for_unit"] = std::string("GB");
    s.units_by_language("GB");
    CHECK(s.option_text("unit_velocity") == "KMPH" && s.option_text("unit_power") == "BHP" && s.option_text("unit_torque") == "KGFM");
    const Bytes us = save::write_game(s, codes);
    const Bytes jp = save::to_layout(us, save::Layout::Japan);
    constexpr size_t kOption = 0x38928;
    CHECK(word(jp, kOption + 0x10) == 2 && us[kOption + 0x13] == 2);
    const std::optional<Bytes> back = save::from_layout(jp, save::Layout::Japan);
    CHECK(back && *back == us);
    menu::GameState t;
    t.unit_language = "JP";
    t.option_defaults("jp");
    CHECK(back && save::read_game(*back, t, codes));
    CHECK(t.option_text("language_for_unit") == "GB" && t.option_text("unit_power") == "BHP" && t.option_text("unit_velocity") == "KMPH");
    // Japan's file with US English for the units: mph, HP, ft.lb.
    menu::GameState u = s;
    u.options["language_for_unit"] = std::string("US");
    const std::optional<Bytes> us_back = save::from_layout(save::to_layout(save::write_game(u, codes), save::Layout::Japan), save::Layout::Japan);
    menu::GameState v;
    v.unit_language = "JP";
    v.option_defaults("jp");
    CHECK(us_back && save::read_game(*us_back, v, codes) && v.option_text("unit_velocity") == "MPH" && v.option_text("unit_power") == "HP" &&
          v.option_text("unit_torque") == "FTLB");
    // A US game: no language_for_unit, its own units, +0x13 left as it was.
    menu::GameState w;
    w.option_defaults("uk");
    const Bytes uk = save::write_game(w, codes);
    CHECK(uk[kOption + 0x10] == 1 && uk[kOption + 0x11] == 2 && uk[kOption + 0x12] == 1 && uk[kOption + 0x13] == 0 && !w.options.count("language_for_unit"));
}

// A Japanese card's save that builds before the release's own layout wrote in Prologue's format (the profile's name, no
// garage file): read as the game with that name, and the next save writes the release's files in its place, under the title
// its icon.sys gave. The save editor says what to do with it.
TEST(save_japan_earlier_format) {
    const save::Codes codes = made_up_codes();
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "gt4r-save-test-japan-earlier";
    std::filesystem::remove_all(dir);
    const std::filesystem::path folder = dir / "BISCPS-17001GAMEDATA";
    std::filesystem::create_directories(folder);
    menu::GameState old;
    old.username = "Earlier";
    auto put = [](const std::filesystem::path& p, const Bytes& b) {
        std::ofstream out(p, std::ios::binary);
        out.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
    };
    put(folder / "BISCPS-17001GAMEDATA", save::write_prologue(old));
    Bytes sys(0x3C4, 0); // (the earlier save's icon.sys: its title at +0xC0 in full-width letters)
    const u8 title[] = {0x82, 0x66, 0x82, 0x81, 0x82, 0x8D, 0x82, 0x85, 0x81, 0x40, 0x82, 0x63, 0x82, 0x81, 0x82, 0x94, 0x82, 0x81}; // "Game Data"
    std::memcpy(sys.data() + 0xC0, title, sizeof title);
    put(folder / "icon.sys", sys);
    CHECK(save::is_earlier_japan_save("BISCPS-17001", save::write_prologue(old)) && !save::is_earlier_japan_save("BISCPS-15055", save::write_prologue(old)));

    save::GameSave card(dir.string(), codes, {}, "BISCPS-17001");
    CHECK(card.exists() == 0);
    menu::GameState s;
    s.option_defaults("jp");
    s.money = 10'000;
    CHECK(card.load(s) == save::Result::Ok);
    CHECK(s.username == "Earlier" && s.money == 10'000);
    menu::GameState other;
    CHECK(card.load_instance(other) == save::Result::Ok && other.username == "Earlier");
    std::string why;
    const auto place = save::edit_place(dir.string(), "BISCPS-17001", &why);
    CHECK(place && !save::read_files(*place, "BISCPS-17001", &why) && why.find("earlier build") != std::string::npos);

    // The next save: the release's game data and garage file in the same folder.
    s.money = 54'321;
    CHECK(card.save(s) == save::Result::Ok);
    CHECK(std::filesystem::exists(folder / "garage") && std::filesystem::file_size(folder / "BISCPS-17001GAMEDATA") == 0x3A0C0);
    menu::GameState t;
    t.option_defaults("jp");
    CHECK(save::GameSave(dir.string(), codes, {}, "BISCPS-17001").load(t) == save::Result::Ok);
    CHECK(t.username == "Earlier" && t.money == 54'321);
    CHECK(card.save(t) == save::Result::Ok); // (written over now, as any save of the release)
    CHECK(save::GameSave(dir.string(), codes, {}, "BISCPS-17001").load(t) == save::Result::Ok && t.money == 54'321);
    std::filesystem::remove_all(dir);
}

// Saving an installed paint must never put its list position in a stock car record.
TEST(save_card_garage_livery) {
    struct ResetPaints {
        std::shared_ptr<const gt3r::race::CustomPaints> original = gt3r::race::custom_paints();
        ~ResetPaints() { gt3r::race::set_custom_paints(original); }
    } reset;
    auto install = [](std::initializer_list<const char*> names, int preceding = 0) {
        auto paints = std::make_shared<gt3r::race::CustomPaints>();
        paints->add_model("car12", {0u, 0xFFFFFFu});
        for (int i = 0; i < preceding; ++i) {
            gt3r::race::CustomPaint p;
            p.model = "car12", p.file = p.id = "other/" + std::to_string(i);
            CHECK(paints->add(p));
        }
        for (const char* name : names) {
            gt3r::race::CustomPaint p;
            p.model = "car12", p.mod = "team", p.id = p.mod + "/" + name, p.file = p.id + "/livery.ini";
            p.finish = 1;
            CHECK(paints->add(p));
        }
        gt3r::race::set_custom_paints(paints);
    };
    const std::string dir = (std::filesystem::temp_directory_path() / "gt4r-save-garage-livery").string();
    std::filesystem::remove_all(dir);
    const auto codes = made_up_codes();
    save::GameSave card(dir, codes);
    auto s = a_game();
    s.garage.clear();
    install({"Red Team", "Blue"});
    // Three cars of one model, including an undriven prize with no garage record.
    for (int pick : {2, 3, 2}) {
        menu::GarageEntry e;
        e.car = "car12", e.paint = pick, e.day = s.today;
        if (s.garage.size() < 2) {
            e.record.emplace();
            for (int i = 0; i < 3; ++i) e.record->sheet(i)[0x18] = u8(pick);
            e.record->set_odometer(789);
        }
        s.add_car(e);
    }
    CHECK(card.save_new(s, "Game Data") == save::Result::Ok);
    CHECK(s.garage[0].paint == 2 && s.garage[1].record->active()[0x18] == 3);
    const auto native = card.read_normalized_game();
    menu::GameState stock;
    CHECK(native && save::read_game(*native, stock, codes) && stock.garage.size() == 3);
    if (stock.garage.size() != 3) return;
    for (const auto& e : stock.garage) CHECK(e.paint == 1 && e.livery.empty());
    CHECK(stock.garage[0].record && stock.garage[0].record->active()[0x18] == 1);
    for (int slot : {0, 1}) {
        const auto r = card.read_garage_record(slot, s.garage_key);
        CHECK(r && r->odometer() == 789);
        if (r) for (int i = 0; i < 3; ++i) CHECK(r->sheet(i)[0x18] == 1);
    }

    install({"Blue", "Red Team"});
    menu::GameState loaded;
    CHECK(card.load(loaded) == save::Result::Ok && loaded.garage.size() == 3);
    if (loaded.garage.size() != 3) return;
    CHECK(loaded.garage[0].paint == 3 && loaded.garage[1].paint == 2 && loaded.garage[2].paint == 3);
    CHECK(!loaded.garage[2].record);
    for (int slot : {0, 1}) {
        const auto& e = loaded.garage[size_t(slot)];
        CHECK(e.record && e.record->odometer() == 789);
        if (e.record) for (int i = 0; i < 3; ++i) CHECK(e.record->sheet(i)[0x18] == 3 - slot);
    }
    // Moving just past the signed paint limit and back while the game is running.
    for (int n : {126, 125}) {
        install({"Red Team"}, n);
        auto& e = loaded.garage[0];
        e.refresh_livery();
        CHECK(e.paint == (n == 126 ? 1 : 127) && e.record && e.record->active()[0x18] == e.paint);
    }
    // Leave an unrelated paint at the old position. Saving with the mod off
    // must preserve the original choice, even when that slot is occupied.
    install({"Other", "Blue"});
    CHECK(card.load(loaded) == save::Result::Ok);
    CHECK(loaded.garage[0].paint == 1 && loaded.garage[0].livery == "team/Red Team");
    CHECK(loaded.garage[0].record && loaded.garage[0].record->active()[0x18] == 1);
    CHECK(card.save(loaded) == save::Result::Ok);
    // A mod can provide both the model and its liveries. Keep both when the model is absent.
    auto removed = codes;
    removed.label = [&](u64 code) { return code == 12 ? std::string() : codes.label(code); };
    save::GameSave without_model(dir, removed);
    CHECK(without_model.load(loaded) == save::Result::Ok && loaded.garage[0].missing());
    CHECK(without_model.save(loaded) == save::Result::Ok);
    install({"Blue", "Other", "Red Team"});
    CHECK(card.load(loaded) == save::Result::Ok && loaded.garage[0].paint == 4 && loaded.garage[2].paint == 4);
    // Selling and replacing even with the same model and finish clears the ID.
    loaded.garage[2].used = false;
    menu::GarageEntry replacement;
    replacement.car = "car12", replacement.paint = 1, replacement.day = loaded.today;
    CHECK(loaded.add_car(replacement) == 2);
    CHECK(card.save(loaded) == save::Result::Ok && card.load(loaded) == save::Result::Ok);
    CHECK(loaded.garage[2].paint == 1 && loaded.garage[2].livery.empty());
    CHECK(loaded.garage[0].paint == 4);
    // An older companion with the right key and cars still belongs to a different save.
    const std::string sidecar = dir + "/BASCUS-97328GAMEDATA.modevents";
    std::filesystem::rename(sidecar, sidecar + ".old");
    CHECK(card.save(loaded) == save::Result::Ok && card.save(loaded) == save::Result::Ok);
    std::filesystem::copy_file(sidecar + ".old", sidecar, std::filesystem::copy_options::overwrite_existing);
    CHECK(card.load(loaded) == save::Result::Ok);
    for (const auto& e : loaded.garage) CHECK(e.paint == 1 && e.livery.empty());
    // Copying just the original save folder leaves a regular factory-painted garage.
    std::filesystem::remove(sidecar);
    CHECK(card.load(loaded) == save::Result::Ok);
    for (const auto& e : loaded.garage) CHECK(e.paint == 1 && e.livery.empty());
    std::filesystem::remove_all(dir);
}

// A championship with more than six entrants: the stock game data keeps the first six; the sidecar keeps
// the rest (code, paint, points) and they come back on load. A mismatched label is ignored.
TEST(save_card_keeps_championship_entrants_past_six) {
    const std::string dir = (std::filesystem::temp_directory_path() / "gt4r-save-test-extras").string();
    std::filesystem::remove_all(dir);
    const save::Codes codes = made_up_codes();
    save::GameSave card(dir, codes);
    menu::GameState s = a_game();
    s.series = {"am_x_m_many_0200", 1, 2, {}};
    for (int k = 0; k < 8; ++k) {
        menu::GameState::Series::Entrant e;
        e.code = u64(100 + k), e.paint = k, e.points = 30 - 2 * k;
        if (k == 7) e.livery = "team/red";
        s.series.entrants.push_back(e);
    }
    s.suspend_series(true);
    CHECK(card.save_new(s, "Game Data") == save::Result::Ok);
    // The stock game data alone still holds six.
    menu::GameState stock;
    CHECK(save::read_game(save::write_game(s, codes), stock, codes) && stock.series.entrants.size() == 6);
    const std::string sidecar = dir + "/BASCUS-97328GAMEDATA.modevents";
    std::string text;
    { std::ifstream in(sidecar); text.assign(std::istreambuf_iterator<char>(in), {}); }
    CHECK(text.find("@entrants am_x_m_many_0200") != std::string::npos);
    CHECK(text.find("@entrant 6 ") != std::string::npos && text.find("@entrant 7 ") != std::string::npos);
    // Entries outside the extended grid must leave the saved field intact.
    std::ofstream(sidecar, std::ios::app) << "@entrant 0 1234 1 1\n@entrant 32 1234 1 1\n";
    menu::GameState loaded;
    CHECK(save::GameSave(dir, codes).load(loaded) == save::Result::Ok);
    CHECK(loaded.suspended && loaded.series.label == "am_x_m_many_0200" && loaded.series.entrants.size() == 8);
    if (loaded.series.entrants.size() == 8)
        for (int k = 0; k < 8; ++k) {
            const auto& e = loaded.series.entrants[size_t(k)];
            CHECK(e.code == u64(100 + k) && e.paint == k && e.points == 30 - 2 * k);
        }
    if (loaded.series.entrants.size() == 8) CHECK(loaded.series.entrants[7].livery == "team/red");
    // A sidecar naming another championship is ignored: the stock six stay.
    std::string other = text;
    const size_t at = other.find("am_x_m_many_0200");
    if (at != std::string::npos) other.replace(at, 15, "am_x_m_other_0200");
    std::ofstream out(sidecar, std::ios::binary | std::ios::trunc);
    out << other;
    out.close();
    menu::GameState ignored;
    CHECK(save::GameSave(dir, codes).load(ignored) == save::Result::Ok && ignored.series.entrants.size() == 6);
    std::filesystem::remove_all(dir);
}

// The campaign companion carries the same extra entrants.
TEST(save_campaign_keeps_championship_entrants_past_six) {
    const auto root = (std::filesystem::temp_directory_path() / "gt4r_campaign_save_extras").string();
    host::remove_all(root);
    auto catalog = std::make_shared<campaign::Catalog>();
    auto& d = catalog->disc;
    d.key = "SCUS-97328", d.product = "BASCUS-97328";
    campaign::Libraries books(root, d);
    auto library = books.library("club");
    auto codes = made_up_codes();
    auto c = std::make_shared<campaign::Resolved>();
    c->catalog = catalog, c->manifest.id = "club", c->manifest.name = "Career club", c->fingerprint = "123";
    codes.campaign = c;
    auto s = a_game();
    s.series = {"am_x_m_many_0200", 1, 2, {}};
    for (int k = 0; k < 8; ++k) {
        menu::GameState::Series::Entrant e;
        e.code = u64(100 + k), e.paint = k, e.points = 30 - 2 * k;
        s.series.entrants.push_back(e);
    }
    s.garage[0].livery = "team/absent";
    s.garage[0].finish = 1;
    s.suspend_series(true);
    const std::string path = library.new_card();
    auto game = library.open(path, codes);
    CHECK(game.save_new(s, "Game Data") == save::Result::Ok);
    menu::GameState loaded;
    CHECK(library.open(path, codes).load(loaded) == save::Result::Ok && loaded.series.entrants.size() == 8);
    if (loaded.series.entrants.size() == 8) CHECK(loaded.series.entrants[7].code == 107 && loaded.series.entrants[7].points == 16);
    CHECK(!loaded.garage.empty() && loaded.garage[0].livery == "team/absent" && loaded.garage[0].paint == 1);
    std::filesystem::remove_all(root);
}

TEST(campaign_save_editor_round_trip) {
    const auto root = (std::filesystem::temp_directory_path() / "gt4r_campaign_edit").string();
    host::remove_all(root);
    auto catalog = std::make_shared<campaign::Catalog>();
    auto& disc = catalog->disc;
    disc.key = "SCUS-97328", disc.product = "BASCUS-97328";
    campaign::Libraries books(root, disc);
    auto library = books.library("club");
    auto codes = made_up_codes();
    auto c = std::make_shared<campaign::Resolved>();
    c->catalog = catalog, c->manifest.id = "club", c->manifest.name = "Club", c->fingerprint = "v1";
    codes.campaign = c;
    const auto path = library.new_card(), base = library.game_file(path);
    auto s = a_game();
    s.series = {"am_x_m_many_0200", 1, 2, {}};
    s.series.entrants.resize(8);
    s.series.entrants[7].points = 42;
    s.series.entrants[7].livery = "team/sunset";
    s.garage[0].livery = "team/absent";
    s.garage[0].finish = 1;
    s.mod_race_units["round:removed/old"] = 2;
    s.suspend_series(true);
    CHECK(library.open(path, codes).save_new(s, "Game Data") == save::Result::Ok);
    const auto place = save::edit_place(base, disc.product);
    CHECK(place);
    if (!place) return;
    c->fingerprint = "wrong";
    CHECK(!save::SaveDocument::open(*place, codes, disc.product));
    c->fingerprint = "v1";
    c->manifest.save_version = 2;
    CHECK(!save::SaveDocument::open(*place, codes, disc.product));
    c->manifest.save_version = 1;
    auto doc = save::SaveDocument::open(*place, codes, disc.product);
    CHECK(doc && !doc->changed());
    if (!doc) return;
    const auto companion = save::edit_place(base + ".campaign", disc.product);
    CHECK(companion && companion->path == place->path);
    auto other = save::SaveDocument::open(*place, codes, disc.product);
    const auto game = host::read(base);
    doc->state.mod_race_units["round:cup/1"] = 0x00420F02;
    CHECK(doc->changed());
    auto result = doc->write(root + "/backups");
    if (!result.ok) std::printf("%s\n", result.message.c_str());
    CHECK(result.ok && !doc->changed() && host::read(base) == game);
    CHECK(other && !other->write("").ok); // Only the companion changed.
    const auto backup = save::edit_place(result.backup, disc.product);
    CHECK(backup);
    if (backup) {
        const auto copy = save::SaveDocument::open(*backup, codes, disc.product);
        CHECK(copy && copy->state.mod_race_units == s.mod_race_units);
    }
    doc->state.money = 4321;
    doc->state.username = "Edited";
    CHECK(doc->write(root + "/backups").ok && doc->backup() == result.backup);
    menu::GameState t;
    CHECK(library.open(path, codes).load(t) == save::Result::Ok);
    CHECK(t.money == 4321 && t.username == "Edited" && t.mod_race_units == doc->state.mod_race_units);
    CHECK(t.mod_race_units.count("round:removed/old") && !t.garage.empty() && t.garage[0].livery == "team/absent");
    CHECK(t.series.entrants.size() == 8 && t.series.entrants[7].points == 42 && t.series.entrants[7].livery == "team/sunset");
    doc->state.suspend_series(false);
    CHECK(doc->write("").ok && doc->reload());
    const auto stamp = save::campaign_stamp(base);
    CHECK(stamp && !stamp->championship && books.active().empty());
    // Interrupt the editor between garage and game. Recovery must finish
    // the same edit, including its new progress, before the next open.
    CHECK(host::make_dirs(base + ".new"));
    doc->state.money = 5678;
    doc->state.mod_race_units.clear();
    CHECK(!doc->write("").ok && host::is_file(base + ".pending"));
    CHECK(host::remove_all(base + ".new"));
    CHECK(doc->reload() && doc->state.money == 5678 && doc->state.mod_race_units.empty());
    CHECK(!host::exists(base + ".pending"));
    CHECK(host::remove(base + ".campaign"));
    CHECK(!doc->write("").ok && !doc->reload());
    CHECK(host::remove_all(root));
}

TEST(campaign_save_generation_identity_and_recovery) {
    const auto root = (std::filesystem::temp_directory_path() / "gt4r_campaign_save_recovery").string();
    host::remove_all(root);
    save::SaveLibrary library(root, "BASCUS-97328");
    auto catalog = std::make_shared<campaign::Catalog>();
    catalog->disc.key = "SCUS-97328";
    auto c = std::make_shared<campaign::Resolved>();
    c->manifest.id = "cup", c->manifest.name = "Cup Days", c->fingerprint = "1234", c->catalog = catalog;
    auto codes = made_up_codes();
    codes.campaign = c;
    const auto path = library.new_card(), base = library.game_file(path);
    auto card = library.open(path, codes);
    auto s = a_game();
    s.mod_race_units["round:final/01"] = 0x00500002;
    s.mod_race_units["claim:starter"] = 1;
    s.series.entrants.resize(2);
    s.series.entrants[1].livery = "team/sunset";
    CHECK(card.save_new(s, "Game Data") == save::Result::Ok);
    const auto stamp = save::campaign_stamp(base);
    CHECK(stamp && stamp->name == "Cup Days" && stamp->serial == s.garage_serial && stamp->key == s.garage_key && stamp->championship);
    menu::GameState t;
    CHECK(card.load(t) == save::Result::Ok);
    CHECK(t.mod_race_units == s.mod_race_units && t.money == s.money);
    CHECK(t.series.entrants.size() > 1 && t.series.entrants[1].livery == "team/sunset");
    // Another save and a file dropped on the editor can reach the game
    // file directly, without going through the campaign-aware list.
    const auto mark = library.change_mark(path);
    auto original = library.open(path, made_up_codes());
    CHECK(original.load(t) == save::Result::DifferentMemoryCard);
    CHECK(original.save_new(t, "Overwrite") == save::Result::DifferentMemoryCard);
    CHECK(original.remove() == save::Result::DifferentMemoryCard);
    std::string why;
    const auto place = save::edit_place(base, library.product(), &why);
    CHECK(place && !save::SaveDocument::open(*place, made_up_codes(), library.product(), &why));
    CHECK(why.find("campaign") != why.npos);
    CHECK(place && !save::write_files(*place, library.product(), {}, &why));
    CHECK(save::export_card(path, std::nullopt, &why).empty() && why.find("campaign") != why.npos);
    CHECK(library.change_mark(path) == mark);
    c->fingerprint = "5678";
    CHECK(card.load(t) != save::Result::Ok);
    c->fingerprint = "1234";
    s.suspended = 0;
    CHECK(card.save(s) == save::Result::Ok);
    c->fingerprint = "5678";
    CHECK(card.load(t) == save::Result::Ok && t.mod_race_units == s.mod_race_units);
    c->manifest.id = "other";
    CHECK(card.load(t) != save::Result::Ok && card.save(s) != save::Result::Ok);
    c->manifest.id = "cup", c->manifest.save_version = 2;
    CHECK(card.load(t) != save::Result::Ok && card.save_new(s, "") != save::Result::Ok);
    c->manifest.save_version = 1;
    const auto prev = host::read(base + ".campaign");
    CHECK(prev);
    const auto before = library.change_mark(path);
    CHECK(host::remove(base + ".campaign") && library.change_mark(path) != before);
    t.money = 5;
    CHECK(card.load(t) != save::Result::Ok && t.money == 5 && card.save(s) != save::Result::Ok);
    CHECK(prev && host::write(base + ".campaign", *prev));
    // Block publication of the second file after the garage was committed.
    CHECK(host::make_dirs(base + ".new"));
    s.money = 2400;
    s.mod_race_units["claim:next"] = 1;
    CHECK(card.save(s) == save::Result::DeviceError);
    CHECK(host::is_file(base + ".pending"));
    CHECK(host::remove_all(base + ".new"));
    CHECK(host::remove(base + ".campaign")); // the journal alone holds the next generation
    CHECK(original.load(t) == save::Result::DifferentMemoryCard);
    CHECK(place && !save::SaveDocument::open(*place, made_up_codes(), library.product(), &why));
    CHECK(library.open(path, codes).load(t) == save::Result::Ok && t.money == 2400 && t.mod_race_units == s.mod_race_units);
    CHECK(!host::exists(base + ".pending"));
    CHECK(prev && host::write(base + ".campaign", *prev));
    CHECK(card.load(t) != save::Result::Ok); // old companion with a new garage
    CHECK(library.remove(path) && !host::exists(base + ".campaign"));
    CHECK(host::remove_all(root));
}

TEST(campaign_card_transfers_preserve_both_saves) {
    const auto root = (std::filesystem::temp_directory_path() / "gt4r_campaign_card_image").string();
    host::remove_all(root);
    save::SaveLibrary library(root, "BASCUS-97328");
    const auto card = library.new_card();
    auto game = a_game();
    CHECK(library.open(card, made_up_codes()).save_new(game, "Original") == save::Result::Ok);
    const auto image = save::export_card(card, std::nullopt);
    auto folders = gt3r::ps2::read_card(image);
    CHECK(folders.size() == 1);
    if (folders.empty()) return;
    const auto name = folders.front().name;
    folders.front().files.push_back({name + ".campaign", Bytes{1, 2, 3}});
    const auto with_companion = gt3r::ps2::make_card(folders);
    const auto mark = library.change_mark(card);
    CHECK(!save::import_card(with_companion, card).ok);
    CHECK(save::export_card(card, ByteSpan(with_companion)).empty());
    CHECK(!save::replace_in_card(with_companion, name, folders[0].files[0].name, folders[0].files[0].data));
    const auto file = root + "/other.ps2";
    CHECK(host::write(file, with_companion));
    CHECK(!save::read_files({save::EditPlace::Kind::Image, file}, library.product()));
    CHECK(library.change_mark(card) == mark);
    // A transfer cannot replace a slot in the middle of a campaign save.
    CHECK(host::write(library.game_file(card) + ".pending", Bytes{4, 5, 6}));
    const auto pending = library.change_mark(card);
    CHECK(!save::import_card(image, card).ok);
    CHECK(library.change_mark(card) == pending && pending != mark);
    CHECK(host::remove_all(root));
}

TEST(campaign_separate_libraries_and_suspended_slot) {
    const auto root = (std::filesystem::temp_directory_path() / "gt4r_campaign_save_slots").string();
    host::remove_all(root);
    auto catalog = std::make_shared<campaign::Catalog>();
    auto& d = catalog->disc;
    d.key = "SCUS-97328", d.product = "BASCUS-97328";
    campaign::Libraries books(root, d);
    CHECK(books.folder("") == root && books.folder("../outside").empty());
    CHECK(books.active().empty());
    std::vector<std::string> cards;
    for (std::string id : {"", "club", "club", "open"}) {
        auto library = books.library(id);
        auto codes = made_up_codes();
        if (!id.empty()) {
            auto c = std::make_shared<campaign::Resolved>();
            c->catalog = catalog, c->manifest.id = id, c->manifest.name = "Career " + id, c->fingerprint = "123";
            codes.campaign = c;
        }
        auto s = a_game();
        s.suspended = 0, s.series = {}, s.suspended_racecode.clear();
        s.money = 9000 + int(cards.size());
        auto path = library.new_card();
        auto game = library.open(path, codes);
        CHECK(game.save_new(s, "Game Data") == save::Result::Ok);
        CHECK(books.check(path, codes).empty() && books.select(id, path));
        CHECK(books.active() == id && books.library(id).current() == path);
        cards.push_back(path);
        if (cards.size() != 3) continue;
        sim::suspend::LaunchShell launch;
        launch.save_card_id = campaign::card_prefix(*codes.campaign) + "games/0002";
        menu::RaceRequest req;
        req.race = "round_one", req.sequence = "solo_event", req.garage_slot = 0;
        s.mod_race_units["round:club/one"] = 0x50002;
        s.mod_race_units["claim:club"] = 1;
        std::string problem;
        CHECK(race::suspend::fill_career_capture(launch, req, game, s, codes, &problem));
        auto other = library.open(cards[1], codes);
        menu::GameState live;
        CHECK(!race::suspend::restore_career(launch, other, codes, live));
        CHECK(race::suspend::restore_career(launch, game, codes, live));
        CHECK(live.mod_race_units == s.mod_race_units);
        auto changed = launch;
        changed.save_card_id = "campaign/club/changed/games/0002";
        CHECK(!race::suspend::restore_career(changed, game, codes, live));
        CHECK(game.save(s) == save::Result::Ok && !race::suspend::career_unchanged(launch, game));
    }
    CHECK(!books.select("club", cards[0]) && books.active() == "open");
    CHECK(books.select("club", cards[1]));
    // Reload with no installed campaigns. Keep each slot's name and balance.
    campaign::Libraries restart(root, d);
    const auto slots = restart.games(made_up_codes());
    CHECK(slots.size() == 4);
    int current = 0;
    for (const auto& slot : slots) {
        CHECK(slot.readable);
        if (!slot.campaign_id.empty()) CHECK(slot.campaign_name == "Career " + slot.campaign_id);
        if (slot.current) { CHECK(slot.money == 9001 && slot.campaign_id == "club"); ++current; }
    }
    CHECK(current == 1);
    CHECK(restart.select("", cards[0]) && books.active().empty());
    d.key = "SCUS-97436";
    campaign::Libraries beta(root, d);
    d.mod = DiscMod::SpecII, d.key += "-SPEC-II";
    campaign::Libraries spec(root, d);
    CHECK(beta.folder("club") != spec.folder("club") && beta.folder("") != spec.folder(""));
    CHECK(host::remove_all(root));
}
