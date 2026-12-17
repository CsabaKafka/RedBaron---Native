// Chunk-Aufbau und Entpacken (PAL, SCR, BMP, FNT).
#pragma once
#include <string>
#include <vector>

#include "formats/bytes.h"

namespace rb {

struct Chunk {
    std::string id; // ohne Doppelpunkt
    ByteView data;
};

// Liefert alle Daten-Chunks der Reihe nach; Behaelter werden nur durchlaufen.
std::vector<Chunk> parseChunks(ByteView file);
const Chunk* findChunk(const std::vector<Chunk>& c, const std::string& id);
const Chunk& requireChunk(const std::vector<Chunk>& c, const std::string& id);

// Beginnt die Datei mit der Kennung, z. B. "BMP:"?
bool hasSignature(ByteView file, const char* id3);

// u8 Verfahren, u32 entpackte Groesse, Daten.
Bytes unpack(ByteView packed);
Bytes unpackRle(ByteView src, std::size_t size);
Bytes unpackLzw(ByteView src, std::size_t size);

} // namespace rb
