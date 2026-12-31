#pragma once

#include <memory>

namespace gt4r {
class App;
class Screen;
namespace campaign { struct EventEdit; }

std::unique_ptr<Screen> make_campaign_creator_screen(App& app);
std::unique_ptr<Screen> make_campaign_event_screen(App& app, campaign::EventEdit edit, bool prizes = false);
} // namespace gt4r
