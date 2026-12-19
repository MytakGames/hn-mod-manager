#include "ui/Widgets.h"

#include <windows.h>
#include <shlobj.h>

#include <algorithm>
#include <cmath>
#include <filesystem>

#include "imgui_internal.h"
#include "ui/Theme.h"

namespace hn::ui {
namespace {

bool g_animations = true;
bool g_redraw = false;
float g_scale = 1.0f;
constexpr float kPi = 3.14159265358979f;

struct Toast {
    std::string text;
    ToastKind kind;
    double created;
    float seconds;
};
std::vector<Toast> g_toasts;

ConfirmRequest g_confirm;
bool g_confirmOpen = false;

std::filesystem::path fontsDir() {
    PWSTR raw = nullptr;
    std::filesystem::path dir = L"C:\\Windows\\Fonts";
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Fonts, 0, nullptr, &raw))) dir = raw;
    CoTaskMemFree(raw);
    return dir;
}

// Latin, Latin-1, Latin Extended-A, Cyrillic, punctuation (… – “ ” €), arrows.
const ImWchar kTextRanges[] = {0x0020, 0x017F, 0x0400, 0x04FF, 0x2010, 0x2027, 0x2030, 0x203A, 0x20AC, 0x20AC,
                               0x2190, 0x2199, 0x25CF, 0x25CF, 0};

ImFont* loadFont(const std::filesystem::path& file, float px) {
    if (!std::filesystem::exists(file)) return nullptr;
    ImFontConfig cfg;
    cfg.OversampleH = 2;
    cfg.OversampleV = 2;
    cfg.PixelSnapH = false;
    return ImGui::GetIO().Fonts->AddFontFromFileTTF(file.string().c_str(), px, &cfg, kTextRanges);
}

ImVec4 toastColor(ToastKind k) {
    const Palette& p = palette();
    switch (k) {
        case ToastKind::Success: return p.success;
        case ToastKind::Warning: return p.warning;
        case ToastKind::Error: return p.danger;
        case ToastKind::Info: break;
    }
    return p.accent;
}

const char* toastGlyph(ToastKind k) {
    switch (k) {
        case ToastKind::Success: return ico::Check;
        case ToastKind::Warning: return ico::Warning;
        case ToastKind::Error: return ico::Error;
        case ToastKind::Info: break;
    }
    return ico::Info;
}

void handCursor() { ImGui::SetMouseCursor(ImGuiMouseCursor_Hand); }

}  // namespace

// --- fonts ---------------------------------------------------------------------------

Fonts& fonts() {
    static Fonts f;
    return f;
}

void loadFonts(float s) {
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();
    const auto dir = fontsDir();
    Fonts& f = fonts();
    f.regular = loadFont(dir / L"segoeui.ttf", 16.0f * s);
    f.semibold = loadFont(dir / L"seguisb.ttf", 16.0f * s);
    f.small = loadFont(dir / L"segoeui.ttf", 13.5f * s);
    f.smallBold = loadFont(dir / L"seguisb.ttf", 13.0f * s);
    f.title = loadFont(dir / L"segoeuib.ttf", 30.0f * s);
    f.hero = loadFont(dir / L"segoeuib.ttf", 40.0f * s);

    // Icon font: only the glyphs we use, so the atlas stays small.
    static ImVector<ImWchar> iconRanges;
    iconRanges.clear();
    ImFontGlyphRangesBuilder builder;
    for (const char* g : {ico::Library, ico::Drive, ico::Settings, ico::Play, ico::Folder, ico::Refresh, ico::Add,
                          ico::More, ico::Delete, ico::Download, ico::Open, ico::Check, ico::Chevron, ico::Info,
                          ico::Error, ico::Link, ico::Search, ico::Copy, ico::Globe, ico::Warning, ico::Sync,
                          ico::Close, ico::Game, ico::Package, ico::Color, ico::Bolt, ico::Upload, ico::Heart,
                          ico::Person, ico::Save, ico::Clock, ico::Grid, ico::List, ico::Star, ico::Eye,
                          ico::Calendar, ico::Tag, ico::People}) {
        builder.AddText(g);
    }
    builder.BuildRanges(&iconRanges);
    f.icons = nullptr;
    for (const wchar_t* name : {L"SegoeIcons.ttf", L"segmdl2.ttf"}) {
        const auto file = dir / name;
        if (!std::filesystem::exists(file)) continue;
        ImFontConfig cfg;
        cfg.OversampleH = 2;
        cfg.OversampleV = 2;
        f.icons = io.Fonts->AddFontFromFileTTF(file.string().c_str(), 24.0f * s, &cfg, iconRanges.Data);
        if (f.icons) break;
    }

    if (!f.regular) {
        ImFontConfig cfg;
        cfg.SizePixels = 13.0f * s;
        f.regular = io.Fonts->AddFontDefault(&cfg);
    }
    if (!f.semibold) f.semibold = f.regular;
    if (!f.small) f.small = f.regular;
    if (!f.smallBold) f.smallBold = f.small;
    if (!f.title) f.title = f.semibold;
    if (!f.hero) f.hero = f.title;
    io.FontDefault = f.regular;
    io.Fonts->Build();
}

// --- sizing / animation -----------------------------------------------------------------

void setDpiScale(float scale) { g_scale = scale; }
float dp(float v) { return v * g_scale; }
void setAnimationsEnabled(bool on) { g_animations = on; }
bool animationsEnabled() { return g_animations; }

float easeOutCubic(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    const float inv = 1.0f - t;
    return 1.0f - inv * inv * inv;
}

float animate(ImGuiID id, float target, float speed) {
    float* v = ImGui::GetStateStorage()->GetFloatRef(id, target);
    if (!g_animations) {
        *v = target;
        return target;
    }
    const float dt = std::min(ImGui::GetIO().DeltaTime, 0.05f);
    *v += (target - *v) * (1.0f - std::exp(-speed * dt));
    if (std::fabs(target - *v) < 0.002f)
        *v = target;
    else
        g_redraw = true;
    return *v;
}

void requestRedraw() { g_redraw = true; }
bool consumeRedrawRequest() {
    const bool r = g_redraw;
    g_redraw = false;
    return r;
}

// --- drawing helpers -------------------------------------------------------------------------

void drawIcon(ImDrawList* dl, const char* glyph, ImVec2 c, float size, ImU32 color) {
    ImFont* f = fonts().icons;
    if (!f) {
        dl->AddCircleFilled(c, size * 0.18f, color);
        return;
    }
    const ImVec2 ts = f->CalcTextSizeA(size, FLT_MAX, 0.0f, glyph);
    dl->AddText(f, size, {std::floor(c.x - ts.x * 0.5f), std::floor(c.y - ts.y * 0.5f)}, color, glyph);
}

void gradientRect(ImDrawList* dl, ImVec2 min, ImVec2 max, ImU32 a, ImU32 b, float rounding, ImVec2 p0, ImVec2 p1,
                  ImDrawFlags flags) {
    const int start = dl->VtxBuffer.Size;
    dl->AddRectFilled(min, max, IM_COL32_WHITE, rounding, flags);
    const int end = dl->VtxBuffer.Size;
    // Keep the per-vertex alpha (anti-aliased edges), recolour along p0 -> p1.
    ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, start, end, p0, p1, a, b);
    // ShadeVerts keeps alpha from the white fill; apply the colours' own alpha.
    const float alphaA = static_cast<float>((a >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;
    const float alphaB = static_cast<float>((b >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;
    if (alphaA < 1.0f || alphaB < 1.0f) {
        const ImVec2 d = {p1.x - p0.x, p1.y - p0.y};
        const float len2 = std::max(1e-3f, d.x * d.x + d.y * d.y);
        for (int i = start; i < end; ++i) {
            ImDrawVert& v = dl->VtxBuffer[i];
            const float t = std::clamp(((v.pos.x - p0.x) * d.x + (v.pos.y - p0.y) * d.y) / len2, 0.0f, 1.0f);
            const float k = alphaA + (alphaB - alphaA) * t;
            const ImU32 va = (v.col >> IM_COL32_A_SHIFT) & 0xFF;
            v.col = (v.col & ~IM_COL32_A_MASK) | (static_cast<ImU32>(static_cast<float>(va) * k) << IM_COL32_A_SHIFT);
        }
    }
}

void softShadow(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding, float strength, float spread) {
    const int steps = 6;
    for (int i = steps; i >= 1; --i) {
        const float t = static_cast<float>(i) / steps;
        const float grow = spread * t;
        const int alpha = static_cast<int>(strength * 255.0f * (1.0f - t) * (1.0f - t) * 0.5f);
        if (alpha <= 0) continue;
        dl->AddRectFilled({min.x - grow, min.y - grow + spread * 0.35f}, {max.x + grow, max.y + grow + spread * 0.35f},
                          IM_COL32(0, 0, 0, alpha), rounding + grow);
    }
}

void drawLogo(ImDrawList* dl, ImVec2 c, float s) {
    const Palette& p = palette();
    const ImVec2 mn{c.x - s * 0.5f, c.y - s * 0.5f}, mx{c.x + s * 0.5f, c.y + s * 0.5f};
    const float r = s * 0.27f;
    softShadow(dl, mn, mx, r, 0.55f, s * 0.12f);
    gradientRect(dl, mn, mx, col(p.accent2), col(p.accent), r, {mn.x, mn.y}, {mx.x, mx.y});
    // glossy top highlight
    gradientRect(dl, mn, {mx.x, c.y}, IM_COL32(255, 255, 255, 48), IM_COL32(255, 255, 255, 0), r, {c.x, mn.y}, {c.x, c.y},
                 ImDrawFlags_RoundCornersTop);
    const ImU32 white = IM_COL32(255, 255, 255, 255);
    // house: chimney, roof, body, door, lit window
    dl->AddRectFilled({c.x + s * 0.12f, c.y - s * 0.30f}, {c.x + s * 0.21f, c.y - s * 0.12f}, white, s * 0.02f);
    dl->AddTriangleFilled({c.x - s * 0.33f, c.y - s * 0.02f}, {c.x, c.y - s * 0.32f}, {c.x + s * 0.33f, c.y - s * 0.02f},
                          white);
    dl->AddRectFilled({c.x - s * 0.24f, c.y - s * 0.05f}, {c.x + s * 0.24f, c.y + s * 0.30f}, white, s * 0.04f,
                      ImDrawFlags_RoundCornersBottom);
    dl->AddCircleFilled({c.x, c.y - s * 0.13f}, s * 0.05f, col(p.accent2), 16);
    dl->AddRectFilled({c.x - s * 0.15f, c.y + s * 0.06f}, {c.x - s * 0.03f, c.y + s * 0.30f}, col(p.accent2),
                      s * 0.03f, ImDrawFlags_RoundCornersTop);
    const ImVec2 win{c.x + s * 0.11f, c.y + s * 0.12f};
    dl->AddCircleFilled(win, s * 0.11f, IM_COL32(255, 196, 77, 60), 20);
    dl->AddRectFilled({win.x - s * 0.06f, win.y - s * 0.06f}, {win.x + s * 0.06f, win.y + s * 0.06f},
                      IM_COL32(255, 190, 70, 255), s * 0.015f);
    // sparkle
    const ImVec2 sp{c.x + s * 0.32f, c.y - s * 0.33f};
    const float k = s * 0.07f;
    dl->AddQuadFilled({sp.x, sp.y - k}, {sp.x + k * 0.3f, sp.y}, {sp.x, sp.y + k}, {sp.x - k * 0.3f, sp.y}, white);
    dl->AddQuadFilled({sp.x - k, sp.y}, {sp.x, sp.y - k * 0.3f}, {sp.x + k, sp.y}, {sp.x, sp.y + k * 0.3f}, white);
}

void progressRing(ImDrawList* dl, ImVec2 c, float radius, float thickness, float fraction, ImU32 track, ImU32 a,
                  ImU32 b) {
    dl->AddCircle(c, radius, track, 64, thickness);  // a closed arc from 0 to 2pi leaves a spike at the seam
    fraction = std::clamp(fraction, 0.0f, 1.0f);
    if (fraction <= 0.001f) return;
    const float start = -kPi * 0.5f;
    const int segments = std::max(8, static_cast<int>(72 * fraction));
    const int vtx0 = dl->VtxBuffer.Size;
    dl->PathArcTo(c, radius, start, start + 2.0f * kPi * fraction, segments);
    dl->PathStroke(IM_COL32_WHITE, ImDrawFlags_None, thickness);
    const int vtx1 = dl->VtxBuffer.Size;
    ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, vtx0, vtx1, {c.x - radius, c.y - radius},
                                                  {c.x + radius, c.y + radius}, a, b);
    // round caps
    const float e = start + 2.0f * kPi * fraction;
    dl->AddCircleFilled({c.x + std::cos(start) * radius, c.y + std::sin(start) * radius}, thickness * 0.5f, a, 16);
    dl->AddCircleFilled({c.x + std::cos(e) * radius, c.y + std::sin(e) * radius}, thickness * 0.5f, b, 16);
}

void spinner(ImDrawList* dl, ImVec2 c, float radius, ImU32 color) {
    const float t = static_cast<float>(ImGui::GetTime()) * 6.0f;
    dl->PathArcTo(c, radius, t, t + kPi * 1.3f, 24);
    dl->PathStroke(color, ImDrawFlags_None, std::max(2.0f, radius * 0.28f));
    g_redraw = true;
}

std::string ellipsize(ImFont* font, float size, const std::string& text, float maxWidth) {
    if (font->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str()).x <= maxWidth) return text;
    const char* dots = "\xE2\x80\xA6";
    const float dotsW = font->CalcTextSizeA(size, FLT_MAX, 0.0f, dots).x;
    std::string out = text;
    while (!out.empty()) {
        // drop one UTF-8 code point
        do {
            out.pop_back();
        } while (!out.empty() && (static_cast<unsigned char>(out.back()) & 0xC0) == 0x80);
        if (!out.empty() && (static_cast<unsigned char>(out.back()) & 0xC0) == 0xC0) out.pop_back();
        if (font->CalcTextSizeA(size, FLT_MAX, 0.0f, out.c_str()).x + dotsW <= maxWidth) break;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out + dots;
}

float drawWrapped(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 color, const std::string& text,
                  float width, int maxLines) {
    const char* s = text.c_str();
    const char* end = s + text.size();
    const float lineH = size * 1.25f;
    int line = 0;
    while (s < end && line < maxLines) {
        const char* wrap = font->CalcWordWrapPositionA(size / font->FontSize, s, end, width);
        if (wrap == s) wrap = s + 1;
        std::string piece(s, wrap);
        if (const auto nl = piece.find('\n'); nl != std::string::npos) {
            wrap = s + nl + 1;
            piece = piece.substr(0, nl);
        }
        if (line == maxLines - 1 && wrap < end) piece = ellipsize(font, size, piece + " \xE2\x80\xA6", width);
        dl->AddText(font, size, {pos.x, pos.y + lineH * static_cast<float>(line)}, color, piece.c_str());
        s = wrap;
        while (s < end && (*s == ' ' || *s == '\n')) ++s;
        ++line;
    }
    return lineH * static_cast<float>(line);
}

// --- widgets -------------------------------------------------------------------------------

bool navItem(const char* id, const char* label, const char* glyph, bool selected, int badge, ImU32 badgeColor) {
    const Palette& p = palette();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const ImVec2 size(ImGui::GetContentRegionAvail().x, dp(44));
    ImGui::PushID(id);
    const bool clicked = ImGui::InvisibleButton("##nav", size);
    const bool hovered = ImGui::IsItemHovered();
    const ImGuiID uid = ImGui::GetItemID();
    ImGui::PopID();
    if (hovered) handCursor();
    const float h = animate(uid + 1, hovered ? 1.0f : 0.0f);
    const float sel = animate(uid + 2, selected ? 1.0f : 0.0f);

    if (h > 0.0f || sel > 0.0f) {
        dl->AddRectFilled(pos, {pos.x + size.x, pos.y + size.y}, col(p.surface, std::max(h * 0.8f, sel)), dp(11));
    }
    if (sel > 0.0f) {
        gradientRect(dl, pos, {pos.x + size.x, pos.y + size.y}, col(p.accent, 0.16f * sel), col(p.accent, 0.0f), dp(11),
                     pos, {pos.x + size.x * 0.8f, pos.y});
        const float barH = size.y * 0.46f * sel;
        const float cy = pos.y + size.y * 0.5f;
        gradientRect(dl, {pos.x, cy - barH * 0.5f}, {pos.x + dp(3), cy + barH * 0.5f}, col(p.accent), col(p.accent2),
                     dp(2), {pos.x, cy - barH * 0.5f}, {pos.x, cy + barH * 0.5f});
    }
    const ImVec4 fg = mix(p.textMuted, p.text, std::max(sel, h));
    drawIcon(dl, glyph, {pos.x + dp(25), pos.y + size.y * 0.5f}, dp(18), col(mix(fg, p.accent, sel)));
    ImFont* font = selected ? fonts().semibold : fonts().regular;
    dl->AddText(font, font->FontSize, {pos.x + dp(48), pos.y + (size.y - font->FontSize) * 0.5f - dp(1)}, col(fg), label);

    if (badge > 0) {
        const std::string n = std::to_string(badge);
        ImFont* bf = fonts().smallBold;
        const ImVec2 ts = bf->CalcTextSizeA(bf->FontSize, FLT_MAX, 0.0f, n.c_str());
        const float w = std::max(dp(22), ts.x + dp(12));
        const ImVec2 bmin(pos.x + size.x - w - dp(10), pos.y + (size.y - dp(22)) * 0.5f);
        dl->AddRectFilled(bmin, {bmin.x + w, bmin.y + dp(22)}, badgeColor, dp(11));
        dl->AddText(bf, bf->FontSize, {bmin.x + (w - ts.x) * 0.5f, bmin.y + (dp(22) - ts.y) * 0.5f},
                    IM_COL32(20, 16, 8, 255), n.c_str());
    }
    return clicked;
}

float buttonWidth(const char* label, const char* glyph) {
    float w = ImGui::CalcTextSize(label).x + dp(36);
    if (glyph) w += dp(24);
    if (!label || !*label) w = dp(38);
    return w;
}

bool button(const char* label, const char* id, Btn kind, const char* glyph, bool enabled, float width, float height) {
    const Palette& p = palette();
    const ImVec2 textSize = ImGui::CalcTextSize(label);
    const ImVec2 size(width > 0 ? width : buttonWidth(label, glyph), height > 0 ? height : dp(38));
    const ImVec2 pos = ImGui::GetCursorScreenPos();

    ImGui::BeginDisabled(!enabled);
    const bool clicked = ImGui::InvisibleButton(id, size);
    const bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) && enabled;
    const bool held = ImGui::IsItemActive();
    ImGui::EndDisabled();
    if (hovered) handCursor();
    const float h = animate(ImGui::GetItemID(), hovered ? 1.0f : 0.0f, 16.0f);
    const float alpha = enabled ? 1.0f : 0.4f;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float press = held ? dp(1) : 0.0f;
    const ImVec2 mn{pos.x + press, pos.y + press}, mx{pos.x + size.x - press, pos.y + size.y - press};
    const float r = dp(10);

    ImVec4 fg = p.text;
    switch (kind) {
        case Btn::Primary: {
            if (h > 0.01f) softShadow(dl, mn, mx, r, 0.0f, 0.0f);
            // glow
            if (h > 0.01f)
                dl->AddRectFilled({mn.x - dp(2), mn.y - dp(2)}, {mx.x + dp(2), mx.y + dp(2)}, col(p.accent, 0.25f * h * alpha),
                                  r + dp(2));
            const ImVec4 a = mix(p.accent, p.accentHover, h), b = mix(p.accent2, p.accentHover, h * 0.5f);
            gradientRect(dl, mn, mx, col(a, alpha), col(b, alpha), r, mn, {mx.x, mx.y});
            dl->AddRect(mn, mx, IM_COL32(255, 255, 255, static_cast<int>(28 * alpha)), r);
            fg = p.onAccent;
            break;
        }
        case Btn::Secondary:
            dl->AddRectFilled(mn, mx, col(mix(p.surfaceHover, p.surfaceActive, h), alpha), r);
            dl->AddRect(mn, mx, col(mix(p.border, p.textFaint, h), alpha), r);
            break;
        case Btn::Ghost:
            if (h > 0.0f) dl->AddRectFilled(mn, mx, col(p.surfaceHover, h * alpha), r);
            fg = mix(p.textMuted, p.text, h);
            break;
        case Btn::Danger:
            dl->AddRectFilled(mn, mx, col(mix(withAlpha(p.danger, 0.12f), p.danger, h), alpha), r);
            fg = mix(p.danger, p.onAccent, h);
            break;
        case Btn::Success:
            dl->AddRectFilled(mn, mx, col(mix(withAlpha(p.success, 0.14f), p.success, h), alpha), r);
            fg = mix(p.success, ImVec4(0.05f, 0.1f, 0.08f, 1), h);
            break;
    }
    float contentW = textSize.x + (glyph ? dp(24) : 0.0f);
    if (!label || !*label) contentW = dp(16);
    float x = pos.x + (size.x - contentW) * 0.5f;
    const float cy = pos.y + size.y * 0.5f;
    if (glyph) {
        drawIcon(dl, glyph, {x + dp(8), cy}, dp(16), col(fg, alpha));
        x += dp(24);
    }
    if (label && *label) dl->AddText({x, cy - textSize.y * 0.5f - dp(1)}, col(fg, alpha), label);
    return clicked && enabled;
}

bool iconButton(const char* id, const char* glyph, const char* tip, bool danger, float size) {
    const Palette& p = palette();
    const float s = size > 0 ? size : dp(38);
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::InvisibleButton(id, {s, s});
    const bool hovered = ImGui::IsItemHovered();
    if (hovered) handCursor();
    const float h = animate(ImGui::GetItemID(), hovered ? 1.0f : 0.0f, 16.0f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec4 bg = danger ? mix(p.surfaceHover, withAlpha(p.danger, 0.25f), h) : mix(p.surfaceHover, p.surfaceActive, h);
    dl->AddRectFilled(pos, {pos.x + s, pos.y + s}, col(bg), dp(10));
    dl->AddRect(pos, {pos.x + s, pos.y + s}, col(mix(p.border, p.textFaint, h)), dp(10));
    const ImVec4 fg = danger ? mix(p.textMuted, p.danger, h) : mix(p.textMuted, p.text, h);
    drawIcon(dl, glyph, {pos.x + s * 0.5f, pos.y + s * 0.5f}, dp(16), col(fg));
    if (hovered && tip && *tip) tooltip(tip);
    return clicked;
}

bool toggle(const char* id, bool* value) {
    const Palette& p = palette();
    const ImVec2 size(dp(44), dp(24));
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::InvisibleButton(id, size);
    if (clicked) *value = !*value;
    const bool hovered = ImGui::IsItemHovered();
    if (hovered) handCursor();
    const float t = animate(ImGui::GetItemID(), *value ? 1.0f : 0.0f, 18.0f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 mx{pos.x + size.x, pos.y + size.y};
    dl->AddRectFilled(pos, mx, col(hovered ? p.border : p.surfaceActive), size.y * 0.5f);
    if (t > 0.0f) gradientRect(dl, pos, mx, col(p.accent, t), col(p.accent2, t), size.y * 0.5f, pos, mx);
    const float r = size.y * 0.5f - dp(3);
    const float x = pos.x + size.y * 0.5f + t * (size.x - size.y);
    dl->AddCircleFilled({x, pos.y + size.y * 0.5f + dp(1)}, r, IM_COL32(0, 0, 0, 50), 24);
    dl->AddCircleFilled({x, pos.y + size.y * 0.5f}, r, col(mix(p.textMuted, p.onAccent, t)), 24);
    return clicked;
}

bool segmented(const char* id, const std::vector<std::string>& items, int* selected) {
    const Palette& p = palette();
    ImGui::PushID(id);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float pad = dp(4), h = dp(38);
    std::vector<float> widths;
    float total = pad;
    for (const auto& it : items) {
        widths.push_back(ImGui::CalcTextSize(it.c_str()).x + dp(30));
        total += widths.back();
    }
    total += pad;
    dl->AddRectFilled(start, {start.x + total, start.y + h}, col(p.surface), dp(11));
    dl->AddRect(start, {start.x + total, start.y + h}, col(p.border), dp(11));

    // sliding pill
    float targetX = pad, targetW = widths.empty() ? 0 : widths[0];
    {
        float x = pad;
        for (int i = 0; i < static_cast<int>(items.size()); ++i) {
            if (i == *selected) {
                targetX = x;
                targetW = widths[static_cast<size_t>(i)];
            }
            x += widths[static_cast<size_t>(i)];
        }
    }
    const ImGuiID base = ImGui::GetID("##pill");
    const float px = animate(base, targetX, 16.0f);
    const float pw = animate(base + 1, targetW, 16.0f);
    const ImVec2 pmn{start.x + px, start.y + pad}, pmx{start.x + px + pw, start.y + h - pad};
    gradientRect(dl, pmn, pmx, col(p.accent), col(p.accent2), dp(8), pmn, pmx);

    bool changed = false;
    float x = pad;
    for (int i = 0; i < static_cast<int>(items.size()); ++i) {
        const float w = widths[static_cast<size_t>(i)];
        ImGui::SetCursorScreenPos({start.x + x, start.y});
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##seg", {w, h})) {
            if (*selected != i) changed = true;
            *selected = i;
        }
        const bool hov = ImGui::IsItemHovered();
        ImGui::PopID();
        if (hov) handCursor();
        const bool sel = *selected == i;
        const ImVec2 ts = ImGui::CalcTextSize(items[static_cast<size_t>(i)].c_str());
        ImFont* f = sel ? fonts().semibold : fonts().regular;
        dl->AddText(f, f->FontSize, {start.x + x + (w - ts.x) * 0.5f, start.y + (h - ts.y) * 0.5f - dp(1)},
                    col(sel ? p.onAccent : (hov ? p.text : p.textMuted)), items[static_cast<size_t>(i)].c_str());
        x += w;
    }
    ImGui::SetCursorScreenPos(start);
    ImGui::Dummy({total, h});
    ImGui::PopID();
    return changed;
}

float chipWidth(const char* text, const char* glyph) {
    ImFont* f = fonts().smallBold;
    return f->CalcTextSizeA(f->FontSize, FLT_MAX, 0.0f, text).x + dp(20) + (glyph ? dp(18) : 0.0f);
}

void drawChip(ImDrawList* dl, ImVec2 pos, const char* text, const ImVec4& c, const char* glyph) {
    ImFont* f = fonts().smallBold;
    const float w = chipWidth(text, glyph), h = dp(24);
    dl->AddRectFilled(pos, {pos.x + w, pos.y + h}, col(c, 0.14f), h * 0.5f);
    dl->AddRect(pos, {pos.x + w, pos.y + h}, col(c, 0.30f), h * 0.5f);
    float x = pos.x + dp(10);
    if (glyph) {
        drawIcon(dl, glyph, {x + dp(6), pos.y + h * 0.5f}, dp(11), col(c));
        x += dp(18);
    }
    dl->AddText(f, f->FontSize, {x, pos.y + (h - f->FontSize) * 0.5f - dp(1)}, col(c), text);
}

float chip(const char* text, const ImVec4& c, const char* glyph) {
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    drawChip(ImGui::GetWindowDrawList(), pos, text, c, glyph);
    const float w = chipWidth(text, glyph);
    ImGui::Dummy({w, dp(24)});
    return w;
}

bool combo(const char* id, const std::vector<std::string>& items, int* selected, float width) {
    const Palette& p = palette();
    ImGui::PushID(id);
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const ImVec2 size{width, dp(38)};
    const bool clicked = ImGui::InvisibleButton("##combo", size);
    const bool hovered = ImGui::IsItemHovered();
    if (hovered) handCursor();
    const float h = animate(ImGui::GetItemID(), hovered ? 1.0f : 0.0f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const bool open = ImGui::IsPopupOpen("##list");
    dl->AddRectFilled(pos, {pos.x + size.x, pos.y + size.y}, col(mix(p.surfaceHover, p.surfaceActive, h)), dp(10));
    dl->AddRect(pos, {pos.x + size.x, pos.y + size.y}, col(open ? p.accent : mix(p.border, p.textFaint, h)), dp(10));
    const std::string label =
        (*selected >= 0 && *selected < static_cast<int>(items.size())) ? items[static_cast<size_t>(*selected)] : "";
    ImFont* f = fonts().regular;
    dl->AddText(f, f->FontSize, {pos.x + dp(14), pos.y + (size.y - f->FontSize) * 0.5f - dp(1)}, col(p.text),
                ellipsize(f, f->FontSize, label, size.x - dp(48)).c_str());
    drawIcon(dl, ico::Chevron, {pos.x + size.x - dp(20), pos.y + size.y * 0.5f}, dp(12), col(p.textMuted));
    if (clicked) ImGui::OpenPopup("##list");

    bool changed = false;
    ImGui::SetNextWindowPos({pos.x, pos.y + size.y + dp(6)});
    ImGui::SetNextWindowSize({size.x, 0});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {dp(6), dp(6)});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0, dp(2)});
    if (ImGui::BeginPopup("##list")) {
        for (int i = 0; i < static_cast<int>(items.size()); ++i) {
            const ImVec2 ip = ImGui::GetCursorScreenPos();
            const float iw = ImGui::GetContentRegionAvail().x;
            ImGui::PushID(i);
            const bool pick = ImGui::InvisibleButton("##it", {iw, dp(34)});
            const bool hov = ImGui::IsItemHovered();
            ImGui::PopID();
            ImDrawList* pdl = ImGui::GetWindowDrawList();
            if (hov) pdl->AddRectFilled(ip, {ip.x + iw, ip.y + dp(34)}, col(p.surfaceActive), dp(8));
            const bool sel = i == *selected;
            if (sel) drawIcon(pdl, ico::Check, {ip.x + iw - dp(16), ip.y + dp(17)}, dp(12), col(p.accent));
            pdl->AddText(f, f->FontSize, {ip.x + dp(10), ip.y + (dp(34) - f->FontSize) * 0.5f - dp(1)},
                         col(sel ? p.text : mix(p.textMuted, p.text, hov ? 1.0f : 0.5f)),
                         items[static_cast<size_t>(i)].c_str());
            if (pick) {
                changed = *selected != i;
                *selected = i;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar(2);
    ImGui::PopID();
    return changed;
}

namespace {
int resizeCallback(ImGuiInputTextCallbackData* data) {
    if (data->EventFlag == ImGuiInputTextFlags_CallbackResize) {
        auto* str = static_cast<std::string*>(data->UserData);
        str->resize(static_cast<size_t>(data->BufTextLen));
        data->Buf = str->data();
    }
    return 0;
}
}  // namespace

bool textInput(const char* id, const char* hint, std::string& value, float width, const char* glyph, bool focus) {
    const Palette& p = palette();
    ImGui::PushID(id);
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const float h = dp(40);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImGuiID activeId = ImGui::GetID("##in");
    const bool active = ImGui::GetActiveID() == activeId;
    const float a = animate(activeId + 7, active ? 1.0f : 0.0f);
    dl->AddRectFilled(pos, {pos.x + width, pos.y + h}, col(p.surface), dp(10));
    dl->AddRect(pos, {pos.x + width, pos.y + h}, col(mix(p.border, p.accent, a)), dp(10), 0, 1.0f + a);
    float left = dp(12);
    if (glyph) {
        drawIcon(dl, glyph, {pos.x + dp(20), pos.y + h * 0.5f}, dp(14), col(mix(p.textMuted, p.accent, a)));
        left = dp(36);
    }
    ImGui::SetCursorScreenPos({pos.x + left, pos.y + (h - ImGui::GetFontSize()) * 0.5f - dp(2)});
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {0, dp(2)});
    ImGui::SetNextItemWidth(width - left - dp(10));
    if (focus) ImGui::SetKeyboardFocusHere();
    if (value.capacity() < 16) value.reserve(16);
    const bool changed = ImGui::InputTextWithHint("##in", hint, value.data(), value.capacity() + 1,
                                                  ImGuiInputTextFlags_CallbackResize, resizeCallback, &value);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    ImGui::SetCursorScreenPos(pos);
    ImGui::Dummy({width, h});
    ImGui::PopID();
    return changed;
}

void tooltip(const char* text) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {dp(10), dp(6)});
    ImGui::PushStyleColor(ImGuiCol_PopupBg, palette().surfaceActive);
    ImGui::SetTooltip("%s", text);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
}

void pageHeader(const char* title, const char* subtitle) {
    ImGui::PushFont(fonts().title);
    ImGui::TextUnformatted(title);
    ImGui::PopFont();
    if (subtitle && *subtitle) {
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() - dp(6));
        mutedText(subtitle);
    }
    ImGui::Dummy({0, dp(6)});
}

void sectionTitle(const char* text, const char* glyph) {
    const Palette& p = palette();
    ImGui::Dummy({0, dp(8)});
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    float x = pos.x;
    if (glyph) {
        drawIcon(ImGui::GetWindowDrawList(), glyph, {x + dp(8), pos.y + dp(10)}, dp(14), col(p.accent));
        x += dp(24);
    }
    ImFont* f = fonts().smallBold;
    ImGui::GetWindowDrawList()->AddText(f, f->FontSize, {x, pos.y + dp(2)}, col(p.textMuted), text);
    ImGui::Dummy({0, dp(20)});
}

void beginCard(const char* id, float padX, float padY) {
    const Palette& p = palette();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, p.surface);
    ImGui::PushStyleColor(ImGuiCol_Border, p.border);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, dp(16));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {dp(padX), dp(padY)});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {dp(10), dp(14)});
    ImGui::BeginChild(id, {0, 0},
                      ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_Borders,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
}

void endCard() {
    ImGui::EndChild();
    ImGui::PopStyleVar(4);
    ImGui::PopStyleColor(2);
}

void settingRow(const char* glyph, const char* label, const char* description, float controlWidth,
                const std::function<void()>& control) {
    const Palette& p = palette();
    const float avail = ImGui::GetContentRegionAvail().x;
    const ImVec2 start = ImGui::GetCursorPos();
    const ImVec2 screen = ImGui::GetCursorScreenPos();
    float textX = 0.0f;
    if (glyph) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 b{screen.x, screen.y + dp(2)};
        dl->AddRectFilled(b, {b.x + dp(36), b.y + dp(36)}, col(p.accent, 0.12f), dp(10));
        drawIcon(dl, glyph, {b.x + dp(18), b.y + dp(18)}, dp(16), col(p.accent));
        textX = dp(50);
    }
    const float textWidth = std::max(dp(120), avail - controlWidth - dp(24) - textX);
    ImGui::SetCursorPos({start.x + textX, start.y});
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(start.x + textX + textWidth);
    ImGui::PushFont(fonts().semibold);
    ImGui::TextUnformatted(label);
    ImGui::PopFont();
    if (description && *description) {
        ImGui::PushFont(fonts().small);
        ImGui::PushStyleColor(ImGuiCol_Text, p.textMuted);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() - dp(10));
        ImGui::TextUnformatted(description);
        ImGui::PopStyleColor();
        ImGui::PopFont();
    }
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    const float textHeight = std::max(ImGui::GetItemRectSize().y, dp(40));
    const float afterText = start.y + textHeight;

    const float controlH = dp(38);
    ImGui::SetCursorPos({start.x + avail - controlWidth, start.y + std::max(0.0f, (textHeight - controlH) * 0.5f)});
    ImGui::BeginGroup();
    control();
    ImGui::EndGroup();
    const float afterControl = ImGui::GetItemRectMax().y - ImGui::GetWindowPos().y + ImGui::GetScrollY();
    ImGui::SetCursorPos({start.x, std::max(afterText, afterControl)});
    ImGui::Dummy({0, 0});
}

void mutedText(const char* text) {
    ImGui::PushStyleColor(ImGuiCol_Text, palette().textMuted);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}

// --- toasts ------------------------------------------------------------------------------

void pushToast(std::string text, ToastKind kind, float seconds) {
    if (g_toasts.size() >= 4) g_toasts.erase(g_toasts.begin());
    g_toasts.push_back({std::move(text), kind, ImGui::GetTime(), seconds});
    g_redraw = true;
}

void drawToasts() {
    const double now = ImGui::GetTime();
    g_toasts.erase(std::remove_if(g_toasts.begin(), g_toasts.end(),
                                  [now](const Toast& t) { return now - t.created > t.seconds; }),
                   g_toasts.end());
    if (g_toasts.empty()) return;
    g_redraw = true;
    const Palette& p = palette();
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    const float width = std::min(dp(400), display.x - dp(48));
    const float pad = dp(14);
    ImFont* font = fonts().regular;
    const float fs = font->FontSize;
    float y = display.y - dp(24);
    for (auto it = g_toasts.rbegin(); it != g_toasts.rend(); ++it) {
        const float age = static_cast<float>(now - it->created);
        const float in = easeOutCubic(age / 0.3f);
        const float out = std::clamp((it->seconds - age) / 0.4f, 0.0f, 1.0f);
        const float a = g_animations ? std::min(in, out) : 1.0f;
        const float textW = width - pad * 2 - dp(36);
        const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, textW, it->text.c_str());
        const float h = std::max(ts.y, dp(20)) + pad * 2;
        const float x = display.x - dp(24) - width + (1.0f - a) * dp(30);
        y -= h;
        const ImVec4 tc = toastColor(it->kind);
        softShadow(dl, {x, y}, {x + width, y + h}, dp(14), 0.6f * a, dp(14));
        dl->AddRectFilled({x, y}, {x + width, y + h}, col(p.surfaceHover, a), dp(14));
        gradientRect(dl, {x, y}, {x + width, y + h}, col(tc, 0.14f * a), col(tc, 0.0f), dp(14), {x, y},
                     {x + width * 0.6f, y});
        dl->AddRect({x, y}, {x + width, y + h}, col(tc, 0.35f * a), dp(14));
        dl->AddCircleFilled({x + pad + dp(11), y + h * 0.5f}, dp(13), col(tc, 0.2f * a), 24);
        drawIcon(dl, toastGlyph(it->kind), {x + pad + dp(11), y + h * 0.5f}, dp(13), col(tc, a));
        dl->AddText(font, fs, {x + pad + dp(34), y + (h - ts.y) * 0.5f - dp(1)}, col(p.text, a), it->text.c_str(),
                    nullptr, textW);
        // click to dismiss
        if (ImGui::IsMouseClicked(0) && ImGui::IsMouseHoveringRect({x, y}, {x + width, y + h}, false))
            it->seconds = std::min(it->seconds, age + 0.4f);
        y -= dp(10);
    }
}

// --- confirmation dialog ---------------------------------------------------------------

void requestConfirm(ConfirmRequest req) {
    g_confirm = std::move(req);
    g_confirmOpen = true;
    g_redraw = true;
}

void drawConfirm() {
    if (g_confirmOpen) {
        ImGui::OpenPopup("##confirm");
        g_confirmOpen = false;
    }
    const Palette& p = palette();
    const ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Always, {0.5f, 0.5f});
    ImGui::SetNextWindowSize({dp(440), 0});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {dp(26), dp(24)});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, dp(18));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, p.surface);
    if (ImGui::BeginPopupModal("##confirm", nullptr,
                               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                   ImGuiWindowFlags_AlwaysAutoResize)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 ip = ImGui::GetCursorScreenPos();
        const ImVec4 tone = g_confirm.danger ? p.danger : p.accent;
        dl->AddCircleFilled({ip.x + dp(22), ip.y + dp(22)}, dp(22), col(tone, 0.15f), 32);
        drawIcon(dl, g_confirm.danger ? ico::Warning : ico::Info, {ip.x + dp(22), ip.y + dp(22)}, dp(20), col(tone));
        ImGui::Dummy({0, dp(52)});
        ImGui::PushFont(fonts().title);
        ImGui::SetWindowFontScale(0.7f);
        ImGui::TextUnformatted(g_confirm.title.c_str());
        ImGui::SetWindowFontScale(1.0f);
        ImGui::PopFont();
        mutedText(g_confirm.body.c_str());
        ImGui::Dummy({0, dp(8)});
        const float wCancel = buttonWidth(g_confirm.cancelLabel.c_str(), nullptr);
        const float wOk = buttonWidth(g_confirm.confirmLabel.c_str(), nullptr);
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - wCancel - wOk - dp(10));
        if (button(g_confirm.cancelLabel.c_str(), "##cancel", Btn::Secondary) || ImGui::IsKeyPressed(ImGuiKey_Escape))
            ImGui::CloseCurrentPopup();
        ImGui::SameLine(0, dp(10));
        if (button(g_confirm.confirmLabel.c_str(), "##ok", g_confirm.danger ? Btn::Danger : Btn::Primary)) {
            ImGui::CloseCurrentPopup();
            if (g_confirm.onConfirm) g_confirm.onConfirm();
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
}

}  // namespace hn::ui
