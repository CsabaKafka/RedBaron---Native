#include "app/ui.h"

namespace rb {

App::App(const GameData& g)
    : data(g), menuFont(parseFont(g.load("FONT2.FNT"))), smallFont(parseFont(g.load("FONT3.FNT"))) {}

void App::input(const Input& in) {
    if (in.type == Input::MouseMove || in.type == Input::MouseDown || in.type == Input::MouseUp)
        mouse_ = std::pair{in.x, in.y};
    if (in.type == Input::MouseLeave) mouse_.reset();
    if (in.type == Input::KeyUp) {
        // Loslassen erfahren alle offenen Bildschirme, damit unter einem Menue keine Taste haengen bleibt.
        for (auto& s : stack_) s->input(in, *this);
    } else if (running()) {
        // Taste G oeffnet GRAPHICS OPTIONS auf jedem Bildschirm und schliesst es wieder (Wunsch des Nutzers).
        if (in.type == Input::KeyDown && in.key == Key::Char && in.ch == 'G') {
            if (stack_.back()->isGraphicsMenu()) closeGraphicsMenu();
            else push(makeGraphicsMenu(*this));
        } else {
            stack_.back()->input(in, *this);
        }
    }
    applyChanges();
}

void App::applyChanges() {
    if (popRequested_) {
        popRequested_ = false;
        if (!stack_.empty()) stack_.pop_back();
    }
    if (pending_) stack_.push_back(std::move(pending_));
    // Nach GRAPHICS OPTIONS erfaehrt der Bildschirm darunter, wo die Maus jetzt steht; seine
    // Hervorhebung und sein Mauszeiger stammen sonst noch vom Oeffnen.
    if (resume_) {
        resume_ = false;
        if (running()) {
            Input m;
            m.type = mouse_ ? Input::MouseMove : Input::MouseLeave;
            if (mouse_) m.x = mouse_->first, m.y = mouse_->second;
            stack_.back()->input(m, *this);
            applyChanges();
        }
    }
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
