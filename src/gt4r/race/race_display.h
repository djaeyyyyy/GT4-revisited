#pragma once

// The race display's numbers: where the game's program puts each element, how it writes a lap
// time, how far the rev bar is lit, where a car is on the course map. The drawing itself is the
// app's (race_hud.h). docs/formats/race_display.md.

#include "formats/tex1.h"
#include "gt4r/base/types.h"

#include <algorithm>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace gt4r::race {

// B-spec's Race Monitor has six rows. Keep the followed car near the middle, filling all six
// even at the front and back. The table and gap strip share this slice of the current race order.
struct MonitorRows {
    static constexpr size_t kCount = 6;
    size_t first = 0; // zero-based place of the first visible car
    std::span<const size_t> cars;
    size_t total = 0;
    bool large() const { return total > kCount; }
};
MonitorRows monitor_rows(std::span<const size_t> order, size_t followed);
// The car's starting grid slot, independent of its current place. A .. Z, AA .. AF.
std::string monitor_letter(int grid);

// The tire diagram's color of a wheel by its wear level (0x3677F8): from a level under -0x3F black, -0x3F
// .. -1 blue turning green, 0 .. 0x1F green turning yellow, 0x20 .. 0x3F yellow turning orange, 0x40 .. 0x7F orange
// turning red.
// 0xBBGGRR.
u32 tire_color(int level);

// An element's place on the display's 640 x 480 canvas, as a row of the program's layout tables
// gives it.
struct DisplayPlace {
    u32 member = 0;  // which element: its offset in the program's display object
    int x = 0, y = 0, w = 0, h = 0; // w, h 0: the picture's own size
    u8 anchor_x = 2, anchor_y = 2;
};

// RaceDisplay::vf9 (0x39B9C8): the opening logo belongs to the picture's bottom right.
inline constexpr DisplayPlace kCourseLogo{0x11B0, 604, 441, 0, 0, 13, 1};

struct DisplayRect {
    float x = 0, y = 0, w = 0, h = 0;
};
// The rectangle of a place for an element w x h large (the place's own size when it has one).
// Anchor bits 0-1: 0 the left (top) edge is at x (y), 1 the right (bottom) edge, 2 the middle.
// On a wide screen (`wide`) a horizontal anchor with bit 2 set moves 96 units to the left, with
// bit 3 as well 96 to the right: the element belongs to that side of the screen.
DisplayRect place_rect(const DisplayPlace& p, float w, float h, bool wide);
// The x the anchor refers to, moved to its side on a wide screen.
float place_x(const DisplayPlace& p, bool wide);
// Ours: how far that move is on the picture shown now (race/game_area.h anchor_push; 96, the program's, until set).
void set_wide_push(float units);
// Ours: two players side by side on a picture wider than 16:9: each half's parts placed as at 16:9 (`set_wide_push(96)`), then those
// in the half's left third moved `units` left, its middle third units / 2 left (each half wider than 16:9's by `units`: they keep to
// the half's left edge, middle and right edge); 0 off.
void set_half_extra(float units);
// Ours, touch screens: the places tied to the right edge in the lower half of the canvas (y >= 240: the meters and their
// small parts) moved `right` units left, those tied to the left edge there `left` units right, clear of the on-screen controls
// (0: where the program puts them). The box each side's places took since the last take_lower_box() (canvas units, as the
// program puts them; w <= 0: none), for working the moves out.
void set_touch_shift(float right, float left);
DisplayRect take_lower_box(bool right_side);

// The frame the display's text is placed on (docs/formats/race_display.md "Where a text lands"): the display's projection
// (0x39BB38: an orthographic one from the canvas' left, right, bottom and top) onto a frame of `width` x `height` pixels.
// `shift_y`: the projection moved that far up (0x39F698: the panel's parts of a stacked half, RaceDisplay + 0x6C, 240).
struct DisplayFrame {
    float left = 0, right = 640, top = 0, bottom = 480;
    int width = 640, height = 448;
    float shift_y = 0;
};
// The one-view display's (RaceDisplay::vf9 0x39BA08): the canvas 0 .. 640, or -106.667 .. 746.667 with the wide flag, over
// 640 x 448. `side`: the canvas beside the 4:3 page on the picture shown (0 or 106.667 the program's two; ours others).
DisplayFrame single_frame(float side);
// A two-player half's (RaceSplitDisplayBase::vf9 0x3A29A0): stacked, the half above (`half` 0: the canvas -10 .. 230) or below
// (0 .. 240) over 640 x 224; side by side, -106.667 .. 320 over 320 x 448.
DisplayFrame stacked_frame(int half, float side);
DisplayFrame side_by_side_frame(float side);
// A place of the canvas on the frame, as 0x44DCC0 takes it: through the projection on VU0 (each product and sum rounded
// toward zero), then x = (ndc x + 1) x width x 0.5, y = (1 - ndc y) x height x 0.5 on the FPU. A whole place can come out a
// hair under its whole pixel (507 -> 506.99997).
struct FramePlace {
    float x = 0, y = 0;
};
FramePlace frame_place(const DisplayFrame& f, float x, float y);
// Where a line of text starts on the frame (0x44E1E0 and the text's own alignment, 0x491220): the place's pixel and line are
// its whole parts; `flags` the pen flags (bits 0-1: 0 from the place, 2 ending at it, 3 centered on it; bits 2-3: 0 the place
// on the baseline, 4 the line's top, 12 its middle). `width` the line's width in frame pixels (its pen, 0x490A98),
// `ascent` and `line_height` the font's (+0x0E, +0x0D), `scale_y` its y scale. x: the first glyph's pen; top: the line's top.
struct TextStart {
    float x = 0;
    int top = 0;
};
TextStart text_start(const DisplayFrame& f, float x, float y, int flags, float width, int ascent, int line_height, float scale_y);
// Frame pixels back to the canvas.
float frame_to_canvas_x(const DisplayFrame& f, float px);
float frame_to_canvas_y(const DisplayFrame& f, float py);

// The elements of the single race, by their numbers in the program's tables.
namespace element {
constexpr u32 kPositionWord = 0x1668, kPosition = 0x1398, kLapWord = 0x1684, kLapCount = 0x1300, kMap = 0x1108;
constexpr u32 kLapTime = 0x15F8, kBestWord = 0x16A0, kBestTime = 0x14A8, kLastWord = 0x16BC, kLastTime = 0x1588;
constexpr u32 kEventLine = 0x17BC, kMessage = 0x252C, kReplaySign = 0x2A6C, kReplayMode = 0x2BBC;
constexpr u32 kTotalTime = 0x1438; // display mode 1: the race's total time (under the word at kBestWord)
// The A-spec points' two lines (RaceDisplay::vf43 0x39C570): rows of their own only in Japan's single-race tables (320, 264 and
// 320, 304: where the other releases' program puts them too).
constexpr u32 kPointsTitle = 0x267C, kPointsLine = 0x27CC;
} // namespace element

struct DisplayLayout {
    std::vector<DisplayPlace> places;
    bool valid() const { return !places.empty(); }
    const DisplayPlace* find(u32 member) const;
};
// The single race's layout from the game's program (the unpacked CORE.GT4, `load_address` its
// first byte's address): the two tables the program applies for a race of the usual kind. They
// are read at the addresses of the release this was read on (SCUS-97328 v1.01; Europe's the same,
// the online test's its own, another build's found by their code) and checked for the tables'
// shape; empty when they are not found or not tables.
DisplayLayout read_single_race_layout(ByteSpan program, u32 load_address);
// The single race's layout with the total time (the tables 0x6A09A8 and 0x6A08F0: "Total Time" and the race's time where the best
// lap is, "Best Lap" and the best lap where the last is), which RaceDisplay::vf34 takes for the race's kind 2 or when the display's
// flag +0x38 is set: a race of 10 laps or more, or one with a time limit (RaceDisplay::vf9 0x39B5F0 .. 0x39B638).
DisplayLayout read_total_race_layout(ByteSpan program, u32 load_address);
// Whether a race shows that layout: `laps` its laps, `limit_ms` its time limit (0 none).
inline bool total_time_display(int laps, s64 limit_ms) { return laps >= 10 || limit_ms != 0; }
// The layout of display mode 1 (the table 0x6A0BA0: the place, laps, map, the lap's time and the
// total time, the message lower): the B-spec race's display here.
DisplayLayout read_mode1_layout(ByteSpan program, u32 load_address);

// A two-player half's layout (RaceSplitDisplayBase: the display's kinds 8 and 9): a view above or below (the table 0x6A0DE0, on a
// canvas 240 high), or one of two side by side (0x6A0FD8, on a canvas 426.667 wide). Empty when the table is not found.
DisplayLayout read_split_layout(ByteSpan program, u32 load_address, bool side_by_side);

// A total time as display mode 1 writes it: H:MM'SS.mmm.
std::string format_total_time(s64 milliseconds);

// A dial's face for a car: the first row of the program's table whose limit is at least the
// car's value (the last row takes any).
struct DialFace {
    float limit = 0;       // the largest dial maximum the face serves
    float min = 0, max = 0; // the needle's range
    std::string picture;   // "rev_8000", "speed_240km"
};
// The rev counter's faces and the speedometer's (in km/h, or with `mph` the mph table's), from
// the same program; empty when the table is not found.
std::vector<DialFace> read_rev_faces(ByteSpan program, u32 load_address);
std::vector<DialFace> read_speed_faces(ByteSpan program, u32 load_address, bool mph);
// The picture of a license test's best time's word: "JP/best" where the program has that name, else "JP/best_time".
std::string license_best_word(ByteSpan program);
const DialFace* pick_face(const std::vector<DialFace>& faces, float value);
// A dial face's picture set from the first of the disc's race display packs that has it (`read`: a file of the disc by its path). The
// faces are number rings, the same in every language, but a language's pack may lack some (Japan's disc has all 13 in JP/ and TW/ alone).
std::optional<Bytes> find_dial_face(const std::function<std::optional<Bytes>(const std::string&)>& read, const std::string& picture);
// A rev counter's dial maximum for a rev limit: the next whole thousand at or above limit - 100.
float rev_dial_maximum(float rev_limit);
// A needle's direction for a value: degrees clockwise on the screen from the +x axis.
float needle_angle(float value, float min, float max, float a0, float a1);
// The driver's panel's boost gauge (RaceOnboardPanel's member 0x964, 54 x 54, its left edge and bottom at the place): right of
// the rev counter, 8 further right while the panel shows the nitrous arc (its flag +0x1C).
DisplayPlace boost_gauge_place(bool nitrous);
// The gap line's horizontal offset from the event line (0x3A0E40, 0x3A1098): 32 units right when
// another car's picture is drawn beside it, 0 (centered under the event line) without one.
inline float event_gap_offset_x(bool has_car_icon) { return has_car_icon ? 32.0f : 0.0f; }
// How far the display draws its panel, the steering picture and the status line above their places (its projection moved up
// by the display + 0x6C, 0x39F698): in display mode 1 (B-spec, the mode word +0x20 = 1) the help strip's height 42 less
// min(0.3 x 42, 12), so 30; else 0 (the setup 0x39BBE0 through 0x3A2270; the online public test's 0x1C1424 through 0x1C8480).
inline float panel_lift(bool display_mode_1) {
    if (!display_mode_1) return 0;
    const float h = 42.0f;
    return h - std::min(h * 0.3f, 12.0f);
}

// A lap time as the display writes it: M'SS.mmm; no time (negative, or past 99 hours):
// -'--.--- with the font's dash (character 0x7F).
std::string format_lap_time(s64 milliseconds);
// A gap under the event line (0x3A1098): the sign (a lead's the font's dash), a space, the time.
std::string format_gap(s64 milliseconds);

// The lit part of the rev bar (0..1): 40 segments, full at the red line / 0.7, so the red line
// is where the bar's red segments begin.
float rev_bar_fraction(float rpm, float red_line);

// The display's blinker (0x3A9608 .. 0x3A9708): a level 0 .. 1 that rises toward 1 while lit and falls toward 0 while out,
// at its own rates. Blinking (`count` not 0: that many periods, -1 for ever) it is lit for the first `duty` of each
// `period` seconds; steady (`count` 0) it is lit while `on`.
struct Blinker {
    float period = 0, duty = 0;     // seconds; the lit share of a period
    float rise = 0, fall = 0;       // levels a second
    float level = 0, phase = 0;
    int count = 0;
    bool on = false;
    Blinker(float period_s, float duty_share, float rise_s, float fall_s);
    void set(int blink_count, bool lit) { count = blink_count, on = lit; }
    void step(float dt);
};
// The suggested gear's blinker (RaceSuggestedGearDisplay 0x3A6FA8): 0.15 s periods lit for a third (0.33), up in 0.02 s and
// out in 0.06 s; the shift lamp's (RaceShiftTimingLampDisplay 0x3A7268): 0.15 s periods lit for a fifth, up in 0.02 s and
// out in 0.15 s.
Blinker suggested_gear_blinker();
Blinker shift_lamp_blinker();
// The hybrid panel's stability lamp (RacePriusPanel 0x3A9D80, +0x22C): 0.2 s periods lit for half, up at once (the program's
// 1 / 0) and out in 0.07 s.
Blinker hybrid_lamp_blinker();
// The wrong-way no-entry sign (RaceDisplay::vf28 0x39D81C, status message 0x228C): 0.2 s periods lit for 0.3 of it, up in
// 0.05 s and out in 0.1 s.
Blinker wrong_way_blinker();

// The opacity of a line that is called up (its fader 0x3A98E8 with no delay, a hold and fades of 0.15 s, stepped by 0x3A9780 a
// 60th of a second a race step): the call's own step fades out, the next ones fade in while the hold counts down (it runs out on
// the step `hold`), then the line fades out. `steps`: race steps since the call (< 0: none yet); `from`: its opacity then.
float called_up_opacity(int steps, int hold, float from = 1);
inline constexpr int kTimesHold = 480; // 8 s less a 60th a step falls below 0 on this one
inline constexpr int kPlaceHold = 171; // 2.85 s
// With the option race_display_config (the display's flags +0x58 bit 10: "Position/Timing Display" off) the place and the Best
// and Last lines show until START and are called up after it: both by START for 8 s (RaceDisplay::vf40 0x3A1488), by each lap
// of the display's car (vf47 0x3A0A78) the times for 8 s and the place for 2.85, by a section's end (vf48 0x3A0C30) the place
// alone for 2.85. Steps since each (< 0: not yet).
struct CalledUp {
    float times = 1, place = 1;
};
CalledUp called_up(int since_start, int since_lap, int since_section);

// Whether a car went back along the course in a step, from its distance before and after it (0x358608: across the line too).
bool went_back(float was, float now, float lap_length);

// Wrong-way detection (0x3C0878, 0x3C0038): true while the car travels backwards along the lap over 5 km/h (1.3888888 m/s)
// with no wall/car contact and not blocked (hold/auto-drive/finished/handover); cleared when moving forward or under 3 km/h
// (0.8333333 m/s).
void step_wrong_way(bool& active, float& prev_v, float cur_v, float lap_length, float speed_mps, u8 contact_kind, bool holding, bool blocked);

// The odometer's figure in the driver's views (RaceDisplay::vf2 0x39E234 into RaceOdometer, six digits): the car's odometer in
// meters as tenths of a mile (160 m each) or of a kilometer (100 m), at most 999,999,999 (0x3434C8), over 10, at most 999,999.
int odometer_figure(u32 meters, bool miles);

// A GS color 0xAABBGGRR with 0x80 as full, as 8-bit RGBA (a tint: 0x80 leaves a picture as it is).
struct Rgba8 {
    u8 r = 255, g = 255, b = 255, a = 255;
};
Rgba8 gs_color(u32 abgr, float opacity = 1);

// The course map (GTCM, course slot 33): a picture of the course and the numbers that put a
// place of the course on it.
struct CourseMap {
    gt3r::Tex1::Image image;
    // A texture pack's picture of it (formats/pcsx2_textures.h), empty when none: drawn in its
    // place at the disc picture's size.
    gt3r::Tex1::Image shown;
    float center_x = 0, center_z = 0; // the course's point at the picture's middle
    float scale = 1;                  // picture pixels per metre
    float rotation = 0;               // degrees
    // The middle of the drawn course in picture pixels (+0x34, +0x36); 0: the picture's (a file without either).
    u16 middle_x = 0, middle_y = 0;
    // Where a box w x h (whole units) shows the map (the Race Monitor's, 0x3BF268): the picture's middle from the box's top
    // left, and the size of a picture pixel, at most 1, with which the drawn course fits.
    struct Fit {
        float x = 0, y = 0, scale = 1;
    };
    Fit fit(float w, float h) const;
    bool valid() const { return image.width > 0 && image.height > 0; }
    // A place of the course in picture pixels from the picture's top left.
    void map(float x, float z, float& px, float& py) const;
    // Empty when the section is not a map or has no picture.
    static CourseMap parse(ByteSpan gtcm);
};

} // namespace gt4r::race
