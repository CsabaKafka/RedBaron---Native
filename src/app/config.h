#pragma once
#include <filesystem>
#include <string>

namespace rb {

struct Config {
    std::filesystem::path dataDir;
    bool fullscreen = false;
};

std::filesystem::path pathFromUtf8(const std::string& s);
// Liest redbaron.ini neben der EXE. Fehlt sie, gelten die Vorgaben. Wird nie geschrieben.
Config loadConfig(const std::filesystem::path& exeDir);

} // namespace rb
