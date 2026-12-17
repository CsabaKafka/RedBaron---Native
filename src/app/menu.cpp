// Hauptmenue und Untermenue. VORLAEUFIG: Anordnung, Schriftwahl und Farben sind frei gewaehlt,
// solange keine Screenshots in referenz/ liegen (docs/OFFEN.md).
#include <algorithm>
#include <functional>

#include "app/ui.h"

namespace rb {
namespace {

constexpr Rgb kNormal{235, 225, 200}, kActive{255, 220, 60};
constexpr const char* kLater = "Kommt in einer späteren Stufe";

struct Entry {
    std::string text;
    std::function<void(App&)> action; // leer = spaetere Stufe
};

class Menu : public Screen {
public:
    Menu(App& app, std::string title, std::vector<Entry> entries, bool root)
        : font_(app.menuFont), small_(app.smallFont), title_(std::move(title)), entries_(std::move(entries)), root_(root),
          background_(parseScr(app.data.load("MAINMENU.SCR"))), pal_(parsePalette(app.data.load("MAINMENU.PAL"))) {}

    void input(const Input& in, App& app) override {
        const int n = static_cast<int>(entries_.size());
        if (message_) { // Hinweis mit beliebiger Taste oder Klick schliessen
            if (in.type == Input::KeyDown || in.type == Input::MouseDown) message_ = false;
            return;
        }
        if (in.type == Input::MouseMove || in.type == Input::MouseDown) {
            const int hit = entryAt(in.x, in.y);
            if (hit >= 0) active_ = hit;
            if (in.type == Input::MouseDown && in.button == 1 && hit >= 0) choose(app);
            if (in.type == Input::MouseDown && in.button == 3 && !root_) app.pop();
        } else if (in.type == Input::KeyDown) {
            if (in.key == Key::Up) active_ = (active_ + n - 1) % n;
            if (in.key == Key::Down) active_ = (active_ + 1) % n;
            if (in.key == Key::Enter || in.key == Key::Space) choose(app);
            if (in.key == Key::Escape) root_ ? app.quit() : app.pop();
        }
    }

    void draw(Canvas& c) override {
        c.pal = pal_;
        c.fb.resize(320, 200);
        c.fb.blit(background_, 0, 0);
        if (!title_.empty()) label(c, font_, title_, centered(title_), top() - rowHeight() - 4, kNormal);
        for (int i = 0; i < static_cast<int>(entries_.size()); ++i) {
            const auto& t = entries_[static_cast<std::size_t>(i)].text;
            label(c, font_, t, centered(t), top() + i * rowHeight(), i == active_ ? kActive : kNormal);
        }
        if (message_) {
            const int w = textWidth(small_, kLater) + 20, h = small_.height + 14;
            const int x = (320 - w) / 2, y = (200 - h) / 2;
            c.fb.fillRect(x, y, w, h, nearestColor(pal_, {0, 0, 0}));
            c.fb.frameRect(x, y, w, h, nearestColor(pal_, kNormal));
            label(c, small_, kLater, x + 10, y + 7, kNormal);
        }
    }

private:
    int rowHeight() const { return font_.height + 5; }
    int top() const {
        const int n = static_cast<int>(entries_.size());
        return (200 - n * rowHeight()) / 2 + (title_.empty() ? 0 : rowHeight() / 2);
    }
    int centered(const std::string& s) const { return (320 - textWidth(font_, s)) / 2; }
    int entryAt(double x, double y) const {
        for (int i = 0; i < static_cast<int>(entries_.size()); ++i) {
            const auto& t = entries_[static_cast<std::size_t>(i)].text;
            const int ty = top() + i * rowHeight();
            if (y >= ty - 2 && y < ty + rowHeight() - 2 && x >= centered(t) - 6 && x < 320 - centered(t) + 6) return i;
        }
        return -1;
    }
    void choose(App& app) {
        const auto& e = entries_[static_cast<std::size_t>(active_)];
        if (e.action) e.action(app);
        else message_ = true;
    }

    const Font& font_;
    const Font& small_;
    std::string title_;
    std::vector<Entry> entries_;
    bool root_;
    Image background_;
    Palette pal_;
    int active_ = 0;
    bool message_ = false;
};

} // namespace

std::unique_ptr<Screen> makeMainMenu(App& app) {
    return std::make_unique<Menu>(app, "", std::vector<Entry>{
        {"FLY SINGLE MISSION", [](App& a) { a.push(makeSingleMissionMenu(a)); }},
        {"CAREER MENU", {}},
        {"MISSION RECORDER", {}},
        {"PREFERENCES", {}},
        {"FLUGZEUGBETRACHTER", [](App& a) { a.push(makeModelViewer(a)); }},
        {"BILDBETRACHTER", [](App& a) { a.push(makeImageViewer(a)); }},
        {"BEENDEN", [](App& a) { a.quit(); }}}, true);
}

std::unique_ptr<Screen> makeSingleMissionMenu(App& app) {
    return std::make_unique<Menu>(app, "FLY SINGLE MISSION", std::vector<Entry>{
        {"FLY A HISTORIC MISSION", {}},
        {"DOGFIGHT A FAMOUS ACE", {}},
        {"DOGFIGHT A SQUADRON", {}},
        {"BUILD A CUSTOM MISSION", {}},
        {"FLY A CUSTOM MISSION", {}},
        {"ZURÜCK", [](App& a) { a.pop(); }}}, false);
}

} // namespace rb
