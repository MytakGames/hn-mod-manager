#include <cctype>
#include <algorithm>
#include <cmath>

#include "core/Util.h"
#include "ui/App.h"
#include "ui/Theme.h"
#include "ui/Widgets.h"

namespace hn::ui {
namespace {

// Menu row with an icon; returns true when clicked.
bool menuItem(const char* id, const char* glyph, const std::string& label, bool danger = false, bool enabled = true) {
    const Palette& p = palette();
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const float w = std::max(ImGui::GetContentRegionAvail().x, dp(250));
    ImGui::BeginDisabled(!enabled);
    const bool clicked = ImGui::InvisibleButton(id, {w, dp(36)});
    ImGui::EndDisabled();
    const bool hov = ImGui::IsItemHovered() && enabled;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (hov) dl->AddRectFilled(pos, {pos.x + w, pos.y + dp(36)}, col(danger ? withAlpha(p.danger, 0.15f) : p.surfaceActive), dp(8));
    const ImVec4 fg = !enabled ? p.textFaint : danger ? p.danger : (hov ? p.text : mix(p.textMuted, p.text, 0.6f));
    drawIcon(dl, glyph, {pos.x + dp(18), pos.y + dp(18)}, dp(14), col(danger ? p.danger : (hov ? p.accent : p.textMuted)));
    ImFont* f = fonts().regular;
    dl->AddText(f, f->FontSize, {pos.x + dp(38), pos.y + (dp(36) - f->FontSize) * 0.5f - dp(1)}, col(fg), label.c_str());
    if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    return clicked && enabled;
}

void menuSeparator() {
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    ImGui::GetWindowDrawList()->AddLine({pos.x + dp(8), pos.y + dp(4)}, {pos.x + w - dp(8), pos.y + dp(4)},
                                        col(palette().border));
    ImGui::Dummy({w, dp(8)});
}

bool beginMenu(const char* id) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {dp(6), dp(6)});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0, dp(2)});
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, dp(12));
    const bool open = ImGui::BeginPopup(id);
    if (!open) ImGui::PopStyleVar(3);
    return open;
}

void endMenu() {
    ImGui::EndPopup();
    ImGui::PopStyleVar(3);
}

// Avatar for a mod without Icon128.png: gradient square with initials.
void initialsAvatar(ImDrawList* dl, ImVec2 mn, ImVec2 mx, const std::string& name, float rounding) {
    unsigned h = 2166136261u;
    for (unsigned char ch : name) h = (h ^ ch) * 16777619u;
    const AccentPreset& a = accentPreset(static_cast<int>(h % static_cast<unsigned>(accentCount())));
    gradientRect(dl, mn, mx, col(a.a), col(a.b), rounding, mn, mx);
    std::string ini;
    bool next = true;
    for (char ch : name) {
        if (ch == '_' || ch == ' ' || ch == '-') {
            next = true;
            continue;
        }
        const bool upper = ch >= 'A' && ch <= 'Z';
        if ((next || upper) && ini.size() < 2 && std::isalnum(static_cast<unsigned char>(ch)))
            ini += static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        next = false;
    }
    if (ini.empty()) ini = "?";
    ImFont* f = fonts().title;
    const float size = (mx.y - mn.y) * 0.42f;
    const ImVec2 ts = f->CalcTextSizeA(size, FLT_MAX, 0.0f, ini.c_str());
    dl->AddText(f, size, {(mn.x + mx.x - ts.x) * 0.5f, (mn.y + mx.y - ts.y) * 0.5f}, IM_COL32(255, 255, 255, 235),
                ini.c_str());
}

}  // namespace

// Draws an image filling the rectangle without stretching it (center crop, like "object-fit: cover").
void drawCover(ImDrawList* dl, ImTextureID tex, ImVec2 imageSize, ImVec2 mn, ImVec2 mx, float rounding,
               ImDrawFlags flags) {
    ImVec2 uv0{0, 0}, uv1{1, 1};
    const float w = mx.x - mn.x, h = mx.y - mn.y;
    if (imageSize.x > 0 && imageSize.y > 0 && w > 0 && h > 0) {
        const float boxAspect = w / h, imgAspect = imageSize.x / imageSize.y;
        if (imgAspect > boxAspect) {
            const float keep = boxAspect / imgAspect;
            uv0.x = (1.0f - keep) * 0.5f;
            uv1.x = 1.0f - uv0.x;
        } else {
            const float keep = imgAspect / boxAspect;
            uv0.y = (1.0f - keep) * 0.5f;
            uv1.y = 1.0f - uv0.y;
        }
    }
    dl->AddImageRounded(tex, mn, mx, uv0, uv1, IM_COL32_WHITE, rounding, flags);
}

namespace {

bool matches(const ModStatus& s, const std::string& title, const std::string& query) {
    if (query.empty()) return true;
    const std::string q = lower(trim(query));
    return lower(title).find(q) != std::string::npos || lower(s.displayName()).find(q) != std::string::npos || lower(s.entry.name).find(q) != std::string::npos ||
           s.entry.workshopId.find(q) != std::string::npos;
}

}  // namespace

void App::drawModsPage() {
    const Palette& p = palette();
    // header with actions on the right
    const ImVec2 top = ImGui::GetCursorScreenPos();
    const float avail = ImGui::GetContentRegionAvail().x;
    pageHeader(t("mods.title").c_str(), t("mods.subtitle").c_str());
    const ImVec2 after = ImGui::GetCursorScreenPos();
    const float wAdd = buttonWidth(t("action.add_mod").c_str(), ico::Add);
    ImGui::SetCursorScreenPos({top.x + avail - wAdd - dp(48), top.y + dp(6)});
    if (iconButton("##refresh", ico::Refresh, t("action.refresh").c_str())) {
        rescanInstalls(true);
        fetchWorkshopData(true);
        pageShownAt_ = ImGui::GetTime();
    }
    ImGui::SameLine(0, dp(10));
    if (button(t("action.add_mod").c_str(), "##add", Btn::Primary, ico::Add)) openAddMod();
    ImGui::SetCursorScreenPos(after);
    ImGui::Dummy({0, 0});

    drawHero();
    ImGui::Dummy({0, dp(8)});
    drawToolbar();
    ImGui::Dummy({0, dp(4)});

    std::vector<const ModStatus*> shown;
    for (const auto& s : statuses_) {
        const bool inst = s.state == ModState::Installed || s.state == ModState::Update;
        const bool miss = s.state == ModState::Missing || s.state == ModState::Update;
        if (filter_ == 1 && !inst) continue;
        if (filter_ == 2 && !miss) continue;
        if (!matches(s, modTitle(s), search_)) continue;
        shown.push_back(&s);
    }

    if (shown.empty()) {
        beginCard("##empty", 28, 28);
        const ImVec2 c = ImGui::GetCursorScreenPos();
        const float w = ImGui::GetContentRegionAvail().x;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddCircleFilled({c.x + w * 0.5f, c.y + dp(30)}, dp(30), col(p.accent, 0.12f), 40);
        drawIcon(dl, statuses_.empty() ? ico::Package : ico::Search, {c.x + w * 0.5f, c.y + dp(30)}, dp(24), col(p.accent));
        ImGui::Dummy({w, dp(70)});
        const std::string& title = t(statuses_.empty() ? "mods.empty_title" : "mods.empty_filter");
        const std::string& body = t(statuses_.empty() ? "mods.empty_body" : "mods.empty_filter_body");
        ImGui::PushFont(fonts().semibold);
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (w - ImGui::CalcTextSize(title.c_str()).x) * 0.5f);
        ImGui::TextUnformatted(title.c_str());
        ImGui::PopFont();
        ImGui::PushFont(fonts().small);
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, (w - ImGui::CalcTextSize(body.c_str()).x) * 0.5f));
        mutedText(body.c_str());
        ImGui::PopFont();
        endCard();
    } else {
        const float gap = dp(16);
        const int cols = avail > dp(900) ? 2 : 1;
        const float cw = (avail - gap * static_cast<float>(cols - 1)) / static_cast<float>(cols);
        const float ch = settings_.compactCards ? dp(84) : dp(168);
        const ImVec2 start = ImGui::GetCursorScreenPos();
        const double now = ImGui::GetTime();
        const float baseAlpha = ImGui::GetStyle().Alpha;
        for (int i = 0; i < static_cast<int>(shown.size()); ++i) {
            const int r = i / cols, c = i % cols;
            float appear = 1.0f;
            if (animationsEnabled()) {
                appear = std::clamp(static_cast<float>(now - pageShownAt_ - 0.05 * i) / 0.45f, 0.0f, 1.0f);
                if (appear < 1.0f) requestRedraw();
            }
            const float e = easeOutCubic(appear);
            ImGui::SetCursorScreenPos({start.x + static_cast<float>(c) * (cw + gap),
                                       start.y + static_cast<float>(r) * (ch + gap) + (1.0f - e) * dp(18)});
            ImGui::PushStyleVar(ImGuiStyleVar_Alpha, baseAlpha * e);
            drawModCard(*shown[static_cast<size_t>(i)], i, cw, ch);
            ImGui::PopStyleVar();
        }
        const int rows = (static_cast<int>(shown.size()) + cols - 1) / cols;
        ImGui::SetCursorScreenPos({start.x, start.y + static_cast<float>(rows) * (ch + gap)});
        ImGui::Dummy({avail, 0});
    }
    drawOtherMods();
}

void App::drawHero() {
    const Palette& p = palette();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 mn = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    const float h = dp(228);
    const ImVec2 mx{mn.x + w, mn.y + h};
    const float r = dp(22);
    const GameInstall* g = game();

    softShadow(dl, mn, mx, r, 0.7f, dp(18));
    dl->AddRectFilled(mn, mx, col(p.surface), r);
    gradientRect(dl, mn, mx, col(p.accent, 0.55f), col(p.accent2, 0.10f), r, mn, {mx.x, mx.y});
    gradientRect(dl, mn, mx, col(p.bg, 0.0f), col(p.bg, 0.55f), r, {mn.x, mn.y}, {mn.x, mx.y});
    // decoration: dotted grid and rings around the progress ring
    dl->PushClipRect(mn, mx, true);
    const ImVec2 ring{mx.x - dp(130), mn.y + h * 0.5f};
    for (int i = 1; i <= 4; ++i)
        dl->AddCircle(ring, dp(78) + dp(34) * static_cast<float>(i), IM_COL32(255, 255, 255, 14 - i * 2), 96, dp(1.2f));
    for (float y = mn.y + dp(18); y < mx.y; y += dp(18))
        for (float x = mx.x - dp(420); x < mx.x - dp(260); x += dp(18))
            dl->AddCircleFilled({x, y}, dp(1.2f), IM_COL32(255, 255, 255, 18), 6);
    dl->PopClipRect();
    dl->AddRect(mn, mx, IM_COL32(255, 255, 255, 22), r);

    const float padX = dp(34);
    ImFont* cap = fonts().smallBold;
    float y = mn.y + dp(28);
    dl->AddText(cap, cap->FontSize, {mn.x + padX, y}, IM_COL32(255, 255, 255, 170), t("hero.label").c_str());
    y += dp(22);
    ImFont* hero = fonts().hero;
    const char* title = g ? "Hello Neighbor" : t("hero.not_found").c_str();
    dl->AddText(hero, hero->FontSize, {mn.x + padX - dp(2), y}, col(p.text), title);
    y += hero->FontSize + dp(8);

    if (g) {
        float x = mn.x + padX;
        drawChip(dl, {x, y}, storeName(g->store).c_str(), storeColor(g->store),
                 g->store == Store::Manual ? ico::Folder : ico::Game);
        x += chipWidth(storeName(g->store).c_str(), ico::Game) + dp(8);
        if (gameRunning_) {
            drawChip(dl, {x, y}, t("hero.running").c_str(), p.success, ico::Play);
            x += chipWidth(t("hero.running").c_str(), ico::Play) + dp(8);
        }
        ImFont* sm = fonts().small;
        const std::string path = ellipsize(sm, sm->FontSize, pathUtf8(g->dir), mx.x - dp(300) - x);
        dl->AddText(sm, sm->FontSize, {x + dp(4), y + dp(4)}, col(p.textMuted), path.c_str());
    } else {
        ImFont* sm = fonts().regular;
        drawWrapped(dl, sm, sm->FontSize, {mn.x + padX, y}, col(p.textMuted), t("hero.not_found_body"),
                    w - padX - dp(320), 2);
    }

    // buttons
    ImGui::SetCursorScreenPos({mn.x + padX, mx.y - dp(30) - dp(48)});
    if (g) {
        const char* play = gameRunning_ ? t("hero.running").c_str() : t("action.play").c_str();
        if (button(play, "##heroplay", Btn::Primary, ico::Play, !gameRunning_, std::max(dp(170), buttonWidth(play, ico::Play)),
                   dp(48)))
            launch();
        ImGui::SameLine(0, dp(10));
        if (button(t("action.open_folder").c_str(), "##herofolder", Btn::Secondary, ico::Folder, true, 0, dp(48)))
            openFolder(g->dir);
        if (installs_.size() > 1) {
            ImGui::SameLine(0, dp(10));
            std::vector<std::string> names;
            for (const auto& i : installs_) names.push_back(storeName(i.store));
            int sel = current_;
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + dp(5));
            if (combo("##herostore", names, &sel, dp(170))) selectInstall(sel);
        }
    } else {
        if (button(t("action.search_again").c_str(), "##again", Btn::Primary, ico::Refresh, true, 0, dp(48)))
            rescanInstalls(true);
        ImGui::SameLine(0, dp(10));
        if (button(t("action.choose_folder").c_str(), "##choose", Btn::Secondary, ico::Folder, true, 0, dp(48)))
            addManualFolder();
    }

    // progress ring
    const int total = static_cast<int>(statuses_.size());
    const int done = installedCount();
    const float frac = total > 0 && g ? static_cast<float>(done) / static_cast<float>(total) : 0.0f;
    const float shown = animate(ImGui::GetID("##ring"), frac, 5.0f);
    dl->AddCircleFilled(ring, dp(66), col(p.bg, 0.35f), 64);
    progressRing(dl, ring, dp(62), dp(10), shown, col(p.text, 0.10f), col(p.accent), col(p.accent2));
    const std::string big = g ? std::to_string(done) + "/" + std::to_string(total) : "–";
    ImFont* tf = fonts().title;
    const ImVec2 bs = tf->CalcTextSizeA(tf->FontSize, FLT_MAX, 0.0f, big.c_str());
    dl->AddText(tf, tf->FontSize, {ring.x - bs.x * 0.5f, ring.y - bs.y * 0.5f - dp(9)}, col(p.text), big.c_str());
    ImFont* sm = fonts().small;
    const std::string& sub = t("hero.installed");
    const ImVec2 ss = sm->CalcTextSizeA(sm->FontSize, FLT_MAX, 0.0f, sub.c_str());
    dl->AddText(sm, sm->FontSize, {ring.x - ss.x * 0.5f, ring.y + dp(13)}, col(p.textMuted), sub.c_str());

    ImGui::SetCursorScreenPos({mn.x, mx.y + dp(18)});
    ImGui::Dummy({w, 0});
}

void App::drawToolbar() {
    int inst = 0, miss = 0;
    for (const auto& s : statuses_) {
        if (s.state == ModState::Installed || s.state == ModState::Update) ++inst;
        if (s.state == ModState::Missing || s.state == ModState::Update) ++miss;
    }
    const std::vector<std::string> items = {
        t("filter.all") + "  " + std::to_string(statuses_.size()),
        t("filter.installed") + "  " + std::to_string(inst),
        t("filter.missing") + "  " + std::to_string(miss),
    };
    const float avail = ImGui::GetContentRegionAvail().x;
    const ImVec2 start = ImGui::GetCursorScreenPos();
    if (segmented("##filter", items, &filter_)) pageShownAt_ = ImGui::GetTime();
    const float segRight = ImGui::GetItemRectMax().x;
    const float searchW = std::min(dp(300), avail * 0.4f);
    if (segRight + dp(16) + searchW <= start.x + avail) {
        ImGui::SetCursorScreenPos({start.x + avail - searchW, start.y - dp(1)});
    }
    textInput("##search", t("mods.search_hint").c_str(), search_, searchW, ico::Search);
    ImGui::Dummy({0, dp(2)});
}

void App::drawModImage(ImDrawList* dl, const ModStatus& s, ImVec2 mn, ImVec2 mx, float rounding) {
    ImVec2 size{0, 0};
    ImTextureID tex = 0;
    if (const WorkshopItem* w = wsItem(s.entry.workshopId); w && !w->previewFile.empty()) {
        bool blank = false;
        tex = textures_->get(w->previewFile, &size, &blank);
        if (blank) tex = 0;  // an empty one-colour picture: the mod's own icon looks better
    }
    if (!tex && s.info && !s.info->icon.empty()) tex = textures_->get(s.info->icon, &size);
    if (tex)
        drawCover(dl, tex, size, mn, mx, rounding, ImDrawFlags_RoundCornersAll);
    else
        initialsAvatar(dl, mn, mx, modTitle(s), rounding);
}

void App::drawModCard(const ModStatus& s, int index, float width, float height) {
    const Palette& p = palette();
    ImGui::PushID(s.entry.workshopId.c_str());
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 base = ImGui::GetCursorScreenPos();
    const bool hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows) &&
                         ImGui::IsMouseHoveringRect(base, {base.x + width, base.y + height});
    const float hv = animate(ImGui::GetID("##hover"), hovered ? 1.0f : 0.0f, 12.0f);
    const ImVec2 mn{base.x, base.y - hv * dp(3)}, mx{base.x + width, base.y + height - hv * dp(3)};
    const float r = dp(18);
    const bool compact = settings_.compactCards;

    ImVec4 tone = p.textMuted;
    std::string status;
    const char* statusGlyph = ico::Info;
    const GameInstall* g = game();
    switch (s.state) {
        case ModState::Installed:
            tone = p.success;
            statusGlyph = ico::Check;
            status = t(s.how == InstallHow::Workshop    ? "state.installed_workshop"
                       : s.how == InstallHow::PaksFolder ? "state.installed_paks"
                                                         : "state.installed_mods");
            break;
        case ModState::Update:
            tone = p.accent;
            statusGlyph = ico::Sync;
            status = t("state.update");
            break;
        case ModState::Missing:
            tone = p.warning;
            statusGlyph = ico::Warning;
            status = t(g && g->store == Store::Steam ? "state.not_subscribed" : "state.missing");
            break;
        case ModState::NoGame:
            tone = p.textMuted;
            status = t("state.no_game");
            break;
    }

    softShadow(dl, mn, mx, r, 0.35f + 0.35f * hv, dp(10) + dp(6) * hv);
    dl->AddRectFilled(mn, mx, col(mix(p.surface, p.surfaceHover, hv * 0.6f)), r);
    gradientRect(dl, mn, mx, col(tone, 0.10f), col(tone, 0.0f), r, mn, {mn.x + width * 0.55f, mn.y + height * 0.4f});
    dl->AddRect(mn, mx, col(mix(p.border, withAlpha(p.accent, 0.6f), hv)), r, 0, 1.0f + hv * 0.5f);

    // icon
    const float pad = compact ? dp(14) : dp(18);
    const float iconSize = height - pad * 2;
    const ImVec2 imn{mn.x + pad, mn.y + pad}, imx{imn.x + iconSize, imn.y + iconSize};
    softShadow(dl, imn, imx, dp(14), 0.4f, dp(6));
    drawModImage(dl, s, imn, imx, dp(14));
    dl->AddRect(imn, imx, IM_COL32(255, 255, 255, 20), dp(14));
    const WorkshopItem* ws = wsItem(s.entry.workshopId);
    const bool wsOk = ws && ws->found;
    const std::string title = modTitle(s);

    // texts
    const float tx = imx.x + dp(18);
    const float textW = mx.x - tx - pad;
    ImFont* nameFont = fonts().semibold;
    const float nameSize = nameFont->FontSize * 1.12f;
    float ty = mn.y + pad - dp(2);
    const std::string shownTitle =
        ellipsize(nameFont, nameSize, title, textW - (compact ? chipWidth(status.c_str(), statusGlyph) + dp(12) : 0));
    const ImVec2 titleSize = nameFont->CalcTextSizeA(nameSize, FLT_MAX, 0.0f, shownTitle.c_str());
    const ImVec2 titleMin{tx, ty};
    ty += nameSize + dp(4);
    // author, version and Workshop numbers
    ImFont* sm = fonts().small;
    float mxx = tx;
    auto metaItem = [&](const char* glyph, const std::string& text, ImVec4 c) {
        if (text.empty() || mxx > tx + textW - dp(40)) return;
        if (glyph) {
            drawIcon(dl, glyph, {mxx + dp(7), ty + sm->FontSize * 0.5f}, dp(12), col(c));
            mxx += dp(18);
        }
        const std::string shown = ellipsize(sm, sm->FontSize, text, tx + textW - mxx);
        dl->AddText(sm, sm->FontSize, {mxx, ty}, col(c), shown.c_str());
        mxx += sm->CalcTextSizeA(sm->FontSize, FLT_MAX, 0.0f, shown.c_str()).x + dp(16);
    };
    const std::string author = wsOk && !ws->creatorName.empty() ? ws->creatorName : s.info ? s.info->author : std::string();
    if (!author.empty()) metaItem(ico::Person, author, p.textMuted);
    if (s.info && !s.info->version.empty()) metaItem(nullptr, "v" + s.info->version, p.textMuted);
    if (wsOk) {
        metaItem(ico::People, formatCount(ws->subscriptions), p.textMuted);
        if (ws->favorited > 0) metaItem(ico::Star, formatCount(ws->favorited), p.textMuted);
        if (!compact && ws->timeUpdated > 0) metaItem(ico::Clock, formatDate(ws->timeUpdated), p.textMuted);
    } else if (ws && !ws->found) {
        metaItem(ico::Warning, t("ws.unavailable"), p.warning);
    } else if (!ws) {
        metaItem(nullptr, "ID " + s.entry.workshopId, p.textMuted);
    }
    ty += sm->FontSize + dp(8);
    if (!compact) {
        std::string desc = modDescription(s);
        std::string flat;  // one paragraph: newlines and runs of spaces become one space
        for (char ch : desc) {
            if (ch == '\n' || ch == '\t' || ch == '\r') ch = ' ';
            if (ch == ' ' && (flat.empty() || flat.back() == ' ')) continue;
            flat += ch;
        }
        desc = flat;
        drawWrapped(dl, sm, sm->FontSize, {tx, ty}, col(p.textFaint), desc, textW, 2);
    }
    // the picture and the title open the details
    bool openIt = false;
    ImGui::SetCursorScreenPos(imn);
    openIt |= ImGui::InvisibleButton("##img", {iconSize, iconSize});
    const bool imgHover = ImGui::IsItemHovered();
    ImGui::SetCursorScreenPos(titleMin);
    openIt |= ImGui::InvisibleButton("##title", {std::max(titleSize.x, 1.0f), std::max(titleSize.y, 1.0f)});
    const bool titleHover = ImGui::IsItemHovered();
    if (imgHover || titleHover) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        tooltip(t("action.details").c_str());
    }
    if (imgHover) dl->AddRect(imn, imx, col(p.accent, 0.9f), dp(14), 0, dp(2));
    dl->AddText(nameFont, nameSize, titleMin, col(titleHover ? mix(p.text, p.accent, 0.35f) : p.text), shownTitle.c_str());
    if (titleHover)
        dl->AddLine({titleMin.x, titleMin.y + titleSize.y}, {titleMin.x + titleSize.x, titleMin.y + titleSize.y},
                    col(p.accent, 0.7f), 1.0f);
    if (openIt) openDetails(s.entry.workshopId);

    // status chip + actions
    const float rowY = compact ? mn.y + (height - dp(38)) * 0.5f + dp(10) : mx.y - pad - dp(38);
    if (compact)
        drawChip(dl, {mx.x - pad - chipWidth(status.c_str(), statusGlyph), mn.y + pad - dp(2)}, status.c_str(), tone, statusGlyph);
    else
        drawChip(dl, {tx, rowY + dp(7)}, status.c_str(), tone, statusGlyph);

    const bool busy = jobActive_ && jobModId_ == s.entry.workshopId;
    if (busy) {
        const std::string& wait = t("mods.busy");
        const ImVec2 ws = ImGui::CalcTextSize(wait.c_str());
        const float bx = mx.x - pad - ws.x;
        spinner(dl, {bx - dp(18), rowY + dp(19)}, dp(8), col(p.accent));
        dl->AddText({bx, rowY + dp(19) - ws.y * 0.5f}, col(p.textMuted), wait.c_str());
    } else {
        struct Action {
            std::string label;
            const char* glyph;
            Btn kind;
            int what;  // 0 subscribe, 1 install ws, 2 install menu, 3 workshop page, 4 open folder, 5 remove, 6 update
        };
        std::vector<Action> actions;
        if (!g) {
            actions.push_back({t("action.workshop"), ico::Open, Btn::Secondary, 3});
        } else if (s.state == ModState::Missing) {
            if (g->store == Store::Steam)
                actions.push_back({t("action.subscribe"), ico::Download, Btn::Primary, 0});
            else if (s.workshopCopy)
                actions.push_back({t("action.install"), ico::Download, Btn::Primary, 1});
            else
                actions.push_back({t("action.install_more"), ico::Download, Btn::Primary, 2});
        } else if (s.state == ModState::Update) {
            actions.push_back({t("action.update"), ico::Sync, Btn::Primary, 6});
        } else if (s.how == InstallHow::Workshop) {
            actions.push_back({t("action.workshop"), ico::Open, Btn::Ghost, 3});
        } else {
            actions.push_back({"", ico::Folder, Btn::Secondary, 4});
            actions.push_back({t("action.remove"), ico::Delete, Btn::Danger, 5});
        }
        float total = dp(38);  // the "more" button
        for (const auto& a : actions) total += (a.label.empty() ? dp(38) : buttonWidth(a.label.c_str(), a.glyph)) + dp(8);
        ImGui::SetCursorScreenPos({mx.x - pad - total, rowY});
        for (size_t i = 0; i < actions.size(); ++i) {
            const Action& a = actions[i];
            ImGui::PushID(static_cast<int>(i));
            bool clicked;
            if (a.label.empty())
                clicked = iconButton("##act", a.glyph, t("action.open_folder").c_str());
            else
                clicked = button(a.label.c_str(), "##act", a.kind, a.glyph);
            if (a.what == 1 && ImGui::IsItemHovered()) tooltip(t("install.from_workshop_tip").c_str());
            ImGui::PopID();
            ImGui::SameLine(0, dp(8));
            if (!clicked) continue;
            switch (a.what) {
                case 0: openWorkshopPage(s.entry.workshopId, true); pushToast(t("toast.subscribe_hint"), ToastKind::Info, 6.0f); break;
                case 1:
                case 6: installFromWorkshop(s); break;
                case 2: ImGui::OpenPopup("##install"); break;
                case 3: openWorkshopPage(s.entry.workshopId, true); break;
                case 4: openFolder(fs::is_directory(s.installedPath) ? s.installedPath : s.installedPath.parent_path()); break;
                case 5: removeInstalled(s.installedPath, title, s.entry.workshopId); break;
                default: break;
            }
        }
        if (iconButton("##more", ico::More, t("action.more").c_str())) ImGui::OpenPopup("##more");
    }
    drawInstallMenu(s);
    drawModMenu(s);
    (void)index;
    ImGui::SetCursorScreenPos({base.x, base.y + height});
    ImGui::PopID();
}

void App::drawInstallMenu(const ModStatus& s) {
    if (!beginMenu("##install")) return;
    if (menuItem("##f", ico::Folder, t("menu.install_folder"))) installFromFolderPick(s);
    if (menuItem("##z", ico::Package, t("menu.install_zip"))) installFromZipPick(s);
    if (menuItem("##p", ico::Upload, t("menu.install_pak"))) installFromPakPick(s);
    menuSeparator();
    if (menuItem("##w", ico::Open, t("menu.open_steam"))) openWorkshopPage(s.entry.workshopId, true);
    endMenu();
}

void App::drawModMenu(const ModStatus& s) {
    if (!beginMenu("##more")) return;
    const GameInstall* g = game();
    if (menuItem("##dt", ico::Info, t("action.details"))) openDetails(s.entry.workshopId);
    if (menuItem("##ws", ico::Game, t("menu.open_steam"))) openWorkshopPage(s.entry.workshopId, true);
    if (menuItem("##wb", ico::Globe, t("menu.open_browser"))) openWorkshopPage(s.entry.workshopId, false);
    if (menuItem("##id", ico::Copy, t("menu.copy_id"))) {
        copyToClipboard(s.entry.workshopId);
        pushToast(tr_.f("toast.copied", {{"id", s.entry.workshopId}}), ToastKind::Info);
    }
    if (!s.installedPath.empty() && menuItem("##of", ico::Folder, t("menu.open_folder")))
        openFolder(fs::is_directory(s.installedPath) ? s.installedPath : s.installedPath.parent_path());
    if (g && g->store != Store::Steam) {
        menuSeparator();
        if (s.workshopCopy && menuItem("##rw", ico::Sync, t("menu.reinstall_workshop"))) installFromWorkshop(s);
        if (menuItem("##rf", ico::Folder, t("menu.install_folder"))) installFromFolderPick(s);
        if (menuItem("##rz", ico::Package, t("menu.install_zip"))) installFromZipPick(s);
        if (menuItem("##rp", ico::Upload, t("menu.install_pak"))) installFromPakPick(s);
    }
    if (g && g->store == Store::Steam && s.how == InstallHow::Workshop) {
        menuSeparator();
        if (menuItem("##un", ico::Close, t("menu.unsubscribe"))) {
            openWorkshopPage(s.entry.workshopId, true);
            pushToast(t("toast.unsubscribe_hint"), ToastKind::Info, 6.0f);
        }
    }
    menuSeparator();
    if (menuItem("##fg", ico::Delete, t("menu.forget"), true)) {
        ConfirmRequest req;
        req.title = tr_.f("confirm.forget_title", {{"name", modTitle(s)}});
        req.body = t("confirm.forget_body");
        req.confirmLabel = t("menu.forget");
        req.cancelLabel = t("action.cancel");
        req.danger = true;
        const std::string id = s.entry.workshopId;
        req.onConfirm = [this, id] { forgetMod(id); };
        requestConfirm(std::move(req));
    }
    endMenu();
}

void App::drawOtherMods() {
    const GameInstall* g = game();
    if (!g || others_.empty()) return;
    const Palette& p = palette();
    ImGui::Dummy({0, dp(10)});
    // collapsible header
    const ImVec2 hp = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    if (ImGui::InvisibleButton("##othershdr", {w, dp(40)})) othersOpen_ = !othersOpen_;
    const bool hov = ImGui::IsItemHovered();
    if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float rot = animate(ImGui::GetID("##othersrot"), othersOpen_ ? 1.0f : 0.0f);
    // chevron drawn as a small rotated triangle
    const ImVec2 cc{hp.x + dp(10), hp.y + dp(20)};
    const float a = (rot - 1.0f) * 1.5708f;
    auto rp = [&](float x, float y) {
        return ImVec2{cc.x + x * std::cos(a) - y * std::sin(a), cc.y + x * std::sin(a) + y * std::cos(a)};
    };
    dl->AddTriangleFilled(rp(-dp(5), -dp(3)), rp(dp(5), -dp(3)), rp(0, dp(4)), col(hov ? p.text : p.textMuted));
    ImFont* f = fonts().semibold;
    const std::string title = tr_.f("others.title", {{"count", std::to_string(others_.size())}});
    dl->AddText(f, f->FontSize, {hp.x + dp(26), hp.y + dp(9)}, col(p.text), title.c_str());
    ImFont* sm = fonts().small;
    dl->AddText(sm, sm->FontSize, {hp.x + dp(26) + f->CalcTextSizeA(f->FontSize, FLT_MAX, 0, title.c_str()).x + dp(12), hp.y + dp(11)},
                col(p.textFaint), t("others.subtitle").c_str());
    if (!othersOpen_) return;

    beginCard("##others", 10, 10);
    for (size_t i = 0; i < others_.size(); ++i) {
        const LocalMod& m = others_[i];
        ImGui::PushID(static_cast<int>(i));
        const ImVec2 rp0 = ImGui::GetCursorScreenPos();
        const float rw = ImGui::GetContentRegionAvail().x;
        const float rh = dp(58);
        ImDrawList* cdl = ImGui::GetWindowDrawList();
        const bool rowHov = ImGui::IsMouseHoveringRect(rp0, {rp0.x + rw, rp0.y + rh}) && ImGui::IsWindowHovered();
        const float rv = animate(ImGui::GetID("##rh"), rowHov ? 1.0f : 0.0f);
        if (rv > 0.0f) cdl->AddRectFilled(rp0, {rp0.x + rw, rp0.y + rh}, col(p.surfaceHover, rv), dp(12));
        const ImVec2 imn{rp0.x + dp(10), rp0.y + dp(9)}, imx{imn.x + dp(40), imn.y + dp(40)};
        const ImTextureID tex = !m.info.icon.empty() ? textures_->get(m.info.icon) : 0;
        if (tex)
            cdl->AddImageRounded(tex, imn, imx, {0, 0}, {1, 1}, col(ImVec4(1, 1, 1, 1)), dp(10));
        else
            initialsAvatar(cdl, imn, imx, m.info.pluginName, dp(10));
        const std::string name = m.info.friendlyName.empty() ? m.info.pluginName : m.info.friendlyName;
        cdl->AddText(fonts().semibold, fonts().semibold->FontSize, {imx.x + dp(14), rp0.y + dp(9)}, col(p.text),
                     ellipsize(fonts().semibold, fonts().semibold->FontSize, name, rw - dp(260)).c_str());
        std::string meta = pathUtf8(m.folder.filename());
        if (!m.info.version.empty()) meta = "v" + m.info.version + "   ·   " + meta;
        cdl->AddText(sm, sm->FontSize, {imx.x + dp(14), rp0.y + dp(31)}, col(p.textMuted), meta.c_str());
        ImGui::SetCursorScreenPos({rp0.x + rw - dp(38) * 2 - dp(18), rp0.y + dp(10)});
        if (iconButton("##open", ico::Folder, t("action.open_folder").c_str())) openFolder(m.folder);
        ImGui::SameLine(0, dp(8));
        if (iconButton("##del", ico::Delete, t("action.remove").c_str(), true))
            removeInstalled(m.folder, name, "");
        ImGui::SetCursorScreenPos({rp0.x, rp0.y + rh + dp(2)});
        ImGui::Dummy({rw, 0});
        ImGui::PopID();
    }
    endCard();
}

}  // namespace hn::ui
