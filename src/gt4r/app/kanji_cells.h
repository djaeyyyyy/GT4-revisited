#pragma once

// The double-byte font's cells (menu/kanji_font.h) as textures: each face's cells in one atlas, a cell
// drawn into it in a palette the first time it is asked for. The menus' pages and the race display
// draw their kana, kanji and hangul from these.

#include "gt4r/menu/kanji_font.h"

#include <SDL3/SDL_render.h>

#include <algorithm>
#include <map>
#include <utility>
#include <vector>

namespace gt4r {

class KanjiCells {
public:
    explicit KanjiCells(SDL_Renderer* r) : r_(r) {}
    KanjiCells(const KanjiCells&) = delete;
    KanjiCells& operator=(const KanjiCells&) = delete;
    ~KanjiCells() {
        for (auto& [face, a] : atlases_)
            if (a.texture) SDL_DestroyTexture(a.texture);
    }

    // The atlas holding code point `code` of `face` (one of `font`'s) in `palette`, its place in it in `src`; null when the
    // face has no cell for it.
    SDL_Texture* cell(const menu::KanjiFont& font, const menu::KanjiFace& face, size_t palette, u32 code, SDL_FRect& src) {
        const int index = face.cell(code);
        if (index < 0 || face.cell_width <= 0 || face.cell_height <= 0) return nullptr;
        Atlas& a = atlases_[&face];
        constexpr int kSide = 2048;
        // Each cell with a pixel of clear border, so that its neighbours do not bleed in.
        const int pw = face.cell_width + 2, ph = face.cell_height + 2;
        const int cols = kSide / pw, rows = kSide / ph;
        if (!a.texture) {
            a.texture = SDL_CreateTexture(r_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, kSide, kSide);
            if (!a.texture) return nullptr;
            SDL_SetTextureBlendMode(a.texture, SDL_BLENDMODE_BLEND);
            SDL_SetTextureScaleMode(a.texture, SDL_SCALEMODE_LINEAR);
        }
        auto [it, fresh] = a.slots.try_emplace({palette, code}, int(a.slots.size()));
        if (fresh) {
            if (it->second >= cols * rows) { // full: start again
                a.slots.clear();
                it = a.slots.try_emplace({palette, code}, 0).first;
            }
            const std::vector<u32> px = menu::cell_rgba(font, face, index, palette);
            std::vector<u32> padded(size_t(pw) * size_t(ph), 0);
            for (int y = 0; y < face.cell_height; ++y)
                std::copy_n(px.begin() + std::ptrdiff_t(y * face.cell_width), face.cell_width, padded.begin() + std::ptrdiff_t((y + 1) * pw + 1));
            const SDL_Rect at{(it->second % cols) * pw, (it->second / cols) * ph, pw, ph};
            SDL_UpdateTexture(a.texture, &at, padded.data(), pw * 4);
        }
        src = {float((it->second % cols) * pw + 1), float((it->second / cols) * ph + 1), float(face.cell_width), float(face.cell_height)};
        return a.texture;
    }

    // A face's cell in the palette a Latin font's variant picks: the face's pair (outlined, plain), the variant's of it.
    SDL_Texture* cell(const menu::KanjiFont& font, const menu::KanjiFace& face, int variant, u32 code, SDL_FRect& src) {
        const size_t face_index = size_t(&face - font.faces.data());
        return cell(font, face, face_index * 2 + size_t(std::clamp(variant, 0, 1)), code, src);
    }

private:
    struct Atlas {
        SDL_Texture* texture = nullptr;
        std::map<std::pair<size_t, u32>, int> slots; // (palette, code point) to a cell's place
    };
    SDL_Renderer* r_ = nullptr;
    std::map<const menu::KanjiFace*, Atlas> atlases_;
};

} // namespace gt4r
