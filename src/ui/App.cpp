#include "ui/App.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <ctime>
#include <thread>

#include "core/Util.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"
#include "ui/Theme.h"
#include "ui/Widgets.h"

namespace hn::ui {
namespace {

constexpr unsigned kIdleWakeMs = 1000;
constexpr float kSidebarWidth = 248.0f;

COLORREF toColorRef(const ImVec4& c) {
    return RGB(static_cast<int>(c.x * 255), static_cast<int>(c.y * 255), static_cast<int>(c.z * 255));
}

}  // namespace

// --- lifecycle -------------------------------------------------------------------------------

int App::run() {
    if (!init()) return 1;
    bool running = true;
    while (running) {
        const bool hidden = window_.isMinimized() || !window_.isVisible();
        running = window_.processMessages(framesToRender_ <= 0 || hidden, kIdleWakeMs);
        if (!running) break;
        if (hidden) continue;
        frame();
        if (closeAt_ > 0.0 && ImGui::GetTime() >= closeAt_) {
            closeAt_ = 0.0;
            PostMessageW(window_.hwnd(), WM_CLOSE, 0, 0);
        }
    }
    shutdown();
    return 0;
}

bool App::init() {
    tr_.loadEmbedded();
    // Settings written by the old VB.NET version (Italian only) have "AccentArgb" and no "Language".
    const bool vbSettings = readFile(appDataDir() / L"settings.json").value_or("").find("\"AccentArgb\"") != std::string::npos;
    settings_ = loadSettings();
    if (settings_.language.empty() || !tr_.has(settings_.language)) {
        settings_.language = vbSettings ? "it" : i18n::Localizer::detectSystemLanguage();
        persist();  // remember the choice right away
    }
    tr_.setLanguage(settings_.language);
    setAnimationsEnabled(settings_.animations);
    mods_ = loadMods();
    const size_t knownBefore = settings_.knownDefaults.size();
    const int newMods = addNewDefaultMods(mods_, settings_.knownDefaults);
    if (newMods > 0 || settings_.knownDefaults.size() != knownBefore) persist();

    if (!window_.create(L"HN Mod Manager", settings_.windowWidth, settings_.windowHeight,
                        settings_.maximized ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL)) {
        MessageBoxW(nullptr, L"Direct3D 11 is not available on this PC.", L"HN Mod Manager", MB_ICONERROR);
        return false;
    }
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;  // layout is fixed, nothing to save
    ImGui_ImplWin32_Init(window_.hwnd());
    ImGui_ImplDX11_Init(window_.device(), window_.context());
    textures_ = std::make_unique<Textures>(window_.device());
    // Test mode (HN_TEST_MOUSE=1): the mouse position comes only from posted WM_MOUSEMOVE messages,
    // so automated UI tests can click without moving the real cursor.
    if (GetEnvironmentVariableW(L"HN_TEST_MOUSE", nullptr, 0) > 0) {
        testMouse_ = true;
        window_.setMessageHook([this](UINT msg, WPARAM, LPARAM lp, LRESULT&) {
            if (msg == WM_MOUSEMOVE)
                testMousePos_ = {static_cast<float>(static_cast<short>(LOWORD(lp))),
                                 static_cast<float>(static_cast<short>(HIWORD(lp)))};
            return false;
        });
    }
    rebuildDpi();
    {
        wchar_t fake[32] = {};
        if (GetEnvironmentVariableW(L"HN_FAKE_VERSION", fake, 32) > 0) version_ = toUtf8(fake);
    }
    cleanupAfterUpdate();
    if (wcsstr(GetCommandLineW(), L"--updated"))
        pushToast(tr_.f("update.done", {{"version", version_}}), ToastKind::Success, 6.0f);
    applyWorkshop(loadWorkshopCache(workshopCacheDir()));  // saved data first, Steam is asked in tick()

    if (settings_.lastPage == "installs") page_ = Page::Installs;
    if (settings_.lastPage == "settings") page_ = Page::Settings;
    rescanInstalls(false);
    scrollTop_ = true;
    return true;
}

void App::shutdown() {
    int w = settings_.windowWidth, h = settings_.windowHeight;
    bool maxed = settings_.maximized;
    window_.placement(w, h, maxed);
    settings_.windowWidth = w;
    settings_.windowHeight = h;
    settings_.maximized = maxed;
    persist();
    if (job_.valid()) job_.wait();
    if (scanJob_.valid()) scanJob_.wait();
    textures_.reset();
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
}

void App::rebuildDpi() {
    const float scale = window_.dpiScale();
    setDpiScale(scale);
    loadFonts(scale);
    applyTheme(settings_.accent, scale);
    ImGui_ImplDX11_InvalidateDeviceObjects();
    const Palette& p = palette();
    window_.setTitleBarColors(true, toColorRef(p.sidebar), toColorRef(p.text));
}

void App::frame() {
    if (window_.consumeDpiChanged()) rebuildDpi();
    if (pendingAccent_ >= 0) {
        settings_.accent = pendingAccent_;
        pendingAccent_ = -1;
        applyTheme(settings_.accent, window_.dpiScale());
        persist();
    }
    window_.beginFrame();
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    if (testMouse_ && testMousePos_.x >= 0) ImGui::GetIO().AddMousePosEvent(testMousePos_.x, testMousePos_.y);
    ImGui::NewFrame();
    tick();
    drawRoot();
    ImGui::Render();
    const ImVec4 bg = palette().bg;
    const float clear[4] = {bg.x, bg.y, bg.z, 1.0f};
    window_.bindAndClear(clear);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    window_.present();

    const ImGuiIO& io = ImGui::GetIO();
    const bool input = io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f || io.WantTextInput ||
                       ImGui::IsAnyItemActive() || io.MouseWheel != 0.0f || ImGui::IsAnyMouseDown();
    if (consumeRedrawRequest() || input || jobActive_)
        framesToRender_ = 3;
    else
        --framesToRender_;
}

void App::tick() {
    const double now = ImGui::GetTime();
    // finished background job
    if (jobActive_ && job_.valid() && job_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        const OpResult r = job_.get();
        jobActive_ = false;
        jobModId_.clear();
        if (r.ok)
            pushToast(tr_.tr(jobDoneKey_), ToastKind::Success);
        else
            toastError(r);
        textures_->clear();
        refreshMods();
    }
    // Steam Workshop data: a finished download, or a new one when something is missing or old
    if (wsTask_ && wsTask_->done.load()) {
        const std::shared_ptr<WorkshopTask> task = std::move(wsTask_);
        if (task->result.ok)
            applyWorkshop(std::move(task->result.items));
        else if (task->manual)
            pushToast(t("ws.offline"), ToastKind::Warning);
        requestRedraw();
    }
    if (!wsTask_ && now - lastWsCheck_ > 60.0) fetchWorkshopData(false);
    // self-update: a finished check or download, and a check at start and every 6 hours
    if (updTask_ && updTask_->done.load()) {
        const std::shared_ptr<UpdateTask> task = std::move(updTask_);
        if (task->install) {
            if (task->result.ok) {
                if (restartApp())
                    closeAt_ = now + 0.05;  // the new copy waits for this one to close
                else
                    pushToast(t("update.restart"), ToastKind::Info, 8.0f);
                update_.reset();
            } else {
                toastError(task->result);
            }
        } else if (!task->check.ok) {
            if (task->manual) pushToast(t("update.offline"), ToastKind::Warning);
        } else if (task->check.update) {
            update_ = task->check.update;
            if (task->manual || !updateAnnounced_)
                pushToast(tr_.f("update.toast", {{"version", update_->version}}), ToastKind::Info, 6.0f);
            updateAnnounced_ = true;
        } else {
            update_.reset();
            if (task->manual) pushToast(t("update.up_to_date"), ToastKind::Success);
        }
        requestRedraw();
    }
    if (settings_.checkUpdates && !updTask_ && now - lastUpdateCheck_ > 6 * 3600.0) checkUpdates(false);
    // the game process (shows "running" and disables Play)
    if (now - lastProcessCheck_ > 2.0) {
        lastProcessCheck_ = now;
        checkGameRunning();
    }
    // auto refresh: picks up Steam downloads and changes made in Explorer (scanned on a worker thread)
    if (scanJob_.valid() && scanJob_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        ScanResult r = scanJob_.get();
        lastScan_ = now;
        if (scanJobGen_ == scanGen_ && !jobActive_) {
            bool changed = r.statuses.size() != statuses_.size() || r.others.size() != others_.size();
            for (size_t i = 0; !changed && i < r.statuses.size(); ++i) {
                const ModStatus &a = r.statuses[i], &b = statuses_[i];
                changed = a.state != b.state || a.how != b.how || a.installedPath != b.installedPath ||
                          a.entry.workshopId != b.entry.workshopId || a.info.has_value() != b.info.has_value() ||
                          (a.info && b.info && (a.info->friendlyName != b.info->friendlyName || a.info->version != b.info->version));
            }
            for (size_t i = 0; !changed && i < r.others.size(); ++i) changed = r.others[i].folder != others_[i].folder;
            if (changed) {
                statuses_ = std::move(r.statuses);
                others_ = std::move(r.others);
                requestRedraw();
            }
        }
    }
    // every 3 s while the window is in front, every 20 s behind other windows (minimized: no frames, no scans)
    const double every = GetForegroundWindow() == window_.hwnd() ? 3.0 : 20.0;
    if (settings_.autoRefresh && !jobActive_ && !scanJob_.valid() && now - lastScan_ > every) {
        const std::vector<ModEntry> mods = mods_;
        const std::optional<GameInstall> g = game() ? std::optional<GameInstall>(*game()) : std::nullopt;
        scanJobGen_ = scanGen_;
        scanJob_ = std::async(std::launch::async, [mods, g] {
            ScanResult r;
            r.statuses = scanMods(mods, g ? &*g : nullptr);
            if (g) r.others = scanOtherMods(r.statuses, *g);
            return r;
        });
    }
}

// --- layout ------------------------------------------------------------------------------------

void App::navigate(Page p) {
    if (p == page_) return;
    page_ = p;
    transition_ = 0.0f;
    pageShownAt_ = ImGui::GetTime();
    scrollTop_ = true;
    settings_.lastPage = p == Page::Mods ? "mods" : p == Page::Installs ? "installs" : "settings";
    persist();
    requestRedraw();
}

void App::drawRoot() {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::Begin("##root", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollbar);
    ImGui::PopStyleVar(2);
    drawSidebar();
    ImGui::SameLine(0, 0);
    drawContent();
    drawAddModDialog();
    drawDetailsDialog();
    drawConfirm();
    ImGui::End();
    drawToasts();
}

void App::drawSidebar() {
    const Palette& p = palette();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, p.sidebar);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {dp(16), dp(20)});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {dp(8), dp(4)});
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0.0f);
    ImGui::BeginChild("##sidebar", {dp(kSidebarWidth), 0}, ImGuiChildFlags_AlwaysUseWindowPadding,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 wpos = ImGui::GetWindowPos();
    const ImVec2 wsize = ImGui::GetWindowSize();
    // subtle accent glow in the top-left corner + separator line
    gradientRect(dl, wpos, {wpos.x + wsize.x, wpos.y + dp(220)}, col(p.accent, 0.10f), col(p.accent, 0.0f), 0.0f, wpos,
                 {wpos.x + dp(60), wpos.y + dp(220)});
    dl->AddLine({wpos.x + wsize.x - 1, wpos.y}, {wpos.x + wsize.x - 1, wpos.y + wsize.y}, col(p.border));

    // brand
    const ImVec2 b = ImGui::GetCursorScreenPos();
    drawLogo(dl, {b.x + dp(22), b.y + dp(22)}, dp(44));
    ImFont* sb = fonts().semibold;
    dl->AddText(sb, sb->FontSize * 1.08f, {b.x + dp(56), b.y + dp(2)}, col(p.text), "HN Mod Manager");
    ImFont* sm = fonts().small;
    dl->AddText(sm, sm->FontSize, {b.x + dp(56), b.y + dp(24)}, col(p.textMuted), t("app.subtitle").c_str());
    ImGui::Dummy({0, dp(70)});

    ImFont* cap = fonts().smallBold;
    dl->AddText(cap, cap->FontSize, {ImGui::GetCursorScreenPos().x + dp(8), ImGui::GetCursorScreenPos().y},
                col(p.textFaint), t("nav.section").c_str());
    ImGui::Dummy({0, dp(22)});

    const int missing = game() ? missingCount() : 0;
    if (navItem("mods", t("nav.mods").c_str(), ico::Library, page_ == Page::Mods, missing, col(p.warning)))
        navigate(Page::Mods);
    if (navItem("installs", t("nav.installs").c_str(), ico::Drive, page_ == Page::Installs, 0, 0))
        navigate(Page::Installs);
    if (update_) drawUpdateCard();

    // bottom block: play card, settings, version
    const float bottom = dp(150) + dp(44) + dp(30);
    const float y = ImGui::GetWindowHeight() - bottom - dp(20);
    if (ImGui::GetCursorPosY() < y) ImGui::SetCursorPosY(y);

    {
        const ImVec2 cp = ImGui::GetCursorScreenPos();
        const float w = ImGui::GetContentRegionAvail().x;
        const ImVec2 cmx{cp.x + w, cp.y + dp(138)};
        gradientRect(dl, cp, cmx, col(p.accent, 0.22f), col(p.accent2, 0.10f), dp(16), cp, cmx);
        dl->AddRect(cp, cmx, col(p.accent, 0.30f), dp(16));
        const GameInstall* g = game();
        ImFont* f = fonts().smallBold;
        dl->AddText(f, f->FontSize, {cp.x + dp(14), cp.y + dp(12)}, col(p.textMuted), t("sidebar.ready").c_str());
        const std::string line = g ? storeName(g->store) : t("hero.not_found");
        dl->AddText(fonts().semibold, fonts().semibold->FontSize, {cp.x + dp(14), cp.y + dp(32)}, col(p.text),
                    line.c_str());
        if (gameRunning_) {
            const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(ImGui::GetTime()) * 4.0f);
            dl->AddCircleFilled({cp.x + w - dp(20), cp.y + dp(20)}, dp(4) + pulse * dp(2), col(p.success, 0.4f), 16);
            dl->AddCircleFilled({cp.x + w - dp(20), cp.y + dp(20)}, dp(4), col(p.success), 16);
            requestRedraw();
        }
        ImGui::SetCursorScreenPos({cp.x + dp(12), cp.y + dp(74)});
        const char* label = gameRunning_ ? t("hero.running").c_str() : t("action.play").c_str();
        if (button(label, "##sideplay", Btn::Primary, ico::Play, g && !gameRunning_, w - dp(24), dp(48))) launch();
        ImGui::SetCursorScreenPos({cp.x, cmx.y + dp(12)});
        ImGui::Dummy({0, 0});
    }
    if (navItem("settings", t("nav.settings").c_str(), ico::Settings, page_ == Page::Settings, 0, 0))
        navigate(Page::Settings);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + dp(14));
    ImGui::PushFont(fonts().small);
    ImGui::TextColored(p.textFaint, "%s", tr_.f("app.version", {{"version", HN_VERSION}}).c_str());
    ImGui::PopFont();

    ImGui::EndChild();
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor();
}

void App::drawContent() {
    const Palette& p = palette();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {dp(40), dp(30)});
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, dp(10));
    ImGui::BeginChild("##content", {0, 0}, ImGuiChildFlags_AlwaysUseWindowPadding);
    // ambient glow behind the content
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 wp = ImGui::GetWindowPos(), ws = ImGui::GetWindowSize();
        gradientRect(dl, wp, {wp.x + ws.x, wp.y + dp(420)}, col(p.accent2, 0.07f), col(p.accent2, 0.0f), 0.0f, wp,
                     {wp.x, wp.y + dp(420)});
    }
    if (scrollTop_) {
        ImGui::SetScrollY(0.0f);
        scrollTop_ = false;
    }
    if (transition_ < 1.0f) {
        transition_ = animationsEnabled() ? std::min(1.0f, transition_ + ImGui::GetIO().DeltaTime * 3.5f) : 1.0f;
        requestRedraw();
    }
    const float e = easeOutCubic(transition_);
    const float avail = ImGui::GetContentRegionAvail().x;
    const float width = std::min(avail, dp(page_ == Page::Settings ? 900.0f : 1240.0f));
    ImGui::SetCursorPos({ImGui::GetCursorPosX() + (avail - width) * 0.5f, ImGui::GetCursorPosY() + (1.0f - e) * dp(16)});
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 0.2f + 0.8f * e);
    ImGui::BeginChild("##page", {width, 0}, ImGuiChildFlags_AutoResizeY, ImGuiWindowFlags_NoScrollbar);
    switch (page_) {
        case Page::Mods: drawModsPage(); break;
        case Page::Installs: drawInstallsPage(); break;
        case Page::Settings: drawSettingsPage(); break;
    }
    ImGui::Dummy({0, dp(24)});
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
}

// --- data ----------------------------------------------------------------------------------------

const GameInstall* App::game() const {
    return current_ >= 0 && current_ < static_cast<int>(installs_.size()) ? &installs_[static_cast<size_t>(current_)]
                                                                           : nullptr;
}

void App::rescanInstalls(bool announce) {
    const GameInstall* prev = game();
    const std::optional<GameInstall> keep = prev ? std::optional<GameInstall>(*prev) : std::nullopt;
    installs_ = findInstalls();
    for (const auto& folder : settings_.manualFolders) {
        if (auto g = installFromFolder(toWide(folder))) {
            bool dup = false;
            for (const auto& x : installs_) dup = dup || iequals(pathUtf8(x.dir), pathUtf8(g->dir));
            if (!dup) installs_.push_back(*g);
        }
    }
    current_ = -1;
    // 1) the one in use before, 2) the one chosen in a previous session, 3) the preferred store, 4) the first
    for (int i = 0; i < static_cast<int>(installs_.size()) && current_ < 0; ++i)
        if (keep && installs_[static_cast<size_t>(i)].sameAs(*keep)) current_ = i;
    for (int i = 0; i < static_cast<int>(installs_.size()) && current_ < 0; ++i)
        if (!settings_.selectedInstall.empty() &&
            iequals(pathUtf8(installs_[static_cast<size_t>(i)].dir), settings_.selectedInstall))
            current_ = i;
    const std::string pref = settings_.preferredStore;
    for (int i = 0; i < static_cast<int>(installs_.size()) && current_ < 0; ++i) {
        const Store s = installs_[static_cast<size_t>(i)].store;
        if ((pref == "steam" && s == Store::Steam) || (pref == "epic" && s == Store::Epic) ||
            (pref == "manual" && s == Store::Manual))
            current_ = i;
    }
    if (current_ < 0 && !installs_.empty()) current_ = 0;
    refreshMods();
    if (announce) {
        if (installs_.empty())
            pushToast(t("toast.no_game"), ToastKind::Warning);
        else
            pushToast(tr_.plural("toast.found_installs", static_cast<long long>(installs_.size())), ToastKind::Success);
    }
}

void App::refreshMods() {
    ++scanGen_;  // a background scan started before this change is out of date
    statuses_ = scanMods(mods_, game());
    others_.clear();
    if (const GameInstall* g = game()) others_ = scanOtherMods(statuses_, *g);
    lastScan_ = ImGui::GetCurrentContext() ? ImGui::GetTime() : 0.0;
    checkGameRunning();  // the selected game may have changed
}

void App::checkGameRunning() {
    const GameInstall* g = game();
    const bool running = g && isGameRunning(*g);
    if (running == gameRunning_) return;
    gameRunning_ = running;
    requestRedraw();
}

void App::selectInstall(int index) {
    if (index < 0 || index >= static_cast<int>(installs_.size()) || index == current_) return;
    current_ = index;
    settings_.selectedInstall = pathUtf8(installs_[static_cast<size_t>(index)].dir);
    persist();
    refreshMods();
    pushToast(tr_.f("toast.using", {{"store", storeName(installs_[static_cast<size_t>(index)].store)}}),
              ToastKind::Info);
}

std::string App::storeName(Store s) const {
    switch (s) {
        case Store::Steam: return "Steam";
        case Store::Epic: return "Epic Games";
        case Store::Manual: break;
    }
    return t("store.manual");
}

ImVec4 App::storeColor(Store s) const {
    const Palette& p = palette();
    switch (s) {
        case Store::Steam: return p.steam;
        case Store::Epic: return p.epic;
        case Store::Manual: break;
    }
    return p.manual;
}

int App::installedCount() const {
    int n = 0;
    for (const auto& s : statuses_) n += s.state == ModState::Installed || s.state == ModState::Update ? 1 : 0;
    return n;
}

int App::missingCount() const {
    int n = 0;
    for (const auto& s : statuses_) n += s.state == ModState::Missing || s.state == ModState::Update ? 1 : 0;
    return n;
}

void App::persist() { saveSettings(settings_); }

// --- actions --------------------------------------------------------------------------------------

void App::launch() {
    const GameInstall* g = game();
    if (!g) {
        pushToast(t("toast.no_game"), ToastKind::Warning);
        return;
    }
    std::string err;
    if (!launchGame(*g, err)) {
        pushToast(t(err == "exe" ? "toast.launch_no_exe" : "toast.launch_failed"), ToastKind::Error, 6.0f);
        return;
    }
    pushToast(tr_.f("toast.launching", {{"store", storeName(g->store)}}), ToastKind::Success);
    lastProcessCheck_ = ImGui::GetTime() + 3.0;  // give the store a moment before checking the process
    if (settings_.closeOnLaunch) closeAt_ = ImGui::GetTime() + 1.4;
}

void App::runJob(const std::string& modId, std::string doneKey, std::function<OpResult()> fn) {
    if (jobActive_) {
        pushToast(t("toast.busy"), ToastKind::Warning);
        return;
    }
    checkGameRunning();
    if (gameRunning_) {
        pushToast(t("toast.game_running"), ToastKind::Warning, 6.0f);
        return;
    }
    jobActive_ = true;
    jobModId_ = modId;
    jobDoneKey_ = std::move(doneKey);
    job_ = std::async(std::launch::async, std::move(fn));
    requestRedraw();
}

void App::toastError(const OpResult& r) {
    std::string msg = tr_.f(("error." + r.error).c_str(), {{"detail", r.detail}});
    pushToast(msg, ToastKind::Error, 7.0f);
}

void App::installFromWorkshop(const ModStatus& s) {
    const GameInstall* g = game();
    if (!g || !s.workshopCopy) return;
    const GameInstall copy = *g;
    const fs::path src = *s.workshopCopy;
    const bool update = s.state == ModState::Update;
    runJob(s.entry.workshopId, update ? "toast.updated" : "toast.installed",
           [src, copy] { return installModFolder(src, copy); });
}

void App::installFromFolderPick(const ModStatus& s) {
    const GameInstall* g = game();
    if (!g) return;
    const auto dir = pickFolder(window_.hwnd(), toWide(t("pick.mod_folder")));
    if (!dir) return;
    const GameInstall copy = *g;
    const fs::path src = *dir;
    runJob(s.entry.workshopId, "toast.installed", [src, copy] { return installModFolder(src, copy); });
}

void App::installFromZipPick(const ModStatus& s) {
    const GameInstall* g = game();
    if (!g) return;
    const auto files = pickFiles(window_.hwnd(), toWide(t("pick.zip")), L"ZIP", L"*.zip");
    if (files.empty()) return;
    const GameInstall copy = *g;
    const fs::path zip = files.front();
    const std::string name = s.entry.name;
    runJob(s.entry.workshopId, "toast.installed", [zip, copy, name] { return installZip(zip, copy, name); });
}

void App::installFromPakPick(const ModStatus& s) {
    const GameInstall* g = game();
    if (!g) return;
    const auto files = pickFiles(window_.hwnd(), toWide(t("pick.pak")), L"Unreal .pak", L"*.pak");
    if (files.empty()) return;
    const GameInstall copy = *g;
    const std::string name = s.entry.name;
    runJob(s.entry.workshopId, "toast.installed", [files, copy, name] { return installPaks(files, copy, name); });
}

void App::removeInstalled(const fs::path& path, const std::string& name, const std::string& modId) {
    auto doIt = [this, path, modId] {
        runJob(modId, "toast.removed", [path] { return removeMod(path); });
    };
    if (!settings_.confirmRemove) {
        doIt();
        return;
    }
    ConfirmRequest req;
    req.title = tr_.f("confirm.remove_title", {{"name", name}});
    req.body = tr_.f("confirm.remove_body", {{"path", pathUtf8(path)}});
    req.confirmLabel = t("action.remove");
    req.cancelLabel = t("action.cancel");
    req.danger = true;
    req.onConfirm = doIt;
    requestConfirm(std::move(req));
}

void App::openWorkshopPage(const std::string& id, bool inSteam) {
    const std::string web = "https://steamcommunity.com/sharedfiles/filedetails/?id=" + id;
    openUrl(inSteam ? "steam://url/CommunityFilePage/" + id : web);
}

void App::addMod(const std::string& id, const std::string& name) {
    for (const auto& m : mods_) {
        if (m.workshopId == id) {
            pushToast(t("toast.already_listed"), ToastKind::Warning);
            return;
        }
    }
    mods_.insert(mods_.begin(), ModEntry{name.empty() ? "Mod " + id : name, id});
    saveMods(mods_);
    refreshMods();
    fetchWorkshopData(true);  // title, image and description of the new mod
    pushToast(tr_.f("toast.added", {{"name", mods_.front().name}}), ToastKind::Success);
}

// --- self-update ---------------------------------------------------------------------------------

void App::checkUpdates(bool manual) {
    lastUpdateCheck_ = ImGui::GetTime();
    if (updTask_) return;
    auto task = std::make_shared<UpdateTask>();
    task->manual = manual;
    updTask_ = task;
    std::thread([task, version = version_, hwnd = window_.hwnd()] {
        task->check = checkForUpdate(version);
        task->done.store(true);
        PostMessageW(hwnd, WM_NULL, 0, 0);
    }).detach();
}

void App::startUpdate() {
    if (!update_ || updTask_) return;
    auto task = std::make_shared<UpdateTask>();
    task->install = true;
    updTask_ = task;
    std::thread([task, info = *update_, hwnd = window_.hwnd()] {
        task->result = installUpdate(info);
        task->done.store(true);
        PostMessageW(hwnd, WM_NULL, 0, 0);
    }).detach();
}

void App::drawUpdateCard() {
    const Palette& p = palette();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImGui::Dummy({0, dp(10)});
    const ImVec2 cp = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    const ImVec2 cmx{cp.x + w, cp.y + dp(124)};
    dl->AddRectFilled(cp, cmx, col(p.success, 0.10f), dp(14));
    dl->AddRect(cp, cmx, col(p.success, 0.35f), dp(14));
    drawIcon(dl, ico::Download, {cp.x + dp(24), cp.y + dp(24)}, dp(16), col(p.success));
    ImFont* f = fonts().smallBold;
    dl->AddText(f, f->FontSize, {cp.x + dp(40), cp.y + dp(15)}, col(p.text), t("update.available_title").c_str());
    const std::string ver = tr_.f("app.version", {{"version", update_->version}});
    dl->AddText(fonts().small, fonts().small->FontSize, {cp.x + dp(40), cp.y + dp(34)}, col(p.textMuted), ver.c_str());
    // "what's new" link to the release page
    ImGui::SetCursorScreenPos({cp.x + w - dp(14) - ImGui::CalcTextSize(t("update.whats_new").c_str()).x, cp.y + dp(34)});
    ImGui::PushFont(fonts().small);
    ImGui::PushStyleColor(ImGuiCol_Text, p.accent);
    ImGui::TextUnformatted(t("update.whats_new").c_str());
    ImGui::PopStyleColor();
    ImGui::PopFont();
    if (ImGui::IsItemHovered()) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        dl->AddLine({a.x, b.y}, b, col(p.accent));
    }
    if (ImGui::IsItemClicked()) openUrl(update_->pageUrl);
    ImGui::SetCursorScreenPos({cp.x + dp(12), cp.y + dp(64)});
    const bool busy = updTask_ && updTask_->install;
    const char* label = busy ? t("update.downloading").c_str() : t("update.install").c_str();
    if (button(label, "##update", Btn::Primary, busy ? nullptr : ico::Download, !busy && !jobActive_, w - dp(24), dp(46)))
        startUpdate();
    if (busy) {
        const ImVec2 bmin = ImGui::GetItemRectMin(), bmax = ImGui::GetItemRectMax();
        spinner(dl, {bmin.x + dp(22), (bmin.y + bmax.y) * 0.5f}, dp(8), IM_COL32_WHITE);
        requestRedraw();
    }
    ImGui::SetCursorScreenPos({cp.x, cmx.y + dp(4)});
    ImGui::Dummy({0, 0});
}

// --- Steam Workshop data ------------------------------------------------------------------------

void App::fetchWorkshopData(bool manual) {
    lastWsCheck_ = ImGui::GetCurrentContext() ? ImGui::GetTime() : 0.0;
    if (wsTask_ || mods_.empty()) return;
    // automatic checks only when a mod has no data yet or the data is older than 6 hours
    std::vector<std::string> ids;
    bool needed = manual;
    const long long now = unixNow();
    for (const auto& m : mods_) {
        ids.push_back(m.workshopId);
        const WorkshopItem* w = wsItem(m.workshopId);
        if (!w || now - w->fetchedAt > 6 * 3600 || now < w->fetchedAt) needed = true;
    }
    if (!needed) return;
    auto task = std::make_shared<WorkshopTask>();
    task->manual = manual;
    wsTask_ = task;
    // Detached: closing the app never waits for Steam. The task owns copies of everything it reads.
    std::thread([task, ids, known = wsRaw_, dir = workshopCacheDir(), hwnd = window_.hwnd()] {
        task->result = fetchWorkshop(ids, known, dir);
        task->done.store(true);
        PostMessageW(hwnd, WM_NULL, 0, 0);  // wake the UI loop
    }).detach();
}

void App::applyWorkshop(WorkshopMap items) {
    // keep only characters the UI font can draw (emoji and other scripts would show as "?")
    auto clean = [](const std::string& in) {
        ImFont* f = fonts().regular;
        if (!f) return in;
        std::string out;
        const char* s = in.c_str();
        const char* end = s + in.size();
        while (s < end) {
            unsigned int c = 0;
            const int n = ImTextCharFromUtf8(&c, s, end);
            if (n <= 0) break;
            if (c == '\n' || c == '\t' || f->FindGlyphNoFallback(static_cast<ImWchar>(c)))
                out.append(s, static_cast<size_t>(n));
            s += n;
        }
        return trim(out);
    };
    wsRaw_ = items;  // as Steam sent it: the next download compares against this
    for (auto& [id, w] : items) {
        w.title = clean(w.title);
        w.description = clean(w.description);
        w.creatorName = clean(w.creatorName);
    }
    workshop_ = std::move(items);
}

const WorkshopItem* App::wsItem(const std::string& id) const {
    const auto it = workshop_.find(id);
    return it == workshop_.end() ? nullptr : &it->second;
}

std::string App::modTitle(const ModStatus& s) const {
    if (const WorkshopItem* w = wsItem(s.entry.workshopId); w && w->found && !w->title.empty()) return w->title;
    return s.displayName();
}

std::string App::modDescription(const ModStatus& s, bool* translated, bool original) const {
    if (translated) *translated = false;
    const WorkshopItem* w = wsItem(s.entry.workshopId);
    if (w && w->found && !w->description.empty()) {
        if (!original && settings_.translateDescriptions) {
            // locales/<lang>.json: "workshop_text": { "<id>": { "source": <fingerprint>, "text": ... } }
            const std::string key = "workshop_text." + s.entry.workshopId;
            const std::string* source = tr_.find(key + ".source");
            const std::string* text = tr_.find(key + ".text");
            const auto raw = wsRaw_.find(s.entry.workshopId);
            if (source && text && raw != wsRaw_.end() && *source == textFingerprint(raw->second.description)) {
                if (translated) *translated = true;
                return *text;
            }
        }
        return w->description;
    }
    if (s.info && !s.info->description.empty()) return s.info->description;
    return t("mods.no_description");
}

std::string App::formatCount(long long n) const {
    const std::string sep = settings_.language == "en" ? "," : settings_.language == "fr" || settings_.language == "ru" ? " " : ".";
    std::string digits = std::to_string(n < 0 ? 0 : n), out;
    for (size_t i = 0; i < digits.size(); ++i) {
        if (i > 0 && (digits.size() - i) % 3 == 0) out += sep;
        out += digits[i];
    }
    return out;
}

std::string App::formatDate(long long unixSeconds) const {
    if (unixSeconds <= 0) return "-";
    // Windows formats the month in the UI language ("19 dic 2026", "Dec 19, 2026"...)
    static const std::map<std::string, const wchar_t*> locales = {
        {"it", L"it-IT"}, {"en", L"en-US"}, {"es", L"es-ES"}, {"fr", L"fr-FR"},
        {"de", L"de-DE"}, {"pt", L"pt-BR"}, {"ru", L"ru-RU"}};
    const auto it = locales.find(settings_.language);
    const wchar_t* loc = it != locales.end() ? it->second : L"en-US";
    const std::time_t tt = static_cast<std::time_t>(unixSeconds);
    std::tm tmv{};
    localtime_s(&tmv, &tt);
    SYSTEMTIME st{};
    st.wYear = static_cast<WORD>(tmv.tm_year + 1900);
    st.wMonth = static_cast<WORD>(tmv.tm_mon + 1);
    st.wDay = static_cast<WORD>(tmv.tm_mday);
    wchar_t buf[64] = {};
    const wchar_t* fmt = settings_.language == "en" ? L"MMM d, yyyy" : settings_.language == "de" ? L"d. MMM yyyy" : L"d MMM yyyy";
    if (GetDateFormatEx(loc, 0, &st, fmt, buf, 64, nullptr) <= 0) return std::to_string(st.wDay) + "/" + std::to_string(st.wMonth) + "/" + std::to_string(st.wYear);
    return toUtf8(buf);
}

void App::forgetMod(const std::string& id) {
    const auto it = std::find_if(mods_.begin(), mods_.end(), [&](const ModEntry& m) { return m.workshopId == id; });
    if (it == mods_.end()) return;
    const std::string name = it->name;
    mods_.erase(it);
    saveMods(mods_);
    refreshMods();
    pushToast(tr_.f("toast.forgotten", {{"name", name}}), ToastKind::Info);
}

void App::addManualFolder() {
    const auto dir = pickFolder(window_.hwnd(), toWide(t("pick.game_folder")));
    if (!dir) return;
    const auto g = installFromFolder(*dir);
    if (!g) {
        pushToast(t("toast.not_game_folder"), ToastKind::Error, 6.0f);
        return;
    }
    const std::string folder = pathUtf8(g->dir);
    for (const auto& x : installs_) {
        if (iequals(pathUtf8(x.dir), folder)) {
            pushToast(t("toast.folder_known"), ToastKind::Info);
            return;
        }
    }
    settings_.manualFolders.push_back(folder);
    settings_.selectedInstall = folder;
    persist();
    rescanInstalls(false);
    pushToast(t("toast.folder_added"), ToastKind::Success);
}

void App::removeManualFolder(const std::string& folder) {
    auto& v = settings_.manualFolders;
    v.erase(std::remove_if(v.begin(), v.end(), [&](const std::string& f) { return iequals(f, folder); }), v.end());
    if (iequals(settings_.selectedInstall, folder)) settings_.selectedInstall.clear();
    persist();
    rescanInstalls(false);
}

}  // namespace hn::ui
