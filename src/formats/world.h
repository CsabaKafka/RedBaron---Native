// WLD: Aufstellung der Objekte einer Landschaft (PTPLANE, TERR1-5).
#pragma once
#include <cstdint>
#include <vector>

#include "formats/bytes.h"

namespace rb {

// Je 20 Byte: u32 Objektnummer (Index im Verzeichnis der gleichnamigen TBL), u32 Drehung um die
// Hochachse (2^32 = voller Kreis), s32 x, y, z in Welteinheiten.
struct WorldObject {
    std::uint32_t type = 0;
    std::uint32_t angle = 0;
    std::int32_t x = 0, y = 0, z = 0;
};

std::vector<WorldObject> parseWorld(ByteView file);

} // namespace rb
