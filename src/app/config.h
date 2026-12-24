#pragma once
#include <filesystem>
#include <string>

#include "app/joystick.h"

namespace rb {

struct Config {
    std::filesystem::path dataDir;
    bool fullscreen = false;
    std::filesystem::path graphicsFile; // graphics.ini next to the EXE
    JoystickSettings joystick;
    std::filesystem::path modelDir;     // models next to the EXE (textured models, *.rbm)
};

std::filesystem::path pathFromUtf8(const std::string& s);
// Reads redbaron.ini next to the EXE. If it is missing, the defaults apply. It is never written.
Config loadConfig(const std::filesystem::path& exeDir);

// Settings from GRAPHICS OPTIONS, kept across a restart. Separate file graphics.ini next to the EXE, written by the
// program; redbaron.ini belongs to the player. If graphics.ini does not exist yet, the file grafik.ini of earlier
// versions is read.
struct GraphicsSettings {
    bool highRes = false, originalSky = false, trueColor = true, detailedModels = true, detailedScenery = true;
};
// If the file or an entry is missing or a value is not 0/1, its default applies.
GraphicsSettings loadGraphics(const std::filesystem::path& file);
// Writes through a temporary file; false if that failed (then the old file stays).
bool saveGraphics(const std::filesystem::path& file, const GraphicsSettings& s);

} // namespace rb
