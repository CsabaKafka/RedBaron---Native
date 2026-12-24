// Tests with generated data: unpackers, limits, broken files.
#include <algorithm>
#include <doctest/doctest.h>

#include <bit>
#include <cstring>
#include <limits>

#include "audio/opl2.h"
#include "formats/aces.h"
#include "formats/chunk.h"
#include "formats/fighters.h"
#include "formats/font.h"
#include "formats/image.h"
#include "formats/model.h"
#include "formats/png.h"
#include "formats/rbm.h"
#include "formats/sound.h"
#include "formats/world.h"

using namespace rb;

namespace {

void put16(Bytes& b, unsigned v) { b.push_back(v & 0xFF); b.push_back((v >> 8) & 0xFF); }
void put32(Bytes& b, std::uint32_t v) { put16(b, v & 0xFFFF); put16(b, v >> 16); }

Bytes chunkOf(const char* id, const Bytes& d, bool container = false) {
    Bytes b(id, id + 3);
    b.push_back(':');
    put32(b, static_cast<std::uint32_t>(d.size()) | (container ? 0x80000000u : 0));
    b.insert(b.end(), d.begin(), d.end());
    return b;
}

Bytes stored(const Bytes& d) {
    Bytes b{0};
    put32(b, static_cast<std::uint32_t>(d.size()));
    b.insert(b.end(), d.begin(), d.end());
    return b;
}

Bytes cat(std::initializer_list<Bytes> l) {
    Bytes r;
    for (const auto& b : l) r.insert(r.end(), b.begin(), b.end());
    return r;
}

struct BitWriter {
    Bytes out;
    std::size_t bits = 0;
    void put(unsigned v, unsigned n) {
        for (unsigned i = 0; i < n; ++i, ++bits) {
            if (bits % 8 == 0) out.push_back(0);
            out.back() |= static_cast<std::uint8_t>(((v >> i) & 1) << (bits % 8));
        }
    }
};

// Smallest model: 1 level, 1 part, 3 points, 1 triangle.
Bytes tinyModel() {
    Bytes b{8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    put16(b, 100);            // 0x0C radius
    b.resize(0x14, 0);
    put16(b, 1);              // detail levels
    put16(b, 0x18);           // detail table
    put16(b, 255); b.push_back(0x40); b.push_back(1); put16(b, 0x1E);
    put16(b, 0xFFFF); b.push_back(0); b.push_back(3); put16(b, 0x28); b.push_back(1); b.push_back(0); put16(b, 0x3A);
    for (int v : {0, 0, 0, 10, 0, 0, 0, 10, 0}) put16(b, static_cast<unsigned>(v));
    b.insert(b.end(), {0, 1, 0}); put16(b, 0x41); put16(b, 0); // face group
    b.insert(b.end(), {0x80, 0xC2, 0xC2, 0, 0, 0}); put16(b, 0x49);
    b.insert(b.end(), {0, 1, 2, 0xFF});
    return b;
}

} // namespace

TEST_CASE("CRC32 as in zlib") {
    const char* s = "123456789";
    CHECK(crc32(ByteView(reinterpret_cast<const std::uint8_t*>(s), 9)) == 0xCBF43926u);
}

TEST_CASE("Reading beyond the end throws") {
    const Bytes b{1, 2, 3};
    CHECK(u16At(b, 1, "t") == 0x0302);
    CHECK_THROWS_AS(u16At(b, 2, "t"), FormatError);
    CHECK_THROWS_AS(u32At(b, 0, "t"), FormatError);
    CHECK_THROWS_AS(slice(b, 1, static_cast<std::size_t>(-1), "t"), FormatError);
}

TEST_CASE("RLE") {
    const Bytes src{0x83, 'a', 2, 'b', 'c'};
    CHECK(unpackRle(src, 5) == Bytes{'a', 'a', 'a', 'b', 'c'});
    CHECK_THROWS_AS(unpackRle(src, 4), FormatError);
    CHECK_THROWS_AS(unpackRle(src, 6), FormatError);
}

TEST_CASE("LZW: repetition, code not yet in the table, reset with padding") {
    BitWriter w;
    w.put('a', 9);
    w.put(257, 9); // not yet present -> "aa"
    w.put(256, 9); // reset after 27 bits; block = 72 bits
    w.put(0x1FFFFF, 21); w.put(0xFFFFFF, 24); // 45 bits of padding with garbage
    w.put('b', 9);
    w.put('c', 9);
    w.put(257, 9); // "bc"
    const Bytes want{'a', 'a', 'a', 'b', 'c', 'b', 'c'};
    CHECK(unpackLzw(w.out, want.size()) == want);
    CHECK_THROWS_AS(unpackLzw(w.out, 100), FormatError);
}

TEST_CASE("LZW: invalid first code") {
    BitWriter w;
    w.put(300, 9);
    CHECK_THROWS_AS(unpackLzw(w.out, 1), FormatError);
}

TEST_CASE("Unknown method and implausible size") {
    CHECK_THROWS_AS(unpack(Bytes{9, 1, 0, 0, 0, 0}), FormatError);
    CHECK_THROWS_AS(unpack(Bytes{0, 0xFF, 0xFF, 0xFF, 0xFF, 0}), FormatError);
}

TEST_CASE("BMP with two images in one pixel stream, VGA and AMG") {
    Bytes inf;
    put16(inf, 2); put16(inf, 2); put16(inf, 1); put16(inf, 1); put16(inf, 2);
    const Bytes bin = chunkOf("BIN", stored({0x12, 0x34}));
    const auto vga = chunkOf("BMP", cat({chunkOf("INF", inf), bin, chunkOf("VGA", stored({0xAB, 0xCD}))}), true);
    auto im = parseBmp(vga);
    REQUIRE(im.size() == 2);
    CHECK(im[0].pixels == Bytes{0xA1, 0xB2});
    CHECK(im[1].pixels == Bytes{0xC3, 0xD4});

    const auto amg = chunkOf("BMP", cat({chunkOf("INF", inf), bin, chunkOf("AMG", stored({0xA0}))}), true);
    im = parseBmp(amg);
    CHECK(im[0].pixels == Bytes{0x11, 0x02});
    CHECK(im[1].pixels == Bytes{0x13, 0x04});

    CHECK_THROWS_AS(parseBmp(chunkOf("BMP", cat({chunkOf("INF", inf), bin}), true)), FormatError);
    CHECK_THROWS_AS(parseScr(vga), FormatError);
}

TEST_CASE("Palette: conversion and length") {
    Bytes v(768, 0);
    v[3] = 63; v[4] = 32;
    const auto p = parsePalette(chunkOf("VGA", v));
    CHECK(p[1] == Rgb{255, 129, 0});
    v.pop_back();
    CHECK_THROWS_AS(parsePalette(chunkOf("VGA", v)), FormatError);
}

TEST_CASE("Model and CLG") {
    auto d = tinyModel();
    auto m = parseModel(d);
    REQUIRE(m.details.size() == 1);
    REQUIRE(m.details[0].faceCount() == 1);
    Bytes clg;
    for (int i = 0; i < 6; ++i) put16(clg, i == 0);
    put16(clg, 0x41 - 8);
    applyLivery(m, parseLivery(clg));
    CHECK(m.details[0].parts[0].faces[0].zone == 0);

    clg[12] += 1; // no longer hits a face
    CHECK_THROWS_AS(applyLivery(m, parseLivery(clg)), FormatError);
    d[0x4A] = 3; // point index out of range
    CHECK_THROWS_AS(parseModel(d), FormatError);
}

TEST_CASE("Collection TBL: directory with segment pointers") {
    // Four entries (16 bytes of directory), all pointing to the same object from segment 1 (byte 16) on; the offsets in
    // the object count from the start of the segment.
    Bytes d;
    for (int i = 0; i < 4; ++i) { put16(d, 8); put16(d, 1); }
    auto m = tinyModel();
    m[8] = 3; // header byte: points times 2^3
    d.insert(d.end(), m.begin(), m.end());
    const auto c = parseModelCollection(d);
    REQUIRE(c.size() == 4);
    CHECK(c[3].radius == 100);
    CHECK(c[3].shift == 3);
    REQUIRE(c[3].details.size() == 1);
    CHECK(c[3].details[0].flags == 0x40);
    CHECK(c[3].details[0].faceCount() == 1);

    auto z = d;
    z[2] = 0; // segment 0
    CHECK_THROWS_AS(parseModelCollection(z), FormatError);
    for (std::size_t n = 0; n < d.size(); ++n)
        CHECK_THROWS_AS(parseModelCollection(ByteView(d).first(n)), FormatError);
}

TEST_CASE("WLD: records of 20 bytes") {
    Bytes w;
    for (std::uint32_t v : {3u, 0x40000000u, 0xFFFFFF85u, 1000u, 0u}) { put16(w, v & 0xFFFF); put16(w, v >> 16); }
    const auto o = parseWorld(w);
    REQUIRE(o.size() == 1);
    CHECK(o[0].type == 3);
    CHECK(o[0].angle == 0x40000000u);
    CHECK(o[0].x == -123);
    CHECK(o[0].y == 1000);
    CHECK_THROWS_AS(parseWorld(ByteView(w).first(19)), FormatError);
    CHECK_THROWS_AS(parseWorld(Bytes{}), FormatError);
}

TEST_CASE("Every truncated or corrupted file leads to a FormatError at most") {
    const auto model = tinyModel();
    for (std::size_t n = 0; n < model.size(); ++n)
        CHECK_THROWS_AS(parseModel(ByteView(model).first(n)), FormatError);
    unsigned seed = 1;
    auto rnd = [&] { seed = seed * 1103515245u + 12345u; return seed >> 16; };
    for (int i = 0; i < 20000; ++i) {
        auto m = model;
        for (int k = 0; k < 3; ++k) m[rnd() % m.size()] = static_cast<std::uint8_t>(rnd());
        try { (void)parseModel(m); } catch (const FormatError&) {}
    }
}

namespace {
// Two airplanes: table of 9 bytes each, names; texts with 0 as the line end, in a different order.
Bytes tinyFighters() {
    Bytes b;
    put16(b, 4); // "Bbb" stands behind "Aaa"
    b.insert(b.end(), {0, 1, 2, 3, 4, 5, 6});
    put16(b, 0);
    b.insert(b.end(), {2, 9, 9, 9, 9, 9, 9});
    for (char ch : std::string("Aaa")) b.push_back(static_cast<std::uint8_t>(ch));
    b.push_back(0);
    for (char ch : std::string("Bbb")) b.push_back(static_cast<std::uint8_t>(ch));
    b.push_back(0);
    return b;
}
Bytes tinyTexts() {
    Bytes b;
    put16(b, 4);
    put16(b, 0);
    for (char ch : std::string("Two")) b.push_back(static_cast<std::uint8_t>(ch));
    b.push_back(0);
    for (char ch : std::string("One")) b.push_back(static_cast<std::uint8_t>(ch));
    b.push_back(0);
    for (char ch : std::string("two")) b.push_back(static_cast<std::uint8_t>(ch));
    b.push_back(0);
    return b;
}
} // namespace

TEST_CASE("FIGHTER.DAT and FTEXT.DAT: count, names, texts, broken files") {
    const auto f = tinyFighters(), t = tinyTexts();
    const auto v = parseFighters(f, t);
    REQUIRE(v.size() == 2u);
    CHECK(v[0].name == "Bbb");
    CHECK(v[0].design == 0);
    CHECK(v[0].values == std::array<std::uint8_t, 6>{1, 2, 3, 4, 5, 6});
    CHECK(v[0].text == "One two");
    CHECK(v[1].name == "Aaa");
    CHECK(v[1].design == 2);
    CHECK(v[1].text == "Two");
    for (std::size_t n = 0; n < f.size(); ++n)
        CHECK_THROWS_AS(parseFighters(ByteView(f).first(n), t), FormatError);
    for (std::size_t n = 0; n < 4; ++n) CHECK_THROWS_AS(parseFighters(f, ByteView(t).first(n)), FormatError);
    unsigned seed = 7;
    auto rnd = [&] { seed = seed * 1103515245u + 12345u; return seed >> 16; };
    for (int i = 0; i < 5000; ++i) {
        auto a = f, b = t;
        a[rnd() % a.size()] = static_cast<std::uint8_t>(rnd());
        b[rnd() % b.size()] = static_cast<std::uint8_t>(rnd());
        try { (void)parseFighters(a, b); } catch (const FormatError&) {}
    }
}

TEST_CASE("fighterListOrder: ascending by introduction, ties through swaps") {
    // values[0] month, values[1] year. As with the Allies: entry 3 (later) first, then the same date for 0 and 2;
    // swapping 0 to the back puts 2 before 0.
    std::vector<Fighter> f(4);
    f[0].values = {3, 16};
    f[1].values = {10, 15};
    f[2].values = {3, 16};
    f[3].values = {5, 15};
    CHECK(fighterListOrder(f, {0, 1, 2, 3}) == std::vector<std::size_t>{3, 1, 2, 0});
    CHECK(fighterListOrder(f, {}).empty());
    CHECK_THROWS_AS((void)fighterListOrder(f, {0, 7}), std::out_of_range); // invalid number: error, no crash
}

TEST_CASE("PNG: structure and size check") {
    Palette pal{};
    const Bytes px(6, 1);
    const auto png = encodePng(3, 2, px, pal);
    CHECK(std::memcmp(png.data() + 1, "PNG", 3) == 0);
    CHECK_THROWS_AS(encodePng(3, 3, px, pal), FormatError);
}

TEST_CASE("PNG in true color: color type 2, pixels readable uncompressed") {
    const std::vector<std::uint32_t> px{0x112233, 0x445566};
    const auto png = encodePngRgb(2, 1, px);
    REQUIRE(png.size() > 33);
    CHECK(png[24] == 8); // bit depth
    CHECK(png[25] == 2); // RGB
    // raw data: filter byte 0, then R, G, B per pixel
    const Bytes raw{0, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66};
    CHECK(std::search(png.begin(), png.end(), raw.begin(), raw.end()) != png.end());
    CHECK_THROWS_AS(encodePngRgb(2, 2, px), FormatError);
}

namespace {
// Two aces: German (5 victories) and Allied (7), texts and airplanes.
void putStr(Bytes& b, const std::string& s) {
    for (char ch : s) b.push_back(static_cast<std::uint8_t>(ch));
    b.push_back(0);
}
Bytes tinyAces() {
    Bytes b;
    const std::uint8_t side[] = {0, 1}, kills[] = {5, 7};
    Bytes text;
    std::vector<std::size_t> at;
    for (int i = 0; i < 2; ++i) {
        at.push_back(text.size());
        putStr(text, i ? "Bert B" : "Anton A");
        putStr(text, i ? "B" : "A");
        for (int l = 0; l < 7; ++l) putStr(text, l == 0 ? "Bio" + std::to_string(i) : "");
        putStr(text, "T1");
        putStr(text, "T2");
    }
    for (int i = 0; i < 2; ++i) {
        b.push_back(0xFE);
        b.push_back(side[i]);
        b.push_back(1);
        b.push_back(kills[i]);
        put16(b, static_cast<unsigned>(at[static_cast<std::size_t>(i)]));
        b.resize(b.size() + 87, 0xFF);
    }
    b.push_back(0xFD);
    b.insert(b.end(), text.begin(), text.end());
    return b;
}
Bytes tinyAcePlanes() {
    Bytes p;
    put16(p, 0);
    put16(p, 0);
    Bytes body;
    body.push_back(20);
    putStr(body, "Line 1");
    putStr(body, "");
    body.push_back(0xFD);
    body.push_back(18);
    putStr(body, "Second");
    body.push_back(0xFD);
    body.push_back(0xFD);
    const auto second = body.size();
    body.push_back(6);
    putStr(body, "Allied");
    body.push_back(0xFD);
    body.push_back(0xFD);
    p[2] = static_cast<std::uint8_t>(second);
    p.insert(p.end(), body.begin(), body.end());
    return p;
}
} // namespace

TEST_CASE("ACE.DAT and APLANE.DAT: aces, texts, airplanes, order, broken files") {
    const auto a = tinyAces(), p = tinyAcePlanes();
    const auto v = parseAces(a, p);
    REQUIRE(v.size() == 2u);
    CHECK(v[0].name == "Anton A");
    CHECK(v[0].shortName == "A");
    CHECK(v[0].side == 0);
    CHECK(v[0].kills == 5);
    CHECK(v[0].bio[0] == "Bio0");
    CHECK(v[0].bio[6].empty());
    CHECK(v[1].taunt[1] == "T2");
    REQUIRE(v[0].planes.size() == 2u);
    CHECK(v[0].planes[0].type == 20);
    CHECK(v[0].planes[0].lines == std::vector<std::string>{"Line 1", ""});
    CHECK(v[0].planes[1].type == 18);
    REQUIRE(v[1].planes.size() == 1u);
    CHECK(v[1].planes[0].lines == std::vector<std::string>{"Allied"});
    CHECK(fighterIndex(6) == 6);
    CHECK(fighterIndex(12) == -1);
    CHECK(fighterIndex(17) == -1);
    CHECK(fighterIndex(18) == 12);
    CHECK(fighterIndex(27) == 21);
    CHECK(fighterIndex(28) == -1);
    CHECK(aceListOrder(v) == std::vector<std::size_t>{0, 1});

    // Tie: selection sort with swaps, among equal values the last one wins. By hand: [0,2,3,4] -> 3 to the front:
    // [3,2,0,4] -> among 2 and 0 (40 each) 0 wins: [3,0,2,4].
    std::vector<Ace> s(5);
    const std::uint8_t k[] = {40, 10, 40, 50, 10};
    for (std::size_t i = 0; i < 5; ++i) s[i].kills = k[i];
    s[1].side = 1;
    CHECK(aceListOrder(s) == std::vector<std::size_t>{3, 0, 2, 4, 1});

    for (std::size_t n = 0; n < a.size(); ++n) CHECK_THROWS_AS(parseAces(ByteView(a).first(n), p), FormatError);
    for (std::size_t n = 0; n < p.size(); ++n) CHECK_THROWS_AS(parseAces(a, ByteView(p).first(n)), FormatError);
    unsigned seed = 11;
    auto rnd = [&] { seed = seed * 1103515245u + 12345u; return seed >> 16; };
    for (int i = 0; i < 5000; ++i) {
        auto x = a, y = p;
        x[rnd() % x.size()] = static_cast<std::uint8_t>(rnd());
        y[rnd() % y.size()] = static_cast<std::uint8_t>(rnd());
        try { (void)parseAces(x, y); } catch (const FormatError&) {}
    }
}

TEST_CASE("RBM: textured model, broken files") {
    auto putF = [](Bytes& b, float v) { put32(b, std::bit_cast<std::uint32_t>(v)); };
    // One rotating part, one material with texture, one group, one wire, three corners, texture 2 x 2, one pose that
    // moves one corner and the wire.
    auto make = [&](std::uint32_t lastIndex, float x, std::uint32_t poseCorner = 2, std::uint32_t poseWire = 0,
                    float axis = 1, std::uint32_t poseSize = 1) {
        Bytes b{'R', 'B', 'M', '1'};
        for (std::uint32_t n : {1u, 1u, 1u, 1u, 3u, 3u, 2u, 2u, 1u, 1u, 1u}) put32(b, n);
        Bytes name{'F', 'u', 's', 'e', 'l', 'a', 'g', 'e'};
        name.resize(24);
        b.insert(b.end(), name.begin(), name.end());
        for (float v : {0.0f, 1.5f, -2.0f, 0.0f, axis, 0.0f, 2.25f}) putF(b, v);
        b.insert(b.end(), {10, 20, 30, 1});
        for (std::uint32_t n : {0u, 0u, 0u, 3u}) put32(b, n);
        put32(b, 0);
        put32(b, 0);
        for (int i = 0; i < 6; ++i) putF(b, static_cast<float>(i));
        put32(b, 77);
        for (int i = 0; i < 9; ++i) putF(b, i == 0 ? x : static_cast<float>(i));
        for (int i = 0; i < 3; ++i) put16(b, 0), put16(b, 0x8001), put16(b, 32767);
        for (int i = 0; i < 3; ++i) put16(b, 0), put16(b, 65535);
        b.insert(b.end(), {255, 0, 51});
        put32(b, 0);
        put32(b, 1);
        put32(b, lastIndex);
        Bytes pose{'P', 'o', 's', 'e', '+'};
        pose.resize(24);
        b.insert(b.end(), pose.begin(), pose.end());
        put32(b, poseSize);
        put32(b, 1);
        put32(b, poseCorner);
        for (float v : {0.25f, 0.5f, 0.75f}) putF(b, v);
        put32(b, poseWire);
        for (int i = 0; i < 6; ++i) putF(b, static_cast<float>(10 + i));
        for (int i = 0; i < 256; ++i) b.insert(b.end(), {static_cast<std::uint8_t>(i), 0, 0});
        b.insert(b.end(), {1, 2, 3, 4});
        return b;
    };
    const Bytes good = make(2, 0.5f);
    const RbmModel m = parseRbm(good);
    REQUIRE(m.parts.size() == 1);
    CHECK(m.parts[0].name == "Fuselage");
    CHECK(m.parts[0].pivot[1] == 1.5f);
    CHECK(m.parts[0].axis[1] == 1.0f);
    CHECK(m.parts[0].sweep == 2.25f);
    REQUIRE(m.poses.size() == 1);
    CHECK(m.poses[0].name == "Pose+");
    REQUIRE(m.poses[0].corners.size() == 1);
    CHECK(m.poses[0].corners[0].corner == 2);
    CHECK(m.poses[0].corners[0].move[2] == 0.75f);
    REQUIRE(m.poses[0].wires.size() == 1);
    CHECK(m.poses[0].wires[0].a[0] == 10.0f);
    CHECK(m.poses[0].wires[0].b[2] == 15.0f);
    CHECK(m.materials[0].color == Rgb{10, 20, 30});
    CHECK(m.materials[0].textured);
    CHECK(m.wires[0].b[2] == 5.0f);
    CHECK(m.wires[0].sky == 77);
    CHECK(m.pos[0][0] == 0.5f);
    CHECK(m.nrm[2][1] == -1.0f);
    CHECK(m.uv[1][1] == 1.0f);
    CHECK(m.sky == Bytes{255, 0, 51});
    CHECK(m.texels == Bytes{1, 2, 3, 4});
    CHECK(m.texPalette[200].r == 200);

    CHECK_THROWS_AS(parseRbm(make(3, 0.5f)), FormatError);                                 // corner 3 does not exist
    CHECK_THROWS_AS(parseRbm(make(2, std::numeric_limits<float>::quiet_NaN())), FormatError);
    CHECK_THROWS_AS(parseRbm(make(2, 0.5f, 3)), FormatError);       // pose moves corner 3
    CHECK_THROWS_AS(parseRbm(make(2, 0.5f, 2, 1)), FormatError);    // pose moves wire 1
    CHECK_THROWS_AS(parseRbm(make(2, 0.5f, 2, 0, 0.5f)), FormatError); // axis not of length 1
    CHECK_NOTHROW(parseRbm(make(2, 0.5f, 2, 0, 0)));                // axis 0: fixed part
    CHECK_THROWS_AS(parseRbm(make(2, 0.5f, 2, 0, 1, 2)), FormatError); // size of the pose against the header
    CHECK_THROWS_AS(parseRbm({}), FormatError);
    for (std::size_t n = 0; n < good.size(); n += 7) CHECK_THROWS_AS(parseRbm(ByteView(good).first(n)), FormatError);
    auto bad = [&](std::size_t at, std::uint8_t v) {
        Bytes b = good;
        b[at] = v;
        CHECK_THROWS_AS(parseRbm(b), FormatError);
    };
    bad(3, '2');      // tag
    bad(20 + 3, 255); // huge number of corners: stop before requesting memory
    bad(28, 3);       // texture not a power of two
    bad(36 + 3, 255); // huge number of poses
    bad(104, 9);      // group with an unknown part
}

TEST_CASE("Sound: sustained note, broken files") {
    // devices 0x0C (skipped) and 0 (AdLib) with one track each
    auto make = [](Bytes track, std::uint16_t start = 17) {
        Bytes b{0x84, 0, 0x0C, 0, 0};
        put16(b, 999), put16(b, 999); // a foreign track outside the file does no harm
        b.insert(b.end(), {0xFF, 0, 0, 0});
        put16(b, start);
        put16(b, static_cast<std::uint16_t>(track.size()));
        b.insert(b.end(), {0xFF, 0xFF});
        b.insert(b.end(), track.begin(), track.end());
        return b;
    };
    const Bytes held{1, 1, 0, 0xC1, 7, 0, 0xB1, 7, 100, 0, 10, 64, 0, 0x91, 30, 90, 0xF8, 5, 30, 0, 0, 33, 80, 0, 0xFC, 99};
    const HeldNote n = parseHeldNote(make(held));
    CHECK((n.program == 7 && n.volume == 100 && n.note == 33 && n.velocity == 80));
    const Bytes good = make(held);
    CHECK_THROWS_AS(parseHeldNote(make({1, 1, 0, 0x91, 30, 90, 1, 0x81, 30, 0, 0, 0xFC})), FormatError); // released
    const HeldNote off = parseNote(make({1, 1, 0, 0x91, 30, 90, 1, 0x81, 30, 0, 0, 0xFC}));
    CHECK((off.note == 30 && off.velocity == 90 && off.ticks == 1));
    CHECK(parseNote(make({1, 1, 9, 0x91, 30, 90, 0xF8, 5, 30, 0, 7, 30, 0, 0, 0xFC})).ticks == 245); // velocity 0, only the first time
    CHECK(parseNote(make(held)).ticks == 0);
    CHECK_THROWS_AS(parseNote(make({1, 1, 0, 0xFC})), FormatError); // no note
    CHECK_THROWS_AS(parseHeldNote(make({1, 1, 0, 5, 5})), FormatError);                                  // without status
    CHECK_THROWS_AS(parseHeldNote(make(held, 60)), FormatError);
    for (std::size_t k = 0; k + 2 < good.size(); ++k) CHECK_THROWS_AS(parseHeldNote(ByteView(good).first(k)), FormatError);
    CHECK_THROWS_AS(parseSounds({}), FormatError);
    CHECK_THROWS_AS(parseAdlibBank({}), FormatError);
    CHECK_THROWS_AS(parseAdlibBank(good), FormatError);
    std::uint32_t seed = 5;
    auto rnd = [&] { seed = seed * 1103515245u + 12345u; return seed >> 16; };
    for (int i = 0; i < 3000; ++i) {
        Bytes b = good;
        b[rnd() % b.size()] = static_cast<std::uint8_t>(rnd());
        try { (void)parseHeldNote(b); } catch (const FormatError&) {}
    }
}

TEST_CASE("OPL2: pitch, level, envelope") {
    // Sine of the carrier alone: modulator fully attenuated. 343 * 2^4 * 49716 / 2^20 = 260.2 Hz.
    OplChannel c;
    c.op[0] = {0x21, 0x3F, 0xF0, 0x0F, 0};
    c.op[1] = {0x21, 0, 0xF0, 0x0A, 0};
    c.rA0 = 0x57, c.rB0 = 0x31;
    Opl2Voice v;
    CHECK(v.silent());
    CHECK(v.sample() == 0);
    v.set(c);
    int rises = 0, peak = 0, last = 0;
    for (int i = 0; i < Opl2Voice::kRate; ++i) {
        const int s = v.sample();
        rises += last < 0 && s >= 0;
        peak = std::max(peak, s);
        last = s;
    }
    CHECK(rises == doctest::Approx(260).epsilon(0.005));
    CHECK(peak == doctest::Approx(4084).epsilon(0.01));
    // Attenuation by 8 steps of 0.75 dB = 6 dB: half the amplitude.
    c.op[1].r40 = 8;
    v.set(c);
    peak = 0;
    for (int i = 0; i < 1000; ++i) peak = std::max(peak, v.sample());
    CHECK(peak == doctest::Approx(2042).epsilon(0.01));
    // When released the note fades out and goes silent.
    c.rB0 = 0x11;
    v.set(c);
    CHECK_FALSE(v.silent());
    for (int i = 0; i < Opl2Voice::kRate; ++i) v.sample();
    CHECK(v.silent());
    CHECK(v.sample() == 0);
}
