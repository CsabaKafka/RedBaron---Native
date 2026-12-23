// Cockpitsicht (Wunsch des Nutzers, im Original in VIEW AIRPLANES nicht vorhanden).
#pragma once
#include "app/motion.h"
#include "app/ui.h"
#include "render/raster.h"

namespace rb {

// Flugzeug und Umgebung gehoeren dem Bildschirm darunter (VIEW AIRPLANES) und bleiben so lange bestehen.
struct CockpitSetup {
    TexturedMesh& mesh;       // mit Augpunkt
    AircraftMotion& motion;   // Motor und Steuerung, laufen in beiden Ansichten weiter
    const Model& model;       // Originalmodell, liefert die Groesse
    const ColorMatch& index;
    Palette pal, darkSky;     // Palette mit dem Himmel des Originals und mit dem dunkleren
    // Aussenansicht des Flugzeugs an seinem Platz in der Landschaft
    GroundView outside;
    Landscape landscape;
    bool showLandscape = true;
};

std::unique_ptr<Screen> makeCockpitView(App& app, const CockpitSetup& s);

} // namespace rb
