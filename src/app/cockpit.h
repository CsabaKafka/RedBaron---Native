// Cockpit view (our addition, VIEW AIRPLANES in the original does not have it).
#pragma once
#include "app/motion.h"
#include "app/ui.h"
#include "render/raster.h"

namespace rb {

// Airplane and surroundings belong to the screen below (VIEW AIRPLANES) and live at least as long.
struct CockpitSetup {
    TexturedMesh& mesh;       // with eye point
    AircraftMotion& motion;   // engine and controls, keep running in both views
    const Model& model;       // original model, provides the size
    const ColorMatch& index;
    Palette pal, darkSky;     // palette with the sky of the original and with the darker one
    // outside view of the airplane at its place in the landscape
    GroundView outside;
    Landscape landscape;
    bool showLandscape = true;
};

std::unique_ptr<Screen> makeCockpitView(App& app, const CockpitSetup& s);

} // namespace rb
