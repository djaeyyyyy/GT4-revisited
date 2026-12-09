// The disc's letters for the app's pages (disc_letters.h).

#include "gt4r/app/disc_letters.h"

#include "base/log.h"
#include "gt4r/menu/kanji_font.h"

#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace gt4r {

gt3r::ui_font::BorrowedFont disc_letters(gt3r::Vfs& vfs, const std::string& language) {
    const std::vector<std::string> paths = menu::kanji_font_paths(language);
    if (paths.empty()) return {};
    struct Letters {
        bool tried = false;
        std::optional<menu::KanjiFont> font;
    };
    return [vfs = &vfs, paths, kept = std::make_shared<Letters>()](u32 code) -> std::optional<gt3r::ui_font::BorrowedGlyph> {
        if (!std::exchange(kept->tried, true))
            for (const std::string& path : paths) {
                if (kept->font) break;
                try {
                    if (const std::optional<Bytes> file = vfs->read(path)) kept->font = menu::KanjiFont::parse(*file);
                } catch (const std::exception& e) {
                    LOG_WARN("The disc's letters: %s: %s", path.c_str(), e.what());
                }
            }
        const menu::KanjiFace* face = kept->font ? kept->font->face_for_height(64) : nullptr; // (its largest)
        if (!face) return std::nullopt;
        std::optional<std::vector<u8>> alpha = menu::letter_coverage(*face, code);
        if (!alpha) return std::nullopt;
        return gt3r::ui_font::BorrowedGlyph{face->cell_width, face->cell_height, std::move(*alpha)};
    };
}

} // namespace gt4r
