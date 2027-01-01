#include "gt4r/save/memory_card.h"

#include "game/data/mod_event_def.h"
#include "gt4r/save/codec.h"
#include "gt4r/campaign/campaign.h"
#include "gt4r/save/campaign_files.h"
#include "gt4r/save/host_files.h"
#include "gt4r/save/photo_file.h"
#include "gt4r/save/prologue_data.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <sstream>
#include <iomanip>
#include <random>

namespace gt4r::save {

namespace fs = std::filesystem;
using menu::CarRecord;
using menu::GameState;

namespace {

constexpr size_t kHeader = 0x40;

u32 get32(const u8* p) { return u32(p[0]) | u32(p[1]) << 8 | u32(p[2]) << 16 | u32(p[3]) << 24; }
void put32(u8* p, u32 v) { p[0] = u8(v), p[1] = u8(v >> 8), p[2] = u8(v >> 16), p[3] = u8(v >> 24); }

// The program's clock words (any value serves: nothing compares them with a clock).
u32 clock_word() {
    static std::mt19937 random(u32(std::chrono::steady_clock::now().time_since_epoch().count()));
    return u32(std::chrono::system_clock::now().time_since_epoch().count()) ^ random();
}

int kb(size_t bytes) { return int((bytes + 1023) / 1024); }

// The disc's icon.sys titled `text` (full-width letters, the second line from byte `second`), its three icons icon0.ico.
void game_icon_sys(Bytes& sys, Bytes text, u8 second) {
    text.resize(std::min<size_t>(text.size(), 0x43));
    std::memset(sys.data() + 0xC0, 0, 0x44);
    std::memcpy(sys.data() + 0xC0, text.data(), text.size());
    sys[6] = second, sys[7] = 0;
    for (size_t at : {0x104, 0x144, 0x184}) {
        std::memset(sys.data() + at, 0, 0x40);
        std::memcpy(sys.data() + at, "icon0.ico", 9);
    }
}

// The full-width letters back (full_width_title's), up to the first zero; other letters end it.
std::string half_width(ByteSpan b) {
    std::string out;
    for (size_t i = 0; i + 1 < b.size(); i += 2) {
        const u16 code = u16(b[i] << 8 | b[i + 1]);
        char c = 0;
        if (code >= 0x824F && code <= 0x824F + 9) c = char('0' + (code - 0x824F));
        else if (code >= 0x8260 && code <= 0x8260 + 25) c = char('A' + (code - 0x8260));
        else if (code >= 0x8281 && code <= 0x8281 + 25) c = char('a' + (code - 0x8281));
        else if (code == 0x8140) c = ' ';
        else if (code == 0x817C) c = '-';
        else if (code == 0x8144) c = '.';
        else if (code == 0x8146) c = ':';
        else if (code == 0x8166) c = '\'';
        if (!c) break;
        out += c;
    }
    return out;
}

} // namespace

const char* result_name(Result r) {
    switch (r) {
    case Result::Ok: return "OK";
    case Result::DeviceError: return "DEVICE_ERROR";
    case Result::InvalidFile: return "INVALID_FILE";
    case Result::FileNotFound: return "FILE_NOT_FOUND";
    case Result::DifferentMemoryCard: return "DIFFERENT_MEMORYCARD";
    case Result::NoCard: return "NO_CARD";
    case Result::NoOperation: return "NO_OPERATION";
    }
    return "UNKOWN RESULT";
}

bool is_prologue_product(const std::string& product) {
    const bool region = product.size() > 2 && product[0] == 'B' && product[1] >= 'A' && product[1] <= 'Z' && product[2] == 'S';
    const std::string p = region ? product.substr(2) : product;
    return p == "SCPS-15055" || p == "SCAJ-20066" || p == "SCES-52438" || p == "SCKA-20022";
}

bool is_earlier_japan_save(const std::string& product, ByteSpan file) {
    return layout_of_product(product) == Layout::Japan && !is_prologue_product(product) && valid_prologue(file);
}

GameSave::GameSave(std::string card, Codes codes, Reader disc, std::string product)
    : card_(std::move(card)), codes_(std::move(codes)), disc_(std::move(disc)) {
    // The folder: "BA" + the product + "GAMEDATA" (0x1CC958, 0x1CDA48); its data file has the
    // folder's name.
    // (A product with its region's letters already, "BISCPS-15055" (Prologue's 0x19BCB0) or Korea's "BKSCKA-30001" or the Simplified Chinese release's
    // "BCSCCS-60002", keeps them.)
    const bool region = product.size() > 2 && product[0] == 'B' && (product[1] == 'A' || product[1] == 'I' || product[1] == 'E' || product[1] == 'K' || product[1] == 'C');
    name_ = (region ? product : "BA" + product) + "GAMEDATA";
    prologue_ = is_prologue_product(product);
    layout_ = layout_of_product(product);
    coding_ = coding_of_product(product);
    if (!card_.empty()) folder_ = (fs::path(card_) / name_).string() + "/";
}

std::string GameSave::mod_records_file() const { return card_.empty() ? std::string() : (fs::path(card_) / (name_ + ".modevents")).string(); }

static u64 garage_code(const menu::GarageEntry& e, const Codes& codes) {
    return e.missing() ? e.missing_code : codes.code(0, e.car);
}

std::string mod_records(const GameState& s, const Codes& codes) {
    const bool garage = std::any_of(s.garage.begin(), s.garage.end(), [](const auto& e) {
        return (e.used || e.missing()) && !e.livery.empty();
    });
    const bool paints = s.suspended && std::any_of(s.series.entrants.begin(), s.series.entrants.end(), [](const auto& e) { return !e.livery.empty(); });
    // The stock game data keeps a championship's first six entrants; the rest are kept beside it.
    const bool many = s.suspended && !s.series.label.empty() && s.series.label == s.suspended_racecode && s.series.entrants.size() > 6;
    if (!paints && !many && !garage && std::none_of(s.mod_race_units.begin(), s.mod_race_units.end(),
        [](const auto& record) { return record.second != 0x0000FFF0u; })) return {};
    std::ostringstream out;
    char line[32];
    std::snprintf(line, sizeof line, "key %08X\n", s.garage_key);
    out << "GT4R mod event records\n" << line;
    for (const auto& [code, word] : s.mod_race_units) {
        if (word == 0x0000FFF0u || code.empty() || code.find_first_of(" \t\r\n") != std::string::npos) continue;
        std::snprintf(line, sizeof line, " %08X\n", word);
        out << code << line;
    }
    if (many) {
        out << "@entrants " << s.suspended_racecode << "\n";
        for (size_t i = 6; i < s.series.entrants.size(); ++i) {
            const GameState::Series::Entrant& e = s.series.entrants[i];
            char hex[20];
            std::snprintf(hex, sizeof hex, "%016llX", static_cast<unsigned long long>(e.code));
            out << "@entrant " << i << ' ' << hex << ' ' << e.paint << ' ' << e.points << "\n";
        }
    }
    if (paints)
        for (size_t i = 0; i < s.series.entrants.size(); ++i)
            if (!s.series.entrants[i].livery.empty()) out << "@livery " << i << " " << std::quoted(s.series.entrants[i].livery) << "\n";
    if (garage)
        for (size_t i = 0; i < s.garage.size(); ++i) {
            const auto& e = s.garage[i];
            if ((!e.used && !e.missing()) || e.livery.empty() || e.livery.find_first_of("\r\n") != std::string::npos) continue;
            out << "@garage_livery " << i << ' ' << s.garage_serial << ' ' << garage_code(e, codes) << ' ' << e.day
                << ' ' << e.finish << ' ' << std::quoted(e.livery) << '\n';
        }
    return out.str();
}

bool GameSave::restore_records(GameState& s, ByteSpan game, ByteSpan garage) const {
    s.mod_race_units.clear();
    const auto data = codes_.campaign ? campaign_records(folder_ + name_, *codes_.campaign, game, garage, s.garage_key, s.garage_serial)
                                      : host::read_text(mod_records_file());
    return (data && restore_mod_records(s, codes_, *data)) || !codes_.campaign;
}

bool restore_mod_records(GameState& s, const Codes& codes, const std::string& data) {
    if (data.empty()) return true;
    std::istringstream in(data);
    std::string header, word, key;
    if (!std::getline(in, header) || header != "GT4R mod event records" || !(in >> word >> key) || word != "key") return false;
    if (std::strtoul(key.c_str(), nullptr, 16) != s.garage_key) return false; // (another game's: a save made or copied in since)
    std::string code, value, entrants_label;
    struct Extra {
        size_t index;
        u64 code;
        s32 paint, points;
    };
    std::vector<Extra> extras;
    std::vector<std::pair<size_t, std::string>> liveries;
    while (in >> code >> value) {
        if (code == "@entrants") entrants_label = value;
        else if (code == "@entrant") {
            const size_t i = std::strtoul(value.c_str(), nullptr, 10);
            std::string c;
            s32 p = 0, pts = 0;
            if (in >> c >> p >> pts) extras.push_back({i, u64(std::strtoull(c.c_str(), nullptr, 16)), p, pts});
        } else if (code == "@garage_livery") {
            // Ignore a stale companion or a reused slot. A missing mod car keeps
            // its code, so a save while it is disabled can still preserve the ID.
            std::string rest, id;
            std::getline(in, rest);
            std::istringstream row(value + rest);
            size_t i;
            u32 serial, day;
            u64 car;
            int finish;
            if (!(row >> i >> serial >> car >> day >> finish >> std::quoted(id)) || i >= s.garage.size() ||
                serial != s.garage_serial || id.empty()) continue;
            auto& e = s.garage[i];
            if ((!e.used && !e.missing()) || garage_code(e, codes) != car || e.day != day || e.paint != finish) continue;
            e.livery = std::move(id);
            e.finish = finish;
            e.refresh_livery();
        } else if (code == "@livery") {
            const size_t i = std::strtoul(value.c_str(), nullptr, 10);
            std::string id;
            if (in >> std::quoted(id)) liveries.emplace_back(i, std::move(id));
        } else s.mod_race_units[code] = u32(std::strtoul(value.c_str(), nullptr, 16));
    }
    if (s.suspended && !entrants_label.empty() && s.suspended_racecode == entrants_label && s.series.label == entrants_label) {
        for (const Extra& e : extras) {
            if (e.index < 6 || e.index > gt3r::data::ModEventDef::kMaxOpponents) continue;
            if (s.series.entrants.size() <= e.index) s.series.entrants.resize(e.index + 1);
            s.series.entrants[e.index].code = e.code, s.series.entrants[e.index].paint = e.paint, s.series.entrants[e.index].points = e.points;
        }
    }
    for (const auto& [i, id] : liveries)
        if (i < s.series.entrants.size()) s.series.entrants[i].livery = id;
    return true;
}

std::string GameSave::mod_courses_file() const { return card_.empty() ? std::string() : (fs::path(card_) / (name_ + ".modcourses")).string(); }

void GameSave::write_mod_courses(const GameState& s) const {
    const std::string path = mod_courses_file();
    if (path.empty()) return;
    // (a unit is made as soon as a page shows its course: only those with something in them)
    GameState fresh;
    std::string out;
    char hex[24];
    for (size_t at = menu::kCourseUnit * menu::kCourseUnits; at + menu::kCourseUnit <= s.course_record.size(); at += menu::kCourseUnit) {
        const u8* unit = s.course_record.data() + at;
        if (std::memcmp(unit + 8, fresh.course_record.data() + 8, menu::kCourseUnit - 8) == 0) continue;
        for (size_t i = 0; i < menu::kCourseUnit; ++i) std::snprintf(hex, sizeof hex, "%02X", unit[i]), out += hex;
        out += '\n';
    }
    if (out.empty()) return void(host::remove_all(path));
    std::snprintf(hex, sizeof hex, "key %08X\n", s.garage_key);
    out = std::string("GT4R mod course records\n") + hex + out;
    host::write_safely(path, ByteSpan(reinterpret_cast<const u8*>(out.data()), out.size()));
}

void GameSave::read_mod_courses(GameState& s) const {
    if (s.course_record.size() < menu::kCourseUnit * menu::kCourseUnits) return;
    s.course_record.resize(menu::kCourseUnit * menu::kCourseUnits);
    const std::string path = mod_courses_file();
    if (path.empty()) return;
    std::istringstream in(host::read_text(path).value_or(""));
    std::string header, word, key;
    if (!std::getline(in, header) || header != "GT4R mod course records" || !(in >> word >> key) || word != "key") return;
    if (std::strtoul(key.c_str(), nullptr, 16) != s.garage_key) return;
    while (in >> word) {
        if (word.size() != menu::kCourseUnit * 2 || word.find_first_not_of("0123456789ABCDEF") != std::string::npos) continue;
        for (size_t i = 0; i < word.size(); i += 2) s.course_record.push_back(u8(std::strtoul(word.substr(i, 2).c_str(), nullptr, 16)));
    }
}

std::optional<Bytes> GameSave::read(const std::string& file) const {
    if (folder_.empty()) return std::nullopt;
    return host::read(folder_ + file);
}

bool GameSave::write(const std::string& file, ByteSpan data) const {
    if (folder_.empty()) return false;
    host::make_dirs(folder_);
    return host::write_safely(folder_ + file, data);
}

std::string GameSave::icon_path() const { return prologue_ ? "icon/gamedata.ico" : "icon/GT4_Gamedata.ico"; }

// Prologue's save: its game data file as the payload is, the icons (FileGT4GameData, 0x19C0F0: the icon
// "icon%d.ico" and "/%s/icon.sys" from the disc's icon/icon.sys).
Result GameSave::save_prologue(GameState& s, const std::string* title) {
    const Bytes payload = write_prologue(s);
    if (!write(name_, payload)) return Result::DeviceError;
    s.saved_image = payload;
    if (title && disc_) {
        if (const std::optional<Bytes> icon = disc_(icon_path())) write("icon0.ico", *icon);
        if (std::optional<Bytes> sys = disc_("icon/icon.sys"); sys && sys->size() >= 0x1C4) {
            // ❓ The title's text: the program builds it at +0xC0 (0x19C488 with "[%d]"); here the title given.
            game_icon_sys(*sys, full_width_title(*title, false), 0);
            write("icon.sys", *sys);
        }
    }
    return Result::Ok;
}

bool GameSave::earlier_japan() const {
    if (layout_ != Layout::Japan || prologue_) return false;
    if (host::exists(folder_ + "garage")) return false;
    const std::optional<Bytes> file = read(name_);
    return file && valid_prologue(*file);
}

int GameSave::exists() const {
    if (!connected()) return -1;
    if (codes_.campaign && (has_campaign_files(folder_ + name_) || host::exists(folder_ + "garage"))) return 0;
    return host::exists(folder_ + name_) ? 0 : 1;
}

int GameSave::used_kb() const {
    if (exists() != 0) return -1;
    // The folder's files in KB, plus one KB a two entries and one (0x1CC3C0).
    int total = 0, entries = 0;
    for (const host::HostDirEntry& e : host::entries(folder_)) total += kb(e.dir ? 0 : size_t(e.size)), ++entries;
    return total + (entries + 1) / 2 + 1;
}

int GameSave::needed_kb() const {
    const std::optional<Bytes> icon = disc_ ? disc_(icon_path()) : std::nullopt;
    if (prologue_) return kb(kProloguePayloadSize) + 1 + (icon ? kb(icon->size()) : 0) + (3 + 1) / 2 + 1;
    return kb(scrambled_size(payload_size(layout_))) + kb(garage_file_size(layout_)) + 1 + (icon ? kb(icon->size()) : 0) + (4 + 1) / 2 + 1;
}

// The garage file's header brought up to date (0x1CE868): checked against the game's key and
// serial, the money put in, the serial slot not holding the game's serial given `serial`, a
// new stamp.
Result GameSave::update_header(const GameState& s, u32 serial, Bytes& file, u32& stamp) const {
    if (!complete_garage(file.size(), layout_)) return Result::InvalidFile;
    u8* h = file.data();
    decode_header(h, s.garage_key);
    if (get32(h + 0x38) != s.garage_key || (get32(h + 0x2C) != s.garage_serial && get32(h + 0x30) != s.garage_serial) ||
        (stamp_ && get32(h + 0x34) != stamp_ && get32(h + 0x3C) != stamp_))
        return Result::DifferentMemoryCard;
    put32(h, u32(u64(s.money) >> 32)), put32(h + 4, u32(s.money));
    if (get32(h + 0x2C) == s.garage_serial) put32(h + 0x30, serial);
    else put32(h + 0x2C, serial);
    const u32 previous = get32(h + 0x3C);
    stamp = previous + clock_word();
    if (!stamp) stamp = 1;
    put32(h + 0x34, previous), put32(h + 0x3C, stamp);
    encode_header(h, s.garage_key, coding_);
    // (A garage file of the online public test with the other releases' slots: made anew.)
    const size_t slot_bytes = garage_slot(layout_);
    if (garage_slot(file.size()) != slot_bytes) {
        file.resize(garage_file_size(layout_));
        fill_new_garage(file.data() + kHeader, file.size() - kHeader, s.garage_key, coding_);
    }
    // The header and the cars' records, each in its slot (the program writes a slot when the
    // car driven changes; here all at once).
    for (size_t i = 0; i < s.garage.size() && i < GameState::kGarageSize; ++i)
        if (s.garage[i].record) {
            const size_t at = kHeader + i * slot_bytes;
            const std::optional<Bytes> held = slot_bytes == kSlotSize ? std::nullopt : decode_slot(ByteSpan(file.data() + at, slot_bytes), s.garage_key, u32(i));
            const Bytes slot = encode_slot(slot_record(s.garage[i].saved_record(), slot_bytes, held ? ByteSpan(*held) : ByteSpan()), s.garage_key, u32(i), clock_word(), coding_);
            std::memcpy(file.data() + at, slot.data(), slot_bytes);
        }
    return Result::Ok;
}

Result GameSave::save_new(GameState& s, const std::string& title) {
    if (!connected()) return Result::NoCard;
    if (prologue_) return save_prologue(s, &title);
    if (codes_.campaign ? exists() == 0 : has_campaign_files(folder_ + name_)) return Result::DifferentMemoryCard;
    // A new key; serial 0; the garage file's slots noise from the key; its header.
    s.garage_key = crc32(ByteSpan(reinterpret_cast<const u8*>(&title[0]), title.size())) ^ clock_word();
    s.garage_serial = 0, stamp_ = 0;
    Bytes garage(garage_file_size(layout_), 0);
    fill_new_garage(garage.data() + kHeader, garage.size() - kHeader, s.garage_key, coding_);
    u8* h = garage.data();
    put32(h + 0x38, s.garage_key);
    u32 stamp = clock_word();
    if (!stamp) stamp = 1;
    put32(h + 0x3C, stamp), stamp_ = stamp;
    put32(h + 0x2C, 0), put32(h + 0x30, 1);
    put32(h, u32(u64(s.money) >> 32)), put32(h + 4, u32(s.money));
    encode_header(h, s.garage_key, coding_);
    s.garage_serial = 1;
    const Result r = save_files(s, std::move(garage));
    if (r != Result::Ok) return r;
    // The icons: the disc's icon copied, its icon.sys with the title.
    if (disc_) {
        if (const std::optional<Bytes> icon = disc_("icon/GT4_Gamedata.ico")) write("icon0.ico", *icon);
        if (std::optional<Bytes> sys = disc_("icon/icon.sys"); sys && sys->size() >= 0x1C4) {
            // Line one, the program's text at 0x694DD8 (14 full-width letters), then the title; the second line starts at
            // byte 28 (0x1CBED0).
            Bytes text = full_width_title("GRAN TURISMO 4", false);
            const Bytes second = full_width_title(title, false);
            text.insert(text.end(), second.begin(), second.end());
            game_icon_sys(*sys, std::move(text), 28);
            write("icon.sys", *sys);
        }
    }
    return Result::Ok;
}

Result GameSave::save(GameState& s) {
    if (!connected()) return Result::NoCard;
    if (prologue_) return save_prologue(s, nullptr);
    if (codes_.campaign && !recover_campaign(folder_ + name_)) return Result::DeviceError;
    if (!codes_.campaign && has_campaign_files(folder_ + name_)) return Result::DifferentMemoryCard;
    if (!codes_.campaign && earlier_japan()) {
        // An earlier build's save of the Japanese release (in Prologue's format): made anew in the release's own, under the
        // title its icon.sys gave (the second line was the title alone there).
        const std::optional<Bytes> sys = read("icon.sys");
        std::string title = sys && sys->size() >= 0x104 ? half_width(ByteSpan(sys->data() + 0xC0, 0x44)) : std::string();
        return save_new(s, title.empty() ? std::string("Game Data") : title);
    }
    auto garage = read("garage");
    if (!garage) return Result::InvalidFile;
    if (codes_.campaign) {
        const auto game = read(name_);
        if (!game || !campaign_records(folder_ + name_, *codes_.campaign, *game, *garage, s.garage_key, s.garage_serial))
            return Result::DifferentMemoryCard;
    }
    return save_files(s, std::move(*garage));
}

Result GameSave::save_files(GameState& s, Bytes garage) {
    u32 serial = s.garage_serial + 1, stamp = 0;
    if (!serial) serial = 1;
    if (const Result r = update_header(s, serial, garage, stamp); r != Result::Ok) return r;
    // The stock format keeps the previous serial until the next save. A
    // campaign commits all three files at once, with one matching serial.
    const u32 previous = s.garage_serial;
    if (codes_.campaign) s.garage_serial = serial;
    Bytes payload = write_game(s, codes_), release = write_release(s, codes_, layout_);
    const auto records = mod_records(s, codes_);
    s.garage_serial = previous;
    const Bytes game = scramble(release, 0, clock_word(), FileKind::GameData, coding_);
    bool records_written = true;
    if (codes_.campaign) {
        const auto& c = *codes_.campaign;
        if (!c.catalog || !c.playable()) return Result::InvalidFile;
        const CampaignStamp identity{c.catalog->disc.key, c.manifest.id, c.manifest.name, c.fingerprint, c.manifest.save_version,
                                     s.garage_key, serial, bool(s.suspended)};
        if (!host::make_dirs(folder_) || !write_campaign(folder_ + name_, identity, game, garage, records)) return Result::DeviceError;
    } else {
        if (!write("garage", garage) || !write(name_, game)) return Result::DeviceError;
        if (records.empty()) host::remove_all(mod_records_file());
        else records_written = host::write_safely(mod_records_file(), ByteSpan(reinterpret_cast<const u8*>(records.data()), records.size()));
    }
    // Even if the companion write failed, a retry must match the card just written.
    write_mod_courses(s);
    stamp_ = stamp;
    s.garage_serial = serial;
    s.saved_image = std::move(payload);
    if (layout_ == Layout::OnlineTest) s.release_image = std::move(release);
    return records_written ? Result::Ok : Result::DeviceError;
}

Result GameSave::load_instance(GameState& into) const {
    if (!connected()) return Result::NoCard;
    if (codes_.campaign) {
        GameSave copy = *this;
        return copy.load(into);
    }
    if (has_campaign_files(folder_ + name_)) return Result::DifferentMemoryCard;
    const std::optional<Bytes> file = read(name_);
    if (!file) return Result::FileNotFound;
    if (prologue_) return read_prologue(*file, into) ? Result::Ok : Result::InvalidFile;
    if (earlier_japan()) { // (an earlier build's save of the Japanese release: the name alone, as load's)
        GameState read_in;
        if (!read_prologue(*file, read_in)) return Result::InvalidFile;
        into.username = read_in.username;
        return Result::Ok;
    }
    const std::optional<Bytes> file_payload = unscramble(*file, 0);
    if (!file_payload || !read_release(*file_payload, into, codes_, layout_)) return Result::InvalidFile;
    restore_records(into, {}, {});
    read_mod_courses(into);
    return Result::Ok;
}

Result GameSave::load(GameState& s) { return load_game(s, Load::Full); }

Result GameSave::load_summary(GameState& s) { return load_game(s, Load::Summary); }

Result GameSave::load_for_resume(GameState& into) { return load_game(into, Load::Resume); }

Result GameSave::load_game(GameState& s, Load what) {
    bool for_resume = what == Load::Resume;
    if (!connected()) return Result::NoCard;
    if (codes_.campaign) {
        if (!recover_campaign(folder_ + name_)) return Result::DeviceError;
        for_resume = true;
    } else if (has_campaign_files(folder_ + name_)) return Result::DifferentMemoryCard;
    const std::optional<Bytes> file = read(name_);
    if (!file) return Result::DeviceError;
    if (for_resume && (prologue_ || earlier_japan())) return Result::InvalidFile;
    if (prologue_) return read_prologue(*file, s) ? Result::Ok : Result::InvalidFile;
    if (earlier_japan()) {
        // An earlier build's save of the Japanese release, in Prologue's format: it kept the profile's name and nothing else
        // of the game (no garage file), so the game is the one there is with that name; the next save writes the release's.
        GameState loaded;
        if (!read_prologue(*file, loaded)) return Result::InvalidFile;
        s.username = loaded.username, s.saved_image.clear();
        return Result::Ok;
    }
    const std::optional<Bytes> file_payload = unscramble(*file, 0);
    if (!file_payload) return Result::InvalidFile;
    // The garage file first, so a game whose garage does not match leaves the state as it was.
    std::optional<Bytes> garage = read("garage");
    if (!garage || garage->size() < kHeader || (for_resume && !complete_garage(garage->size(), layout_))) return Result::InvalidFile;
    GameState loaded = s;
    std::vector<int> wanted;
    const bool cars = what != Load::Summary || codes_.campaign; // (a campaign's save is refused for a slot that does not decode)
    if (!read_release(*file_payload, loaded, codes_, layout_, cars ? &wanted : nullptr)) return Result::InvalidFile;
    if (!restore_records(loaded, *file, *garage)) return Result::InvalidFile;
    read_mod_courses(loaded);
    u8* h = garage->data();
    decode_header(h, loaded.garage_key);
    // The game's garage file with neither serial the game data's (an older or newer game data of the same game): the game is
    // loaded all the same and takes the file's serial, its first if not 0, else its second (0x1CE9D0 as the load calls it,
    // 0x1CDCC0), so its next save matches. Money and the stamp come from the file either way. ❓ The program takes another game's
    // file too, its header deciphered with this game's key (noise for money); here that is refused.
    if (get32(h + 0x38) != loaded.garage_key) return Result::DifferentMemoryCard;
    if (get32(h + 0x2C) != loaded.garage_serial && get32(h + 0x30) != loaded.garage_serial)
        loaded.garage_serial = get32(h + 0x2C) ? get32(h + 0x2C) : get32(h + 0x30);
    loaded.money = s64(u64(get32(h)) << 32 | get32(h + 4));
    const size_t slot_bytes = garage_slot(garage->size());
    for (int i : wanted) {
        menu::GarageEntry& e = loaded.garage[size_t(i)];
        const size_t at = kHeader + size_t(i) * slot_bytes;
        if (garage->size() >= at + slot_bytes)
            if (const std::optional<Bytes> rec = decode_slot(ByteSpan(garage->data() + at, slot_bytes), loaded.garage_key, u32(i))) {
                e.record = record_of_slot(*rec);
                e.refresh_livery();
                continue;
            }
        if (for_resume) return Result::InvalidFile;
        // ❓ A slot that does not decode: the car as its entry describes it.
        e.kept_flags &= ~u64(2);
    }
    // Options and what the menus keep that a saved game does not hold stay as they were.
    for (const auto& [name, value] : s.options)
        if (!loaded.options.count(name)) loaded.options[name] = value;
    loaded.card = s.card, loaded.valid_game_data = s.valid_game_data, loaded.race = s.race, loaded.menu_stack = s.menu_stack;
    loaded.last_sequence = s.last_sequence, loaded.next_sequence = s.next_sequence, loaded.last_menu_project = s.last_menu_project;
    loaded.next_menu_project = s.next_menu_project, loaded.last_menu_arg = s.last_menu_arg, loaded.next_menu_arg = s.next_menu_arg;
    loaded.menu_result = s.menu_result;
    stamp_ = get32(h + 0x3C);
    s = std::move(loaded);
    return Result::Ok;
}

Bytes GameSave::payload(const GameState& s) const { return prologue_ ? write_prologue(s) : write_release(s, codes_, layout_); }

std::optional<Bytes> GameSave::read_normalized_game() const {
    if (!connected() || prologue_ || earlier_japan()) return std::nullopt;
    const std::optional<Bytes> file = read(name_);
    if (!file) return std::nullopt;
    const std::optional<Bytes> file_payload = unscramble(*file, 0);
    std::optional<Bytes> normalized = file_payload ? from_layout(*file_payload, layout_) : std::nullopt;
    if (!normalized || !valid_game(*normalized)) return std::nullopt;
    return normalized;
}

std::optional<menu::CarRecord> GameSave::read_garage_record(int slot, u32 garage_key) const {
    if (!connected() || prologue_ || earlier_japan() || slot < 0 || size_t(slot) >= GameState::kGarageSize) return std::nullopt;
    std::optional<Bytes> garage = read("garage");
    if (!garage || !complete_garage(garage->size(), layout_)) return std::nullopt;
    u8* h = garage->data();
    decode_header(h, garage_key);
    if (get32(h + 0x38) != garage_key) return std::nullopt;
    const size_t stride = garage_slot(garage->size()), at = kHeader + size_t(slot) * stride;
    const auto rec = decode_slot(ByteSpan(*garage).subspan(at, stride), garage_key, u32(slot));
    if (!rec || rec->size() < CarRecord::kSize) return std::nullopt;
    return record_of_slot(*rec);
}

Result GameSave::remove() {
    if (!connected()) return Result::NoCard;
    if (!codes_.campaign && has_campaign_files(folder_ + name_)) return Result::DifferentMemoryCard;
    if (!host::remove_all(folder_)) return Result::DeviceError;
    host::remove_all(mod_records_file());
    host::remove_all(mod_courses_file());
    return Result::Ok;
}

} // namespace gt4r::save
