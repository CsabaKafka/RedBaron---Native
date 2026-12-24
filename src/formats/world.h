// WLD: placement of the objects of a landscape (PTPLANE, TERR1-5).
#pragma once
#include <cstdint>
#include <vector>

#include "formats/bytes.h"

namespace rb {

// 20 bytes each: u32 object number (index in the directory of the TBL with the same name), u32 rotation about the
// vertical axis (2^32 = full circle), s32 x, y, z in world units.
struct WorldObject {
    std::uint32_t type = 0;
    std::uint32_t angle = 0;
    std::int32_t x = 0, y = 0, z = 0;
};

std::vector<WorldObject> parseWorld(ByteView file);

} // namespace rb
