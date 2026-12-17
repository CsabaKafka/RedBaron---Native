// Drehbarer 3D-Betrachter fuer die 34 Einzelmodelle.
#include <algorithm>
#include <cstdio>

#include "app/ui.h"
#include "render/raster.h"

namespace rb {
namespace {

// Farbfelder und Farbauswahl im Raster 320x200
constexpr int kFieldX = 298, kFieldY = 30, kFieldW = 18, kFieldH = 12, kFieldStep = 18;
constexpr int kCellW = 12, kCellH = 9, kGridX = (320 - 16 * kCellW) / 2, kGridY = 20;

class ModelViewer : public Screen {
public:
    ModelViewer(App& app, const std::string& first)
        : data_(app.data), font_(app.smallFont), names_(listModels(app.data)),
          pal_(parsePalette(app.data.load("BARON.PAL"))) {
        if (names_.empty()) throw FormatError("Keine Modelle gefunden");
        const auto it = std::find(names_.begin(), names_.end(), toUpper(first));
        if (it != names_.end()) current_ = static_cast<int>(it - names_.begin());
        resetView();
        load(Source::Auto);
    }

    void input(const Input& in, App& app) override {
        switch (in.type) {
        case Input::MouseDown: mouseDown(in); break;
        case Input::MouseUp: dragging_ = false; break;
        case Input::MouseMove:
            if (!dragging_) break;
            view_.yaw += in.dx * 0.012;
            view_.pitch = std::clamp(view_.pitch + in.dy * 0.012, -1.57, 1.57);
            break;
        case Input::Wheel:
            view_.distance = std::clamp(view_.distance * (in.wheel > 0 ? 0.9 : 1 / 0.9), 1.3, 30.0);
            break;
        case Input::KeyDown: keyDown(in, app); break;
        }
    }

    void update(double s) override {
        if (autoRotate_ && !dragging_) view_.yaw += s * 0.7;
    }

    bool animating() const override { return autoRotate_; }

    void draw(Canvas& c) override {
        const int k = high_ ? 4 : 1;
        c.pal = pal_;
        c.fb.resize(320 * k, 200 * k);
        c.fb.clear(nearestColor(pal_, {120, 160, 205}));
        if (!error_.empty()) label(c, font_, error_, 4, 90, {160, 0, 0});
        else renderModel(c.fb, model_.model, view_);
        if (!info_) return;

        label(c, font_, model_.name, 4, 4, {255, 255, 255});
        if (error_.empty()) {
            const auto& d = model_.model.details[view_.detail];
            char s[128];
            std::snprintf(s, sizeof s, "DETAIL %d/%d  %d TEILE  %d FLÄCHEN  %s%s", static_cast<int>(view_.detail) + 1,
                          static_cast<int>(model_.model.details.size()), static_cast<int>(d.parts.size()),
                          static_cast<int>(d.faceCount()), model_.source == Source::Loose ? "LOSE" : "VOLUME",
                          view_.state[1] ? "  BESCHÄDIGT" : "");
            label(c, font_, s, 4, 14, {255, 255, 255});
            drawFields(c);
        }
        footer(c, font_, {"PFEILE: MODELL/DETAIL  D: DRAHT  R: 1x/4x  A: DREHEN  Q: QUELLE",
                          "1-6: FARBE  S: SCHADEN  P: PROPELLER  V: ABZEICHEN  H: INFO  ESC"});
    }

private:
    void resetView() {
        view_.yaw = 2.5;
        view_.pitch = 0.45;
        view_.distance = 2.9;
    }

    void load(Source s) {
        error_.clear();
        selected_ = -1;
        view_.state = {0, 0, 0};
        try {
            model_ = loadModel(data_, names_[static_cast<std::size_t>(current_)], s);
            view_.detail = model_.model.details.size() - 1;
        } catch (const FormatError& e) {
            error_ = e.what();
            model_ = {};
            model_.name = names_[static_cast<std::size_t>(current_)];
        }
        // Welche Zonen kommen in diesem Modell vor?
        zoneUsed_.fill(false);
        for (const auto& d : model_.model.details)
            for (const auto& p : d.parts)
                for (const auto& f : p.faces)
                    if (f.zone >= 0) zoneUsed_[static_cast<std::size_t>(f.zone)] = true;
    }

    void keyDown(const Input& in, App& app) {
        const int n = static_cast<int>(names_.size());
        switch (in.key) {
        case Key::Escape:
            if (selected_ >= 0) selected_ = -1;
            else app.pop();
            break;
        case Key::Left: current_ = (current_ + n - 1) % n; load(Source::Auto); break;
        case Key::Right: current_ = (current_ + 1) % n; load(Source::Auto); break;
        case Key::Up: if (view_.detail + 1 < model_.model.details.size()) ++view_.detail; break;
        case Key::Down: if (view_.detail > 0) --view_.detail; break;
        case Key::Home: resetView(); break;
        case Key::Backspace: view_.zoneColors = kZonePlaceholder; break;
        case Key::Char:
            if (in.ch == 'D') view_.wireframe = !view_.wireframe;
            if (in.ch == 'R') high_ = !high_;
            if (in.ch == 'P') nextState(0);
            if (in.ch == 'S') nextState(1);
            if (in.ch == 'V') nextState(2);
            if (in.ch == 'A') autoRotate_ = !autoRotate_;
            if (in.ch == 'H') info_ = !info_, selected_ = -1;
            if (in.ch == 'Q') {
                const auto other = model_.source == Source::Loose ? Source::Volume : Source::Loose;
                if (data_.has(model_.name + ".TBL", other)) load(other);
            }
            if (in.ch >= '1' && in.ch <= '6') select(in.ch - '1');
            break;
        default: break;
        }
    }

    // Schaltet zur naechsten im Modell vorhandenen Alternative.
    void nextState(std::size_t sw) {
        int n = 1;
        for (const auto& d : model_.model.details)
            for (const auto& p : d.parts)
                if (p.switchId == static_cast<int>(sw)) n = std::max(n, static_cast<int>(p.groupCount));
        view_.state[sw] = (view_.state[sw] + 1) % n;
    }

    void select(int zone) {
        if (info_ && zoneUsed_[static_cast<std::size_t>(zone)]) selected_ = selected_ == zone ? -1 : zone;
    }

    void mouseDown(const Input& in) {
        const int x = static_cast<int>(in.x), y = static_cast<int>(in.y);
        if (selected_ >= 0 && in.button == 1) {
            const int cx = x - kGridX, cy = y - kGridY;
            if (cx >= 0 && cy >= 0 && cx < 16 * kCellW && cy < 16 * kCellH) {
                view_.zoneColors[static_cast<std::size_t>(selected_)] =
                    static_cast<std::uint8_t>(cy / kCellH * 16 + cx / kCellW);
                return;
            }
        }
        if (info_ && x >= kFieldX && x < kFieldX + kFieldW && y >= kFieldY && (y - kFieldY) % kFieldStep < kFieldH &&
            (y - kFieldY) / kFieldStep < 6) {
            const int z = (y - kFieldY) / kFieldStep;
            if (in.button == 1) select(z);
            if (in.button == 3) view_.zoneColors[static_cast<std::size_t>(z)] = kZonePlaceholder[static_cast<std::size_t>(z)];
            return;
        }
        if (selected_ >= 0) selected_ = -1; // Klick daneben schliesst die Auswahl
        else dragging_ = in.button == 1;
    }

    void drawFields(Canvas& c) const {
        const int k = c.scale();
        const auto white = nearestColor(pal_, {255, 255, 255}), black = nearestColor(pal_, {0, 0, 0});
        for (int z = 0; z < 6; ++z) {
            const auto zi = static_cast<std::size_t>(z);
            const int y = kFieldY + z * kFieldStep;
            if (!zoneUsed_[zi]) { // Zone kommt im Modell nicht vor
                c.fb.frameRect(kFieldX * k, y * k, kFieldW * k, kFieldH * k, nearestColor(pal_, {120, 120, 120}));
                continue;
            }
            label(c, font_, std::to_string(z + 1), kFieldX - 9, y + 2, {255, 255, 255});
            c.fb.fillRect(kFieldX * k, y * k, kFieldW * k, kFieldH * k, z == selected_ ? white : black);
            c.fb.fillRect((kFieldX + 1) * k, (y + 1) * k, (kFieldW - 2) * k, (kFieldH - 2) * k, view_.zoneColors[zi]);
        }
        if (selected_ < 0) return;
        c.fb.fillRect((kGridX - 3) * k, (kGridY - 3) * k, (16 * kCellW + 6) * k, (16 * kCellH + 6) * k, black);
        const int active = view_.zoneColors[static_cast<std::size_t>(selected_)];
        for (int i = 0; i < 256; ++i) {
            const int x = (kGridX + i % 16 * kCellW) * k, y = (kGridY + i / 16 * kCellH) * k;
            if (i == active) c.fb.fillRect(x - k, y - k, (kCellW + 1) * k, (kCellH + 1) * k, white);
            c.fb.fillRect(x, y, (kCellW - 1) * k, (kCellH - 1) * k, static_cast<std::uint8_t>(i));
        }
    }

    const GameData& data_;
    const Font& font_;
    std::vector<std::string> names_;
    Palette pal_;
    int current_ = 0;
    LoadedModel model_;
    ModelView view_;
    std::array<bool, 6> zoneUsed_{};
    std::string error_;
    int selected_ = -1;
    bool dragging_ = false, autoRotate_ = false, high_ = true, info_ = true;
};

} // namespace

std::unique_ptr<Screen> makeModelViewer(App& app, const std::string& first) {
    return std::make_unique<ModelViewer>(app, first);
}

} // namespace rb
