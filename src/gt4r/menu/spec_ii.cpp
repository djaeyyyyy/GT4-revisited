#include "gt4r/menu/spec_ii.h"

#include "gt4r/menu/game_internal.h"
#include "gt4r/menu/runtime.h"

namespace gt4r::menu {

using script::Args;
using script::Value;
using script::Vm;

bool is_spec_ii(Runtime& rt) { return rt.reader()("projects/specii/DiscountData.adc").has_value(); }

void install_spec_ii(Runtime& rt, Object& game) {
    if (!is_spec_ii(rt)) return;
    SpecIISwitches* s = &rt.game().spec_ii;
    // The views' switches read the count of arguments alone (0x68C2E0, 0x68C340, 0x68C3A0, 0x68C400, 0x68C234): any is on, none off.
    const auto by_count = [&game](const char* name, bool* to) {
        game.method(name, [to](Vm&, const Value&, Args a) {
            *to = !a.empty();
            return Value{};
        });
    };
    by_count("toggleBonnetCam", &s->bonnet_view), by_count("toggleInteriorCam", &s->interior_view);
    by_count("toggleRaisedCam", &s->raised_view), by_count("toggleRoofCam", &s->roof_view);
    by_count("toggleGT3Cam", &s->loose_chase);
    game.method("toggleTriggerSensitivity", [s](Vm&, const Value&, Args a) { // 0x68BF20
        s->trigger_pressure = arg_int(a, 0) > 0;
        return Value{};
    });
    game.method("toggleGaugeMode", [s](Vm&, const Value&, Args a) { // 0x68C030: any other value changes nothing
        if (const int mode = arg_int(a, 0); mode >= -1 && mode <= 1) s->gauges = SpecIISwitches::Gauges(mode);
        return Value{};
    });
    game.method("setTransmissionVolume", [s](Vm&, const Value&, Args a) { // 0x68C124: the same
        if (const int level = arg_int(a, 0); level >= 0 && level <= 3) s->transmission_volume = level;
        return Value{};
    });
    game.method("overrideLaps", [s](Vm&, const Value&, Args a) { // 0x68B978: without an argument, the laps last given
        if (a.empty()) return Value::integer(s->laps);
        s->laps = arg_int(a, 0);
        return Value{};
    });
    game.method("toggleMultiCategoryAI", [s](Vm&, const Value&, Args a) { // 0x68BA98
        if (!a.empty()) s->any_category = arg_int(a, 0) != 0;
        return Value{};
    });
}

} // namespace gt4r::menu
