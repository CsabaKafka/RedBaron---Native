// Bildbetrachter fuer alle SCR- und BMP-Dateien.
#include <algorithm>

#include "app/ui.h"

namespace rb {
namespace {

class ImageViewer : public Screen {
public:
    ImageViewer(App& app, const std::string& first)
        : data_(app.data), font_(app.smallFont), names_(listImages(app.data)), palettes_(app.data.list(".PAL")) {
        if (names_.empty()) throw FormatError("Keine Bilder gefunden");
        const auto it = std::find(names_.begin(), names_.end(), toUpper(first));
        if (it != names_.end()) current_ = static_cast<int>(it - names_.begin());
        load(Source::Auto);
    }

    void input(const Input& in, App& app) override {
        if (in.type == Input::Wheel && !overview_) zoom_ = std::clamp(zoom_ + (in.wheel > 0 ? 1 : -1), 1, 8);
        if (in.type == Input::MouseDown) {
            if (in.button == 3) app.pop();
            else if (in.button == 1) step(1);
        }
        if (in.type != Input::KeyDown) return;
        switch (in.key) {
        case Key::Escape: app.pop(); break;
        case Key::Left: step(-1); break;
        case Key::Right: step(1); break;
        case Key::Up: changePalette(-1); break;
        case Key::Down: changePalette(1); break;
        case Key::PageUp: changeFrame(-1); break;
        case Key::PageDown: changeFrame(1); break;
        case Key::Enter:
        case Key::Space: if (frames_.size() > 1) overview_ = !overview_; break;
        case Key::Char:
            if (in.ch == 'H') pinned_ = !pinned_, shown_ = pinned_ ? shown_ : 99;
            if (in.ch == 'Q') switchSource();
            if (in.ch == 'P') selectPalette(defaultPalette(data_, name()));
            break;
        default: break;
        }
    }

    void update(double s) override { shown_ += s; }

    void draw(Canvas& c) override {
        c.pal = pal_;
        // Uebersicht in 4-facher Aufloesung, damit auch grosse Bildfolgen ganz sichtbar sind.
        const int k = overview_ ? 4 : 1;
        c.fb.resize(320 * k, 200 * k);
        c.fb.clear(nearestColor(pal_, {60, 60, 70}));
        const bool full = isScreen();
        if (!error_.empty()) {
            label(c, font_, error_, 4, 90, {255, 120, 120});
        } else if (overview_) {
            int scale = 4;
            while (scale > 1 && layout(c, scale, false) > 176 * 4) --scale;
            layout(c, scale, true);
        } else {
            const auto& im = frames_[static_cast<std::size_t>(frame_)];
            const int area = full ? 200 : 176;
            c.fb.blit(im, (320 - im.width * zoom_) / 2, (area - im.height * zoom_) / 2, zoom_);
        }
        // Bei Vollbildern verschwindet die Zeile nach 4 Sekunden, H haelt sie fest.
        if (full && !pinned_ && shown_ > 4) return;
        footer(c, font_, {info(), "PFEILE: BILD/PALETTE  LEER: ÜBERSICHT  Q: QUELLE  H: INFO  ESC"});
    }

private:
    const std::string& name() const { return names_[static_cast<std::size_t>(current_)]; }
    bool isScreen() const { return name().ends_with(".SCR"); }

    std::string info() const {
        std::string s = std::to_string(current_ + 1) + "/" + std::to_string(names_.size()) + " " + name();
        if (!frames_.empty()) {
            if (overview_) {
                s += "  " + std::to_string(frames_.size()) + " BILDER";
            } else {
                const auto& im = frames_[static_cast<std::size_t>(frame_)];
                s += "  " + std::to_string(frame_ + 1) + "/" + std::to_string(frames_.size()) + "  " +
                     std::to_string(im.width) + "x" + std::to_string(im.height);
            }
        }
        s += "  " + palName_ + (assumed_ ? "?" : "");
        return s + (source_ == Source::Loose ? "  LOSE" : "  VOLUME");
    }

    // Ordnet alle Einzelbilder zeilenweise an und liefert die benoetigte Hoehe.
    int layout(Canvas& c, int scale, bool paint) const {
        int x = 4, y = 4, row = 0;
        for (const auto& im : frames_) {
            const int w = im.width * scale, h = im.height * scale;
            if (x > 4 && x + w > c.fb.width - 4) {
                x = 4;
                y += row + 6;
                row = 0;
            }
            if (paint) c.fb.blit(im, x, y, scale);
            x += w + 6;
            row = std::max(row, h);
        }
        return y + row;
    }

    void step(int d) {
        const int n = static_cast<int>(names_.size());
        current_ = (current_ + d + n) % n;
        load(Source::Auto);
    }

    void changeFrame(int d) {
        if (frames_.empty()) return;
        const int n = static_cast<int>(frames_.size());
        if (overview_) overview_ = false;
        else frame_ = (frame_ + d + n) % n;
    }

    void switchSource() {
        const auto other = source_ == Source::Loose ? Source::Volume : Source::Loose;
        if (data_.has(name(), other)) load(other);
    }

    void changePalette(int d) {
        const int n = static_cast<int>(palettes_.size());
        const auto it = std::find(palettes_.begin(), palettes_.end(), palName_);
        const int i = it == palettes_.end() ? 0 : static_cast<int>(it - palettes_.begin());
        selectPalette({palettes_[static_cast<std::size_t>((i + d + n) % n)], false});
        shown_ = 0;
    }

    void selectPalette(const PaletteChoice& p) {
        palName_ = p.name;
        assumed_ = p.assumed;
        try {
            pal_ = parsePalette(data_.load(p.name));
        } catch (const FormatError& e) {
            error_ = e.what();
        }
    }

    void load(Source s) {
        frames_.clear();
        error_.clear();
        frame_ = 0;
        zoom_ = 1;
        shown_ = 0;
        try {
            source_ = data_.resolve(name(), s);
            frames_ = parseImageFile(data_.load(name(), source_));
        } catch (const FormatError& e) {
            error_ = e.what();
        }
        overview_ = frames_.size() > 1;
        selectPalette(defaultPalette(data_, name()));
    }

    const GameData& data_;
    const Font& font_;
    std::vector<std::string> names_, palettes_;
    int current_ = 0, frame_ = 0, zoom_ = 1;
    std::vector<Image> frames_;
    Palette pal_{};
    std::string palName_, error_;
    Source source_ = Source::Volume;
    bool assumed_ = false, overview_ = false, pinned_ = false;
    double shown_ = 0;
};

} // namespace

std::unique_ptr<Screen> makeImageViewer(App& app, const std::string& first) {
    return std::make_unique<ImageViewer>(app, first);
}

} // namespace rb
