#include <algorithm>

#include "core/Util.h"
#include "ui/App.h"
#include "ui/Theme.h"
#include "ui/Widgets.h"

namespace hn::ui {
namespace {

int countDirs(const fs::path& dir) {
    int n = 0;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(dir, ec))
        if (e.is_directory(ec)) ++n;
    return n;
}

}  // namespace

void App::drawInstallsPage() {
    const Palette& p = palette();
    const ImVec2 top = ImGui::GetCursorScreenPos();
    const float avail = ImGui::GetContentRegionAvail().x;
    pageHeader(t("installs.title").c_str(), t("installs.subtitle").c_str());
    const ImVec2 after = ImGui::GetCursorScreenPos();
    const float wAdd = buttonWidth(t("action.add_folder").c_str(), ico::Add);
    ImGui::SetCursorScreenPos({top.x + avail - wAdd - dp(48), top.y + dp(6)});
    if (iconButton("##rescan", ico::Refresh, t("action.search_again").c_str())) rescanInstalls(true);
    ImGui::SameLine(0, dp(10));
    if (button(t("action.add_folder").c_str(), "##addfolder", Btn::Primary, ico::Add)) addManualFolder();
    ImGui::SetCursorScreenPos(after);
    ImGui::Dummy({0, 0});

    if (installs_.empty()) {
        beginCard("##none", 28, 26);
        ImGui::PushFont(fonts().semibold);
        ImGui::TextUnformatted(t("hero.not_found").c_str());
        ImGui::PopFont();
        mutedText(t("hero.not_found_body").c_str());
        endCard();
    }

    const double now = ImGui::GetTime();
    const float baseAlpha = ImGui::GetStyle().Alpha;
    for (int i = 0; i < static_cast<int>(installs_.size()); ++i) {
        const GameInstall& g = installs_[static_cast<size_t>(i)];
        const bool inUse = i == current_;
        float e = 1.0f;
        if (animationsEnabled()) {
            e = easeOutCubic(std::clamp(static_cast<float>(now - pageShownAt_ - 0.06 * i) / 0.45f, 0.0f, 1.0f));
            if (e < 1.0f) requestRedraw();
        }
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, baseAlpha * e);
        ImGui::PushID(i);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 mn{ImGui::GetCursorScreenPos().x, ImGui::GetCursorScreenPos().y + (1.0f - e) * dp(16)};
        const float h = dp(128);
        const ImVec2 mx{mn.x + avail, mn.y + h};
        const bool hov = ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows) && ImGui::IsMouseHoveringRect(mn, mx);
        const float hv = animate(ImGui::GetID("##h"), hov ? 1.0f : 0.0f);
        const ImVec4 sc = storeColor(g.store);
        softShadow(dl, mn, mx, dp(18), 0.35f + 0.3f * hv, dp(10));
        dl->AddRectFilled(mn, mx, col(mix(p.surface, p.surfaceHover, hv * 0.5f)), dp(18));
        if (inUse) gradientRect(dl, mn, mx, col(p.accent, 0.16f), col(p.accent, 0.0f), dp(18), mn, {mn.x + avail * 0.5f, mn.y});
        dl->AddRect(mn, mx, col(inUse ? withAlpha(p.accent, 0.55f) : mix(p.border, p.textFaint, hv)), dp(18), 0,
                    inUse ? 1.5f : 1.0f);

        // store tile
        const ImVec2 tmn{mn.x + dp(22), mn.y + dp(22)}, tmx{tmn.x + dp(84), tmn.y + dp(84)};
        gradientRect(dl, tmn, tmx, col(sc, 0.30f), col(sc, 0.08f), dp(16), tmn, tmx);
        dl->AddRect(tmn, tmx, col(sc, 0.35f), dp(16));
        drawIcon(dl, g.store == Store::Manual ? ico::Folder : ico::Game, {tmn.x + dp(42), tmn.y + dp(42)}, dp(34), col(sc));

        const float tx = tmx.x + dp(20);
        ImFont* tf = fonts().semibold;
        dl->AddText(tf, tf->FontSize * 1.2f, {tx, mn.y + dp(22)}, col(p.text), storeName(g.store).c_str());
        float cx = tx + tf->CalcTextSizeA(tf->FontSize * 1.2f, FLT_MAX, 0, storeName(g.store).c_str()).x + dp(12);
        if (inUse) drawChip(dl, {cx, mn.y + dp(22)}, t("installs.in_use").c_str(), p.accent, ico::Check);
        ImFont* sm = fonts().small;
        const float textW = mx.x - tx - dp(300);
        dl->AddText(sm, sm->FontSize, {tx, mn.y + dp(52)}, col(p.textMuted),
                    ellipsize(sm, sm->FontSize, pathUtf8(g.dir), textW).c_str());
        std::string details = tr_.f("installs.mods_count", {{"count", std::to_string(countDirs(g.modsDir()))}});
        if (g.store == Store::Steam) {
            const fs::path ws = g.steamLibrary / L"steamapps" / L"workshop" / L"content" / toWide(kSteamAppId);
            details += "   ·   " + tr_.f("installs.workshop_count", {{"count", std::to_string(countDirs(ws))}});
        }
        dl->AddText(sm, sm->FontSize, {tx, mn.y + dp(76)}, col(p.textFaint), details.c_str());

        // actions
        const bool manual = g.store == Store::Manual;
        float bw = dp(38) + dp(8);
        if (!inUse) bw += buttonWidth(t("installs.use").c_str(), ico::Check) + dp(8);
        if (manual) bw += dp(38) + dp(8);
        ImGui::SetCursorScreenPos({mx.x - dp(22) - bw + dp(8), mn.y + (h - dp(38)) * 0.5f});
        if (!inUse) {
            if (button(t("installs.use").c_str(), "##use", Btn::Primary, ico::Check)) selectInstall(i);
            ImGui::SameLine(0, dp(8));
        }
        if (iconButton("##open", ico::Folder, t("action.open_folder").c_str())) openFolder(g.dir);
        if (manual) {
            ImGui::SameLine(0, dp(8));
            if (iconButton("##forget", ico::Delete, t("installs.forget").c_str(), true)) {
                removeManualFolder(pathUtf8(g.dir));
                ImGui::PopID();
                ImGui::PopStyleVar();
                return;  // list changed under us
            }
        }
        ImGui::SetCursorScreenPos({mn.x, mx.y - (1.0f - e) * dp(16) + dp(14)});
        ImGui::Dummy({avail, 0});
        ImGui::PopID();
        ImGui::PopStyleVar();
    }

    // how it works
    sectionTitle(t("installs.how_title").c_str(), ico::Info);
    const float gap = dp(16);
    const int cols = avail > dp(820) ? 3 : 1;
    const float cw = (avail - gap * static_cast<float>(cols - 1)) / static_cast<float>(cols);
    const ImVec2 start = ImGui::GetCursorScreenPos();
    struct Tip {
        const char* glyph;
        const char* title;
        const char* body;
        ImVec4 tone;
    };
    const Tip tips[] = {
        {ico::Game, "installs.how_steam_title", "installs.how_steam", p.steam},
        {ico::Game, "installs.how_epic_title", "installs.how_epic", p.epic},
        {ico::Folder, "installs.how_manual_title", "installs.how_manual", p.manual},
    };
    float maxY = start.y;
    for (int i = 0; i < 3; ++i) {
        const int r = i / cols, c = i % cols;
        const ImVec2 mn{start.x + static_cast<float>(c) * (cw + gap), start.y + static_cast<float>(r) * (dp(176) + gap)};
        const ImVec2 mx{mn.x + cw, mn.y + dp(176)};
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(mn, mx, col(p.surface), dp(16));
        dl->AddRect(mn, mx, col(p.border), dp(16));
        dl->AddCircleFilled({mn.x + dp(34), mn.y + dp(34)}, dp(16), col(tips[i].tone, 0.15f), 24);
        drawIcon(dl, tips[i].glyph, {mn.x + dp(34), mn.y + dp(34)}, dp(15), col(tips[i].tone));
        dl->AddText(fonts().semibold, fonts().semibold->FontSize, {mn.x + dp(60), mn.y + dp(23)}, col(p.text), t(tips[i].title).c_str());
        drawWrapped(dl, fonts().small, fonts().small->FontSize, {mn.x + dp(18), mn.y + dp(62)}, col(p.textMuted), t(tips[i].body),
                    cw - dp(36), 5);
        maxY = std::max(maxY, mx.y);
    }
    ImGui::SetCursorScreenPos({start.x, maxY + dp(8)});
    ImGui::Dummy({avail, 0});
}

}  // namespace hn::ui
