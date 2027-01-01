#include "gt4r/menu/no_card.h"
#include "gt4r/campaign/library.h"

#include "gt4r/menu/game_internal.h"
#include "gt4r/save/codec.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <filesystem>

namespace gt4r::menu {

using script::Value;

namespace {

enum class Do { Answer, NoGame, NoOtherGame, SaveFailed, LoadFailed };
struct Rule {
    const char* page;
    const char* key;
    int answer;
    Do what = Do::Answer;
    const char* project = nullptr; // only there
};

// The texts by the disc's pages and keys. The answers are the ones that lead on: at the first boot (no game yet) "yes" to making
// the game's data, so the game's own name entry comes before the title as with a blank card (Arcade's options, favorites and
// records then go into a game from the start), elsewhere "yes" to what only a card would ask.
const Rule kRules[] = {
    {"BootProject::CheckRoot", "no_gt4_data_create_data_now?", 1},
    {"BootProject::CheckRoot", "no_card_need_n_byte_continue?", 1},
    {"BootProject::CheckRoot", "no_free_space_need_n_byte_continue?", 1},
    {"BootProject::CheckRoot", "please_insert_n_byte_free_card", 1},
    {"BootProject::CheckRoot", "cant_play_gtmode_ok?", 1},
    {"BootProject::CheckRoot", "invalid_file_create?", 0},
    {"BootProject::EntryRoot", "then create save data", 1},
    {"BootProject::ExplainRoot", "gt4 use autosave", 1},
    {"BootProject::ExplainRoot", "kounaru", 1},
    {"BootProject::ExplainRoot", "dont unplug", 1},
    {"BootProject::ExplainRoot", "GT savedate is available", 0}, // (Gran Turismo 3's and Prologue's data on a card)
    // The Status page's transfer (earlier_saves.h): the saves are all offered at once, the player chose none (or there was none).
    {"GTmodeProject::StatusRoot", "gt3 data not found in slot n", 0},
    {"GTmodeProject::StatusRoot", "gt4p data not found in slot n", 0},
    {"ArcadeProject::TopRoot", "load ok?", 1},
    {"ArcadeProject::TopRoot", "broken create new?", 1},
    {"ArcadeProject::TopRoot", "create new?", 0},
    {"ArcadeProject::TopRoot", "create new?2", 1},
    {"ArcadeProject::TopRoot", "no card", 1},
    {"ArcadeProject::TopRoot", "no gt4 game data create?", 1},
    // (A film's and a photo's, "Film data / Photo data will now be created ... %dKB of free space is required", are shown as the
    // original's before each write: Cancel or OK, the size the save's own count, 0x1CC9A8.)
    {"MemoryCard", "create_game_data_need_n_byte_confirm", 1},
    {"MemoryCard", "create_best_replay_need_n_byte_confirm", 1},
    {"MemoryCard", "create_full_replay_need_n_byte_confirm", 1},
    {"MemoryCard", "create_replaylist_need_n_byte_confirm", 1},
    {"MemoryCard", "create_slideshow_need_n_byte_confirm", 1},
    {"MemoryCard", "format_slot_n_cofirm", 1},
    {"MemoryCard", "slot1 card changed try save?", 1},
    {"MemoryCard", "no_gt4_data_retry?", 0, Do::NoGame},
    {"MemoryCard", "create? delete garage", 0},
    {"MemoryCard", "akiramete create? delete garage", 0},
    {"MemoryCard", "hontoni? delete garage dayo?", 0},
    {"MemoryCard", "Do you load trade data?", 1},
    {"MemoryCard", "save_done", 1, Do::Answer, "boot"}, // (a new game's)
    {"MemoryCard", "no_memory_card_on_slot_2", 0, Do::NoOtherGame},
    {"MemoryCard", "no_memorycard_slot_n", 0, Do::NoOtherGame},
    {"MemoryCard", "save_error", 0, Do::SaveFailed},
    {"MemoryCard", "save_error_retry?", 0, Do::SaveFailed},
    {"MemoryCard", "save_error_retry_confirm", 0, Do::SaveFailed},
    {"MemoryCard", "different_card", 0, Do::SaveFailed},
    {"MemoryCard", "different_card_retry?", 0, Do::SaveFailed},
    {"MemoryCard", "different_card_retry?_2", 0, Do::SaveFailed},
    {"MemoryCard", "different_card_retry_confirm", 0, Do::SaveFailed},
    {"MemoryCard", "no_gt4_data", 0, Do::NoGame},
    {"MemoryCard", "no_gt4_data_retry_confirm", 0, Do::NoGame},
    {"MemoryCard", "no_memory_card", 0, Do::NoGame},
    {"MemoryCard", "no_memory_card_retry?", 0, Do::NoGame},
    {"MemoryCard", "no_memory_card_retry_confirm", 0, Do::NoGame},
    {"MemoryCard", "access_error", 0, Do::LoadFailed},
    {"MemoryCard", "load_error", 0, Do::LoadFailed},
    {"MemoryCard", "load_error_retry?", 0, Do::LoadFailed},
    {"MemoryCard", "load_error_retry_confirm", 0, Do::LoadFailed},
    {"MemoryCard", "broken_file", 0, Do::LoadFailed},
    {"MemoryCard", "broken_file_retry?", 0, Do::LoadFailed},
    {"MemoryCard", "broken_file_retry_confirm", 0, Do::LoadFailed},
};

// A folder's path in lines the dialog holds.
std::string folded(const std::string& path) {
    constexpr size_t kLine = 44;
    std::string out;
    std::string line;
    for (size_t at = 0; at < path.size();) {
        // A folder's name at a time.
        const size_t slash = path.find_first_of("/\\", at + 1);
        std::string part = path.substr(at, slash == std::string::npos ? slash : slash - at);
        at = slash == std::string::npos ? path.size() : slash;
        if (!line.empty() && line.size() + part.size() > kLine) out += line + "\n", line.clear();
        line += part;
    }
    return out + line;
}

// A notice in the game's own dialog, once the scripts are idle.
void tell(Runtime& rt, const std::string& text) {
    const Value open = rt.vm().attribute(rt.project_value(), "openConfirmDialog");
    if (open.kind != script::Kind::Function) return;
    rt.queue_function(open, {rt.context(), Value::integer(2), Value::string(text)}, "a save that failed");
}

} // namespace

// The state's bytes that a save would write: what tells whether the game has changed.
u32 game_print(GameNatives& n) {
    GameState& s = n.state();
    n.collect();
    // (Where the menus stand is no change of the game.)
    const std::string project = std::exchange(s.major_menu_project, {}), page = std::exchange(s.major_menu_page, {}), widget = std::exchange(s.major_menu_widget, {});
    const int depth = std::exchange(s.saved_menu_depth, -1);
    const Bytes stack = std::exchange(s.saved_menu_stack, {});
    Bytes all = n.card().payload(s);
    s.major_menu_project = project, s.major_menu_page = page, s.major_menu_widget = widget, s.saved_menu_depth = depth, s.saved_menu_stack = stack;
    for (const GarageEntry& e : s.garage) {
        if (e.record) {
            const auto record = e.saved_record();
            all.insert(all.end(), record.bytes.begin(), record.bytes.end());
        }
        // Include empty slots so two undriven cars can trade liveries.
        all.insert(all.end(), e.livery.begin(), e.livery.end());
        all.push_back(0);
    }
    const s64 money = s.money;
    const u8* m = reinterpret_cast<const u8*>(&money);
    all.insert(all.end(), m, m + sizeof money);
    // Campaign progress, prize claims, add-on event results and mod courses' records live beside the card.
    if (s.course_record.size() > kCourseUnit * kCourseUnits) all.insert(all.end(), s.course_record.begin() + kCourseUnit * kCourseUnits, s.course_record.end());
    for (const auto& [key, value] : s.mod_race_units) {
        if (value == 0x0000FFF0u) continue;
        all.insert(all.end(), key.begin(), key.end());
        all.push_back(0);
        for (int i = 0; i < 4; ++i) all.push_back(u8(value >> (8 * i)));
    }
    if (s.suspended)
        for (const auto& e : s.series.entrants) {
            all.insert(all.end(), e.livery.begin(), e.livery.end());
            all.push_back(0);
        }
    return save::crc32(all) | 1u;
}

std::vector<std::pair<std::string, std::string>> card_answer_keys() {
    std::vector<std::pair<std::string, std::string>> out;
    for (const Rule& r : kRules) out.emplace_back(r.page, r.key);
    return out;
}

bool matches_template(const std::string& text, const std::string& pattern) {
    size_t at = 0, from = 0;
    for (;;) {
        const size_t mark = std::min(pattern.find("%d", from), pattern.find("%s", from));
        const std::string piece = pattern.substr(from, mark == std::string::npos ? mark : mark - from);
        if (from == 0) {
            if (text.compare(0, piece.size(), piece) != 0) return false;
            at = piece.size();
        } else if (mark == std::string::npos) {
            return text.size() >= at + piece.size() && text.compare(text.size() - piece.size(), piece.size(), piece) == 0;
        } else {
            const size_t found = text.find(piece, at);
            if (found == std::string::npos) return false;
            at = found + piece.size();
        }
        if (mark == std::string::npos) return at == text.size();
        from = mark + 2;
    }
}

std::string save_notice(SaveNotice what, const std::string& language, const std::string& folder) {
    struct Words {
        const char *language, *text[4]; // by SaveNotice
    };
    static constexpr Words kWords[] = {
        {"", {"There is no saved game yet.", "There is no other saved game.", "The game could not be saved in\n{}\nCheck that the folder can be written in.",
              "The saved game could not be read:\n{}"}},
        {"ES", {"Aún no hay ninguna partida guardada.", "No hay ninguna otra partida guardada.",
                "No se ha podido guardar la partida en\n{}\nComprueba que se pueda escribir en la carpeta.", "No se ha podido leer la partida guardada:\n{}"}},
        {"FR", {"Il n'y a pas encore de partie sauvegardée.", "Il n'y a pas d'autre partie sauvegardée.",
                "La partie n'a pas pu être sauvegardée dans\n{}\nVérifiez que l'écriture dans ce dossier est autorisée.", "La partie sauvegardée n'a pas pu être lue :\n{}"}},
        {"DE", {"Es gibt noch keinen gespeicherten Spielstand.", "Es gibt keinen anderen gespeicherten Spielstand.",
                "Das Spiel konnte nicht gespeichert werden in\n{}\nBitte prüfen, ob in den Ordner geschrieben werden kann.", "Der Spielstand konnte nicht gelesen werden:\n{}"}},
        {"IT", {"Non c'è ancora nessuna partita salvata.", "Non c'è nessun'altra partita salvata.",
                "Impossibile salvare la partita in\n{}\nControlla che si possa scrivere nella cartella.", "Impossibile leggere la partita salvata:\n{}"}},
    };
    const Words* w = &kWords[0];
    for (const Words& k : kWords)
        if (language == k.language) w = &k;
    std::string text = w->text[int(what)];
    if (const size_t at = text.find("{}"); at != std::string::npos) text.replace(at, 2, folder);
    return text;
}

std::optional<CardAnswer> card_answer(Runtime& rt, const std::string& message) {
    if (rt.config().console_card) return std::nullopt;
    const std::shared_ptr<GameNatives> n = natives_of(rt);
    for (const Rule& r : kRules) {
        if (r.project && (!rt.project() || rt.project()->name() != r.project)) continue;
        const std::string* text = rt.project() ? rt.project()->text().find(r.page, r.key) : nullptr;
        if (!text || text->empty() || !matches_template(message, *text)) continue;
        CardAnswer a{r.answer, {}};
        const std::string folder = n ? folded(n->card().folder()) : std::string();
        switch (r.what) {
        case Do::Answer: break;
        case Do::NoGame: a.shown = save_notice(SaveNotice::NoGame, rt.language()); break;
        case Do::NoOtherGame: a.shown = save_notice(SaveNotice::NoOtherGame, rt.language()); break;
        case Do::SaveFailed:
            if (n && !n->save_failure_told) n->save_failure_told = true, a.shown = save_notice(SaveNotice::SaveFailed, rt.language(), folder);
            break;
        case Do::LoadFailed:
            if (n && !n->load_failure_told) n->load_failure_told = true, a.shown = save_notice(SaveNotice::LoadFailed, rt.language(), folder);
            break;
        }
        rt.note("answered: " + std::string(r.key));
        return a;
    }
    return std::nullopt;
}

void reword_card_texts(Project& project, const std::string& language) {
    if (language != "US" && language != "GB" && language != "UK") return;
    static const char* const kTexts[][3] = {
        {"MemoryCard", "now_saving", "Saving data..."},
        {"MemoryCard", "You can turn off the power", "The game has been saved."},
        {"GTmodeProject::HomeRoot", "You can turn off the power", "The game has been saved."},
        {"GTmodeProject::TopRoot", "now saving", "Saving data..."},
        {"ArcadeProject::MakerRoot", "TOOLTIP|Slot1", "Load the garage of the game being played."},
        {"ArcadeProject::MakerRoot", "TOOLTIP|Slot2", "Load the garage of another saved game."},
        {"OptionProject::ReplayRoot", "LabelMcSlot", "Save slot"},
        {"OptionProject::ReplayRoot", "TOOLTIP|McSlot", "Select the slot for saving replay data"},
        {"OptionProject::AlbumRoot", "LabelMcSlot", "Save slot"},
        {"OptionProject::AlbumRoot", "LabelQuality", "Saved images"},
        {"OptionProject::AlbumRoot", "TOOLTIP|McSlot", "Set the slot from which you would like to load Film data, Photo data and Slideshow data"},
        {"OptionProject::AlbumRoot", "TOOLTIP|Quality", "Set image quality when saving files. Higher quality means larger file size."},
        {"LaboModeProject::OptionAlbumDialog", "LabelMcSlot", "Save slot"},
        {"LaboModeProject::OptionAlbumDialog", "LabelQuality_image", "Image Quality: saved files"},
        {"LaboModeProject::OptionAlbumDialog", "TOOLTIP|Quality_image", "Set image quality when saving. Higher quality means larger file size."},
        {"LaboModeProject::OptionReplayDialog", "LabelMcSlot", "Save slot"},
        {"LaboModeProject::OptionReplayDialog", "TOOLTIP|McSlot", "Select the slot for saving replay data"},
        {"LaboModeProject::ReplaySlotDialog", "LabelMcSlot", "Save slot"},
        {"LaboModeProject::ReplaySlotDialog", "TOOLTIP|McSlot", "Select the slot for saving replay data"},
        {"LaboModeProject::Template", "n_kbfree_slot_n", " "},
        {"LaboModeProject::Template", "unformat_slot_n", " "},
        {"LaboModeProject::Template", "no_card", " "},
        {"LaboModeProject::Template", "no_card_slot_n", " "},
        {"PhotoSaveProject::DestinationDialog", "Slot1", "Slot 1"},
        {"PhotoSaveProject::DestinationDialog", "Slot2", "Slot 2"},
        {"PhotoSaveProject::SaveDialog", "Slot1", "Slot 1"},
        {"PhotoSaveProject::SaveDialog", "Slot2", "Slot 2"},
        {"PhotoShootProject::SaveDialog", "Slot1", "Slot 1"},
        {"PhotoShootProject::SaveDialog", "Slot2", "Slot 2"},
        {"PhotoShootProject::ModeDialog", "TOOLTIP|Quality", "Set image quality when saving. Higher quality means larger file size."},
    };
    for (const auto& t : kTexts) project.reword(t[0], t[1], t[2]);
    // The US disc's licenses come from GT3 or, here, Prologue too (earlier_saves.h); the European disc's say Prologue already.
    const char* const kLicenses[2] = {"GTmodeProject::StatusRoot", "already withdrawn gt4p"};
    if (const std::string* t = project.text().find(kLicenses[0], kLicenses[1]); t && t->find("GT3") != std::string::npos)
        project.reword(kLicenses[0], kLicenses[1], "You have already transferred licenses from a GT3 or GT4 Prologue game save.");
}

bool load_saved_game(Runtime& rt) {
    const std::shared_ptr<GameNatives> n = natives_of(rt);
    if (!n || rt.data_dir().empty()) return false;
    n->checked = true;
    if (n->card().exists() != 0) return false;
    if (n->load_game() == save::Result::Ok) return true;
    n->load_failure_told = true;
    tell(rt, save_notice(SaveNotice::LoadFailed, rt.language(), folded(n->card().folder())));
    return false;
}

std::string save_game_now(Runtime& rt) {
    const std::shared_ptr<GameNatives> n = natives_of(rt);
    if (!n || rt.config().console_card || rt.data_dir().empty()) return "There is no folder to save in.";
    if (rt.is_prologue() ? !n->checked : !n->state().valid_game_data) return "No game has been started yet: Gran Turismo mode starts one.";
    const save::Result r = n->write_game("Game Data");
    if (r != save::Result::Ok) return "The game could not be saved in " + n->card().folder() + ". Check that the folder can be written in.";
    n->saved_print = game_print(*n);
    return {};
}

static bool save_if_changed(Runtime& rt, bool tell_failure, bool license) {
    const std::shared_ptr<GameNatives> n = natives_of(rt);
    if (!n || rt.config().console_card || rt.data_dir().empty()) return true;
    GameState& s = n->state();
    const bool prologue = rt.is_prologue();
    // (Gran Turismo 4: a game loaded or made, its options' Autosave on; Prologue has no new game's page: its first progress makes
    // the game.)
    if (prologue) {
        if (!n->checked) return true;
    } else {
        const auto option = s.options.find("auto_save");
        if (!s.valid_game_data || n->card().exists() != 0 || (option != s.options.end() && std::holds_alternative<int>(option->second) && std::get<int>(option->second) == 0)) return true;
    }
    // Not while a championship runs (the original saves on the map only, which a running championship reaches only by leaving
    // it: then it is kept, 0x119BD8): such a save would hold the series' page with no series and no menu stack.
    if (!prologue && !s.series.label.empty() && !s.suspended) return true;
    // Nor while a race's own menus run (an event's, a free run's: the quick- projects): the menus' place is then the race's,
    // the stack and page Gran Turismo mode keeps to come back to, and a game loaded from it opens a page with nothing on it.
    // The map after the race saves it.
    if (!license && (s.during_quick_menu || (rt.project() && rt.project()->name().rfind("quick", 0) == 0))) return true;
    const u32 now = game_print(*n);
    if (!n->saved_print) { // the game as it was loaded (or a disc just started)
        n->saved_print = now;
        return true;
    }
    if (now == n->saved_print) return true;
    if (!license) n->saved_print = now; // (told once however it goes)
    const auto before = std::chrono::steady_clock::now();
    // (The game's own need to save stays as it was: the map's save after a race (TopRoot's checkAutoSave, isNeedSave) still
    // runs and names the map as the menus' place, as the original's only save there does.)
    const bool need_save = s.need_save;
    const save::Result r = n->write_game("Game Data");
    s.need_save = need_save;
    rt.note("autosave: " + std::string(save::result_name(r)) + ", " +
            std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - before).count()) + " ms");
    if (r == save::Result::Ok) {
        n->save_failure_told = false;
        // A write advances the garage serial. Compare the next checkpoint with the saved state.
        if (license) n->saved_print = game_print(*n);
    } else if (tell_failure && !n->save_failure_told) {
        n->save_failure_told = true;
        tell(rt, save_notice(SaveNotice::SaveFailed, rt.language(), folded(n->card().folder())));
    }
    return r == save::Result::Ok;
}

bool autosave(Runtime& rt, bool tell_failure) { return save_if_changed(rt, tell_failure, false); }

void autosave_license(Runtime& rt) {
    const auto n = natives_of(rt);
    if (!n || rt.is_prologue()) return;
    GameState& s = n->state();
    if (s.major_menu_project != "gtmode" || !s.race_session.license_open || s.race_session.license_day.type != 4) return;

    // A reload ends the sequence on the map, including its one diary day. A live retry
    // still belongs to that same day. Restore the session even if writing fails.
    struct Restore {
        GameState& s;
        GameState::RaceSession session = s.race_session;
        std::deque<DayEvent> diary = s.diary;
        u32 today = s.today;
        bool need_save = s.need_save;
        std::string page = std::exchange(s.major_menu_page, "TopRoot");
        std::string widget = std::exchange(s.major_menu_widget, {});
        int depth = std::exchange(s.saved_menu_depth, -1);
        Bytes stack = std::exchange(s.saved_menu_stack, {});
        ~Restore() {
            s.race_session = std::move(session);
            s.diary = std::move(diary);
            s.today = today;
            s.need_save = need_save;
            s.major_menu_page = std::move(page);
            s.major_menu_widget = std::move(widget);
            s.saved_menu_depth = depth;
            s.saved_menu_stack = std::move(stack);
        }
    } restore{s};
    s.end_race_sequence();
    save_if_changed(rt, true, true);
}

std::optional<ActiveSaveHandle> active_save_handle(Runtime& rt, const std::string& card_id) {
    const std::shared_ptr<GameNatives> n = natives_of(rt);
    if (!n || rt.config().console_card || rt.config().campaign_test || rt.data_dir().empty()) return std::nullopt;
    save::GameSave& card = n->card();
    const auto name = [&](const std::string& path) {
        const auto prefix = rt.config().campaign ? campaign::card_prefix(*rt.config().campaign) : std::string();
        return prefix + std::filesystem::path(path).lexically_relative(rt.data_dir()).generic_string();
    };
    const std::string current = name(card.card());
    if (card_id.empty() || card_id == current) return ActiveSaveHandle{n->card_save, n->codes(), current};
    // Only a game in this library can own a suspended race. Never open a path supplied by a checkpoint.
    const auto games = n->library();
    for (const std::string& path : games.cards())
        if (name(path) == card_id)
            return ActiveSaveHandle{std::make_shared<save::GameSave>(games.open(path, n->codes(), rt.reader())), n->codes(), card_id};
    return std::nullopt;
}

} // namespace gt4r::menu
