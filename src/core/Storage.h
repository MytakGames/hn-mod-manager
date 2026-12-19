#pragma once

#include <string>
#include <vector>

namespace hn {

// One Workshop mod of the user's list. Same JSON keys as the VB.NET version,
// so the existing %AppData%\HNModManager\mods.json keeps working.
struct ModEntry {
    std::string name;
    std::string workshopId;
};

struct Settings {
    std::string language;           // "" = Windows language
    std::string preferredStore = "auto";  // auto | steam | epic | manual
    std::string selectedInstall;    // folder of the install in use (UTF-8), "" = automatic
    bool autoRefresh = true;
    bool closeOnLaunch = false;
    bool confirmRemove = true;
    bool animations = true;
    bool compactCards = false;
    bool checkUpdates = true;           // look for a newer release on GitHub at start
    bool translateDescriptions = true;  // Workshop descriptions in the UI language (machine translation)
    int accent = 0;                 // index into the accent presets
    std::vector<std::string> manualFolders;
    std::string lastPage = "mods";
    int windowWidth = 1280, windowHeight = 820;
    bool maximized = false;
};

std::vector<ModEntry> defaultMods();
std::vector<ModEntry> loadMods();
bool saveMods(const std::vector<ModEntry>& mods);
// Adds the default mods that are missing; returns how many were added.
int restoreDefaultMods(std::vector<ModEntry>& mods);

Settings loadSettings();
bool saveSettings(const Settings& s);

// Extracts a Workshop id from a link or a bare id ("" when none).
std::string parseWorkshopId(const std::string& text);

}  // namespace hn
