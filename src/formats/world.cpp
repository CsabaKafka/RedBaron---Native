#include "formats/world.h"

namespace rb {

std::vector<WorldObject> parseWorld(ByteView f) {
    if (f.empty() || f.size() % 20 != 0) throw FormatError("WLD: size is not a multiple of 20");
    Reader r(f, "WLD");
    std::vector<WorldObject> w(f.size() / 20);
    for (auto& o : w) {
        o.type = r.u32();
        o.angle = r.u32();
        o.x = static_cast<std::int32_t>(r.u32());
        o.y = static_cast<std::int32_t>(r.u32());
        o.z = static_cast<std::int32_t>(r.u32());
    }
    return w;
}

} // namespace rb
