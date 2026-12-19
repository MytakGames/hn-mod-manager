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
    std::vector<std::string> knownDefaults;  // default mods already offered (new ones are added once)
    std::string lastPage = "mods";
    int windowWidth = 1280, windowHeight = 820;
    bool maximized = false;
};

std::vector<ModEntry> defaultMods();
std::vector<ModEntry> loadMods();
bool saveMods(const std::vector<ModEntry>& mods);
// Adds the default mods that are missing; returns how many were added.
int restoreDefaultMods(std::vector<ModEntry>& mods);
// Adds the default mods released after the user's list was made (each one once: a mod the user
// removes later is not added again). `known` lists the ids already offered; empty = a list from
// 2.1.0 or older, which knew the first ten. Returns how many were added; saves the list if any.
int addNewDefaultMods(std::vector<ModEntry>& mods, std::vector<std::string>& known);

Settings loadSettings();
bool saveSettings(const Settings& s);

// Extracts a Workshop id from a link or a bare id ("" when none).
std::string parseWorkshopId(const std::string& text);

}  // namespace hn
