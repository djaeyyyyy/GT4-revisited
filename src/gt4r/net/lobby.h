#pragma once

// The lobby of an online race (docs/specs/net.md "Lobby"): what the program's LAN battle keeps of each machine while its
// menus run (the member records behind the natives raceMenuNotify... / raceMenuPeek..., 0x1E5750 on; RTIME's client table),
// on the shared engine's session. Each player's record travels as one opaque block in the session's car info, sent whole
// when it changes, so nothing is added to the wire; the host's record also carries the race's settings.
//
//   net::Lobby lobby;
//   lobby.session().set_disc(...) (net::online_disc); lobby.session().host(...) / join(...);
//   lobby.begin("Player1"); every frame: lobby.poll();
//   the app's lobby pages change and read the records (the menus' natives, menu/game_network.*, do nothing);
//   lobby.take_race() gives the race once the host loads it.

#include "gt4r/net/car_choice.h"

#include "net/session.h"
#include "net/gamebanana_source.h"

#include <array>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace gt4r::net {

constexpr int kMaxLobbyPlayers = 6; // (the pregrid page's slots; the grid's places)
constexpr int kTireKinds = 13;         // the tire kinds 0 .. 12 (sim::tire_kind; the words Tire_00 .. Tire_12)
constexpr u16 kAllTires = (1u << kTireKinds) - 1;

// The values of the type, drivetrain and aspiration rules (0: any), as CarFacts has a car's: a type is the category + 1.
constexpr int kTypeRules = 4, kDriveRules = 5, kAspirationRules = 3;
const char* type_rule_name(int type);             // "any", "production", "race", "tuned", "concept"
const char* drive_rule_name(int drive);           // "any", "FF", "FR", "4WD", "MR", "RR"
const char* aspiration_rule_name(int aspiration); // "any", "naturally aspirated", "turbo", "supercharged"

// What the host lets race, ours (the original's LAN battle has no such rules): the defaults allow everything.
struct LobbyLimits {
    u16 max_power = 0;        // PS as the car races (0: no limit)
    bool garage_cars = true;  // Gran Turismo mode's cars with parts the car as sold does not have
    bool any_car = true;      // every car of the car pages (false: the favorites alone, the original's)
    u16 tires = kAllTires;    // the tire kinds a car may race on, front and rear, on a paved course (bit k: kind k)
    bool mods = true;         // mods' cars
    bool stock_settings = false; // the settings its parts come with alone
    u8 type = 0, drive = 0, aspiration = 0; // the rules above
    bool operator==(const LobbyLimits&) const = default;
};

// The car rules in a line, the tires' apart: "any car", "race, 4WD, at most 450 PS".
std::string limits_summary(const LobbyLimits& limits, float unit = 1, const std::string& unit_name = "PS");
// Why a car of these facts may not race by the host's limits ("" : it may), its power apart.
std::string facts_problem(const CarFacts& f, const LobbyLimits& limits);
std::string power_problem(int ps, const LobbyLimits& limits, float unit = 1, const std::string& unit_name = "PS");
// Why a car may not race by the host's limits, or cannot be built here ("" : it races).
// `unit`, `unit_name`: the player's unit of power (of PS).
std::string limits_problem(const CarBuilder& builder, const CarChoice& c, const LobbyLimits& limits, float unit = 1, const std::string& unit_name = "PS");

// The host publishes the complete starting grid, including CPU ids, pole first.
enum class GridOrder : u8 { Joined, Manual, Random, Results, Reversed };
constexpr int kGridOrders = 5;

struct GridRule {
    GridOrder by = GridOrder::Joined;
    std::vector<u8> order;
    bool operator==(const GridRule&) const = default;
};

enum class PackageKind { Course, Car, Wheels, Livery };

struct ModSources {
    gt3r::gb::Source course, car, livery;
    std::array<gt3r::gb::Source, 2> wheels{};
};

// A machine's record. Names as the program's natives have them.
struct Member {
    std::string account, style = "play", target, course, car; // NotifyAccountName, Style, Target, Course, Car
    u8 paint = 0;
    int sequence = 0;     // NotifySequence: 1 the host waits, 2 connected, 3 the course page, 4 a course proposed, 5 the course
                          // taken, 6 the car page, 7 ready (the pregrid page), 8 off to the race
    int client_count = 0; // NotifyClientCount: the players the race waits for
    u32 time = 0;         // NotifyTime: the game time (ms) from which all are connected
    int ready_to_race = 0;
    std::array<u32, 8> entry{}; // the entry's setting (getBattleSettingEntry 0x162018)
    u16 sync = 0;         // the round whose barrier (enterNetSync) it entered
    u16 ended = 0;        // the round whose menus it ended (raceMenuEnd)
    std::optional<CarChoice> choice; // the car it races
    // The host's own:
    u16 round = 1;        // the races of this session so far, + 1
    bool closed = false;  // setGameClosed
    RaceRules rules;
    LobbyLimits limits;
    bool cpu_cars = false; // its game knows the host's CPU cars (none of an older one)
    bool grid_order = false; // its game knows the host's order of the grid (none of an older one)
    GridRule grid;           // that order (the host's record)
    ModSources sources{};
    bool operator==(const Member& o) const;
};
// A member's block (empty when its car cannot be written; Lobby::publish sends none past the session's 1 KB);
// nullopt for another version's or a malformed one.
Bytes encode_member(const Member& m, bool host);
std::optional<Member> decode_member(ByteSpan data);

// A CPU car of the host's, on a place of the grid no player has.
constexpr int kMaxCpuCars = kMaxLobbyPlayers - 1;
struct CpuCar {
    CarChoice choice;               // a car as sold, with its digest
    u8 skill = 0;                   // net/cpu_skill.h, for the pages
    std::array<u8, 16> driver{};    // what the skill gives its driver by the host's disc
    bool known = true;              // (a guest: the car has arrived)
};
Bytes encode_cpu_car(const CarChoice& c);
std::optional<CarChoice> decode_cpu_car(ByteSpan data);

class Lobby {
public:
    Lobby();
    explicit Lobby(gt3r::net::Session& session);

    gt3r::net::Session& session() { return session_; }
    const gt3r::net::Session& session() const { return session_; }
    // A session open and, for a guest, accepted.
    bool active() const { return session_.active() && session_.joined(); }
    bool host() const { return active() && session_.is_host(); }

    // After host(...) / join(...) of the session: our record from its start.
    void begin(const std::string& account);
    // Counts begin()'s calls: a package offered to the session is offered again when it changes (closing one forgets its offers).
    u32 sessions() const { return sessions_; }
    // Leaves: the session closed, the records gone.
    void end();
    // Receives and sends; the session's events, as far as the lobby deals with them. Not while a race owns the session.
    void poll();
    // Why the lobby ended or the last try failed ("" : it did not), once.
    std::string take_error();
    bool closed() const { return closed_; } // the session ended by itself (its reason in take_error)

    // The members by the program's index (the host first), and ours.
    int count() const { return int(session_.players().size()); }
    int my_index() const;
    u8 id_of(int index) const;
    const Member& member(int index) const; // an empty record for a member not heard from
    const Member& host_member() const { return member(0); }
    std::string name(int index) const; // its account name, else the session's
    bool heard(int index) const;       // its record arrived, of this version
    const Member& mine() const { return mine_; }
    // Changes our record (sent when it differs).
    void change(const std::function<void(Member&)>& f);
    // The records changed since the last call (raceMenuChanged 0x1F7520).
    bool changed();

    // The program's conditions.
    u32 game_time() const;         // the host's clock, ms (0x4FB1E8)
    bool all_connected() const;    // 0x1F7460
    int style_count(const std::string& style) const; // 0x1F6D60
    bool menus_ended() const;      // raceMenuForceEnd 0x1F6AC0: somebody ended this round's menus
    void enter_sync();             // enterNetSync: our barrier of this round, our part of the last race's menus forgotten
    bool synced() const;           // netSync 0x1F75C8: every member entered it
    u16 round() const { return host_member().round; }
    bool lost() const { return closed_ || (alone_ && host()); } // isDisconnected, isClientDisconnected

    // The host, its menus done: loads the race once every player's are (sequence 8 and a car), and not while one of their
    // cars cannot race. `waiting_for` says what it waits for.
    void want_race(const std::string& course) { wanted_ = course; }
    std::string waiting_for();
    // The host's CPU cars, pole first, `place` of them ahead of the players; sent to everyone (the host's call alone does
    // anything). What everyone sees of them, and why one cannot race on this machine ("" : it can).
    void set_cpu(std::vector<CpuCar> cars, int place);
    const std::vector<CpuCar>& cpu() const { return cpu_; }
    int cpu_place() const;
    std::string cpu_problem(int k);
    // A player whose game is too old for the CPU cars there are ("" : none).
    std::string too_old_for_cpu() const;
    // The disc's side (net/car_choice.h), set by whoever has the disc: a car's digest, why a car cannot race here ("" : it
    // can), and its equipment as raced on a course.
    std::function<u64(const CarChoice&)> digest_car;
    std::function<std::string(const CarChoice&, const LobbyLimits&)> check_car;
    std::function<std::optional<sim::Equipment>(const CarChoice&, const std::string& course)> build_car;
    // The car's tire kinds on a paved course, front and rear (-1: none), and the kinds it can be put on (CarBuilder's).
    std::function<std::array<int, 2>(const CarChoice&)> tires_of;
    std::function<std::vector<int>(const CarChoice&)> tire_choices;
    // Whether a course puts every car on its own tires (dirt, snow): the host's tire rule has no say there.
    std::function<bool(const std::string& course)> loose_course;
    // The host's limits on the course it has chosen.
    LobbyLimits limits() const;
    std::string car_problem(int index); // ("" : none, or it has no car yet)
    // Mod cars (formats/db/mod_cars.h, net/mod_car_package.h), set by whoever has the disc: `describe_car` fills our car's
    // package and donor (and offers the package to the session) as our record changes; `wants_package` says whether a car
    // received is one to fetch (this disc lacks it and has its donor); `on_package` takes a package fetched (its hash, the
    // car, who sent it) and returns "" when it is installed, else why not.
    std::function<void(CarChoice&)> describe_car;
    std::function<ModSources(const Member&)> describe_sources;
    // After the installer has succeeded, irrespective of the chosen transfer route.
    std::function<void(PackageKind, const std::string& hash, const std::string& label, gt3r::gb::Source)> remember_source;
    std::function<bool(const CarChoice&)> wants_package;
    std::function<std::string(const std::string& hash, const Bytes& blob, const CarChoice&, const std::string& from)> on_package;
    // Optional wheel offers in the car record. Both missing rims share one decision.
    std::function<void(CarChoice&)> describe_wheels;
    std::function<bool(const std::string&)> wants_wheel;
    std::function<std::string(const gt3r::game::WheelOffer&, const Bytes&, const std::string& from)> on_wheel;
    // Liveries (race/car_liveries.h, the engine's game/livery_package.h), set by whoever has the disc: `wants_livery` says
    // whether another player's car wears one to fetch (this machine has the car and not the livery, and takes others'
    // liveries); `on_livery` takes a livery's package fetched as on_package does; `local_paint` is a car's paint choice on
    // this machine (the livery's place in the car's paints when it is here; none: the paint sent). `ask_liveries`: each is
    // offered first (offers()) while `ask_downloads` holds, else fetched at once. A car whose livery is not here shows the
    // livery's paint.
    std::function<bool(const CarChoice&)> wants_livery;
    std::function<std::string(const std::string& hash, const Bytes& blob, const CarChoice&, const std::string& from)> on_livery;
    std::function<u8(const CarChoice&)> local_paint;
    bool ask_liveries = true;
    u8 paint_here(const CarChoice& c) const { return local_paint ? local_paint(c) : c.paint; }
    // A car's name, for the CPU cars in the race (none: its label).
    std::function<std::string(const std::string& label)> car_name;
    // Other players' mod cars this machine lacks and could fetch. With `ask_downloads` the lobby waits for the player's word on
    // each (offers(), once each; then accept or decline), and a car not here, or whose files did not come, races as a stand-in: its donor as
    // sold. Without it every package is fetched at once and its car races only when installed.
    bool ask_downloads = false;
    struct Offer {
        std::string hash, from;
        CarChoice car;
        bool livery = false; // the livery the car wears, not the car
        gt3r::game::WheelOffers wheels{};
        gt3r::gb::Source source{};
        bool peer = true;
    };
    std::vector<Offer> offers(bool request_wheels = false);
    void accept(const std::string& hash);
    void decline(const std::string& hash);
    struct Fetching {
        std::string hash, from, label;
        u32 received = 0, total = 0;
        bool livery = false;
    };
    std::vector<Fetching> fetching() const; // on their way now
    // What became of a package ("Installed ...", or why not), oldest first.
    struct Fetched {
        std::string label, from, why; // `why` "": installed
        bool livery = false, wheel = false;
    };
    std::vector<Fetched> take_fetched() { return std::exchange(fetched_, {}); }
    bool stand_in(u8 owner, const CarChoice& c) const; // a mod car not here, its donor is
    // Each event of the session the lobby read, after the lobby dealt with it (the app's lobby page shows them).
    std::function<void(const gt3r::net::Event&)> observe;
    // The race the host loaded, once: every machine's car by its record. The race owns the session from here; end_race
    // after it.
    std::optional<OnlineRace> take_race();
    // The race is over: the host takes everyone back (Session::lobby), a new round.
    void end_race();
    bool racing() const { return racing_; }

    // The host records classified finishers, including CPU cars, for the next round.
    void note_result(std::vector<u8> ids) { last_result_ = std::move(ids); }
    // The same effective order for the preview and the race, even with older guests.
    std::vector<u8> grid_for_race() const;
    // A player whose game is too old for an order of the grid ("" : none): the race then starts as the players joined.
    std::string too_old_for_grid() const;

private:
    std::vector<u8> default_grid() const;
    void update_grid();
    void publish();
    void refresh(); // the others' records out of the session's car info
    void on_event(const gt3r::net::Event& e);

    gt3r::net::Session& session_;
    Member mine_;
    std::map<u8, Member> members_;
    std::map<u8, Bytes> seen_;
    std::optional<std::string> wanted_;
    std::optional<OnlineRace> race_;
    std::string error_;
    std::map<Bytes, std::string> problems_; // car_problem's, by the record (kept: the check builds the car)
    // The packages of the others' cars and liveries this machine lacks, by hash.
    struct Package {
        enum class State { Offered, Waiting, Fetching, Installed, Failed, Declined } state = State::Offered;
        std::string why, from;
        u8 player = 0;
        CarChoice car;
        bool livery = false;
        gt3r::game::WheelOffer wheel{};
        gt3r::gb::Source source{};
        std::string label() const {
            if (!wheel.hash.empty()) return "wheel " + wheel.label;
            return livery ? from + "'s livery" : car.label;
        }
    };
    std::map<std::string, Package> packages_;
    std::vector<Fetched> fetched_;
    std::vector<CpuCar> cpu_;
    void fetch_packages();
    void request(const std::string& hash);
    void package_done(const std::string& hash, const std::string& failed);
    void read_cpu(); // a guest: the host's CPU cars out of the session
    LobbyLimits problems_for_;
    u64 version_ = 0, version_seen_ = 0;
    u32 sessions_ = 0;
    std::vector<u8> last_result_;
    u16 next_round_ = 0; // after a race: the round it leads to (the host's word of it may still be on its way)
    bool closed_ = false, alone_ = false, racing_ = false, begun_ = false;
};

// The lobby the menus, the pages and the race share (its session: gt3r::net::online()).
Lobby& lobby();

} // namespace gt4r::net
