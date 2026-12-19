#include <algorithm>
#include <cstdio>

#include "core/Util.h"
#include "ui/App.h"
#include "ui/Theme.h"
#include "ui/Widgets.h"

namespace hn::ui {

void App::openAddMod() {
    addLink_.clear();
    addName_.clear();
    addRequested_ = true;
    addFocus_ = true;
    requestRedraw();
}

void App::drawAddModDialog() {
    if (addRequested_) {
        ImGui::OpenPopup("##addmod");
        addRequested_ = false;
    }
    const Palette& p = palette();
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, {0.5f, 0.5f});
    ImGui::SetNextWindowSize({dp(500), 0});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {dp(28), dp(26)});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, dp(20));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, p.surface);
    if (ImGui::BeginPopupModal("##addmod", nullptr,
                               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                   ImGuiWindowFlags_AlwaysAutoResize)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 wp = ImGui::GetWindowPos(), ws = ImGui::GetWindowSize();
        gradientRect(dl, wp, {wp.x + ws.x, wp.y + dp(120)}, col(p.accent, 0.16f), col(p.accent, 0.0f), dp(20), wp,
                     {wp.x, wp.y + dp(120)}, ImDrawFlags_RoundCornersTop);
        const ImVec2 ip = ImGui::GetCursorScreenPos();
        gradientRect(dl, ip, {ip.x + dp(48), ip.y + dp(48)}, col(p.accent), col(p.accent2), dp(14), ip,
                     {ip.x + dp(48), ip.y + dp(48)});
        drawIcon(dl, ico::Add, {ip.x + dp(24), ip.y + dp(24)}, dp(20), IM_COL32_WHITE);
        dl->AddText(fonts().title, fonts().title->FontSize * 0.75f, {ip.x + dp(64), ip.y + dp(1)}, col(p.text),
                    t("add.title").c_str());
        dl->AddText(fonts().small, fonts().small->FontSize, {ip.x + dp(64), ip.y + dp(28)}, col(p.textMuted),
                    t("add.subtitle").c_str());
        ImGui::Dummy({0, dp(58)});

        const float w = ImGui::GetContentRegionAvail().x;
        ImGui::PushFont(fonts().smallBold);
        ImGui::TextColored(p.textMuted, "%s", t("add.link").c_str());
        ImGui::PopFont();
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() - dp(4));
        textInput("##link", "https://steamcommunity.com/sharedfiles/filedetails/?id=...", addLink_, w, ico::Link,
                  addFocus_);
        addFocus_ = false;
        const std::string id = parseWorkshopId(addLink_);
        if (!addLink_.empty()) {
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() - dp(4));
            if (!id.empty())
                chip(tr_.f("add.found_id", {{"id", id}}).c_str(), p.success, ico::Check);
            else
                chip(t("add.bad_id").c_str(), p.danger, ico::Error);
        }
        ImGui::PushFont(fonts().smallBold);
        ImGui::TextColored(p.textMuted, "%s", t("add.name").c_str());
        ImGui::PopFont();
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() - dp(4));
        textInput("##name", t("add.name_hint").c_str(), addName_, w, ico::Package);
        ImGui::Dummy({0, dp(4)});

        const float wc = buttonWidth(t("action.cancel").c_str(), nullptr);
        const float wo = buttonWidth(t("action.add").c_str(), ico::Add);
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + w - wc - wo - dp(10));
        if (button(t("action.cancel").c_str(), "##cancel", Btn::Secondary) || ImGui::IsKeyPressed(ImGuiKey_Escape))
            ImGui::CloseCurrentPopup();
        ImGui::SameLine(0, dp(10));
        const bool enter = ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter);
        if ((button(t("action.add").c_str(), "##ok", Btn::Primary, ico::Add, !id.empty()) || (enter && !id.empty()))) {
            addMod(id, trim(addName_));
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
}

void App::openDetails(const std::string& workshopId) {
    detailId_ = workshopId;
    detailRequested_ = true;
    detailOriginal_ = false;
    requestRedraw();
}

void App::drawDetailsDialog() {
    if (detailRequested_) {
        ImGui::OpenPopup("##details");
        detailRequested_ = false;
    }
    const ModStatus* s = nullptr;
    for (const auto& st : statuses_)
        if (st.entry.workshopId == detailId_) s = &st;
    const Palette& p = palette();
    const ImVec2 vp = ImGui::GetMainViewport()->Size;
    const float w = std::min(dp(820), vp.x - dp(80));
    const float h = std::min(dp(640), vp.y - dp(80));
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, {0.5f, 0.5f});
    ImGui::SetNextWindowSize({w, h});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {dp(28), dp(26)});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, dp(20));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, p.surface);
    if (ImGui::BeginPopupModal("##details", nullptr,
                               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                   ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        if (!s) {
            ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
            ImGui::PopStyleColor();
            ImGui::PopStyleVar(3);
            return;
        }
        const WorkshopItem* ws = wsItem(s->entry.workshopId);
        const bool ok = ws && ws->found;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 wp = ImGui::GetWindowPos(), wsz = ImGui::GetWindowSize();
        gradientRect(dl, wp, {wp.x + wsz.x, wp.y + dp(200)}, col(p.accent, 0.18f), col(p.accent, 0.0f), dp(20), wp,
                     {wp.x, wp.y + dp(200)}, ImDrawFlags_RoundCornersTop);

        // header: picture + title, author, chips
        const ImVec2 top = ImGui::GetCursorScreenPos();
        const float img = dp(176);
        const ImVec2 imn = top, imx{top.x + img, top.y + img};
        softShadow(dl, imn, imx, dp(16), 0.5f, dp(10));
        drawModImage(dl, *s, imn, imx, dp(16));
        dl->AddRect(imn, imx, IM_COL32(255, 255, 255, 24), dp(16));

        const float tx = imx.x + dp(24);
        const float tw = wp.x + wsz.x - dp(28) - tx - dp(40);
        ImFont* tf = fonts().title;
        float ty = top.y + dp(2);
        const std::string title = modTitle(*s);
        ty += drawWrapped(dl, tf, tf->FontSize, {tx, ty}, col(p.text), title, tw, 2) + dp(6);
        ImFont* sm = fonts().small;
        const std::string author = ok && !ws->creatorName.empty() ? ws->creatorName : s->info ? s->info->author : std::string();
        if (!author.empty()) {
            drawIcon(dl, ico::Person, {tx + dp(7), ty + sm->FontSize * 0.5f}, dp(13), col(p.textMuted));
            dl->AddText(sm, sm->FontSize, {tx + dp(20), ty}, col(p.textMuted), tr_.f("mods.by", {{"author", author}}).c_str());
            ty += sm->FontSize + dp(10);
        }
        // stats
        struct Stat {
            const char* glyph;
            std::string label, value;
        };
        std::vector<Stat> stats;
        if (ok) {
            stats.push_back({ico::People, t("ws.subscribers"), formatCount(ws->subscriptions)});
            stats.push_back({ico::Star, t("ws.favorites"), formatCount(ws->favorited)});
            stats.push_back({ico::Eye, t("ws.views"), formatCount(ws->views)});
            if (ws->fileSize > 0) {
                char buf[32];
                snprintf(buf, sizeof(buf), "%.1f MB", static_cast<double>(ws->fileSize) / (1024.0 * 1024.0));
                stats.push_back({ico::Package, t("ws.size"), buf});
            }
            stats.push_back({ico::Calendar, t("ws.created"), formatDate(ws->timeCreated)});
            stats.push_back({ico::Clock, t("ws.updated"), formatDate(ws->timeUpdated)});
        }
        if (s->info && !s->info->version.empty()) stats.push_back({ico::Info, t("ws.version"), "v" + s->info->version});
        const int perRow = 3;
        const float cellW = tw / perRow, cellH = dp(44);
        for (size_t i = 0; i < stats.size(); ++i) {
            const float cx = tx + cellW * static_cast<float>(i % perRow);
            const float cy = ty + cellH * static_cast<float>(i / perRow);
            drawIcon(dl, stats[i].glyph, {cx + dp(10), cy + dp(14)}, dp(15), col(p.accent));
            dl->AddText(fonts().semibold, fonts().semibold->FontSize, {cx + dp(26), cy + dp(2)}, col(p.text),
                        ellipsize(fonts().semibold, fonts().semibold->FontSize, stats[i].value, cellW - dp(30)).c_str());
            dl->AddText(sm, sm->FontSize * 0.92f, {cx + dp(26), cy + dp(22)}, col(p.textFaint),
                        ellipsize(sm, sm->FontSize * 0.92f, stats[i].label, cellW - dp(30)).c_str());
        }
        if (!ok) {
            const std::string msg = ws ? t("ws.unavailable") : wsTask_ ? t("ws.loading") : t("ws.no_data");
            drawIcon(dl, ws ? ico::Warning : ico::Info, {tx + dp(8), ty + dp(10)}, dp(14), col(ws ? p.warning : p.textMuted));
            dl->AddText(sm, sm->FontSize, {tx + dp(22), ty + dp(2)}, col(ws ? p.warning : p.textMuted), msg.c_str());
        }

        // close button (top right)
        ImGui::SetCursorScreenPos({wp.x + wsz.x - dp(28) - dp(34), top.y - dp(4)});
        if (iconButton("##close", ico::Close, t("action.close").c_str(), false, dp(34)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
            ImGui::CloseCurrentPopup();

        // tags
        float y = std::max(imx.y, ty + cellH * static_cast<float>((stats.size() + perRow - 1) / perRow)) + dp(18);
        if (ok && !ws->tags.empty()) {
            float x = top.x;
            for (const auto& tag : ws->tags) {
                const float cw = chipWidth(tag.c_str(), ico::Tag);
                if (x + cw > wp.x + wsz.x - dp(28)) break;
                drawChip(dl, {x, y}, tag.c_str(), p.accent, ico::Tag);
                x += cw + dp(8);
            }
            y += dp(34);
        }

        // description (scrolls)
        bool translated = false;
        modDescription(*s, &translated);
        const std::string desc = modDescription(*s, nullptr, detailOriginal_);
        ImGui::SetCursorScreenPos({top.x, y});
        ImGui::PushFont(fonts().smallBold);
        ImGui::TextColored(p.textMuted, "%s", t("ws.description").c_str());
        ImGui::PopFont();
        if (translated || detailOriginal_) {
            // "machine translated · show original" on the right of the title
            const std::string note = detailOriginal_ ? t("ws.original") : t("ws.translated");
            const std::string link = detailOriginal_ ? t("ws.show_translation") : t("ws.show_original");
            ImGui::SameLine(0, dp(12));
            ImGui::PushFont(fonts().small);
            ImGui::TextColored(p.textFaint, "%s  ·", note.c_str());
            ImGui::SameLine(0, dp(6));
            ImGui::TextColored(p.accent, "%s", link.c_str());
            if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            if (ImGui::IsItemClicked()) detailOriginal_ = !detailOriginal_;
            ImGui::PopFont();
        }
        const float footer = dp(58);
        const float descH = wp.y + wsz.y - dp(26) - footer - ImGui::GetCursorScreenPos().y;
        ImGui::PushStyleColor(ImGuiCol_ChildBg, p.bg);
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, dp(14));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {dp(18), dp(14)});
        if (ImGui::BeginChild("##desc", {wsz.x - dp(56), std::max(descH, dp(60))}, ImGuiChildFlags_AlwaysUseWindowPadding)) {
            ImGui::PushStyleColor(ImGuiCol_Text, p.text);
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextUnformatted(desc.c_str());
            ImGui::PopTextWrapPos();
            ImGui::PopStyleColor();
        }
        ImGui::EndChild();
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor();

        // footer buttons
        ImGui::SetCursorScreenPos({top.x, wp.y + wsz.y - dp(26) - dp(40)});
        ImGui::PushFont(fonts().small);
        ImGui::TextColored(p.textFaint, "Workshop ID %s", s->entry.workshopId.c_str());
        ImGui::PopFont();
        const float bw1 = buttonWidth(t("menu.open_browser").c_str(), ico::Globe);
        const float bw2 = buttonWidth(t("menu.open_steam").c_str(), ico::Game);
        ImGui::SetCursorScreenPos({wp.x + wsz.x - dp(28) - bw1 - bw2 - dp(10), wp.y + wsz.y - dp(26) - dp(40)});
        if (button(t("menu.open_browser").c_str(), "##web", Btn::Secondary, ico::Globe))
            openWorkshopPage(s->entry.workshopId, false);
        ImGui::SameLine(0, dp(10));
        if (button(t("menu.open_steam").c_str(), "##steam", Btn::Primary, ico::Game))
            openWorkshopPage(s->entry.workshopId, true);
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
}

}  // namespace hn::ui
