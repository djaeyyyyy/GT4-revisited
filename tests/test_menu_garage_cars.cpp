// The garage's car objects (MCarGarage) in a garage of many cars: a page that lists them makes the members of the few it asks
// something of, and a car asked late answers what one asked early does, whatever happened to the garage in between.

#include "menu_run_flow.h"

#include "gt4r/menu/game_internal.h"
#include "gt4r/menu/program_tables.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <functional>
#include <initializer_list>
#include <set>
#include <string>
#include <utility>
#include <vector>

using script::Kind;
using script::Value;

namespace {

// Every MCarGarage a script variable reaches.
std::set<const menu::CarObject*> cars_held(Flow& f) {
    std::set<const menu::CarObject*> cars;
    std::set<const script::Heap*> seen;
    std::function<void(const Value&)> visit = [&](const Value& v) {
        if (!v.p || !seen.insert(v.p.get()).second) return;
        if (const auto* car = dynamic_cast<const menu::CarObject*>(v.p.get())) {
            cars.insert(car);
            return;
        }
        if (const std::vector<Value>* items = v.items())
            for (const Value& item : *items) visit(item);
        if (const auto* m = dynamic_cast<const script::Module*>(v.p.get()))
            for (const auto& [name, cell] : m->members)
                if (cell) visit(cell->value);
        if (const auto* i = dynamic_cast<const script::Instance*>(v.p.get()))
            for (const auto& [name, cell] : i->attributes)
                if (cell) visit(cell->value);
    };
    visit(Value::of(Kind::Module, f.rt->vm().root()));
    return cars;
}

size_t made(const std::set<const menu::CarObject*>& cars) {
    return size_t(std::count_if(cars.begin(), cars.end(), [](const menu::CarObject* c) { return c->members_made(); }));
}

void fill_garage(Flow& f, int cars) {
    script::Vm& vm = f.rt->vm();
    menu::Database& d = menu::natives_of(*f.rt)->db();
    const Value garage = vm.attribute(vm.lookup("game"), "garage");
    for (size_t i = 0; f.rt->game().garage_count() < cars && i < d.cars.size(); ++i) {
        const Value add[2] = {Value::string(d.cars[i * 7 % d.cars.size()].label), Value::integer(0)};
        vm.call(vm.attribute(garage, "addNewCar"), add);
    }
}

Value pickup(Flow& f) {
    script::Vm& vm = f.rt->vm();
    const Value all[3] = {Value::string("all"), Value::string("all"), Value::string("all")};
    return vm.call(vm.attribute(vm.attribute(vm.lookup("game"), "garage"), "pickup"), all);
}

const menu::CarObject& object_of(const Value& car) { return dynamic_cast<const menu::CarObject&>(*car.p); }
bool members_made(const Value& car) { return object_of(car).members_made(); }
std::vector<std::string> members_of(const Value& car) {
    std::vector<std::string> names;
    for (const auto& [name, cell] : dynamic_cast<const menu::Object&>(*car.p).fields) names.push_back(name);
    return names;
}

std::string written(const Value& v) {
    if (const std::vector<Value>* items = v.items()) {
        std::string s = "[";
        for (const Value& item : *items) s += written(item) + " ";
        return s + "]";
    }
    if (const auto* o = v.p ? dynamic_cast<const menu::Object*>(v.p.get()) : nullptr) { // (a paint's color)
        std::string s = "{";
        for (const auto& [name, cell] : o->fields) s += name + "=" + written(o->get(name)) + " ";
        return s + "}";
    }
    return v.to_string();
}

// A method that changes the car (the others are asked by `answers`).
bool writes(const std::string& name) {
    const auto starts = [&name](const char* with) { return name.rfind(with, 0) == 0; };
    return name == "getParts" || !(starts("get") || starts("is") || starts("have") || starts("can") || starts("build"));
}

// All a car answers: each attribute, and each method that only reads, with no argument and for every type of part. Line by line.
std::string answers(Flow& f, const Value& car) {
    script::Vm& vm = f.rt->vm();
    vm.attribute(car, "car_code"); // (its members made)
    std::string s;
    for (const std::string& name : members_of(car)) {
        const Value v = vm.attribute(car, name);
        if (!v.p || v.kind != Kind::Function) {
            s += name + " " + written(v) + "\n";
            continue;
        }
        if (writes(name)) continue;
        s += name + " " + written(vm.call(v, {})) + "\n";
        if (name.find("Parts") == std::string::npos && name.find("Type") == std::string::npos && name.find("Setting") == std::string::npos) continue;
        if (name.find("DTrain") != std::string::npos || name.find("EngineType") != std::string::npos) continue; // (their argument is a format)
        for (int type = 0; type < 32; ++type)
            for (int category = 0; category < 3; ++category) {
                const Value a[2] = {Value::integer(type), Value::integer(category)};
                s += name + " " + std::to_string(type) + " " + std::to_string(category) + " " + written(vm.call(v, a)) + "\n";
            }
    }
    return s;
}

// What a method that writes is given: a car or its label where it takes one, else numbers that go with `i`.
std::vector<Value> arguments_for(Flow& f, const std::string& name, size_t i) {
    menu::Database& d = menu::natives_of(*f.rt)->db();
    if (name == "copyFrom") return {(*pickup(f).items())[0]};
    if (name == "setCarCode") return {Value::string(d.cars[i * 13 % d.cars.size()].label)};
    return {Value::integer(s32(i * 5 % 32)), Value::integer(s32(1 + i % 3)), Value::integer(s32(i % 7))};
}

// The two objects' cars, their own records byte by byte.
bool same_car(const Value& a, const Value& b) {
    const menu::CarHandle &x = *object_of(a).car, &y = *object_of(b).car;
    return x.label == y.label && x.garage_slot == y.garage_slot && x.refers == y.refers && x.power100 == y.power100 && x.torque100 == y.torque100 &&
           x.weight == y.weight && x.day == y.day && x.ride_history == y.ride_history && x.parts == y.parts &&
           x.record().bytes == y.record().bytes;
}

constexpr u64 kPrint = 0xCBF29CE484222325;
u64 print_of(const std::string& s, u64 print) {
    for (const char c : s) print = (print ^ u8(c)) * 0x100000001B3;
    return print;
}

// Cars driven in turn, each tuned and with a distance on it.
void drive_and_wear(Flow& f, std::initializer_list<int> places) {
    script::Vm& vm = f.rt->vm();
    const Value garage = vm.attribute(vm.lookup("game"), "garage");
    for (const int place : places) {
        const Value ride[2] = {Value::integer(place), Value{}};
        vm.call(vm.attribute(garage, "changeRidingCar"), ride);
        const Value car = vm.attribute(garage, "riding_car");
        for (int type : {1, 3, 13, 28}) {
            const Value part[2] = {Value::integer(type), Value::integer(1)};
            vm.call(vm.attribute(car, "getParts"), part), vm.call(vm.attribute(car, "setParts"), part);
        }
        menu::add_distance(menu::natives_of(*f.rt)->db(), object_of(car).car->record(), 9000000.0f * float(place));
    }
}

} // namespace

// The Garage page with sixty cars: each has an object, and members only where the page asked for one (its rows in view); its
// sorts ask for none.
TEST(disc_menu_garage_list_makes_members_of_the_cars_it_shows) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    Flow f(*disc);
    CHECK(f.gt_mode_with_a_car(500000));
    if (f.page() != "TopRoot") return;
    fill_garage(f, 60);
    CHECK(f.rt->game().garage_count() == 60);
    f.map_focus("Home");
    f.press({menu::Key::Accept});
    CHECK(f.focus_on("Garage"));
    f.press({menu::Key::Accept});
    CHECK(f.page() == "GarageRoot");
    f.frames(30);
    std::set<const menu::CarObject*> cars = cars_held(f);
    std::printf("  the page opened: %zu of %zu cars with members\n", made(cars), cars.size());
    CHECK(cars.size() >= 60 && made(cars) >= 1 && made(cars) <= 15);
    CHECK(f.clean());

    // Every order over a list of its own.
    script::Vm& vm = f.rt->vm();
    const Value cls = vm.attribute(vm.lookup("menu"), "MCarGarage");
    for (const char* order : {"sortByPower", "sortByWeight", "sortByPWR", "sortByDate", "sortByRideHistory", "sortByAspiration", "sortByName", "sortByPrice",
                              "sortByYear", "sortByCountry", "sortByTuner", "sortByDriveTrain", "sortByColor"}) {
        const Value list = pickup(f);
        CHECK(list.items() && list.items()->size() == 60);
        if (!list.items()) return;
        for (int ascending : {1, 0}) {
            const Value a[2] = {list, Value::integer(ascending)};
            vm.call(vm.attribute(cls, order), a);
        }
        for (const Value& car : *list.items()) CHECK(!members_made(car));
        // The cars stand in the order of what the scripts are told of them.
        const std::string by = order;
        const char* asks = by == "sortByName" ? "short_name" : by == "sortByAspiration" ? "getAspiration" : by == "sortByDriveTrain" ? "getDTrainType" : nullptr;
        if (!asks) continue;
        std::vector<std::string> keys;
        for (const Value& car : *list.items()) {
            Value v = vm.attribute(car, asks);
            if (v.kind == Kind::Function) v = vm.call(v, {});
            std::string key = v.to_string();
            for (char& c : key) c = char(std::tolower(static_cast<unsigned char>(c)));
            keys.push_back(std::move(key));
        }
        CHECK(std::set<std::string>(keys.begin(), keys.end()).size() > 1);
        CHECK(std::is_sorted(keys.rbegin(), keys.rend()));
    }
    // The cars of one drivetrain: those that say so.
    const Value fr[3] = {Value::string("all"), Value::string("all"), Value::string("FR")};
    const Value front_rear = vm.call(vm.attribute(vm.attribute(vm.lookup("game"), "garage"), "pickup"), fr);
    const Value list = pickup(f);
    size_t say_so = 0;
    for (const Value& car : *list.items()) say_so += vm.call(vm.attribute(car, "getDTrainType"), {}).to_string() == "FR";
    CHECK(front_rear.items() && front_rear.items()->size() == say_so && say_so > 0 && say_so < 60);
    CHECK(f.clean());
}

// Two objects of each car made together, one asked for everything at once, the other only after the garage has changed: both
// say the same. What a listed car says is the car as it was listed; the car driven's object follows the garage's record.
TEST(disc_menu_garage_car_asked_late_answers_the_same) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    Flow f(*disc);
    CHECK(f.gt_mode_with_a_car(500000000));
    if (f.page() != "TopRoot") return;
    fill_garage(f, 12);
    menu::GameState& g = f.rt->game();
    script::Vm& vm = f.rt->vm();
    const Value garage = vm.attribute(vm.lookup("game"), "garage");
    const auto ask = [&](const Value& of, const char* method, std::vector<Value> a) { return vm.call(vm.attribute(of, method), a); };
    const auto n = [](s32 v) { return Value::integer(v); };
    ask(garage, "changeRidingCar", {n(3), Value{}}); // (two cars driven, ten never)
    ask(garage, "changeRidingCar", {n(5), Value{}});

    struct Step {
        const char* what;
        bool listed_stay; // the listed cars say afterwards what they said before (not when an option or the objects themselves change)
        bool driven_stays;
        std::function<void(const std::vector<Value>& objects)> run; // `objects`: both of place 2, both of the car driven
    };
    const std::vector<Step> steps = {
        {"nothing", true, true, [](const auto&) {}},
        {"the car sold", true, true, [&](const auto&) { ask(garage, "delCar", {n(2)}); }},
        {"the car sold, another bought in its place", true, true, [&](const auto&) {
             ask(garage, "delCar", {n(2)});
             ask(garage, "addNewCar", {Value::string(g.garage[4].car), n(1)});
         }},
        {"all listed again and sorted", true, true, [&](const auto&) {
             const Value list = pickup(f);
             ask(vm.attribute(vm.lookup("menu"), "MCarGarage"), "sortByName", {list, n(0)});
         }},
        {"the car driven tuned", true, false, [&](const auto&) {
             const Value car = vm.attribute(garage, "riding_car");
             for (int type : {1, 3, 13, 20, 24, 25}) ask(car, "getParts", {n(type), n(1)}), ask(car, "setParts", {n(type), n(1)});
             ask(car, "setBallastSetting", {n(0), n(50)});
         }},
        {"the car driven raced", true, false, [&](const auto&) {
             menu::CarRecord& r = *g.garage[size_t(g.riding_car)].record;
             menu::add_distance(menu::natives_of(*f.rt)->db(), r, 1234567.0f);
             r.set_condition(3, 0.5f);
             ++g.today;
         }},
        // (An object of the car driven is one of its place: the change leaves both on the car they were made for.)
        {"another car driven", true, true, [&](const auto&) { ask(garage, "changeRidingCar", {n(2), Value{}}); }},
        {"that car as sold in another paint", true, false, [&](const auto&) { ask(garage, "setRidingCar", {n(2), Value::string(g.garage[2].car), n(1)}); }},
        {"other units", false, false, [&](const auto&) { g.options["unit_power"] = std::string("KW"), g.options["unit_torque"] = std::string("FTLB"), g.options["unit_velocity"] = std::string("MPH"); }},
        {"the objects given another place's car", false, false, [&](const std::vector<Value>& objects) {
             for (const Value& o : objects) ask(garage, "popGarageCar", {n(7), o});
         }},
    };
    for (const Step& step : steps) {
        if (!g.garage[2].used) ask(garage, "undelCar", {n(2), n(0)});
        const Value early = pickup(f), late = pickup(f);
        const Value driven_early = vm.attribute(garage, "riding_car"), driven_late = vm.attribute(garage, "riding_car");
        CHECK(early.items() && late.items() && early.items()->size() == late.items()->size() && early.items()->size() >= 11);
        if (!early.items() || !late.items()) return;
        const size_t count = early.items()->size();
        std::vector<std::string> before;
        for (const Value& car : *early.items()) before.push_back(answers(f, car));
        const std::string driven_before = answers(f, driven_early);
        for (const Value& car : *late.items()) CHECK(!members_made(car));
        CHECK(!members_made(driven_late));
        size_t two = 0;
        while (two < count && object_of((*early.items())[two]).car->garage_slot != 2) ++two;
        CHECK(two < count);
        if (two == count) return;
        step.run({(*early.items())[two], (*late.items())[two], driven_early, driven_late});
        CHECK(!members_made((*late.items())[two]) && !members_made(driven_late));
        size_t same = 0, stayed = 0;
        for (size_t i = 0; i < count; ++i) {
            const std::string now = answers(f, (*early.items())[i]);
            same += now == answers(f, (*late.items())[i]);
            stayed += now == before[i];
        }
        const std::string driven_now = answers(f, driven_early);
        const bool driven_same = driven_now == answers(f, driven_late);
        std::printf("  %s: %zu of %zu the same, %zu as listed; the car driven %s, %s\n", step.what, same, count, stayed, driven_same ? "the same" : "DIFFERS",
                    driven_now == driven_before ? "as before" : "changed");
        CHECK(same == count && driven_same);
        CHECK((stayed == count) == step.listed_stay);
        CHECK((driven_now == driven_before) == step.driven_stays);
    }
    CHECK(f.clean());
}

// A car object the menus let go of (the interpreter's end) stays empty: a member asked for then makes none of its own.
TEST(disc_menu_garage_car_let_go_of_has_no_members) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    Flow f(*disc);
    CHECK(f.gt_mode_with_a_car(500000));
    if (f.page() != "TopRoot") return;
    const Value car = (*pickup(f).items())[0];
    car.p->clear();
    f.rt->vm().attribute(car, "car_code");
    const std::vector<std::string> names = members_of(car);
    CHECK(std::find(names.begin(), names.end(), "getCarCode") == names.end());
}

// A car's members made with nothing there to read (a vacant car, no database, no game, no options) are those made with it all in
// place: every member answers and changes the same. So nothing is worked out as they are made, and when they are does not matter.
TEST(disc_menu_garage_car_members_read_nothing_as_they_are_made) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    Flow f(*disc);
    CHECK(f.gt_mode_with_a_car(500000000));
    if (f.page() != "TopRoot") return;
    fill_garage(f, 40);
    script::Vm& vm = f.rt->vm();
    menu::GameNatives& natives = *menu::natives_of(*f.rt);
    menu::GameState& g = f.rt->game();
    drive_and_wear(f, {3, 5, 11, 19});
    const auto make_blank = [&](const Value& car) {
        const auto nothing = std::make_shared<menu::Database>();
        nothing->tried = true, nothing->rt = f.rt.get(), nothing->language = natives.db().language, nothing->wanted = natives.db().wanted;
        const menu::GameState game = g;
        const auto database = std::exchange(natives.database, nothing);
        const menu::CarHandle handle = std::exchange(*object_of(car).car, menu::CarHandle{});
        g = menu::GameState{};
        vm.attribute(car, "car_code");
        g = game, natives.database = database, *object_of(car).car = handle;
        CHECK(members_made(car));
    };
    const Value plain = pickup(f), blank = pickup(f);
    CHECK(plain.items() && blank.items() && plain.items()->size() >= 40 && plain.items()->size() == blank.items()->size());
    if (!plain.items() || !blank.items()) return;
    size_t same = 0, wrote = 0, writers = 0;
    u64 print = kPrint;
    for (size_t i = 0; i < plain.items()->size(); ++i) {
        const Value &p = (*plain.items())[i], &b = (*blank.items())[i];
        vm.attribute(p, "car_code"), make_blank(b);
        CHECK(members_of(p) == members_of(b));
        const std::string said = answers(f, p);
        same += said == answers(f, b);
        print = print_of(said, print);
        // Each that writes, on the two copies alike.
        size_t alike = 0;
        writers = 0;
        for (const std::string& name : members_of(p)) {
            const Value v = vm.attribute(p, name);
            if (v.kind != Kind::Function || !writes(name)) continue;
            ++writers;
            const std::vector<Value> a = arguments_for(f, name, i);
            const std::string wp = written(vm.call(v, a)), wb = written(vm.call(vm.attribute(b, name), a));
            alike += wp == wb && same_car(p, b);
            print = print_of(wp, print);
        }
        for (const char* name : {"car_code", "odometer", "oil", "bodyLife", "dirtiness", "slot", "rideHistory", "name"}) {
            const Value v = std::string(name) == "car_code" ? Value::string(g.garage[(i + 1) % g.garage.size()].car) : Value::number(0.25f * float(i));
            for (const Value* car : {&p, &b}) vm.member(*car, name)->set(vm, v);
        }
        const std::string after = answers(f, p);
        wrote += alike == writers && after == answers(f, b) && same_car(p, b);
        print = print_of(after, print);
    }
    // The car driven: the garage's record through both.
    const Value driven = vm.attribute(vm.attribute(vm.lookup("game"), "garage"), "riding_car"), driven_blank = vm.attribute(vm.attribute(vm.lookup("game"), "garage"), "riding_car");
    make_blank(driven_blank);
    const std::string said = answers(f, driven);
    CHECK(said == answers(f, driven_blank));
    vm.member(driven_blank, "odometer")->set(vm, Value::integer(7654321));
    CHECK(answers(f, driven) == answers(f, driven_blank) && answers(f, driven) != said);
    std::printf("  %zu of %zu cars answer the same, %zu take changes the same (%zu methods that write); %016llx\n", same, plain.items()->size(), wrote, writers,
                static_cast<unsigned long long>(print));
    CHECK(same == plain.items()->size() && wrote == same && writers > 20);
    CHECK(f.clean());
}

// The first thing asked of a car is a member it has not, or a change: the car made late takes it as the one whose members were
// there already does, and has all of its own afterwards.
TEST(disc_menu_garage_car_asked_first_for_what_it_has_not) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    Flow f(*disc);
    CHECK(f.gt_mode_with_a_car(500000));
    if (f.page() != "TopRoot") return;
    script::Vm& vm = f.rt->vm();
    const std::vector<std::pair<const char*, std::function<std::string(const Value&)>>> firsts = {
        {"a name it has not", [&](const Value& car) { return written(vm.attribute(car, "noSuchThing")); }},
        {"a call of it", [&](const Value& car) { return written(vm.call(vm.attribute(car, "noSuchThing"), {})); }},
        {"that name looked for", [&](const Value& car) { return vm.root()->define("held_car", car), written(vm.lookup("held_car::noSuchThing")); }},
        {"its own name looked for", [&](const Value& car) { return vm.root()->define("held_car", car), written(vm.lookup("held_car::short_name")); }},
        {"a new attribute set", [&](const Value& car) { return vm.member(car, "noSuchThing")->set(vm, Value::integer(7)), written(vm.attribute(car, "noSuchThing")); }},
        {"a method replaced", [&](const Value& car) { return vm.member(car, "getDate")->set(vm, Value::integer(9)), written(vm.attribute(car, "getDate")); }},
        {"a name that stays", [&](const Value& car) { return vm.member(car, "short_name")->set(vm, Value::integer(9)), written(vm.attribute(car, "short_name")); }},
    };
    for (const auto& [what, first] : firsts) {
        for (int strict : {0, 1}) { // (names nothing provides stand in, or are nil)
            const bool stand_in = std::exchange(vm.stub_natives, !strict);
            const Value early = (*pickup(f).items())[0], late = (*pickup(f).items())[0];
            vm.attribute(early, "car_code");
            CHECK(members_made(early) && !members_made(late));
            const auto ask = [&, &first = first](const Value& car) {
                const auto uses = vm.stub_uses;
                std::string s;
                try {
                    s = first(car);
                } catch (const script::ScriptError& e) {
                    s = std::string("error ") + e.what();
                }
                for (const auto& [name, times] : vm.stub_uses)
                    if (const auto was = uses.find(name); was == uses.end() || was->second != times) s += " +" + name;
                return s;
            };
            const std::string e = ask(early), l = ask(late);
            const std::vector<std::string> names = members_of(late);
            std::printf("  %s%s: %s; %zu members\n", what, strict ? " (strict)" : "", e.c_str(), names.size());
            CHECK(e == l && members_of(early) == names && names.size() > 130 && answers(f, early) == answers(f, late));
            vm.stub_natives = stand_in;
        }
    }
}

// A long random session with the garage: cars listed, sold, put back, bought, driven, tuned, painted, washed, raced and sorted, the
// units changed and the objects themselves written to, in any order. Every list is taken twice, one's cars asked at once and
// the other's only when their turn comes: the two never differ.
TEST(disc_menu_garage_cars_of_a_random_session_answer_the_same) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    Flow f(*disc);
    CHECK(f.gt_mode_with_a_car(500000000));
    if (f.page() != "TopRoot") return;
    fill_garage(f, 30);
    script::Vm& vm = f.rt->vm();
    menu::GameNatives& natives = *menu::natives_of(*f.rt);
    menu::GameState& g = f.rt->game();
    const Value garage = vm.attribute(vm.lookup("game"), "garage"), cls = vm.attribute(vm.lookup("menu"), "MCarGarage");
    const auto ask = [&](const Value& of, const char* method, std::vector<Value> a) { return vm.call(vm.attribute(of, method), a); };
    const auto n = [](s32 v) { return Value::integer(v); };
    u32 seed = 20261227;
    const auto roll = [&seed](size_t below) { return s32((seed = seed * 1664525u + 1013904223u) >> 8) % s32(below); };

    struct Pair {
        Value early, late;
        bool driven;
    };
    std::vector<Pair> pairs;
    size_t compared = 0, same = 0, late_firsts = 0, sold = 0;
    u64 print = kPrint;
    const auto compare = [&](const Pair& p) {
        late_firsts += !members_made(p.late);
        const std::string a = answers(f, p.early), b = answers(f, p.late);
        ++compared, same += a == b && same_car(p.early, p.late);
        const s32 place = object_of(p.early).car->garage_slot;
        sold += place >= 0 && size_t(place) < g.garage.size() && !g.garage[size_t(place)].used;
        print = print_of(a, print);
    };
    const auto list_twice = [&](const char* train) {
        const std::vector<Value> all = {Value::string("all"), Value::string("all"), Value::string(train)};
        const Value early = ask(garage, "pickup", all), late = ask(garage, "pickup", all);
        for (const Value& car : *early.items()) vm.attribute(car, "car_code");
        for (size_t i = 0; i < early.items()->size(); ++i) pairs.push_back({(*early.items())[i], (*late.items())[i], false});
        const Value driven[2] = {vm.attribute(garage, "riding_car"), vm.attribute(garage, "riding_car")};
        vm.attribute(driven[0], "car_code");
        pairs.push_back({driven[0], driven[1], true});
    };
    list_twice("all");
    for (int step = 0; step < 400; ++step) {
        const s32 place = roll(g.garage.size());
        const Value car = vm.attribute(garage, "riding_car");
        const Pair& pair = pairs[size_t(roll(pairs.size()))];
        switch (roll(16)) {
        case 0: ask(garage, "delCar", {n(place)}); break;
        case 1: ask(garage, "undelCar", {n(place), n(roll(4) == 0)}); break;
        case 2: ask(garage, "addNewCar", {Value::string(natives.db().cars[size_t(roll(natives.db().cars.size()))].label), n(roll(3))}); break;
        case 3: ask(garage, "changeRidingCar", {n(place), Value{}}); break;
        case 4: {
            const s32 type = roll(32), category = roll(4);
            ask(car, "getParts", {n(type), n(category)}), ask(car, "setParts", {n(type), n(category)});
            break;
        }
        case 5: ask(garage, "setRidingCar", {n(place), Value::string(g.garage[size_t(place)].car), n(roll(4))}); break;
        case 6: vm.member(car, "dirtiness")->set(vm, Value::number(0)), ask(car, "replaceOil", {}), ask(car, "refreshBody", {}); break;
        case 7:
            if (g.riding_car >= 0 && g.garage[size_t(g.riding_car)].record) {
                menu::CarRecord& r = *g.garage[size_t(g.riding_car)].record;
                menu::add_distance(natives.db(), r, float(roll(3000000))), r.set_condition(3, float(roll(80)) / 100);
            }
            g.today += u32(roll(3));
            break;
        case 8:
        case 9: { // Sorted or picked out while listed: a list of the late cars.
            static const char* const orders[] = {"sortByPower", "sortByName", "sortByAspiration", "sortByDriveTrain", "sortByColor", "sortByYear"};
            std::vector<Value> late, early;
            for (const Pair& p : pairs) early.push_back(p.early), late.push_back(p.late);
            const Value lists[2] = {Value::array(early), Value::array(late)};
            const char* order = orders[roll(6)];
            const s32 up = roll(2);
            for (const Value& list : lists) ask(cls, order, {list, n(up)});
            bool alike = true;
            for (size_t i = 0; i < pairs.size(); ++i) alike = alike && object_of((*lists[0].items())[i]).car->label == object_of((*lists[1].items())[i]).car->label;
            CHECK(alike);
            break;
        }
        case 10: g.options["unit_power"] = std::string(roll(2) ? "KW" : "HP"), g.options["unit_velocity"] = std::string(roll(2) ? "MPH" : "KMH"); break;
        case 11:
            for (const Value& to : {pair.early, pair.late}) ask(garage, "popGarageCar", {n(place), to});
            break;
        case 12:
        case 13: { // Both written to, one after the other. (What a second change of the car driven answers is its own: one record.)
            const std::vector<std::string> names = members_of(pairs.front().early);
            const std::string& name = names[size_t(roll(names.size()))];
            const std::vector<Value> a = arguments_for(f, name, size_t(roll(1000)));
            if (vm.attribute(pair.early, name).kind != Kind::Function || !writes(name)) break;
            const bool one_record = object_of(pair.early).car->refers;
            const std::string early = written(vm.call(vm.attribute(pair.early, name), a)), late = written(vm.call(vm.attribute(pair.late, name), a));
            CHECK(one_record || early == late);
            break;
        }
        case 14: list_twice(roll(3) ? "all" : "FR"); break;
        case 15: ask(garage, "delAllCarExceptRidingCar", {}), fill_garage(f, 30); break;
        }
        for (int k = 0; k < 2; ++k) compare(pairs[size_t(roll(pairs.size()))]);
        while (pairs.size() > 200) pairs.erase(pairs.begin(), pairs.begin() + 20);
    }
    for (const Pair& p : pairs) compare(p);
    std::printf("  %zu of %zu comparisons the same, %zu of them the first time a car was asked, %zu of a car sold since; %016llx\n", same, compared, late_firsts, sold,
                static_cast<unsigned long long>(print));
    CHECK(same == compared && late_firsts > 100 && sold > 10);
    CHECK(f.clean());
}
