#include "gt4r/race/mod_car_body.h"

#include "gt4r/formats/db/car_parts.h"
#include "gt4r/formats/db/mod_cars.h"
#include "gt4r/race/car_spec.h"

#include "base/file.h"
#include "base/log.h"

#include <cmath>
#include <cstdio>
#include <type_traits>

namespace gt4r::race {

namespace {

// A car's length, wheelbase and height (its stock CHASSIS row) and width (its paints' box), mm.
std::optional<std::array<float, 4>> dimensions(db::SpecDb& db, const std::string& label) {
    const std::optional<db::CarParts> parts = db::car_parts(db, label);
    if (!parts) return std::nullopt;
    const std::optional<db::Chassis> ch = db::Chassis::read(db::part_row(db, parts->part(db::PartTable::Chassis)));
    const std::optional<std::array<float, 4>> box = car_box(db, label);
    if (!ch || !box || !ch->length_mm || !ch->wheelbase_mm || !ch->height_mm || (*box)[1] <= 0) return std::nullopt;
    return std::array<float, 4>{float(ch->length_mm), float(ch->wheelbase_mm), (*box)[1] * 1000.0f, float(ch->height_mm)};
}

} // namespace

void ModCarBody::fit_shadows(std::array<gt3r::scene::Model, 3>& models) const {
    const gt3r::BodyFit* f = point_fit();
    if (!f) return;
    gt3r::fit_body(models[0], *f); // cast shadow
    gt3r::fit_body(models[1], *f); // contact shadow
    // Model 3 is the headlight projection. Move it with the nose (-Z) without stretching the beam.
    const float nose = (f->to_length - f->from_length) * 0.0005f;
    for (auto& mesh : models[2].meshes)
        for (auto& v : mesh.vertices) v.pos[2] -= nose;
    models[2].compute_bounds();
}

std::string ModCarBody::key() const {
    char b[160];
    std::snprintf(b, sizeof b, "%s|%.0f %.0f %.0f %.0f|%.3f %.3f %.3f|%.3f", glb_path.c_str(), fit ? fit->to_length : 0.0, fit ? fit->to_wheelbase : 0.0,
                  fit ? fit->to_width : 0.0, fit ? fit->to_height : 0.0, paint ? (*paint)[0] : -1.0, paint ? (*paint)[1] : -1.0, paint ? (*paint)[2] : -1.0,
                  double(lower));
    // (its [lamps]: two cars of one body may place them apart)
    std::string k = b;
    if (!show_driver) k += "|no driver";
    else if (driver_left) k += *driver_left ? "|driver left" : "|driver right";
    if (!cockpit.empty()) k += "|cockpit " + cockpit;
    for (const auto& p : {driver_seat, steering_wheel}) {
        char t[64];
        if (p) std::snprintf(t, sizeof t, "|%.4g %.4g %.4g", double((*p)[0]), double((*p)[1]), double((*p)[2])), k += t;
        else k += "|-";
    }
    for (const auto& p : {steering_wheel_radius, steering_wheel_tilt}) {
        char t[32];
        if (p) std::snprintf(t, sizeof t, "|%.4g", double(*p)), k += t;
        else k += "|-";
    }
    for (size_t l = 0; l < 3; ++l) {
        char t[48];
        if (lamps.scale[l]) std::snprintf(t, sizeof t, "|s%zu %.4g %.4g", l, double((*lamps.scale[l])[0]), double((*lamps.scale[l])[1])), k += t;
        if (!lamps.lists[l]) continue;
        k += "|" + std::to_string(l) + ":";
        for (const gt3r::race::LampSpec& s : *lamps.lists[l]) {
            auto add = [&](const float* v, size_t n) {
                for (size_t i = 0; i < n; ++i) std::snprintf(t, sizeof t, " %.4g", double(v[i])), k += t;
            };
            add(s.pos.data(), 3);
            for (const auto* o : {&s.faces, &s.across, &s.test, &s.color}) k += *o ? (add((*o)->data(), 3), "v") : "-";
            if (s.scale) add(s.scale->data(), 2);
            std::snprintf(t, sizeof t, ";%d %d %d %d %.4g,", s.power.value_or(-1), s.fade ? int(*s.fade) : -1, s.spoiler ? int(*s.spoiler) : -1,
                          s.flash ? s.flash->first : -1, s.flash ? double(s.flash->second) : 0.0);
            k += t;
        }
    }
    // (its [material.*] sections: two cars of one body may light it apart)
    for (const gt3r::GlbMaterialSettings& s : materials) {
        k += "|m" + s.name;
        auto add = [&](const char* tag, const auto& o) {
            if (!o) return;
            char t[64];
            if constexpr (std::is_same_v<std::decay_t<decltype(*o)>, float>) std::snprintf(t, sizeof t, " %s%.6g", tag, double(*o));
            else std::snprintf(t, sizeof t, " %s%.6g,%.6g,%.6g", tag, double((*o)[0]), double((*o)[1]), double((*o)[2]));
            k += t;
        };
        add("a", s.ambient), add("d", s.diffuse), add("s", s.specular), add("e", s.emission), add("n", s.shininess);
        add("r", s.reflection), add("c0=", s.reflection_c0), add("c1=", s.reflection_c1);
    }
    if (!exhausts.empty()) {
        k += "|ex";
        char t[96];
        for (const ExhaustSpec& e : exhausts) {
            std::snprintf(t, sizeof t, " %.4g %.4g %.4g %.4g %.4g %.4g,", double(e.pos[0]), double(e.pos[1]), double(e.pos[2]), double(e.dir[0]), double(e.dir[1]), double(e.dir[2]));
            k += t;
        }
    }
    if (wing) {
        char t[64];
        std::snprintf(t, sizeof t, "|wg %.4g %.4g %.4g %.4g", double(wing->pos[0]), double(wing->pos[1]), double(wing->pos[2]), double(wing->width));
        k += t;
    }
    for (size_t i = 0; i < cameras.size(); ++i)
        if (const auto& c = cameras[i]) {
            char t[112];
            std::snprintf(t, sizeof t, "|c%zu %.4g %.4g %.4g %.4g %.4g %.4g", i, double(c->pos[0]), double(c->pos[1]), double(c->pos[2]),
                          double(c->pitch.value_or(-999)), double(c->fov.value_or(0)), double(c->yaw.value_or(-999)));
            k += t;
        }
    const std::pair<const char*, const std::string*> tires[] = {{"|t0", &tire_path.still},        {"|t1", &tire_path.turning},
                                                                {"|tf0", &tire_path.axle[0]},    {"|tr0", &tire_path.axle[1]},
                                                                {"|tf1", &tire_path.axle_turning[0]}, {"|tr1", &tire_path.axle_turning[1]}};
    for (const auto& [tag, path] : tires)
        if (!path->empty()) k += tag + *path;
    if (donor_fit) {
        char t[64];
        std::snprintf(t, sizeof t, "|df %.0f %.0f %.0f %.0f", double(donor_fit->to_length), double(donor_fit->to_wheelbase), double(donor_fit->to_width), double(donor_fit->to_height));
        k += t;
    }
    return k;
}

std::array<std::shared_ptr<const gt3r::scene::Texture>, 2> ModCarBody::tire_pictures(int axle) const {
    const size_t a = axle ? 1 : 0;
    const auto read = [&](const std::string& path) { return path.empty() || !tire_reader ? nullptr : tire_reader(path); };
    std::array<std::shared_ptr<const gt3r::scene::Texture>, 2> out;
    out[0] = read(tire_path.axle[a]);
    const bool own = out[0] != nullptr;
    if (!own) out[0] = read(tire_path.still);
    if (!out[0]) return {};
    out[1] = read(tire_path.axle_turning[a]);
    if (!out[1] && !own) out[1] = read(tire_path.turning);
    if (!out[1]) out[1] = out[0];
    return out;
}

std::string mod_car_wheel(db::SpecDb& db, const std::string& label, const std::string& fitted) { return mod_car_wheels(db, label, fitted).front; }

AxleWheels mod_car_wheels(db::SpecDb& db, const std::string& label, const std::string& fitted) {
    if (!fitted.empty()) return {fitted, fitted};
    const db::ModCarDef* def = db.mod_cars().def(label);
    if (!def) return {};
    return {def->wheel_front.empty() ? def->wheel : def->wheel_front, def->wheel_rear.empty() ? def->wheel : def->wheel_rear};
}

std::optional<ModCarBody> mod_car_body(db::SpecDb& db, const std::string& label, bool menu, int time_of_day, int paint) {
    const db::ModCars& cars = db.mod_cars();
    const db::ModCarDef* d = cars.def(label);
    if (!d) return std::nullopt;
    ModCarBody out;
    out.show_driver = d->show_driver;
    // (the pictures are decoded where the model is built, off the menus' thread)
    out.tire_path.still = d->file_path(d->tire), out.tire_path.turning = d->file_path(d->tire_blur);
    out.tire_path.axle = {d->file_path(d->tire_front), d->file_path(d->tire_rear)};
    out.tire_path.axle_turning = {d->file_path(d->tire_blur_front), d->file_path(d->tire_blur_rear)};
    if (out.tire_path.any()) out.tire_reader = cars.tire_reader();
    if (const std::string path = d->model_path(menu, time_of_day); !path.empty()) {
        if (std::optional<Bytes> f = gt3r::read_host_file(path)) {
            out.glb = std::make_shared<const Bytes>(std::move(*f));
            out.glb_path = path;
            out.lower = d->model_lower_mm * 0.001f;
            out.driver_left = d->driver_left();
            if (!d->cockpit.empty()) {
                for (const db::CarEntry& e : db.cars())
                    if (e.label == d->cockpit) out.cockpit = e.model;
                if (out.cockpit.empty()) LOG_WARN("Mod car %s: [model] cockpit: no car '%s'", label.c_str(), d->cockpit.c_str());
                else {
                    out.driver_seat = d->driver_seat, out.steering_wheel = d->steering_wheel;
                    out.steering_wheel_radius = d->steering_wheel_radius, out.steering_wheel_tilt = d->steering_wheel_tilt;
                }
            }
            out.lamps = d->lamps;
            for (const db::ModCarDef::ExhaustSpec& e : d->exhausts) out.exhausts.push_back({e.pos, e.dir});
            if (d->wing) out.wing = ModCarBody::WingSpec{d->wing->pos, d->wing->width};
            out.cameras = d->cameras;
            out.materials = d->materials;
            if (!d->paints.empty()) {
                const std::array<u8, 3>& c = d->paints[size_t(std::max(paint, 0)) % d->paints.size()].second;
                out.paint = std::array<float, 3>{c[0] / 255.0f, c[1] / 255.0f, c[2] / 255.0f};
            }
        } else {
            LOG_WARN("Mod car %s: its body %s is not read: the body car's is drawn", label.c_str(), path.c_str());
        }
    }
    // The borrowed body stretched to the car's dimensions (or donor-to-mod fit for camera/spark/fallback points on an own GLB).
    if (out.glb || d->fit_body) {
        const std::string body = d->body.empty() ? d->donor : d->body;
        const std::optional<std::array<float, 4>> from = dimensions(db, body), to = dimensions(db, label);
        bool differs = false;
        if (from && to)
            for (size_t i = 0; i < 4; ++i) differs = differs || std::fabs((*to)[i] / (*from)[i] - 1.0f) > 0.002f;
        if (differs) {
            gt3r::BodyFit f;
            f.from_length = (*from)[0], f.from_wheelbase = (*from)[1], f.from_width = (*from)[2], f.from_height = (*from)[3];
            f.to_length = (*to)[0], f.to_wheelbase = (*to)[1], f.to_width = (*to)[2], f.to_height = (*to)[3];
            if (out.glb) out.donor_fit = f;
            else out.fit = f;
        }
    }
    if (!out.glb && !out.fit && !out.tire_path.any() && out.show_driver) return std::nullopt;
    return out;
}

} // namespace gt4r::race
