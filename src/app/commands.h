// Befehle ohne Fenster: --export-images, --render-model, --render-screen.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "formats/archive.h"

namespace rb {

// Liefert den Rueckgabewert des Programms. args ohne Programmname, UTF-8.
int runCommand(const std::vector<std::string>& args, const GameData& g,
               const std::function<void(const std::string&)>& print);

// Liegt p im Ordner dir? Schuetzt den Spieleordner vor Ausgaben.
bool isInside(const std::filesystem::path& p, const std::filesystem::path& dir);

extern const char* const kUsage;

} // namespace rb
