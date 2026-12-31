#include "gt4r/formats/db/specdb.h"

#include "gt4r/formats/course/course_recipe.h"

#include "gt4r/formats/db/mod_cars.h"
#include "gt4r/formats/db/mod_makers.h"
#include "gt4r/formats/db/mod_wheels.h"
#include "gt4r/formats/db/mod_events.h"
#include "gt4r/formats/db/specdb_prologue.h"

#include "base/log.h"

#include <algorithm>
#include <charconv>
#include <cstring>

namespace gt4r::db {

namespace {

// The packed rows' bit stream: bits from the low end of each byte.
struct Bits {
    ByteSpan d;
    size_t pos; // in bits
    u32 peek(u32 n) const {
        u32 v = 0;
        for (u32 i = 0; i < n; ++i) {
            const size_t p = pos + i;
            if (p / 8 < d.size()) v |= u32((d[p / 8] >> (p & 7)) & 1) << i;
        }
        return v;
    }
};

struct Code {
    u8 bits, data;
    u32 code;
};

std::string cstring(ByteSpan d, size_t o, size_t n) {
    std::string s(reinterpret_cast<const char*>(d.data()) + o, n);
    while (!s.empty() && s.back() == '\0') s.pop_back(); // (the stored length takes in the terminator)
    return s;
}

} // namespace

// Layout: "GTDB", u32 flags, u32 rows, u32 row size; {u32 id, u32 offset}[rows] by id; then
//   u32 dictionary size (from here), u32 codes,
//   {u8 data, u8 bits}[256]: the byte a code of up to 8 bits stands for, by the next 8 bits of the
//       stream (bits 0: a longer code),
//   {u8 bits, u8 data, u16, u32 code}[codes];
//   u32 size of the plain rows (from here, with these 8 bytes), u32 plain rows (at most 64), the rows;
//   the packed rows, a row at its offset: u8 codes that follow, then the codes bit by bit:
//     the first is a byte: bits 0-5 a plain row, bits 6-7 the kind:
//       0 the plain row as it is; 1 a code per byte of the row;
//       2 the plain row with changes: a code per 8 bytes of the row (bit i: byte i changes),
//         then a code per changed byte.
Table Table::parse(ByteSpan d) {
    if (prologue::is_plain_table(d)) return prologue::parse_plain(d);
    if (!is_table(d)) throw FormatError("not a GTDB table");
    Table t;
    t.flags_ = rd32(d, 4);
    const u32 rows = rd32(d, 8);
    t.row_size_ = rd32(d, 12);
    if (t.row_size_ == 0 || t.row_size_ > 0x10000 || u64(rows) * 8 > d.size()) throw FormatError("GTDB: bad header");
    if (rows == 0) return t;
    size_t o = 0x10 + 8 * size_t(rows);
    const u32 dict_size = rd32(d, o), ncodes = rd32(d, o + 4);
    std::vector<Code> long_codes;
    ByteSpan prefix;
    if (ncodes) {
        prefix = d.subspan(o + 8, 512);
        for (u32 i = 0; i < ncodes; ++i) {
            const size_t c = o + 8 + 512 + 8 * size_t(i);
            if (d[c] > 8) long_codes.push_back({d[c], d[c + 1], rd32(d, c + 4)});
        }
    }
    const size_t plain_at = o + dict_size;
    const u32 plain_size = rd32(d, plain_at), plain_rows = rd32(d, plain_at + 4);
    if (plain_size < 8 || u64(plain_rows) * t.row_size_ > plain_size - 8 || plain_at + plain_size > d.size())
        throw FormatError("GTDB: bad plain rows");
    const ByteSpan plain = d.subspan(plain_at + 8, size_t(plain_rows) * t.row_size_);
    const size_t stream = plain_at + plain_size;

    t.data_.resize(size_t(rows) * t.row_size_);
    for (u32 r = 0; r < rows; ++r) {
        t.ids_.push_back(rd32(d, 0x10 + 8 * size_t(r)));
        const size_t at = stream + rd32(d, 0x10 + 8 * size_t(r) + 4);
        if (at >= d.size()) throw FormatError("GTDB: row out of range");
        Bits b{d, (at + 1) * 8};
        auto code = [&]() -> u8 {
            if (!ncodes) throw FormatError("GTDB: packed row without a dictionary");
            const u32 next = b.peek(8);
            if (const u8 bits = prefix[next * 2 + 1]) {
                b.pos += bits;
                return prefix[next * 2];
            }
            const u32 v = b.peek(24);
            for (const Code& c : long_codes)
                if ((v & ((1u << c.bits) - 1)) == c.code) {
                    b.pos += c.bits;
                    return c.data;
                }
            throw FormatError("GTDB: unknown code");
        };
        u8* out = t.data_.data() + size_t(r) * t.row_size_;
        const u8 head = code();
        const u32 kind = head >> 6, base = head & 63;
        if (kind != 1) {
            if (base >= plain_rows) throw FormatError("GTDB: plain row out of range");
            std::memcpy(out, plain.data() + size_t(base) * t.row_size_, t.row_size_);
        }
        if (kind == 1) {
            for (size_t k = 0; k < t.row_size_; ++k) out[k] = code();
        } else if (kind == 2) {
            std::vector<u8> mask((t.row_size_ + 7) / 8);
            for (u8& m : mask) m = code();
            for (size_t k = 0; k < t.row_size_; ++k)
                if (mask[k / 8] >> (k & 7) & 1) out[k] = code();
        } else if (kind == 3) {
            throw FormatError("GTDB: unknown row kind");
        }
        if ((b.pos + 7) / 8 > d.size()) throw FormatError("GTDB: row runs past the file");
    }
    if (!std::is_sorted(t.ids_.begin(), t.ids_.end())) throw FormatError("GTDB: rows not in id order");
    return t;
}

Table Table::make(u32 flags, size_t row_size, std::vector<u32> ids, Bytes data) {
    Table t;
    t.flags_ = flags, t.row_size_ = row_size, t.ids_ = std::move(ids), t.data_ = std::move(data);
    return t;
}

ByteSpan Table::row(u32 id) const {
    const auto it = std::lower_bound(ids_.begin(), ids_.end(), id);
    if (it == ids_.end() || *it != id) return {};
    return row_at(size_t(it - ids_.begin()));
}

void Table::add_rows(std::vector<std::pair<u32, Bytes>> rows) {
    std::stable_sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (auto& [id, bytes] : rows) {
        bytes.resize(row_size_);
        const size_t at = size_t(std::upper_bound(ids_.begin(), ids_.end(), id) - ids_.begin());
        ids_.insert(ids_.begin() + std::ptrdiff_t(at), id);
        data_.insert(data_.begin() + std::ptrdiff_t(at * row_size_), bytes.begin(), bytes.end());
    }
}

void Table::remove_rows(const std::set<u32>& ids) {
    std::vector<u32> keep_ids;
    Bytes keep;
    for (size_t i = 0; i < ids_.size(); ++i) {
        if (ids.count(ids_[i])) continue;
        keep_ids.push_back(ids_[i]);
        keep.insert(keep.end(), data_.begin() + std::ptrdiff_t(i * row_size_), data_.begin() + std::ptrdiff_t((i + 1) * row_size_));
    }
    ids_ = std::move(keep_ids), data_ = std::move(keep);
}

size_t Table::rows(u32 id, size_t& first) const {
    const auto range = std::equal_range(ids_.begin(), ids_.end(), id);
    first = size_t(range.first - ids_.begin());
    return size_t(range.second - range.first);
}

// "GTID", u32 count, u32 0, u32 table id; {u32 label offset, u32 row id}[count]; the labels from
// the end of that table: u16 length, the bytes.
Labels Labels::parse(ByteSpan d) {
    if (!is_labels(d)) throw FormatError("not a GTID label list");
    Labels l;
    const u32 n = rd32(d, 4);
    l.table_id = rd32(d, 12);
    const size_t base = 0x10 + 8 * size_t(n);
    if (base > d.size()) throw FormatError("GTID: bad count");
    for (u32 i = 0; i < n; ++i) {
        const size_t at = base + rd32(d, 0x10 + 8 * size_t(i));
        const u32 len = rd16(d, at);
        if (at + 2 + len > d.size()) throw FormatError("GTID: label out of range");
        l.entries.emplace_back(cstring(d, at + 2, len), rd32(d, 0x10 + 8 * size_t(i) + 4));
    }
    return l;
}

std::optional<u32> Labels::id(std::string_view label) const {
    for (const auto& [name, id] : entries)
        if (name == label) return id;
    return std::nullopt;
}

const std::string* Labels::label(u32 id) const {
    for (const auto& e : entries)
        if (e.second == id) return &e.first;
    return nullptr;
}

// "GTST", u32 count, 8 bytes; u32 offsets[count]; the strings from the end of that table: u16
// length, the bytes.
Strings Strings::parse(ByteSpan d) {
    if (!is_strings(d)) throw FormatError("not a GTST string pool");
    Strings s;
    const u32 n = rd32(d, 4);
    const size_t base = 0x10 + 4 * size_t(n);
    if (base > d.size()) throw FormatError("GTST: bad count");
    for (u32 i = 0; i < n; ++i) {
        const size_t at = base + rd32(d, 0x10 + 4 * size_t(i));
        const u32 len = rd16(d, at);
        if (at + 2 + len > d.size()) throw FormatError("GTST: string out of range");
        s.strings.push_back(cstring(d, at + 2, len));
    }
    return s;
}

SpecDb::SpecDb(Reader read, const Lister& list, std::string language) : read_(std::move(read)), language_(std::move(language)) {
    for (const std::string& name : list("specdb"))
        if (!name.empty() && name.back() == '/') {
            folder_ = "specdb/" + name;
            break;
        }
    if (folder_.empty()) throw FormatError("This disc has no car database (specdb/).");
    // Prologue's Traditional Chinese release has Japan's set and its own, and its start-up script takes its own (config-prologue:
    // region "tw"): known by its narration, the release's alone.
    if (const std::string own = "GT4_PROLOGUE_TW1000/"; prologue::is_prologue_folder(folder_)) {
        const auto has = [&](const std::string& folder, const std::string& name) {
            const std::vector<std::string> names = list(folder);
            return std::find(names.begin(), names.end(), name) != names.end();
        };
        if (has("specdb", own) && has("narration", "tw/") && !has("narration", "jp/")) folder_ = "specdb/" + own;
    }
    prologue_ = prologue::is_prologue_folder(folder_);
    for (const std::string& name : list(folder_))
        if (name.size() > 4 && name.compare(name.size() - 4, 4, ".dbt") == 0) names_.push_back(name.substr(0, name.size() - 4));
    language_ = names_of(language_);
}

std::string SpecDb::names_of(const std::string& language) const {
    const auto has = [&](const std::string& l) { return std::find(names_.begin(), names_.end(), "CAR_NAME_" + l) != names_.end(); };
    if (prologue_ || has(language)) return language;
    for (const char* other : {"japanese", "american"})
        if (has(other)) return other;
    for (const std::string& n : names_)
        if (n.rfind("CAR_NAME_", 0) == 0 && n.size() > 9) return n.substr(9);
    return language;
}

SpecDb::~SpecDb() = default;
SpecDb::SpecDb(SpecDb&&) noexcept = default;
SpecDb& SpecDb::operator=(SpecDb&&) noexcept = default;

void SpecDb::read_mod_makers(bool more) {
    if (makers_of_mods_ && !more) return;
    ModMakers m;
    if (!prologue_)
        if (const std::optional<Bytes> list = read_("mods/.cars"); list && !list->empty()) {
            m = ModMakers::read(std::string_view(reinterpret_cast<const char*>(list->data()), list->size()), makers_, tuners_, countries_, makers_of_mods_.get());
            const size_t known = makers_of_mods_ ? makers_of_mods_->statuses().size() : 0;
            for (size_t i = known; i < m.statuses().size(); ++i)
                if (const ModMakers::Status& s = m.statuses()[i]; !s.error.empty()) LOG_WARN("Mod maker %s (%s): %s", s.key.c_str(), s.mod.c_str(), s.error.c_str());
        }
    if (!m.statuses().empty() || !makers_of_mods_) makers_of_mods_ = std::make_unique<ModMakers>(std::move(m));
}

const ModMakers& SpecDb::mod_makers() {
    read_mod_makers(false);
    return *makers_of_mods_;
}

std::optional<ModPicture> SpecDb::mod_picture(std::string_view path) {
    if (mods_state_ == 1) return std::nullopt; // (the mods being worked out read the disc's pictures: has_file)
    if (std::optional<ModPicture> p = mod_events().picture(path)) return p;
    if (std::optional<ModPicture> p = mod_cars().picture(path)) return p;
    if (std::optional<ModPicture> p = mod_makers().picture(path)) return p;
    return mod_wheels().picture(path);
}

// The mods' cars are worked out from the tables as the disc has them; then what they add goes into every table, label list
// and pool read so far, and into the others as they are read.
void SpecDb::prepare_mods() {
    if (mods_state_ != 0) return;
    mods_state_ = 1;
    read_mod_makers(false); // (the cars name them)
    ModCars m;
    if (!prologue_)
        if (const std::optional<Bytes> list = read_("mods/.cars"); list && !list->empty()) try {
                m = ModCars::build(*this, std::string_view(reinterpret_cast<const char*>(list->data()), list->size()), makers_);
                for (const ModCarStatus& s : m.statuses())
                    if (!s.loaded()) LOG_WARN("Mod car %s (%s): %s", s.label.c_str(), s.mod.c_str(), s.error.c_str());
            } catch (const std::exception& e) {
                LOG_WARN("Mod cars: %s", e.what());
                m = ModCars();
            }
    mods_ = std::make_unique<ModCars>(std::move(m));
    if (!prologue_)
        if (const std::optional<Bytes> list = read_("mods/.cars"); list && !list->empty())
            read_mod_courses(std::string_view(reinterpret_cast<const char*>(list->data()), list->size()));
    // (before the events, whose races may be on them: into what is read already, then into each as it is read)
    for (auto& [name, t] : tables_)
        if (t) extend_courses(name, *t);
    for (auto& [name, l] : labels_)
        if (l) extend_courses(name, *l);
    courses_ready_ = true;
    // The mods' wheels: against the disc's WHEEL labels and row size.
    ModWheels w;
    if (!prologue_) try {
            std::optional<Labels> disc_labels;
            if (const std::optional<Bytes> file = read_(folder_ + "WHEEL.idi")) disc_labels = Labels::parse(*file);
            size_t row_size = 0;
            if (const auto it = tables_.find("WHEEL"); it != tables_.end() && it->second) row_size = it->second->row_size();
            else if (const std::optional<Bytes> file = read_(folder_ + "WHEEL.dbt")) row_size = Table::parse(*file).row_size();
            w = ModWheels::build(read_, disc_labels ? &*disc_labels : nullptr, row_size);
            for (const ModWheelStatus& s : w.statuses())
                if (!s.loaded()) LOG_WARN("Mod wheel %s (%s): %s", s.label.c_str(), s.mod.c_str(), s.error.c_str());
        } catch (const std::exception& e) {
            LOG_WARN("Mod wheels: %s", e.what());
            w = ModWheels();
        }
    wheels_ = std::make_unique<ModWheels>(std::move(w));
    for (auto& [name, t] : tables_)
        if (t) mods_->extend(name, *t), wheels_->extend(name, *t);
    for (auto& [name, l] : labels_)
        if (l) mods_->extend(name, *l), wheels_->extend(name, *l);
    for (auto& [name, s] : strings_)
        if (s) mods_->extend(name, *s);
    // The mods' events, worked out on the tables as they stand now (mod cars in), then added to every table read and to come.
    ModEvents ev;
    if (campaign_ && !prologue_) {
        ev = ModEvents::build(*this, {});
        for (const auto& s : ev.statuses())
            if (!s.loaded()) throw FormatError(s.file + " " + s.error);
    } else if (!prologue_)
        if (const std::optional<Bytes> list = read_("mods/.cars"); list && !list->empty()) try {
                ev = ModEvents::build(*this, std::string_view(reinterpret_cast<const char*>(list->data()), list->size()));
                for (const ModEventStatus& s : ev.statuses())
                    if (s.loaded()) LOG_INFO("Mod event %s (%s): loaded", s.series.c_str(), s.mod.c_str());
                    else LOG_WARN("Mod event %s (%s): %s", s.series.c_str(), s.mod.c_str(), s.error.c_str());
            } catch (const std::exception& e) {
                LOG_WARN("Mod events: %s", e.what());
                ev = ModEvents();
            }
    events_ = std::make_unique<ModEvents>(std::move(ev));
    for (auto& [name, t] : tables_)
        if (t) events_->extend(name, *t);
    for (auto& [name, l] : labels_)
        if (l) events_->extend(name, *l);
    mods_state_ = 2;
    warn_dealers();
}

// Each mod car for sale whose brand no dealer's list has: the warning the menus give it as they put it on its maker's
// (mod_car_dealer), from the dealers' lists file alone (one script file read, not run).
void SpecDb::warn_dealers() {
    if (dealer_lists_.empty() || !mods_ || mods_->empty()) return;
    const std::optional<Bytes> file = read_(dealer_lists_);
    if (!file) return;
    DealerLists lists;
    try {
        lists = DealerLists::read(*file);
    } catch (const std::exception& e) {
        LOG_WARN("Mod cars' dealers: %s: %s", dealer_lists_.c_str(), e.what());
        return;
    }
    std::map<int, std::string> makers = makers_, brands = tuners_;
    for (const ModMakerDef& m : mod_makers().makers()) makers[m.maker] = m.key, brands[m.tuner] = m.key;
    const Table* cars = table("GENERIC_CAR");
    const Labels* labels = this->labels("GENERIC_CAR");
    if (!cars || !labels) return;
    for (const std::string& label : mods_->labels()) {
        const ModCarDef* def = mods_->def(label);
        const std::optional<u32> id = labels->id(label);
        const ByteSpan row = id ? cars->row(*id) : ByteSpan();
        if (!def || !def->for_sale || row.size() < 0x18) continue;
        const auto m = makers.find(row[0x0F]);
        const auto b = brands.find(row[0x10]);
        const std::string maker = m != makers.end() ? m->second : std::string();
        const std::string brand = b != brands.end() ? b->second : std::string();
        const gt3r::data::DealerChoice c = mod_car_dealer(
            brand, maker, [&](const std::string& key) { return lists.new_or_legend.count(key) > 0; },
            [&](const std::string& key) { return lists.complete.count(key) > 0; });
        if (!c.warning.empty()) mods_->warn(label, c.warning);
    }
}

const ModEvents& SpecDb::mod_events() {
    prepare_mods();
    return *events_;
}

const ModWheels& SpecDb::mod_wheels() {
    prepare_mods();
    return *wheels_;
}

const ModCars& SpecDb::mod_cars() {
    prepare_mods();
    return *mods_;
}

void SpecDb::warn_mod_car(const std::string& label, const std::string& warning) {
    if (mods_) mods_->warn(label, warning);
}

std::vector<std::string> SpecDb::add_mod_cars() {
    prepare_mods();
    if (prologue_ || !mods_) return {};
    const std::optional<Bytes> list = read_("mods/.cars");
    if (!list || list->empty()) return {};
    ModCars more;
    read_mod_makers(true); // (a mod's makers installed since)
    mods_state_ = 1; // (the builder reads the tables as they are now, the cars in so far included)
    try {
        more = ModCars::build_more(*this, std::string_view(reinterpret_cast<const char*>(list->data()), list->size()), makers_, *mods_);
    } catch (const std::exception& e) {
        LOG_WARN("Mod cars: %s", e.what());
        more = ModCars();
    }
    for (const ModCarStatus& s : more.statuses())
        if (!s.loaded()) LOG_WARN("Mod car %s (%s): %s", s.label.c_str(), s.mod.c_str(), s.error.c_str());
    for (auto& [name, t] : tables_)
        if (t) more.extend(name, *t);
    for (auto& [name, l] : labels_)
        if (l) more.extend(name, *l);
    for (auto& [name, st] : strings_)
        if (st) more.extend(name, *st);
    std::vector<std::string> added = more.labels();
    mods_->merge(std::move(more));
    mods_state_ = 2;
    warn_dealers();
    return added;
}

std::vector<std::string> SpecDb::remove_mod_cars() {
    prepare_mods();
    if (prologue_ || !mods_) return {};
    const std::optional<Bytes> list = read_("mods/.cars");
    std::set<std::string> listed, gone;
    if (list) {
        const std::string_view t(reinterpret_cast<const char*>(list->data()), list->size());
        for (size_t at = 0; at < t.size();) {
            size_t end = t.find('\n', at);
            if (end == std::string_view::npos) end = t.size();
            const std::string_view line = t.substr(at, end - at);
            if (const size_t tab = line.find('\t'); tab != std::string_view::npos) listed.insert(std::string(line.substr(tab + 1)));
            at = end + 1;
        }
    }
    for (const ModCarStatus& s : mods_->statuses())
        if (!listed.count(s.file)) gone.insert(s.file);
    if (gone.empty()) return {};
    const ModCars::Removed r = mods_->remove(gone);
    for (auto& [name, t] : tables_) {
        if (!t) continue;
        std::set<u32> ids;
        for (const std::string& k : {name, std::string(name.rfind("VARIATION", 0) == 0 ? "VARIATION" : "")})
            if (const auto it = r.ids.find(k); it != r.ids.end()) ids.insert(it->second.begin(), it->second.end());
        if (!ids.empty()) t->remove_rows(ids);
    }
    for (auto& [name, l] : labels_)
        if (const auto gone_labels = r.labels.find(name); l && gone_labels != r.labels.end())
            std::erase_if(l->entries, [&](const std::pair<std::string, u32>& e) { return gone_labels->second.count(e.first) > 0; });
    return r.cars;
}

std::optional<Bytes> SpecDb::mod_car_file(u64 code) const { return mods_ ? mods_->car_file(code) : std::nullopt; }

std::optional<Bytes> SpecDb::car_file(u64 code) {
    prepare_mods();
    if (mods_)
        if (std::optional<Bytes> f = mods_->car_file(code)) return f;
    char name[40];
    std::snprintf(name, sizeof name, "CARS/%016llX", static_cast<unsigned long long>(code));
    return read_(folder_ + name);
}

std::optional<Bytes> SpecDb::race_file(u32 race_row) {
    prepare_mods();
    if (mods_ && !campaign_)
        if (std::optional<Bytes> f = mods_->race_file(race_row)) return f;
    if (events_)
        if (std::optional<Bytes> f = events_->race_file(race_row)) return f;
    char name[40];
    std::snprintf(name, sizeof name, "RACES/%08X%08X", 35u, race_row);
    return read_(folder_ + name);
}

const Table* SpecDb::table(const std::string& name) {
    prepare_mods();
    auto it = tables_.find(name);
    if (it == tables_.end()) {
        std::optional<Table> t;
        const std::string file_name = prologue_ ? prologue::file_name(name) : name;
        if (const std::optional<Bytes> file = read_(folder_ + file_name + ".dbt")) t = Table::parse(*file);
        if (t && prologue_) t = prologue::to_gt4(name, *t, *this);
        if (t && mods_) mods_->extend(name, *t);
        if (t && wheels_) wheels_->extend(name, *t);
        if (t && events_) events_->extend(name, *t);
        if (t && courses_ready_) extend_courses(name, *t);
        it = tables_.emplace(name, std::move(t)).first;
    }
    return it->second ? &*it->second : nullptr;
}

const Labels* SpecDb::labels(const std::string& name) {
    prepare_mods();
    auto it = labels_.find(name);
    if (it == labels_.end()) {
        std::optional<Labels> l;
        if (const std::optional<Bytes> file = read_(folder_ + (prologue_ ? prologue::file_name(name) : name) + ".idi")) l = Labels::parse(*file);
        if (l && prologue_) l = prologue::to_gt4(std::move(*l));
        if (l && mods_) mods_->extend(name, *l);
        if (l && wheels_) wheels_->extend(name, *l);
        if (l && events_) events_->extend(name, *l);
        if (l && courses_ready_) extend_courses(name, *l);
        it = labels_.emplace(name, std::move(l)).first;
    }
    return it->second ? &*it->second : nullptr;
}

std::string SpecDb::label_of(const std::string& table, u32 id) {
    const Labels* l = labels(table);
    const std::string* s = l ? l->label(id) : nullptr;
    return s ? *s : std::string();
}

const Strings* SpecDb::strings(const std::string& name) {
    prepare_mods();
    auto it = strings_.find(name);
    if (it == strings_.end()) {
        std::optional<Strings> s;
        if (const std::optional<Bytes> file = read_(folder_ + name + ".sdb")) s = Strings::parse(*file);
        if (s && mods_) mods_->extend(name, *s);
        it = strings_.emplace(name, std::move(s)).first;
    }
    return it->second ? &*it->second : nullptr;
}

// CAR_NAME_<language> rows are four string numbers of <language>_StrDB, the first the car's name;
// COURSE_NAME_<language> rows one. The rows have the ids of GENERIC_CAR's and COURSE's.
// CAR_VARIATION_<language> rows start with the id of the car's rows in VARIATION<language>, one
// row per paint, labelled "<model>_<n>".

std::string SpecDb::paint_model(const std::string& language, u32 group) {
    const Labels* labelled = labels("VARIATION" + language);
    const std::string* label = labelled ? labelled->label(group) : nullptr;
    if (!label) return {};
    // The program reads the files' name from the row's first word, a number of the language's strings (0x307970 in SCUS-97436).
    // The label is that name and the paint's number; a row may be labelled with the name alone (Spec II's fpv_0003). A mod
    // car's row keeps its donor's number: its label names its own files.
    const Table* paints = table("VARIATION" + language);
    const Strings* pool = strings(language + "_StrDB");
    size_t first = 0;
    if (paints && pool && paints->rows(group, first))
        if (const ByteSpan row = paints->row_at(first); row.size() >= 4 && pool->at(rd32(row, 0)) == *label) return *label;
    return label->substr(0, label->rfind('_'));
}

std::vector<CarEntry> SpecDb::cars() {
    std::vector<CarEntry> out;
    const Labels* l = labels("GENERIC_CAR");
    const Table* names = table("CAR_NAME_" + language_);
    const Strings* pool = strings(language_ + "_StrDB");
    const Table* car_paints = table("CAR_VARIATION_" + language_);
    const Table* paints = table("VARIATION" + language_);
    if (!l) return out;
    for (const auto& [label, id] : l->entries) {
        CarEntry c{id, label, {}, {}, 0};
        if (names && pool)
            if (const ByteSpan row = names->row(id); row.size() >= 4) c.name = pool->at(rd32(row, 0));
        if (car_paints && paints)
            if (const ByteSpan row = car_paints->row(id); row.size() >= 4) {
                const u32 group = rd32(row, 0);
                size_t first = 0;
                c.paints = u32(paints->rows(group, first));
                c.model = paint_model(language_, group);
            }
        out.push_back(std::move(c));
    }
    std::sort(out.begin(), out.end(), [](const CarEntry& a, const CarEntry& b) { return a.name != b.name ? a.name < b.name : a.id < b.id; });
    return out;
}

std::optional<u32> SpecDb::default_part(const std::string& car_label, u32 table_id) {
    const Labels* l = labels("DEFAULT_PARTS");
    const Table* t = table("DEFAULT_PARTS");
    if (!l || !t) return std::nullopt;
    const std::optional<u32> id = l->id("df_pt_" + car_label);
    if (!id) return std::nullopt;
    const ByteSpan row = t->row(*id);
    for (size_t o = 0; o + 8 <= row.size(); o += 8)
        if (rd32(row, o + 4) == table_id && rd32(row, o) != 0xFFFFFFFFu) return rd32(row, o);
    return std::nullopt;
}

u32 SpecDb::description_id(const std::string& car_label) {
    // (The name table's labels: it has rows for a few cars GENERIC_CAR lacks; the ids are the same.) The language's own table,
    // else Japan's: on Japan's disc only CAR_NAME_japanese carries the numbers (CAR_NAME_american's +0x0C is 0).
    auto in = [&](const std::string& language) -> u32 {
        const Table* names = table("CAR_NAME_" + language);
        std::optional<u32> id;
        if (const Labels* l = names ? labels("CAR_NAME_" + language) : nullptr) id = l->id(car_label);
        if (const Labels* l = names && !id ? labels("GENERIC_CAR") : nullptr) id = l->id(car_label);
        const ByteSpan row = id ? names->row(*id) : ByteSpan{};
        return row.size() >= 16 ? rd32(row, 12) : 0;
    };
    const u32 own = in(language_);
    return own != 0 || language_ == "japanese" ? own : in("japanese");
}

// CHASSIS (table 6) rows, u16 millimetres: +0x00 length, +0x02 height, +0x04 wheelbase, +0x06 weight
// (kg), +0x12 / +0x14 the width across the front / rear tires' outer faces, +0x16 / +0x18 the front /
// rear tires' diameter. FRONTTIRE / REARTIRE (25 / 26) rows start with the id of a TIRESIZE row
// (31): +0x00 u8 aspect / 5, +0x02 u8 rim inches x 10, +0x03 u8 width / 5 mm.
bool SpecDb::car_wheels(const std::string& car_label, WheelLayout& out) {
    // A car without a row of default parts: its own rows by label ("ch_<car label>_a").
    auto own = [&](const char* table_name, const char* prefix) -> std::optional<u32> {
        const Labels* l = labels(table_name);
        if (!l) return std::nullopt;
        const std::string start = prefix + car_label + "_";
        std::optional<std::pair<std::string, u32>> best;
        for (const auto& [label, id] : l->entries)
            if (label.size() == start.size() + 1 && label.compare(0, start.size(), start) == 0 && (!best || label < best->first))
                best.emplace(label, id);
        return best ? std::optional<u32>(best->second) : std::nullopt;
    };
    std::optional<u32> chassis = default_part(car_label, 6);
    if (!chassis) chassis = own("CHASSIS", "ch_");
    const Table* ct = table("CHASSIS");
    if (!chassis || !ct) return false;
    const ByteSpan c = ct->row(*chassis);
    if (c.size() < 0x1A) return false;
    out.wheelbase = float(rd16(c, 0x04)) * 0.001f;
    const Table* sizes = table("TIRESIZE");
    for (int axle = 0; axle < 2; ++axle) {
        out.outer_width[axle] = float(rd16(c, 0x12 + 2 * size_t(axle))) * 0.001f;
        out.tire_diameter[axle] = float(rd16(c, 0x16 + 2 * size_t(axle))) * 0.001f;
        std::optional<u32> tire = default_part(car_label, axle == 0 ? 25 : 26);
        if (!tire) tire = own(axle == 0 ? "FRONTTIRE" : "REARTIRE", axle == 0 ? "ft_" : "rt_");
        const Table* tt = table(axle == 0 ? "FRONTTIRE" : "REARTIRE");
        if (!tire || !tt || !sizes) return false;
        const ByteSpan tr = tt->row(*tire);
        if (tr.size() < 4) return false;
        const ByteSpan sz = sizes->row(rd32(tr, 0));
        if (sz.size() < 4) return false;
        out.tire_width[axle] = float(sz[3]) * 0.005f;
    }
    return out.wheelbase > 0;
}

void SpecDb::read_mod_courses(std::string_view list) {
    mod_courses_.clear(), mod_course_rows_.clear();
    std::optional<Labels> disc_labels;
    std::optional<Table> disc_rows;
    if (const std::optional<Bytes> f = read_(folder_ + "COURSE.idi")) disc_labels = Labels::parse(*f);
    if (const std::optional<Bytes> f = read_(folder_ + "COURSE.dbt")) disc_rows = Table::parse(*f);
    if (!disc_labels || !disc_rows || disc_rows->size() == 0) return;
    std::set<u32> ids;
    for (const auto& [label, id] : disc_labels->entries) ids.insert(id);
    std::vector<ModCourse> found;
    for (size_t at = 0; at < list.size();) {
        size_t end = list.find('\n', at);
        if (end == std::string_view::npos) end = list.size();
        const std::string_view line = list.substr(at, end - at);
        at = end + 1;
        const size_t tab = line.find('\t');
        if (tab == std::string_view::npos) continue;
        ModCourse c;
        c.mod = std::string(line.substr(0, tab)), c.file = std::string(line.substr(tab + 1));
        const size_t slash = c.file.find_last_of('/');
        if (slash == std::string::npos || slash < 8 || c.file.compare(slash - 8, 8, "/courses") != 0 || !gt3r::to_lower(c.file).ends_with(".ini")) continue;
        c.label = c.file.substr(slash + 1, c.file.size() - slash - 5);
        c.name = c.label;
        found.push_back(std::move(c));
    }
    // The last mod of the list first: of two mods' courses of a label its files win (gt3r::Vfs), so its INI does.
    std::set<std::string> taken;
    for (auto it = found.rbegin(); it != found.rend(); ++it) {
        ModCourse& c = *it;
        try {
            const std::optional<gt3r::IniDocument> ini = gt3r::course::load_course_ini(c.file);
            if (!ini) throw FormatError("cannot read it");
            if (const std::optional<std::string> n = ini->get("course", "name"); n && !n->empty()) c.name = *n;
            if (disc_labels->id(c.label)) throw FormatError("the disc has a course " + c.label);
            if (!taken.insert(c.label).second) throw FormatError("a mod of higher priority has a course " + c.label);
            c.weather = gt3r::course::course_weather(*ini);
            c.menu = read_mod_course_menu(*ini, c.file);
            // The row: its base's (a disc course by its label), else Tsukuba's: a paved circuit with a rolling start, fuel and B-spec.
            const std::optional<u32> circuit = disc_labels->id("tsukuba");
            ByteSpan row = circuit ? disc_rows->row(*circuit) : disc_rows->row_at(0);
            bool has_base = false; // a course of the disc
            if (const std::optional<std::string> base = ini->get("course", "base"); base && !gt3r::course::recipe_value_is_file(*base)) {
                const std::optional<u32> id = disc_labels->id(*base);
                if (!id) throw FormatError("base: there is no course '" + *base + "'");
                row = disc_rows->row(*id), has_base = true;
            }
            Bytes r(row.begin(), row.end());
            const std::optional<u8> surface = course::mod_course_surface(*ini, has_base && r.size() > 0x10 ? std::optional<u8>(r[0x10]) : std::nullopt);
            if (surface && r.size() > 0x10) r[0x10] = *surface;
            // The most cars on it (+0x11), the player's included: its own, else its base course's; 6 without one.
            if (r.size() > 0x11) {
                if (const std::optional<std::string> n = ini->get("course", "cars")) {
                    int cars = 0;
                    const auto [end_at, ec] = std::from_chars(n->data(), n->data() + n->size(), cars);
                    if (ec != std::errc() || end_at != n->data() + n->size() || cars < 1 || cars > 6) throw FormatError("cars: 1 to 6, not '" + *n + "'");
                    r[0x11] = u8(cars);
                } else if (!has_base) r[0x11] = 6;
            }
            c.no_lap = r.size() > 0x12 && r[0x12] != 0;
            // (from the label, as a mod car's: a recording keeps its course by this number, whatever mods come and go)
            c.id = mod_row_id(c.label, "COURSE", 0);
            while (!ids.insert(c.id).second) c.id = 0x40000000u | ((c.id + 1) & 0x3FFFFFFFu);
            mod_course_rows_.emplace_back(c.id, std::move(r));
        } catch (const std::exception& e) {
            c.error = e.what();
            LOG_WARN("Mod course %s (%s): %s", c.label.c_str(), c.mod.c_str(), c.error.c_str());
        }
    }
    mod_courses_ = std::move(found);
}

void SpecDb::extend_courses(const std::string& name, Table& t) const {
    if (name == "COURSE" && !mod_course_rows_.empty()) t.add_rows(mod_course_rows_);
}

void SpecDb::extend_courses(const std::string& name, Labels& l) const {
    if (name != "COURSE") return;
    for (const ModCourse& c : mod_courses_)
        if (c.id) l.entries.emplace_back(c.label, c.id);
}

const std::vector<SpecDb::ModCourse>& SpecDb::mod_courses() {
    prepare_mods();
    return mod_courses_;
}

const SpecDb::ModCourse* SpecDb::mod_course(const std::string& label) {
    for (const ModCourse& c : mod_courses())
        if (c.id && c.label == label) return &c;
    return nullptr;
}

const gt3r::Tex1::Image* SpecDb::mod_course_image(const std::string& path) {
    const std::optional<CoursePicture> what = course_picture_of(path);
    return what ? mod_course_image(*what) : nullptr;
}

const gt3r::Tex1::Image* SpecDb::mod_course_screen(const std::string& label) { return mod_course_image(CoursePicture{CoursePicture::Kind::Screen, label}); }

const gt3r::Tex1::Image* SpecDb::mod_course_image(const CoursePicture& what) {
    const ModCourse* c = mod_course(what.label);
    if (!c) return nullptr;
    const auto [at, made] = mod_course_images_.try_emplace({int(what.kind), what.label});
    if (made)
        if (std::optional<gt3r::Tex1::Image> i = mod_course_picture(c->menu, c->no_lap, what, read_)) at->second = std::make_unique<gt3r::Tex1::Image>(std::move(*i));
    return at->second.get();
}

gt3r::course::CourseWeather SpecDb::course_weather(const std::string& label) {
    for (const ModCourse& c : mod_courses())
        if (c.id && c.label == label) return c.weather;
    return {};
}

std::vector<CourseEntry> SpecDb::courses() {
    std::vector<CourseEntry> out;
    const Labels* l = labels("COURSE");
    const Table* names = table("COURSE_NAME_" + language_);
    const Strings* pool = strings(language_ + "_StrDB");
    if (!l) return out;
    for (const auto& [label, id] : l->entries) {
        CourseEntry c{id, label, {}};
        if (names && pool)
            if (const ByteSpan row = names->row(id); row.size() >= 4) c.name = pool->at(rd32(row, 0));
        for (const ModCourse& m : mod_courses_)
            if (m.id == id && m.label == label) c.name = m.name;
        out.push_back(std::move(c));
    }
    std::sort(out.begin(), out.end(), [](const CourseEntry& a, const CourseEntry& b) { return a.id < b.id; });
    return out;
}

std::string SpecDb::short_car_name(u32 car_id, const std::string& name, const std::string& wanted) {
    const std::string language = names_of(wanted);
    const auto blank = [](const std::string& s) { return s.find_first_not_of(' ') == std::string::npos; };
    std::string short_name;
    const size_t at = prologue() ? 12 : 8;
    const Table* t = table("CAR_NAME_" + language);
    const Strings* pool = strings(language + "_StrDB");
    if (t && pool)
        if (const ByteSpan row = t->row(car_id); row.size() >= at + 4) {
            short_name = pool->at(rd32(row, at));
            if (blank(short_name)) short_name = pool->at(rd32(row, 0));
        }
    if (!blank(short_name)) return short_name;
    for (const char* lang : {"american", "british", "japanese", "french", "german", "italian", "spanish"}) {
        const Table* other = table(std::string("CAR_NAME_") + lang);
        const Strings* other_pool = strings(std::string(lang) + "_StrDB");
        if (!other || !other_pool) continue;
        const ByteSpan row = other->row(car_id);
        if (row.size() < 12 || other_pool->at(rd32(row, 0)) != name) continue;
        short_name = other_pool->at(rd32(row, 8));
        return blank(short_name) ? std::string() : short_name;
    }
    return {};
}

std::string names_language(const std::string& code) {
    if (code == "JP") return "japanese";
    if (code == "GB" || code == "PT") return "british";
    if (code == "FR") return "french";
    if (code == "DE") return "german";
    if (code == "IT") return "italian";
    if (code == "ES") return "spanish";
    if (code == "KR") return "korean";
    if (code == "CN") return "chinese";
    if (code == "TW") return "big5";
    return "american";
}

std::string prologue_names_language(const std::string& region) { return region == "tw" ? "big5" : "japanese"; }

} // namespace gt4r::db
