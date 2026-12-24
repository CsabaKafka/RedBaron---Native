// Chunk structure and unpacking (PAL, SCR, BMP, FNT).
#pragma once
#include <string>
#include <vector>

#include "formats/bytes.h"

namespace rb {

struct Chunk {
    std::string id; // without colon
    ByteView data;
};

// Returns all data chunks one after the other; containers are only passed through.
std::vector<Chunk> parseChunks(ByteView file);
const Chunk* findChunk(const std::vector<Chunk>& c, const std::string& id);
const Chunk& requireChunk(const std::vector<Chunk>& c, const std::string& id);

// Does the file start with the tag, e.g. "BMP:"?
bool hasSignature(ByteView file, const char* id3);

// u8 method, u32 unpacked size, data.
Bytes unpack(ByteView packed);
Bytes unpackRle(ByteView src, std::size_t size);
Bytes unpackLzw(ByteView src, std::size_t size);

} // namespace rb
