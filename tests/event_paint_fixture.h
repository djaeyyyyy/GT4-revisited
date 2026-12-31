#pragma once

#include "race/custom_paints.h"
#include "formats/texture_pack.h"

// A folder ID travels with the opponent, no matter where it is placed in
// the lineup or which other packs happen to be installed on this machine.
namespace {
struct EventPaintFixture {
    std::shared_ptr<const gt3r::race::CustomPaints> before = gt3r::race::custom_paints();
    ~EventPaintFixture() { gt3r::race::set_custom_paints(before); }
    void install(int count, std::vector<std::string> ids) {
        auto paints = std::make_shared<gt3r::race::CustomPaints>();
        paints->add_model("civic_sir2_92", std::vector<gt3r::u32>(size_t(count), 0xAABBCCu));
        for (const auto& id : ids) {
            gt3r::race::CustomPaint p;
            p.model = "civic_sir2_92", p.id = "team/" + id, p.file = id + "/livery.ini", p.mod = "team", p.name = id;
            p.pictures = std::make_shared<gt3r::texture_pack::Pack>();
            p.finish = id == "red" ? 1 : 0, p.colour = false;
            CHECK(paints->add(std::move(p)));
        }
        gt3r::race::set_custom_paints(paints);
    }
};
} // namespace
