#include "core/Game.h"

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>

#include <nlohmann/json.hpp>
#include <mutex>
#include <regex>

#include "core/Util.h"

namespace hn {
namespace {

std::optional<std::wstring> regString(HKEY root, const wchar_t* key, const wchar_t* value) {
    wchar_t buf[MAX_PATH * 2];
    DWORD size = sizeof(buf);
    if (RegGetValueW(root, key, value, RRF_RT_REG_SZ, nullptr, buf, &size) != ERROR_SUCCESS) return std::nullopt;
    return std::wstring(buf);
}

void addUnique(std::vector<fs::path>& list, fs::path p) {
    std::error_code ec;
    if (!fs::is_directory(p, ec)) return;
    p = p.lexically_normal();
    const std::string norm = lower(pathUtf8(p));
    for (const auto& x : list) {
        std::string other = lower(pathUtf8(x));
        if (other == norm || other + "\\" == norm || other == norm + "\\") return;
    }
    list.push_back(p);
}

bool isHelloNeighbor(std::string name);

bool isHelloNeighbor(std::string name) {
    name = lower(trim(name));
    if (name.rfind("hello neighbor", 0) != 0) return false;
    for (const char* bad : {"2", "hide", "search", "vr", "diaries", "secret"})
        if (name.find(bad) != std::string::npos) return false;
    return true;
}

}  // namespace

bool isGameRunning(const GameInstall& g) {
    for (const fs::path& p : processPaths(kGameProcess))
        if (p.empty() || isInside(p, g.dir)) return true;  // unknown folder: better to say it is open
    return false;
}

bool GameInstall::sameAs(const GameInstall& o) const {
    return store == o.store && iequals(pathUtf8(dir.lexically_normal()), pathUtf8(o.dir.lexically_normal()));
}

std::vector<fs::path> scanSteamLibraries() {
    std::vector<fs::path> out;
    std::optional<std::wstring> root = regString(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath");
    if (!root) root = regString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Valve\\Steam", L"InstallPath");
    if (!root) root = regString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Valve\\Steam", L"InstallPath");
    if (root) {
        for (auto& ch : *root)
            if (ch == L'/') ch = L'\\';
        const fs::path steam(*root);
        addUnique(out, steam);
        if (const auto vdf = readFile(steam / L"steamapps" / L"libraryfolders.vdf")) {
            static const std::regex re("\"path\"\\s+\"([^\"]+)\"");
            for (std::sregex_iterator it(vdf->begin(), vdf->end(), re), end; it != end; ++it) {
                std::string p = (*it)[1].str();
                for (size_t pos = p.find("\\\\"); pos != std::string::npos; pos = p.find("\\\\", pos + 1))
                    p.replace(pos, 2, "\\");
                addUnique(out, fs::path(toWide(p)));
            }
        }
    }
    // Fallback: usual folders on every fixed drive (Steam missing from the registry).
    const DWORD drives = GetLogicalDrives();
    for (int i = 2; i < 26; ++i) {
        if (!(drives & (1u << i))) continue;
        const std::wstring letter = std::wstring(1, static_cast<wchar_t>(L'A' + i)) + L":\\";
        if (GetDriveTypeW(letter.c_str()) != DRIVE_FIXED) continue;
        for (const wchar_t* rel : {L"SteamLibrary", L"Steam", L"Games\\Steam", L"Games\\SteamLibrary",
                                   L"Program Files (x86)\\Steam", L"Program Files\\Steam"}) {
            const fs::path p = fs::path(letter) / rel;
            std::error_code ec;
            if (fs::is_directory(p / L"steamapps", ec)) addUnique(out, p);
        }
    }
    return out;
}

// Cached for a few seconds: the status refresh asks for it once per mod.
std::vector<fs::path> steamLibraries() {
    static std::mutex lock;
    static std::vector<fs::path> cache;
    static ULONGLONG stamp = 0;
    const std::lock_guard<std::mutex> guard(lock);
    const ULONGLONG now = GetTickCount64();
    if (stamp == 0 || now - stamp > 5000) {
        cache = scanSteamLibraries();
        stamp = now;
    }
    return cache;
}

std::optional<GameInstall> findSteam() {
    static const std::regex re("\"installdir\"\\s+\"([^\"]+)\"");
    for (const auto& lib : steamLibraries()) {
        const auto acf = readFile(lib / L"steamapps" / (std::wstring(L"appmanifest_") + toWide(kSteamAppId) + L".acf"));
        if (!acf) continue;
        std::smatch m;
        if (!std::regex_search(*acf, m, re)) continue;
        const fs::path dir = lib / L"steamapps" / L"common" / toWide(m[1].str());
        std::error_code ec;
        if (!fs::is_directory(dir, ec)) continue;
        GameInstall g;
        g.store = Store::Steam;
        g.dir = dir;
        g.steamLibrary = lib;
        return g;
    }
    return std::nullopt;
}

std::optional<GameInstall> findEpic() {
    PWSTR raw = nullptr;
    fs::path programData = L"C:\\ProgramData";
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_ProgramData, 0, nullptr, &raw))) programData = raw;
    CoTaskMemFree(raw);
    const fs::path dir = programData / L"Epic" / L"EpicGamesLauncher" / L"Data" / L"Manifests";
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        if (entry.path().extension() != L".item") continue;
        const auto text = readFile(entry.path());
        if (!text) continue;
        try {
            const auto j = nlohmann::json::parse(*text);
            auto str = [&](const char* k) { return j.contains(k) && j[k].is_string() ? j[k].get<std::string>() : ""; };
            if (!isHelloNeighbor(str("DisplayName"))) continue;
            const fs::path loc = toWide(str("InstallLocation"));
            if (!fs::is_directory(loc, ec)) continue;
            GameInstall g;
            g.store = Store::Epic;
            g.dir = loc;
            const std::string ns = str("CatalogNamespace"), item = str("CatalogItemId"), app = str("AppName");
            g.epicLaunchId = (!ns.empty() && !item.empty() && !app.empty()) ? ns + ":" + item + ":" + app : app;
            return g;
        } catch (const std::exception&) {
        }
    }
    return std::nullopt;
}

std::vector<GameInstall> findInstalls() {
    std::vector<GameInstall> out;
    if (auto s = findSteam()) out.push_back(*s);
    if (auto e = findEpic()) out.push_back(*e);
    return out;
}

std::optional<fs::path> workshopFolder(const std::string& workshopId) {
    if (workshopId.empty()) return std::nullopt;
    for (const auto& lib : steamLibraries()) {
        const fs::path p = lib / L"steamapps" / L"workshop" / L"content" / toWide(kSteamAppId) / toWide(workshopId);
        std::error_code ec;
        if (fs::is_directory(p, ec) && !fs::is_empty(p, ec)) return p;
    }
    return std::nullopt;
}

std::optional<GameInstall> installFromFolder(const fs::path& picked) {
    // Walk up a few levels: the user may pick HelloNeighbor\Mods or Binaries\Win64.
    fs::path p = picked;
    for (int i = 0; i < 4 && !p.empty(); ++i) {
        std::error_code ec;
        const fs::path inner = p / L"HelloNeighbor";
        if (fs::is_directory(inner / L"Content", ec) || fs::is_directory(inner / L"Binaries", ec) ||
            fs::exists(p / L"HelloNeighbor.exe", ec)) {
            GameInstall g;
            g.store = Store::Manual;
            g.dir = p;
            return g;
        }
        if (p == p.parent_path()) break;
        p = p.parent_path();
    }
    return std::nullopt;
}

bool launchGame(const GameInstall& g, std::string& error) {
    std::wstring target;
    std::wstring workDir;
    switch (g.store) {
        case Store::Steam:
            target = std::wstring(L"steam://rungameid/") + toWide(kSteamAppId);
            break;
        case Store::Epic: {
            if (g.epicLaunchId.empty()) {
                GameInstall manual = g;
                manual.store = Store::Manual;
                return launchGame(manual, error);
            }
            std::wstring id;
            for (wchar_t ch : toWide(g.epicLaunchId)) id += ch == L':' ? std::wstring(L"%3A") : std::wstring(1, ch);
            target = L"com.epicgames.launcher://apps/" + id + L"?action=launch&silent=true";
            break;
        }
        case Store::Manual: {
            std::error_code ec;
            for (const fs::path& cand : {g.dir / L"HelloNeighbor.exe",
                                        g.dir / L"HelloNeighbor" / L"Binaries" / L"Win64" / kGameProcess}) {
                if (fs::exists(cand, ec)) {
                    target = cand.wstring();
                    workDir = cand.parent_path().wstring();
                    break;
                }
            }
            if (target.empty()) {
                error = "exe";
                return false;
            }
            break;
        }
    }
    const auto rc = reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", target.c_str(), nullptr,
                                                            workDir.empty() ? nullptr : workDir.c_str(), SW_SHOWNORMAL));
    if (rc <= 32) {
        error = "shell";
        return false;
    }
    return true;
}

}  // namespace hn
