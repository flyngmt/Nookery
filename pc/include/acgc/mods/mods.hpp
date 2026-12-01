#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace acgc::mods {

struct ModInfo {
    std::string id;
    std::string displayName; // from mod.json "name"; defaults to id
    std::string version;
    std::string iconPath;    // absolute path to the icon, empty when none
    std::string description; // from mod.json "description"; may be empty
    bool failed = false;
};

// Opens <data folder>/mods in the file manager, creating it when missing.
bool open_folder() noexcept;

// Mods discovered by the last load(), in load order. Includes mods that failed.
[[nodiscard]] std::vector<ModInfo> loaded_mods();

// Scans <data folder>/mods, loads each mod's mod.json and entry script into its own
// sandboxed Luau thread. Call once after the UI localization catalog is loaded.
void load() noexcept;
void shutdown() noexcept;

// Runs the per-frame callbacks registered by mods. Called from game_main() via pc_mods_frame().
void run_frame() noexcept;

} // namespace acgc::mods
