#include "render/framebuffer.h"

#include <algorithm>

namespace rb {

void Framebuffer::resize(int w, int h) {
    width = w;
    height = h;
    px.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0);
}

void Framebuffer::clear(std::uint8_t c) { std::fill(px.begin(), px.end(), c); }

void Framebuffer::fillRect(int x, int y, int w, int h, std::uint8_t c) {
    const int x1 = std::min(width, x + w), y1 = std::min(height, y + h);
    for (int yy = std::max(0, y); yy < y1; ++yy)
        for (int xx = std::max(0, x); xx < x1; ++xx) px[index(xx, yy)] = c;
}

void Framebuffer::frameRect(int x, int y, int w, int h, std::uint8_t c) {
    fillRect(x, y, w, 1, c);
    fillRect(x, y + h - 1, w, 1, c);
    fillRect(x, y, 1, h, c);
    fillRect(x + w - 1, y, 1, h, c);
}

void Framebuffer::blit(const Image& im, int x, int y, int scale) {
    for (int yy = 0; yy < im.height * scale; ++yy)
        for (int xx = 0; xx < im.width * scale; ++xx)
            put(x + xx, y + yy, im.pixels[static_cast<std::size_t>(yy / scale * im.width + xx / scale)]);
}

// Naechstes Zeichen als Codepage-437-Code, '?' bei Unbekanntem.
static int nextCode(std::string_view s, std::size_t& i) {
    const auto c = static_cast<unsigned char>(s[i++]);
    if (c < 0x80) return c;
    const unsigned d = i < s.size() ? static_cast<unsigned char>(s[i]) : 0;
    while (i < s.size() && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) ++i;
    if (c == 0xC3) switch (d) {
        case 0xA4: return 132; // ä
        case 0xB6: return 148; // ö
        case 0xBC: return 129; // ü
        case 0x84: return 142; // Ä
        case 0x96: return 153; // Ö
        case 0x9C: return 154; // Ü
        case 0x9F: return 225; // ß
        }
    return '?';
}

static const char* spelled(int code) {
    switch (code) {
    case 132: return "ae";
    case 148: return "oe";
    case 129: return "ue";
    case 142: return "AE";
    case 153: return "OE";
    case 154: return "UE";
    case 225: return "ss";
    default: return nullptr;
    }
}

static bool hasInk(const Glyph& g) {
    return std::any_of(g.rows.begin(), g.rows.end(), [](auto b) { return b != 0; });
}

// Ruft fn(Glyph) fuer jedes darstellbare Zeichen auf.
template <class F>
static void eachGlyph(const Font& f, std::string_view s, F fn) {
    for (std::size_t i = 0; i < s.size();) {
        const int code = nextCode(s, i);
        const Glyph* g = f.glyph(code);
        if (const char* alt = spelled(code); alt && (!g || !hasInk(*g))) {
            for (; *alt; ++alt)
                if (auto* a = f.glyph(*alt)) fn(*a);
        } else if (g) {
            fn(*g);
        }
    }
}

int textWidth(const Font& f, std::string_view s, int scale) {
    int w = 0;
    eachGlyph(f, s, [&](const Glyph& g) { w += g.width * scale; });
    return w;
}

void drawText(Framebuffer& fb, const Font& f, std::string_view s, int x, int y, std::uint8_t color, int scale) {
    eachGlyph(f, s, [&](const Glyph& g) {
        for (int yy = 0; yy < f.height; ++yy)
            for (int xx = 0; xx < g.width; ++xx)
                if (f.pixel(g, xx, yy)) fb.fillRect(x + xx * scale, y + yy * scale, scale, scale, color);
        x += g.width * scale;
    });
}

std::vector<std::string> wrapText(const Font& f, std::string_view s, int maxWidth) {
    std::vector<std::string> lines;
    std::size_t start = 0;
    while (true) {
        while (start < s.size() && s[start] == ' ') ++start;
        if (start >= s.size()) break;
        // Ende des ersten Worts, dann so viele weitere Woerter wie passen
        std::size_t end = s.find(' ', start);
        if (end == std::string_view::npos) end = s.size();
        while (end < s.size()) {
            std::size_t next = end;
            while (next < s.size() && s[next] == ' ') ++next;
            if (next >= s.size()) break;
            std::size_t wordEnd = s.find(' ', next);
            if (wordEnd == std::string_view::npos) wordEnd = s.size();
            if (textWidth(f, s.substr(start, wordEnd - start)) > maxWidth) break;
            end = wordEnd;
        }
        lines.emplace_back(s.substr(start, end - start));
        start = end;
    }
    return lines;
}

} // namespace rb
