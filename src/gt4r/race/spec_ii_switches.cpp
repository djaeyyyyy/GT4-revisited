#include "gt4r/race/spec_ii_switches.h"

#include "gt4r/race/drive_camera.h"

namespace gt4r::race {

std::vector<int> SpecIISwitches::views() const {
    std::vector<int> v{DriveCamera::kInCar, DriveCamera::kChase};
    if (bonnet_view) v.push_back(DriveCamera::kSpecBonnet);
    if (roof_view) v.push_back(DriveCamera::kSpecRoof);
    if (interior_view) v.push_back(DriveCamera::kSpecInterior);
    if (raised_view) v.push_back(DriveCamera::kHighChase);
    return v;
}

bool SpecIISwitches::dials(int view) const {
    if (gauges != Gauges::ByView) return gauges == Gauges::Analog;
    return DriveCamera::in_car(view);
}

int SpecIISwitches::start_view(int view) const { return view == DriveCamera::kRoof && !bonnet_view ? DriveCamera::kInCar : view; }

} // namespace gt4r::race
