// The online lobby (docs/specs/net.md "Lobby") on this machine alone: the records, the program's conditions, the cars'
// descriptors, the relay path through a server of the test's own, finding a lobby on the loopback.

#include "test_framework.h"

#include "gt4r/formats/db/mod_cars.h"
#include "gt4r/menu/game.h"
#include "gt4r/net/car_choice.h"
#include "gt4r/net/cpu_skill.h"
#include "gt4r/net/discovery.h"
#include "gt4r/net/gamebanana_package.h"
#include "gt4r/net/identity.h"
#include "gt4r/net/lobby.h"
#include "gt4r/sim/ai/grid.h"
#include "gt4r/sim/ai/run.h"
#include "gt4r/sim/car_spec.h"
#include "gt4r/sim/program.h"
#include "gt4r/sim/race_tires.h"

#include "base/sha256.h"
#include "net/relay_server.h"
#include "net_ports.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <functional>
#include <memory>
#include <thread>
#include <vector>

using namespace gt4r;
using gt3r::net::Session;

namespace {

void nap() { std::this_thread::sleep_for(std::chrono::milliseconds(2)); }

// One machine.
struct Machine {
    Session session;
    net::Lobby lobby{session};
    explicit Machine(const char* disc = "gt4") { session.set_disc({disc, "another game"}); }
};

bool pump(std::vector<Machine*> all, const std::function<bool()>& done, int ms = 8000) {
    for (int t = 0; t < ms; t += 2) {
        for (Machine* m : all) m->lobby.poll();
        if (done()) return true;
        nap();
    }
    return false;
}

struct Pair {
    Machine a, b;
    bool ok = false;
    Pair() {
        Session::set_advertise_lan(false);
        std::string error;
        ok = test::on_free_port([&](u16 port) { return a.session.host(port, "One", "", 0, &error); });
        a.lobby.begin("One");
        ok = ok && b.session.join("127.0.0.1:" + std::to_string(a.session.port()), "Two", "", 0, &error);
        b.lobby.begin("Two");
        ok = ok && pump({&a, &b}, [this] { return b.lobby.active() && a.lobby.count() == 2 && b.lobby.count() == 2 && a.lobby.heard(1) && b.lobby.heard(0); });
        if (!error.empty()) std::printf("  %s\n", error.c_str());
    }
    // Pumped until each lobby has taken the race it was given.
    bool races(std::optional<net::OnlineRace>& ra, std::optional<net::OnlineRace>& rb) {
        return pump({&a, &b}, [&] {
            if (!ra) ra = a.lobby.take_race();
            if (!rb) rb = b.lobby.take_race();
            return ra && rb;
        });
    }
};

net::CarChoice some_choice(const char* label = "nsx_r_02") {
    net::CarChoice c;
    c.label = label, c.paint = 2, c.tire = 4, c.automatic = false, c.asm_on = false, c.driver = 1, c.digest = 0x1122334455667788ull;
    return c;
}

} // namespace

TEST(net_lobby_records) {
    net::Member m;
    m.account = "Player1", m.course = "r_tsukuba", m.car = "nsx_r_02", m.paint = 3, m.sequence = 7, m.client_count = 4, m.time = 0x89ABCDEF, m.sync = 3, m.ended = 2;
    m.entry = {1, 0, 1, 1, 0, 4, 2, 1};
    m.round = 9, m.closed = true, m.rules = {5, true, -3, 2, 1, 1, 200}, m.limits = {250, false, true};
    m.choice = some_choice();
    const Bytes host = net::encode_member(m, true), guest = net::encode_member(m, false);
    const std::optional<net::Member> back = net::decode_member(host);
    CHECK(back && *back == m && *back->choice == *m.choice && back->rules.handicap == -3 && back->rules.ghost_ping_ms == 200 && back->limits == m.limits);
    CHECK(net::decode_member(guest) && net::decode_member(guest)->round == 1 && net::decode_member(guest)->choice);
    // A garage car: its parts, settings and condition; still within the session's block.
    m.choice->garage = true;
    for (size_t i = 0; i < m.choice->equipment.bytes.size(); ++i) m.choice->equipment.bytes[i] = u8(i * 7);
    m.choice->condition[5] = 9;
    const Bytes big = net::encode_member(m, true);
    CHECK(big.size() <= 1024 && net::decode_member(big) && *net::decode_member(big)->choice == *m.choice);
    // Cut short or of another version: nothing.
    for (size_t n = 0; n < big.size(); n += 13) CHECK(!net::decode_member(ByteSpan(big.data(), n)));
    Bytes other = host;
    other[0] = 99;
    CHECK(!net::decode_member(other));
}

// The host's tire rule travels after the rest of its record; a guest's record and an all-tires rule carry none, and a
// reader that stops after the car (an older copy) still reads the record.
TEST(net_lobby_records_tire_rule) {
    net::Member m;
    m.account = "Host", m.limits.tires = u16((1u << 3) | (1u << 7));
    for (const bool with_car : {false, true}) {
        for (const bool with_package : {false, true}) {
            if (!with_car && with_package) continue;
            if (with_car) {
                m.choice = some_choice();
                if (with_package) m.choice->package = std::string(64, 'a'), m.choice->package_size = 1234, m.choice->donor = "nsx_r_02";
            } else {
                m.choice.reset();
            }
            const Bytes b = net::encode_member(m, true);
            const std::optional<net::Member> back = net::decode_member(b);
            CHECK(back && back->limits.tires == m.limits.tires && *back == m);
            // The same record with all tires allowed: no section, and nothing else differs.
            net::Member all = m;
            all.limits.tires = net::kAllTires;
            const Bytes plain = net::encode_member(all, true);
            CHECK(plain.size() + 3 == b.size() && std::equal(plain.begin(), plain.end(), b.begin()));
            CHECK(net::decode_member(plain) && net::decode_member(plain)->limits.tires == net::kAllTires);
            // A guest's record has no rules.
            CHECK(net::decode_member(net::encode_member(m, false))->limits.tires == net::kAllTires);
            // What a reader that knows no tire rule reads of it: the car up to its package, then nothing.
            if (with_car) {
                gt3r::net::Writer w;
                net::write_choice(w, *m.choice);
                gt3r::net::Reader r(ByteSpan(b.data() + (plain.size() - w.data.size()), w.data.size() + 3));
                net::CarChoice got;
                CHECK(net::read_choice(r, got) && got == *m.choice);
            }
        }
    }
    // Bits past the kinds are dropped.
    Bytes b = net::encode_member(m, true);
    b[b.size() - 1] |= 0xE0;
    CHECK(net::decode_member(b) && net::decode_member(b)->limits.tires == m.limits.tires);
}

// The host's other rules (mod cars, car settings, type, drivetrain, aspiration) travel after the tire rule, alone or with it, and
// a lobby without them sends nothing more; a disc car set up in the lobby travels as a garage car with a mark of its own.
TEST(net_lobby_records_car_rules) {
    net::Member m;
    m.account = "Host", m.choice = some_choice();
    const size_t plain = net::encode_member(m, true).size();
    m.limits.mods = false, m.limits.stock_settings = true, m.limits.type = 2, m.limits.drive = 3, m.limits.aspiration = 1;
    for (const u16 tires : {net::kAllTires, u16(1u << 4)}) {
        m.limits.tires = tires;
        const Bytes b = net::encode_member(m, true);
        CHECK(b.size() == plain + 5 + (tires == net::kAllTires ? 0 : 3));
        const std::optional<net::Member> back = net::decode_member(b);
        CHECK(back && back->limits == m.limits && *back == m);
        CHECK(net::decode_member(net::encode_member(m, false))->limits == net::LobbyLimits{});
    }
    net::Member bad = m;
    bad.limits.drive = net::kDriveRules + 1;
    CHECK(!net::decode_member(net::encode_member(bad, true)));
    m.choice->garage = m.choice->lobby_setup = true, m.choice->condition = net::new_condition();
    const std::optional<net::Member> back = net::decode_member(net::encode_member(m, true));
    CHECK(back && back->choice->lobby_setup && !back->choice->from_garage() && *back->choice == *m.choice);
    CHECK(net::limits_summary({}) == "any car" && net::limits_summary(m.limits) == "race, 4WD, naturally aspirated, stock settings, no mod cars");
}

// An advertised mod can disappear before the guest requests it. Show the reason once, without treating an
// unknown transfer size as zero bytes or trying to install a missing package.
TEST(net_lobby_missing_car_mod) {
    Pair p;
    CHECK(p.ok);
    if (!p.ok) return;
    net::Lobby& guest = p.b.lobby;
    guest.wants_package = [](const net::CarChoice&) { return true; };
    guest.remember_source = [](auto, const auto&, const auto&, auto) { CHECK(false); };
    guest.check_car = [](const net::CarChoice&, const net::LobbyLimits&) { return std::string(); };
    bool installed = false;
    guest.on_package = [&](const std::string&, const Bytes&, const net::CarChoice&, const std::string&) {
        installed = true;
        return std::string();
    };
    const Bytes blob(512, 0x5a);
    p.a.lobby.change([&](net::Member& m) {
        m.choice = some_choice("custom_car");
        m.choice->donor = "nsx_r_02", m.choice->package = gt3r::sha256_hex(blob), m.choice->package_size = u32(blob.size());
        m.sources.car = {42, 98};
    });
    CHECK(pump({&p.a, &p.b}, [&] { return !guest.fetching().empty(); }));
    CHECK(guest.car_problem(0) == "waiting for the car mod");
    std::vector<net::Lobby::Fetched> results;
    CHECK(pump({&p.a, &p.b}, [&] {
        results = guest.take_fetched();
        return !results.empty();
    }));
    CHECK(results.size() == 1 && results[0].label == "custom_car" && results[0].why == "download failed (not available)");
    CHECK(!installed && guest.fetching().empty() && guest.car_problem(0) == "download failed (not available)");
}

// A fitted rim shares the garage record with the car, its livery and the host's rules.
TEST(net_lobby_wheel_offer) {
    net::Member m;
    m.account = "One", m.course = std::string(44, 'a'), m.car = "net_coupe", m.choice = some_choice("net_coupe");
    auto& c = *m.choice;
    c.garage = true, c.package = std::string(64, 'a'), c.package_size = 7000, c.donor = "nsx_r_02";
    c.wheel = std::string(32, 'r'), c.wheels = {{c.wheel, std::string(64, 'b'), 3000}};
    c.equipment.set_part(sim::Equipment::Wheel, db::part_id(u32(db::PartTable::Wheel), db::mod_row_id(c.wheel, "WHEEL", 0)));
    c.livery = std::string(64, 'c'), c.livery_size = 6000, c.colour = 0xAABBCC;
    m.limits.tires = 3, m.limits.stock_settings = true;
    m.grid_order = true, m.grid = {net::GridOrder::Manual, {0, 1, 2, 3, 4, 5}};
    Bytes data = net::encode_member(m, true);
    const auto back = net::decode_member(data);
    CHECK(data.size() <= 1024 && back && *back == m);
    data[0] = 1;
    CHECK(!net::decode_member(data));
    const auto invalid = [&](auto change) {
        net::Member bad = m;
        change(*bad.choice);
        CHECK(!net::decode_member(net::encode_member(bad, false)));
    };
    invalid([](net::CarChoice& v) { v.wheel = "another_rim"; }); // the row must be this rim's
    invalid([](net::CarChoice& v) { v.garage = false, v.wheel = "../rim"; });
    invalid([](net::CarChoice& v) { v.wheels[0].hash[0] = 'G'; });
    invalid([](net::CarChoice& v) { v.wheels[0].size = 0; });
    invalid([](net::CarChoice& v) { v.wheels[0].size = gt3r::net::kMaxPackage + 1; });
    invalid([](net::CarChoice& v) { v.package_size = gt3r::net::kMaxPackage + 1; });
    invalid([](net::CarChoice& v) { v.livery_size = gt3r::net::kMaxPackage + 1; });
    c.package_size = c.wheels[0].size = c.livery_size = gt3r::net::kMaxPackage;
    const auto large = net::decode_member(net::encode_member(m, true));
    CHECK(large && *large == m);
    c.wheels.clear(); // label alone for an unshareable rim
    const auto label = net::decode_member(net::encode_member(m, false));
    CHECK(label && label->choice == m.choice);
}

TEST(net_lobby_wheel_offers) {
    Pair p;
    CHECK(p.ok);
    if (!p.ok) return;
    auto& a = p.a.lobby;
    auto& b = p.b.lobby;
    const Bytes front(1700, 1), rear(2300, 2);
    const gt3r::game::WheelOffer f{"front", gt3r::sha256_hex(front), u32(front.size())};
    const gt3r::game::WheelOffer r{"rear", gt3r::sha256_hex(rear), u32(rear.size())};
    a.session().offer_package(f.hash, front);
    a.session().offer_package(r.hash, rear);
    a.describe_wheels = [&](net::CarChoice& c) {
        c.wheels = c.label == "coupe" ? gt3r::game::WheelOffers{f, r} : gt3r::game::WheelOffers{};
    };
    b.ask_downloads = true;
    b.wants_wheel = [](const std::string&) { return true; };
    int installed = 0;
    const gt3r::gb::Source source{42, 99};
    std::map<std::string, gt3r::gb::Source> remembered;
    b.remember_source = [&](auto kind, const auto& hash, const auto& label, auto origin) {
        CHECK(kind == net::PackageKind::Wheels && installed > 0);
        CHECK((hash == f.hash && label == f.label) || (hash == r.hash && label == r.label));
        remembered[hash] = origin;
    };
    b.on_wheel = [&](const gt3r::game::WheelOffer& w, const Bytes& blob, const std::string& from) {
        CHECK(from == "One" && ((w == f && blob == front) || (w == r && blob == rear)));
        ++installed;
        return std::string();
    };
    a.change([](net::Member& m) { m.choice = some_choice("coupe"), m.limits.mods = false; });
    CHECK(pump({&p.a, &p.b}, [&] { return b.host_member().choice && !b.host_member().limits.mods; }));
    CHECK(b.offers().empty());
    a.change([&](net::Member& m) { m.limits.mods = true; m.sources.wheels.fill(source); });
    CHECK(pump({&p.a, &p.b}, [&] { return b.host_member().limits.mods; }));
    const auto offers = b.offers();
    CHECK(offers.size() == 1 && offers.front().wheels == (std::vector{f, r}));
    CHECK(b.offers().empty() && b.fetching().empty() && installed == 0);
    if (offers.empty()) return;
    for (const auto& w : offers.front().wheels) b.accept(w.hash);
    CHECK(pump({&p.a, &p.b}, [&] { return installed == 2; }));
    CHECK(remembered.size() == 2 && remembered[f.hash] == source && remembered[r.hash] == source);
    const auto done = b.take_fetched();
    CHECK(done.size() == 2 && done[0].wheel && done[1].wheel && done[0].why.empty() && done[1].why.empty());
    a.change([](net::Member& m) { m.choice = some_choice(); });
    CHECK(pump({&p.a, &p.b}, [&] {
        return b.host_member().choice && b.host_member().choice->wheels.empty();
    }));
}

TEST(net_lobby_wheel_skip) {
    Pair p;
    CHECK(p.ok);
    if (!p.ok) return;
    auto& a = p.a.lobby;
    auto& b = p.b.lobby;
    a.describe_wheels = [](net::CarChoice& c) {
        c.wheels = {{"front", std::string(64, 'a'), 300}, {"rear", std::string(64, 'b'), 700}};
    };
    b.wants_wheel = [](const std::string& label) { return label != "front"; };
    b.on_wheel = [](const gt3r::game::WheelOffer&, const Bytes&, const std::string&) { return std::string(); };
    a.change([](net::Member& m) { m.choice = some_choice(); });
    CHECK(pump({&p.a, &p.b}, [&] { return b.member(0).choice && !b.member(0).choice->wheels.empty(); }));
    CHECK(b.offers().empty() && b.fetching().empty());
    b.ask_downloads = true;
    const auto offers = b.offers();
    CHECK(offers.size() == 1 && offers[0].wheels.size() == 1 && offers[0].wheels[0].label == "rear");
    for (const auto& o : offers)
        for (const auto& w : o.wheels) b.decline(w.hash);
    CHECK(b.offers().empty() && b.fetching().empty());
}

// A car's livery travels at the end of its record (a reader that knows none stops before it), and another machine fetches its
// package once the player says yes; the race then shows the car in the livery as installed there, else in its paint.
TEST(net_lobby_liveries) {
    net::Member m;
    m.account = "Host", m.cpu_cars = true, m.choice = some_choice();
    const Bytes plain = net::encode_member(m, true);
    m.choice->livery = std::string(64, 'c'), m.choice->livery_size = 4321;
    const Bytes worn = net::encode_member(m, true);
    CHECK(worn.size() == plain.size() + 1 + 1 + 64 + 4 && std::equal(plain.begin(), plain.end(), worn.begin()));
    const std::optional<net::Member> back = net::decode_member(worn);
    CHECK(back && *back == m && back->choice->livery == m.choice->livery && back->choice->livery_size == 4321 && back->cpu_cars);
    for (size_t n = plain.size() + 1; n < worn.size(); n += 7) CHECK(!net::decode_member(ByteSpan(worn.data(), n)));
    net::Member bad = m;
    bad.choice->livery = std::string(64, 'G');
    CHECK(!net::decode_member(net::encode_member(bad, false)));
    // A colour of a mod's: after the livery, u8 'K' and its bytes R, G, B; alone too.
    m.choice->colour = 0x30C010u;
    const Bytes coloured = net::encode_member(m, true);
    CHECK(coloured.size() == worn.size() + 4 && std::equal(worn.begin(), worn.end(), coloured.begin()));
    const std::optional<net::Member> with = net::decode_member(coloured);
    CHECK(with && *with == m && with->choice->colour == 0x30C010u && with->choice->livery == m.choice->livery);
    CHECK(!net::decode_member(ByteSpan(coloured.data(), coloured.size() - 1)));
    m.choice->livery.clear(), m.choice->livery_size = 0;
    const std::optional<net::Member> alone = net::decode_member(net::encode_member(m, true));
    CHECK(alone && alone->choice->colour == 0x30C010u && alone->choice->livery.empty());

    Pair p;
    CHECK(p.ok);
    if (!p.ok) return;
    net::Lobby &a = p.a.lobby, &b = p.b.lobby;
    a.check_car = b.check_car = [](const net::CarChoice&, const net::LobbyLimits&) { return std::string(); };
    a.build_car = b.build_car = [](const net::CarChoice&, const std::string&) { return std::optional<sim::Equipment>(sim::Equipment{}); };
    const Bytes blob(3000, 0x5A);
    const std::string hash = gt3r::sha256_hex(blob);
    p.a.session.offer_package(hash, blob);
    bool installed = false;
    Bytes got;
    b.ask_downloads = true, b.ask_liveries = true;
    const gt3r::gb::Source paint_source{123, 400};
    bool recorded = false;
    b.remember_source = [&](auto kind, const auto& h, const auto& label, auto origin) {
        recorded = installed && kind == net::PackageKind::Livery && h == hash && label == "nsx_r_02" && origin == paint_source;
    };
    b.wants_livery = [&](const net::CarChoice& c) { return !installed && c.label == "nsx_r_02"; };
    b.on_livery = [&](const std::string& h, const Bytes& data, const net::CarChoice& c, const std::string& from) {
        got = data, installed = h == hash && c.label == "nsx_r_02" && from == "One";
        return std::string();
    };
    b.local_paint = [&](const net::CarChoice& c) { return u8(installed && c.livery == hash ? 17 : c.paint); };
    a.change([&](net::Member& m) {
        m.choice = some_choice("nsx_r_02"), m.choice->livery = hash, m.choice->livery_size = u32(blob.size());
        m.sources.livery = paint_source;
    });
    std::vector<net::Lobby::Offer> offers;
    CHECK(pump({&p.a, &p.b}, [&] {
        for (net::Lobby::Offer& o : b.offers()) offers.push_back(std::move(o));
        return !offers.empty();
    }));
    CHECK(offers.size() == 1 && offers[0].livery && offers[0].hash == hash &&
          offers[0].from == "One" && offers[0].car.livery_size == 3000);
    CHECK(b.car_problem(0).empty()); // (a livery not here holds no one up)
    b.accept(hash);
    std::vector<net::Lobby::Fetched> fetched;
    CHECK(pump({&p.a, &p.b}, [&] {
        for (net::Lobby::Fetched& f : b.take_fetched()) fetched.push_back(std::move(f));
        return !fetched.empty();
    }));
    CHECK(fetched.size() == 1 && fetched[0].livery && fetched[0].why.empty() && fetched[0].label == "One's livery");
    CHECK(recorded);
    CHECK(installed && got == blob);
    // The race: the guest shows the host's car in the livery, the host its own choice's paint (no local_paint there).
    a.enter_sync(), b.enter_sync();
    a.change([&](net::Member& m) {
        m.choice = some_choice("nsx_r_02"), m.choice->livery = hash, m.choice->livery_size = u32(blob.size()), m.sequence = 8;
    });
    b.change([](net::Member& m) { m.choice = some_choice("gto_90"), m.sequence = 8; });
    CHECK(pump({&p.a, &p.b}, [&] { return a.member(1).sequence == 8 && a.member(1).sync == a.round(); }));
    a.want_race("tsukuba");
    std::optional<net::OnlineRace> ra, rb;
    CHECK(p.races(ra, rb));
    CHECK(ra && rb && ra->cars.size() == 2 && rb->cars.size() == 2);
    if (!ra || !rb || ra->cars.size() != 2 || rb->cars.size() != 2) return;
    CHECK(ra->cars[0].label == "nsx_r_02" && ra->cars[0].paint == 2 && rb->cars[0].paint == 17);
}

// GT4 uses the member's sequence for readiness. Even sequence 8 on both machines
// must wait for confirmation of the currently advertised course.
TEST(net_lobby_required_course) {
    Pair p;
    CHECK(p.ok);
    if (!p.ok) return;
    net::Lobby &a = p.a.lobby, &b = p.b.lobby;
    a.enter_sync(), b.enter_sync();
    a.change([](net::Member& m) { m.choice = some_choice(), m.course = "rain_cup", m.sequence = 8; });
    b.change([](net::Member& m) { m.choice = some_choice(), m.sequence = 8; });
    gt3r::net::Settings st;
    st.course = "rain_cup";
    st.hud_overlays = gt3r::net::HudPolicy::Player;
    st.course_mod = gt3r::net::CourseMod{std::string(64, 'a'), 2000, "Rain Cup"};
    p.a.session.set_settings(st);
    a.want_race(st.course);
    CHECK(pump({&p.a, &p.b}, [&] { return a.member(1).sequence == 8 && p.b.session.settings().course_mod == st.course_mod; }));
    CHECK(!a.waiting_for().empty() && p.a.session.in_lobby() && !a.take_race());
    auto host = b.host_member();
    host.sources.course = {5, 13};
    const auto request = net::gamebanana_course(p.b.session, host);
    CHECK(request.source == host.sources.course && request.items.size() == 1 && request.items.front().hash == st.course_mod->hash);
    host.course = "previous";
    CHECK(!net::gamebanana_course(p.b.session, host).source);
    p.b.session.confirm_course(st.course_mod->hash);
    std::optional<net::OnlineRace> ra, rb;
    CHECK(p.races(ra, rb));
    CHECK(ra && rb && ra->course == st.course && rb->course == st.course);
    // Publishing GT4's rules at Load preserves the host's HUD policy.
    CHECK(p.a.session.settings().hud_overlays == st.hud_overlays);
    CHECK(p.b.session.settings().hud_overlays == st.hud_overlays);
}

// The host's order of the grid in the records: a guest's says only that its game knows one, an older game's nothing.
TEST(net_lobby_records_grid_order) {
    net::Member m;
    m.account = "Host", m.choice = some_choice(), m.choice->livery = std::string(64, 'a'), m.choice->livery_size = 1234, m.choice->colour = 0x123456;
    const auto old = net::decode_member(net::encode_member(m, true));
    CHECK(old && !old->grid_order);
    m.grid_order = true, m.grid.by = net::GridOrder::Manual, m.grid.order = {3, 0, 5};
    const std::optional<net::Member> back = net::decode_member(net::encode_member(m, true));
    CHECK(back && *back == m && back->grid_order && back->grid == m.grid && back->choice->colour == m.choice->colour);
    const std::optional<net::Member> guest = net::decode_member(net::encode_member(m, false));
    CHECK(guest && guest->grid_order && guest->grid == net::GridRule{});
}

// Preview and Load must agree, including a CPU car placed between two people.
TEST(net_lobby_grid_order) {
    for (const bool old : {false, true}) {
        Pair p;
        CHECK(p.ok);
        if (!p.ok) return;
        net::Lobby &a = p.a.lobby, &b = p.b.lobby;
        a.build_car = b.build_car = [](const net::CarChoice&, const std::string&) { return std::optional<sim::Equipment>(sim::Equipment{}); };
        a.digest_car = b.digest_car = [](const net::CarChoice& c) { return c.digest; };
        std::vector<net::CpuCar> cpu(1);
        cpu[0].choice = some_choice("ka_01");
        a.set_cpu(cpu, 1);
        const u8 one = a.id_of(0), two = a.id_of(1), car = gt3r::net::kCpuId;
        const std::vector<u8> joined{car, one, two}, manual{two, car, one};
        CHECK(a.grid_for_race() == joined);
        a.change([&](net::Member& m) { m.grid = {net::GridOrder::Manual, manual}; });
        if (old) b.change([](net::Member& m) { m.grid_order = false; });
        const auto& expected = old ? joined : manual;
        CHECK(pump({&p.a, &p.b}, [&] {
            return b.cpu().size() == 1 && b.cpu()[0].known && a.member(1).grid_order == !old &&
                   a.grid_for_race() == expected && b.grid_for_race() == expected && b.host_member().grid.by == net::GridOrder::Manual;
        }));
        CHECK(a.too_old_for_grid() == (old ? "Two" : ""));
        a.enter_sync(), b.enter_sync();
        a.change([](net::Member& m) { m.choice = some_choice("nsx_r_02"), m.sequence = 8; });
        b.change([](net::Member& m) { m.choice = some_choice("gto_90"), m.sequence = 8; });
        CHECK(pump({&p.a, &p.b}, [&] { return a.member(1).sequence == 8 && a.member(1).sync == a.round(); }));
        a.want_race("tsukuba");
        std::optional<net::OnlineRace> ra, rb;
        CHECK(p.races(ra, rb));
        if (!ra || !rb) return;
        for (const net::OnlineRace* r : {&*ra, &*rb}) {
            CHECK(r->cars.size() == expected.size());
            if (r->cars.size() != expected.size()) return;
            for (size_t i = 0; i < expected.size(); ++i)
                CHECK(r->cars[i].id == expected[i] && r->cars[i].cpu == (expected[i] == car));
            CHECK(r->cars.at(size_t(r->ours)).id == (r == &*ra ? one : two));
        }
    }
}

TEST(net_lobby_grid_rounds) {
    Pair p;
    CHECK(p.ok);
    if (!p.ok) return;
    auto& a = p.a.lobby;
    const u8 one = a.id_of(0), two = a.id_of(1), car = gt3r::net::kCpuId;
    const auto mode = [&](net::GridOrder by) { a.change([&](net::Member& m) { m.grid = {by, {}}; }); };
    mode(net::GridOrder::Reversed);
    CHECK(a.grid_for_race() == std::vector<u8>({one, two}));
    a.note_result({one, two});
    a.end_race();
    CHECK(a.grid_for_race() == std::vector<u8>({two, one}));
    std::vector<net::CpuCar> cpu(1);
    cpu[0].choice = some_choice("ka_01");
    a.set_cpu(cpu, 1);
    CHECK(a.grid_for_race() == std::vector<u8>({two, one, car}));
    a.note_result({two, car, one});
    mode(net::GridOrder::Results);
    CHECK(a.grid_for_race() == std::vector<u8>({two, car, one}));
    mode(net::GridOrder::Reversed);
    CHECK(a.grid_for_race() == std::vector<u8>({one, car, two}));
    mode(net::GridOrder::Random);
    const auto draw = a.grid_for_race();
    CHECK(pump({&p.a, &p.b}, [&] { return p.b.lobby.grid_for_race() == draw && p.b.lobby.host_member().grid.by == net::GridOrder::Random; }));
    a.change([](net::Member& m) { m.sequence = 8; });
    CHECK(a.grid_for_race() == draw);
    a.change([&](net::Member& m) { m.grid = {net::GridOrder::Manual, {two, two, 77, one}}; });
    CHECK(a.grid_for_race() == std::vector<u8>({two, one, car}));
    a.set_cpu({}, 0);
    CHECK(a.grid_for_race() == std::vector<u8>({two, one}));
    a.change([](net::Member& m) { m.grid.by = net::GridOrder::Joined; });
    CHECK(a.grid_for_race() == std::vector<u8>({one, two}));
    a.begin("New room");
    mode(net::GridOrder::Results);
    CHECK(a.grid_for_race() == std::vector<u8>({one, two}));
}

TEST(net_lobby_grid_reused_id) {
    Pair p;
    CHECK(p.ok);
    if (!p.ok) return;
    auto& a = p.a.lobby;
    const u8 host = a.id_of(0), guest = a.id_of(1);
    a.note_result({guest, host});
    a.change([](net::Member& m) { m.grid.by = net::GridOrder::Results; });
    CHECK(a.grid_for_race() == std::vector<u8>({guest, host}));
    p.a.session.kick(guest);
    CHECK(pump({&p.a, &p.b}, [&] { return a.count() == 1 && p.b.lobby.closed(); }));
    CHECK(a.grid_for_race() == std::vector<u8>({host}));
    Machine newcomer;
    std::string error;
    CHECK(newcomer.session.join("127.0.0.1:" + std::to_string(p.a.session.port()), "New", "", 0, &error));
    newcomer.lobby.begin("New");
    CHECK(pump({&p.a, &newcomer}, [&] { return a.count() == 2 && a.heard(1) && newcomer.lobby.heard(0); }));
    CHECK(a.id_of(1) == guest);
    CHECK(a.grid_for_race() == std::vector<u8>({host, guest}));
    CHECK(newcomer.lobby.grid_for_race() == a.grid_for_race());
}

TEST(net_lobby_conditions) {
    Pair p;
    CHECK(p.ok);
    if (!p.ok) return;
    net::Lobby &a = p.a.lobby, &b = p.b.lobby;
    CHECK(a.host() && !b.host() && a.my_index() == 0 && b.my_index() == 1 && a.name(1) == "Two" && b.name(0) == "One");
    // The matching page: the host asks for two players from 300 ms from now.
    CHECK(!a.all_connected() && !b.all_connected());
    a.change([&](net::Member& m) { m.sequence = 2, m.client_count = 2, m.time = a.game_time() + 300; });
    b.change([](net::Member& m) { m.sequence = 2; });
    CHECK(!a.all_connected());
    CHECK(pump({&p.a, &p.b}, [&] { return a.all_connected() && b.all_connected(); }));
    CHECK(std::abs(s32(a.game_time() - b.game_time())) < 60);
    CHECK(a.style_count("play") == 2 && a.style_count("live") == 0);
    // The barrier: the first to enter waits for the other, and an old sequence is forgotten with it.
    b.change([](net::Member& m) { m.sequence = 8; });
    a.enter_sync();
    CHECK(a.mine().sequence == 2);
    pump({&p.a, &p.b}, [] { return false; }, 60);
    a.change([](net::Member& m) { m.sequence = 3; });
    b.enter_sync();
    CHECK(pump({&p.a, &p.b}, [&] { return a.synced() && b.synced() && a.member(1).sequence == 2; }));
    // A guest proposes a course, the host takes it.
    b.change([](net::Member& m) { m.course = "suzuka", m.sequence = 4; });
    CHECK(pump({&p.a, &p.b}, [&] { return a.member(1).sequence == 4 && a.member(1).course == "suzuka"; }));
    CHECK(a.changed() && !a.changed());
    // Their cars; the host wants its race once every player's menus are through and their cars can race.
    int checks = 0;
    a.check_car = b.check_car = [&](const net::CarChoice& c, const net::LobbyLimits& l) {
        ++checks;
        return l.max_power && c.label == "too_fast" ? std::string("over the power limit") : std::string();
    };
    a.build_car = b.build_car = [](const net::CarChoice& c, const std::string&) {
        sim::Equipment e;
        e.set_b(0x18, c.paint);
        return std::optional<sim::Equipment>(e);
    };
    a.change([](net::Member& m) { m.rules = {7, true, 0, 1, 0, 0, 150}, m.limits.max_power = 300, m.choice = some_choice("nsx_r_02"), m.sequence = 8; });
    a.want_race("r_suzuka");
    pump({&p.a, &p.b}, [] { return false; }, 60);
    CHECK(a.waiting_for() == "Two" && p.a.session.in_lobby());
    b.change([](net::Member& m) { m.choice = some_choice("too_fast"), m.sequence = 8; });
    CHECK(pump({&p.a, &p.b}, [&] { return a.waiting_for() == "Two: over the power limit"; }));
    CHECK(checks > 0 && checks < 8 && p.a.session.in_lobby()); // (a record's check is kept)
    CHECK(b.car_problem(1) == "over the power limit" && b.car_problem(0).empty());
    b.change([](net::Member& m) { m.choice = some_choice("gto_90"), m.choice->paint = 5; });
    std::optional<net::OnlineRace> ra, rb;
    CHECK(p.races(ra, rb));
    if (!ra || !rb) return;
    CHECK(ra->course == "r_suzuka" && rb->course == "r_suzuka" && ra->rules.laps == 7 && rb->rules.laps == 7 && rb->rules.tire_wear && rb->rules.boost == 1);
    CHECK(ra->cars.size() == 2 && rb->cars.size() == 2 && ra->ours == 0 && rb->ours == 1);
    CHECK(rb->cars[0].label == "nsx_r_02" && rb->cars[1].label == "gto_90" && rb->cars[1].paint == 5 && rb->cars[1].equipment && rb->cars[1].equipment->b(0x18) == 5);
    CHECK(rb->cars[0].player == "One" && !rb->cars[0].automatic && !rb->cars[0].asm_on && rb->cars[0].driver == 1);
    // After the race: the host takes everybody back, a new round; the guest is back first and waits at the barrier.
    b.end_race();
    b.enter_sync();
    CHECK(b.mine().sync == 2 && !b.mine().choice);
    pump({&p.b}, [] { return false; }, 40);
    CHECK(!b.synced());
    a.end_race();
    CHECK(a.round() == 2);
    a.enter_sync();
    CHECK(pump({&p.a, &p.b}, [&] { return a.synced() && b.synced() && b.round() == 2 && a.member(1).sync == 2; }));
    // The guest leaves: the host alone knows it lost everyone.
    a.change([](net::Member& m) { m.sequence = 3; });
    CHECK(!a.lost());
    b.end();
    CHECK(pump({&p.a}, [&] { return a.lost() && a.count() == 1; }));
    // He comes back to the host's lobby of round 2, entering the barrier as he joins (the lobby page's way), and readies:
    // he takes the host's round, and the host's race waits for nobody.
    std::string error;
    CHECK(p.b.session.join("127.0.0.1:" + std::to_string(p.a.session.port()), "Two", "", 0, &error));
    b.begin("Two");
    b.enter_sync();
    b.change([](net::Member& m) { m.choice = some_choice("gto_90"), m.sequence = 8; });
    a.change([](net::Member& m) { m.choice = some_choice("nsx_r_02"), m.sequence = 8; });
    CHECK(pump({&p.a, &p.b}, [&] { return a.count() == 2 && a.member(1).sequence == 8 && a.member(1).choice && b.heard(0); }));
    CHECK(pump({&p.a, &p.b}, [&] { return b.mine().sync == 2 && a.member(1).sync == 2 && a.waiting_for().empty(); }));
}

TEST(net_cpu_skill_overlap) {
    std::vector<db::RaceEvent> events;
    const auto add = [&](const char* label, u8 brake, int count) {
        for (int i = 0; i < count; ++i) {
            db::RaceEvent& e = events.emplace_back();
            e.label = label;
            e.ai_brake.fill(brake);
        }
    };
    add("am_easy", 83, 1);
    add("ex_hard", 100, 1);
    add("pr_full", 0, 8); // Also full pace.
    CHECK(net::cpu_drivers(events)[1] == net::CpuDriver{}); // No intermediate event yet.
    add("pr_too_slow", 70, 4);
    add("pr_alternate", 89, 1);
    add("pr_regular", 93, 3);
    CHECK(net::common_cpu_driver(events, 1) == net::CpuDriver{});
    const auto tiers = net::cpu_drivers(events);
    CHECK(tiers[0].brake[0] == 83 && tiers[1].brake[0] == 93 && tiers[2].brake[0] == 100);
    std::reverse(events.begin(), events.end());
    CHECK(net::cpu_drivers(events) == tiers);
}

// The skills' numbers: what most events of a level give their drivers, and how they travel.
TEST(net_cpu_skill) {
    net::CpuDriver d;
    d.throttle = {90, 91, 92, 93}, d.brake = {80, 81, 82, 83}, d.corner = {70, 71, 72, 73};
    CHECK(net::unpack_cpu_driver(net::pack_cpu_driver(d)) == d);
    d.corner[3] = 200;
    CHECK(net::unpack_cpu_driver(net::pack_cpu_driver(d)).corner[3] == 100);
    std::vector<db::RaceEvent> events(5);
    for (size_t i = 0; i < events.size(); ++i) events[i].label = "pr_x_" + std::to_string(i), events[i].ai_throttle = {u8(i < 2 ? 95 : 97), 0, 0, 0};
    events[4].label = "am_x";
    CHECK(net::common_cpu_driver(events, 1).throttle[0] == 95 || net::common_cpu_driver(events, 1).throttle[0] == 97);
    events[3].label = "ex_x";
    CHECK(net::common_cpu_driver(events, 1).throttle[0] == 95 && net::common_cpu_driver(events, 0).throttle[0] == 97);
    CHECK(net::common_cpu_driver({}, 2) == net::CpuDriver{});
    for (const std::unique_ptr<Disc>& disc : test::discs()) {
        if (disc->info().game != Game::GT4) continue;
        db::SpecDb db = sim::ai::open_specdb(*disc);
        const std::array<net::CpuDriver, net::kCpuSkills> all = net::cpu_drivers(db::RaceEvents(db, test::reader(*disc)));
        for (int k = 0; k < net::kCpuSkills; ++k)
            std::printf("  %s: throttle %d %d %d %d, braking %d %d %d %d, arcs %d %d %d %d\n", net::cpu_skill_name(k), all[size_t(k)].throttle[0], all[size_t(k)].throttle[1], all[size_t(k)].throttle[2],
                        all[size_t(k)].throttle[3], all[size_t(k)].brake[0], all[size_t(k)].brake[1], all[size_t(k)].brake[2], all[size_t(k)].brake[3], all[size_t(k)].corner[0], all[size_t(k)].corner[1],
                        all[size_t(k)].corner[2], all[size_t(k)].corner[3]);
        if (disc->info().mod == DiscMod::SpecII) {
            for (size_t k = 0; k < 4; ++k) {
                CHECK(all[0].brake[k] < all[1].brake[k] && all[1].brake[k] < all[2].brake[k]);
                CHECK(all[0].corner[k] < all[1].corner[k] && all[1].corner[k] < all[2].corner[k]);
            }
        }
        // Each level is there, and no two are the same.
        CHECK(!(all[0] == net::CpuDriver{}) && !(all[0] == all[1]) && !(all[1] == all[2]) && !(all[0] == all[2]));
    }
}

// The host's CPU cars: the guest has them as the host does, one that does not race there stops the start, and both machines'
// races have them on the grid, the host's as its own to drive. An older game's player is named.
TEST(net_lobby_cpu_cars) {
    Pair p;
    CHECK(p.ok);
    if (!p.ok) return;
    net::Lobby &a = p.a.lobby, &b = p.b.lobby;
    a.check_car = [](const net::CarChoice&, const net::LobbyLimits&) { return std::string(); };
    bool missing = true;
    b.check_car = [&](const net::CarChoice& c, const net::LobbyLimits&) { return missing && c.label == "gto_90" ? std::string("not on this disc") : std::string(); };
    a.build_car = b.build_car = [](const net::CarChoice&, const std::string&) { return std::optional<sim::Equipment>(sim::Equipment{}); };
    a.car_name = b.car_name = [](const std::string& label) { return "the " + label; };
    std::vector<net::CpuCar> cpu(2);
    for (size_t k = 0; k < cpu.size(); ++k) {
        cpu[k].choice.label = k ? "gto_90" : "ka_01", cpu[k].choice.paint = int(k) + 1, cpu[k].choice.digest = 0x1234 + k;
        cpu[k].skill = u8(k + 1), cpu[k].driver[0] = u8(90 + k);
    }
    a.set_cpu(cpu, 1); // (one ahead of the players)
    CHECK(pump({&p.a, &p.b}, [&] { return b.cpu().size() == 2 && b.cpu()[0].known && b.cpu()[1].known; }));
    if (b.cpu().size() != 2) return;
    CHECK(b.cpu()[0].choice.label == "ka_01" && b.cpu()[1].choice.label == "gto_90" && b.cpu()[1].choice.paint == 2 && b.cpu()[1].skill == 2 && b.cpu()[1].driver[0] == 91 && b.cpu_place() == 1);
    CHECK(a.cpu_problem(1).empty() && b.cpu_problem(0).empty() && b.cpu_problem(1) == "not on this disc");
    CHECK(a.too_old_for_cpu().empty() && a.member(1).cpu_cars);
    // The race, with both on the grid.
    a.enter_sync(), b.enter_sync();
    a.change([](net::Member& m) { m.choice = some_choice("nsx_r_02"), m.sequence = 8; });
    b.change([](net::Member& m) { m.choice = some_choice("gto_90"), m.sequence = 8; });
    CHECK(pump({&p.a, &p.b}, [&] { return a.member(1).sequence == 8 && a.member(1).sync == a.round(); }));
    missing = false;
    a.want_race("tsukuba");
    std::optional<net::OnlineRace> ra, rb;
    CHECK(p.races(ra, rb));
    if (!ra || !rb) return;
    CHECK(ra->host && !rb->host && ra->cars.size() == 4 && rb->cars.size() == 4);
    if (ra->cars.size() != 4 || rb->cars.size() != 4) return;
    for (const net::OnlineRace* r : {&*ra, &*rb}) {
        for (size_t i = 0; i < r->cars.size(); ++i) {
            const net::RaceCar& c = r->cars[i];
            CHECK(c.cpu == gt3r::net::is_cpu_id(c.id) && !(c.cpu && int(i) == r->ours));
            if (r != &*ra) CHECK(c.id == ra->cars[i].id && c.label == ra->cars[i].label);
            if (!c.cpu) continue;
            CHECK(c.player == "the " + c.label && c.cpu_driver[0] == (c.label == "ka_01" ? 90 : 91));
        }
        CHECK(r->cars[0].cpu && !r->cars[1].cpu && !r->cars[2].cpu && r->cars[3].cpu);
        CHECK(r->cars[0].label == "ka_01" && r->cars[3].label == "gto_90");
    }
    // Back in the lobby they are still there; taken off, the guest sees none.
    a.end_race(), b.end_race();
    CHECK(pump({&p.a, &p.b}, [&] { return b.round() == 2; }));
    CHECK(a.cpu().size() == 2);
    a.set_cpu({}, 0);
    CHECK(pump({&p.a, &p.b}, [&] { return b.cpu().empty(); }));
    // A guest whose record does not say it knows CPU cars.
    a.set_cpu(cpu, 2);
    b.change([](net::Member& m) { m.cpu_cars = false; });
    CHECK(pump({&p.a, &p.b}, [&] { return a.too_old_for_cpu() == "Two"; }));
}

TEST(net_lobby_host_leaves) {
    Pair p;
    CHECK(p.ok);
    if (!p.ok) return;
    p.a.lobby.end();
    CHECK(pump({&p.b}, [&] { return p.b.lobby.closed() && p.b.lobby.lost(); }));
    CHECK(!p.b.lobby.take_error().empty() && p.b.lobby.take_error().empty());
}

// A player joining while the others are past the matching page; the seventh, whom the pages have no place for; one the host
// removes; two of one name.
TEST(net_lobby_comers) {
    Session::set_advertise_lan(false);
    Machine host;
    std::string error;
    CHECK(test::on_free_port([&](u16 port) { return host.session.host(port, "Ann", "", 0, &error); }));
    host.lobby.begin("Ann");
    std::vector<std::unique_ptr<Machine>> guests;
    std::vector<Machine*> all{&host};
    auto join = [&](const char* name) {
        guests.push_back(std::make_unique<Machine>());
        CHECK(guests.back()->session.join("127.0.0.1:" + std::to_string(host.session.port()), name, "", 0, &error));
        guests.back()->lobby.begin(name);
        all.push_back(guests.back().get());
    };
    join("Bob");
    CHECK(pump(all, [&] { return host.lobby.heard(1) && guests[0]->lobby.heard(0); }));
    host.lobby.change([&](net::Member& m) { m.sequence = 2, m.client_count = 2, m.time = host.lobby.game_time(); });
    for (Machine* m : all) m->lobby.enter_sync();
    for (Machine* m : all) m->lobby.change([](net::Member& r) { r.sequence = 3; });
    CHECK(pump(all, [&] { return host.lobby.synced() && guests[0]->lobby.synced(); }));
    join("Bob");
    CHECK(pump(all, [&] { return host.lobby.count() == 3 && host.lobby.heard(2) && guests[1]->lobby.heard(0) && guests[1]->lobby.heard(1); }));
    // Nobody waits for him at the barrier, and the matching page lets him through at once.
    CHECK(host.lobby.synced() && guests[0]->lobby.synced());
    CHECK(pump(all, [&] { return guests[1]->lobby.all_connected(); }));
    CHECK(host.lobby.name(1) == "Bob" && host.lobby.name(2) == "Bob (2)" && guests[1]->lobby.name(2) == "Bob (2)");
    for (const char* n : {"Cid", "Dee", "Eve", "Fay"}) join(n);
    CHECK(pump(all, [&] { return host.lobby.count() == 6 && guests[5]->lobby.closed(); }, 12000));
    CHECK(guests[5]->lobby.take_error().find("full") != std::string::npos && !guests[4]->lobby.closed());
    host.session.kick(host.lobby.id_of(1));
    CHECK(pump(all, [&] { return guests[0]->lobby.closed() && host.lobby.count() == 5 && guests[1]->lobby.count() == 5; }));
    CHECK(guests[0]->lobby.take_error().find("emoved by the host") != std::string::npos);
    CHECK(host.lobby.name(1) == "Bob");
}

TEST(net_lobby_identity) {
    DiscInfo gt4, changed, pro;
    gt4.verified = true, gt4.digest = "0011";
    changed.modified = true, changed.digest = "0022";
    pro.game = Game::Prologue;
    const auto a = net::online_disc(gt4), b = net::online_disc(changed);
    CHECK(a && a->id == "gt4" && b && b->id == "gt4:0022" && !net::online_disc(pro));
    for (const auto& d : {a, b}) CHECK(d && d->name.find("Gran") == std::string::npos && d->name.find("4") == std::string::npos);
    // The releases meet by region group: the US and Korean releases together, every other region on its own; a modified
    // copy of any of them meets only its own files.
    const auto release = [](const char* region, bool modified = false) {
        DiscInfo d;
        d.verified = !modified, d.modified = modified, d.digest = "0033", d.region = region;
        return net::online_disc(d);
    };
    CHECK(release("us")->id == "gt4" && release("kr")->id == "gt4");
    std::vector<std::string> ids{"gt4"};
    for (const char* r : {"uk", "jp", "cn", "tw"}) {
        const auto d = release(r);
        CHECK(d && std::find(ids.begin(), ids.end(), d->id) == ids.end());
        CHECK(d->name.find("Gran") == std::string::npos && d->name.find("4") == std::string::npos);
        ids.push_back(d->id);
    }
    CHECK(release("uk", true)->id == "gt4:0033");
    // The online public test, of the US region, races only its own discs.
    DiscInfo test_disc;
    test_disc.verified = true, test_disc.digest = "0044", test_disc.serial = "SCUS_974.36";
    const auto online_test = net::online_disc(test_disc);
    CHECK(online_test && std::find(ids.begin(), ids.end(), online_test->id) == ids.end() && online_test->name.find("4") == std::string::npos);
    CHECK(net::refusal_text(gt3r::net::disc_mismatch(*release("us"), *online_test), false) ==
          "The host's disc is the US or Korean release, this one the US online public test: the online public test races only its own discs.");
    // Spec II, on the same serial, races only Spec II.
    DiscInfo spec_ii = test_disc;
    spec_ii.mod = DiscMod::SpecII;
    const auto with_mod = net::online_disc(spec_ii);
    CHECK(with_mod && with_mod->id != online_test->id && std::find(ids.begin(), ids.end(), with_mod->id) == ids.end());
    CHECK(net::refusal_text(gt3r::net::disc_mismatch(*online_test, *with_mod), false) ==
          "The host's disc is the US online public test, this one Gran Turismo 4 Spec II: Spec II races only Spec II.");
    CHECK(own_games_folder(spec_ii) == "spec-ii/" && own_games_folder(test_disc).empty());
    test_disc.modified = true, test_disc.verified = false;
    CHECK(net::online_disc(test_disc)->id == "gt4:0044");
    // Two of our discs that do not meet: the player reads both.
    CHECK(net::refusal_text(gt3r::net::disc_mismatch(*release("uk"), *release("us")), false) ==
          "The host's disc is the European release, this one the US or Korean release: only discs of one region race each other.");
    CHECK(net::refusal_text(gt3r::net::disc_mismatch(*release("jp"), *b), false) ==
          "The host's disc is the Japanese release, this one a modified or untested copy: only discs of one region race each other.");
    // A lobby of the shared engine's other game and ours never meet, either way round, and neither message names ours.
    for (const bool we_host : {true, false}) {
        Session::set_advertise_lan(false);
        Machine ours, theirs("gt3");
        ours.session.set_disc(*a);
        theirs.session.set_disc({"gt3", "a Gran Turismo 3 release"});
        Machine &h = we_host ? ours : theirs, &g = we_host ? theirs : ours;
        std::string error;
        CHECK(test::on_free_port([&](u16 port) { return h.session.host(port, "Host", "", 0, &error); }));
        h.lobby.begin("Host");
        CHECK(g.session.join("127.0.0.1:" + std::to_string(h.session.port()), "Guest", "", 0, &error));
        g.lobby.begin("Guest");
        std::string why;
        CHECK(pump({&h, &g}, [&] { return why.empty() ? (why = g.lobby.take_error(), !why.empty()) : true; }));
        CHECK(why.find("another game") != std::string::npos && why.find("Gran Turismo 4") == std::string::npos && why.find("discs must match") != std::string::npos);
    }
    // A copy the relay calls too old is told so, with no other game's name and no download.
    const std::string old = net::refusal_text("update required to play online: version 9.9.9", true);
    CHECK(old.find("must be updated") != std::string::npos && old.find("GT3") == std::string::npos && old.find("http") == std::string::npos);
    CHECK(net::refusal_text("update required: the host has a newer version of the game (online protocol 9, yours 6). Please update GT3 Revisited to play online", false)
              .find("GT3") == std::string::npos);
    CHECK(net::refusal_text("the session is full", false) == "The lobby is full.");
}

// The name the others see is the player's own setting ([online] name), never the Gran Turismo mode player's: none chosen, it
// is a new game's LAN machine name.
TEST(net_lobby_online_name_is_its_own) {
    menu::GameState g;
    g.option_defaults("US");
    g.username = "Somebody";
    CHECK(g.option_text("LAN_machine_name") == net::kDefaultOnlineName);
    CHECK(net::online_name(std::nullopt) == "Player1");
    CHECK(net::online_name(std::string()) == "Player1" && net::online_name(std::string("   ")) == "Player1");
    CHECK(net::online_name(std::string("  Ann  ")) == "Ann");
    CHECK(net::online_name(std::string("ABCDEFGHIJKLMNOPQRST")) == "ABCDEFGHIJKLMNOP");
    // (A cut through a letter of several bytes drops the letter: 15 letters, then "e" with an acute accent.)
    CHECK(net::online_name(std::string("ABCDEFGHIJKLMNO\xC3\xA9Z")) == "ABCDEFGHIJKLMNO");
}

// A lobby through a rendezvous server of the test's own on the loopback: registered, found by its code, joined; and with
// the direct path closed, joined and loaded through the relay.
TEST(net_lobby_relay) {
    for (const bool direct : {true, false}) {
        Session::set_advertise_lan(false);
        gt3r::net::RelayServer server;
        std::string error;
        CHECK(test::on_free_port([&](u16 port) { return server.open(port, &error); }));
        const std::string at = "127.0.0.1:" + std::to_string(server.port());
        Machine h, g;
        if (!direct) h.session.set_block_direct(true), g.session.set_block_direct(true), h.session.set_punch_give_up_ms(300), g.session.set_punch_give_up_ms(300);
        CHECK(h.session.host_via(at, "One", "", 0, &error));
        h.lobby.begin("One");
        auto step = [&](const std::function<bool()>& done, int ms = 12000) {
            for (int t = 0; t < ms; t += 2) {
                server.step(0);
                h.lobby.poll(), g.lobby.poll();
                if (done()) return true;
                nap();
            }
            return false;
        };
        CHECK(step([&] { return gt3r::net::valid_code(h.session.code()); }));
        CHECK(g.session.join_code(at, gt3r::net::format_code(h.session.code()), "Two", "", 0, &error));
        g.lobby.begin("Two");
        CHECK(step([&] { return g.lobby.active() && h.lobby.count() == 2 && h.lobby.heard(1) && g.lobby.heard(0); }));
        CHECK(g.session.link(0).known && g.session.link(0).relay == !direct);
        // A large mod is still offered when the relay cannot carry it. It must
        // never start a transfer without an explicit source decision.
        g.lobby.ask_downloads = true;
        g.lobby.wants_package = [](const auto&) { return true; };
        g.lobby.on_package = [](const auto&, const auto&, const auto&, const auto&) { return std::string{}; };
        h.lobby.change([](net::Member& m) {
            auto& car = m.choice.emplace(some_choice("large_car"));
            car.package = std::string(64, 'a'), car.package_size = gt3r::net::kMaxRelayPackage + 1;
            car.donor = "nsx_r_02", m.sources.car = {1, 42};
        });
        CHECK(step([&] { return bool(g.lobby.host_member().sources.car); }));
        const auto offers = g.lobby.offers();
        CHECK(offers.size() == 1 && offers.front().peer == direct && offers.front().source.file == 42);
        CHECK(g.lobby.fetching().empty());
        if (!offers.empty()) g.lobby.decline(offers.front().hash);
        // A race through it (the relay's link slots are asked for first).
        for (Machine* m : {&h, &g}) m->lobby.enter_sync();
        CHECK(step([&] { return h.lobby.synced() && g.lobby.synced(); }));
        for (Machine* m : {&h, &g}) m->lobby.change([](net::Member& r) { r.choice = some_choice(), r.sequence = 8; });
        h.lobby.want_race("tsukuba");
        std::optional<net::OnlineRace> ra, rb;
        CHECK(step([&] {
            if (!ra) ra = h.lobby.take_race();
            if (!rb) rb = g.lobby.take_race();
            return ra && rb;
        }));
        CHECK(ra && rb && rb->cars.size() == 2 && rb->course == "tsukuba");
        // A wrong code is refused.
        Machine x;
        CHECK(x.session.join_code(at, "ABCD-EFGH", "Three", "", 0, &error));
        x.lobby.begin("Three");
        std::string why;
        for (int t = 0; t < 4000 && why.empty(); t += 2) server.step(0), x.lobby.poll(), why = x.lobby.take_error(), nap();
        CHECK(!why.empty());
        g.lobby.end(), h.lobby.end();
    }
}

// A server that asks for a newer copy: the message says so (and the session's kept release page is not shown).
TEST(net_lobby_update_required) {
    Session::set_advertise_lan(false);
    gt3r::net::RelayServer server;
    std::string error;
    CHECK(test::on_free_port([&](u16 port) { return server.open(port, &error); }));
    server.set_versions({*gt3r::net::parse_game_version("99.0.0"), *gt3r::net::parse_game_version("99.0.0"), "https://example.invalid/releases", {}});
    Machine h;
    CHECK(h.session.host_via("127.0.0.1:" + std::to_string(server.port()), "One", "", 0, &error));
    h.lobby.begin("One");
    std::string why;
    for (int t = 0; t < 4000 && why.empty(); t += 2) server.step(0), h.lobby.poll(), why = h.lobby.take_error(), nap();
    CHECK(why.find("must be updated") != std::string::npos && why.find("example") == std::string::npos);
}

TEST(net_lobby_discovery) {
    gt3r::net::Discovery host(net::kLanWire), guest(net::kLanWire);
    if (!host.host(true)) SKIP("no free discovery port");
    CHECK(guest.search(true));
    gt3r::net::Discovery::Answer answer;
    answer.port = 5555, answer.name = "One", answer.disc = "gt4", answer.players = 2, answer.open = false;
    for (int t = 0; t < 2000 && guest.found().empty(); t += 2) host.poll(answer), guest.poll(), nap();
    bool seen = false; // (another lobby of this machine may answer too)
    for (const gt3r::net::FoundLobby& f : guest.found()) seen = seen || (f.address == "127.0.0.1:5555" && f.name == "One" && f.disc == "gt4" && f.players == 2 && f.limit == 6 && !f.open);
    CHECK(seen);
}

namespace {

struct DiscCars {
    Disc* disc = nullptr;
    std::unique_ptr<db::SpecDb> db;
    sim::Program program;
    std::unique_ptr<net::CarBuilder> builder;
    sim::FileReader read;
    explicit DiscCars() {
        for (Disc* d : gt4r::test::reference_discs())
            if (d->info().game == Game::GT4) disc = d;
        if (!disc) return;
        db = std::make_unique<db::SpecDb>(sim::ai::open_specdb(*disc));
        program = sim::Program::load(*disc);
        read = test::reader(*disc);
        builder = std::make_unique<net::CarBuilder>(*db, program, read);
    }
};

} // namespace

// Every car of the disc as an arcade car and as a garage car: through the wire it is the same car to another machine (a
// second builder on its own database), and the digest tells any change of a part, a setting or the condition.
TEST(disc_net_cars) {
    DiscCars a;
    if (!a.disc || !a.program.known()) SKIP("needs the Gran Turismo 4 disc");
    DiscCars b;
    int cars = 0, garage = 0, dirt = 0, snow = 0, tires = 0, fitted = 0;
    for (const db::CarEntry& e : a.db->cars()) {
        net::CarChoice c;
        c.label = e.label, c.paint = 1;
        sim::Equipment stock;
        if (!sim::stock_car(*a.db, a.program, e.label, stock)) continue;
        c.digest = a.builder->digest(c);
        if (!c.digest) continue;
        ++cars;
        gt3r::net::Writer w;
        net::write_choice(w, c);
        gt3r::net::Reader r(w.data);
        net::CarChoice got;
        CHECK(net::read_choice(r, got) && got == c);
        const std::string why = b.builder->problem(got);
        CHECK(why.empty());
        // The tires a race puts on: dirt's and snow's where the car has them.
        for (const int kind : {2, 3}) {
            const std::optional<sim::Equipment> eq = b.builder->raced(got, kind);
            CHECK(eq.has_value());
            if (eq && sim::tire_kind(*b.db, *eq, 0) == (kind == 2 ? 11 : 12)) ++(kind == 2 ? dirt : snow);
        }
        got.tire = sim::tire_kind(*b.db, stock, 0) <= 5 ? 3 : 8;
        if (const auto eq = b.builder->raced(got, 0); eq && sim::tire_kind(*b.db, *eq, 0) == got.tire && sim::tire_kind(*b.db, *eq, 1) == got.tire) ++tires;
        if (cars % 7) continue;
        // The garage's: its record.
        c.garage = true, c.equipment = stock, c.condition[0x14] = 0, c.condition[4] = 0x40;
        c.digest = a.builder->digest(c);
        CHECK(b.builder->problem(c).empty());
        net::CarChoice d = c;
        d.condition[6] ^= 1;
        CHECK(b.builder->problem(d) == "the car is different on this disc");
        d = c, d.equipment.set_b(sim::Equipment::Ballast, 20); // (another car than the digest's)
        CHECK(b.builder->problem(d) == "the car is different on this disc");
        // Settings no page gives, with a digest of their own.
        auto refused = [&](const std::function<void(sim::Equipment&)>& change) {
            net::CarChoice x = c;
            change(x.equipment);
            x.digest = a.builder->digest(x);
            return b.builder->problem(x).find("out of its range") != std::string::npos;
        };
        CHECK(refused([](sim::Equipment& e) { e.set_h(sim::Equipment::OutputFactor, 1500); }));
        CHECK(refused([](sim::Equipment& e) { e.set_b(sim::Equipment::PowerPct, 120); }));
        CHECK(refused([](sim::Equipment& e) { e.set_b(sim::Equipment::WeightPct, 80); }));
        CHECK(refused([](sim::Equipment& e) { e.set_b(sim::Equipment::GripAdd, 20); }));
        CHECK(refused([](sim::Equipment& e) { e.set_b(sim::Equipment::Ballast, 230); }));
        CHECK(refused([](sim::Equipment& e) { e.set_b(sim::Equipment::SpringFront, 255); }));
        CHECK(refused([](sim::Equipment& e) { e.set_h(sim::Equipment::GearRatios + 2, 60000); }));
        // Every part that fits it, one at a time with its default settings: a car the game can make.
        for (const sim::FittingPart& f : sim::fitting_parts(b.read, *b.db, stock.part(sim::Equipment::Car))) {
            const u32 table = db::part_table(f.part);
            std::optional<db::CarParts> parts = db::car_parts(*b.db, e.label);
            if (!parts || table < 1 || table > 26) continue;
            parts->parts[table - 1] = f.part;
            sim::Equipment tuned;
            if (!sim::parts_equipment(*b.db, *parts, tuned)) continue;
            sim::computed_gears(*b.db, b.program, tuned);
            const std::string p = net::settings_problem(*b.db, b.program, tuned);
            if (!p.empty()) std::printf("  %s with %s: %s\n", e.label.c_str(), db::part_table_name(table), p.c_str());
            CHECK(p.empty());
            ++fitted;
        }
        // Another car's engine.
        d = c;
        sim::Equipment other;
        if (sim::stock_car(*a.db, a.program, e.label == "nsx_r_02" ? "gto_90" : "nsx_r_02", other) && other.part(sim::Equipment::Engine) != stock.part(sim::Equipment::Engine)) {
            d.equipment.set_part(sim::Equipment::Engine, other.part(sim::Equipment::Engine));
            d.digest = a.builder->digest(d);
            CHECK(b.builder->problem(d).find("does not fit") != std::string::npos);
        }
        ++garage;
    }
    std::printf("  %d cars, %d as garage cars with %d parts fitted, dirt tires on %d, snow on %d, chosen tires on %d\n", cars, garage, fitted, dirt, snow, tires);
    CHECK(fitted > 2000 && cars > 600 && tires > 400);
}

TEST(gamebanana_lobby_records) {
    net::Member m;
    m.grid_order = true;
    m.course = "rain_cup";
    auto& c = m.choice.emplace(some_choice("custom_car"));
    c.package = std::string(64, 'a'), c.package_size = 100, c.donor = "nsx_r_02";
    c.livery = std::string(64, 'b'), c.livery_size = 200;
    c.wheels = {{"front", std::string(64, 'c'), 300}, {"rear", std::string(64, 'd'), 400}};
    const auto legacy = net::encode_member(m, true);
    const auto old = net::decode_member(legacy);
    CHECK(old && !old->sources.car && !old->sources.course);
    m.sources.course = {1, 10}, m.sources.car = {2, 20}, m.sources.livery = {3, 30};
    m.sources.wheels = {{{4, 40}, {5, 50}}};
    auto bytes = net::encode_member(m, true);
    CHECK(bytes.size() == legacy.size() + 42 && std::equal(legacy.begin(), legacy.end(), bytes.begin()));
    const auto full = net::decode_member(bytes);
    CHECK(full && *full == m && full->sources.course == m.sources.course && full->sources.car == m.sources.car &&
          full->sources.livery == m.sources.livery && full->sources.wheels == m.sources.wheels);
    const auto guest = net::decode_member(net::encode_member(m, false));
    CHECK(guest && !guest->sources.course && guest->sources.wheels == m.sources.wheels);
    bytes.back() = 0xff;
    CHECK(!net::decode_member(bytes));
    bytes.pop_back();
    CHECK(!net::decode_member(bytes));
}

// There is no offer in the host's session. Only the guest's verified copy can satisfy this request.
TEST(gamebanana_lobby_cached_package) {
    Pair p;
    CHECK(p.ok);
    if (!p.ok) return;
    auto& b = p.b.lobby;
    b.ask_downloads = true;
    b.wants_package = [](const net::CarChoice&) { return true; };
    b.wants_wheel = [](const auto&) { return true; };
    b.on_wheel = [](const auto&, const auto&, const auto&) { return std::string{}; };
    const Bytes blob(800, 42);
    const auto hash = gt3r::sha256_hex(blob);
    const gt3r::gb::Source source{45, 123};
    bool installed = false;
    bool remembered = false;
    b.remember_source = [&](auto kind, const auto& id, const auto& label, auto origin) {
        remembered = installed && kind == net::PackageKind::Car && id == hash && label == "custom_car" && origin == source;
    };
    b.on_package = [&](const auto& id, const Bytes& data, const auto&, const auto&) {
        installed = id == hash && data == blob;
        return std::string{};
    };
    p.a.lobby.change([&](net::Member& m) {
        auto& c = m.choice.emplace(some_choice("custom_car"));
        c.package = hash, c.package_size = u32(blob.size()), c.donor = "nsx_r_02";
        c.wheels = {{"front", std::string(64, 'c'), 300}, {"rear", std::string(64, 'd'), 400}};
        m.sources.car = source, m.sources.wheels[0] = source;
    });
    std::vector<net::Lobby::Offer> offers;
    CHECK(pump({&p.a, &p.b}, [&] {
        offers = b.offers();
        return !offers.empty();
    }));
    CHECK(offers.size() == 3 && offers[0].source == source && offers[0].hash == hash && offers[0].peer &&
          offers[1].source == source && !offers[2].source);
    if (offers.empty()) return;
    const auto request = net::gamebanana_request(offers.front());
    CHECK(request.kind == net::GameBananaRequest::Kind::Car && request.source == source && request.items.size() == 1 &&
          request.items.front().hash == hash && request.items.front().size == blob.size());
    CHECK(!p.b.session.download(hash) && !installed);
    p.b.session.offer_package(hash, blob);
    b.accept(hash);
    CHECK(pump({&p.a, &p.b}, [&] { return installed; }));
    CHECK(remembered && b.fetching().empty() && b.take_fetched().size() == 1);
}
