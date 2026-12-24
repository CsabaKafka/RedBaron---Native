// FIGHTER.DAT (list of airplanes) and FTEXT.DAT (descriptions) for VIEW AIRPLANES. Structure inferred from the files,
// see docs/FORMATS.md.
#pragma once
#include <array>
#include <string>
#include <vector>

#include "formats/bytes.h"

namespace rb {

struct Fighter {
    std::string name;   // as shown in the title, e.g. "Spad 7"
    std::uint8_t design = 0; // ASSUMPTION: 0 biplane, 1 triplane, 2 monoplane, 3 pusher
    // Bytes 3..8 of the entry. Bytes 3 and 4: introduction, month and year - 1900 (confirmed as the sort key, see
    // fighterListOrder; ASSUMPTION: month from 0 = January). The rest is open.
    std::array<std::uint8_t, 6> values{};
    std::string text;   // description; the line ends of the file are replaced by spaces
};

// FIGHTER.DAT: n entries of 9 bytes (u16 name position from the end of the table, u8 type, 6 bytes), then n
// null-terminated names. n is not in the file: ASSUMPTION, n is the only number for which the list of names contains
// exactly n names and all positions point to the start of a name. FTEXT.DAT: n u16 positions from the end of the table,
// texts with 0 as the line end. A text extends to the start of the next text or the end of the file.
std::vector<Fighter> parseFighters(ByteView fighterDat, ByteView ftextDat);

// Order of the airplanes of a side in VIEW AIRPLANES. Confirmed (ps_075 to ps_096): selection sort by introduction
// (year * 12 + month) in ascending order, for ties the first entry wins; the swaps explain the only tie (Sopwith Pup
// before Nieuport 17). indices: entries of the side in table order.
std::vector<std::size_t> fighterListOrder(const std::vector<Fighter>& fighters, std::vector<std::size_t> indices);

} // namespace rb
