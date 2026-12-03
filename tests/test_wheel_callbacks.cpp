// The wheels a car's body draws (docs/formats/model.md "Wheels as the game places them"): the body's program calls
// callback 11 + wheel for each wheel it draws, under the program's matrix there; the two cars of 1886 leave wheels out.

#include "test_framework.h"

#include "gt4r/formats/model/car_model.h"
#include "gt4r/formats/model/mdls.h"

#include <cmath>
#include <cstdio>
#include <map>
#include <string>

using namespace gt4r;

namespace {

bool identity(const std::array<float, 16>& m) {
    for (size_t k = 0; k < 16; ++k)
        if (std::fabs(m[k] - ((k % 5) == 0 ? 1.0f : 0.0f)) > 1e-5f) return false;
    return true;
}

} // namespace

TEST(disc_wheel_callbacks) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    bool ran = false;
    for (const auto& disc : test::discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        ran = true;
        for (const char* folder : {"car/lod", "car/menu"}) {
            // Each body whose program leaves a wheel out or calls one under a matrix of its own: the wheels it draws
            // ('-' for one it does not) and the x of each one's matrix.
            std::map<std::string, std::string> odd;
            size_t bodies = 0;
            for (const std::string& name : disc->volume().list_dir(folder)) {
                if (name.empty() || name.find('.') != std::string::npos || name.back() == '/') continue;
                const gt3r::Volume::Entry* e = disc->volume().find(std::string(folder) + "/" + name);
                if (!e) continue;
                const Bytes f = disc->volume().read(*e);
                if (!car::CarFile::is_car(f)) continue;
                const car::CarFile c = car::CarFile::parse(f);
                if (!c.body) continue;
                ++bodies;
                const mdls::RegisterReads reads = mdls::register_reads(ByteSpan(f).subspan(c.body), 0);
                std::string drawn;
                bool plain = true;
                for (u16 w = 0; w < 4; ++w) {
                    const auto it = reads.callbacks.find(u16(11 + w));
                    if (it == reads.callbacks.end()) {
                        drawn += " -", plain = false;
                        continue;
                    }
                    char text[32];
                    std::snprintf(text, sizeof text, " %u@%.3f", unsigned(w), it->second[12]);
                    drawn += text;
                    plain &= identity(it->second);
                }
                if (!plain) odd[name] = drawn;
            }
            for (const auto& [name, drawn] : odd) std::printf("  %s/%s:%s\n", folder, name.c_str(), drawn.c_str());
            CHECK(bodies > 700);
            // The three-wheelers (the Benz, the Midget: one front wheel, the left's, in the middle, their front tread 0)
            // draw no front right wheel; the Daimler draws its front axle once, as wheel 0 moved by its half track
            // (0.58 m) to the middle.
            const std::map<std::string, std::string> expected = {{"benz0001", " 0@0.000 - 2@0.000 3@0.000"},
                                                                 {"daih0017", " 0@0.000 - 2@0.000 3@0.000"},
                                                                 {"dmlr0001", " 0@0.580 - 2@0.000 3@0.000"}};
            CHECK(odd == expected);
        }
    }
    if (!ran) SKIP("no US disc");
}
