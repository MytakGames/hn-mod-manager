#pragma once

#include "imgui.h"

namespace hn::ui {

struct Palette {
    ImVec4 bg, sidebar, surface, surfaceHover, surfaceActive, border;
    ImVec4 text, textMuted, textFaint;
    ImVec4 accent, accentHover, accentActive, accent2, onAccent;
    ImVec4 success, warning, danger;
    ImVec4 steam, epic, manual;
};

const Palette& palette();

struct AccentPreset {
    const char* key;  // translation key of the colour name
    ImVec4 a, b;      // gradient from a to b
};
int accentCount();
const AccentPreset& accentPreset(int index);

// Rebuilds the ImGui style for the accent and scales it for `dpiScale`.
void applyTheme(int accentIndex, float dpiScale);

ImU32 col(const ImVec4& c, float alphaMul = 1.0f);
ImVec4 mix(const ImVec4& a, const ImVec4& b, float t);
ImVec4 withAlpha(const ImVec4& c, float a);

}  // namespace hn::ui
