#pragma once

#include <filesystem>
#include <map>
#include <optional>
#include <string>

namespace acgc::mods {

// A mod package in .zip form, read fully into memory when it is opened.
// Only stored and deflate entries are accepted. Zip64 archives are rejected.
class Archive {
public:
    // Returns std::nullopt when the file cannot be read or does not look like a valid zip.
    static std::optional<Archive> open(const std::filesystem::path& file);

    // Contents of an entry, or std::nullopt when the archive has no such file.
    [[nodiscard]] std::optional<std::string> read(const std::string& name) const;
    [[nodiscard]] bool contains(const std::string& name) const;
    // All file entries (directories excluded), with '/' separators.
    [[nodiscard]] const std::map<std::string, std::string>& entries() const { return mEntries; }

private:
    std::map<std::string, std::string> mEntries;
};

} // namespace acgc::mods
