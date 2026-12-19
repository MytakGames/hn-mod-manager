#pragma once

#include <functional>
#include <string>
#include <vector>

#include "imgui.h"

// Custom-drawn widgets on top of Dear ImGui. Presentation only.
namespace hn::ui {

// --- fonts ---------------------------------------------------------------------
struct Fonts {
    ImFont* regular = nullptr;
    ImFont* semibold = nullptr;
    ImFont* small = nullptr;
    ImFont* smallBold = nullptr;
    ImFont* title = nullptr;
    ImFont* hero = nullptr;
    ImFont* icons = nullptr;  // Segoe Fluent Icons / MDL2 Assets
};
Fonts& fonts();
void loadFonts(float dpiScale);

// --- icons (Segoe Fluent Icons code points, UTF-8) -------------------------------
namespace ico {
inline constexpr const char* Library = "\xEE\xA3\xB1";     // E8F1
inline constexpr const char* Drive = "\xEE\xB6\xA2";       // EDA2
inline constexpr const char* Settings = "\xEE\x9C\x93";    // E713
inline constexpr const char* Play = "\xEE\x9D\xA8";        // E768
inline constexpr const char* Folder = "\xEE\xB4\xA5";      // ED25
inline constexpr const char* Refresh = "\xEE\x9C\xAC";     // E72C
inline constexpr const char* Add = "\xEE\x9C\x90";         // E710
inline constexpr const char* More = "\xEE\x9C\x92";        // E712
inline constexpr const char* Delete = "\xEE\x9D\x8D";      // E74D
inline constexpr const char* Download = "\xEE\xA2\x96";    // E896
inline constexpr const char* Open = "\xEE\xA2\xA7";        // E8A7
inline constexpr const char* Check = "\xEE\x9C\xBE";       // E73E
inline constexpr const char* Chevron = "\xEE\x9C\x8D";     // E70D
inline constexpr const char* Info = "\xEE\xA5\x86";        // E946
inline constexpr const char* Error = "\xEE\x9E\x83";       // E783
inline constexpr const char* Link = "\xEE\x9C\x9B";        // E71B
inline constexpr const char* Search = "\xEE\x9C\xA1";      // E721
inline constexpr const char* Copy = "\xEE\xA3\x88";        // E8C8
inline constexpr const char* Globe = "\xEE\x9D\xB4";       // E774
inline constexpr const char* Warning = "\xEE\x9E\xBA";     // E7BA
inline constexpr const char* Sync = "\xEE\xA2\x95";        // E895
inline constexpr const char* Close = "\xEE\x9C\x91";       // E711
inline constexpr const char* Game = "\xEE\x9F\xBC";        // E7FC
inline constexpr const char* Package = "\xEE\x9E\xB8";     // E7B8
inline constexpr const char* Color = "\xEE\x9E\x90";       // E790
inline constexpr const char* Bolt = "\xEE\xA5\x85";        // E945
inline constexpr const char* Upload = "\xEE\xA2\x98";      // E898
inline constexpr const char* Heart = "\xEE\xAD\x91";       // EB51
inline constexpr const char* Person = "\xEE\x9D\xBB";      // E77B
inline constexpr const char* Save = "\xEE\x9D\x8E";        // E74E
inline constexpr const char* Clock = "\xEE\xA0\xA3";       // E823
inline constexpr const char* Grid = "\xEE\xA0\x8A";        // E80A (ViewAll)
inline constexpr const char* List = "\xEE\xA2\xA9";        // E8A9 (ViewList)
inline constexpr const char* Star = "\xEE\x9C\xB4";        // E734 (FavoriteStar)
inline constexpr const char* Eye = "\xEE\xA2\x90";         // E890 (View)
inline constexpr const char* Calendar = "\xEE\x9E\x87";    // E787
inline constexpr const char* Tag = "\xEE\xA3\xAC";         // E8EC
inline constexpr const char* People = "\xEE\x9C\x96";      // E716
}  // namespace ico

// --- sizing / animation ------------------------------------------------------------
void setDpiScale(float scale);
float dp(float v);
void setAnimationsEnabled(bool on);
bool animationsEnabled();
float animate(ImGuiID id, float target, float speed = 14.0f);
float easeOutCubic(float t);
void requestRedraw();
bool consumeRedrawRequest();

// --- drawing helpers -------------------------------------------------------------
void drawIcon(ImDrawList* dl, const char* glyph, ImVec2 center, float size, ImU32 color);
// Rounded rectangle filled with a gradient from `a` (at p0) to `b` (at p1).
void gradientRect(ImDrawList* dl, ImVec2 min, ImVec2 max, ImU32 a, ImU32 b, float rounding, ImVec2 p0, ImVec2 p1,
                  ImDrawFlags flags = 0);
void softShadow(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding, float strength, float spread);
void drawLogo(ImDrawList* dl, ImVec2 center, float size);
void progressRing(ImDrawList* dl, ImVec2 center, float radius, float thickness, float fraction, ImU32 track, ImU32 a,
                  ImU32 b);
void spinner(ImDrawList* dl, ImVec2 center, float radius, ImU32 color);
std::string ellipsize(ImFont* font, float size, const std::string& text, float maxWidth);
// Word-wrapped text cut to `maxLines` lines (last one ellipsized). Returns the height used.
float drawWrapped(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 color, const std::string& text,
                  float width, int maxLines);

// --- widgets ---------------------------------------------------------------------
bool navItem(const char* id, const char* label, const char* glyph, bool selected, int badge, ImU32 badgeColor);

enum class Btn { Primary, Secondary, Ghost, Danger, Success };
float buttonWidth(const char* label, const char* glyph);
bool button(const char* label, const char* id, Btn kind = Btn::Secondary, const char* glyph = nullptr,
            bool enabled = true, float width = 0.0f, float height = 0.0f);
bool iconButton(const char* id, const char* glyph, const char* tooltip, bool danger = false, float size = 0.0f);
bool toggle(const char* id, bool* value);
// Animated pill selector; returns true when the selection changed.
bool segmented(const char* id, const std::vector<std::string>& items, int* selected);
// Small rounded label; returns its width. Draws at the cursor and advances it.
float chip(const char* text, const ImVec4& color, const char* glyph = nullptr);
void drawChip(ImDrawList* dl, ImVec2 pos, const char* text, const ImVec4& color, const char* glyph = nullptr);
float chipWidth(const char* text, const char* glyph = nullptr);
bool combo(const char* id, const std::vector<std::string>& items, int* selected, float width);
bool textInput(const char* id, const char* hint, std::string& value, float width, const char* glyph = nullptr,
               bool focus = false);
void tooltip(const char* text);

void pageHeader(const char* title, const char* subtitle);
void sectionTitle(const char* text, const char* glyph = nullptr);
void beginCard(const char* id, float padX = 22.0f, float padY = 18.0f);
void endCard();
// Label + muted description on the left, control right-aligned.
void settingRow(const char* glyph, const char* label, const char* description, float controlWidth,
                const std::function<void()>& control);
void mutedText(const char* text);

// --- toasts ----------------------------------------------------------------------
enum class ToastKind { Info, Success, Warning, Error };
void pushToast(std::string text, ToastKind kind, float seconds = 4.5f);
void drawToasts();

// --- confirmation dialog -----------------------------------------------------------
struct ConfirmRequest {
    std::string title, body, confirmLabel, cancelLabel;
    bool danger = false;
    std::function<void()> onConfirm;
};
void requestConfirm(ConfirmRequest req);
void drawConfirm();

}  // namespace hn::ui
