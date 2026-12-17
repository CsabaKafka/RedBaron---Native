#include "app/config.h"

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
    }
    return c;
}

} // namespace rb
