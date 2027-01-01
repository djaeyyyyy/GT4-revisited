#include "gt4r/net/lobby.h"

#include "gt4r/net/identity.h"

#include "base/log.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <utility>

namespace gt4r::net {

namespace {

constexpr u8 kRecordVersion = 2; // protocol 8: the car choice carries wheel offers
constexpr size_t kMaxRecord = 1024; // (Session::set_car_info's limit)
const Member kNobody{};

// One source per offered item, in wire order. A guest cannot advertise a course.
u8 source_slots(const Member& m, bool host) {
    u8 mask = host && !m.course.empty() ? 1 : 0;
    if (m.choice) {
        if (!m.choice->package.empty()) mask |= 2;
        if (!m.choice->livery.empty()) mask |= 4;
        if (!m.choice->wheels.empty()) mask |= 8;
        if (m.choice->wheels.size() == 2) mask |= 16;
    }
    return mask;
}

// The session owns the roster. Ignore stale/duplicate ids and put newcomers at the back.
std::vector<u8> ordered_grid(const std::vector<u8>& session, const std::vector<u8>& order) {
    std::vector<u8> out;
    auto add = [&](u8 id) {
        if (std::find(out.begin(), out.end(), id) == out.end()) out.push_back(id);
    };
    for (u8 id : order)
        if (std::find(session.begin(), session.end(), id) != session.end()) add(id);
    for (u8 id : session) add(id);
    return out;
}

} // namespace

const char* type_rule_name(int type) {
    static const char* const n[] = {"any", "production", "race", "tuned", "concept"};
    return type >= 0 && type <= kTypeRules ? n[type] : "?";
}
const char* drive_rule_name(int drive) {
    static const char* const n[] = {"any", "FF", "FR", "4WD", "MR", "RR"};
    return drive >= 0 && drive <= kDriveRules ? n[drive] : "?";
}
const char* aspiration_rule_name(int aspiration) {
    static const char* const n[] = {"any", "naturally aspirated", "turbo", "supercharged"};
    return aspiration >= 0 && aspiration <= kAspirationRules ? n[aspiration] : "?";
}

namespace {

std::string power_text(int ps, float unit, const std::string& name) { return std::to_string(int(float(ps) * unit + 0.5f)) + " " + name; }

} // namespace

std::string limits_summary(const LobbyLimits& r, float unit, const std::string& unit_name) {
    std::string out;
    auto add = [&](const std::string& s) { out += (out.empty() ? "" : ", ") + s; };
    if (!r.any_car) add("favorites");
    if (r.type) add(type_rule_name(r.type));
    if (r.drive) add(drive_rule_name(r.drive));
    if (r.aspiration) add(aspiration_rule_name(r.aspiration));
    if (!r.garage_cars) add("stock");
    if (r.stock_settings) add("stock settings");
    if (r.max_power) add("at most " + power_text(r.max_power, unit, unit_name));
    if (!r.mods) add("no mod cars");
    return out.empty() ? "any car" : out;
}

std::string facts_problem(const CarFacts& f, const LobbyLimits& r) {
    if (!r.mods && f.mod) return "mod cars are not allowed";
    if (!f.known) return {};
    if (r.type && f.category + 1 != r.type) return std::string(type_rule_name(r.type)) + " cars only";
    if (r.drive && f.drive != r.drive) return std::string(drive_rule_name(r.drive)) + " cars only" + (f.drive ? std::string(" (this is ") + drive_rule_name(f.drive) + ")" : "");
    if (r.aspiration && f.aspiration != r.aspiration) return std::string(aspiration_rule_name(r.aspiration)) + " cars only";
    if (!r.garage_cars && f.tuned) return "tuned garage cars are not allowed (stock cars only)";
    if (r.stock_settings && f.settings_changed) return "changed settings are not allowed (stock settings only)";
    for (int k : f.tires)
        if (k >= 0 && !((r.tires >> k) & 1)) return "its tires are not allowed";
    return {};
}

std::string power_problem(int ps, const LobbyLimits& r, float unit, const std::string& unit_name) {
    if (!r.max_power || ps <= int(r.max_power)) return {};
    return power_text(ps, unit, unit_name) + " is over the " + power_text(r.max_power, unit, unit_name) + " limit";
}

std::string limits_problem(const CarBuilder& builder, const CarChoice& c, const LobbyLimits& limits, float unit, const std::string& unit_name) {
    const CarFacts f = builder.facts(c);
    if (!limits.mods && f.mod) return facts_problem(f, limits); // (a mod car that is not let in is not missed here either)
    if (const std::string why = builder.problem(c); !why.empty()) return why;
    if (const std::string why = facts_problem(f, limits); !why.empty()) return why;
    return limits.max_power ? power_problem(builder.power(c), limits, unit, unit_name) : std::string();
}

LobbyLimits Lobby::limits() const {
    LobbyLimits l = host_member().limits;
    if (loose_course && !host_member().course.empty() && loose_course(host_member().course)) l.tires = kAllTires;
    return l;
}

bool Member::operator==(const Member& o) const {
    return encode_member(*this, true) == encode_member(o, true);
}

Bytes encode_member(const Member& m, bool host) {
    gt3r::net::Writer w;
    w.u8_(kRecordVersion);
    for (const std::string* s : {&m.account, &m.style, &m.target, &m.course, &m.car}) w.str(s->substr(0, 0x3F));
    w.u8_(m.paint);
    w.u8_(u8(m.sequence)), w.u8_(u8(m.client_count)), w.u32_(m.time), w.u8_(u8(m.ready_to_race));
    for (u32 v : m.entry) w.u32_(v);
    w.u16_(m.sync), w.u16_(m.ended);
    w.u8_(u8((host ? 1 : 0) | (m.choice ? 2 : 0) | (m.closed ? 4 : 0)));
    if (host) {
        w.u16_(m.round);
        w.u8_(u8(m.rules.laps)), w.u8_(m.rules.tire_wear ? 1 : 0), w.u8_(u8(m.rules.handicap)), w.u8_(u8(m.rules.boost)), w.u8_(u8(m.rules.penalty)),
            w.u8_(u8(m.rules.heavy)), w.u16_(u16(m.rules.ghost_ping_ms));
        w.u16_(m.limits.max_power), w.u8_(u8((m.limits.garage_cars ? 1 : 0) | (m.limits.any_car ? 2 : 0)));
    }
    if (m.choice && !write_choice(w, *m.choice)) return {};
    // The host's tire rule after the rest (a reader that knows none stops before it): u8 'T', u16 the kinds allowed.
    if (host && m.limits.tires != kAllTires) w.u8_('T'), w.u16_(m.limits.tires);
    // Then its other rules: u8 'R', u8 no mod cars 1, stock settings 2, u8 type, u8 drivetrain, u8 aspiration.
    if (const LobbyLimits& l = m.limits; host && (!l.mods || l.stock_settings || l.type || l.drive || l.aspiration))
        w.u8_('R'), w.u8_(u8((l.mods ? 0 : 1) | (l.stock_settings ? 2 : 0))), w.u8_(l.type), w.u8_(l.drive), w.u8_(l.aspiration);
    // And that its game knows the host's CPU cars: u8 'C'.
    if (m.cpu_cars) w.u8_('C');
    // And the livery its car wears: u8 'L', the package's hash, u32 its size (a reader that knows none stops before it).
    if (m.choice && !m.choice->livery.empty()) w.u8_('L'), w.str(m.choice->livery), w.u32_(m.choice->livery_size);
    // And a colour of a mod's it wears: u8 'K', u8 R, G, B (after the livery, which a reader that knows no colour keeps).
    if (m.choice && m.choice->colour) w.u8_('K'), w.u8_(u8(*m.choice->colour)), w.u8_(u8(*m.choice->colour >> 8)), w.u8_(u8(*m.choice->colour >> 16));
    // And of a game that knows an order of the grid: u8 'G', u8 GridOrder, u8 count, u8 car ids (a guest's: 0, 0).
    if (m.grid_order) {
        const size_t n = host ? std::min<size_t>(m.grid.order.size(), size_t(kMaxLobbyPlayers)) : 0;
        w.u8_('G'), w.u8_(host ? u8(m.grid.by) : u8(0)), w.u8_(u8(n));
        for (size_t i = 0; i < n; ++i) w.u8_(m.grid.order[i]);
    }
    // Optional final section. The positions bind the IDs to this record's offers.
    // Older games ignore it. Never lose a whole car record to optional metadata.
    const auto& s = m.sources;
    const std::array sources{s.course, s.car, s.livery, s.wheels[0], s.wheels[1]};
    u8 mask = source_slots(m, host);
    for (size_t i = 0; i < sources.size(); ++i)
        if (!sources[i]) mask &= u8(~(1 << i));
    if (mask) {
        const size_t end = w.data.size();
        w.u8_('B'), w.u8_(mask);
        for (size_t i = 0; i < sources.size(); ++i)
            if (mask & (1 << i)) w.u32_(sources[i].submission), w.u32_(sources[i].file);
        if (w.data.size() > kMaxRecord) w.data.resize(end);
    }
    return w.data;
}

std::optional<Member> decode_member(ByteSpan data) {
    gt3r::net::Reader r(data);
    if (r.u8_() != kRecordVersion) return std::nullopt;
    Member m;
    for (std::string* s : {&m.account, &m.style, &m.target, &m.course, &m.car}) {
        *s = r.str();
        if (s->size() >= 0x40) return std::nullopt;
    }
    m.paint = r.u8_();
    m.sequence = r.u8_(), m.client_count = r.u8_(), m.time = r.u32_(), m.ready_to_race = r.u8_();
    for (u32& v : m.entry) v = r.u32_();
    m.sync = r.u16_(), m.ended = r.u16_();
    const u8 flags = r.u8_();
    m.closed = flags & 4;
    if (flags & 1) {
        m.round = r.u16_();
        m.rules.laps = std::clamp<int>(r.u8_(), 1, 99), m.rules.tire_wear = r.u8_() != 0;
        m.rules.handicap = gt3r::s8(r.u8_()), m.rules.boost = r.u8_(), m.rules.penalty = r.u8_(), m.rules.heavy = r.u8_(), m.rules.ghost_ping_ms = r.u16_();
        m.limits.max_power = r.u16_();
        const u8 l = r.u8_();
        m.limits.garage_cars = l & 1, m.limits.any_car = l & 2;
    }
    u8 next = 0;
    if (flags & 2) {
        if (!read_choice(r, m.choice.emplace(), &next)) return std::nullopt;
    } else if (r.ok() && r.remaining() > 0) {
        next = r.u8_();
    }
    if (next == 'T' && (flags & 1)) {
        m.limits.tires = u16(r.u16_() & kAllTires);
        next = r.ok() && r.remaining() > 0 ? r.u8_() : 0;
    }
    if (next == 'R' && (flags & 1)) {
        const u8 f = r.u8_();
        m.limits.mods = !(f & 1), m.limits.stock_settings = f & 2;
        m.limits.type = r.u8_(), m.limits.drive = r.u8_(), m.limits.aspiration = r.u8_();
        if (m.limits.type > kTypeRules || m.limits.drive > kDriveRules || m.limits.aspiration > kAspirationRules) return std::nullopt;
        next = r.ok() && r.remaining() > 0 ? r.u8_() : 0;
    }
    if (next == 'C') {
        m.cpu_cars = true;
        next = r.ok() && r.remaining() > 0 ? r.u8_() : 0;
    }
    if (next == 'L') {
        std::string hash = r.str();
        const u32 size = r.u32_();
        if (!size || size > gt3r::net::kMaxPackage || hash.size() != 64 || hash.find_first_not_of("0123456789abcdef") != std::string::npos)
            return std::nullopt;
        if (m.choice) m.choice->livery = std::move(hash), m.choice->livery_size = size;
        next = r.ok() && r.remaining() > 0 ? r.u8_() : 0;
    }
    if (next == 'K') {
        const u32 red = r.u8_(), green = r.u8_(), blue = r.u8_();
        if (m.choice) m.choice->colour = red | green << 8 | blue << 16;
        next = r.ok() && r.remaining() > 0 ? r.u8_() : 0;
    }
    if (next == 'G') {
        m.grid_order = true;
        const u8 by = r.u8_(), n = r.u8_();
        if (n > kMaxLobbyPlayers) return std::nullopt;
        for (u8 i = 0; i < n; ++i) m.grid.order.push_back(r.u8_());
        if (by > 0 && by < kGridOrders && (flags & 1)) m.grid.by = GridOrder(by);
        else m.grid = {}; // (a later version's)
        next = r.remaining() ? r.u8_() : 0;
    }
    if (next == 'B') {
        auto& s = m.sources;
        const std::array sources{&s.course, &s.car, &s.livery, &s.wheels[0], &s.wheels[1]};
        const u8 mask = r.u8_();
        if (!mask || (mask & ~source_slots(m, flags & 1))) return std::nullopt;
        for (size_t i = 0; i < sources.size(); ++i) {
            if (!(mask & (1 << i))) continue;
            *sources[i] = {int(r.u32_()), int(r.u32_())};
            if (!*sources[i]) return std::nullopt;
        }
    }
    if (!r.ok()) return std::nullopt;
    return m;
}

Bytes encode_cpu_car(const CarChoice& c) {
    gt3r::net::Writer w;
    w.u8_(kRecordVersion);
    if (!write_choice(w, c)) return {};
    return w.data;
}

std::optional<CarChoice> decode_cpu_car(ByteSpan data) {
    gt3r::net::Reader r(data);
    CarChoice c;
    // (a car of the disc as sold: no garage car's parts, no mod's)
    if (r.u8_() != kRecordVersion || !read_choice(r, c) || c.garage || !c.package.empty() || !c.donor.empty() || !c.wheel.empty() || !c.wheels.empty())
        return std::nullopt;
    return c;
}

Lobby::Lobby() : Lobby(gt3r::net::online()) {}
Lobby::Lobby(gt3r::net::Session& session) : session_(session) {}

Lobby& lobby() {
    static Lobby l;
    return l;
}

void Lobby::begin(const std::string& account) {
    mine_ = Member{};
    mine_.account = account, mine_.cpu_cars = mine_.grid_order = true;
    members_.clear(), seen_.clear(), problems_.clear(), packages_.clear(), fetched_.clear(), cpu_.clear();
    next_round_ = 0;
    last_result_.clear();
    wanted_.reset(), race_.reset();
    error_.clear();
    closed_ = alone_ = racing_ = false;
    begun_ = true;
    ++version_, ++sessions_;
    publish();
}

void Lobby::end() {
    if (session_.active()) session_.close();
    members_.clear(), seen_.clear(), packages_.clear(), fetched_.clear(), cpu_.clear();
    wanted_.reset(), race_.reset();
    begun_ = closed_ = alone_ = racing_ = false;
    mine_ = Member{};
}

void Lobby::publish() {
    if (!active() || !begun_) return;
    const bool custom = host() && mine_.grid.by != GridOrder::Joined;
    if (custom) update_grid();
    else mine_.grid.order.clear();
    // Keep the host's choices while a legacy guest is here, but advertise the session's order to everyone.
    std::optional<Member> fallback;
    if (custom && !too_old_for_grid().empty()) {
        fallback = mine_;
        fallback->grid.order.clear();
    }
    const Member& advertised = fallback ? *fallback : mine_;
    const Bytes b = encode_member(advertised, session_.is_host());
    if (b.empty() || b.size() > kMaxRecord) return;
    const u8 id = u8(session_.my_id());
    if (const auto it = seen_.find(id); it != seen_.end() && it->second == b) return;
    seen_[id] = b;
    members_[id] = advertised;
    session_.set_car_info(b);
    ++version_;
}

void Lobby::change(const std::function<void(Member&)>& f) {
    f(mine_);
    if (host() && wanted_ && !mine_.course.empty() && mine_.course != *wanted_) wanted_.reset();
    if (mine_.choice && describe_car) describe_car(*mine_.choice);
    if (mine_.choice && describe_wheels) describe_wheels(*mine_.choice);
    if (describe_sources) mine_.sources = describe_sources(mine_);
    publish();
}

// Offer each missing package once. The host's mod car rule covers the wheels too.
void Lobby::fetch_packages() {
    const bool cars = wants_package && on_package && (!ask_downloads || host_member().limits.mods);
    const bool liveries = wants_livery && on_livery;
    for (const auto& [id, m] : members_) {
        if (int(id) == session_.my_id() || !m.choice) continue;
        const gt3r::net::Player* p = session_.player(id);
        const std::string from = m.account.empty() && p ? p->name : m.account;
        const auto limit = session_.package_limit(id);
        if (cars && !m.choice->package.empty() && !packages_.count(m.choice->package) &&
            (m.choice->package_size <= limit || (ask_downloads && m.sources.car)) && wants_package(*m.choice)) {
            Package& k = packages_[m.choice->package];
            k.car = *m.choice, k.player = id, k.from = from, k.source = m.sources.car;
            if (!ask_downloads) request(m.choice->package);
        }
        if (liveries && !m.choice->livery.empty() && !packages_.count(m.choice->livery) &&
            (m.choice->livery_size <= limit || (ask_downloads && ask_liveries && m.sources.livery)) && wants_livery(*m.choice)) {
            Package& k = packages_[m.choice->livery];
            k.car = *m.choice, k.player = id, k.from = from, k.livery = true, k.source = m.sources.livery;
            if (!ask_downloads || !ask_liveries) request(m.choice->livery);
        }
    }
}

void Lobby::request(const std::string& hash) {
    Package& k = packages_[hash];
    k.state = Package::State::Fetching;
    const u32 size = !k.wheel.hash.empty() ? k.wheel.size : k.livery ? k.car.livery_size : k.car.package_size;
    session_.request_package(hash, k.player, size);
    problems_.clear(), ++version_;
}

std::vector<Lobby::Offer> Lobby::offers(bool request_wheels) {
    std::vector<Offer> out;
    for (auto& [hash, k] : packages_)
        if (ask_downloads && k.state == Package::State::Offered) {
            k.state = Package::State::Waiting;
            const auto size = k.livery ? k.car.livery_size : k.car.package_size;
            out.push_back({hash, k.from, k.car, k.livery, {}, k.source, size <= session_.package_limit(k.player)});
        }
    // Only the interactive lobby or a script with explicit consent asks for wheels.
    if ((ask_downloads || request_wheels) && host_member().limits.mods && wants_wheel && on_wheel) {
        for (const auto& [id, m] : members_) {
            if (int(id) == session_.my_id() || !m.choice) continue;
            const u32 limit = session_.package_limit(id);
            const auto* p = session_.player(id);
            const std::string from = m.account.empty() && p ? p->name : m.account;
            // Two rims from one archive share a single download and decision.
            const size_t first = out.size();
            for (size_t i = 0; i < m.choice->wheels.size(); ++i) {
                const auto& w = m.choice->wheels[i];
                const auto source = m.sources.wheels[i];
                const bool peer = w.size <= limit;
                if ((!peer && !(ask_downloads && source)) || packages_.count(w.hash) || !wants_wheel(w.label)) continue;
                Package& k = packages_[w.hash];
                k.player = id, k.from = from, k.wheel = w, k.source = source, k.state = Package::State::Waiting;
                if (out.size() == first || out.back().source != source || out.back().peer != peer)
                    out.push_back({{}, from, *m.choice, false, {}, source, peer});
                out.back().wheels.push_back(w);
            }
        }
    }
    return out;
}
void Lobby::accept(const std::string& hash) {
    if (const auto it = packages_.find(hash); it != packages_.end() && it->second.state != Package::State::Fetching && it->second.state != Package::State::Installed) request(hash);
}
void Lobby::decline(const std::string& hash) {
    if (const auto it = packages_.find(hash); it != packages_.end()) it->second.state = Package::State::Declined, problems_.clear(), ++version_;
}

std::vector<Lobby::Fetching> Lobby::fetching() const {
    std::vector<Fetching> out;
    for (const auto& [hash, k] : packages_) {
        if (k.state != Package::State::Fetching) continue;
        Fetching f{hash, k.from, k.label()};
        f.livery = k.livery;
        if (const gt3r::net::Session::Download* d = session_.download(hash)) f.received = d->received, f.total = d->total;
        out.push_back(std::move(f));
    }
    return out;
}

// A package arrived (or did not: `failed`): checked and installed.
void Lobby::package_done(const std::string& hash, const std::string& failed) {
    const auto it = packages_.find(hash);
    if (it == packages_.end() || it->second.state != Package::State::Fetching) return;
    std::string why = failed;
    if (why.empty()) {
        const auto blob = session_.take_package(hash);
        if (!blob) return;
        const Package& k = it->second;
        if (!k.wheel.hash.empty()) {
            why = on_wheel ? on_wheel(k.wheel, *blob, k.from) : "wheel downloads unavailable";
        } else {
            const auto& take = k.livery ? on_livery : on_package;
            why = take ? take(hash, *blob, k.car, k.from) : "downloads unavailable";
        }
        if (why.empty() && remember_source) {
            const bool wheel = !k.wheel.hash.empty();
            remember_source(wheel ? PackageKind::Wheels : k.livery ? PackageKind::Livery : PackageKind::Car,
                            hash, wheel ? k.wheel.label : k.car.label, k.source);
        }
    }
    Package& k = packages_[hash];
    k.state = why.empty() ? Package::State::Installed : Package::State::Failed, k.why = why;
    fetched_.push_back({k.label(), k.from, why, k.livery, !k.wheel.hash.empty()});
    problems_.clear();
    ++version_;
}

bool Lobby::stand_in(u8 owner, const CarChoice& c) const {
    return (ask_downloads || c.package_size > session_.package_limit(owner)) && !c.donor.empty() && wants_package && wants_package(c);
}

void Lobby::set_cpu(std::vector<CpuCar> cars, int place) {
    if (!host()) return;
    if (cars.size() > size_t(kMaxCpuCars)) cars.resize(size_t(kMaxCpuCars));
    gt3r::net::Settings s = session_.settings();
    s.cpu.clear();
    for (size_t k = 0; k < cars.size(); ++k) {
        s.cpu.push_back({cars[k].choice.paint, cars[k].skill, cars[k].driver});
        const Bytes block = encode_cpu_car(cars[k].choice);
        const Bytes* now = session_.car_info(u8(gt3r::net::kCpuId + k));
        if (!now || *now != block) session_.set_cpu_car_info(int(k), block);
    }
    s.cpu_place = u8(std::clamp(place, 0, int(cars.size())));
    const bool same = s.cpu == session_.settings().cpu && s.cpu_place == session_.settings().cpu_place;
    for (size_t k = 0; k < cpu_.size(); ++k)
        if (k >= cars.size() || cars[k].choice.label != cpu_[k].choice.label)
            std::erase(last_result_, u8(gt3r::net::kCpuId + k));
    cpu_ = std::move(cars);
    if (!same) session_.set_settings(s);
    if (mine_.grid.by != GridOrder::Joined) publish();
    ++version_;
}

int Lobby::cpu_place() const { return std::min<int>(session_.settings().cpu_place, int(cpu_.size())); }

void Lobby::read_cpu() {
    if (host()) return;
    const std::vector<gt3r::net::Settings::CpuCar>& cpu = session_.settings().cpu;
    cpu_.assign(std::min(cpu.size(), size_t(kMaxCpuCars)), {});
    for (size_t k = 0; k < cpu_.size(); ++k) {
        const Bytes* info = session_.car_info(u8(gt3r::net::kCpuId + k));
        std::optional<CarChoice> c = info ? decode_cpu_car(*info) : std::nullopt;
        cpu_[k].known = c.has_value();
        if (c) cpu_[k].choice = std::move(*c);
        cpu_[k].skill = cpu[k].skill, cpu_[k].driver = cpu[k].driver;
    }
}

std::string Lobby::cpu_problem(int k) {
    if (k < 0 || size_t(k) >= cpu_.size()) return {};
    const CpuCar& c = cpu_[size_t(k)];
    if (!c.known) return "its car has not arrived";
    if (!check_car) return {};
    LobbyLimits rules = limits();
    rules.any_car = true; // (each player's favorites are the players')
    gt3r::net::Writer w;
    w.u8_(0xFF); // (apart from a player's of the same car)
    write_choice(w, c.choice);
    if (!(problems_for_ == limits())) problems_.clear(), problems_for_ = limits();
    const auto it = problems_.find(w.data);
    return it != problems_.end() ? it->second : problems_[w.data] = check_car(c.choice, rules);
}

std::string Lobby::too_old_for_cpu() const {
    if (cpu_.empty()) return {};
    for (int i = 0; i < count(); ++i)
        if (heard(i) && !member(i).cpu_cars) return name(i);
    return {};
}

void Lobby::poll() {
    if (!begun_ || racing_) return;
    if (session_.active()) session_.poll();
    while (const std::optional<gt3r::net::Event> e = session_.next_event()) on_event(*e);
    if (!session_.active()) {
        if (!closed_) closed_ = true;
        return;
    }
    refresh();
    publish(); // include arrivals and departures in the host's preview before Load
    read_cpu();
    // A guest enters the barrier as it joins, before the host's record (its round) has come: joining a session past its
    // first race, it takes the host's round once that record is here, or the host would wait for it forever.
    if (!host() && heard(0) && mine_.sync > 0 && mine_.sync < round()) change([r = round()](Member& m) { m.sync = r; });
    fetch_packages();
    if (!host()) return;
    // The host: no more players than the pages hold, none while the menus of this round are over.
    while (count() > kMaxLobbyPlayers) {
        const u8 id = session_.players().back().id;
        session_.kick(id, "the session is full");
        if (session_.players().size() && session_.players().back().id == id) break; // (goes with its connection)
    }
    if (count() >= 2) alone_ = false;
    else if (mine_.sequence >= 3 && session_.in_lobby() && mine_.sync >= 1) alone_ = true;
    // The session owns a queued start. Changing course or admitting a new guest can
    // cancel it, leaving the host free to request a fresh start on the new course.
    if (wanted_ && !session_.relay_wait().waiting && session_.in_lobby() && waiting_for().empty()) {
        gt3r::net::Settings s = session_.settings();
        s.course = *wanted_, s.laps = mine_.rules.laps, s.tire_wear = mine_.rules.tire_wear, s.ghost_ping_ms = u16(mine_.rules.ghost_ping_ms);
        session_.set_settings(s);
        session_.load();
        wanted_.reset();
    }
}

void Lobby::refresh() {
    for (const gt3r::net::Player& p : session_.players()) {
        if (int(p.id) == session_.my_id()) continue;
        const Bytes* info = session_.car_info(p.id);
        if (!info || seen_[p.id] == *info) continue;
        seen_[p.id] = *info;
        if (std::optional<Member> m = decode_member(*info)) members_[p.id] = std::move(*m);
        else members_.erase(p.id);
        ++version_;
    }
}

void Lobby::on_event(const gt3r::net::Event& e) {
    using K = gt3r::net::Event::Kind;
    switch (e.kind) {
    case K::Joined:
        ++version_;
        publish();
        break;
    case K::Rejected:
    case K::Disconnected:
        error_ = refusal_text(e.text.empty() ? std::string("The connection was lost.") : e.text, session_.update_required().has_value());
        closed_ = true;
        break;
    case K::Roster: {
        // Player ids can be reused. A later arrival must not inherit a departed driver's result.
        std::erase_if(last_result_, [&](u8 id) { return !gt3r::net::is_cpu_id(id) && !session_.player(id); });
        // Players gone: their records too.
        for (auto it = members_.begin(); it != members_.end();) {
            if (session_.player(it->first)) ++it;
            else seen_.erase(it->first), it = members_.erase(it);
        }
        ++version_;
        break;
    }
    case K::Queue: // the relay has no free links: still in the lobby
        error_ = refusal_text(e.text, session_.update_required().has_value());
        break;
    case K::Load: {
        refresh();
        OnlineRace race;
        race.course = e.course;
        race.rules = host_member().rules;
        race.round = round();
        race.host = session_.is_host();
        read_cpu();
        if (e.laps > 0) race.rules.laps = e.laps;
        const GridRule& grid = host_member().grid;
        for (u8 id : ordered_grid(e.grid, grid.order)) {
            if (gt3r::net::is_cpu_id(id)) {
                const size_t k = size_t(id - gt3r::net::kCpuId);
                if (k >= cpu_.size() || !cpu_[k].known) {
                    LOG_WARN("Online: CPU car %zu has no car", k + 1);
                    continue;
                }
                const CarChoice& c = cpu_[k].choice;
                RaceCar car;
                car.id = id, car.cpu = true, car.cpu_driver = cpu_[k].driver, car.wheel_aid = true; // (a computer's entry has the aid)
                car.player = car_name ? car_name(c.label) : c.label;
                car.label = c.label, car.paint = paint_here(c), car.digest = c.digest;
                if (build_car) car.equipment = build_car(c, race.course);
                race.cars.push_back(std::move(car));
                continue;
            }
            const auto it = members_.find(id);
            if (it == members_.end() || !it->second.choice) {
                LOG_WARN("Online: player %u has no car", unsigned(id));
                continue;
            }
            CarChoice c = *it->second.choice;
            RaceCar car;
            if (int(id) != session_.my_id() && stand_in(id, c)) { // (its donor as sold, on its own tires)
                car.stand_in = true;
                c.label = c.donor, c.garage = c.lobby_setup = false, c.tire = -1, c.package.clear(), c.livery.clear(), c.colour.reset();
            }
            car.id = id;
            for (int i = 0; i < count(); ++i)
                if (id_of(i) == id) car.player = name(i);
            car.label = c.label, car.paint = paint_here(c);
            if (c.garage) car.condition = c.condition, car.equipment = c.equipment;
            if (build_car) car.equipment = build_car(c, race.course);
            car.automatic = c.automatic, car.asm_on = c.asm_on, car.tcs_on = c.tcs_on, car.wheel_aid = c.wheel_aid, car.driver = c.driver;
            car.digest = c.digest;
            if (int(id) == session_.my_id()) race.ours = int(race.cars.size());
            race.cars.push_back(std::move(car));
        }
        race_ = std::move(race);
        break;
    }
    case K::PackageDone: package_done(e.text, {}); break;
    case K::PackageFailed:
        package_done(e.text, e.course.empty() ? "download failed" : "download failed (" + e.course + ")");
        break;
    case K::Lobby: // (the host went back before our race began)
        race_.reset();
        break;
    default: break;
    }
    if (observe) observe(e);
}

std::string Lobby::take_error() { return std::exchange(error_, {}); }

int Lobby::my_index() const {
    const auto& p = session_.players();
    for (size_t i = 0; i < p.size(); ++i)
        if (int(p[i].id) == session_.my_id()) return int(i);
    return 0;
}

u8 Lobby::id_of(int index) const {
    const auto& p = session_.players();
    return index >= 0 && size_t(index) < p.size() ? p[size_t(index)].id : u8(0xFF);
}

const Member& Lobby::member(int index) const {
    const auto it = members_.find(id_of(index));
    return it == members_.end() ? kNobody : it->second;
}

std::string Lobby::name(int index) const {
    auto own = [this](int i) {
        const Member& m = member(i);
        if (!m.account.empty()) return m.account;
        const gt3r::net::Player* p = session_.player(id_of(i));
        return p ? p->name : std::string();
    };
    // (two players of one name: the second "Player1 (2)")
    const std::string name = own(index);
    int same = 1;
    for (int i = 0; i < index; ++i) same += own(i) == name;
    return same > 1 ? name + " (" + std::to_string(same) + ")" : name;
}

bool Lobby::changed() { return std::exchange(version_seen_, version_) != version_; }

u32 Lobby::game_time() const { return active() ? u32(std::llround(std::fmod(session_.now() + session_.clock_offset_ms(), 4294967296.0))) : 0; }

bool Lobby::all_connected() const {
    u32 time = 0;
    int wanted = 0;
    for (int i = 0; i < count(); ++i) {
        const u8 id = id_of(i);
        if (!members_.count(id)) return false; // (0x1F74B4: a record not there yet)
        time = std::max(time, member(i).time), wanted = std::max(wanted, member(i).client_count);
    }
    return wanted > 0 && wanted <= count() && s32(game_time() - time) > 0;
}

int Lobby::style_count(const std::string& style) const {
    int n = 0;
    for (int i = 0; i < count(); ++i) n += member(i).style == style;
    return n;
}

bool Lobby::menus_ended() const {
    for (int i = 0; i < count(); ++i)
        if (member(i).ended && member(i).ended == round()) return true;
    return false;
}

void Lobby::enter_sync() {
    wanted_.reset();
    const u16 entered = std::max(round(), next_round_);
    change([entered](Member& m) {
        m.sync = entered;
        m.sequence = std::min(m.sequence, 2);
        m.ready_to_race = 0;
        m.choice.reset();
    });
}

bool Lobby::synced() const {
    if (!active()) return true; // (0x1F75D4: an error answers yes)
    for (int i = 0; i < count(); ++i) {
        // (a player who is still on the way in, its record not here or its menus not begun, holds nobody)
        if (member(i).sync < mine_.sync && member(i).sync > 0) return false;
    }
    return true;
}

bool Lobby::heard(int index) const { return members_.count(id_of(index)) != 0; }

std::string Lobby::car_problem(int index) {
    const Member& m = member(index);
    if (!m.choice || !check_car) return {};
    const LobbyLimits rules = limits();
    if (!(problems_for_ == rules)) problems_.clear(), problems_for_ = rules;
    if (!rules.mods && !m.choice->package.empty()) return "mod cars are not allowed"; // (and its files are not fetched)
    if (index != my_index() && stand_in(id_of(index), *m.choice)) return {}; // (its owner's machine holds it to the rules)
    if (const auto p = packages_.find(m.choice->package); !m.choice->package.empty() && p != packages_.end()) {
        if (!p->second.why.empty()) return p->second.why;
        if (const gt3r::net::Session::Download* d = session_.download(p->first); d && !d->done) {
            if (!d->received) return "waiting for the car mod";
            return "downloading the car mod (" + std::to_string(100ull * d->received / d->total) + "%)";
        }
    }
    gt3r::net::Writer w;
    write_choice(w, *m.choice);
    const auto it = problems_.find(w.data);
    if (it != problems_.end()) return it->second;
    if (problems_.size() > 64) problems_.clear();
    return problems_[w.data] = check_car(*m.choice, rules);
}

std::string Lobby::waiting_for() {
    if (!active()) return "the connection";
    if (count() < 2) return "another player";
    if (const auto why = session_.course_problem(); !why.empty()) return why;
    if (wanted_ && session_.settings().course_mod && *wanted_ != session_.course()) return "the selected course";
    for (int i = 0; i < count(); ++i) {
        const Member& m = member(i);
        if (m.sequence < 8 || !m.choice || m.sync != round()) return name(i);
        if (const std::string why = car_problem(i); !why.empty()) return name(i) + ": " + why;
    }
    if (const std::string old = too_old_for_cpu(); !old.empty()) return old + ", whose game is too old for CPU cars";
    for (int k = 0; k < int(cpu_.size()); ++k)
        if (const std::string why = cpu_problem(k); !why.empty()) return "CPU car " + std::to_string(k + 1) + ": " + why;
    return {};
}

std::string Lobby::too_old_for_grid() const {
    for (int i = 0; i < count(); ++i)
        if (i != my_index() && heard(i) && !member(i).grid_order) return name(i);
    return {};
}

std::vector<u8> Lobby::default_grid() const {
    // Mirror Session::load: the CPU page decides where the group of human drivers starts.
    std::vector<u8> ids;
    for (int i = 0; i < cpu_place(); ++i) ids.push_back(u8(gt3r::net::kCpuId + i));
    for (int i = 0; i < count(); ++i) ids.push_back(id_of(i));
    for (size_t i = size_t(cpu_place()); i < cpu_.size(); ++i) ids.push_back(u8(gt3r::net::kCpuId + i));
    return ids;
}

void Lobby::update_grid() {
    const auto ids = default_grid();
    auto& grid = mine_.grid;
    if (grid.by == GridOrder::Results || grid.by == GridOrder::Reversed) {
        auto order = last_result_;
        if (grid.by == GridOrder::Reversed) std::reverse(order.begin(), order.end());
        grid.order = ordered_grid(ids, order);
    } else if (grid.by == GridOrder::Random) {
        // Draw once per round or roster change. Readiness and preview updates must never reshuffle.
        if (!std::is_permutation(ids.begin(), ids.end(), grid.order.begin(), grid.order.end())) {
            grid.order = ids;
            std::shuffle(grid.order.begin(), grid.order.end(), std::mt19937{std::random_device{}()});
        }
    } else {
        grid.order = ordered_grid(ids, grid.order);
    }
}

std::vector<u8> Lobby::grid_for_race() const {
    return ordered_grid(default_grid(), host_member().grid.order);
}

std::optional<OnlineRace> Lobby::take_race() {
    if (!race_) return std::nullopt;
    racing_ = true;
    next_round_ = u16(round() + 1);
    return std::exchange(race_, std::nullopt);
}

void Lobby::end_race() {
    racing_ = false;
    wanted_.reset(), race_.reset();
    if (!session_.active()) {
        closed_ = true;
        return;
    }
    // (a package that came while we raced)
    std::vector<std::string> came;
    for (const auto& [hash, k] : packages_)
        if (const gt3r::net::Session::Download* d = session_.download(hash); k.state == Package::State::Fetching && d && d->done) came.push_back(hash);
    for (const std::string& hash : came) package_done(hash, {});
    if (host()) {
        if (!session_.in_lobby()) session_.lobby();
        change([](Member& m) {
            if (++m.round == 0) m.round = 1;
            if (m.grid.by == GridOrder::Random) m.grid.order.clear();
        });
    }
}

} // namespace gt4r::net
