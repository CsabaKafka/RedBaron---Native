// VOLUME.RMF, VOLUME.001 and following, and loose files in the game folder. Opens files read-only.
#pragma once
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "formats/bytes.h"

namespace rb {

struct VolumeInfo {
    std::string name;
    std::size_t entries = 0;
};

// Auto = loose file before volume (ASSUMPTION, see docs/OPEN.md).
enum class Source { Auto, Volume, Loose };

class GameData {
public:
    explicit GameData(const std::filesystem::path& folder);

    const std::filesystem::path& folder() const { return folder_; }
    const std::vector<VolumeInfo>& volumes() const { return volumes_; }
    std::size_t entryCount() const { return entryCount_; }
    std::size_t uniqueCount() const { return index_.size(); }

    bool inVolume(const std::string& name) const;
    bool isLoose(const std::string& name) const;
    bool has(const std::string& name, Source s = Source::Auto) const;

    // Resolves Auto. Throws FormatError if the file is missing in the source.
    Source resolve(const std::string& name, Source s) const;
    Bytes load(const std::string& name, Source s = Source::Auto) const;

    // All names with extension (e.g. ".BMP"), sorted, without duplicates.
    std::vector<std::string> list(const std::string& extension) const;

private:
    struct Entry {
        std::size_t volume = 0; // index into contents_
        std::size_t offset = 0;
        std::size_t size = 0;
    };
    std::filesystem::path folder_;
    std::vector<VolumeInfo> volumes_;
    std::vector<Bytes> contents_;
    std::map<std::string, Entry> index_;
    std::map<std::string, std::filesystem::path> loose_;
    std::size_t entryCount_ = 0;
};

// Reads a file completely (read-only).
Bytes readFile(const std::filesystem::path& p);

// Path as UTF-8 text for messages.
std::string pathText(const std::filesystem::path& p);

} // namespace rb
