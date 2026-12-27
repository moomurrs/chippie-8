#pragma once

#include <imgui.h>
#include <raylib.h>

#include <filesystem>

// Colors, fonts and spacing for the whole UI
namespace theme {

constexpr ImVec4 rgb(int r, int g, int b, float alpha = 1.0f) {
    return {static_cast<float>(r) / 255.0f, static_cast<float>(g) / 255.0f,
            static_cast<float>(b) / 255.0f, alpha};
}

inline constexpr ImVec4 BACKGROUND = rgb(11, 15, 20);
inline constexpr ImVec4 PANEL = rgb(18, 24, 33);
inline constexpr ImVec4 HEADER = rgb(24, 32, 44);
inline constexpr ImVec4 BORDER = rgb(38, 50, 68);
inline constexpr ImVec4 CONTROL = rgb(32, 43, 59);
inline constexpr ImVec4 CONTROL_HOVERED = rgb(44, 58, 79);
inline constexpr ImVec4 CONTROL_ACTIVE = rgb(54, 71, 96);
inline constexpr ImVec4 TEXT = rgb(229, 234, 241);
inline constexpr ImVec4 MUTED = rgb(135, 147, 166);
inline constexpr ImVec4 ACCENT = rgb(45, 212, 191);
inline constexpr ImVec4 GOOD = rgb(74, 222, 128);
inline constexpr ImVec4 WARNING = rgb(251, 191, 36);
inline constexpr ImVec4 BAD = rgb(248, 113, 113);

constexpr float FONT_SIZE = 17.0f;

// fixed-width font for machine values; set by load_fonts()
inline ImFont* mono_font = nullptr;

// load a font from the fonts/ folder next to the program, falling back to the
// font built into ImGui if the file is missing
inline ImFont* add_font(const char* file_name) {
    const std::filesystem::path file =
        std::filesystem::path(GetApplicationDirectory()) / "fonts" / file_name;
    ImFontAtlas* atlas = ImGui::GetIO().Fonts;
    ImFontConfig config;
    config.SizePixels = 13.0f;  // matches the icon font rlImGui merges in

    if (std::filesystem::exists(file)) {
        return atlas->AddFontFromFileTTF(file.u8string().c_str(),
                                         config.SizePixels, &config);
    }
    return atlas->AddFontDefaultVector(&config);
}

// Pick the scalable fonts explicitly. AddFontDefault(), which rlImGui would
// call, chooses by display scale before the scale is known, and ImGui asserts
// if the choice would differ on the first frames (as on a high DPI display)
inline void load_fonts() {
    mono_font = add_font("Cousine-Regular.ttf");
    // added last, so that rlImGui merges its icons into the interface font
    ImGui::GetIO().FontDefault = add_font("Roboto-Medium.ttf");
}

inline void apply_style() {
    ImGuiStyle& style = ImGui::GetStyle();
    style.FontSizeBase = FONT_SIZE;

    style.WindowPadding = {14.0f, 12.0f};
    style.FramePadding = {10.0f, 6.0f};
    style.ItemSpacing = {8.0f, 8.0f};
    style.WindowRounding = 8.0f;
    style.FrameRounding = 6.0f;
    style.PopupRounding = 8.0f;
    style.GrabRounding = 6.0f;
    style.ScrollbarRounding = 6.0f;
    style.WindowBorderSize = 1.0f;
    style.SeparatorTextBorderSize = 1.0f;
    style.SeparatorTextPadding = {0.0f, 6.0f};

    ImVec4* colors = style.Colors;
    colors[ImGuiCol_Text] = TEXT;
    colors[ImGuiCol_TextDisabled] = MUTED;
    colors[ImGuiCol_WindowBg] = PANEL;
    colors[ImGuiCol_PopupBg] = PANEL;
    colors[ImGuiCol_Border] = BORDER;
    colors[ImGuiCol_Separator] = BORDER;
    colors[ImGuiCol_TitleBg] = HEADER;
    colors[ImGuiCol_TitleBgActive] = HEADER;
    colors[ImGuiCol_MenuBarBg] = HEADER;
    colors[ImGuiCol_FrameBg] = CONTROL;
    colors[ImGuiCol_FrameBgHovered] = CONTROL_HOVERED;
    colors[ImGuiCol_FrameBgActive] = CONTROL_ACTIVE;
    colors[ImGuiCol_Button] = CONTROL;
    colors[ImGuiCol_ButtonHovered] = CONTROL_HOVERED;
    colors[ImGuiCol_ButtonActive] = CONTROL_ACTIVE;
    colors[ImGuiCol_Header] = CONTROL;
    colors[ImGuiCol_HeaderHovered] = CONTROL_HOVERED;
    colors[ImGuiCol_HeaderActive] = CONTROL_ACTIVE;
    colors[ImGuiCol_CheckMark] = ACCENT;
    // dim the panels behind the file dialog; the dark theme's default fades
    // them to gray
    colors[ImGuiCol_ModalWindowDimBg] = rgb(0, 0, 0, 0.6f);
}

}  // namespace theme
