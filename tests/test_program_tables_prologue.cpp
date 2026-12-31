// Gran Turismo 4 Prologue's program tables as values (sim/program_tables_prologue.h) and the disc's program checked against
// them: the areas byte for byte, the license tests' rules decoded from the program's own code at test time.

#include "test_framework.h"

#include "gt4r/sim/ai/drivers.h"
#include "gt4r/sim/program.h"
#include "gt4r/sim/program_prologue.h"
#include "gt4r/sim/program_tables_prologue.h"
#include "gt4r/sim/race_rules.h"
#include "gt4r/sim/session.h"

#include <cstdio>
#include <thread>

using namespace gt4r;

namespace {

// The word at a program address of the disc's image.
u32 word(const sim::Program& p, u32 a) {
    const ByteSpan im = p.image();
    const u32 o = a - p.base();
    return o + 4 <= im.size() ? u32(im[o]) | u32(im[o + 1]) << 8 | u32(im[o + 2]) << 16 | u32(im[o + 3]) << 24 : 0;
}

// 0x3E1C20's case at `at` as the program runs it: the constants its instructions load and store on the rule block ($t0) up to
// its return (decoded at test time from the disc; nothing of it is kept).
std::array<u8, 0x80> run_case(const sim::Program& p, u32 at) {
    std::array<u8, 0x80> block{};
    std::array<s32, 32> reg{};
    const auto step = [&](u32 w) {
        const u32 op = w >> 26, rs = (w >> 21) & 31, rt = (w >> 16) & 31;
        const gt3r::s16 imm = gt3r::s16(w);
        if (op == 0x09 && rs == 0) reg[rt] = imm;
        else if ((op == 0x28 || op == 0x29) && rs == 8 && imm >= 0 && size_t(imm) + 1 < block.size()) {
            block[size_t(imm)] = u8(reg[rt]);
            if (op == 0x29) block[size_t(imm) + 1] = u8(reg[rt] >> 8);
        }
    };
    for (int n = 0; n < 64; ++n) {
        const u32 w = word(p, at);
        if (w == 0x03E00008) return step(word(p, at + 4)), block;
        if ((w >> 16) == 0x1000) {
            step(word(p, at + 4));
            at = at + 4 + u32(s32(gt3r::s16(w)) * 4);
            continue;
        }
        step(w);
        at += 4;
    }
    return block;
}

// What two searches found is the same.
bool same_build(const sim::PrologueProgram& a, const sim::PrologueProgram& b) {
    bool same = a.recognized() == b.recognized() && a.build() == b.build() && a.places().size() == b.places().size();
    for (size_t k = 0; same && k < a.places().size(); ++k)
        same = a.places()[k].address == b.places()[k].address && std::string(a.places()[k].how) == b.places()[k].how;
    return same;
}

} // namespace

// The areas: in order, none overlapping, every byte reached by its address, pinned by their hash (a change to a value is a
// change of this hash, made on purpose).
TEST(prologue_tables_values) {
    const auto t = sim::prologue_tables();
    size_t bytes = 0;
    for (size_t k = 0; k < t.size(); ++k) {
        bytes += t[k].bytes.size();
        if (k) CHECK(t[k - 1].address + t[k - 1].bytes.size() <= t[k].address);
        CHECK(sim::prologue_table_at(t[k].address) == &t[k]);
        CHECK(sim::prologue_table_at(u32(t[k].address + t[k].bytes.size() - 1)) == &t[k]);
    }
    CHECK(sim::prologue_table_at(0x503207) == nullptr);
    std::printf("  %zu areas, %zu bytes, hash 0x%016llx\n", t.size(), bytes, (unsigned long long)sim::prologue_tables_hash());
    CHECK(sim::prologue_tables_hash() == 0x540bd5ecd1c8fb99ull);
    CHECK(sim::prologue_lesson_rules()[0].speed_cap == 50 && sim::prologue_lesson_rules()[35].mileage == 100);
}

// The disc's program: every area equal to ours at its place, the program served ours, and the license tests' rules and the
// penalty's cap as the program's code makes them.
TEST(disc_prologue_tables_equal_the_disc) {
    Disc* disc = test::prologue_disc();
    if (!disc) SKIP("no Prologue disc");
    const sim::Program p = sim::Program::load(*disc);
    CHECK(p.prologue_values());
    CHECK(sim::PrologueProgram::locate(p).recognized());
    const sim::TableCheck c = sim::check_prologue_tables(p.image(), p.base(), sim::PrologueProgram::locate(p));
    for (const auto& r : c.rows) {
        if (r.differing || !r.found) std::printf("  %s (0x%06X): %s, %u bytes differ\n", r.table->what, r.table->address, r.how, r.differing);
        CHECK(r.found && r.differing == 0);
    }
    std::printf("  %zu areas equal to the disc's\n", c.rows.size());
    for (const sim::ProgramTable& t : sim::prologue_tables())
        for (u32 k = 0; k < t.bytes.size(); ++k) CHECK(p.b(t.address + k) == t.bytes[k]);
    const sim::PrologueProgram build = sim::PrologueProgram::locate(p);
    if (build.build() == sim::PrologueProgram::Build::Scps15055) { // The penalty's cap: 50, the immediate the program loads at 0x3C5B48.
        const u32 w = word(p, 0x3C5B48);
        CHECK((w >> 16) == 0x2403 && (w & 0xFFFF) == sim::kProloguePenaltyCap);
    }
    int equal = 0;
    for (u32 test = 1; test <= 36; ++test) {
        const std::array<u8, 0x80> b = run_case(p, word(p, build.at(0x572CC0) + 4 * (test - 1)));
        const sim::PrologueLessonRule& k = sim::prologue_lesson_rules()[test - 1];
        bool same = b[0x42] == k.speed_cap && b[0x45] == k.mileage;
        for (size_t j = 1; j < 6; ++j)
            same = same && b[0x4E + j] == k.start_speed[j - 1] && gt3r::s16(b[0x54 + 2 * j] | b[0x55 + 2 * j] << 8) == k.start_distance[j - 1];
        equal += same;
        if (!same) std::printf("  test %u's rules differ\n", test);
    }
    std::printf("  %d of 36 license tests' rules as the code makes them\n", equal);
    CHECK(equal == 36);
}

// A program is searched for the Prologue build once, "not recognized" too, whichever thread asks first; a program unpacked
// after another was let go (it may take its address) is searched itself.
TEST(prologue_program_searched_once_made_up) {
    const auto made_up = [] {
        auto image = std::make_shared<gt3r::CoreImage>();
        image->load_address = 0x100000, image->program = Bytes(0x4000);
        return std::shared_ptr<const gt3r::CoreImage>(std::move(image));
    };
    std::shared_ptr<const gt3r::CoreImage> a = made_up(), b = made_up();
    const u32 before = sim::PrologueProgram::searches();
    std::array<std::shared_ptr<const sim::PrologueProgram>, 8> got;
    std::vector<std::thread> threads;
    for (size_t k = 0; k < got.size(); ++k) threads.emplace_back([&, k] { got[k] = sim::PrologueProgram::of(k % 2 ? a : b); });
    for (std::thread& t : threads) t.join();
    CHECK(sim::PrologueProgram::searches() == before + 2);
    for (size_t k = 0; k < got.size(); ++k) CHECK(got[k] && got[k] == got[k % 2] && !got[k]->recognized());
    CHECK(got[0] != got[1]);
    for (u32 k = 1; k <= 4; ++k) {
        a.reset(), a = made_up();
        sim::PrologueProgram::of(a), sim::PrologueProgram::of(b);
        CHECK(sim::PrologueProgram::searches() == before + 2 + k);
    }
    // A Program of bytes keeps its own answer; one without an image is no Prologue build, without a search.
    const sim::Program p = sim::Program::from_image(Bytes(0x4000), 0x100000), q = p;
    const u32 made = sim::PrologueProgram::searches();
    CHECK(!sim::PrologueProgram::locate(p).recognized() && !sim::PrologueProgram::locate(q).recognized());
    CHECK(!sim::PrologueProgram::locate(sim::Program{}).recognized());
    CHECK(sim::PrologueProgram::searches() == made);
}

// Every disc open at once, asked in turn: each program's answer is its own search's, and no more searches are made.
TEST(disc_prologue_program_kept_per_disc) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    std::vector<sim::PrologueProgram> searched;
    for (const auto& d : test::discs()) {
        const std::shared_ptr<const gt3r::CoreImage> image = d->program_image();
        searched.push_back(sim::PrologueProgram::locate(image->program, image->load_address));
        CHECK(searched.back().recognized() == (d->info().game == Game::Prologue));
        sim::PrologueProgram::of(image);
    }
    const u32 before = sim::PrologueProgram::searches();
    for (int turn = 0; turn < 3; ++turn)
        for (size_t k = 0; k < searched.size(); ++k) {
            CHECK(same_build(*sim::PrologueProgram::of(test::discs()[k]->program_image()), searched[k]));
            CHECK(same_build(sim::PrologueProgram::locate(sim::Program::load(*test::discs()[k])), searched[k]));
        }
    CHECK(sim::PrologueProgram::searches() == before);
}

// What a Prologue race makes again at every restart (its session, computer drivers and rules): no search of the program.
TEST(disc_prologue_race_made_again_without_a_search) {
    Disc* disc = test::prologue_disc();
    if (!disc) SKIP("no Prologue disc");
    const sim::Program first = sim::Program::load(*disc);
    const u32 before = sim::PrologueProgram::searches();
    const std::vector<std::string> cars{"impreza_wrc_03", "civic_r_98"};
    const std::vector<size_t> computer{0, 1};
    for (int run = 0; run < 3; ++run) {
        const std::unique_ptr<sim::Session> session = sim::Session::open(*disc, "tsukuba", cars);
        const std::unique_ptr<sim::ai::Field> field = sim::ai::Field::open(*disc, "tsukuba", *session, computer);
        CHECK(session->prologue_rules() && field);
        CHECK(sim::race_rules(Bytes(0x100), sim::Program::load(*disc)).penalty_cap == sim::kProloguePenaltyCap);
    }
    CHECK(sim::PrologueProgram::searches() == before);
}
