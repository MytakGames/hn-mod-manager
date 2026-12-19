#include "ui/Theme.h"

#include <algorithm>
#include <iterator>

namespace hn::ui {
namespace {

constexpr ImVec4 rgb(int r, int g, int b, float a = 1.0f) {
    return ImVec4(static_cast<float>(r) / 255.0f, static_cast<float>(g) / 255.0f, static_cast<float>(b) / 255.0f, a);
}

const AccentPreset kPresets[] = {
    {"accent.blue", rgb(61, 123, 255), rgb(124, 92, 255)},
    {"accent.violet", rgb(139, 92, 246), rgb(219, 39, 119)},
    {"accent.amber", rgb(245, 158, 11), rgb(239, 68, 68)},
    {"accent.green", rgb(16, 185, 129), rgb(6, 182, 212)},
    {"accent.red", rgb(239, 68, 68), rgb(249, 115, 22)},
    {"accent.cyan", rgb(6, 182, 212), rgb(59, 130, 246)},
};

Palette& current() {
    static Palette p;
    return p;
}

}  // namespace

int accentCount() { return static_cast<int>(std::size(kPresets)); }
const AccentPreset& accentPreset(int index) { return kPresets[std::clamp(index, 0, accentCount() - 1)]; }

const Palette& palette() { return current(); }

ImU32 col(const ImVec4& c, float alphaMul) {
    // Honours ImGuiStyleVar_Alpha, so page fades and card entrances apply to custom drawing too.
    const float styleAlpha = ImGui::GetCurrentContext() ? ImGui::GetStyle().Alpha : 1.0f;
    return ImGui::ColorConvertFloat4ToU32(ImVec4(c.x, c.y, c.z, std::clamp(c.w * alphaMul * styleAlpha, 0.0f, 1.0f)));
}

ImVec4 mix(const ImVec4& a, const ImVec4& b, float t) {
    return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t);
}

ImVec4 withAlpha(const ImVec4& c, float a) { return ImVec4(c.x, c.y, c.z, a); }

void applyTheme(int accentIndex, float dpiScale) {
    Palette& p = current();
    p.bg = rgb(13, 15, 21);
    p.sidebar = rgb(9, 11, 16);
    p.surface = rgb(21, 24, 33);
    p.surfaceHover = rgb(29, 33, 45);
    p.surfaceActive = rgb(37, 42, 57);
    p.border = rgb(36, 40, 53);
    p.text = rgb(236, 238, 244);
    p.textMuted = rgb(139, 145, 163);
    p.textFaint = rgb(92, 98, 116);
    const AccentPreset& a = accentPreset(accentIndex);
    p.accent = a.a;
    p.accent2 = a.b;
    p.accentHover = mix(a.a, rgb(255, 255, 255), 0.15f);
    p.accentActive = mix(a.a, rgb(0, 0, 0), 0.15f);
    p.onAccent = rgb(255, 255, 255);
    p.success = rgb(43, 196, 138);
    p.warning = rgb(242, 179, 61);
    p.danger = rgb(242, 92, 92);
    p.steam = rgb(102, 192, 244);
    p.epic = rgb(200, 204, 214);
    p.manual = rgb(242, 179, 61);

    ImGuiStyle style;
    style.WindowPadding = ImVec2(0, 0);
    style.FramePadding = ImVec2(12, 9);
    style.ItemSpacing = ImVec2(10, 10);
    style.ItemInnerSpacing = ImVec2(8, 6);
    style.ScrollbarSize = 10;
    style.GrabMinSize = 14;
    style.WindowBorderSize = 0;
    style.ChildBorderSize = 0;
    style.PopupBorderSize = 1;
    style.FrameBorderSize = 0;
    style.WindowRounding = 14;
    style.ChildRounding = 14;
    style.FrameRounding = 9;
    style.PopupRounding = 12;
    style.ScrollbarRounding = 12;
    style.GrabRounding = 8;
    style.WindowPadding = ImVec2(8, 8);

    ImVec4* c = style.Colors;
    c[ImGuiCol_Text] = p.text;
    c[ImGuiCol_TextDisabled] = p.textMuted;
    c[ImGuiCol_WindowBg] = p.bg;
    c[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_PopupBg] = p.surface;
    c[ImGuiCol_Border] = p.border;
    c[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_FrameBg] = p.surfaceHover;
    c[ImGuiCol_FrameBgHovered] = p.surfaceActive;
    c[ImGuiCol_FrameBgActive] = p.surfaceActive;
    c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ScrollbarGrab] = p.surfaceActive;
    c[ImGuiCol_ScrollbarGrabHovered] = p.border;
    c[ImGuiCol_ScrollbarGrabActive] = p.textMuted;
    c[ImGuiCol_CheckMark] = p.accent;
    c[ImGuiCol_Button] = p.surfaceHover;
    c[ImGuiCol_ButtonHovered] = p.surfaceActive;
    c[ImGuiCol_ButtonActive] = p.border;
    c[ImGuiCol_Header] = p.surfaceHover;
    c[ImGuiCol_HeaderHovered] = p.surfaceActive;
    c[ImGuiCol_HeaderActive] = p.surfaceActive;
    c[ImGuiCol_Separator] = p.border;
    c[ImGuiCol_TextSelectedBg] = withAlpha(p.accent, 0.35f);
    c[ImGuiCol_NavCursor] = p.accent;
    c[ImGuiCol_ModalWindowDimBg] = ImVec4(0.02f, 0.03f, 0.05f, 0.72f);

    style.ScaleAllSizes(dpiScale);
    ImGui::GetStyle() = style;
}

}  // namespace hn::ui
