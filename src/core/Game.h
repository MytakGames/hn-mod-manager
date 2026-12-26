#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace hn {

namespace fs = std::filesystem;

enum class Store { Steam, Epic, Manual };

struct GameInstall {
    Store store = Store::Manual;
    fs::path dir;           // game folder (contains HelloNeighbor.exe)
    fs::path steamLibrary;  // Steam only: the library that holds the game
    std::string epicLaunchId;

    fs::path contentDir() const { return dir / L"HelloNeighbor"; }
    fs::path modsDir() const { return contentDir() / L"Mods"; }
    fs::path paksModsDir() const { return contentDir() / L"Content" / L"Paks" / L"~mods"; }
    bool sameAs(const GameInstall& o) const;
};

inline constexpr const char* kSteamAppId = "521890";
inline constexpr const wchar_t* kGameProcess = L"HelloNeighbor-Win64-Shipping.exe";

// Steam and Epic installs found on this PC (Steam first).
std::vector<GameInstall> findInstalls();
std::optional<GameInstall> findSteam();
std::optional<GameInstall> findEpic();

// Every Steam library on this PC (registry, libraryfolders.vdf, usual folders).
std::vector<fs::path> steamLibraries();
// Workshop download of a mod (steamapps\workshop\content\521890\<id>) in any library.
std::optional<fs::path> workshopFolder(const std::string& workshopId);

// A folder picked by the user: accepts the game folder or one of its subfolders.
std::optional<GameInstall> installFromFolder(const fs::path& picked);

// True when this copy of the game is open. Steam and Epic use the same exe name, so the folder decides.
bool isGameRunning(const GameInstall& g);

// Starts the game through its store (or the exe for a manual folder).
bool launchGame(const GameInstall& g, std::string& error);

}  // namespace hn
