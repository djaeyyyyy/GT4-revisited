#pragma once

// A model face (the program's MModelFace): a model set of the page's pack (or of the disc) drawn
// in the face's rectangle with its camera and lights, turning as the scripts ask.
// docs/formats/menu.md, "Models".

#include "gt4r/menu/faces_car.h"

namespace gt4r::menu {

struct ModelFaceSettings {
    FaceView view;
    std::string model_set_path; // an entry of the page's pack, or a file of the disc
    bool from_disk = false;
    std::string env_image_path;
    float translate[3] = {0, 0, 0}, rotate[3] = {0, 0, 0};
};
ModelFaceSettings model_face_settings(const Widget& face);

// The model's turning, a step a picture (mModelFace's update, 0x2BD2E8): with `target_mode` an
// ease back to the home rotation (`model_rotate`), 5 % of the shorter way a picture; else a spin
// by the speed (`model_rotate_v`, which `rotate_v` names too), kept in 0..360, and after
// stopRotate() a stop at home. The speed is the widget's property: the stop sets it to 0.
void step_model_face(LiveWidget& face);

} // namespace gt4r::menu
