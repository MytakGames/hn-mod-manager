#include "core/Storage.h"

#include <algorithm>

#include <cctype>
#include <nlohmann/json.hpp>

#include "core/Util.h"

namespace hn {
namespace {

using json = nlohmann::json;

fs::path modsFile() { return appDataDir() / L"mods.json"; }
fs::path settingsFile() { return appDataDir() / L"settings.json"; }

template <typename T>
void read(const json& j, const char* key, T& out) {
    const auto it = j.find(key);
    if (it == j.end() || it->is_null()) return;
    try {
        out = it->get<T>();
    } catch (const std::exception&) {
        // keep the default when the type does not match
    }
}

}  // namespace

std::vector<ModEntry> defaultMods() {
    return {
        {"Hello_Architect", "3863726396"},      {"Hello_Anomaly", "3859099483"},
        {"Neighbor_Streamer", "3839839035"},  {"Car_Drive_Enhanced", "3817248264"},
        {"Alpha2ChaseMusic", "3765830901"},   {"OldArtChaseMusic", "3729216096"},
        {"TheRecRoomNeighbor", "3726044351"}, {"Stupid2", "3725444386"},
        {"GetOutChaseMusic", "3724738958"},   {"TestFieldRemastered2", "3722678441"},
        {"Stupid", "3682008684"},             {"TestFieldRemasterered", "3562040780"},
    };
}

std::vector<ModEntry> loadMods() {
    if (const auto text = readFile(modsFile())) {
        try {
            const json j = json::parse(*text);
            std::vector<ModEntry> out;
            for (const auto& item : j) {
                ModEntry m;
                read(item, "Name", m.name);
                read(item, "WorkshopId", m.workshopId);
                if (!m.workshopId.empty()) out.push_back(m);
            }
            return out;
        } catch (const std::exception&) {
            // corrupted file: fall through to the defaults (the bad file is kept as .bak)
            std::error_code ec;
            fs::copy_file(modsFile(), modsFile().wstring() + L".bak", fs::copy_options::overwrite_existing, ec);
        }
    }
    auto defaults = defaultMods();
    saveMods(defaults);
    return defaults;
}

bool saveMods(const std::vector<ModEntry>& mods) {
    json j = json::array();
    for (const auto& m : mods) j.push_back({{"Name", m.name}, {"WorkshopId", m.workshopId}});
    return writeFileAtomic(modsFile(), j.dump(2));
}

int restoreDefaultMods(std::vector<ModEntry>& mods) {
    int added = 0;
    auto defaults = defaultMods();
    for (auto it = defaults.rbegin(); it != defaults.rend(); ++it) {
        bool present = false;
        for (const auto& m : mods) present = present || m.workshopId == it->workshopId;
        if (!present) {
            mods.insert(mods.begin(), *it);
            ++added;
        }
    }
    if (added) saveMods(mods);
    return added;
}

int addNewDefaultMods(std::vector<ModEntry>& mods, std::vector<std::string>& known) {
    if (known.empty())
        known = {"3839839035", "3817248264", "3765830901", "3729216096", "3726044351",
                 "3725444386", "3724738958", "3722678441", "3682008684", "3562040780"};
    int added = 0;
    const auto defaults = defaultMods();
    for (auto it = defaults.rbegin(); it != defaults.rend(); ++it) {
        if (std::find(known.begin(), known.end(), it->workshopId) != known.end()) continue;
        known.push_back(it->workshopId);
        bool present = false;
        for (const auto& m : mods) present = present || m.workshopId == it->workshopId;
        if (!present) {
            mods.insert(mods.begin(), *it);
            ++added;
        }
    }
    if (added) saveMods(mods);
    return added;
}

Settings loadSettings() {
    Settings s;
    const auto text = readFile(settingsFile());
    if (!text) return s;
    try {
        const json j = json::parse(*text);
        read(j, "Language", s.language);
        read(j, "PreferredStore", s.preferredStore);
        read(j, "SelectedInstall", s.selectedInstall);
        read(j, "AutoRefresh", s.autoRefresh);
        read(j, "CloseOnLaunch", s.closeOnLaunch);
        read(j, "ConfirmRemove", s.confirmRemove);
        read(j, "Animations", s.animations);
        read(j, "CompactCards", s.compactCards);
        read(j, "TranslateDescriptions", s.translateDescriptions);
        read(j, "CheckUpdates", s.checkUpdates);
        read(j, "Accent", s.accent);
        read(j, "ManualFolders", s.manualFolders);
        read(j, "KnownDefaults", s.knownDefaults);
        read(j, "LastPage", s.lastPage);
        read(j, "WindowWidth", s.windowWidth);
        read(j, "WindowHeight", s.windowHeight);
        read(j, "Maximized", s.maximized);
    } catch (const std::exception&) {
    }
    if (s.accent < 0 || s.accent > 5) s.accent = 0;
    if (s.preferredStore != "steam" && s.preferredStore != "epic" && s.preferredStore != "manual") s.preferredStore = "auto";
    if (s.lastPage != "installs" && s.lastPage != "settings") s.lastPage = "mods";
    if (s.windowWidth > 10000) s.windowWidth = 1280;
    if (s.windowHeight > 10000) s.windowHeight = 820;
    if (s.windowWidth < 900) s.windowWidth = 1280;
    if (s.windowHeight < 600) s.windowHeight = 820;
    return s;
}

bool saveSettings(const Settings& s) {
    const json j = {
        {"Language", s.language},
        {"PreferredStore", s.preferredStore},
        {"SelectedInstall", s.selectedInstall},
        {"AutoRefresh", s.autoRefresh},
        {"CloseOnLaunch", s.closeOnLaunch},
        {"ConfirmRemove", s.confirmRemove},
        {"Animations", s.animations},
        {"CompactCards", s.compactCards},
        {"TranslateDescriptions", s.translateDescriptions},
        {"CheckUpdates", s.checkUpdates},
        {"Accent", s.accent},
        {"ManualFolders", s.manualFolders},
        {"KnownDefaults", s.knownDefaults},
        {"LastPage", s.lastPage},
        {"WindowWidth", s.windowWidth},
        {"WindowHeight", s.windowHeight},
        {"Maximized", s.maximized},
    };
    return writeFileAtomic(settingsFile(), j.dump(2));
}

std::string parseWorkshopId(const std::string& text) {
    const std::string t = trim(text);
    // "...filedetails/?id=123456789&..." -> the digits after id=
    if (const auto pos = t.find("id="); pos != std::string::npos) {
        std::string digits;
        for (size_t i = pos + 3; i < t.size() && std::isdigit(static_cast<unsigned char>(t[i])); ++i) digits += t[i];
        if (digits.size() >= 6) return digits;
    }
    // otherwise the longest run of digits (bare id or another link shape)
    std::string best, cur;
    for (char ch : t + " ") {
        if (std::isdigit(static_cast<unsigned char>(ch))) {
            cur += ch;
        } else {
            if (cur.size() > best.size()) best = cur;
            cur.clear();
        }
    }
    return best.size() >= 6 && best.size() <= 20 ? best : "";
}

}  // namespace hn
