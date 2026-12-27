#include "gt4r/save/memory_card.h"

#include "gt4r/save/codec.h"
#include "gt4r/save/host_files.h"
#include "gt4r/save/prologue_data.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <sstream>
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

// ASCII as the full-width Shift-JIS letters the save's title is written in (0x1D0438).
Bytes full_width(const std::string& s) {
    Bytes out;
    for (unsigned char c : s) {
        u16 code = 0x8140; // a full-width space
        if (c >= '0' && c <= '9') code = u16(0x824F + (c - '0'));
        else if (c >= 'A' && c <= 'Z') code = u16(0x8260 + (c - 'A'));
        else if (c >= 'a' && c <= 'z') code = u16(0x8281 + (c - 'a'));
        else if (c == '-') code = 0x817C;
        else if (c == '.') code = 0x8144;
        else if (c == ':') code = 0x8146;
        else if (c == '\'') code = 0x8166;
        out.push_back(u8(code >> 8)), out.push_back(u8(code));
    }
    return out;
}

// The full-width letters back (full_width's), up to the first zero; other letters end it.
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

void GameSave::write_mod_records(const GameState& s) const {
    const std::string path = mod_records_file();
    if (path.empty()) return;
    if (s.mod_race_units.empty()) return void(host::remove_all(path));
    std::ostringstream out;
    char line[32];
    std::snprintf(line, sizeof line, "key %08X\n", s.garage_key);
    out << "GT4R mod event records\n" << line;
    for (const auto& [code, word] : s.mod_race_units) {
        if (word == 0x0000FFF0u || code.empty() || code.find_first_of(" \t\r\n") != std::string::npos) continue;
        std::snprintf(line, sizeof line, " %08X\n", word);
        out << code << line;
    }
    host::write_text(path, out.str());
}

void GameSave::read_mod_records(GameState& s) const {
    s.mod_race_units.clear();
    const std::string path = mod_records_file();
    if (path.empty()) return;
    std::istringstream in(host::read_text(path).value_or(""));
    std::string header, word, key;
    if (!std::getline(in, header) || header != "GT4R mod event records" || !(in >> word >> key) || word != "key") return;
    if (std::strtoul(key.c_str(), nullptr, 16) != s.garage_key) return; // (another game's: a save made or copied in since)
    std::string code, value;
    while (in >> code >> value) s.mod_race_units[code] = u32(std::strtoul(value.c_str(), nullptr, 16));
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
            Bytes text = full_width(*title);
            text.resize(std::min<size_t>(text.size(), 0x43));
            std::memset(sys->data() + 0xC0, 0, 0x44);
            std::memcpy(sys->data() + 0xC0, text.data(), text.size());
            (*sys)[6] = 0, (*sys)[7] = 0;
            for (size_t at : {0x104, 0x144, 0x184}) {
                std::memset(sys->data() + at, 0, 0x40);
                std::memcpy(sys->data() + at, "icon0.ico", 9);
            }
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
Result GameSave::update_header(GameState& s, u32 serial, bool money) {
    std::optional<Bytes> file = read("garage");
    if (!file || !complete_garage(file->size(), layout_)) return Result::InvalidFile;
    u8* h = file->data();
    decode_header(h, s.garage_key);
    if (get32(h + 0x38) != s.garage_key || (get32(h + 0x2C) != s.garage_serial && get32(h + 0x30) != s.garage_serial) ||
        (stamp_ && get32(h + 0x34) != stamp_ && get32(h + 0x3C) != stamp_))
        return Result::DifferentMemoryCard;
    if (money) put32(h, u32(u64(s.money) >> 32)), put32(h + 4, u32(s.money));
    if (get32(h + 0x2C) == s.garage_serial) put32(h + 0x30, serial);
    else put32(h + 0x2C, serial);
    const u32 previous = get32(h + 0x3C);
    u32 stamp = previous + clock_word();
    if (!stamp) stamp = 1;
    put32(h + 0x34, previous), put32(h + 0x3C, stamp);
    encode_header(h, s.garage_key, coding_);
    // (A garage file of the online public test with the other releases' slots: made anew.)
    const size_t slot_bytes = garage_slot(layout_);
    if (garage_slot(file->size()) != slot_bytes) {
        file->resize(garage_file_size(layout_));
        fill_new_garage(file->data() + kHeader, file->size() - kHeader, s.garage_key, coding_);
    }
    // The header and the cars' records, each in its slot (the program writes a slot when the
    // car driven changes; here all at once).
    for (size_t i = 0; i < s.garage.size() && i < GameState::kGarageSize; ++i)
        if (s.garage[i].record) {
            const size_t at = kHeader + i * slot_bytes;
            if (file->size() < at + slot_bytes) return Result::InvalidFile;
            const std::optional<Bytes> held = slot_bytes == kSlotSize ? std::nullopt : decode_slot(ByteSpan(file->data() + at, slot_bytes), s.garage_key, u32(i));
            const Bytes slot = encode_slot(slot_record(*s.garage[i].record, slot_bytes, held ? ByteSpan(*held) : ByteSpan()), s.garage_key, u32(i), clock_word(), coding_);
            std::memcpy(file->data() + at, slot.data(), slot_bytes);
        }
    if (!write("garage", *file)) return Result::DeviceError;
    stamp_ = stamp;
    return Result::Ok;
}

Result GameSave::save_new(GameState& s, const std::string& title) {
    if (!connected()) return Result::NoCard;
    if (prologue_) return save_prologue(s, &title);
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
    if (!write("garage", garage)) return Result::DeviceError;
    s.garage_serial = 1;
    const Result r = save(s);
    if (r != Result::Ok) return r;
    // The icons: the disc's icon copied, its icon.sys with the title.
    if (disc_) {
        if (const std::optional<Bytes> icon = disc_("icon/GT4_Gamedata.ico")) write("icon0.ico", *icon);
        if (std::optional<Bytes> sys = disc_("icon/icon.sys"); sys && sys->size() >= 0x1C4) {
            // Line one, the program's text at 0x694DD8 (14 full-width letters), then the title.
            Bytes text = full_width("GRAN TURISMO 4");
            const Bytes second = full_width(title);
            text.insert(text.end(), second.begin(), second.end());
            text.resize(std::min<size_t>(text.size(), 0x43));
            std::memset(sys->data() + 0xC0, 0, 0x44);
            std::memcpy(sys->data() + 0xC0, text.data(), text.size());
            (*sys)[6] = 28, (*sys)[7] = 0; // where the second line starts, in bytes (0x1CBED0)
            for (size_t at : {0x104, 0x144, 0x184}) {
                std::memset(sys->data() + at, 0, 0x40);
                std::memcpy(sys->data() + at, "icon0.ico", 9);
            }
            write("icon.sys", *sys);
        }
    }
    return Result::Ok;
}

Result GameSave::save(GameState& s) {
    if (!connected()) return Result::NoCard;
    if (prologue_) return save_prologue(s, nullptr);
    if (earlier_japan()) {
        // An earlier build's save of the Japanese release (in Prologue's format): made anew in the release's own, under the
        // title its icon.sys gave (the second line was the title alone there).
        const std::optional<Bytes> sys = read("icon.sys");
        std::string title = sys && sys->size() >= 0x104 ? half_width(ByteSpan(sys->data() + 0xC0, 0x44)) : std::string();
        return save_new(s, title.empty() ? std::string("Game Data") : title);
    }
    u32 serial = s.garage_serial + 1;
    if (!serial) serial = 1;
    if (const Result r = update_header(s, serial, true); r != Result::Ok) return r;
    Bytes payload = write_game(s, codes_), release = write_release(s, codes_, layout_);
    if (!write(name_, scramble(release, 0, clock_word(), FileKind::GameData, coding_))) return Result::DeviceError;
    s.garage_serial = serial;
    s.saved_image = std::move(payload);
    if (layout_ == Layout::OnlineTest) s.release_image = std::move(release);
    write_mod_records(s);
    return Result::Ok;
}

Result GameSave::load_instance(GameState& into) const {
    if (!connected()) return Result::NoCard;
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
    read_mod_records(into);
    return Result::Ok;
}

Result GameSave::load(GameState& s) { return load_game(s, false); }

Result GameSave::load_for_resume(GameState& into) { return load_game(into, true); }

Result GameSave::load_game(GameState& s, bool for_resume) {
    if (!connected()) return Result::NoCard;
    const std::optional<Bytes> file = read(name_);
    if (!file) return Result::DeviceError;
    if (for_resume && (prologue_ || earlier_japan())) return Result::InvalidFile;
    if (prologue_) {
        GameState loaded = s;
        if (!read_prologue(*file, loaded)) return Result::InvalidFile;
        s.saved_image = std::move(loaded.saved_image), s.username = loaded.username, s.prologue_license = std::move(loaded.prologue_license);
        return Result::Ok;
    }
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
    if (!read_release(*file_payload, loaded, codes_, layout_, &wanted)) return Result::InvalidFile;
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
    read_mod_records(loaded);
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
    if (at + stride > garage->size()) return std::nullopt;
    const auto rec = decode_slot(ByteSpan(*garage).subspan(at, stride), garage_key, u32(slot));
    if (!rec || rec->size() < CarRecord::kSize) return std::nullopt;
    return record_of_slot(*rec);
}

Result GameSave::remove() {
    if (!connected()) return Result::NoCard;
    if (!host::remove_all(folder_)) return Result::DeviceError;
    host::remove_all(mod_records_file());
    return Result::Ok;
}

} // namespace gt4r::save
