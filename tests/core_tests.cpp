// Core tests: run against throw-away folders in %TEMP%, never the real game.
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <string>

#include "core/Game.h"
#include "core/Localizer.h"
#include "core/Mods.h"
#include "core/Net.h"
#include "core/Storage.h"
#include "core/Updater.h"
#include "core/Util.h"
#include "core/Workshop.h"

using namespace hn;

static int g_failed = 0, g_passed = 0;
#define CHECK(cond)                                                                 \
    do {                                                                            \
        if (cond) {                                                                 \
            ++g_passed;                                                             \
        } else {                                                                    \
            ++g_failed;                                                             \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);             \
        }                                                                           \
    } while (0)

static void writeText(const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
}

// A mod folder like the kit makes: <Name>.uplugin + Content\Paks\WindowsNoEditor\<Name>.pak
static fs::path makeMod(const fs::path& parent, const std::string& name, const std::string& pakText,
                        const std::string& friendly = "") {
    const fs::path dir = parent / toWide(name);
    writeText(dir / toWide(name + ".uplugin"),
              "{ \"FileVersion\": 3, \"VersionName\": \"1.0\", \"FriendlyName\": \"" + friendly +
                  "\", \"Description\": \"line one\\nline two\", \"CreatedBy\": \"Tester\" }");
    writeText(dir / L"Content" / L"Paks" / L"WindowsNoEditor" / toWide(name + ".pak"), pakText);
    return dir;
}

static GameInstall makeGame(const fs::path& root) {
    fs::create_directories(root / L"HelloNeighbor" / L"Content" / L"Paks");
    fs::create_directories(root / L"HelloNeighbor" / L"Mods");
    writeText(root / L"HelloNeighbor.exe", "");
    GameInstall g;
    g.store = Store::Manual;
    g.dir = root;
    return g;
}

static bool zipFolder(const fs::path& folder, const fs::path& zip) {
    wchar_t sys[MAX_PATH];
    GetSystemDirectoryW(sys, MAX_PATH);
    std::wstring cmd = L"\"" + std::wstring(sys) + L"\\tar.exe\" -a -cf \"" + zip.wstring() + L"\" -C \"" +
                       folder.wstring() + L"\" .";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
        return false;
    WaitForSingleObject(pi.hProcess, 60000);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return code == 0;
}

int main() {
    SetConsoleOutputCP(CP_UTF8);
    wchar_t tmpBuf[MAX_PATH];
    GetTempPathW(MAX_PATH, tmpBuf);
    const fs::path root = fs::path(tmpBuf) / (L"HNModManagerTests_" + std::to_wstring(GetTickCount64()));
    fs::create_directories(root);

    // --- workshop links --------------------------------------------------------------------------
    CHECK(parseWorkshopId("https://steamcommunity.com/sharedfiles/filedetails/?id=3839839035") == "3839839035");
    CHECK(parseWorkshopId("https://steamcommunity.com/sharedfiles/filedetails/?id=3839839035&searchtext=x") == "3839839035");
    CHECK(parseWorkshopId("  3839839035 ") == "3839839035");
    CHECK(parseWorkshopId("steam://url/CommunityFilePage/3726044351") == "3726044351");
    CHECK(parseWorkshopId("hello").empty());
    CHECK(parseWorkshopId("12345").empty());

    // --- locales: every language has every key of the English table ---------------------------
    {
        i18n::Localizer tr;
        tr.loadEmbedded();
        CHECK(tr.languages().size() == 7);
        for (const auto& code : tr.languages()) {
            tr.setLanguage(code);
            for (const char* key : {"toast.game_running", "error.remove", "settings.about_body", "nav.mods",
                                    "state.update", "menu.install_pak"}) {
                const std::string& v = tr.tr(key);
                if (v == key) std::printf("  missing %s in %s\n", key, code.c_str());
                CHECK(v != key);
            }
            CHECK(tr.plural("toast.restored", 3).find('3') != std::string::npos);
        }
    }

    // --- game folder detection -----------------------------------------------------------------
    const GameInstall game = makeGame(root / L"Game" / L"HelloNeighbor");
    {
        auto g1 = installFromFolder(game.dir);
        CHECK(g1 && g1->dir == game.dir);
        auto g2 = installFromFolder(game.modsDir());  // picked HelloNeighbor\Mods
        CHECK(g2 && g2->dir == game.dir);
        auto g3 = installFromFolder(root / L"Game");  // parent of the game: not a game folder
        CHECK(!g3);
        fs::create_directories(root / L"Empty" / L"HelloNeighbor");  // a folder named HelloNeighbor, no game
        CHECK(!installFromFolder(root / L"Empty"));
    }

    // --- install a mod folder, read it back --------------------------------------------------
    const fs::path src = root / L"Sources";
    const fs::path alpha = makeMod(src, "Alpha", "alpha v1", "Alpha Mod\xE2\x80\x8E");
    {
        const OpResult r = installModFolder(src, game);  // finds the plugin one level down
        CHECK(r.ok);
        CHECK(fs::exists(game.modsDir() / L"Alpha" / L"Alpha.uplugin"));
        const auto info = readPlugin(game.modsDir() / L"Alpha");
        CHECK(info && info->friendlyName == "Alpha Mod");  // invisible U+200E removed
        CHECK(info && info->description == "line one line two");
        CHECK(info && info->author == "Tester");
    }

    // --- status: exact names only (Stupid must not match Stupid2.pak) ---------------------------
    {
        writeText(game.paksModsDir() / L"Stupid2.pak", "x");
        writeText(game.paksModsDir() / L"Beta_P.pak", "x");
        const std::vector<ModEntry> list = {{"Stupid", "900000001"}, {"Stupid2", "900000002"},
                                            {"Beta", "900000003"},   {"Alpha", "900000004"},
                                            {"Renamed", "900000005"}};
        makeMod(game.modsDir(), "Renamed", "r");  // folder renamed by hand below
        fs::rename(game.modsDir() / L"Renamed", game.modsDir() / L"Renamed Folder");
        const auto st = scanMods(list, &game);
        CHECK(st.size() == 5);
        CHECK(st[0].state == ModState::Missing);
        CHECK(st[1].state == ModState::Installed && st[1].how == InstallHow::PaksFolder);
        CHECK(st[2].state == ModState::Installed && st[2].how == InstallHow::PaksFolder);
        CHECK(st[3].state == ModState::Installed && st[3].how == InstallHow::ModsFolder);
        CHECK(st[4].state == ModState::Installed && st[4].how == InstallHow::ModsFolder);
        const auto others = scanOtherMods(st, game);
        CHECK(others.empty());
        const auto noGame = scanMods(list, nullptr);
        CHECK(noGame[0].state == ModState::NoGame);
    }

    // --- update over an existing copy, and reinstall from the installed folder itself ----------
    {
        writeText(alpha / L"Content" / L"Paks" / L"WindowsNoEditor" / L"Alpha.pak", "alpha v2 longer");
        const OpResult r = installModFolder(alpha, game);
        CHECK(r.ok);
        CHECK(readFile(game.modsDir() / L"Alpha" / L"Content" / L"Paks" / L"WindowsNoEditor" / L"Alpha.pak").value_or("") ==
              "alpha v2 longer");
        const OpResult same = installModFolder(game.modsDir() / L"Alpha", game);  // picked inside Mods
        CHECK(same.ok);
        CHECK(fs::exists(game.modsDir() / L"Alpha" / L"Alpha.uplugin"));  // nothing lost
    }

    // --- folder without a mod / mod without a pak ---------------------------------------------
    {
        fs::create_directories(root / L"Nothing" / L"a");
        CHECK(installModFolder(root / L"Nothing", game).error == "no_plugin");
        writeText(root / L"NoPak" / L"NoPak.uplugin", "{}");
        CHECK(installModFolder(root / L"NoPak", game).error == "no_pak");
    }

    // --- loose .pak files: wrapped with a generated .uplugin -----------------------------------
    {
        writeText(root / L"Loose" / L"cool-mod_P.pak", "pak");
        const OpResult r = installPaks({root / L"Loose" / L"cool-mod_P.pak"}, game, "My Cool Mod!");
        CHECK(r.ok);
        const fs::path dir = game.modsDir() / L"My_Cool_Mod";
        CHECK(fs::exists(dir / L"My_Cool_Mod.uplugin"));
        CHECK(fs::exists(dir / L"Content" / L"Paks" / L"WindowsNoEditor" / L"cool-mod_P.pak"));
        const auto info = readPlugin(dir);
        CHECK(info && info->friendlyName == "My Cool Mod!");
        CHECK(installPaks({}, game, "x").error == "no_pak");
    }

    // --- .zip with a mod folder, and .zip with loose paks --------------------------------------
    {
        const fs::path zsrc = root / L"ZipSrc";
        makeMod(zsrc, "Zeta", "zeta");
        CHECK(zipFolder(zsrc, root / L"zeta.zip"));
        const OpResult r = installZip(root / L"zeta.zip", game, "Zeta");
        CHECK(r.ok);
        CHECK(fs::exists(game.modsDir() / L"Zeta" / L"Content" / L"Paks" / L"WindowsNoEditor" / L"Zeta.pak"));

        writeText(root / L"ZipPaks" / L"only.pak", "p");
        CHECK(zipFolder(root / L"ZipPaks", root / L"paks.zip"));
        const OpResult r2 = installZip(root / L"paks.zip", game, "Only Paks");
        CHECK(r2.ok);
        CHECK(fs::exists(game.modsDir() / L"Only_Paks" / L"Content" / L"Paks" / L"WindowsNoEditor" / L"only.pak"));

        writeText(root / L"broken.zip", "this is not a zip");
        CHECK(installZip(root / L"broken.zip", game, "x").error == "zip");
    }

    // --- remove goes to the Recycle Bin ----------------------------------------------------------
    {
        const fs::path z = game.modsDir() / L"Zeta";
        CHECK(removeMod(z).ok);
        CHECK(!fs::exists(z));
        CHECK(!removeMod(root / L"does-not-exist").ok);
    }

    // --- Steam Workshop data --------------------------------------------------------------------
    {
        CHECK(bbcodeToText("[b]Bold[/b] and [url=https://x.y]a link[/url]") == "Bold and a link");
        CHECK(bbcodeToText("[h1]Title[/h1]\r\nText") == "Title\n\nText" || bbcodeToText("[h1]Title[/h1]\r\nText") == "Title\nText");
        CHECK(bbcodeToText("[list][*]one[*]two[/list]").find("• one") != std::string::npos);
        CHECK(bbcodeToText("a[img]https://x/y.png[/img]b") == "ab");
        CHECK(bbcodeToText("line\n\n\n\n\nnext") == "line\n\nnext");
        CHECK(bbcodeToText("[unknowntag]keep[/unknowntag]") == "[unknowntag]keep[/unknowntag]");

        const fs::path dir = root / L"wscache";
        WorkshopMap m;
        WorkshopItem w;
        w.id = "123";
        w.found = true;
        w.title = "Mod “quoted” è";
        w.description = "two\nlines";
        w.subscriptions = 4567;
        w.tags = {"Act 1", "Fun"};
        w.fetchedAt = 99;
        m[w.id] = w;
        CHECK(saveWorkshopCache(dir, m));
        const WorkshopMap back = loadWorkshopCache(dir);
        CHECK(back.size() == 1 && back.count("123"));
        if (back.count("123")) {
            const WorkshopItem& b = back.at("123");
            CHECK(b.title == w.title && b.description == w.description && b.subscriptions == 4567 &&
                  b.tags.size() == 2 && b.fetchedAt == 99 && b.found);
        }
        writeFileAtomic(dir / L"workshop.json", "{not json");
        CHECK(loadWorkshopCache(dir).empty());  // a broken cache is ignored, not a crash

        // live: Neighbor Streamer from Steam (skipped when offline)
        const WorkshopFetch f = fetchWorkshop({"3839839035", "1", "abc"}, {}, dir);
        if (!f.ok) {
            std::printf("Steam not reachable: live Workshop test skipped\n");
        } else {
            CHECK(f.items.count("3839839035") == 1);
            CHECK(f.items.count("abc") == 0);
            if (f.items.count("3839839035")) {
                const WorkshopItem& ns = f.items.at("3839839035");
                CHECK(ns.found && !ns.title.empty() && !ns.description.empty() && ns.subscriptions > 0);
                CHECK(!ns.previewFile.empty() && fs::file_size(ns.previewFile) > 1000);
                CHECK(!ns.creatorName.empty());
                CHECK(ns.description.find("[b]") == std::string::npos && ns.description.find("[url") == std::string::npos);
                // the Italian text bundled in locales/it.json was made from this very description
                i18n::Localizer it;
                it.loadEmbedded();
                it.setLanguage("it");
                const std::string* src = it.find("workshop_text.3839839035.source");
                CHECK(src && *src == textFingerprint(ns.description));
                if (!src || *src != textFingerprint(ns.description))
                    std::printf("  the Workshop description changed: run tools/bundle_workshop_text.py it\n");
                std::printf("live Workshop: \"%s\" by %s, %lld subscribers\n", ns.title.c_str(), ns.creatorName.c_str(), ns.subscriptions);
            }
            if (f.items.count("1")) CHECK(!f.items.at("1").found);
            CHECK(loadWorkshopCache(dir).count("3839839035") == 1);
        }
    }



    // --- default mods released after the user's list was made ----------------------------------
    {
        // saveMods() writes into the data folder: a throw-away one, never the user's %AppData%
        SetEnvironmentVariableW(L"HN_DATA_DIR", (root / L"data").c_str());
        std::vector<ModEntry> list = {{"Stupid", "3682008684"}};  // a 2.1.0 user who removed nine
        std::vector<std::string> known;                           // 2.1.0 settings: no KnownDefaults
        CHECK(addNewDefaultMods(list, known) == 2);
        CHECK(list.size() == 3 && list.front().workshopId == "3863726396");
        CHECK(std::find(known.begin(), known.end(), "3859099483") != known.end());
        list.erase(list.begin());                                  // the user removes it again
        CHECK(addNewDefaultMods(list, known) == 0);                // not forced back
        CHECK(list.size() == 2);
        auto all = defaultMods();
        std::vector<std::string> none;
        CHECK(addNewDefaultMods(all, none) == 0);                  // fresh install: all already there
        CHECK(defaultMods().front().workshopId == "3863726396");
        CHECK(loadMods().size() == 3);  // saved (with the new mod) in the throw-away folder
        SetEnvironmentVariableW(L"HN_DATA_DIR", nullptr);
    }

    // --- which copy of the game is open: Steam and Epic share the exe name ----------------------
    {
        CHECK(isInside(L"D:\\Games\\Hello Neighbor\\HelloNeighbor\\x.exe", L"d:\\games\\hello neighbor\\"));
        CHECK(isInside(L"D:/Games/A", L"D:\\Games\\A"));
        CHECK(!isInside(L"D:\\Games\\Hello Neighbor 2\\x.exe", L"D:\\Games\\Hello Neighbor"));
        CHECK(!isInside(L"D:\\Games", L"D:\\Games\\A"));
        CHECK(!isInside(L"", L"D:\\Games"));
        GameInstall steam, epic;
        steam.store = Store::Steam;
        epic.store = Store::Epic;
        steam.dir = root / L"two" / L"steam" / L"Hello Neighbor";
        epic.dir = root / L"two" / L"epic" / L"HelloNeighbor";
        wchar_t sys[MAX_PATH];
        GetSystemDirectoryW(sys, MAX_PATH);
        for (const auto* g : {&steam, &epic}) {
            const fs::path bin = g->dir / L"HelloNeighbor" / L"Binaries" / L"Win64";
            fs::create_directories(bin);
            fs::copy_file(fs::path(sys) / L"PING.EXE", bin / kGameProcess);
        }
        CHECK(!isGameRunning(steam) && !isGameRunning(epic));  // also true while the real game is open
        std::wstring cmd = L"\"" + (epic.dir / L"HelloNeighbor" / L"Binaries" / L"Win64" / kGameProcess).wstring() +
                           L"\" -n 60 127.0.0.1";
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi{};
        CHECK(CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi));
        CHECK(isGameRunning(epic));
        CHECK(!isGameRunning(steam));
        TerminateProcess(pi.hProcess, 0);
        WaitForSingleObject(pi.hProcess, 5000);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        CHECK(!isGameRunning(epic));
    }

    // --- self-update ------------------------------------------------------------------------------
    {
        CHECK(compareVersions("2.1.0", "2.0.0") > 0);
        CHECK(compareVersions("v2.0.0", "2.0") == 0);
        CHECK(compareVersions("2.0.9", "2.0.10") < 0);
        CHECK(compareVersions("10.0.0", "9.9.9") > 0);
        CHECK(compareVersions("2.1.0-beta", "2.1.0") == 0);
        CHECK(sha256Hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
        CHECK(sha256Hex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
        CHECK(parseShaFile("BA7816BF8F01CFEA414140DE5DAE2223B00361A396177A9CB410FF61F20015AD  HNModManager.exe\r\n") ==
              "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
        CHECK(parseShaFile("not a hash").empty());
        const std::string rel = R"({"tag_name":"v2.1.0","html_url":"https://github.com/x/y/releases/tag/v2.1.0","draft":false,"prerelease":false,
            "assets":[{"name":"HNModManager-2.1.0.zip","browser_download_url":"https://github.com/x/y/releases/download/v2.1.0/HNModManager-2.1.0.zip"},
                      {"name":"HNModManager.exe","browser_download_url":"https://github.com/x/y/releases/download/v2.1.0/HNModManager.exe"},
                      {"name":"HNModManager.exe.sha256","browser_download_url":"https://github.com/x/y/releases/download/v2.1.0/HNModManager.exe.sha256"}]})";
        const auto u = parseRelease(rel);
        CHECK(u && u->version == "2.1.0" && u->exeUrl.find("/HNModManager.exe") != std::string::npos &&
              u->shaUrl.find(".sha256") != std::string::npos);
        CHECK(!parseRelease(R"({"tag_name":"v2.1.0","assets":[]})"));          // no exe: not usable
        CHECK(!parseRelease(R"({"tag_name":"v3.0.0","draft":true,"assets":[]})"));
        CHECK(!parseRelease("<html>rate limited</html>"));
        // replacing a file in use is what happens to the running exe: rename works, write to .new first
        const fs::path dir = root / L"update";
        const fs::path exe = dir / L"App.exe";
        writeText(exe, "old version");
        HANDLE inUse = CreateFileW(exe.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
        const OpResult r = replaceExecutable(exe, "new version");
        CHECK(r.ok);
        CHECK(readFile(exe).value_or("") == "new version");
        CHECK(readFile(fs::path(exe.wstring() + L".old")).value_or("") == "old version");
        CHECK(!fs::exists(fs::path(exe.wstring() + L".new")));
        if (inUse != INVALID_HANDLE_VALUE) CloseHandle(inUse);
        // a second update while the first .old is still there
        CHECK(replaceExecutable(exe, "newer version").ok);
        CHECK(readFile(exe).value_or("") == "newer version");
        // a folder that does not exist cannot take the update, and nothing is left behind
        const OpResult bad = replaceExecutable(dir / L"missing" / L"sub" / L"App.exe", "x");
        CHECK(!bad.ok && bad.error == "update_write");
        // the live GitHub answer (skipped offline): parses, and is not older than this build
        if (const auto body = net::get(kLatestReleaseApi, 4u << 20)) {
            const auto live = parseRelease(*body);
            std::printf("live GitHub release: %s\n", live ? live->version.c_str() : "(no exe asset yet)");
            const auto c = checkForUpdate("0.0.1");
            CHECK(c.ok);
        }
    }

    // --- speed of a status refresh on this PC's real installs (read only) -------------------------
    {
        const auto t0 = std::chrono::steady_clock::now();
        const auto installs = findInstalls();
        const auto mods = defaultMods();
        for (const auto& g : installs) {
            const auto st = scanMods(mods, &g);
            scanOtherMods(st, g);
        }
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
        std::printf("real installs: %zu, full refresh of all of them: %lld ms\n", installs.size(), static_cast<long long>(ms));
    }

    // clean up: everything left goes away for good (the removed Zeta copy is in the Recycle Bin)
    std::error_code ec;
    fs::remove_all(root, ec);
    std::printf("%d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
