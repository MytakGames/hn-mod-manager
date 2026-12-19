#include <algorithm>

#include "core/Util.h"
#include "ui/App.h"
#include "ui/Theme.h"
#include "ui/Widgets.h"

namespace hn::ui {

void App::drawSettingsPage() {
    const Palette& p = palette();
    pageHeader(t("settings.title").c_str(), t("settings.subtitle").c_str());
    bool changed = false;

    // --- general ---
    sectionTitle(t("settings.general").c_str(), ico::Settings);
    beginCard("##general");
    {
        const auto langs = tr_.languages();
        std::vector<std::string> names;
        int sel = 0;
        for (size_t i = 0; i < langs.size(); ++i) {
            names.push_back(tr_.displayName(langs[i]));
            if (langs[i] == tr_.language()) sel = static_cast<int>(i);
        }
        settingRow(ico::Globe, t("settings.language").c_str(), t("settings.language_desc").c_str(), dp(220), [&] {
            if (combo("##lang", names, &sel, dp(220))) {
                settings_.language = langs[static_cast<size_t>(sel)];
                tr_.setLanguage(settings_.language);
                changed = true;
                pushToast(t("toast.language"), ToastKind::Success);
            }
        });
    }
    {
        const std::vector<std::string> keys = {"auto", "steam", "epic", "manual"};
        const std::vector<std::string> names = {t("settings.store_auto"), "Steam", "Epic Games", t("store.manual")};
        int sel = static_cast<int>(std::find(keys.begin(), keys.end(), settings_.preferredStore) - keys.begin());
        if (sel >= static_cast<int>(keys.size())) sel = 0;
        settingRow(ico::Game, t("settings.preferred").c_str(), t("settings.preferred_desc").c_str(), dp(220), [&] {
            if (combo("##store", names, &sel, dp(220))) {
                settings_.preferredStore = keys[static_cast<size_t>(sel)];
                settings_.selectedInstall.clear();
                changed = true;
                rescanInstalls(false);
            }
        });
    }
    settingRow(ico::Sync, t("settings.auto_refresh").c_str(), t("settings.auto_refresh_desc").c_str(), dp(44),
               [&] { changed |= toggle("##auto", &settings_.autoRefresh); });
    settingRow(ico::Play, t("settings.close_on_launch").c_str(), t("settings.close_on_launch_desc").c_str(), dp(44),
               [&] { changed |= toggle("##close", &settings_.closeOnLaunch); });
    settingRow(ico::Delete, t("settings.confirm_remove").c_str(), t("settings.confirm_remove_desc").c_str(), dp(44),
               [&] { changed |= toggle("##confirm", &settings_.confirmRemove); });
    settingRow(ico::Download, t("settings.updates").c_str(), t("settings.updates_desc").c_str(), dp(44), [&] {
        if (toggle("##updates", &settings_.checkUpdates)) {
            changed = true;
            if (settings_.checkUpdates) checkUpdates(false);
        }
    });
    settingRow(ico::Globe, t("settings.translate").c_str(), t("settings.translate_desc").c_str(), dp(44),
               [&] { changed |= toggle("##translate", &settings_.translateDescriptions); });
    endCard();

    // --- appearance ---
    sectionTitle(t("settings.appearance").c_str(), ico::Color);
    beginCard("##look");
    const float swatch = dp(30), sgap = dp(10);
    const float swatchesW = static_cast<float>(accentCount()) * (swatch + sgap) - sgap;
    settingRow(ico::Color, t("settings.accent").c_str(), t(accentPreset(settings_.accent).key).c_str(), swatchesW, [&] {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        for (int i = 0; i < accentCount(); ++i) {
            ImGui::PushID(i);
            const ImVec2 pos = ImGui::GetCursorScreenPos();
            const bool click = ImGui::InvisibleButton("##sw", {swatch, swatch + dp(8)});
            const bool hov = ImGui::IsItemHovered();
            if (hov) {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                tooltip(t(accentPreset(i).key).c_str());
            }
            const bool sel = settings_.accent == i;
            const float grow = animate(ImGui::GetID("##g"), hov || sel ? 1.0f : 0.0f) * dp(2);
            const ImVec2 c{pos.x + swatch * 0.5f, pos.y + dp(4) + swatch * 0.5f};
            const float r = swatch * 0.5f - dp(3) + grow;
            const AccentPreset& a = accentPreset(i);
            gradientRect(dl, {c.x - r, c.y - r}, {c.x + r, c.y + r}, col(a.a), col(a.b), r, {c.x - r, c.y - r},
                         {c.x + r, c.y + r});
            if (sel) {
                dl->AddCircle(c, r + dp(4), col(p.text), 32, dp(2));
                drawIcon(dl, ico::Check, c, dp(12), IM_COL32_WHITE);
            }
            if (click && !sel) pendingAccent_ = i;  // applied before the next frame
            ImGui::PopID();
            if (i + 1 < accentCount()) ImGui::SameLine(0, sgap);
        }
    });
    settingRow(ico::Bolt, t("settings.animations").c_str(), t("settings.animations_desc").c_str(), dp(44), [&] {
        if (toggle("##anim", &settings_.animations)) {
            setAnimationsEnabled(settings_.animations);
            changed = true;
        }
    });
    settingRow(ico::List, t("settings.compact").c_str(), t("settings.compact_desc").c_str(), dp(44),
               [&] { changed |= toggle("##compact", &settings_.compactCards); });
    endCard();

    // --- data ---
    sectionTitle(t("settings.data").c_str(), ico::Save);
    beginCard("##data");
    {
        const float w = buttonWidth(t("action.open").c_str(), ico::Folder);
        settingRow(ico::Folder, t("settings.data_folder").c_str(), pathUtf8(appDataDir()).c_str(), w, [&] {
            if (button(t("action.open").c_str(), "##opendata", Btn::Secondary, ico::Folder)) openFolder(appDataDir());
        });
    }
    {
        const float w = buttonWidth(t("action.restore").c_str(), ico::Refresh);
        settingRow(ico::Library, t("settings.restore").c_str(), t("settings.restore_desc").c_str(), w, [&] {
            if (button(t("action.restore").c_str(), "##restore", Btn::Secondary, ico::Refresh)) {
                const int added = restoreDefaultMods(mods_);
                refreshMods();
                pushToast(added > 0 ? tr_.plural("toast.restored", added) : t("toast.restored_none"),
                          added > 0 ? ToastKind::Success : ToastKind::Info);
            }
        });
    }
    endCard();

    // --- about ---
    sectionTitle(t("settings.about").c_str(), ico::Info);
    beginCard("##about", 24, 22);
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        drawLogo(dl, {pos.x + dp(32), pos.y + dp(32)}, dp(64));
        ImFont* tf = fonts().title;
        dl->AddText(tf, tf->FontSize * 0.8f, {pos.x + dp(84), pos.y + dp(4)}, col(p.text), "HN Mod Manager");
        const std::string ver = tr_.f("app.version", {{"version", HN_VERSION}}) + "   ·   C++ / Dear ImGui / DirectX 11";
        dl->AddText(fonts().small, fonts().small->FontSize, {pos.x + dp(84), pos.y + dp(38)}, col(p.textMuted), ver.c_str());
        ImGui::Dummy({0, dp(70)});
        mutedText(t("settings.about_body").c_str());
        ImGui::Dummy({0, dp(10)});
        const bool checking = updTask_ && !updTask_->install;
        const char* label = checking ? t("update.checking").c_str() : t("update.check").c_str();
        if (button(label, "##checkupd", Btn::Secondary, ico::Sync, !updTask_)) checkUpdates(true);
        ImGui::SameLine(0, dp(10));
        if (button("GitHub", "##github", Btn::Ghost, ico::Open)) openUrl(kRepoUrl);
        ImGui::SameLine(0, dp(16));
        ImGui::AlignTextToFramePadding();
        ImGui::PushFont(fonts().small);
        if (update_)
            ImGui::TextColored(p.success, "%s", tr_.f("update.toast", {{"version", update_->version}}).c_str());
        ImGui::PopFont();
    }
    endCard();

    if (changed) persist();
}

}  // namespace hn::ui
