#pragma once
#include <filesystem>
#include <string>

#include "app/joystick.h"

namespace rb {

struct Config {
    std::filesystem::path dataDir;
    bool fullscreen = false;
    std::filesystem::path graphicsFile; // grafik.ini neben der EXE
    JoystickSettings joystick;
    std::filesystem::path modelDir;     // modelle neben der EXE (texturierte Modelle, *.rbm)
};

std::filesystem::path pathFromUtf8(const std::string& s);
// Liest redbaron.ini neben der EXE. Fehlt sie, gelten die Vorgaben. Wird nie geschrieben.
Config loadConfig(const std::filesystem::path& exeDir);

// Einstellungen aus GRAPHICS OPTIONS (Wunsch des Nutzers: bleiben ueber einen Neustart erhalten).
// Eigene Datei grafik.ini neben der EXE, die das Programm schreibt; redbaron.ini gehoert dem Nutzer.
struct GraphicsSettings {
    bool highRes = false, originalSky = false, trueColor = true, detailedModels = true, detailedScenery = true;
};
// Fehlt die Datei oder ein Eintrag oder ist ein Wert nicht 0/1, gilt fuer ihn die Vorgabe.
GraphicsSettings loadGraphics(const std::filesystem::path& file);
// Schreibt ueber eine Zwischendatei; false, wenn das nicht ging (dann bleibt die alte Datei).
bool saveGraphics(const std::filesystem::path& file, const GraphicsSettings& s);

} // namespace rb
