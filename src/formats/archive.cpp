#include "formats/archive.h"

#include <algorithm>
#include <fstream>

namespace rb {

namespace fs = std::filesystem;

std::string pathText(const fs::path& p) {
    auto s = p.u8string();
    return std::string(s.begin(), s.end());
}

Bytes readFile(const fs::path& p) {
    std::ifstream f(p, std::ios::binary | std::ios::ate);
    if (!f) throw FormatError("Datei nicht lesbar: " + pathText(p));
    const auto n = static_cast<std::streamoff>(f.tellg());
    Bytes b(static_cast<std::size_t>(n));
    f.seekg(0);
    if (n > 0 && !f.read(reinterpret_cast<char*>(b.data()), n))
        throw FormatError("Datei nicht vollständig lesbar: " + pathText(p));
    return b;
}

GameData::GameData(const fs::path& folder) : folder_(folder) {
    std::error_code ec;
    if (!fs::is_directory(folder_, ec))
        throw FormatError("Spieleordner nicht gefunden: " + pathText(folder_));

    for (const auto& e : fs::directory_iterator(folder_))
        if (e.is_regular_file(ec)) loose_[toUpper(pathText(e.path().filename()))] = e.path();

    const auto rmfPath = loose_.find("VOLUME.RMF");
    if (rmfPath == loose_.end())
        throw FormatError("VOLUME.RMF fehlt im Spieleordner: " + pathText(folder_));
    const Bytes rmf = readFile(rmfPath->second);
    Reader r(rmf, "VOLUME.RMF");
    r.skip(4);
    const auto count = r.u16();
    for (unsigned v = 0; v < count; ++v) {
        VolumeInfo info;
        info.name = toUpper(r.fixedName(13));
        info.entries = r.u16();
        volumes_.push_back(info);
        contents_.emplace_back();
        // VOLUME.008 hat 0 Eintraege und existiert nicht: normal.
        if (info.entries == 0) continue;

        const auto it = loose_.find(info.name);
        if (it == loose_.end()) throw FormatError("Volume fehlt: " + info.name);
        contents_.back() = readFile(it->second);
        const Bytes& vol = contents_.back();
        for (std::size_t i = 0; i < info.entries; ++i) {
            r.skip(4); // Hash, wird nicht gebraucht
            const std::size_t offset = r.u32();
            Reader h(slice(vol, offset, 17, info.name.c_str()), info.name.c_str());
            const auto name = toUpper(h.fixedName(13));
            const std::size_t size = h.u32();
            (void)slice(vol, offset + 17, size, (info.name + "/" + name).c_str());
            // Doppelte Namen (SIMSNDS.SNG, PROMOTE.SNG) sind inhaltsgleich: erster gilt.
            index_.emplace(name, Entry{contents_.size() - 1, offset + 17, size});
            ++entryCount_;
        }
    }
}

bool GameData::inVolume(const std::string& n) const { return index_.contains(toUpper(n)); }
bool GameData::isLoose(const std::string& n) const { return loose_.contains(toUpper(n)); }

bool GameData::has(const std::string& n, Source s) const {
    switch (s) {
    case Source::Volume: return inVolume(n);
    case Source::Loose: return isLoose(n);
    default: return inVolume(n) || isLoose(n);
    }
}

Source GameData::resolve(const std::string& n, Source s) const {
    if (!has(n, s)) throw FormatError("Datei nicht gefunden: " + n);
    if (s != Source::Auto) return s;
    return isLoose(n) ? Source::Loose : Source::Volume;
}

Bytes GameData::load(const std::string& n, Source s) const {
    const auto key = toUpper(n);
    if (resolve(key, s) == Source::Loose) return readFile(loose_.at(key));
    const auto& e = index_.at(key);
    auto d = slice(contents_[e.volume], e.offset, e.size, key.c_str());
    return Bytes(d.begin(), d.end());
}

std::vector<std::string> GameData::list(const std::string& extension) const {
    const auto ext = toUpper(extension);
    std::vector<std::string> r;
    for (const auto& [n, e] : index_)
        if (n.ends_with(ext)) r.push_back(n);
    for (const auto& [n, p] : loose_)
        if (n.ends_with(ext) && !index_.contains(n)) r.push_back(n);
    std::sort(r.begin(), r.end());
    return r;
}

} // namespace rb
