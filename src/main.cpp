#if defined(_WIN32)
#define NOUSER
#define NOGDI
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#endif

#include <imgui.h>
#include <imgui_toggle.h>
#include <raylib.h>
#include <rlImGui.h>
#include <rlImGuiColors.h>
#include <spdlog/sinks/ringbuffer_sink.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <string>

// clang-format off: sorting would move this above imgui.h, which it needs first
#include <imfilebrowser.h>
// clang-format on

#include "../include/chippie.h"
#include "../include/theme.h"

namespace fs = std::filesystem;

constexpr int WINDOW_WIDTH = 1140;
constexpr int WINDOW_HEIGHT = 560;
constexpr int MIN_WINDOW_WIDTH = 900;
constexpr int MIN_WINDOW_HEIGHT = 520;
constexpr std::size_t INSTRUCTIONS_PER_FRAME = 10;  // 600 Hz at 60 frames
constexpr float SIDEBAR_WIDTH = 300.0f;
constexpr float PANEL_GAP = 10.0f;
constexpr float CONTROL_HEIGHT = 36.0f;
constexpr std::size_t MESSAGE_HISTORY = 50;  // log messages kept for the UI
constexpr std::size_t TRACE_HISTORY = 200;   // trace lines kept for the UI

// a titled window pinned in place; pair with ImGui::End()
static void begin_panel(const char* title, ImVec2 position, ImVec2 size) {
    ImGui::SetNextWindowPos(position);
    ImGui::SetNextWindowSize(size);  // a zero height fits the contents
    ImGui::Begin(title, nullptr,
                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                     ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_NoSavedSettings);
}

static void draw_menu_bar(ImGui::FileBrowser& file_dialog) {
    if (!ImGui::BeginMainMenuBar()) {
        return;
    }
    ImGui::TextColored(theme::ACCENT, "CHIPPIE-8");
    ImGui::Spacing();

    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem(ICON_FA_FOLDER_OPEN "  Open ROM...")) {
            file_dialog.Open();
        }
        ImGui::EndMenu();
    }

    const char* credit = "Made by Murun";
    ImGui::SetCursorPosX(ImGui::GetWindowWidth() -
                         ImGui::CalcTextSize(credit).x - PANEL_GAP);
    ImGui::TextDisabled("%s", credit);
    ImGui::EndMainMenuBar();
}

// the CHIP-8 screen, as large as fits in whole multiples of 64x32 so that every
// pixel comes out the same size
static void draw_display_panel(const RenderTexture2D& screen, ImVec2 position,
                               ImVec2 size) {
    begin_panel("DISPLAY", position, size);

    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 area = ImGui::GetContentRegionAvail();
    const float caption_height = ImGui::GetTextLineHeightWithSpacing();

    const float scale = std::max(
        1.0f,
        std::floor(std::min(
            area.x / static_cast<float>(Display::WIDTH),
            (area.y - caption_height) / static_cast<float>(Display::HEIGHT))));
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

    const char* caption = "64 x 32 pixels  |  600 Hz CPU  |  60 Hz timers";
    ImGui::SetCursorScreenPos(
        {origin.x + (area.x - ImGui::CalcTextSize(caption).x) / 2.0f,
         origin.y + area.y - ImGui::GetTextLineHeight()});
    ImGui::TextDisabled("%s", caption);

    ImGui::End();
}

static ImVec4 state_color(Chippie::State state) {
    switch (state) {
        case Chippie::State::RUNNING:
            return theme::GOOD;
        case Chippie::State::HALTED:
            return theme::WARNING;
        default:
            return theme::BAD;
    }
}

// the latest info, error and critical log messages, oldest first, in a box that
// fills the rest of the window
static void draw_messages(spdlog::sinks::ringbuffer_sink_mt& messages) {
    ImGui::BeginChild("messages", {0.0f, 0.0f}, ImGuiChildFlags_Borders);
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
    // follow new messages, unless the user has scrolled up
    if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) {
        ImGui::SetScrollHereY(1.0f);
    }
    ImGui::EndChild();
}

// the latest trace log lines, oldest first, in a box that fills the rest of the
// window
static void draw_trace(spdlog::sinks::ringbuffer_sink_mt& traces) {
    ImGui::BeginChild("trace", {0.0f, 0.0f}, ImGuiChildFlags_Borders);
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
    // follow new lines, unless the user has scrolled up
    if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) {
        ImGui::SetScrollHereY(1.0f);
    }
    ImGui::EndChild();
}

// emulator state, loaded ROM, next opcode and logs
static void draw_status_panel(const Chippie& chippie,
                              spdlog::sinks::ringbuffer_sink_mt& messages,
                              spdlog::sinks::ringbuffer_sink_mt& traces,
                              const std::string& rom_name, bool running,
                              ImVec2 position, ImVec2 size) {
    const bool has_error = chippie.status() == Chippie::State::ERROR;

    // outlined in red while there is an error
    ImGui::PushStyleColor(ImGuiCol_Border,
                          has_error ? theme::BAD : theme::BORDER);
    begin_panel("STATUS", position, size);
    ImGui::PopStyleColor();

    // state and next opcode side by side, leaving more height for the logs
    if (ImGui::BeginTable("summary", 2)) {
        ImGui::TableNextColumn();
        ImGui::TextDisabled("State");
        const ImVec4 color = state_color(chippie.status());
        const ImVec2 cursor = ImGui::GetCursorScreenPos();
        const float line = ImGui::GetTextLineHeight();
        ImGui::GetWindowDrawList()->AddCircleFilled(
            {cursor.x + 5.0f, cursor.y + line / 2.0f}, 5.0f,
            ImGui::GetColorU32(color));
        ImGui::SetCursorScreenPos({cursor.x + 18.0f, cursor.y});
        ImGui::TextColored(color, "%s", chippie.status_name());

        ImGui::TableNextColumn();
        ImGui::TextDisabled("Next opcode");
        ImGui::PushFont(theme::mono_font, 0.0f);
        // only shown while halted, as it changes too fast to read while running
        if (running) {
            ImGui::TextDisabled("0x----");
        } else {
            ImGui::TextColored(theme::WARNING, "0x%04x",
                               chippie.get_instruction());
        }
        ImGui::PopFont();
        ImGui::EndTable();
    }

    ImGui::Spacing();
    ImGui::TextDisabled("ROM");
    ImGui::TextWrapped("%s", rom_name.c_str());

    ImGui::Spacing();
    if (ImGui::BeginTabBar("logs")) {
        if (ImGui::BeginTabItem("Messages")) {
            draw_messages(messages);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Debug")) {
            draw_trace(traces);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }

    ImGui::End();
}

int main() {
    // Tell the window to use vsync and work on high DPI displays
    SetConfigFlags(FLAG_VSYNC_HINT | FLAG_WINDOW_HIGHDPI |
                   FLAG_WINDOW_RESIZABLE);

    // Create the window and OpenGL context
    InitWindow(WINDOW_WIDTH, WINDOW_HEIGHT, "Chippie-8");
    SetWindowMinSize(MIN_WINDOW_WIDTH, MIN_WINDOW_HEIGHT);
    spdlog::set_level(spdlog::level::trace);
    // the console keeps showing only info and above
    spdlog::default_logger()->sinks().front()->set_level(spdlog::level::info);
    // keep recent messages for the STATUS window; added before Chippie is
    // created so that its startup messages are caught
    const auto messages =
        std::make_shared<spdlog::sinks::ringbuffer_sink_mt>(MESSAGE_HISTORY);
    messages->set_level(spdlog::level::info);
    spdlog::default_logger()->sinks().push_back(messages);
    const auto traces =
        std::make_shared<spdlog::sinks::ringbuffer_sink_mt>(TRACE_HISTORY);
    spdlog::default_logger()->sinks().push_back(traces);

    // Set up Dear ImGui on top of raylib
    rlImGuiSetLoadFontsCallback(theme::load_fonts);
    rlImGuiSetup(true);                    // dark theme
    ImGui::GetIO().IniFilename = nullptr;  // don't write imgui.ini
    theme::apply_style();

    // name and fully-qualified path of rom file
    std::string default_rom = "Brix_Gustafsson_1990.ch8";
    // roms/ sits next to the program
    const fs::path roms_path = fs::path(GetApplicationDirectory()) / "roms";
    std::string rom_text = default_rom;  // default rom

    Chippie chippie{};
    chippie.try_load_rom(roms_path / default_rom);

    // the CHIP-8 screen is drawn here, then shown inside the display panel
    const RenderTexture2D screen = LoadRenderTexture(
        chippie.display().width_pixels(), chippie.display().height_pixels());

    // starts in roms/; unreadable entries are skipped rather than thrown
    ImGui::FileBrowser file_dialog{ImGuiFileBrowserFlags_SkipItemsCausingError,
                                   roms_path};
    file_dialog.SetTitle("Open ROM");
    file_dialog.SetWindowSize(700, 420);
    file_dialog.SetWindowPos((WINDOW_WIDTH - 700) / 2,
                             (WINDOW_HEIGHT - 420) / 2);
    // list only .ch8 files (folders still show, so you can browse); matching
    // is case-sensitive outside Windows
    file_dialog.SetTypeFilters({".ch8", ".CH8"});

    // chippie.load_rom_to_ram("../test/1-chip8-logo.ch8");
    // chippie.memory().ram(0x1FF) = 1; // force input

    bool running = true;  // state of the RUN/HALT toggle

    // timer/frequency variables
    const double timerTick = 1.0 / 60.0;  // 60Hz heartbeat
    const double maxAccumDelta = 0.1;  // 100ms is max delta accumulated frame
    double accumDelta = 0;

    // game loop
    while (!WindowShouldClose()) {
        if (file_dialog.HasSelected()) {
            const fs::path rom_path = file_dialog.GetSelected();
            // load rom into ram
            if (chippie.try_load_rom(rom_path)) {
                rom_text = rom_path.filename().u8string();
            }
            file_dialog.ClearSelected();
        }

        BeginDrawing();
        ClearBackground(rlImGuiColors::Convert(theme::BACKGROUND));
        rlImGuiBegin();  // widgets are drawn on top at rlImGuiEnd()

        // peek at the next opcode, without tracing it every frame
        spdlog::set_level(spdlog::level::info);
        chippie.fetch();
        spdlog::set_level(spdlog::level::trace);

        draw_menu_bar(file_dialog);

        // display on the left, controls above status on the right
        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        const ImVec2 origin = {viewport->WorkPos.x + PANEL_GAP,
                               viewport->WorkPos.y + PANEL_GAP};
        const float height = viewport->WorkSize.y - 2.0f * PANEL_GAP;
        const float display_width =
            viewport->WorkSize.x - SIDEBAR_WIDTH - 3.0f * PANEL_GAP;
        const float sidebar_x = origin.x + display_width + PANEL_GAP;

        begin_panel("CONTROLS", {sidebar_x, origin.y}, {SIDEBAR_WIDTH, 0.0f});
        // the label shows the state; the part after ### keeps the widget's ID
        // the same when it changes
        ImGui::Toggle(running ? "RUN###run_halt" : "HALT###run_halt", &running,
                      ImGuiToggleFlags_Animated);
        chippie.set_halted(!running);

        // step button, only usable while halted
        ImGui::BeginDisabled(running);
        const bool step_forward =
            ImGui::Button(ICON_FA_FORWARD_STEP "  Step Forward",
                          {-FLT_MIN, CONTROL_HEIGHT});
        ImGui::EndDisabled();
        const float controls_height = ImGui::GetWindowHeight();
        ImGui::End();

        // execute opcode if toggle is on RUN
        if (running) {
            // resume program normally
            double deltaTime = GetFrameTime();
            accumDelta += deltaTime;

            // clamp accumDelta
            if (accumDelta >= maxAccumDelta) {
                accumDelta = maxAccumDelta;
            }

            // if the frame times build up enough to be over  16.6ms (1/60
            // seconds, aka 1 tick) then reduce it by 1 tick (16.6ms),
            // increase tickCount tickCount is now at an average 60Hz
            // increasing
            while (accumDelta >= timerTick) {
                accumDelta -= timerTick;
                // tickCount++;
                for (std::size_t i = 0; i < INSTRUCTIONS_PER_FRAME; i++) {
                    // execute instruction
                    chippie.fetch();
                    chippie.decode_execute_opcode();
                    // display wait at 60Hz (original Chip-8)
                    if ((chippie.get_instruction() & 0xF000) == 0xD000) {
                        // display instructions must lock to 60Hz
                        break;
                    }
                }

                // update clocks
                chippie.tick();
            }
        } else {
            // program halted
            if (step_forward) {
                // fetch again so that the step is traced, then execute
                chippie.fetch();
                chippie.decode_execute_opcode();
                // update clocks
                chippie.tick();
            }
        }
        BeginTextureMode(screen);
        chippie.display().render();
        EndTextureMode();

        draw_display_panel(screen, origin, {display_width, height});
        draw_status_panel(
            chippie, *messages, *traces, rom_text, running,
            {sidebar_x, origin.y + controls_height + PANEL_GAP},
            {SIDEBAR_WIDTH, height - controls_height - PANEL_GAP});

        // the (modal) dialog opened from the File menu
        file_dialog.Display();

        // end frame
        rlImGuiEnd();
        EndDrawing();
    }

    // destroy the UI, then the window and the OpenGL context
    UnloadRenderTexture(screen);
    rlImGuiShutdown();
    CloseWindow();
    return 0;
}
