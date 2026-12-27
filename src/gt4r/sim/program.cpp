#include "gt4r/sim/program.h"

#include "gt4r/sim/program_prologue.h"
#include "gt4r/sim/program_tables_prologue.h"

#include "base/log.h"
#include "disc/core_image.h"
#include "gt4r/disc/disc.h"

#include <atomic>
#include <exception>
#include <map>
#include <mutex>
#include <set>

namespace gt4r::sim {

namespace {

const TableCheck kNoCheck;
constexpr const char* kPrologue = "Gran Turismo 4 Prologue's program, whose own tables serve";

// Each disc program's check, made once (by the image it was made of).
std::shared_ptr<const TableCheck> checked(const std::shared_ptr<const gt3r::CoreImage>& core) {
    static std::mutex m;
    static std::map<const gt3r::CoreImage*, std::pair<std::weak_ptr<const gt3r::CoreImage>, std::shared_ptr<const TableCheck>>> done;
    std::lock_guard<std::mutex> lock(m);
    for (auto it = done.begin(); it != done.end();) it = it->second.first.expired() ? done.erase(it) : std::next(it);
    auto& slot = done[core.get()];
    if (slot.second && !slot.first.expired()) return slot.second;
    auto c = std::make_shared<const TableCheck>(check_tables(core->program, core->load_address));
    for (const std::string& line : c->lines()) {
        if (c->differ() || c->not_found()) LOG_WARN("Program tables: %s", line.c_str());
        else LOG_INFO("Program tables: %s", line.c_str());
    }
    slot = {core, c};
    return c;
}

// The image as a Prologue build: looked for once per image (the search reads the whole
// program several times over, and a race's load asks for the program at every step).
PrologueProgram prologue_build(const std::shared_ptr<const gt3r::CoreImage>& core) {
    static std::mutex m;
    static std::map<const gt3r::CoreImage*, std::pair<std::weak_ptr<const gt3r::CoreImage>, PrologueProgram>> done;
    std::lock_guard<std::mutex> lock(m);
    for (auto it = done.begin(); it != done.end();) it = it->second.first.expired() ? done.erase(it) : std::next(it);
    if (const auto it = done.find(core.get()); it != done.end()) return it->second.second;
    const PrologueProgram build = PrologueProgram::locate(core->program, core->load_address);
    done[core.get()] = {core, build};
    return build;
}

// A release's values read from each disc program, once (by the image they were read from).
std::shared_ptr<const ReleaseValues> values_of(const std::shared_ptr<const gt3r::CoreImage>& core, Release r) {
    static std::mutex m;
    static std::map<const gt3r::CoreImage*, std::pair<std::weak_ptr<const gt3r::CoreImage>, std::shared_ptr<const ReleaseValues>>> done;
    std::lock_guard<std::mutex> lock(m);
    for (auto it = done.begin(); it != done.end();) it = it->second.first.expired() ? done.erase(it) : std::next(it);
    auto& slot = done[core.get()];
    if (slot.second && !slot.first.expired()) return slot.second;
    auto v = release_values(r, core->program, core->load_address);
    if (v) LOG_INFO("Program tables: %s's own values read from its program: %zu bytes, %zu unlike SCUS-97328 v1.01's", release_name(r), v->read, v->own);
    slot = {core, v};
    return v;
}

// A Prologue disc's program against Prologue's tables, once per image (logged).
void prologue_checked(const std::shared_ptr<const gt3r::CoreImage>& core, const PrologueProgram& build) {
    static std::mutex m;
    static std::map<const gt3r::CoreImage*, std::weak_ptr<const gt3r::CoreImage>> done;
    std::lock_guard<std::mutex> lock(m);
    auto& slot = done[core.get()];
    if (!slot.expired()) return;
    slot = core;
    const TableCheck c = check_prologue_tables(core->program, core->load_address, build);
    for (const TableCheck::Row& r : c.rows)
        if (!r.found) LOG_WARN("Prologue's tables: %s (0x%06X in SCPS-15055 v1.01): not placed in this program; ours serve", r.table->what, r.table->address);
        else if (r.differing)
            LOG_WARN("Prologue's tables: %s (0x%06X): %u of %zu bytes unlike ours, the first at +0x%X; ours serve", r.table->what, r.table->address, r.differing,
                     r.table->bytes.size(), r.first_differing);
    const size_t equal = c.rows.size() - c.differ() - c.not_found();
    if (equal == c.rows.size()) LOG_INFO("Prologue's tables: %zu of %zu equal to the disc's program", equal, c.rows.size());
    else LOG_WARN("Prologue's tables: %zu of %zu equal to the disc's program, %zu differ, %zu not placed", equal, c.rows.size(), c.differ(), c.not_found());
}

} // namespace

Program Program::from_image(Bytes image, u32 load_address) {
    auto core = std::make_shared<gt3r::CoreImage>();
    core->program = std::move(image), core->load_address = load_address;
    Program p;
    p.core_ = std::move(core);
    p.base_ = p.core_->load_address;
    if (const PrologueProgram build = PrologueProgram::locate(p); build.recognized()) {
        p.issue_ = kPrologue;
        p.scaj20066_ = build.build() == PrologueProgram::Build::Scaj20066;
        return p;
    }
    p.known_ = reference_build(p.image(), p.base_);
    p.issue_ = p.known_ ? "" : "the image is not SCUS-97328 v1.01's program";
    return p;
}

Program Program::from_core(std::shared_ptr<const gt3r::CoreImage> core) { return from_core(std::move(core), false); }

Program Program::from_core(std::shared_ptr<const gt3r::CoreImage> core, bool prologue_disc) {
    Program p;
    p.core_ = std::move(core);
    p.base_ = p.core_->load_address;
    const PrologueProgram build = prologue_build(p.core_);
    if (build.recognized()) {
        p.issue_ = kPrologue;
        p.prologue_ = true;
        p.scaj20066_ = build.build() == PrologueProgram::Build::Scaj20066;
        prologue_checked(p.core_, build);
        return p;
    }
    if (prologue_disc) { // (never Gran Turismo 4's tables, nor the shared engine's, for a Prologue build not placed: Prologue's)
        p.issue_ = "a Gran Turismo 4 Prologue build whose tables are not placed";
        p.prologue_ = true;
        prologue_checked(p.core_, build);
        return p;
    }
    p.known_ = p.ours_ = true;
    p.issue_ = "";
    p.check_ = checked(p.core_);
    p.release_known_ = p.check_->release.has_value();
    p.release_ = p.check_->release.value_or(Release::Us);
    if (p.release_known_) p.values_ = values_of(p.core_, p.release_);
    return p;
}

Program Program::load(Disc& disc) {
    try {
        Program p = from_core(disc.program_image(), disc.info().game == Game::Prologue);
        p.spec_ii_ = disc.info().mod == DiscMod::SpecII;
        return p;
    } catch (const std::exception& e) {
        Program p;
        p.issue_ = std::string("the disc's program cannot be read: ") + e.what();
        return p;
    }
}

const TableCheck& Program::check() const { return check_ ? *check_ : kNoCheck; }

u8 Program::b(u32 addr) const {
    if (ours_) {
        if (const ProgramTable* t = values_ ? values_->table_at(addr) : gt4_table_at(addr, release_)) return t->bytes[addr - t->address];
        if (core_ && addr >= base_ && addr - base_ < core_->program.size()) {
            static std::atomic<int> told{0};
            if (told.fetch_add(1) < 8) LOG_WARN("Program tables: a read at 0x%06X, outside Gran Turismo 4's tables (0)", addr);
        }
        return 0;
    }
    if (prologue_) {
        if (const ProgramTable* t = prologue_table_at(addr)) return t->bytes[addr - t->address];
        static std::mutex m; // (each 256 bytes read outside them told once, at most 64)
        static std::set<u32> told;
        std::lock_guard<std::mutex> lock(m);
        if (told.size() < 64 && told.insert(addr >> 8).second) LOG_WARN("Prologue's tables: a read at 0x%06X, outside them (the image's)", addr);
    }
    if (scaj20066_) addr = PrologueProgram::at(PrologueProgram::Build::Scaj20066, addr);
    if (!core_ || addr < base_ || addr - base_ >= core_->program.size()) return 0;
    return core_->program[addr - base_];
}

} // namespace gt4r::sim
