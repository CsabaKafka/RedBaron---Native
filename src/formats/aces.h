// ACE.DAT (aces) and APLANE.DAT (airplanes of the aces) for VIEW AIRPLANES / Famous Aces. Structure inferred from the
// files, see docs/FORMATS.md.
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "formats/bytes.h"

namespace rb {

struct AcePlane {
    // Airplane number as in the career table of ACE.DAT. Confirmed by the texts: 0..11 are the Allied fighters, from 18
    // on the German ones, each in the order of FIGHTER.DAT (see fighterIndex).
    std::uint8_t type = 0;
    std::vector<std::string> lines; // text, one string per line of the file
};

struct Ace {
    std::uint8_t side = 0;   // 0 German, 1 Allied
    std::uint8_t nation = 0; // ASSUMPTION: 0 Germany, 1 Britain, 2 France, 4 Canada, 5 USA
    std::uint8_t kills = 0;
    std::string name;        // "Manfred von Richthofen"
    std::string shortName;   // "von Richthofen", for the title "VON RICHTHOFEN'S PLANES"
    std::array<std::string, 7> bio;   // biography, lines of the file (including empty ones)
    std::array<std::string, 2> taunt; // "You're facing off against ..."
    std::vector<AcePlane> planes;     // from APLANE.DAT
};

// ACE.DAT: records of 1 + 92 bytes, each starts with 0xFE (u8 side, u8 nation, u8 victories, u16 position of the text
// block, rest career), then 0xFD and the text blocks with exactly 11 null-terminated strings each. APLANE.DAT: one u16
// position per ace (from the end of the table), per airplane one byte airplane number, null-terminated lines, 0xFD;
// another 0xFD ends the ace.
std::vector<Ace> parseAces(ByteView aceDat, ByteView aplaneDat);

// Entry in FIGHTER.DAT for the airplane number, -1 if there is none. Numbers 12..17 are not fighters (ASSUMPTION: the
// Allied two-seaters and multi-seaters).
int fighterIndex(std::uint8_t type);

// Order of the list as in the original (ps_017 to ps_022): first the German, then the Allied aces, per side by
// victories in descending order. The order of ties is confirmed as well (Lothar before Boelcke, MacLaren before
// Guynemer): it results from a selection sort that takes the last of equal values and swaps.
std::vector<std::size_t> aceListOrder(const std::vector<Ace>& aces);

} // namespace rb
