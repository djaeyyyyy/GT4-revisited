#pragma once

// The race display drawn from the disc: the pictures of race_display/gt4/<region>/display.gpb,
// the fonts of font/system.fnt, the words of the race's text table, the course's map, and the
// places the game's program gives each element. docs/formats/race_display.md.

#include "gt4r/app/app.h"
#include "gt4r/race/race_display.h"
#include "gt4r/race/strobe.h"

#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <set>
#include <string>
#include <vector>

namespace gt4r {

// What the display shows this frame.
struct HudState {
    float speed = 0;                  // metres per second
    float rpm = 0, red_line = 7000, rev_dial = 8000; // (rev_dial: the rev counter's maximum, which picks its face)
    float top_speed = 70;             // metres per second: the speedometer's face
    int gear = 1;                     // -1 reverse, 0 neutral
    bool clutch_closed = true;        // the clutch is locked (0x343BE0): the gear's digit in full, else at half
    std::array<int, 3> signs{}; // the stability aid's, the brake's and the oil's signs: 0 out, 1 half lit, 2 lit, 3 blinking
    float gear_flash = 0;             // 1 as a new gear is taken with the clutch locked, falling to 0 in 0.15 s
    bool stepless = false;            // a stepless gearbox: forward "C"
    bool driver_view = false;         // the car's own views' panel (in-car, roof, bumper), else the small one
    int place = 1;                    // 1 the leader
    int total_cars = 0;               // field size for optional P/N display (e.g. 1/32)
    bool show_position_total = false; // draw "/total" beside place digit
    int lap = 1, laps = 0;            // the lap being driven; the race's laps (0: no count)
    bool no_lap = false;              // no lap count at all
    s64 lap_ms = -1, best_ms = -1, last_ms = -1;
    struct Dot {
        float x = 0, z = 0;
    };
    std::vector<Dot> cars;            // every car's place on the course; the first is the player's
    std::vector<int> letters;         // a network race: each car's letter (0 "A" .. 5 "F", its entry), in place of the dots
    double time = 0;                  // seconds since the race began, for the pulsing marker
    double run_time = 0;              // seconds of the physics' steps (the countdown's too): the hybrid panel's animations
    std::string message;              // the big middle message ("3", "START", "FINISH"); UTF-8
    float message_opacity = 0;
    std::string event;                // the line under the times ("L1/3   1'23.456")
    bool event_notice = false;        // the line is a notice of the race's (shown in a replay with its display off too)
    float event_opacity = 0;
    std::string event_gap;            // a section time's gap to the car ahead at the split ("+0'05.800"), under the line
    float event_gap_opacity = 0;
    int event_gap_car = -1;           // the car the gap is to: its picture beside the gap (-1 none)
    std::string card_title, card_line; // a replay's opening card: the car, its power, tires and the race
    float card_opacity = 0;
    std::string status;               // the status line over the panel ("FULL THROTTLE"); UTF-8
    float status_opacity = 0;
    bool status_red = false;          // (a penalty's seconds)
    bool status_shadow = false;       // drawn over its drop shadow (the status record's flag +0x24: the penalty, pit messages 7 .. 9, 11, 12)
    bool wrong_way = false;           // the wrong-way no-entry sign on status line 0x228C (RaceDisplay::vf28)
    std::string points_title, points_line; // the A-spec points' two lines (0x39C570, 0x39C6D0)
    float points_opacity = 0;
    bool fuel_on = true; // the race counts fuel (its gauge over the chase views)
    bool refuel = false; // the refuel bar (0x2D78), with the fuel and the tank (liters)
    float refuel_fuel = 0, refuel_tank = 0;
    std::string tooltip; // the help strip's line in place of B-spec's (the pit menu's, the refuel bar's); UTF-8
    float logo_opacity = 0;           // a replay's opening: the course's logo at the bottom right
    std::string caption_title, caption_artist; // a replay: the music's caption at the bottom left
    float caption_opacity = 0;
    bool replay = false;              // a replay (its opening card, caption, logo and mode's plate)
    bool replay_display = false;      // the replay's display on (else only the logo)
    std::string mode_text;            // a replay: its playback mode's plate
    float mode_opacity = 0;
    float replay_cover = 0, replay_shown = 1, mini_logo = 1; // a replay's opening: the black over the picture, the display after the card, the small logo after the caption
    bool replay_paused = false;       // a replay held still: "Press SELECT to resume" on a strip
    float opacity = 1;                // of the whole display
    // The panels' smaller parts.
    float lateral_g = 0;              // the G meter's value in g: the sideways push felt (+ right: the point to the right)
    float throttle = 0, brake = 0, clutch = 0; // the pedals, 0..1 (the clutch: how far it is pressed in)
    bool clutch_shown = false;        // a clutch is bound and the gearbox is manual: its bar under the speed
    int suggested_gear = -1;          // the gear the car's driver would take for the corner ahead (-1 none)
    bool suggested_blink = false;     // the driver is braking for it (D +0x41): the suggested gear blinks
    bool shift_lamp = false;          // the engine past the gearbox's up-shift revolutions: the shift lamp blinks
    float trip_m = 0;                 // meters the car ran this race: the odometer's figure without one
    std::optional<u32> odometer_m;    // the car's odometer (meters, its condition block's)
    float fuel = 1;                   // 0..1 left
    std::optional<float> nitrous;    // fraction left when the car has a kit
    // The boost gauge of the driver's panel: the car has a turbocharger (P +0x230, the boost's cap, not 0), and its intake
    // pressure (F +0x508: 1 at full throttle without boost, 1 + the boost under it).
    bool turbo = false;
    float boost = 0;
    // A hybrid's panel (RacePriusPanel, panel layout 4) in place of the meters: a car with the hybrid one-speed box (gearbox kind 3)
    // outside replays. Its box's flags (sim::rules::HybridState) and store 0 .. 1, the mileage (km per liter), the fuel burnt
    // (liters), the stability lamp (0 off, 1 at half, 3 blinking) and the handbrake past 0.25.
    bool hybrid = false;
    u8 hybrid_flags = 0, hybrid_lamp = 0;
    float hybrid_store = 0, hybrid_mileage = 0, hybrid_fuel = 0;
    bool hybrid_brake = false;
    // The tire diagram, drawn only in a race that wears its tires (RaceTireWearDisplay's flag):
    // each wheel's color by its wear level (front left, front right, rear left, rear right).
    bool tires_on = false;
    u32 tire_rgb[4] = {0, 0, 0, 0}; // 0xBBGGRR
    // B-spec (the player directs, the computer drives his car): display mode 1's places (the total
    // time in place of the best and last laps), the commands' bar and the help strip.
    bool bspec = false;
    bool help = true;                 // B-Spec bottom help strip visibility
    s64 total_ms = -1;                // the race's time
    // The single race's display with the total time (race::total_time_display: 10 laps or more, a time limit): "Total Time" and
    // the race's time, "Best Lap" and the best lap in place of the best and the last laps.
    bool total_display = false;
    std::string strip_name;           // Select Car: the followed car's name on the strip, over the help line
    float strip_name_opacity = 0;
    std::string car_name;             // a replay: the followed car's name on the text line, after the car changed
    float car_name_opacity = 0;
    // A license test (the race's kind 3): no place, the three target times with their trophies in place
    // of the last lap (ms; <= 0 none).
    bool license = false;
    s64 targets[3] = {-1, -1, -1};
    float targets_opacity = 1; // the target times' own fader: they show through a standing start's opening and the display's fade out
    int cones = 0, cones_total = 0; // a test that counts cones: those knocked down, of how many (0: it counts none)
    // A two-player half (0 the whole picture's display): 1 one above the other, 2 side by side; which of the two.
    int split = 0, half = 0;
    bool event_gap_lead = false; // the gap is a lead (blue), not behind (red)
    // The display's parts the options leave on (race_display_*).
    bool show_map = true, show_time = true, show_lap = true, show_position = true, show_meter = true, show_car_name = true;
    float position_opacity = 1, times_opacity = 1; // the place's and the Best and Last lines' own faders (race::called_up)
    bool show_suggested_gear = true, show_g_meter = true; // (parts of the panel: neither without show_meter)
    // The steering display (race_display_steering): the player's steering wheel at the bottom middle, turned as he turns his
    // own (+-1, + to the left). Only with a steering wheel; the small panel then in every view, without its G meter.
    bool steering_shown = false;
    float steering = 0;
    // Ours, touch screens: the on-screen controls showing (UI units of the game's picture); the meters at the bottom right move
    // left just clear of them (App::touch_control_bounds).
    std::vector<SDL_FRect> touch_controls;
};

class RaceHud {
public:
    // `gtcm`: the course's map section (slot 33).
    RaceHud(App& app, ByteSpan gtcm);
    ~RaceHud();
    // False when the disc's program is not the one the places were read from, or a file is
    // missing: nothing is drawn.
    bool ready() const;
    SDL_Texture* tire_diagram() const; // borrowed for the overlay renderer
    void draw(Ui& ui, const HudState& s);
    // Interactive pit prompts and the refuel bar when the live B-spec display is hidden.
    void draw_pit_controls(const HudState& s);
    // Only a license test's three target times with their trophies (over its results page).
    void draw_license_targets(Ui& ui, const HudState& s);
    // The two-player halves' layouts are the program's (HudState::split).
    bool split_ready() const;
    // The race's words by key ("RaceStart"); the key itself when the table has none.
    std::string word(const std::string& key) const;
    bool mph() const;
    // The speed in mph (else km/h): the options' unit (unit_velocity); the disc's region by default.
    void set_mph(bool on);
    // The menus' language (the options' `language`: Europe's player's choice): its pictures' pack
    // (race_display/gt4/<language>/display.gpb) and words (rtext/race<language>.rt2) where the disc has them.
    void set_language(App& app, const std::string& language);
    void draw_pace(const race::StrobeMovie& movie, const race::StrobePlayer& player);
    // Keep the monitor movie, its live icons, map and labels in the same space.
    static void fit_monitor(const std::vector<SDL_FRect>& controls, const std::function<void()>& draw);

    // A race movie (the pause menu, the results) as its player shows it now, over the whole canvas:
    // its shapes, pictures and texts (the texts' words looked up in the race's text table).
    // `externals`: the pictures the program supplies (the results' car icons), where they go on the
    // canvas, for the caller to draw.
    struct MovieExternal {
        std::string name;
        float x = 0, y = 0; // the canvas (640 x 480)
        float scale = 1;    // the placed picture's scale
        float opacity = 1;
        float x0 = 0, y0 = 0, w = 0, h = 0; // its box on the canvas
    };
    // `on_externals`, if set, is called with the movie's external pictures (such as the result rows' car icons) at its
    // last external's place in the draw list: what the movie draws after it (its fade-out) is drawn over them.
    void draw_movie(const race::StrobeMovie& movie, const race::StrobePlayer& player, std::vector<MovieExternal>* externals = nullptr,
                    const std::function<void(std::span<const MovieExternal>)>& on_externals = {});
    // Numbers in place of pictures of the movies' (ours: the results' places past the sixth, whose pictures are 1 to 6): asked
    // with a picture's row ("R1.BAR.RANK"), the number to draw there (0: the picture) and whether it is lit as the player's.
    struct MovieNumber {
        int number = 0;
        bool lit = false;
    };
    void number_movie(std::function<MovieNumber(const std::string&)> ask) { movie_number_ = std::move(ask); }
    // A movie's text field whose words are cut to its box's width with "..." (the Race Monitor's car names: 0x3DA668
    // fits them with 0x48F790 to the field's width).
    void fit_field(const race::StrobeMovie::TextField* field) { fitted_fields_.insert(field); }
    // The Race Monitor's map. Cars in the six rows carry their grid letters. The rest are dots.
    struct Letter {
        float x = 0, z = 0;
        int grid = -1;
    };
    // For a larger field, replace the movie's fixed 1 .. 6 column and A .. F sprites.
    void draw_monitor_places(const race::MonitorRows& rows, std::span<const Letter> cars, size_t lit);
    // Native GT4 italic position/status tag (e.g. 2..32 or red DNF) in the B-Spec / results column.
    void draw_position_tag(float cx, float cy, const std::string& label, bool is_red, bool is_player, float alpha = 1.0f, float scale_mul = 1.0f);
    void draw_monitor_letter(float x, float y, int grid, bool lit, float opacity);
    // A paint's chip (its words' colors in bands, the gloss over them) at a place of the canvas.
    void draw_chip(float x, float y, float w, float h, const std::array<u32, 4>& words);
    // A plain box in a GS colour (R the low byte, alpha 0x80 full) on the canvas (640 x 480): the Race Monitor's sector bars.
    void draw_box(float x, float y, float w, float h, u32 color, float opacity);
    // The help strip with its line (a movie's page).
    void draw_strip(const std::string& words);
    void draw_map_box(float x0, float y0, float w, float h, std::span<const Letter> cars, size_t lit, float opacity);
    // The course map at a place of the screen, its picture's top left at (x, y), `k` screen pixels a picture pixel, with the
    // marks point_target (`rival` false) or point_rival at course places (the Analyzer's course map, 0x11FF98).
    struct Mark {
        float x = 0, z = 0;
        bool rival = false;
    };
    void draw_map_on_screen(float x, float y, float k, std::span<const Mark> marks, float opacity);
    // The Race Monitor's tire panel (its movie's external "tire", 0x3D7EAC): the tire diagram at (x0 + 12, y0 + 10) of the
    // external's box and the fuel gauge at (x0 + 60, y0 + 44), both from their top left, at the external's opacity; the
    // diagram's tires black while the race wears none, the gauge at a quarter of it while no fuel is counted (0x354E38).
    void draw_monitor_tires(float x0, float y0, float opacity, const HudState& s);
    // The course's logo (piece/crs_logo/<course>.img, a Tex1 picture) for the replays' opening.
    void set_course_logo(ByteSpan tex1);
    // The 640 x 480 canvas on the screen.
    // (`edge` -1: the canvas of the parts at the top, 1 of those at the bottom, which a picture narrower than 4:3 moves out to its
    // edges; 0 the middle's)
    static SDL_FRect canvas(float edge = 0);
    // The pointer's hovers and taps (UI units) on a movie's buttons drawn on the canvas (StrobePlayer::point):
    // a hover or a tap on a button focuses it, a tap on the focused one chooses it. True when one was tapped. `mouse` false:
    // only fingers count (the mouse steers: InputManager::mouse_steering).
    static bool point_movie(const App& app, race::StrobePlayer& player, bool mouse = true);
    // Whether one of a movie's buttons drawn on the canvas is under (x, y), UI units.
    static bool movie_button_at(const race::StrobePlayer& player, float x, float y);
    // The event line's place on the canvas in the display `s` draws (false: none).
    bool event_line_at(const HudState& s, float& x, float& y) const;

private:
    std::set<const race::StrobeMovie::TextField*> fitted_fields_;
    std::function<MovieNumber(const std::string&)> movie_number_;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// A text color: the GS color's RGB as it is, its alpha with 0x80 as opaque.
race::Rgba8 text_color(u32 c, float opacity);

} // namespace gt4r
