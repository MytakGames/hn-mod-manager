#pragma once

#include <atomic>
#include <functional>
#include <map>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/Game.h"
#include "core/Localizer.h"
#include "core/Mods.h"
#include "core/Storage.h"
#include "core/Updater.h"
#include "core/Workshop.h"
#include "ui/Textures.h"
#include "ui/Window.h"

namespace hn::ui {

enum class Page { Mods, Installs, Settings };

class App {
public:
    int run();

private:
    // --- lifecycle ---
    bool init();
    void shutdown();
    void rebuildDpi();
    void frame();
    void tick();  // periodic refresh, game process check, background job

    // --- layout ---
    void drawRoot();
    void drawSidebar();
    void drawContent();
    void navigate(Page p);

    // --- pages (ModsScreen.cpp, InstallsScreen.cpp, SettingsScreen.cpp) ---
    void drawModsPage();
    void drawHero();
    void drawToolbar();
    void drawModCard(const ModStatus& s, int index, float width, float height);
    // Workshop preview, else the mod's Icon128.png, else a gradient with initials.
    void drawModImage(ImDrawList* dl, const ModStatus& s, ImVec2 mn, ImVec2 mx, float rounding);
    void drawModMenu(const ModStatus& s);
    void drawInstallMenu(const ModStatus& s);
    void drawOtherMods();
    void drawInstallsPage();
    void drawSettingsPage();
    // --- dialogs (Dialogs.cpp) ---
    void drawAddModDialog();
    void openAddMod();
    void openDetails(const std::string& workshopId);
    void drawDetailsDialog();

    // --- Steam Workshop data (title, preview, description, author, stats) ---
    void fetchWorkshopData(bool manual);
    void applyWorkshop(WorkshopMap items);
    const WorkshopItem* wsItem(const std::string& id) const;
    std::string modTitle(const ModStatus& s) const;
    std::string formatCount(long long n) const;
    std::string formatDate(long long unixSeconds) const;
    // The description to show: the translation bundled with the manager for the UI language when there is
    // one for the current Workshop text, else the original. `translated` tells which.
    std::string modDescription(const ModStatus& s, bool* translated = nullptr, bool original = false) const;

    // --- self-update from the GitHub releases (core/Updater) ---
    void checkUpdates(bool manual);
    void startUpdate();
    void drawUpdateCard();

    // --- data ---
    void rescanInstalls(bool announce);
    void refreshMods();
    const GameInstall* game() const;
    void selectInstall(int index);
    void checkGameRunning();  // is the selected copy of the game open?
    std::string storeName(Store s) const;
    ImVec4 storeColor(Store s) const;
    int installedCount() const;
    int missingCount() const;  // not installed or with an update

    // --- actions ---
    void launch();
    void runJob(const std::string& modId, std::string doneKey, std::function<OpResult()> fn);
    void installFromWorkshop(const ModStatus& s);
    void installFromFolderPick(const ModStatus& s);
    void installFromZipPick(const ModStatus& s);
    void installFromPakPick(const ModStatus& s);
    void removeInstalled(const fs::path& path, const std::string& name, const std::string& modId);
    void openWorkshopPage(const std::string& id, bool inSteam);
    void addMod(const std::string& id, const std::string& name);
    void forgetMod(const std::string& id);
    void addManualFolder();
    void removeManualFolder(const std::string& folder);
    void persist();
    void toastError(const OpResult& r);

    const std::string& t(const char* key) const { return tr_.tr(key); }

    Window window_;
    std::unique_ptr<Textures> textures_;
    Settings settings_;
    i18n::Localizer tr_;
    std::vector<ModEntry> mods_;
    std::vector<GameInstall> installs_;
    int current_ = -1;
    std::vector<ModStatus> statuses_;
    std::vector<LocalMod> others_;

    Page page_ = Page::Mods;
    float transition_ = 1.0f;
    double pageShownAt_ = 0.0;
    bool scrollTop_ = false;
    int filter_ = 0;
    std::string search_;
    bool othersOpen_ = true;

    // one background install/remove at a time
    std::future<OpResult> job_;
    bool jobActive_ = false;
    std::string jobModId_;
    std::string jobDoneKey_;

    // add-mod dialog
    bool addRequested_ = false;
    bool addFocus_ = false;
    std::string addLink_, addName_;

    // automatic status refresh, scanned off the UI thread
    struct ScanResult {
        std::vector<ModStatus> statuses;
        std::vector<LocalMod> others;
    };
    std::future<ScanResult> scanJob_;
    int scanGen_ = 0, scanJobGen_ = 0;  // a manual refresh makes a running scan stale

    // Workshop data, downloaded on a detached thread (the app never waits for the network)
    struct WorkshopTask {
        std::atomic<bool> done{false};
        WorkshopFetch result;
        bool manual = false;
    };
    WorkshopMap workshop_;  // cleaned for display (characters the font cannot draw removed)
    WorkshopMap wsRaw_;     // the same data as downloaded
    std::shared_ptr<WorkshopTask> wsTask_;
    double lastWsCheck_ = -1e9;
    std::string detailId_;
    bool detailRequested_ = false;
    bool detailOriginal_ = false;   // details window shows the original description

    // self-update: a check or a download on a detached thread
    struct UpdateTask {
        std::atomic<bool> done{false};
        bool manual = false;
        bool install = false;  // download + replace, else only the check
        UpdateCheck check;
        OpResult result;
    };
    std::shared_ptr<UpdateTask> updTask_;
    std::optional<UpdateInfo> update_;  // a newer release
    double lastUpdateCheck_ = -1e9;
    bool updateAnnounced_ = false;
    std::string version_ = HN_VERSION;  // HN_FAKE_VERSION overrides it (update tests)

    double lastScan_ = 0.0, lastProcessCheck_ = -10.0;
    bool gameRunning_ = false;
    double closeAt_ = 0.0;
    int framesToRender_ = 3;
    int pendingAccent_ = -1;
    bool testMouse_ = false;
    ImVec2 testMousePos_{-1.0f, -1.0f};
};

}  // namespace hn::ui
