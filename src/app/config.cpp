#include "app/config.h"

#include <charconv>
#include <fstream>

#include "formats/bytes.h"

namespace rb {

std::filesystem::path pathFromUtf8(const std::string& s) {
    return std::filesystem::path(std::u8string(s.begin(), s.end()));
}

static std::string trim(const std::string& s) {
    const auto a = s.find_first_not_of(" \t\r\"");
    if (a == std::string::npos) return {};
    return s.substr(a, s.find_last_not_of(" \t\r\"") - a + 1);
}

// Ganze Zahl von 0 bis max; sonst bleibt die Vorgabe.
static void whole(const std::string& s, int max, int& to) {
    int v = 0;
    const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (ec == std::errc{} && end == s.data() + s.size() && v >= 0 && v <= max) to = v;
}

static void percent(const std::string& s, int max, double& to) {
    int v = -1;
    whole(s, max, v);
    if (v >= 0) to = v / 100.0;
}

Config loadConfig(const std::filesystem::path& exeDir) {
    Config c;
    c.dataDir = pathFromUtf8(RB_GAME_DIR);
    std::ifstream f(exeDir / "redbaron.ini", std::ios::binary);
    std::string line;
    while (std::getline(f, line)) {
        if (line.starts_with("\xEF\xBB\xBF")) line.erase(0, 3);
        const auto eq = line.find('=');
        if (eq == std::string::npos || trim(line).starts_with('#')) continue;
        const auto key = toUpper(trim(line.substr(0, eq))), value = trim(line.substr(eq + 1));
        if (key == "DATENPFAD" && !value.empty()) c.dataDir = pathFromUtf8(value);
        if (key == "VOLLBILD") c.fullscreen = value == "1";
        if (key == "TOTZONE") percent(value, 50, c.joystick.deadZone);
        if (key == "KENNLINIE") percent(value, 100, c.joystick.curve);
        if (key == "ROLLEN_UMKEHREN") c.joystick.invertRoll = value == "1";
        if (key == "HOEHE_UMKEHREN") c.joystick.invertPitch = value == "1";
        if (key == "SEITE_UMKEHREN") c.joystick.invertYaw = value == "1";
        if (key == "GAS_UMKEHREN") c.joystick.invertThrottle = value == "1";
        if (key == "KNOPF_MG") whole(value, 128, c.joystick.gunButton);
        if (key == "KNOPF_BLIP") whole(value, 128, c.joystick.blipButton);
    }
    c.graphicsFile = exeDir / "grafik.ini";
    c.modelDir = exeDir / "modelle";
    return c;
}

namespace {
struct GraphicsKey {
    const char* name;
    bool GraphicsSettings::*field;
};
constexpr GraphicsKey kGraphicsKeys[] = {{"HOHE_AUFLOESUNG", &GraphicsSettings::highRes},
                                         {"ORIGINAL_HIMMEL", &GraphicsSettings::originalSky},
                                         {"ECHTFARBEN", &GraphicsSettings::trueColor},
                                         {"VERFEINERTE_MODELLE", &GraphicsSettings::detailedModels},
                                         {"VERFEINERTE_LANDSCHAFT", &GraphicsSettings::detailedScenery}};
} // namespace

GraphicsSettings loadGraphics(const std::filesystem::path& file) {
    GraphicsSettings s;
    std::ifstream f(file, std::ios::binary);
    std::string line;
    while (std::getline(f, line)) {
        if (line.starts_with("\xEF\xBB\xBF")) line.erase(0, 3);
        const auto eq = line.find('=');
        if (eq == std::string::npos || trim(line).starts_with('#')) continue;
        const auto key = toUpper(trim(line.substr(0, eq))), value = trim(line.substr(eq + 1));
        if (value != "0" && value != "1") continue;
        for (const auto& k : kGraphicsKeys)
            if (key == k.name) s.*k.field = value == "1";
    }
    return s;
}

bool saveGraphics(const std::filesystem::path& file, const GraphicsSettings& s) {
    if (file.empty()) return false;
    auto tmp = file;
    tmp += ".neu";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f << "# Red Baron Native: GRAPHICS OPTIONS (Taste G). Schreibt das Programm selbst; 1 = an, 0 = aus.\r\n";
        for (const auto& k : kGraphicsKeys) f << k.name << '=' << (s.*k.field ? '1' : '0') << "\r\n";
        f.close();
        if (!f) return false;
    }
    std::error_code ec;
    std::filesystem::rename(tmp, file, ec);
    if (ec) std::filesystem::remove(tmp, ec);
    return !ec;
}

} // namespace rb
