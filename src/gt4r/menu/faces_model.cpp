#include "gt4r/menu/faces_model.h"

#include "gt4r/menu/runtime.h"

#include <cmath>

namespace gt4r::menu {

ModelFaceSettings model_face_settings(const Widget& w) {
    ModelFaceSettings s;
    s.view = face_view(w);
    s.model_set_path = w.text("model_set_path");
    s.from_disk = w.number("model_set_from_disk") != 0;
    s.env_image_path = w.text("env_image_path");
    face_floats(w, "model_translate", s.translate, 3);
    face_floats(w, "model_rotate", s.rotate, 3);
    return s;
}

void step_model_face(LiveWidget& w) {
    const std::string path = w.data.text("model_set_path");
    if (path.empty()) return;
    LiveWidget::ModelTurn& t = w.model_turn;
    float home[3] = {0, 0, 0}, v[3] = {0, 0, 0};
    face_floats(w.data, "model_rotate", home, 3);
    face_floats(w.data, "model_rotate_v", v, 3);
    if (t.path != path) {
        // A model set new to the face: it starts at the home rotation.
        t.path = path;
        for (int i = 0; i < 3; ++i) t.rotate[i] = home[i];
    }
    if (w.data.number("target_mode") != 0) {
        for (int i = 0; i < 3; ++i) {
            float diff = std::fmod(home[i] - t.rotate[i], 360.0f);
            if (diff > 180) diff -= 360;
            if (diff < -180) diff += 360;
            // Snap once imperceptibly close so the icon's cached 3D picture stops redrawing
            // (otherwise float decay takes ~1700 frames to underflow to 0).
            if (std::fabs(diff) < 0.05f) t.rotate[i] = home[i];
            else t.rotate[i] += diff * 0.05f;
        }
        return;
    }
    bool near_home = true;
    for (int i = 0; i < 3; ++i) {
        if (v[i] == 0) continue;
        t.rotate[i] += v[i];
        while (t.rotate[i] < 0) t.rotate[i] += 360;
        while (t.rotate[i] > 360) t.rotate[i] -= 360;
        if (std::fabs(home[i] - t.rotate[i]) > 1.0f) near_home = false;
    }
    if (t.stop_at_home && near_home) {
        std::vector<script::Value> stopped;
        for (int i = 0; i < 3; ++i) {
            if (v[i] != 0) t.rotate[i] = home[i];
            stopped.push_back(script::Value::number(0));
        }
        w.set_property("model_rotate_v", script::Value::array(std::move(stopped)));
        t.stop_at_home = false;
    }
}

} // namespace gt4r::menu
