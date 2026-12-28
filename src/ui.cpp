#include "ui.h"

#include <imgui_toggle.h>
#include <rlImGui.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cfloat>
#include <cmath>

#include "theme.h"

namespace {

constexpr float SIDEBAR_WIDTH = 300.0f;
constexpr float PANEL_GAP = 10.0f;
constexpr float CONTROL_HEIGHT = 36.0f;

// the display is on the left, with the controls above the status on the right
struct Layout {
    ImVec2 origin;  // top left of the area below the menu bar
    float height;
    float display_width;
    float sidebar_x;
};

Layout current_layout() {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const ImVec2 origin = {viewport->WorkPos.x + PANEL_GAP,
                           viewport->WorkPos.y + PANEL_GAP};
    const float height = viewport->WorkSize.y - 2.0f * PANEL_GAP;
    const float display_width =
        viewport->WorkSize.x - SIDEBAR_WIDTH - 3.0f * PANEL_GAP;
    return {origin, height, display_width,
            origin.x + display_width + PANEL_GAP};
}

// a titled window pinned in place; pair with ImGui::End()
void begin_panel(const char* title, ImVec2 position, ImVec2 size) {
    ImGui::SetNextWindowPos(position);
    ImGui::SetNextWindowSize(size);  // a zero height fits the contents
    ImGui::Begin(title, nullptr,
                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                     ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_NoSavedSettings);
}

ImVec4 state_color(Chippie::State state) {
    switch (state) {
        case Chippie::State::RUNNING:
            return theme::GOOD;
        case Chippie::State::HALTED:
            return theme::WARNING;
        default:
            return theme::BAD;
    }
}

void draw_state(const Chippie& chippie) {
    ImGui::TextDisabled("State");
    const ImVec4 color = state_color(chippie.status());
    const ImVec2 cursor = ImGui::GetCursorScreenPos();
    const float line = ImGui::GetTextLineHeight();
    ImGui::GetWindowDrawList()->AddCircleFilled(
        {cursor.x + 5.0f, cursor.y + line / 2.0f}, 5.0f,
        ImGui::GetColorU32(color));
    ImGui::SetCursorScreenPos({cursor.x + 18.0f, cursor.y});
    ImGui::TextColored(color, "%s", chippie.status_name());
}

void draw_next_opcode(const Chippie& chippie, bool running) {
    ImGui::TextDisabled("Next opcode");
    ImGui::PushFont(theme::mono_font, 0.0f);
    // only shown while halted, as it changes too fast to read while running
    if (running) {
        ImGui::TextDisabled("0x----");
    } else {
        ImGui::TextColored(theme::WARNING, "0x%04x", chippie.get_instruction());
    }
    ImGui::PopFont();
}

// "PAUSED" in the middle of the screen, on a dark box so that it stays
// readable over lit pixels
void draw_paused_label(ImVec2 corner, ImVec2 image) {
    constexpr const char* LABEL = "PAUSED";
    constexpr ImVec2 PADDING = {16.0f, 8.0f};

    ImGui::PushFont(nullptr, theme::FONT_SIZE * 2.0f);
    const ImVec2 size = ImGui::CalcTextSize(LABEL);
    const ImVec2 position = {std::floor(corner.x + (image.x - size.x) / 2.0f),
                             std::floor(corner.y + (image.y - size.y) / 2.0f)};
    ImDrawList* draw_list = ImGui::GetWindowDrawList();
    draw_list->AddRectFilled(
        {position.x - PADDING.x, position.y - PADDING.y},
        {position.x + size.x + PADDING.x, position.y + size.y + PADDING.y},
        ImGui::GetColorU32(theme::rgb(0, 0, 0, 0.75f)), 6.0f);
    draw_list->AddText(position, ImGui::GetColorU32(theme::WARNING), LABEL);
    ImGui::PopFont();
}

// a box of log lines that fills the rest of the window
void begin_log_box(const char* id) {
    ImGui::BeginChild(id, {0.0f, 0.0f}, ImGuiChildFlags_Borders);
}

// follows new lines, unless the user has scrolled up
void end_log_box() {
    if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) {
        ImGui::SetScrollHereY(1.0f);
    }
    ImGui::EndChild();
}

// the latest info, error and critical messages, oldest first
void draw_messages(LogHistory::Buffer& messages) {
    begin_log_box("messages");
    for (const auto& message : messages.last_raw()) {
        const char* tag = nullptr;
        ImVec4 color = theme::BAD;
        switch (message.level) {
            case spdlog::level::info:
                tag = "[INFO]";
                color = theme::TEXT;
                break;
            case spdlog::level::err:
                tag = "[ERROR]";
                break;
            case spdlog::level::critical:
                tag = "[CRITICAL]";
                break;
            default:
                continue;  // warnings are not shown
        }

        ImGui::PushStyleColor(ImGuiCol_Text, color);
        // the payload is not null-terminated
        ImGui::TextWrapped("%s %.*s", tag,
                           static_cast<int>(message.payload.size()),
                           message.payload.data());
        ImGui::PopStyleColor();
    }
    end_log_box();
}

// the latest trace lines, oldest first
void draw_trace(LogHistory::Buffer& traces) {
    begin_log_box("trace");
    ImGui::PushFont(theme::mono_font, 0.0f);
    for (const auto& message : traces.last_raw()) {
        if (message.level != spdlog::level::trace) {
            continue;  // the other levels are under Messages
        }
        // the payload is not null-terminated
        ImGui::TextWrapped("%.*s", static_cast<int>(message.payload.size()),
                           message.payload.data());
    }
    ImGui::PopFont();
    end_log_box();
}

void draw_log_tabs(const LogHistory& logs) {
    if (!ImGui::BeginTabBar("logs")) {
        return;
    }
    if (ImGui::BeginTabItem("Messages")) {
        draw_messages(*logs.messages);
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Debug")) {
        draw_trace(*logs.traces);
        ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
}

}  // namespace

namespace ui {

void setup() {
    rlImGuiSetLoadFontsCallback(theme::load_fonts);
    rlImGuiSetup(true);                    // dark theme
    ImGui::GetIO().IniFilename = nullptr;  // don't write imgui.ini
    theme::apply_style();
}

void shutdown() { rlImGuiShutdown(); }

ImGui::FileBrowser make_rom_dialog(const std::filesystem::path& start_folder,
                                   int window_width, int window_height) {
    constexpr int WIDTH = 700;
    constexpr int HEIGHT = 420;

    // unreadable entries are skipped rather than thrown
    ImGui::FileBrowser dialog{ImGuiFileBrowserFlags_SkipItemsCausingError |
                                  ImGuiFileBrowserFlags_CloseOnEsc,
                              start_folder};
    dialog.SetTitle("Open ROM");
    dialog.SetWindowSize(WIDTH, HEIGHT);
    dialog.SetWindowPos((window_width - WIDTH) / 2,
                        (window_height - HEIGHT) / 2);
    // list only .ch8 files (folders still show, so you can browse); matching
    // is case-sensitive outside Windows
    dialog.SetTypeFilters({".ch8", ".CH8"});
    return dialog;
}

void draw_menu_bar(ImGui::FileBrowser& rom_dialog) {
    if (!ImGui::BeginMainMenuBar()) {
        return;
    }
    ImGui::TextColored(theme::ACCENT, "CHIPPIE-8");
    ImGui::Spacing();

    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem(ICON_FA_FOLDER_OPEN "  Open ROM...")) {
            rom_dialog.Open();
        }
        ImGui::EndMenu();
    }

    const char* credit = "Made by Murun";
    ImGui::SetCursorPosX(ImGui::GetWindowWidth() -
                         ImGui::CalcTextSize(credit).x - PANEL_GAP);
    ImGui::TextDisabled("%s", credit);
    ImGui::EndMainMenuBar();
}

Controls draw_controls_panel(bool& running, bool& flicker_free) {
    const Layout layout = current_layout();
    begin_panel("CONTROLS", {layout.sidebar_x, layout.origin.y},
                {SIDEBAR_WIDTH, 0.0f});

    // the label shows the state; the part after ### keeps the widget's ID
    // the same when it changes
    ImGui::Toggle(running ? "RUN###run_halt" : "HALT###run_halt", &running,
                  ImGuiToggleFlags_Animated);

    // step button, only usable while halted
    ImGui::BeginDisabled(running);
    const bool step_pressed = ImGui::Button(
        ICON_FA_FORWARD_STEP "  Step Forward", {-FLT_MIN, CONTROL_HEIGHT});
    ImGui::EndDisabled();

    // only changes what is drawn, not how the ROM runs
    ImGui::Toggle("Flicker-free", &flicker_free, ImGuiToggleFlags_Animated);

    const float height = ImGui::GetWindowHeight();
    ImGui::End();
    return {step_pressed, height};
}

// the screen is as large as fits in whole multiples of 64x32, so that every
// pixel comes out the same size
void draw_display_panel(const RenderTexture2D& screen, bool paused) {
    const Layout layout = current_layout();
    begin_panel("DISPLAY", layout.origin,
                {layout.display_width, layout.height});

    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 area = ImGui::GetContentRegionAvail();
    const float caption_height = ImGui::GetTextLineHeightWithSpacing();

    const float scale = std::max(
        1.0f, std::floor(std::min(area.x / static_cast<float>(Display::WIDTH),
                                  (area.y - caption_height) /
                                      static_cast<float>(Display::HEIGHT))));
    const ImVec2 image = {scale * static_cast<float>(Display::WIDTH),
                          scale * static_cast<float>(Display::HEIGHT)};
    const ImVec2 corner = {
        std::floor(origin.x + (area.x - image.x) / 2.0f),
        std::floor(origin.y + (area.y - caption_height - image.y) / 2.0f)};

    ImGui::SetCursorScreenPos(corner);
    // a negative source height flips the render texture the right way up
    rlImGuiImageRect(&screen.texture, static_cast<int>(image.x),
                     static_cast<int>(image.y),
                     {0.0f, 0.0f, static_cast<float>(screen.texture.width),
                      -static_cast<float>(screen.texture.height)});
    ImGui::GetWindowDrawList()->AddRect(
        {corner.x - 1.0f, corner.y - 1.0f},
        {corner.x + image.x + 1.0f, corner.y + image.y + 1.0f},
        ImGui::GetColorU32(ImGuiCol_Border));
    if (paused) {
        draw_paused_label(corner, image);
    }

    const char* caption = "64 x 32 pixels  |  600 Hz CPU  |  60 Hz timers";
    ImGui::SetCursorScreenPos(
        {origin.x + (area.x - ImGui::CalcTextSize(caption).x) / 2.0f,
         origin.y + area.y - ImGui::GetTextLineHeight()});
    ImGui::TextDisabled("%s", caption);

    ImGui::End();
}

void draw_status_panel(const Chippie& chippie, const LogHistory& logs,
                       const std::string& rom_name, bool running,
                       float controls_height) {
    const Layout layout = current_layout();
    const bool has_error = chippie.status() == Chippie::State::ERROR;

    // outlined in red while there is an error
    ImGui::PushStyleColor(ImGuiCol_Border,
                          has_error ? theme::BAD : theme::BORDER);
    begin_panel(
        "STATUS",
        {layout.sidebar_x, layout.origin.y + controls_height + PANEL_GAP},
        {SIDEBAR_WIDTH, layout.height - controls_height - PANEL_GAP});
    ImGui::PopStyleColor();

    // side by side, leaving more height for the logs
    if (ImGui::BeginTable("summary", 2)) {
        ImGui::TableNextColumn();
        draw_state(chippie);
        ImGui::TableNextColumn();
        draw_next_opcode(chippie, running);
        ImGui::EndTable();
    }

    ImGui::Spacing();
    ImGui::TextDisabled("ROM");
    ImGui::TextWrapped("%s", rom_name.c_str());

    ImGui::Spacing();
    draw_log_tabs(logs);

    ImGui::End();
}

}  // namespace ui
