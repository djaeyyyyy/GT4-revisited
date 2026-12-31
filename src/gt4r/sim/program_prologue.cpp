#include "gt4r/sim/program_prologue.h"

#include "gt4r/sim/program.h"
#include "sim/exact/program_locate.h"

#include <atomic>
#include <map>
#include <mutex>

namespace gt4r::sim {

namespace {

namespace ex = gt3r::sim::exact;
using T = ex::ProgramData::Table;

// Prologue's routines by the hash of their code with what moves between builds masked
// (program_locate.h), their length in instructions, and where SCPS-15055 v1.01 and
// SCAJ-20066 v1.00 have them.
struct Routine {
    const char* what;
    u64 hash;
    u32 words;
    u32 address[2];
};
constexpr Routine kRoutines[] = {
    {"the car spec builder (Gran Turismo 3's spec)", 0xeddea1d3d2f80984ull, 310, {0x404620, 0x32B1F0}},
    {"  its chassis helper", 0xc99099db52f39217ull, 27, {0x404CC8, 0x32B898}},
    {"  its engine helper", 0x50d8261453ac5305ull, 80, {0x404D38, 0x32B908}},
    {"the database's loader (specdb/GT4_PROLOGUE1000)", 0xe2904343275a6171ull, 203, {0x4070E0, 0x32DCB0}},
    {"a part's row by its id", 0x2b547f42bd3b6366ull, 12, {0x407520, 0x32E0F0}},
};

// The stretches of v1.01's data that SCAJ-20066 v1.00 has too, and how much earlier.
struct Stretch {
    u32 from, to, earlier;
};
constexpr Stretch kScaj20066[] = {
    {0x5031D8, 0x506720, 0xDFA70}, // the tables, the license names
    {0x55CAD0, 0x55CAE0, 0xE4970}, // the pass codes' key
    {0x56FE40, 0x56FE88, 0xF3828}, // the texts the static block points at
    {0x5711C0, 0x5713F4, 0xF3830}, // the race display's
    {0x571C78, 0x573A98, 0xF3820}, // the spec's defaults, the texts of the licenses and the stock tires
    {0x7151A8, 0x715208, 0x102BF0}, // (memory, not in the image: the hybrid's tables point at it)
};

std::atomic<u32> g_searches{0};

} // namespace

const std::vector<PrologueProgram::TablePlace>& PrologueProgram::tables() {
    static const std::vector<TablePlace> k = {
        {T::Static, 0, 0x120, 0x503208, "0x3764E0, 0x3B3748, 0x3B57D8 and 23 more"},
        {T::DriverSets, 0, 0x60, 0x5065B0, "0x427424"},
        {T::LineOrder, 0, 8, 0x5066E8, "0x429340"},
        {T::SpecCurves, 0, 0x10, 0x571C78, "0x3B3CA0"},
        {T::SpecCurves, 0x10, 0x0E, 0x503E18, "0x3B3E9C"},
        {T::SpecCurveB, 0, 0x0E, 0x503E18, "0x3B3E9C"},
        {T::SpecSurfaceClass, 0, 16, 0x571C88, "0x3B3DDC"},
        {T::LsdTypes, 0, 8, 0x504AD0, "0x3DF0E0"},
        {T::MachineSectors, 0, 16, 0x503E68, "0x3B511C"},
        {T::EffectParams, 0, 11 * 8, 0x503EA0, "0x3B98A8"},
        {T::Effects, 0, 0x210, 0x504B08, "0x3CAE00"},
    };
    return k;
}

PrologueProgram PrologueProgram::locate(ByteSpan image, u32 load_address) {
    g_searches.fetch_add(1, std::memory_order_relaxed);
    PrologueProgram p;
    const ex::CodeIndex index(image, load_address, 0);
    bool in[2] = {true, true};
    for (const Routine& r : kRoutines) {
        const std::vector<u32> at = index.find(r.hash, r.words);
        const u32 found = at.size() == 1 ? at[0] : 0;
        p.places_.push_back({r.what, found, found ? "its code" : "not found"});
        for (int b = 0; b < 2; ++b) in[b] &= found == r.address[b];
    }
    p.recognized_ = in[0] || in[1];
    p.build_ = in[1] ? Build::Scaj20066 : Build::Scps15055;
    return p;
}

const char* PrologueProgram::build_name() const { return build_ == Build::Scaj20066 ? "SCAJ-20066 v1.00" : "SCPS-15055 v1.01"; }

u32 PrologueProgram::at(Build build, u32 address) {
    if (build == Build::Scps15055) return address;
    for (const Stretch& s : kScaj20066)
        if (address >= s.from && address < s.to) return address - s.earlier;
    return 0;
}

std::shared_ptr<const PrologueProgram> PrologueProgram::of(const std::shared_ptr<const gt3r::CoreImage>& image) {
    // By the image's owner, not its address: an entry is its image's alone, also when a later image takes the address.
    static std::mutex m;
    static std::map<std::weak_ptr<const gt3r::CoreImage>, std::shared_ptr<const PrologueProgram>, std::owner_less<>> found;
    std::lock_guard<std::mutex> lock(m);
    if (const auto it = found.find(image); it != found.end()) return it->second;
    std::erase_if(found, [](const auto& e) { return e.first.expired(); });
    auto build = std::make_shared<const PrologueProgram>(locate(image->program, image->load_address));
    found.emplace(image, build);
    return build;
}

PrologueProgram PrologueProgram::locate(const Program& program) { return program.prologue_build() ? *program.prologue_build() : PrologueProgram{}; }

u32 PrologueProgram::searches() { return g_searches.load(std::memory_order_relaxed); }

bool PrologueProgram::apply(const Program& program, ex::ProgramData& d) const {
    if (!recognized_) return false;
    for (const TablePlace& t : tables())
        for (u32 i = 0; i < t.size; ++i) d.poke(t.table, t.offset + i, program.b(t.address + i));
    return true;
}

} // namespace gt4r::sim
