#pragma once

// The menus running: the program's menu system as the game's scripts are written against it.
// A project's widgets are objects of the script world; the contexts open and close pages; an
// event thread calls the scripts' event functions, which may wait (`context.sync`, a dialog's
// own event loop) while the pages go on drawing. docs/formats/menu.md ("Running") has what
// follows the program and what is still judged from how the scripts use it.

#include "disc/core_image.h"
#include "gt4r/menu/game.h"
#include "gt4r/menu/native.h"
#include "gt4r/menu/project.h"
#include "gt4r/script/vm.h"
#include "gt4r/save/codec.h"

#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace gt4r::campaign { struct Resolved; }
namespace gt4r::mods { class Host; }

namespace gt4r::menu {

class Runtime;
struct GameSettings; // game_settings.h
struct PhotoShoot;   // photo_natives.h
struct PhotoPicture;

// A widget's states: the bits a face's "visible_condition" is tested against.
enum WidgetState : int { kActive = 1, kFocus = 2, kPrelight = 4, kInsensitive = 8 };

// A widget as the scripts see it: a module (its script functions and its children by name)
// with the layout's properties as attributes (`widget.visible = 0`, `label.text = "..."`).
struct LiveWidget : script::Module {
    Widget data; // its type and properties (without the children)
    std::vector<std::shared_ptr<LiveWidget>> children;
    int state = 0;
    std::shared_ptr<script::Heap> actor;                              // what moves or fades it (`widget.actor`)
    std::map<std::string, std::shared_ptr<script::Reference>> extras; // attributes the program keeps that are no layout property
    bool by_name_ = false; // inside element(): a name that is not there is nil
    std::weak_ptr<LiveWidget> prototype;                              // a copy's: the part of the shared panels it is of
    std::weak_ptr<LiveWidget> focus;                                  // a page's: the widget of it that has the focus
    std::vector<std::weak_ptr<LiveWidget>> focus_chain;               // a page's: the widgets that have the focus bits (the focus and its parents)
    Runtime* runtime = nullptr;                                       // the one running it (none for a page only drawn)
    // A list box's rows (mListBox's items): the widget the scripts gave or made for the row (none:
    // the template is drawn there, `drawn` its copy for the row), its place and size in the
    // list, its update countdown and flags.
    struct ListItem {
        std::shared_ptr<LiveWidget> widget, drawn;
        float x = 0, y = 0, w = 0, h = 0;
        int update = 0;
        bool visible = false, active = false, insensitive = false;
    };
    std::vector<ListItem> list_items;
    std::shared_ptr<LiveWidget> list_template;
    int list_first = 0, list_last = -1, list_was_first = 0, list_was_last = -1; // the rows in range, now and the picture before
    int list_told = -1;                                                       // the focus focus_callback last heard
    int list_drag = -1;                                                       // the row being dragged (enterDragMode), -1 none
    bool list_redraw = false;                                                 // postRedraw: every row in range enters again
    float scroll = 0, scroll_target = 0; // of a scroll window or list: how far its content is moved
    float item_w = 16, item_h = 16;      // a select box's: the size of its rows (its first row's)
    float ticket_h = 0;     // an event row's ticket height before the select box places it
    float select_total = 0; // length of the laid-out rows, including spacing and magnification
    std::vector<bool> disabled_rows;     // a select box's: the rows its keys pass over (makeDisableList), by their number
    bool row_disabled(int row) const { return row >= 0 && size_t(row) < disabled_rows.size() && disabled_rows[size_t(row)]; }
    // A model face's turning (menu/faces_model.h): the rotation drawn, the model set it started
    // from, and whether stopRotate() asks it to stop at home.
    struct ModelTurn {
        std::string path;
        float rotate[3] = {0, 0, 0};
        bool stop_at_home = false;
    };
    ModelTurn model_turn;

    // The widgets of a layout, each child a member of its parent by name.
    static std::shared_ptr<LiveWidget> build(const Widget& layout, const std::shared_ptr<script::Module>& parent, Runtime* runtime = nullptr);
    // A copy with copies of its children and the same script functions; in no parent yet.
    std::shared_ptr<LiveWidget> copy() const;
    // On a project: every copy of a part of its shared panels gets that part as its prototype, and the part's script functions.
    void adopt_prototypes();
    void append(const std::shared_ptr<LiveWidget>& child, const LiveWidget* before = nullptr);
    void remove(const std::shared_ptr<LiveWidget>& child);
    void remove_children();
    void rename(const std::string& to);
    // Places the children of a box as its kind does (VBox, HBox, SelectBox, ...).
    void arrange();

    std::shared_ptr<script::Reference> member(script::Vm&, const script::Value& self, const std::string& name) override;

    std::shared_ptr<script::Reference> element(script::Vm& vm, const script::Value& self, const std::string& name) override;
    std::shared_ptr<script::Reference> dotted(script::Vm& vm, const script::Value& self, const std::string& name) override;
    std::string describe() const override { return "<" + data.type + " " + path() + ">"; }
    void clear() override;

    script::Value get(const std::string& property) const;
    void set(const std::string& property, const script::Value& v);          // with what the program does on a change
    void set_property(const std::string& property, const script::Value& v); // the value alone
    bool is(const char* type) const { return data.type == type; }
    bool visible() const { return !data.has("visible") || data.number("visible") != 0; }
    bool shown() const; // it and every parent visible
    bool insensitive() const { return (state & kInsensitive) != 0; }
    bool can_focus() const;
    bool is_composite() const;
    int index() const { return int(data.number("index")); }
    // A state bit on or off; a face's is its parent's too, up to the first that is no face (active 0x265FF0, focus 0x266098,
    // insensitive 0x266200).
    void set_state(int bit, bool on);
    LiveWidget* parent_widget() const { return dynamic_cast<LiveWidget*>(parent.lock().get()); }
    LiveWidget* page();    // the root window it is in
    LiveWidget* project(); // the project widget above it
    std::shared_ptr<LiveWidget> self() { return std::static_pointer_cast<LiveWidget>(shared_from_this()); }
    std::shared_ptr<LiveWidget> child(const std::string& name) const;
    script::Value handler(const std::string& name); // a function its script gave it, a method bound to it; nil without one
    Rect screen_rect() const;
    float opacity() const { return data.has("opacity") ? data.number("opacity") : 1.0f; }
};

// A face (`is_face`: the ...Face classes, unless the layout says; the bit 13 of the program's flags word).
bool is_face(const LiveWidget& w);
// Whether a widget shows in `state` by its `visible_condition` and `visible_compare` (0x265DC8): the compared bits equal the
// condition's; without a compare any bit of the condition; without either always.
bool state_shows(int state, int condition, int compare);
// The state a widget is drawn in (0x231508): a face its parent's, any other widget its own.
int drawn_state(const LiveWidget& w, int parent_state);

inline script::Value widget_value(const std::shared_ptr<LiveWidget>& w) { return w ? script::Value::of(script::Kind::Module, w) : script::Value{}; }

// The pad as the menus read it. The program turns each button into a key code (the table at
// 0x619370 of the US program: a pad mask and the code); `keysym` gives the code.
enum class Key { Up, Down, Left, Right, Accept, Cancel, Start, Select, L1, R1, L2, R2, Square, Triangle };
int keysym(Key k);
const char* key_name(Key k);
std::optional<Key> key_by_name(const std::string& name);

// One call of `main::sound` (or of its `midi` and `stream` objects) by a script: the place a
// sound player is wired in.
struct SoundCall {
    std::string object; // "sound", "sound.midi", "sound.stream"
    std::string method; // "play", "load", "startStream", ...
    std::vector<script::Value> args;
    std::string text() const; // "sound.play(ok)"
};

// What a runtime is made with.
struct RuntimeConfig {
    std::string region = "us";   // menu::MSystem::GetRegionCode()
    std::string language = "US"; // the projects' language folder
    std::string product;          // the memory card folder's product (DiscInfo::product; empty: by the database, US or Prologue)
    // The disc is the online public test's, Gran Turismo 4 Spec II's too (by its product): its program's own ways.
    bool online_test() const { return save::online_test_product(product); }
    FolderLister list;           // the disc's folders (the car database's)
    std::function<Bytes()> program; // the disc's program file (CORE.GT4): the name lists the scripts read through MCarData
    std::function<std::shared_ptr<const gt3r::CoreImage>()> program_image; // the same unpacked (Disc::program_image), read before `program`
    // The program's image by the one or the other; null without a program. Throws as they do.
    std::shared_ptr<const gt3r::CoreImage> image() const {
        if (program_image) return program_image();
        return program ? std::make_shared<const gt3r::CoreImage>(gt3r::CoreImage::decode(program())) : nullptr;
    }
    std::string data_dir;        // where the options are kept ("" : not kept)
    bool console_card = false;   // a console's memory card and its dialogs (the original's pages), instead of saves of their own (no_card.h)
    std::string new_card;        // explicit slot to open or create instead of the library's current one
    std::string gt3r_dir;        // GT3 Revisited's data folder, where the Status page's transfer looks for its saves ("": none; earlier_saves.h)
    std::shared_ptr<const campaign::Resolved> campaign{}; // the selected GT Mode career, null for the disc
    std::function<bool()> remember_career; // after a successful save, never on a failed load
    bool campaign_test = false;
    gt4r::mods::Host* overlays = nullptr; // approved offline menu scripts, if any
    bool choose_earlier_save = false; // the app offers the transfer's choice of a save (earlier_saves.h); else the first found is taken
    std::string earlier_save_dir; // original Prologue games and cards, when the career writes to a separate folder
};

class Runtime {
public:
    using Config = RuntimeConfig;
    explicit Runtime(FileReader read, Config config = {});
    ~Runtime();

    // Sets the world up as the program does before any project: runs the main script
    // (projects/GT4Application) and the configuration it requires, and loads the common
    // project (the cursor and the dialogs). Without it start_project gives the scripts a bare
    // world. Throws script::ScriptError when the main script cannot run.
    void boot();
    bool booted() const { return booted_; }
    bool by_sides() const { return by_sides_; }
    // The project the configuration starts with ("boot").
    std::string first_project();
    // The project running ("arcade"; "" before the first).
    const std::string& project_name() const { return project_name_; }

    // Loads a project (its layout as live widgets, its script) and calls its onLoad. Throws
    // FormatError / script::ScriptError when the project cannot start.
    void start_project(const std::string& name, const std::string& language = {});
    // The same from a layout already read, with no files behind it (no script, pictures or
    // text): its widgets' event functions are whatever the caller defines on them before the
    // next update. The project's first page is not opened by itself.
    std::shared_ptr<LiveWidget> start_layout(const Widget& layout);
    // One frame (1/60 s): the script that waits goes on when its wait is over, the events
    // queued are given to the scripts, the actors move.
    void update();
    // A press of a pad button: queued for the event thread.
    unsigned directions_held = 0; // what the app's directions were last frame (bits: up, down, left, right): a press of one still held is a repeat
    // `repeat`: the key is held since an earlier press of it. False when the scripts take no keys now: it is dropped.
    bool key(Key k, bool repeat = false);
    // A press of `k` queued and not yet dealt with taken back: whether there was one.
    bool take_key(Key k);
    bool key_repeated() const { return key_repeated_; } // of the key being dealt with
    // The pad as it is held now (the program's mask) and its sticks (-1 .. 1: right x, right y, left x, left y): once a
    // picture. What the scripts ask of it (getPadButtonState, getPadAnalogChannel); a button let go queues its key release.
    // The bits are the menu port's ("GameMenuPortGT4PS2-1", its table at 0x64D2A0 read by 0x55FCB0; docs/formats/menu.md).
    struct Pad {
        static constexpr u32 kUp = 1, kDown = 2, kLeft = 4, kRight = 8, kTriangle = 0x10, kCross = 0x20, kSquare = 0x40, kCircle = 0x80, kL1 = 0x100,
                             kL2 = 0x200, kL3 = 0x400, kR1 = 0x800, kR2 = 0x1000, kR3 = 0x2000, kStart = 0x4000, kSelect = 0x8000;
        u32 buttons = 0;
        float sticks[4] = {};
    };
    void set_pad(const Pad& pad);
    const Pad& pad() const { return pad_; }
    const Pad& last_pad() const { return pad_last_; }
    // The photo shoot running (its scripts' camera; photo_natives.h), and the picture the photo faces show.
    std::shared_ptr<struct PhotoShoot> photo;
    std::shared_ptr<struct PhotoPicture> photo_picture;
    // Frames until nothing runs or waits and no event is queued (at most `max_frames`); false
    // when it did not settle.
    bool settle(int max_frames = 600);
    bool idle() const;
    // True while any non-looping script task is still running or waiting (ignores queued events/watchers).
    bool script_running() const;

    // After the scripts ended the project (`context.finish()`):
    bool finished() const { return finished_; }
    // the sequence of menus running ("boot", "menu", "load_replay": the Replay Theater, ...),
    const std::string& sequence() const { return sequence_; }
    // the project asked for next ("" : none),
    std::string wanted_project() const;
    // or the race they asked for (`main::game.next_sequence` set to a race's).
    std::optional<RaceRequest> race_request() const;
    // A race run: what the program writes after it (records, the diary's day, the counters),
    // as GameState holds them. Answers the race's prize the scripts pay (the quick menus' `prize`;
    // a championship's grand prize is not in it but in `GrandPrize`; the money itself is the
    // scripts' incMoney).
    s64 race_finished(const RaceResult& result);
    // Starts the project asked for; false when there is none (a race was asked for, or nothing).
    bool advance();

    Project* project() { return project_.get(); }
    Project* common_project() { return common_.get(); }
    // The project a page belongs to (its pictures and text).
    Project* project_of(const LiveWidget& page);
    // A page of another project as its layout has it, to draw parts of it (the app's buttons drawn as the game's): no script
    // of it runs. `files`: the project's pictures and text. Read once; nullptr when the disc has no such page.
    std::shared_ptr<LiveWidget> borrowed_page(const std::string& project, const std::string& page, Project*& files);
    LiveWidget* current_page() { return pages_.empty() ? nullptr : pages_.back().get(); }
    LiveWidget* focused();
    // The active championship's points by place (0 first), using the program's table unless the event specifies one.
    s32 points_for_place(int place);
    // What the cursor points at: the focused widget, a list box's focused row (0x2B3670).
    LiveWidget* cursor_widget();
    // Gran Turismo 4 Prologue's disc (its configuration script config-prologue).
    bool is_prologue();
    // The online public test's named colors (its script/MenuClassDefine's table, menu::BasicColormap): a name's number, -1 without
    // one, and a number's color.
    int basic_color_index(const std::string& name) const;
    std::optional<Rgba> basic_color(int index) const;
    // The Replay Theater asked for as the menus' next project: labomode at ReplayTheaterRoot (0x10CA50); Prologue's the project
    // memcard with MODE_LOAD_REPLAY (its 0x10A388).
    void ask_replay_theater();
    // The pages shown, the lowest first.
    const std::vector<std::shared_ptr<LiveWidget>>& open_pages() const { return pages_; }
    // The page of the common project that draws the cursor, when the scripts show it.
    bool cursor_visible() const;
    script::Vm& vm() { return *vm_; }
    GameState& game() { return *game_; }
    u64 frame() const { return frame_; }
    // The pictures the car faces' model motions (their camera motion and model sets) are stepped by: frame() less those
    // while a cross transition runs, so what a page plays starts once the page is in (as in a recording of the original's
    // GT Auto: its camera's move and the mechanic's walk). ❓ The program's mechanism is not read.
    u64 motion_frame() const { return motion_frame_; }
    // What happened, newest last: pages opened, sounds asked for, script errors.
    const std::deque<std::string>& log() const { return log_; }
    // Every sound call, in order (also noted in the log). `on_sound` is called with each.
    const std::vector<SoundCall>& sound_calls() const { return sounds_; }
    std::function<void(const SoundCall&)> on_sound;
    // Whether the music stream the scripts started still plays (MSound.isPlayingStream 0x23EA18, sound.stream.isPlaying
    // 0x2C3700: the stream's state through 0x2C3DF0); none: never.
    std::function<bool()> stream_playing;
    // The fields of a row of the play lists' play_data (game_natives.cpp): 4 on the US and European discs, [place,
    // played, enabled, the place's copy]; 3 on the Japanese disc, [played, enabled, place]. The configuration's rows say which.
    int play_row_fields = 4;
    // The options as the rest of the game reads them (game_settings.h), given each time they may
    // have changed: at the end of the start, when a game is loaded, and when the scripts apply,
    // save or reset them. The app sets the menus' sound volumes from it.
    std::function<void(const GameSettings&)> on_options;
    // Only tools inspecting the console's scripts use its anamorphic layout. The app always
    // draws the pages on a 4:3 canvas, including when a resume replaces the whole GameState.
    bool console_wide_mode = false;
    // MMovieFace::expandAlpha(on): the movies' pictures carry their alpha beside their colors.
    bool movie_expand_alpha = false;
    void options_changed();
    // Notes every call the event thread makes and every key it handles in the log.
    bool trace_calls = false;
    // The app has online races for this disc (app/online.h): the network's natives answer as a console with the Network
    // Adaptor whose session library is not started, so Arcade's Multi-LAN Race asks for the `network` project, which the
    // app's lobby answers (game_network.h).
    bool network_adaptor = false;
    // The colour and how much of it covers the page: the transition the scripts started.
    float fade_cover() const;

    // For the program's functions the scripts call (the natives):
    void sound(const std::string& object, const std::string& method, script::Args args);
    void note(std::string line);
    // The next sync(seconds) a script asks for lasts until `over` gives true too (asked once a picture once its time is up,
    // and before).
    void hold_next_sync(std::function<bool()> over) { sync_hold_ = std::move(over); }
    // The streams the scripts start wait while `token` lives (the last one asked for is kept); release_stream() starts it.
    void hold_streams(const std::shared_ptr<void>& token) { stream_hold_ = token, held_stream_.reset(); }
    void release_stream();
    // True while `token` is the one holding the streams (a later hold_streams or release_stream takes its place).
    bool streams_held_by(const std::shared_ptr<void>& token) const { return token && stream_hold_.lock() == token; }
    bool streams_held() const { return !stream_hold_.expired(); }
    bool sync_held() const { return bool(sync_hold_); } // a hold_next_sync no sync has taken yet
    // Lets go of both: a hold_next_sync no sync has taken, and the streams (the held one starts).
    void end_holds() { sync_hold_ = {}, release_stream(); }
    // Hold each page by value. A caller can pass an entry of open_pages(), which a callback, a
    // replacement or the close itself can erase.
    // then: called once the page's onInitialize has returned (a page opened after it runs its own then).
    void open_page(std::shared_ptr<LiveWidget> page, bool replace, std::function<void()> then = {});
    void open_pages(std::vector<std::weak_ptr<LiveWidget>> pages, size_t at, bool replace);
    void close_page(std::shared_ptr<LiveWidget> page);
    void set_focus(LiveWidget& page, const std::shared_ptr<LiveWidget>& w);
    void finish();
    void navigate_sound(LiveWidget& page);
    void push_event(const script::Value& event);
    // A widget's script function queued as an event (run after the event being dispatched);
    // nothing when the widget has no such function.
    void queue_call(LiveWidget& w, const std::string& name, std::vector<script::Value> args);
    // A function value queued the same way (a list box's callbacks, with their priority and target widget).
    void queue_function(const script::Value& callee, std::vector<script::Value> args, std::string what,
                        int priority = 0, std::weak_ptr<LiveWidget> widget = {});
    // Drops queued events targeting `w` or any of its descendants (mWidget::vf65, 0x263428 -> 0x250BF8).
    void remove_events_for(const LiveWidget& w);
    void flush_key_events();
    void enter_event_loop();
    void leave_event_loop();
    void add_watcher(const std::shared_ptr<Object>& w);
    void remove_watcher(const Object* w);
    void track_actor(const std::shared_ptr<script::Heap>& a);
    const script::Value& context() const { return render_context_; }
    const script::Value& update_context() const { return update_context_; }
    const Config& config() const { return config_; }
    const std::string& region() const { return config_.region; }
    const FolderLister& lister() const { return config_.list; }
    const std::string& data_dir() const { return config_.data_dir; }
    const std::string& language() const { return config_.language; }
    // MSystem::SetLanguage (0x436170): the menus' language from now on (the next project loads in it; the common project's
    // text now). A language the projects have no folder for is kept as asked (its text is the ids).
    void set_language(const std::string& language);
    // The project's module as a script has it (nil when none runs).
    script::Value project_value() const { return widget_value(root_widget_); }
    // The player asked for the saved games' page (the title's Save Game, Prologue's save and load items): taken once.
    bool take_saves_asked() { return std::exchange(saves_asked_, false); }
    // A race exited via manual suspend: close the enclosing menus back to Home without autosaving dirty state over disk.
    void request_suspend_exit() { suspend_exit_ = true; }
    bool take_suspend_exit() { return std::exchange(suspend_exit_, false); }
    std::string translate(const script::Value& module, const std::string& page, const std::string& key);
    // A text of ours for a key of a page of the text (a mod maker's name under "TunerName"), over every project's.
    void add_text(const std::string& page, const std::string& key, const std::string& text) { added_text_[page][key] = text; }
    // A text of ours for a key of a page in one language (either game's code, gt3r::data::mod_event_language), over
    // add_text's in that language and, for English, the other English; another code is not kept.
    void add_localized_text(const std::string& page, const std::string& key, const std::string& lang, const std::string& text);
    std::shared_ptr<LiveWidget> common_page(const std::string& name);
    // Calls a widget's script function now, to its end (a wait in it is passed over).
    script::Value call_now(LiveWidget& w, const std::string& name, std::vector<script::Value> args);
    // The same, on the widget and then each parent until one deals with it (returns a number
    // other than 0).
    script::Value bubble_now(LiveWidget& from, const std::string& name, std::vector<script::Value> args);
    float seconds_since_input() const { return float(frame_ - last_input_frame_) / 60.0f; }
    void note_input() { last_input_frame_ = frame_; } // (a key the menus did not see: a demonstration left with one)
    FileReader& reader() { return read_; }
    // The options as a text file under the data folder ("gt4r-options.txt"): written when the
    // scripts apply or save them and when a project ends; read when the runtime is made.
    void save_options();
    void load_options();
    // Something the natives own for as long as the runtime lives.
    void keep_alive(std::shared_ptr<void> p) { kept_.push_back(std::move(p)); }

private:
    int prologue_ = -1; // is_prologue(): not yet asked
    struct Running {
        std::shared_ptr<script::Task> task;
        std::function<void(const script::Value&)> done;
        std::string what;
        bool looping = false; // inside enterEventLoop: events go on being handled above it
    };
    struct Event {
        enum class Kind { Key, Script, Call } kind = Kind::Script;
        Key key = Key::Accept;
        bool release = false;                      // a Key let go
        bool repeat = false;                       // a Key still held
        int priority = 0;                          // mEvent +0x14: lower runs first (0 default, 10 visible/focus, 20 update)
        std::weak_ptr<LiveWidget> widget;          // mEvent +0x1C: target widget (0x28EA70)
        bool targeted = false;                     // queued with a target widget
        script::Value value;                       // an MScriptEvent / MFunctionEvent
        script::Value callee;                      // a Call's
        std::vector<script::Value> args;
        std::string what;
    };
    void enqueue(Event e);
    void install_natives();
    void mark_focus(LiveWidget& page);
    void queue_focus_events();
    void pump();
    void run(const script::Value& callee, std::vector<script::Value> args, std::string what, std::function<void(const script::Value&)> done = {});
    // Calls `name` on each widget of a chain until one deals with it.
    void run_chain(std::vector<std::shared_ptr<LiveWidget>> chain, size_t at, std::string name, std::vector<script::Value> args);
    void dispatch(Event& e);
    void dispatch_key(Key pressed, const std::shared_ptr<LiveWidget>& to = nullptr);
    void dispatch_release(Key k, const std::shared_ptr<LiveWidget>& to = nullptr);
    bool keys_taken();
    bool page_hidden();
    void step_page_music();
    bool held() const;
    Pad pad_, pad_last_;
    void navigate(Key k);
    void unload_project();
    void step_frame_objects();
    std::shared_ptr<Project> load_project_files(const std::string& name, const std::string& language);
    void focus_first(LiveWidget& page);

    FileReader read_;
    Config config_;
    std::function<bool()> sync_hold_; // hold_next_sync
    bool saves_asked_ = false, autosave_due_ = false, suspend_exit_ = false;
    bool warmed_ = false; // warm_while_idle has nothing more to do
    std::unique_ptr<GameState> game_;
    std::unique_ptr<script::Vm> vm_;
    bool booted_ = false;
    bool by_sides_ = false; // the disc's layouts are packed by sides (packing.cpp): the online public test's
    std::shared_ptr<Project> project_, common_;
    std::map<std::string, std::map<std::string, std::string>> added_text_; // add_text's
    std::map<std::string, std::map<std::string, std::map<std::string, std::string>>> added_localized_text_; // add_localized_text's: [page][key][LANG]
    std::shared_ptr<LiveWidget> root_widget_, common_widget_; // the projects'
    struct Borrowed {
        bool tried = false;
        std::shared_ptr<Project> files;
        std::shared_ptr<LiveWidget> root;
    };
    std::map<std::string, Borrowed> borrowed_; // borrowed_page's, by project
    std::string project_name_;
    bool replacing_ = false; // open_page closing the pages it replaces (no "back" event for them)
    std::vector<std::shared_ptr<LiveWidget>> pages_;
    script::Value render_context_, update_context_;
    std::deque<Event> events_;
    std::vector<Running> running_; // the event thread's calls: the last is the one running
    std::vector<std::weak_ptr<script::Heap>> actors_;
    std::vector<std::shared_ptr<Object>> watchers_;
    std::deque<std::shared_ptr<Object>> due_watchers_;
    std::vector<std::string> page_music_; // the opened pages' music, not asked for yet (step_page_music)
    u64 watchers_turn_ = ~u64(0); // the frame whose loop turn has stepped the watchers
    std::deque<std::string> log_;
    std::weak_ptr<void> stream_hold_;
    std::optional<SoundCall> held_stream_;
    std::vector<SoundCall> sounds_;
    u64 frame_ = 0, last_input_frame_ = 0, motion_frame_ = 0;
    bool key_repeated_ = false;
    std::weak_ptr<LiveWidget> focus_seen_; // the top page's focus in the last picture (the focus events)
    std::weak_ptr<LiveWidget> entered_; // the widget the cursor last went into (its onEnter)
    bool finished_ = false;
    std::string sequence_ = "boot"; // the part of the game running: "boot", then "menu" (sequence())
    int pumping_ = 0;
    std::vector<std::shared_ptr<void>> kept_;

public:
    // Whether a transition that has covered the page (panOutIn's wait) may start coming in; none: at once. The
    // menus' screen holds it until the next page has been drawn once out of sight (its models, pictures and movies
    // read), as the program comes in only once the page is built.
    std::function<bool()> transition_ready;
    // Whether the pages have been drawn since a transition started going out; none: at once. A cross or block transition
    // holds the picture of the page it leaves, so the next page (startPage waits for the out half) opens only after it.
    std::function<bool()> transition_shown;
};

} // namespace gt4r::menu
