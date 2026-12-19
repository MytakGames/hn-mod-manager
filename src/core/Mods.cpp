#include "core/Mods.h"

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <nlohmann/json.hpp>

#include "core/Util.h"

namespace hn {
namespace {

using json = nlohmann::json;

bool isPak(const fs::path& p) { return iequals(pathUtf8(p.extension()), ".pak"); }

// Largest .pak below `dir` (size + last write), nullopt when there is none.
struct PakStamp {
    std::uintmax_t bytes = 0;
    fs::file_time_type time{};
};
std::optional<PakStamp> mainPak(const fs::path& dir) {
    std::error_code ec;
    std::optional<PakStamp> best;
    if (fs::is_regular_file(dir, ec)) {
        if (!isPak(dir)) return std::nullopt;
        return PakStamp{fs::file_size(dir, ec), fs::last_write_time(dir, ec)};
    }
    for (auto it = fs::recursive_directory_iterator(dir, fs::directory_options::skip_permission_denied, ec);
         it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (ec) break;
        if (!it->is_regular_file(ec) || !isPak(it->path())) continue;
        const auto size = it->file_size(ec);
        if (!best || size > best->bytes) best = PakStamp{size, it->last_write_time(ec)};
    }
    return best;
}

bool hasPak(const fs::path& dir) { return mainPak(dir).has_value(); }

// HelloNeighbor\Mods\<name>, matched without case.
std::optional<fs::path> findInModsDir(const fs::path& modsDir, const std::vector<std::string>& names) {
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(modsDir, ec)) {
        if (!entry.is_directory(ec)) continue;
        const std::string folder = pathUtf8(entry.path().filename());
        for (const auto& n : names) {
            if (!n.empty() && iequals(folder, n) && hasPak(entry.path())) return entry.path();
        }
    }
    // Folder renamed by hand: match the name of the .uplugin inside instead.
    for (const auto& entry : fs::directory_iterator(modsDir, ec)) {
        if (!entry.is_directory(ec)) continue;
        std::error_code ec2;
        for (const auto& f : fs::directory_iterator(entry.path(), ec2)) {
            if (!iequals(pathUtf8(f.path().extension()), ".uplugin")) continue;
            const std::string stem = pathUtf8(f.path().stem());
            for (const auto& n : names)
                if (!n.empty() && iequals(stem, n) && hasPak(entry.path())) return entry.path();
        }
    }
    return std::nullopt;
}

// Paks\~mods\<name> folder or <name>*.pak, installed by the old version.
std::optional<fs::path> findInPaksMods(const fs::path& paksMods, const std::vector<std::string>& names) {
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(paksMods, ec)) {
        const std::string stem = lower(pathUtf8(entry.path().stem()));
        for (const auto& n : names) {
            if (n.empty()) continue;
            const std::string ln = lower(n);
            // <name>.pak, <name>_P.pak, <name>-WindowsNoEditor.pak, <name>-WindowsNoEditor_P.pak
            const bool pakName = stem == ln || stem == ln + "_p" || stem == ln + "-windowsnoeditor" ||
                                 stem == ln + "-windowsnoeditor_p";
            const bool match = entry.is_directory(ec) ? stem == ln && hasPak(entry.path())
                                                      : isPak(entry.path()) && pakName;
            if (match) return entry.path();
        }
    }
    return std::nullopt;
}

std::string safeFolderName(std::string s) {
    for (auto& ch : s) {
        if (std::string("<>:\"/\\|?*").find(ch) != std::string::npos || static_cast<unsigned char>(ch) < 32) ch = '_';
    }
    s = trim(s);
    while (!s.empty() && (s.back() == '.' || s.back() == ' ')) s.pop_back();
    return s.empty() ? "Mod" : s;
}

// Unreal plugin names: letters, digits and underscores only.
std::string pluginIdentifier(const std::string& s) {
    std::string out;
    for (unsigned char ch : s) out += std::isalnum(ch) ? static_cast<char>(ch) : '_';
    while (out.find("__") != std::string::npos) out.replace(out.find("__"), 2, "_");
    while (!out.empty() && out.front() == '_') out.erase(out.begin());
    while (!out.empty() && out.back() == '_') out.pop_back();
    if (out.empty() || std::isdigit(static_cast<unsigned char>(out.front()))) out = "Mod_" + out;
    return out;
}

bool sameOrInside(const fs::path& a, const fs::path& b) {  // a == b or a is inside b
    std::error_code e1, e2;
    fs::path ca = fs::weakly_canonical(a, e1), cb = fs::weakly_canonical(b, e2);
    if (e1) ca = a.lexically_normal();
    if (e2) cb = b.lexically_normal();
    const std::string la = lower(pathUtf8(ca)), lb = lower(pathUtf8(cb));
    return la == lb || (la.size() > lb.size() && la.compare(0, lb.size(), lb) == 0 && (la[lb.size()] == '\\' || la[lb.size()] == '/'));
}

OpResult copyTree(const fs::path& from, const fs::path& to) {
    OpResult r;
    std::error_code ec;
    if (sameOrInside(from, to)) {
        // Already installed from this very folder (e.g. picked inside HelloNeighbor\Mods): nothing to copy.
        r.ok = true;
        r.path = to;
        return r;
    }
    if (sameOrInside(to, from)) {
        r.error = "copy";
        r.detail = pathUtf8(from);
        return r;
    }
    if (fs::exists(to, ec)) {
        // Replace the old copy (update): old files go to the Recycle Bin.
        if (!moveToRecycleBin(to)) fs::remove_all(to, ec);
        if (fs::exists(to, ec)) {  // locked: the game is probably running
            r.error = "remove";
            r.detail = pathUtf8(to);
            return r;
        }
    }
    fs::create_directories(to.parent_path(), ec);
    fs::copy(from, to, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
    if (ec) {
        r.error = "copy";
        r.detail = ec.message();
        return r;
    }
    r.ok = true;
    r.path = to;
    return r;
}

fs::path tempDir(const char* tag) {
    wchar_t buf[MAX_PATH];
    GetTempPathW(MAX_PATH, buf);
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    fs::path p = fs::path(buf) / (L"HNModManager_" + toWide(tag) + L"_" + std::to_wstring(stamp));
    std::error_code ec;
    fs::create_directories(p, ec);
    return p;
}

bool runHidden(const std::wstring& cmdLine) {
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::wstring cmd = cmdLine;
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
        return false;
    DWORD code = 1;
    if (WaitForSingleObject(pi.hProcess, 180000) == WAIT_OBJECT_0)
        GetExitCodeProcess(pi.hProcess, &code);
    else
        TerminateProcess(pi.hProcess, 1);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return code == 0;
}

// Drops invisible formatting characters (some mods use U+200E to look "blank") and trims.
std::string cleanText(const std::string& in) {
    std::string out;
    for (size_t i = 0; i < in.size();) {
        const unsigned char c = static_cast<unsigned char>(in[i]);
        const size_t len = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 1;
        unsigned cp = c;
        if (len == 2 && i + 1 < in.size()) cp = ((c & 0x1Fu) << 6) | (static_cast<unsigned char>(in[i + 1]) & 0x3Fu);
        if (len == 3 && i + 2 < in.size())
            cp = ((c & 0x0Fu) << 12) | ((static_cast<unsigned char>(in[i + 1]) & 0x3Fu) << 6) |
                 (static_cast<unsigned char>(in[i + 2]) & 0x3Fu);
        const bool invisible = cp == 0xAD || (cp >= 0x200B && cp <= 0x200F) || (cp >= 0x202A && cp <= 0x202E) ||
                               (cp >= 0x2060 && cp <= 0x2064) || cp == 0xFEFF;
        if (cp < 0x20)
            out += ' ';
        else if (!invisible)
            out.append(in, i, len);
        i += len;
    }
    // collapse runs of spaces left behind
    std::string collapsed;
    for (char ch : out) {
        if (ch == ' ' && !collapsed.empty() && collapsed.back() == ' ') continue;
        collapsed += ch;
    }
    return trim(collapsed);
}

}  // namespace

std::string ModStatus::displayName() const {
    if (info && !info->friendlyName.empty()) return info->friendlyName;
    std::string n = entry.name;
    std::replace(n.begin(), n.end(), '_', ' ');
    return n;
}

std::optional<PluginInfo> readPlugin(const fs::path& folder) {
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(folder, ec)) {
        if (!iequals(pathUtf8(entry.path().extension()), ".uplugin")) continue;
        PluginInfo info;
        info.pluginName = pathUtf8(entry.path().stem());
        info.folder = folder;
        if (const auto text = readFile(entry.path())) {
            try {
                const json j = json::parse(*text, nullptr, true, true);
                auto str = [&](const char* k) { return j.contains(k) && j[k].is_string() ? j[k].get<std::string>() : ""; };
                info.friendlyName = cleanText(str("FriendlyName"));
                info.version = cleanText(str("VersionName"));
                info.description = cleanText(str("Description"));
                info.author = cleanText(str("CreatedBy"));
            } catch (const std::exception&) {
            }
        }
        const fs::path icon = folder / L"Resources" / L"Icon128.png";
        if (fs::exists(icon, ec)) info.icon = icon;
        if (const auto pak = mainPak(folder)) info.pakBytes = pak->bytes;
        return info;
    }
    return std::nullopt;
}

std::optional<fs::path> findPluginFolder(const fs::path& root) {
    std::error_code ec;
    if (readPlugin(root)) return root;
    for (const auto& a : fs::directory_iterator(root, ec)) {
        if (!a.is_directory(ec)) continue;
        if (readPlugin(a.path())) return a.path();
        for (const auto& b : fs::directory_iterator(a.path(), ec)) {
            if (b.is_directory(ec) && readPlugin(b.path())) return b.path();
        }
    }
    return std::nullopt;
}

std::vector<ModStatus> scanMods(const std::vector<ModEntry>& mods, const GameInstall* game) {
    std::vector<ModStatus> out;
    out.reserve(mods.size());
    for (const auto& m : mods) {
        ModStatus s;
        s.entry = m;
        s.workshopCopy = workshopFolder(m.workshopId);
        std::optional<PluginInfo> workshopInfo;
        if (s.workshopCopy) workshopInfo = readPlugin(*s.workshopCopy);

        if (!game) {
            s.state = ModState::NoGame;
            s.info = workshopInfo;
            out.push_back(std::move(s));
            continue;
        }

        if (game->store == Store::Steam && s.workshopCopy && hasPak(*s.workshopCopy)) {
            s.state = ModState::Installed;
            s.how = InstallHow::Workshop;
            s.installedPath = *s.workshopCopy;
            s.info = workshopInfo;
            out.push_back(std::move(s));
            continue;
        }

        std::vector<std::string> names{m.name};
        if (workshopInfo) names.push_back(workshopInfo->pluginName);
        if (auto dir = findInModsDir(game->modsDir(), names)) {
            s.state = ModState::Installed;
            s.how = InstallHow::ModsFolder;
            s.installedPath = *dir;
            s.info = readPlugin(*dir);
            // Newer Workshop download on this PC than the copy in Mods -> update available.
            if (s.workshopCopy && game->store != Store::Steam) {
                const auto a = mainPak(*s.workshopCopy);
                const auto b = mainPak(*dir);
                // Only when the Workshop copy is newer: a local build of your own may be newer than Steam's.
                if (a && b && a->bytes != b->bytes && a->time > b->time + std::chrono::minutes(1))
                    s.state = ModState::Update;
            }
        } else if (auto pak = findInPaksMods(game->paksModsDir(), names)) {
            s.state = ModState::Installed;
            s.how = InstallHow::PaksFolder;
            s.installedPath = *pak;
        } else {
            s.state = ModState::Missing;
        }
        if (!s.info) s.info = workshopInfo;
        out.push_back(std::move(s));
    }
    return out;
}

std::vector<LocalMod> scanOtherMods(const std::vector<ModStatus>& listed, const GameInstall& game) {
    std::vector<LocalMod> out;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(game.modsDir(), ec)) {
        if (!entry.is_directory(ec)) continue;
        bool known = false;
        for (const auto& s : listed) {
            if (!s.installedPath.empty() && fs::equivalent(s.installedPath, entry.path(), ec)) known = true;
        }
        if (known) continue;
        auto info = readPlugin(entry.path());
        if (!info) continue;  // not a mod folder (e.g. UE4SS scripts)
        out.push_back({*info, entry.path()});
    }
    std::sort(out.begin(), out.end(), [](const LocalMod& a, const LocalMod& b) {
        return lower(a.info.pluginName) < lower(b.info.pluginName);
    });
    return out;
}

OpResult installModFolder(const fs::path& source, const GameInstall& game) {
    const auto pluginDir = findPluginFolder(source);
    if (!pluginDir) {
        OpResult r;
        r.error = "no_plugin";
        r.detail = pathUtf8(source);
        return r;
    }
    const auto info = readPlugin(*pluginDir);
    if (!hasPak(*pluginDir)) {
        OpResult r;
        r.error = "no_pak";
        r.detail = pathUtf8(*pluginDir);
        return r;
    }
    return copyTree(*pluginDir, game.modsDir() / toWide(safeFolderName(info->pluginName)));
}

OpResult installZip(const fs::path& zip, const GameInstall& game, const std::string& modName) {
    OpResult r;
    const fs::path tmp = tempDir("zip");
    // tar.exe ships with Windows 10 1803+ and reads .zip files.
    wchar_t sys[MAX_PATH];
    GetSystemDirectoryW(sys, MAX_PATH);
    const std::wstring cmd = L"\"" + std::wstring(sys) + L"\\tar.exe\" -xf \"" + zip.wstring() + L"\" -C \"" +
                             tmp.wstring() + L"\"";
    if (!runHidden(cmd)) {
        r.error = "zip";
        r.detail = pathUtf8(zip.filename());
    } else if (findPluginFolder(tmp)) {
        r = installModFolder(tmp, game);
    } else {
        std::vector<fs::path> paks;
        std::error_code ec;
        for (auto it = fs::recursive_directory_iterator(tmp, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (ec) break;
            if (it->is_regular_file(ec) && isPak(it->path())) paks.push_back(it->path());
        }
        r = installPaks(paks, game, modName.empty() ? pathUtf8(zip.stem()) : modName);
    }
    std::error_code ec;
    fs::remove_all(tmp, ec);
    return r;
}

OpResult installPaks(const std::vector<fs::path>& paks, const GameInstall& game, const std::string& modName) {
    OpResult r;
    if (paks.empty()) {
        r.error = "no_pak";
        return r;
    }
    const std::string name = pluginIdentifier(modName);
    const fs::path root = tempDir("pak");
    const fs::path staging = root / toWide(name);
    const fs::path pakDir = staging / L"Content" / L"Paks" / L"WindowsNoEditor";
    std::error_code ec;
    fs::create_directories(pakDir, ec);
    for (const auto& p : paks) {
        fs::copy_file(p, pakDir / p.filename(), fs::copy_options::overwrite_existing, ec);
        if (ec) {
            r.error = "copy";
            r.detail = ec.message();
            fs::remove_all(root, ec);
            return r;
        }
    }
    const json plugin = {
        {"FileVersion", 3},       {"Version", 1},          {"VersionName", "1.0"},
        {"FriendlyName", trim(modName).empty() ? name : trim(modName)}, {"Description", ""},     {"Category", "Other"},
        {"CreatedBy", ""},        {"CreatedByURL", ""},     {"DocsURL", ""},
        {"MarketplaceURL", ""},   {"SupportURL", ""},       {"EngineVersion", "4.20.0"},
        {"CanContainContent", true}, {"IsBetaVersion", false}, {"Installed", false},
    };
    writeFileAtomic(staging / (toWide(name) + L".uplugin"), plugin.dump(1, '\t'));
    r = copyTree(staging, game.modsDir() / toWide(name));
    fs::remove_all(root, ec);
    return r;
}

OpResult removeMod(const fs::path& path) {
    OpResult r;
    if (moveToRecycleBin(path)) {
        r.ok = true;
        r.path = path;
    } else {
        r.error = "remove";
        r.detail = pathUtf8(path);
    }
    return r;
}

}  // namespace hn
