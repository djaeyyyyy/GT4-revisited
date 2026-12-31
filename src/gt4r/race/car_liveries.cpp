#include "gt4r/race/car_liveries.h"

#include "gt4r/formats/db/mod_cars.h"
#include "gt4r/formats/model/car_model.h"
#include "gt4r/race/car_spec.h"
#include "gt4r/settings/texture_files.h"

#include "base/config.h"
#include "base/file.h"
#include "formats/model/gltf.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>

namespace gt4r::race {

std::shared_ptr<gt3r::race::CustomPaints> load_car_liveries(db::SpecDb& db, const gt3r::Vfs& vfs) {
    return gt3r::race::load_custom_paints(
        vfs,
        [&db](const std::string& label) {
        std::vector<u32> rgb;
        for (u32 paint : car_paints(db, label)) rgb.push_back(paint_chip(db, label, paint)[0] & 0xFFFFFFu);
        return rgb;
        },
        true);
}

CarPaint car_paint(db::SpecDb& db, const std::string& label, u32 pick) {
    CarPaint out;
    const std::vector<u32> paints = car_paints(db, label);
    if (paints.empty()) {
        out.paint = pick, out.index = int(pick);
        return out;
    }
    if (pick >= paints.size())
        if (const std::optional<gt3r::ResolvedPaint> r = gt3r::race::custom_paints()->resolved(gt3r::to_lower(label), int(pick));
            r && (r->livery || r->computed) && r->paint >= 0 && size_t(r->paint) < paints.size()) {
            out.index = r->paint;
            out.paint = paints[size_t(r->paint)];
            out.livery = r->livery;
            if (r->computed) {
                auto c = std::make_shared<ComputedColour>();
                c->rgb = r->computed->rgb & 0xFFFFFFu, c->finish = r->paint, c->paints = paints;
                for (u32 p : paints) c->paint_rgb.push_back(paint_chip(db, label, p)[0] & 0xFFFFFFu);
                // (a chip's colours after the first: those with a kind, +0x27 of each)
                const std::array<u32, 4> chip = paint_chip(db, label, out.paint);
                for (size_t i = 0; i < chip.size(); ++i)
                    if (i == 0 || (chip[i] >> 24) != 0) c->finish_colours.push_back(chip[i] & 0xFFFFFFu);
                out.computed = std::move(c);
            }
            return out;
        }
    out.index = int(pick % paints.size());
    out.paint = paints[size_t(out.index)];
    return out;
}

int received_colour(db::SpecDb& db, const std::string& label, u32 rgb, int finish) {
    const std::string key = gt3r::to_lower(label);
    if (gt3r::race::custom_paints()->disc_count(key) == 0) {
        // (the loader knows the paints of the cars a mod names only)
        std::vector<u32> chips;
        for (u32 p : car_paints(db, label)) chips.push_back(paint_chip(db, label, p)[0] & 0xFFFFFFu);
        if (chips.empty()) return -1;
        auto next = std::make_shared<gt3r::race::CustomPaints>(*gt3r::race::custom_paints());
        next->add_model(key, chips);
        gt3r::race::set_custom_paints(std::move(next));
    }
    return gt3r::race::received_paint(key, rgb & 0xFFFFFFu, finish);
}

void colour_mod_body(std::optional<ModCarBody>& body, const CarPaint& paint) {
    if (!body || !body->glb || !paint.computed) return;
    const u32 rgb = paint.computed->rgb;
    body->paint = std::array<float, 3>{float(rgb & 0xFF) / 255.0f, float((rgb >> 8) & 0xFF) / 255.0f, float((rgb >> 16) & 0xFF) / 255.0f};
}

namespace {

double channel(u32 c, int k) { return double((c >> (8 * k)) & 0xFF); }
double lightness(u32 c) { return 0.299 * channel(c, 0) + 0.587 * channel(c, 1) + 0.114 * channel(c, 2); }
// How far a palette colour is from a paint colour as a shade of it: its hue (each channel over the lightness) and its
// lightness apart.
double tone_distance(u32 a, u32 b) {
    const double la = lightness(a) + 10, lb = lightness(b) + 10;
    double d = 0;
    for (int k = 0; k < 3; ++k) d += (channel(a, k) / la - channel(b, k) / lb) * (channel(a, k) / la - channel(b, k) / lb);
    return std::sqrt(d) * 100 + std::abs(std::log(la / lb)) * 30;
}

} // namespace

Bytes computed_pat(ByteSpan pat, const ComputedColour& c) {
    Bytes out(pat.begin(), pat.end());
    const u32 count = car::paint_count(pat);
    if (count == 0 || pat.size() < 0x20 || c.finish < 0 || size_t(c.finish) >= c.paints.size() || c.paints[size_t(c.finish)] >= count)
        return out;
    // The car's paints the file has (`v`: their place in `c.paints`), the finish among them.
    std::vector<size_t> list;
    size_t f = 0;
    for (size_t v = 0; v < c.paints.size(); ++v)
        if (c.paints[v] < count) {
            if (int(v) == c.finish) f = list.size();
            list.push_back(v);
        }
    const u32 patches = u32(pat[0x12]) | u32(pat[0x13]) << 8;
    const auto rd = [&](size_t o) { return o + 4 <= pat.size() ? u32(pat[o]) | u32(pat[o + 1]) << 8 | u32(pat[o + 2]) << 16 | u32(pat[o + 3]) << 24 : 0u; };
    // Each byte the paints patch (by its address in the model set): where each paint's value of it is in the file. Only
    // patches at the same place and of the same size in every paint.
    std::map<u32, std::vector<size_t>> bytes;
    for (u32 k = 0; k < patches; ++k) {
        std::vector<size_t> at(list.size());
        bool same = true;
        u32 target = 0, size = 0;
        for (size_t i = 0; i < list.size() && same; ++i) {
            const size_t entry = 0x20 + 4 * (size_t(c.paints[list[i]]) * patches + k);
            const size_t a = rd(entry);
            if (entry + 4 > pat.size() || a + 8 > pat.size()) return out;
            if (!a) { // The paint has no patch here.
                same = false;
                break;
            }
            if (i == 0) target = rd(a), size = rd(a + 4);
            same = rd(a) == target && rd(a + 4) == size && a + 8 + u64(size) <= pat.size();
            at[i] = a + 8;
        }
        if (!same) continue;
        for (u32 j = 0; j < size; ++j) {
            std::vector<size_t>& b = bytes[target + j];
            b.resize(list.size());
            for (size_t i = 0; i < list.size(); ++i) b[i] = at[i] + j;
        }
    }
    // The palette colours: whole words that differ between the paints, each a colour of every paint.
    std::vector<u32> where;                  // the word's address
    std::vector<std::vector<u32>> by_paint(list.size());
    for (const auto& [address, b] : bytes) {
        if (address % 4) continue;
        const auto b1 = bytes.find(address + 1), b2 = bytes.find(address + 2), b3 = bytes.find(address + 3);
        if (b1 == bytes.end() || b2 == bytes.end() || b3 == bytes.end()) continue;
        std::vector<u32> w(list.size());
        bool moves = false, colour = true;
        for (size_t i = 0; i < list.size(); ++i) {
            w[i] = u32(pat[b[i]]) | u32(pat[b1->second[i]]) << 8 | u32(pat[b2->second[i]]) << 16 | u32(pat[b3->second[i]]) << 24;
            moves = moves || (w[i] & 0xFFFFFFu) != (w[0] & 0xFFFFFFu);
            colour = colour && (w[i] >> 24) <= 0x80;
        }
        if (!moves || !colour) continue;
        where.push_back(address);
        for (size_t i = 0; i < list.size(); ++i) by_paint[i].push_back(w[i]);
    }
    if (where.empty()) return out;
    // The finish paint's majority colour: the one of its chip's colours most of its palette colours are nearest.
    std::vector<bool> major(where.size(), true);
    if (c.finish_colours.size() > 1) {
        std::vector<size_t> tone(where.size()), votes(c.finish_colours.size(), 0);
        for (size_t i = 0; i < where.size(); ++i) {
            size_t best = 0;
            for (size_t t = 1; t < c.finish_colours.size(); ++t)
                if (tone_distance(by_paint[f][i], c.finish_colours[t]) < tone_distance(by_paint[f][i], c.finish_colours[best])) best = t;
            tone[i] = best, ++votes[best];
        }
        const size_t most = size_t(std::max_element(votes.begin(), votes.end()) - votes.begin());
        for (size_t i = 0; i < where.size(); ++i) major[i] = tone[i] == most;
    }
    // Each paint's colour on the body: the mean of its palette colours in the majority colour's places.
    std::vector<u32> body(list.size(), 0);
    std::vector<u32> label(list.size(), 0);
    for (size_t i = 0; i < list.size(); ++i) {
        double sum[3] = {0, 0, 0}, n = 0;
        for (size_t w = 0; w < where.size(); ++w)
            if (major[w]) {
                for (int k = 0; k < 3; ++k) sum[k] += channel(by_paint[i][w], k);
                n += 1;
            }
        for (int k = 0; k < 3; ++k) body[i] |= u32(std::clamp(std::lround(n > 0 ? sum[k] / n : 0), 0L, 255L)) << (8 * k);
        label[i] = list[i] < c.paint_rgb.size() ? c.paint_rgb[list[i]] : body[i];
    }
    gt3r::gtm1::ComputedPaint cp;
    cp.rgb = c.rgb, cp.finish = int(f), cp.paint_rgb = label;
    const u32 target = gt3r::gtm1::computed_body_colour(cp, body);
    const std::vector<u32> recoloured = gt3r::gtm1::computed_paint_texels(by_paint, body, target, int(f));
    if (recoloured.size() != where.size()) return out;
    for (size_t w = 0; w < where.size(); ++w) {
        if (!major[w]) continue;
        // (the colour bytes only: the alpha stays the finish paint's)
        for (u32 k = 0; k < 3; ++k) out[bytes[where[w] + k][f]] = u8(recoloured[w] >> (8 * k));
    }
    return out;
}

std::optional<std::array<u32, 4>> livery_chip(const gt3r::race::CustomPaint& paint) {
    if (paint.file.empty()) return std::nullopt;
    // The shared livery reader retains the source path. Cache per scan, including
    // absent chips, so drawing a menu never reopens a file on each frame.
    thread_local std::weak_ptr<const gt3r::race::CustomPaints> owner;
    thread_local std::map<std::string, std::optional<db::ModCarDef::Chip>> chips;
    const auto current = gt3r::race::custom_paints();
    if (owner.lock() != current) {
        owner = current;
        chips.clear();
    }
    auto [at, fresh] = chips.try_emplace(paint.file);
    if (fresh)
        if (const auto ini = gt3r::IniDocument::load(paint.file))
            if (const auto value = ini->get("livery", "chip")) at->second = db::parse_chip(*value);
    return at->second;
}

std::vector<const gt3r::race::CustomPaint*> listed_liveries(db::SpecDb& db, const std::string& label) {
    std::vector<const gt3r::race::CustomPaint*> out;
    const std::shared_ptr<const gt3r::race::CustomPaints> all = gt3r::race::custom_paints();
    const std::string key = gt3r::to_lower(label);
    if (all->disc_count(key) != int(car_paints(db, label).size())) return out;
    for (const gt3r::race::CustomPaint& l : all->of(key)) {
        if (!l.listed()) break; // (installed ones come first)
        out.push_back(&l);
    }
    return out;
}

const gt3r::race::CustomPaint* livery_of_pick(db::SpecDb& db, const std::string& label, int pick) {
    const int own = int(car_paints(db, label).size());
    if (pick < own) return nullptr;
    const std::vector<const gt3r::race::CustomPaint*> l = listed_liveries(db, label);
    return size_t(pick - own) < l.size() ? l[size_t(pick - own)] : nullptr;
}

int pick_named(const std::string& label, const std::vector<std::string>& own, const std::string& name) {
    const std::string want = gt3r::to_lower(gt3r::trim(name));
    if (want.empty()) return -1;
    for (size_t i = 0; i < own.size(); ++i)
        if (gt3r::to_lower(gt3r::trim(own[i])) == want) return int(i);
    const std::shared_ptr<const gt3r::race::CustomPaints> all = gt3r::race::custom_paints();
    const std::string key = gt3r::to_lower(label);
    if (all->disc_count(key) != int(own.size())) return -1;
    const std::vector<gt3r::race::CustomPaint>& of = all->of(key);
    for (const bool folder : {false, true})
        for (size_t k = 0; k < of.size() && of[k].listed(); ++k)
            if (gt3r::to_lower(gt3r::trim(folder ? of[k].id.substr(of[k].id.rfind('/') + 1) : of[k].name)) == want) return int(own.size() + k);
    return -1;
}

std::string livery_pick_name(const std::string& label, const std::vector<std::string>& own, int pick) {
    const std::shared_ptr<const gt3r::race::CustomPaints> all = gt3r::race::custom_paints();
    const std::string key = gt3r::to_lower(label);
    const std::vector<gt3r::race::CustomPaint>& of = all->of(key);
    const size_t k = size_t(pick) - own.size();
    if (pick < int(own.size()) || all->disc_count(key) != int(own.size()) || k >= of.size() || !of[k].listed()) return {};
    for (const std::string& s : {of[k].name, of[k].id.substr(of[k].id.rfind('/') + 1)})
        if (s.find_first_of(",:;#\r\n") == std::string::npos && s.find_first_not_of("+-0123456789 ") != std::string::npos && pick_named(label, own, s) == pick) return s;
    return {};
}

int paints_shown(db::SpecDb& db, const std::string& label) {
    const int n = int(car_paints(db, label).size());
    const db::Labels* labels = db.labels("GENERIC_CAR");
    const db::Table* cars = db.table("GENERIC_CAR");
    const std::optional<u32> id = labels ? labels->id(label) : std::nullopt;
    const ByteSpan row = id && cars ? cars->row(*id) : ByteSpan{};
    return n > 1 && row.size() > 0x12 && (row[0x12] & 2) ? n - 1 : n;
}

int pick_of_place(db::SpecDb& db, const std::string& label, int place) {
    const int shown = paints_shown(db, label), n = int(car_paints(db, label).size());
    if (place < shown || shown == n) return place;
    return place - shown < int(listed_liveries(db, label).size()) ? n + (place - shown) : place;
}

int place_of_pick(db::SpecDb& db, const std::string& label, int pick) {
    const int shown = paints_shown(db, label), n = int(car_paints(db, label).size());
    if (pick < n || shown == n) return pick;
    return pick - n < int(listed_liveries(db, label).size()) ? shown + (pick - n) : pick;
}

std::map<u64, gt3r::scene::Texture> car_livery_textures(db::SpecDb& db, const std::function<std::optional<Bytes>(const std::string&)>& read,
                                                        const std::string& label, int index) {
    std::map<u64, gt3r::scene::Texture> out;
    const std::string want = gt3r::to_lower(label);
    const auto cars = db.cars();
    const db::CarEntry* car = nullptr;
    for (const db::CarEntry& c : cars)
        if (gt3r::to_lower(c.label) == want) car = &c;
    if (!car) return out;
    const std::vector<u32> paints = car_paints(db, car->label);
    if (index < 0 || size_t(index) >= paints.size()) return out;
    // A mod car with a body of its own: its .glb files' images as they decode, in the paint of its [paints] chosen.
    if (const db::ModCarDef* d = db.mod_cars().def(car->label)) {
        std::set<std::string> files;
        for (const bool menu : {false, true})
            for (int t = 0; t < 3; ++t)
                if (std::string path = d->model_path(menu, t); !path.empty()) files.insert(std::move(path));
        if (!files.empty()) {
            std::optional<std::array<float, 3>> paint;
            if (!d->paints.empty()) {
                const std::array<u8, 3>& c = d->paints[size_t(index) % d->paints.size()].second; // (as mod_car_body takes it)
                paint = std::array<float, 3>{c[0] / 255.0f, c[1] / 255.0f, c[2] / 255.0f};
            }
            for (const std::string& path : files) {
                const std::optional<Bytes> file = gt3r::read_host_file(path);
                if (!file) return {}; // (the body car's model is drawn in its place: not this one)
                try {
                    for (gt3r::GlbLiveryTexture& g : gt3r::glb_livery_textures(*file, paint)) {
                        gt3r::scene::Texture t;
                        t.name = g.name, t.width = g.width, t.height = g.height, t.rgba = std::move(g.rgba);
                        out.emplace(g.key, std::move(t));
                    }
                } catch (const std::exception&) {
                    return {}; // (a body the game cannot draw either)
                }
            }
            return out;
        }
    }
    // A disc car, or a mod car on its body car's model: that model's textures.
    if (car->model.empty()) return out;
    char part[16];
    std::snprintf(part, sizeof part, "/paint%02u", paints[size_t(index)]);
    for (const std::string& path : {"car/lod/" + car->model, "car/menu/" + car->model}) {
        const std::optional<Bytes> file = read(path);
        if (!file) return {};
        const std::string painted = path + part;
        settings::for_each_texture(path, *file, read, [&](const std::string& name, const gt3r::texture_pack::FileTexture& t) {
            if (t.texture && t.key && (name == painted || name == path)) out.emplace(t.key, *t.texture);
        });
    }
    return out;
}

} // namespace gt4r::race
