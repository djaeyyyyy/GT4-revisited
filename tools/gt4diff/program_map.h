#pragma once

// The harness names the program's routines, call sites and globals by their SCUS-97328 v1.01 addresses. pa() gives the
// loaded program's own (set_release at boot): v1.01's as they are, SCPS-17001 v1.05's (NTSC-J) through the table
// program_map_jp.inc (US address, Japan's address; made from the function map and the aligned instructions of each
// routine, docs/specs/physics.md "Japan's program in the interpreter"), and the online public test's (SCUS-97436) through
// program_map_beta.inc (physics.md "The releases"). An address with no counterpart throws, naming it.

#include "gt4r/base/types.h"
#include "gt4r/sim/program_tables.h"

namespace gt4r::diff {

// The release the interpreter runs (Us until boot sets it).
void set_release(sim::Release r);
sim::Release running_release();
inline bool japan() { return running_release() == sim::Release::Japan; }

// The running program's address of v1.01 address `us`.
u32 pa(u32 us);
// A v1.01 data address in the running program: its pair, or (the online public test) its place in a stretch of the
// release's tables (sim::release_place); the address itself on v1.01, and on Japan's where it has no pair. Throws where
// the online public test's has none, naming it.
u32 da(u32 us);
// A v1.01 data address in a stretch the running program does not have (the online public test's car globals 0x6205C8 ..
// 0x62085F: the special cars' rows, the two-wheelers' leaning and the pit messages): read as 0.
bool da_absent(u32 us);
// The same, 0 for an address with no counterpart (what needs it is left out).
u32 pa_or_0(u32 us);

// A v1.01 address held as a constant, the running program's where it is used.
struct Pa {
    u32 us;
    constexpr explicit Pa(u32 a) : us(a) {}
    operator u32() const { return pa(us); }
};

// A field of the conductor (DynamicsConductor) by its v1.01 offset: the running program's offset.
u32 cond_off(u32 us);
struct Co {
    u32 us;
    constexpr explicit Co(u32 o) : us(o) {}
    operator u32() const { return cond_off(us); }
};

// A field of a car's record by its v1.01 offset: the running program's (the online public test's: online_layout.h; one
// it has no place for throws, naming it).
u32 car_off(u32 us);
// A field of a car's parameter block by its v1.01 offset: the running program's (one it has no place for throws).
u32 block_off(u32 us);

// The running program's conductor: its size and the place of its initialization in its virtual table (v1.01 +0xE0).
u32 cond_size();
u32 cond_init();
// Car i's record and parameter block in the conductor at `cond` (v1.01: records 0x10A0 apart from +0x6698, blocks 0x1100
// apart from +0x98; the online public test's: 0x4540 from +0x6920, 0x116C from +0xA8).
u32 cond_car(u32 cond, int i);
u32 cond_params(u32 cond, int i);
// Car i's contact record (the collision manager's body, v1.01 conductor +0xDA6C + 0xC, 0x4F0 apart; the online public
// test's +0x218D0 + 0xC, 0x4F4 apart) and a field of it by its v1.01 offset (the online public test's: a word of its own
// first, every member 4 bytes on).
u32 cond_body(u32 cond, int i);
u32 body_off(u32 us);
// A contact record's size (0x4F0; the online public test's 0x4F4: one word more at its start).
u32 body_size();
// A field of the road query's answer (0x3E5A30's record) by its v1.01 offset: the online public test's keeps a word of its
// own at +0x2C, the triangle and cluster (v1.01 +0x2C / +0x2E) 4 bytes later.
u32 hit_off(u32 us);
// A race entry's fields (the race information's list +0x60 -> +0x08): its size, the equipment set-car fills, the
// controller, the start place and who drives (v1.01's words; the online public test's a halfword and a byte), the word
// after the equipment (v1.01 +0x198), the pedal style, the aids' switches (ASM, TCS, active steering, the fourth: v1.01
// words 4 apart, the online public test's bytes) and the 0x20-byte condition block.
struct EntryLayout {
    u32 size, equipment, controller, start, driver;
    bool narrow;
    u32 after_equipment, pedal, aids, aid_stride, condition;
};
EntryLayout entry_layout();
// A field of the course object by its v1.01 offset: the running program's (the online public test's from the driving
// lines' section, v1.01 +0x9C, on 8 bytes later: the lines +0xA4, the driver sets +0xA8, the layout of the sections +0xB8).
u32 course_off(u32 us);

// The program's segments (the interpreter's load_program).
struct Segments {
    u32 text_end, bss_start, bss_end, gp;
};
Segments segments();

} // namespace gt4r::diff
