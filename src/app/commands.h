// Commands without a window: --export-images, --render-model, --render-screen.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "formats/archive.h"

namespace rb {

// Returns the exit code of the program. args without the program name, UTF-8. modelDir: see App::modelDir.
int runCommand(const std::vector<std::string>& args, const GameData& g,
               const std::function<void(const std::string&)>& print, const std::filesystem::path& modelDir = {});

// Is p inside the folder dir? Protects the game folder from output files.
bool isInside(const std::filesystem::path& p, const std::filesystem::path& dir);

extern const char* const kUsage;

} // namespace rb
