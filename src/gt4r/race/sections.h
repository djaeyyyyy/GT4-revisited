#pragma once

// A course's split points for the section times ("T1   0'27.247", docs/formats/race_display.md "Messages"):
// the road's (RNW4) first checkpoint list, distances along the lap (Tsukuba: 505.9 and 1072.2 m). The
// lap's step 0x358608 compares each car's distance with its next point (F +0x4B4, the distances by
// 0x3C0098 → 0x395498 → 0x3E6C20) and pushes event 15 with the time (0x359C10).

#include "gt4r/base/types.h"
#include "gt4r/formats/course/runway.h"

#include <optional>
#include <vector>

namespace gt4r::race {

// The race's overall best lap and its section times (race +0x928: 16 section times + lap time at +0x968;
// 0x3C0C60 records each car's current-lap sections via 0x3B6A00, and 0x3C0CC8 -> 0x3BB8C8 replaces the
// race's best when any car completes a faster lap). DynamicsConductorFreePractice (Free Qualify and
// Course Practice: vf19 0x3F5028, vf21 0x3F5150) diffs section and lap crossings against this record,
// with no car picture beside the gap and nothing shown until a lap has been completed.
struct SessionBestLap {
    s64 lap_ms = -1;
    std::vector<s64> sections;
    std::vector<std::vector<s64>> cur_sections;

    void reset() { lap_ms = -1, sections.clear(), cur_sections.clear(); }

    void section_crossed(size_t car, size_t section, s64 ms) {
        if (ms < 0) return;
        if (cur_sections.size() <= car) cur_sections.resize(car + 1);
        auto& cur = cur_sections[car];
        if (cur.size() <= section) cur.resize(section + 1, -1);
        cur[section] = ms;
    }

    std::optional<s64> section_gap(size_t section, s64 ms) const {
        if (lap_ms <= 0 || ms < 0 || section >= sections.size() || sections[section] < 0) return std::nullopt;
        return ms - sections[section];
    }

    std::optional<s64> lap_gap(s64 ms) const {
        if (lap_ms <= 0 || ms <= 0) return std::nullopt;
        return ms - lap_ms;
    }

    bool lap_finished(size_t car, s64 ms) {
        bool improved = false;
        if (ms > 0 && (lap_ms <= 0 || ms < lap_ms)) {
            lap_ms = ms;
            sections = car < cur_sections.size() ? cur_sections[car] : std::vector<s64>{};
            improved = true;
        }
        if (car < cur_sections.size()) cur_sections[car].clear();
        return improved;
    }
};

// The road file's (RNW4, course slot 55) checkpoint list `list` (+0x38 u16 the lists, +0x58 -> {u32 count,
// u32 -> f32[count]} each): its distances; empty without it. Prologue's road (GTRW, slot 28): +0x22 u16 records, +0x24 ->
// 8 bytes each {u16 type (0 the start, 1 the goal, 2 a split point), u16 the list, f32 the distance}: the list's split points.
std::vector<float> road_list(ByteSpan road, size_t list);

// The road's sections (RNW4 +0x54 u16 the count, +0x9C -> 0x20 bytes each): the stretch a license test or
// mission runs on, f32 +0x00 its start and +0x04 its goal, distances along the lap (DynamicsConductor::vf38 /
// vf39 → 0x395528 / 0x395588 take them when the course object's section +0xB0 is set, else the road's +0x18 /
// +0x1C). A race with a goal (1 m .. the lap less 1 m, 0x34C470) ends a car's run of kind 2 where it passes it
// (0x358608 → vf23). ❓ The record's +0x0C and +0x1C.
// +0x18 -> a section's own start places, u16 count at +0x0A (the program's grid place of the section, 0x3952C0:
// road +0x5C's records otherwise; 16 bytes each: the place and its heading).
// +0x10 -> the places of a license test's staff, u16 count at +0x0E (0x395338 / 0x395380; 16 bytes each: x, y, z, heading):
// place 0 the stopping box, place 1 where the men wait during the run (docs/formats/pit_scene.md "The license scene").
// +0x08 u16 the section's own split point lists, +0x14 -> {u32 count, u32 -> f32[count]} each (as the road's +0x38 / +0x58):
// a race on the section takes its split points from these, not the road's (the course object's section set: the base
// conductor's vf43 / vf44, 0x20EC88 / 0x20ECC0 in the online public test's program, ask the section's record when its +0xB8
// is 0 or more); no section on the US, Japanese, online public test's or Spec II disc has any (166 to 169 sections each), so
// a license test or mission run on a section shows no section times.
struct RoadSection {
    float start = 0, goal = 0;
    std::vector<std::vector<float>> splits;
    std::vector<course::Runway::Place> grid;
    std::vector<course::Runway::Place> staff;
};
std::vector<RoadSection> road_sections(ByteSpan rnw4);
// A race's split points: on a section, the section's first list (none without one); else the road's first list (`road`).
std::vector<float> split_points(ByteSpan road, const RoadSection* section);

} // namespace gt4r::race
