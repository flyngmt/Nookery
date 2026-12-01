#include "acgc/mods/mods.hpp"

#include "acgc/data.hpp"
#include "mods_archive.hpp"
#include "pc_mods.h"

#include <SDL3/SDL_misc.h>
#include <borealis/io.hpp>
#include <borealis/log.hpp>
#include <nlohmann/json.hpp>

#include "lua.h"
#include "lualib.h"
#include "luacode.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace acgc::mods {
namespace {

constexpr borealis::Log Log{"acgc::mods"};

// Bump when the set of functions exposed to scripts changes incompatibly.
constexpr int kApiVersion = 1;
// Upper bound for one script call. A mod that exceeds it is disabled instead of freezing the game.
constexpr auto kCallBudget = std::chrono::milliseconds(50);
constexpr const char* kModsFolder = "mods";
constexpr const char* kIconCacheFolder = "cache";

struct Mod {
    std::string id;
    std::string displayName;
    std::string version;
    std::string iconPath;
    std::string description;
    lua_State* thread = nullptr;
    int threadRef = LUA_NOREF;
    std::vector<int> frameCallbacks;
    bool failed = false;
};

lua_State* sMain = nullptr;
// deque keeps Mod addresses stable while mods are appended during load.
std::deque<Mod> sMods;
Mod* sRunning = nullptr;
std::uint64_t sFrame = 0;

std::chrono::steady_clock::time_point sDeadline{};
bool sDeadlineActive = false;

// Called by the VM at safepoints. Aborts the running script once its time budget is spent.
void interrupt(lua_State* L, int /*gc*/) {
    if (sDeadlineActive && std::chrono::steady_clock::now() > sDeadline) {
        sDeadlineActive = false;
        luaL_error(L, "time budget exceeded");
    }
}

// Runs a protected call on the mod's thread. Returns false (and logs) on error.
bool call_with_budget(const Mod& mod, lua_State* T, int nargs) {
    sDeadline = std::chrono::steady_clock::now() + kCallBudget;
    sDeadlineActive = true;
    const int status = lua_pcall(T, nargs, 0, 0);
    sDeadlineActive = false;
    if (status != LUA_OK) {
        const char* message = lua_tostring(T, -1);
        Log.error("mod '{}' error: {}", mod.id, message != nullptr ? message : "unknown error");
        lua_pop(T, 1);
        return false;
    }
    return true;
}

// ---- Script API (API version 1) ----------------------------------------------------------

int api_log(lua_State* L) {
    const char* message = luaL_checkstring(L, 1);
    Log.info("[{}] {}", sRunning != nullptr ? sRunning->id : std::string("?"), message);
    return 0;
}

int api_on_frame(lua_State* L) {
    luaL_checktype(L, 1, LUA_TFUNCTION);
    if (sRunning != nullptr) {
        sRunning->frameCallbacks.push_back(lua_ref(L, 1));
    }
    return 0;
}

int api_set_clock_offset_ms(lua_State* L) {
    const double milliseconds = luaL_checknumber(L, 1);
    pc_mods_set_clock_offset_ms(static_cast<long long>(milliseconds));
    return 0;
}

void install_api(lua_State* T) {
    lua_newtable(T);
    lua_pushcfunction(T, api_log, "log");
    lua_setfield(T, -2, "log");
    lua_pushcfunction(T, api_on_frame, "on_frame");
    lua_setfield(T, -2, "on_frame");
    lua_pushcfunction(T, api_set_clock_offset_ms, "set_clock_offset_ms");
    lua_setfield(T, -2, "set_clock_offset_ms");
    lua_setglobal(T, "acgc");
}

// ---- Loading -----------------------------------------------------------------------------

// A mod's files come from a folder or from a zip archive. Paths are relative to the mod root.
struct Package {
    std::string label;                  // name used in log messages
    std::filesystem::path folder;       // folder mods
    std::optional<Archive> archive;     // zip mods
    std::string prefix;                 // zip mods: folder inside the archive, e.g. "hello-test/", or empty

    std::optional<std::string> read(const std::string& relative) const {
        if (archive) {
            return archive->read(prefix + relative);
        }
        std::ifstream file(folder / relative, std::ios::binary);
        if (!file) {
            return std::nullopt;
        }
        return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    }
};

// Keeps only characters that are safe in a folder name.
std::string safe_name(std::string text) {
    for (char& c : text) {
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '-' && c != '_') {
            c = '_';
        }
    }
    return text;
}

// Returns a file path RmlUi can load. Icons inside a zip are extracted to a cache folder first.
std::string icon_file(const Package& package, const std::string& id, const std::string& icon) {
    if (!package.archive) {
        const std::filesystem::path file = package.folder / icon;
        std::error_code error;
        return std::filesystem::is_regular_file(file, error) ? borealis::io::fs_path_to_string(file) : std::string{};
    }
    const auto bytes = package.read(icon);
    if (!bytes) {
        return {};
    }
    const std::filesystem::path folder =
        acgc::data::configured_data_path() / kIconCacheFolder / kModsFolder / safe_name(id);
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    const std::filesystem::path target = folder / std::filesystem::path(icon).filename();
    std::ofstream out(target, std::ios::binary | std::ios::trunc);
    if (!out) {
        return {};
    }
    out.write(bytes->data(), static_cast<std::streamsize>(bytes->size()));
    return out ? borealis::io::fs_path_to_string(target) : std::string{};
}

bool load_mod(const Package& package) {
    const auto manifestText = package.read("mod.json");
    if (!manifestText) {
        Log.warn("Skipping '{}': mod.json not found", package.label);
        return false;
    }

    nlohmann::json manifest;
    try {
        manifest = nlohmann::json::parse(*manifestText);
    } catch (const std::exception& error) {
        Log.warn("Skipping '{}': invalid mod.json: {}", package.label, error.what());
        return false;
    }

    const std::string id = manifest.value("id", std::string{});
    const std::string displayName = manifest.value("name", id);
    const std::string version = manifest.value("version", std::string{"0"});
    const int apiVersion = manifest.value("api_version", 0);
    const std::string entry = manifest.value("entry", std::string{"main.luau"});
    const std::string icon = manifest.value("icon", std::string{});
    const std::string description = manifest.value("description", std::string{});

    if (id.empty()) {
        Log.warn("Skipping '{}': mod.json has no 'id'", package.label);
        return false;
    }
    if (apiVersion != kApiVersion) {
        Log.warn("Skipping mod '{}': requires API {}, host provides {}", id, apiVersion, kApiVersion);
        return false;
    }
    for (const Mod& existing : sMods) {
        if (existing.id == id) {
            Log.warn("Skipping '{}': a mod with id '{}' is already loaded", package.label, id);
            return false;
        }
    }

    // The icon is optional. A declared icon that does not exist is reported and ignored.
    std::string iconPath;
    if (!icon.empty()) {
        iconPath = icon_file(package, id, icon);
        if (iconPath.empty()) {
            Log.warn("Mod '{}' declares icon '{}', but the file was not found", id, icon);
        }
    }

    const auto sourceText = package.read(entry);
    if (!sourceText) {
        Log.warn("Skipping mod '{}': entry script '{}' not found", id, entry);
        return false;
    }
    const std::string& source = *sourceText;

    Mod& mod = sMods.emplace_back();
    mod.id = id;
    mod.displayName = displayName;
    mod.version = version;
    mod.iconPath = iconPath;
    mod.description = description;

    // Each mod runs in its own thread with a sandboxed global table, so one mod cannot
    // change globals seen by another.
    mod.thread = lua_newthread(sMain);
    mod.threadRef = lua_ref(sMain, -1);
    lua_pop(sMain, 1);
    luaL_sandboxthread(mod.thread);
    install_api(mod.thread);

    lua_CompileOptions options{};
    options.optimizationLevel = 1;
    options.debugLevel = 1;
    size_t bytecodeSize = 0;
    char* bytecode = luau_compile(source.data(), source.size(), &options, &bytecodeSize);
    const int status = luau_load(mod.thread, ("=" + entry).c_str(), bytecode, bytecodeSize, 0);
    std::free(bytecode);
    if (status != LUA_OK) {
        const char* message = lua_tostring(mod.thread, -1);
        Log.error("mod '{}' failed to compile: {}", id, message != nullptr ? message : "unknown error");
        lua_pop(mod.thread, 1);
        mod.failed = true;
        return false;
    }

    sRunning = &mod;
    const bool ok = call_with_budget(mod, mod.thread, 0);
    sRunning = nullptr;
    if (!ok) {
        mod.failed = true;
        return false;
    }

    Log.info("Loaded mod '{}' v{}", id, version);
    return true;
}

// A zip may hold its mod at the root (mod.json) or inside one folder (<folder>/mod.json).
std::optional<std::string> manifest_prefix(const Archive& archive) {
    for (const auto& [name, contents] : archive.entries()) {
        (void)contents;
        if (name == "mod.json") {
            return std::string{};
        }
        const auto slash = name.find('/');
        if (slash != std::string::npos && name.substr(slash + 1) == "mod.json" && name.find('/', slash + 1) == std::string::npos) {
            return name.substr(0, slash + 1);
        }
    }
    return std::nullopt;
}

bool has_zip_extension(const std::filesystem::path& path) {
    std::string extension = path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return extension == ".zip";
}

} // namespace

void load() noexcept {
    shutdown();

    try {
        sMain = luaL_newstate();
        luaL_openlibs(sMain);
        luaL_sandbox(sMain);
        lua_callbacks(sMain)->interrupt = interrupt;

        const std::filesystem::path root = acgc::data::configured_data_path() / kModsFolder;
        std::error_code error;
        if (!std::filesystem::is_directory(root, error)) {
            Log.info("No mods folder at '{}'", borealis::io::fs_path_to_string(root));
            return;
        }

        std::vector<std::filesystem::path> candidates;
        for (const auto& entry : std::filesystem::directory_iterator(root, error)) {
            if (entry.is_directory() || has_zip_extension(entry.path())) {
                candidates.push_back(entry.path());
            }
        }
        std::sort(candidates.begin(), candidates.end());

        for (const auto& candidate : candidates) {
            const std::string label = borealis::io::fs_path_to_string(candidate);
            try {
                if (std::filesystem::is_directory(candidate, error)) {
                    load_mod(Package{.label = label, .folder = candidate});
                    continue;
                }
                auto archive = Archive::open(candidate);
                if (!archive) {
                    Log.warn("Skipping '{}': not a readable zip package", label);
                    continue;
                }
                const auto prefix = manifest_prefix(*archive);
                if (!prefix) {
                    Log.warn("Skipping '{}': no mod.json found in the package", label);
                    continue;
                }
                load_mod(Package{.label = label, .archive = std::move(archive), .prefix = *prefix});
            } catch (const std::exception& exception) {
                Log.error("Failed to load mod '{}': {}", label, exception.what());
            }
        }
    } catch (const std::exception& exception) {
        Log.error("Mod host failed to start: {}", exception.what());
    }
}

void shutdown() noexcept {
    if (sMain != nullptr) {
        for (Mod& mod : sMods) {
            for (int ref : mod.frameCallbacks) {
                lua_unref(sMain, ref);
            }
            lua_unref(sMain, mod.threadRef);
        }
        lua_close(sMain);
        sMain = nullptr;
    }
    sMods.clear();
    sRunning = nullptr;
    sFrame = 0;
}

void run_frame() noexcept {
    if (sMain == nullptr) {
        return;
    }

    for (Mod& mod : sMods) {
        if (mod.failed) {
            continue;
        }
        for (int ref : mod.frameCallbacks) {
            lua_getref(mod.thread, ref);
            lua_pushnumber(mod.thread, static_cast<double>(sFrame));
            sRunning = &mod;
            const bool ok = call_with_budget(mod, mod.thread, 1);
            sRunning = nullptr;
            if (!ok) {
                mod.failed = true;
                Log.warn("mod '{}' disabled after an error", mod.id);
                break;
            }
        }
    }
    ++sFrame;
}

bool open_folder() noexcept {
    try {
        const std::filesystem::path root = acgc::data::configured_data_path() / kModsFolder;
        std::error_code error;
        std::filesystem::create_directories(root, error);
        // file:// URLs need forward slashes and percent-encoded spaces.
        std::string url = "file:///" + borealis::io::fs_path_to_string(root);
        std::replace(url.begin(), url.end(), '\\', '/');
        for (std::size_t at = url.find(' '); at != std::string::npos; at = url.find(' ', at + 3)) {
            url.replace(at, 1, "%20");
        }
        return SDL_OpenURL(url.c_str());
    } catch (const std::exception& exception) {
        Log.error("Could not open the mods folder: {}", exception.what());
        return false;
    }
}

std::vector<ModInfo> loaded_mods() {
    std::vector<ModInfo> result;
    result.reserve(sMods.size());
    for (const Mod& mod : sMods) {
        result.push_back(ModInfo{mod.id, mod.displayName, mod.version, mod.iconPath, mod.description, mod.failed});
    }
    return result;
}

} // namespace acgc::mods

extern "C" void pc_mods_frame(void) {
    acgc::mods::run_frame();
}
