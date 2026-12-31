#pragma once

// The photos on a memory card, as the game writes them (GT4MC::FileGT4PictureData): a folder each,
// BASCUS-97328P and seven letters, with the picture (a JPEG file, scrambled), a record of what it
// shows (`thumbnail`), icon.sys and icon0.ico with the photo's own small picture.
// docs/formats/photo.md "On the card".

#include "gt4r/save/host_files.h"
#include "gt4r/save/memory_card.h"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace gt4r::save {

// The record beside a photo or a replay (0x389130, 0xE8 bytes).
struct PhotoInfo {
    u64 car = 0, course = 0; // database codes
    std::string name;        // "P0000"
    std::string course_file; // "ss_times"
    std::string car_name;    // "Ford GT `05": the short name
    bool portrait = false;
    gt3r::s8 mode = 0;            // +0xD8: the race's mode (save/replay_particulars.h kReplayModes; 0 Photo Travel's, 13 the photo drive's)
    Bytes encode() const;                           // 0xE8 bytes
    static std::optional<PhotoInfo> decode(ByteSpan);
};
inline constexpr size_t kInfoSize = 0xE8, kInfoFile = 0x100;

// The seven letters of a photo's folder: 42 bits, six a letter from the lowest (0x1CBE60): the
// photo's number from 32 on, chance below with bit 0 for a portrait.
std::string folder_letters(u64 id);
std::optional<u64> folder_id(const std::string& letters);

// icon0.ico made from the disc's icon with a 64 x 64 picture (16-bit pixels) in its texture's top
// left (0x1D3E20); empty when the template does not read.
Bytes icon_with_picture(ByteSpan icon, const std::vector<u16>& pixels);

struct PhotoEntry {
    std::string folder; // "BASCUS-97328Pv-clNzY"
    char kind = 'P';    // 'P' a photo, 'F' a film
    int number = 0;
    bool portrait = false;
    int kb = 0;
    std::optional<PhotoInfo> info; // none: the record does not read
    std::array<int, 6> date{};     // when it was written: year, month, day, hour, minute, second (local)
};

class PhotoCard {
public:
    using Reader = GameSave::Reader;
    // `card`: the card's folder ("": none). `disc`: the disc's files (the icons).
    PhotoCard(std::string card, Reader disc, std::string product = "BASCUS-97328");
    bool connected() const { return !card_.empty(); }

    // The photos ('P') or films ('F') on the card, by number.
    std::vector<PhotoEntry> list(char kind) const;
    // A photo's JPEG file.
    std::optional<Bytes> picture(const std::string& folder) const;
    // Its icon's small picture, 64 x 64.
    std::optional<std::vector<u32>> icon(const std::string& folder) const;
    // The KB a photo of this JPEG needs on the card (0x1CC9A8).
    int needed_kb(ByteSpan jpeg, const std::vector<u16>& small, bool portrait) const;
    // A new photo; `title`: icon.sys's second line ("Photo data").
    Result save(const PhotoInfo& info, ByteSpan jpeg, const std::vector<u16>& small, const std::string& title);
    // A film's data (photo/film.h) and its photo's small picture: the folder ...F + letters, the file F%04d (0x1D0698).
    int needed_film_kb(ByteSpan film, const std::vector<u16>& small, bool portrait) const;
    Result save_film(const PhotoInfo& info, ByteSpan film, const std::vector<u16>& small, const std::string& title);
    // A film's data, unscrambled (with its padding).
    std::optional<Bytes> film(const std::string& folder) const;
    Result remove(const std::string& folder);

    // The slide show's list (the folder ...LSTSLIDE): the photos' folder numbers with their kinds, in order.
    struct Listed {
        u64 id = 0;      // the folder's letters as a number
        char kind = 'P'; // the folder's first letter
    };
    static constexpr int kListSize = 400, kListKb = 76;
    bool has_slides() const;
    Result load_slides(std::vector<Listed>& out) const;
    Result save_slides(const std::vector<Listed>& list, const std::string& title);
    Result remove_slides();
    // A listed photo's folder.
    std::string folder(const Listed& l) const;
    // The record written again (a photo renamed: 0x1CF578).
    Result write_info(const std::string& folder, const PhotoInfo& info);

private:
    // The number a photo's (film's) folder name stands for; nullopt for anything else on the card.
    std::optional<u64> id_in(const host::HostDirEntry& e, char kind) const;
    void write_icon_sys(const std::string& dir, const std::string& title) const;
    std::string card_, product_;
    Reader disc_;
    Bytes make_icon(const std::vector<u16>& small, bool portrait, bool film = false) const;
    Result save_kind(char kind, const PhotoInfo& info, ByteSpan data, const std::vector<u16>& small, const std::string& title);
};

// ASCII as the full-width Shift-JIS letters of a save's title; [ ] and digits too (0x1CBD18). Without `brackets`, [ ] are
// spaces, as in the game data's title (0x1D0438).
Bytes full_width_title(const std::string& s, bool brackets = true);
// A save's icon.sys (the disc's icon/icon.sys, at least 0x1C4 bytes): titled "GRAN TURISMO 4" and `title` as the second line,
// its three icons icon0.ico, 964 bytes long.
void title_icon_sys(Bytes& d, const std::string& title);

} // namespace gt4r::save
