#include "app/ui.h"

namespace rb {

App::App(const GameData& g)
    : data(g), menuFont(parseFont(g.load("FONT2.FNT"))), smallFont(parseFont(g.load("FONT3.FNT"))) {}

void App::input(const Input& in) {
    if (running()) stack_.back()->input(in, *this);
    applyChanges();
}

void App::applyChanges() {
    if (popRequested_) {
        popRequested_ = false;
        if (!stack_.empty()) stack_.pop_back();
    }
    if (pending_) stack_.push_back(std::move(pending_));
}

void label(Canvas& c, const Font& f, const std::string& s, int x, int y, Rgb color) {
    const int k = c.scale();
    drawText(c.fb, f, s, (x + 1) * k, (y + 1) * k, nearestColor(c.pal, {0, 0, 0}), k);
    drawText(c.fb, f, s, x * k, y * k, nearestColor(c.pal, color), k);
}

void footer(Canvas& c, const Font& f, const std::vector<std::string>& lines) {
    const int k = c.scale(), step = f.height + 1;
    const int h = static_cast<int>(lines.size()) * step + 2;
    c.fb.fillRect(0, (200 - h) * k, 320 * k, h * k, nearestColor(c.pal, {0, 0, 0}));
    int y = 200 - h + 1;
    for (const auto& s : lines) {
        drawText(c.fb, f, s, 3 * k, y * k, nearestColor(c.pal, {230, 230, 230}), k);
        y += step;
    }
}

} // namespace rb
