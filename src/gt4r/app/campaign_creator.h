#pragma once

#include "gt4r/app/campaign_session.h"
#include "gt4r/app/car_picker.h"
#include "gt4r/app/course_picker.h"
#include "gt4r/app/lobby_side.h"
#include "gt4r/app/page.h"
#include "gt4r/app/text_field.h"
#include "gt4r/campaign/edit_event.h"

namespace gt4r::campaign {

using Options = std::vector<std::pair<std::string, std::string>>;
using Ini = gt3r::IniDocument;

// The screens share one draft and undo history. A page keeps stable keys,
// never pointers into the previous resolution of an edited campaign.
class Creator final : public Screen {
public:
    explicit Creator(App& app);
    bool landscape_ui() const override { return true; }
    void update(App& app, double dt) override;
    void render(App& app, Ui& ui) override;
    void on_event(App&, const SDL_Event& e) override { field_.event(e); }

private:
    enum class Page {
        List, Create, Overview, Settings, Summary, Check, Pick, Gate,
        Halls, Hall, Event, Round, Overrides, Sources,
        Progression, Licenses, Missions, Milestones, Reward,
        Dealers, Dealer, Offer, Used, Week, UsedOffer
    };
    using Action = std::function<void()>;
    using Set = std::function<void(std::string)>;
    struct Panel {
        Page page;
        std::string title, id, key;
        // Resolve a new or reordered item by ID when its list is rebuilt.
        std::string focus_id;
        PageRows rows;
        gt3r::MenuScroll details;
        Panel(Page p, std::string t, std::string i, std::string k)
            : page(p), title(std::move(t)), id(std::move(i)), key(std::move(k)) {}
        void focus_last() {
            rows.selected = int(rows.rows.size()) - 1;
            rows.reveal();
            details.jump(0);
        }
    };
    // Set while building the selected row. Keys survive a campaign reload,
    // and headings or an undo row don't affect which item appears beside it.
    struct Preview {
        Page page;
        std::string id, key;
        Preview(Page page = Page::List, std::string id = {}, std::string key = {})
            : page(page), id(std::move(id)), key(std::move(key)) {}
    };
    static bool focused(const PageRows& rows) { return rows.selected == int(rows.rows.size()) - 1; }
    Preview preview_;
    std::unique_ptr<CoursePicker> course_;
    std::unique_ptr<TurningCar> car_preview_;
    std::map<std::string, std::string> makers_;
    App& app_;
    std::shared_ptr<const Catalog> catalog_;
    std::shared_ptr<CarCatalog> cars_;
    gt3r::PickerFilter car_filter_;
    u32 mods_seen_ = 0;
    std::vector<Manifest> installed_;
    std::shared_ptr<Draft> draft_;
    std::shared_ptr<const Resolved> career_;
    std::vector<Panel> pages_;
    Action next_;
    PageQuestion question_;
    FileWindow export_;
    TextField field_;
    std::string label_, note_;
    bool bad_ = false, refresh_ = false, returning_ = false;
    std::map<std::string, Ini> documents_;
    const Ini& document(const std::string& path);
    Set typed_, picked_;
    Options choices_;
    std::string filter_;
    std::string name_, id_, parent_;
    bool custom_id_ = false;
    Template source_ = Template::Disc;
    Gate gate_;
    std::string gate_path_, gate_section_;
    std::map<int, std::vector<UsedOffer>> stock_;

    void reload();
    void open(Page page, std::string title, std::string id = {}, std::string key = {});
    void back();
    void build(Panel& panel);
    struct Details;
    void draw_details(Panel& panel, Ui& ui, gt3r::UiRect area);
    std::string page_title(const Panel& panel, const Ui& ui) const;
    std::string source_name(const std::string& source) const;
    std::string counter_name(const std::string& maker, const std::string& page) const;
    std::string course_name(const std::string& course) const;
    void say(std::string text, bool bad = false);
    PageRow& button(PageRows& rows, std::string label, std::string value, std::string hint, Action action);
    void choose(std::string title, Options options, Set set);
    void type(std::string title, std::string now, Set set, bool numeric = false);
    void number(std::string title, int now, int lo, int hi, std::function<void(int)> set);
    void car(std::string title, std::string current, std::function<void(PickedCar)> choose, bool paints = false);
    bool apply(Draft::Edit edit);
    bool write(const std::string& path, const Ini& doc);
    bool set(const std::string& path, const std::string& section, const std::string& key, const std::optional<std::string>& value);
    void undo(PageRows& rows);
    void text_row(PageRows& rows, const std::string& title, const std::string& path, const std::string& section,
                  const std::string& key, const std::string& value, const std::string& fallback = {});
    void select_draft(const Manifest& m);
    void new_campaign();
    void create_draft();
    void list(PageRows& r);
    void setup(PageRows& r);
    void overview(PageRows& r);
    void settings(PageRows& r);
    void summary(PageRows& r);
    void check(PageRows& r);
    void pick(PageRows& r);
    void test();
    void share();
    void export_file(const std::string& path);

    // Events and race order.
    struct RaceLength { int laps, minutes; };
    static RaceLength race_length(const Event& event, const DiscEvent* base, size_t index);
    std::string hall_name(const std::string& id) const;
    Options halls(bool all = true) const;
    Options events() const;
    void event_pages(Panel& panel);
    void add_event(const std::string& hall, const std::string& source, const std::string& key);
    void event_position(PageRows& r, const Event& event);
    enum class EventAction { Edit, Shared, Prizes };
    void edit_event(const std::string& id, EventAction action);
    std::string prize_name(const Event& event) const;
    void event_changes(PageRows& r, const Event& event);
    int next_order(const std::string& hall) const;
    void source_list(PageRows& r, const std::string& hall);

    // Conditions, required goals and awards.
    void progression_pages(Panel& panel);
    void condition(PageRows& r, const std::string& title, const std::string& path, const std::string& section, const Gate& gate,
                   const std::string& subject = {});
    void build_gate(PageRows& r);
    void save_gate(bool reset = false);
    std::string describe(const Requirement& goal) const;
    std::string describe(const Gate& gate, const std::string& empty) const;
    void targets(PageRows& r, bool licenses);
    void add_reward(const std::string& event = {});
    void reward_row(PageRows& r, const Reward& reward, const std::string& label);
    std::string milestone_count() const;
    void milestone_link(PageRows& r);
    void milestones(PageRows& r);

    // New, legendary, complete and weekly stock.
    void dealer_pages(Panel& panel);
    void dealer(PageRows& r, const Dealer& d);
    void add_dealer(std::string maker, std::string page, std::string source);
    void list_cars(const Dealer& d, std::vector<std::string> cars);
    void week(PageRows& r, int week);
    void used_offer(PageRows& r, int week, int slot);
    const std::vector<UsedOffer>& week_stock(int week);
    Ini week_file(int week);
};

inline constexpr const char* kProgress = "progression.ini";
inline constexpr const char* kManifest = "campaign.ini";
std::string credits(s64 amount);
std::string display_name(std::string text);
void remove_section(Ini& ini, const std::string& section);
} // namespace gt4r::campaign
