// Refined airplane models (deliberate change from the original, see docs/OPEN.md): the finest detail level of an
// original model is turned into a mesh with more faces. The fuselage becomes round (Fokker Eindecker after the
// three-view drawing: round at the front and flat at the bottom, a box after the original at the rear; prepared for the
// Dr. I: round cowling, behind it the box), wings and tail surfaces get an airfoil and thus volume, the spinner becomes
// a round tip. Dimensions, outlines, colors and livery zones come from the original; crosses and markings are laid onto
// the new surface. Wheels become round, struts become tubes with a streamlined section, a propeller replaces the arc
// strokes, bracing wires are added. The shapes (cross section, airfoil, thickness) are freely chosen (ASSUMPTION),
// except for Eindecker, Halberstadt, Albatros D. II and D. III, where they come from the drawing. For now Albatros D.
// II, D. III, the Eindecker and the Halberstadt D. II are refined.
#pragma once
#include <optional>
#include <string>
#include <vector>

#include "formats/model.h"
#include "render/raster.h"

namespace rb {

struct MeshFace {
    std::vector<std::uint32_t> v; // corners (index into Mesh::pos); 2 = line
    std::uint8_t color = 0;
    std::int8_t zone = -1;        // livery zone as in the original
    std::int16_t switchId = -1;   // switch and alternative as in the original
    std::uint8_t group = 0;
    Vec3 facing;                  // outward; zero vector = visible from both sides
    bool smooth = false;          // corner normals for smooth shading
    double bias = 1.5;            // depth offset as in Raster::polygon
    bool wire = false;            // bracing wire: line always 1 pixel wide
    bool thin = false;            // line below a strut, also 1 pixel
};

struct MeshDisc {
    std::uint32_t center = 0;
    double radius = 0;
    std::uint8_t color = 0;
    std::int16_t switchId = -1;
    std::uint8_t group = 0;
};

struct Mesh {
    std::vector<Vec3> pos, nrm; // model units as in the original (x across, y toward the nose, z up)
    std::vector<MeshFace> faces;
    std::vector<MeshDisc> discs;
    std::string report; // what was recognized (fuselage, surfaces, wheels ...), for --dump-model
};

// Mesh for the finest detail level; no result if the model is not suitable (then the original stays). Switched on for
// the models in kDetailedModels (mesh.cpp); force: others as well.
std::optional<Mesh> remodel(const std::string& name, const Model& m, bool force = false);

} // namespace rb
