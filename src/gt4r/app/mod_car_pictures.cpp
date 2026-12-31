#include "gt4r/app/mod_car_pictures.h"

#include "gt4r/app/app.h"
#include "gt4r/campaign/campaign.h"
#include "gt4r/formats/db/mod_cars.h"
#include "gt4r/formats/db/mod_events.h"

#include "app/ui_font.h"
#include "base/file.h"
#include "base/log.h"
#include "formats/png_reader.h"
#include "game/data/mod_events.h"

#include <algorithm>
#include <cmath>
#include <memory>

namespace gt4r {

namespace {

// `from` resampled to w x h (each pixel the mean of the source's under it, or the nearest when it grows).
gt3r::Tex1::Image resized(const gt3r::PngImage& from, u32 w, u32 h) {
    gt3r::Tex1::Image out;
    out.width = w, out.height = h;
    out.rgba.resize(size_t(w) * h);
    for (u32 y = 0; y < h; ++y)
        for (u32 x = 0; x < w; ++x) {
            const u32 x0 = x * from.width / w, x1 = std::max(x0 + 1, (x + 1) * from.width / w);
            const u32 y0 = y * from.height / h, y1 = std::max(y0 + 1, (y + 1) * from.height / h);
            u32 sum[4] = {0, 0, 0, 0}, n = 0;
            for (u32 sy = y0; sy < y1 && sy < from.height; ++sy)
                for (u32 sx = x0; sx < x1 && sx < from.width; ++sx, ++n) {
                    const u32 p = from.rgba[size_t(sy) * from.width + sx];
                    for (int c = 0; c < 4; ++c) sum[c] += (p >> (8 * c)) & 0xFF;
                }
            u32 v = 0;
            for (int c = 0; c < 4; ++c) v |= (n ? sum[c] / n : 0) << (8 * c);
            out.rgba[size_t(y) * w + x] = v;
        }
    return out;
}

} // namespace

// The banner leaves room for the description, the player's car and the lap
// counter. The smaller ticket has room for a wider title. The menu caches
// both images in memory.
gt3r::Tex1::Image campaign_event_art(std::string_view name, std::string_view title, u32 width, u32 height, bool ticket) {
    constexpr int w = 1280, h = 570;
    gt3r::PngImage image{w, h, std::vector<u32>(w * h)};
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int slant = x + y * 5 / 8;
            const int light = (x + y) / 28 + std::max(0, 80 - std::abs(y - 435)) / 3;
            int stripe = 0;
            if (slant > 970) stripe = ((slant / 76 + y / 76) % 2 ? 22 : 8);
            if (slant > 913 && slant < 944) stripe = 64;
            if (slant > 897 && slant < 903) stripe = 126;
            const int r = 7 + light / 2 + stripe, g = 22 + light + stripe, b = 45 + 2 * light + stripe / 2;
            image.rgba[y * w + x] = 0xff000000u | u32(r | (g << 8) | (b << 16));
        }
    using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
    using Renderer = std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)>;
    Surface surface(SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_RGBA32, image.rgba.data(), w * 4), SDL_DestroySurface);
    Renderer renderer(surface ? SDL_CreateSoftwareRenderer(surface.get()) : nullptr, SDL_DestroyRenderer);
    if (renderer) {
        using gt3r::FontFace;
        gt3r::UiFontRenderer text(renderer.get());
        const auto fit = [&](FontFace face, float em, std::string_view value, float space) {
            return em * space / std::max(space, gt3r::ui_font::width(face, em, value));
        };
        const SDL_FRect rule{72, 162, 10, 37};
        SDL_SetRenderDrawColor(renderer.get(), 255, 190, 48, 255);
        SDL_RenderFillRect(renderer.get(), &rule);
        text.draw(FontFace::Body, fit(FontFace::Body, 47, name, 650), 102, 197, name, {.75f, .89f, 1, 1});
        text.draw(FontFace::Title, fit(FontFace::Title, ticket ? 158 : 120, title, ticket ? 1100 : 656),
                  68, ticket ? 379 : 327, title, {1, 1, 1, 1});
        SDL_FlushRenderer(renderer.get());
    }
    return resized(image, width, height);
}

std::optional<gt3r::Tex1::Image> mod_car_picture(App& app, const std::string& path,
                                                 const std::function<std::optional<gt3r::Tex1::Image>(const std::string&)>& disc) {
    db::SpecDb* sdb = path.find("piece/") == std::string::npos && path.find("gtauto/logo/") == std::string::npos &&
                              path.find("gtmode/event/ticket/") == std::string::npos
                          ? nullptr
                          : app.db();
    if (!sdb) return std::nullopt;
    const auto& campaign = app.playing_campaign();
    const auto* event = campaign ? campaign->automatic_picture(path) : nullptr;
    const std::optional<db::ModPicture> p = sdb->mod_picture(path);
    std::optional<gt3r::Tex1::Image> stand_in = p && !p->disc.empty() ? disc(p->disc) : std::nullopt;
    if (event) {
        const auto& title = gt3r::data::mod_event_title(event->def, app.disc()->info().language);
        const bool ticket = path.ends_with(".png");
        const u32 width = ticket ? db::kModEventIconW : stand_in ? stand_in->width : db::kModEventPictureW;
        const u32 height = ticket ? db::kModEventIconH : stand_in ? stand_in->height : db::kModEventPictureH;
        return campaign_event_art(campaign->manifest.name, title.empty() ? event->id : title, width, height, ticket);
    }
    if (p && !p->png.empty()) try {
            const std::optional<Bytes> file = gt3r::read_host_file(p->png);
            if (!file) throw FormatError("not read");
            const gt3r::PngImage png = gt3r::decode_png(*file, 2048);
            return stand_in ? resized(png, stand_in->width, stand_in->height) : resized(png, png.width, png.height);
        } catch (const std::exception& e) {
            LOG_WARN("Mod car picture %s: %s", p->png.c_str(), e.what());
        }
    return stand_in;
}

} // namespace gt4r
