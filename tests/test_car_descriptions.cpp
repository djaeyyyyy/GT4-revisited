// The cars' descriptions (docs/formats/menu.md "The cars' descriptions"): MCarData.GetDescriptionID and the MGpb packs
// of texts Gran Turismo mode's pages show in their tool tip.

#include "menu_run_flow.h"

#include "gt4r/menu/image_pack.h"

#include <cstdio>
#include <cstring>

using script::Value;

namespace {

// A gpb2 pack of entries stored as they are (not packed).
Bytes text_pack(const std::vector<std::pair<std::string, std::string>>& entries) {
    Bytes out(0x10 + 16 * entries.size(), 0);
    std::memcpy(out.data(), "gpb2", 4);
    out[0x0C] = u8(entries.size());
    std::vector<u32> names;
    for (const auto& [name, data] : entries) {
        names.push_back(u32(out.size()));
        out.insert(out.end(), name.begin(), name.end());
        out.push_back(0);
    }
    for (size_t i = 0; i < entries.size(); ++i) {
        const u32 at = u32(out.size()), size = u32(entries[i].second.size());
        out.insert(out.end(), entries[i].second.begin(), entries[i].second.end());
        const u32 row[4] = {names[i], at, size, 0};
        std::memcpy(out.data() + 0x10 + 16 * i, row, 16);
    }
    return out;
}

Value call(script::Vm& vm, const Value& f, std::vector<Value> args) { return vm.call(f, args); }

bool valid_utf8(const std::string& s) {
    for (size_t i = 0; i < s.size();) {
        const u8 c = u8(s[i]);
        const size_t n = c < 0x80 ? 1 : c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 0;
        if (n == 0 || i + n > s.size()) return false;
        for (size_t k = 1; k < n; ++k)
            if ((u8(s[i + k]) & 0xC0) != 0x80) return false;
        i += n;
    }
    return true;
}

} // namespace

// An entry's text: up to its first NUL, a character cut off at the end left out.
TEST(menu_image_pack_text) {
    const Bytes file = text_pack({{"00000001", std::string("abc\0junk", 8)}, {"00000002", "x\xE3\x80\x82y\xE3\x80"}, {"00000003", "z"}});
    const menu::ImagePack p = menu::ImagePack::parse(file);
    CHECK(p.entries().size() == 3);
    CHECK(p.text(*p.find("00000001")) == "abc");
    CHECK(p.text(*p.find("00000002")) == "x\xE3\x80\x82y");
    CHECK(p.text(*p.find("00000003")) == "z");
}

// Every Gran Turismo 4 disc with the Japanese pack: a car's description number is its name row's last word (the Audi S4 '98
// 1, the S4 '03 2, the Mitsubishi Eclipse GT '95 and the Eagle Talon ESi '97 both 5; none for a car the database lacks),
// and the pack's entry of that number is the car's text; a number without an entry gives nil.
TEST(disc_menu_car_descriptions) {
    int discs = 0;
    for (const std::unique_ptr<Disc>& d : test::discs()) {
        if (d->info().game != Game::GT4 || !d->volume().find("description/JP/JP_description.gpb")) continue;
        Flow f(*d);
        if (!f.boot_to_title()) continue; // (the European disc's boot asks for a language first)
        ++discs;
        script::Vm& vm = f.rt->vm();
        const Value id = vm.lookup("main::menu::MCarData::GetDescriptionID");
        auto number = [&](const char* car) { return call(vm, id, {Value::string(car)}).as_float(); };
        CHECK(number("s4_98") == 1 && number("s4_03") == 2);
        CHECK(number("eclipse_gt_95") == 5 && number("eagle_talon_esi_97") == 5);
        CHECK(number("no_such_car") == 0);
        const Value pack = call(vm, vm.lookup("main::menu::MGpb"), {Value::string("description/JP/JP_description.gpb")});
        auto get = [&](const char* name) { return call(vm, vm.attribute(pack, "get"), {Value::string(name)}); };
        const std::string s4 = get("00000001").to_string();
        CHECK(s4.rfind("\xE3\x80\x80" "1995", 0) == 0); // (an ideographic space, then the year the A4 came out)
        CHECK(s4.size() > 1000 && valid_utf8(s4));
        CHECK(get("00000000").is_nil() && get("99999999").is_nil());
        // A text the disc cuts inside its last character.
        const std::string cut = get("00000103").to_string();
        CHECK(!cut.empty() && valid_utf8(cut));
        if (d->volume().find("description/KR/KR_description.gpb")) {
            const Value kr = call(vm, vm.lookup("main::menu::MGpb"), {Value::string("description/KR/KR_description.gpb")});
            const Value text = call(vm, vm.attribute(kr, "get"), {Value::string("00000001")});
            CHECK(!text.is_nil() && valid_utf8(text.to_string()));
        }
        // No pack: nothing.
        const Value none = call(vm, vm.lookup("main::menu::MGpb"), {Value::string("description/XX/XX_description.gpb")});
        CHECK(call(vm, vm.attribute(none, "get"), {Value::string("00000001")}).is_nil());
        std::printf("  %s: the S4 '98's description %zu bytes\n", d->info().serial.c_str(), s4.size());
    }
    if (discs == 0) SKIP("needs a Gran Turismo 4 disc (GT4R_DISC)");
}

// Japan's garage: the car's page shows its description in the page's tool tip, locked, so moving the focus keeps it.
TEST(disc_menu_japan_garage_description) {
    Disc* disc = nullptr;
    for (const std::unique_ptr<Disc>& d : test::discs())
        if (d->info().serial.rfind("SCPS_170.01", 0) == 0) disc = d.get();
    if (!disc) SKIP("needs the Japanese Gran Turismo 4 disc (SCPS-17001) in GT4R_DISC");
    Flow f(*disc);
    CHECK(f.gt_mode_with_a_car());
    script::Vm& vm = f.rt->vm();
    const Value garage = vm.attribute(vm.lookup("main::game"), "garage");
    f.map_focus("Home");
    f.press({menu::Key::Accept});
    CHECK(f.page() == "HomeRoot");
    f.focus_on("Garage");
    f.press({menu::Key::Accept});
    f.focus_on("Line0");
    f.press({menu::Key::Accept});
    CHECK(f.page() == "CarViewRoot");
    if (f.page() != "CarViewRoot") return;
    std::shared_ptr<menu::LiveWidget> tip;
    std::function<void(const std::shared_ptr<menu::LiveWidget>&)> find = [&](const std::shared_ptr<menu::LiveWidget>& w) {
        if (w->is("ToolTipFace")) tip = w;
        for (const auto& c : w->children) find(c);
    };
    find(f.rt->current_page()->self());
    CHECK(tip != nullptr);
    if (!tip) return;
    const std::string car = call(vm, vm.attribute(vm.attribute(garage, "riding_car"), "getCarLabel"), {}).to_string();
    const Value number = call(vm, vm.lookup("main::menu::MCarData::GetDescriptionID"), {Value::string(car)});
    const Value pack = call(vm, vm.lookup("main::menu::MGpb"), {Value::string("description/JP/JP_description.gpb")});
    char name[16];
    std::snprintf(name, sizeof name, "%08d", int(number.as_float()));
    const std::string text = call(vm, vm.attribute(pack, "get"), {Value::string(name)}).to_string();
    std::printf("  %s: description %s, %zu bytes\n", car.c_str(), name, text.size());
    CHECK(!text.empty() && tip->data.text("value") == text && tip->data.number("lock") != 0);
    f.press({menu::Key::Left});
    f.press({menu::Key::Right});
    CHECK(tip->data.text("value") == text && f.clean());
}
