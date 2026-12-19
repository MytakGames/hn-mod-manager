#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "core/Game.h"
#include "core/Storage.h"

namespace hn {

namespace fs = std::filesystem;

// Data read from a mod's .uplugin file.
struct PluginInfo {
    std::string pluginName;  // file name of the .uplugin, without extension
    std::string friendlyName;
    std::string version;
    std::string description;
    std::string author;
    fs::path folder;         // folder that holds the .uplugin
    fs::path icon;           // Resources\Icon128.png, empty if missing
    std::uintmax_t pakBytes = 0;
};

enum class ModState { Installed, Update, Missing, NoGame };
enum class InstallHow { None, Workshop, ModsFolder, PaksFolder };

struct ModStatus {
    ModEntry entry;
    ModState state = ModState::NoGame;
    InstallHow how = InstallHow::None;
    fs::path installedPath;              // folder or .pak to remove / open
    std::optional<fs::path> workshopCopy;  // Steam download on this PC (source for one-click installs)
    std::optional<PluginInfo> info;      // from the installed copy, else from the workshop copy

    std::string displayName() const;     // FriendlyName, else the list name with spaces
};

// Another mod found in HelloNeighbor\Mods that is not in the user's list.
struct LocalMod {
    PluginInfo info;
    fs::path folder;
};

std::optional<PluginInfo> readPlugin(const fs::path& folder);
// Finds the folder with a .uplugin inside `root` (root itself or up to two levels down).
std::optional<fs::path> findPluginFolder(const fs::path& root);

std::vector<ModStatus> scanMods(const std::vector<ModEntry>& mods, const GameInstall* game);
std::vector<LocalMod> scanOtherMods(const std::vector<ModStatus>& listed, const GameInstall& game);

// --- install / remove (slow: run off the UI thread) ---------------------------
struct OpResult {
    bool ok = false;
    std::string error;   // translation key suffix: "copy", "no_plugin", "zip", "no_pak", "remove", "busy"
    std::string detail;  // system message or path, for the toast
    fs::path path;       // where the mod ended up
};

// Copies a whole mod folder (with its .uplugin) into HelloNeighbor\Mods\<plugin>.
OpResult installModFolder(const fs::path& source, const GameInstall& game);
// Extracts a .zip (Windows tar) and installs the mod folder or the .pak files inside.
OpResult installZip(const fs::path& zip, const GameInstall& game, const std::string& modName);
// Wraps loose .pak files in a mod folder with a generated .uplugin.
OpResult installPaks(const std::vector<fs::path>& paks, const GameInstall& game, const std::string& modName);
// Moves an installed mod (folder or .pak) to the Recycle Bin.
OpResult removeMod(const fs::path& path);

}  // namespace hn
