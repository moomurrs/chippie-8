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
#include <spdlog/spdlog.h>

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>

// clang-format off: sorting would move this above imgui.h, which it needs first
#include <imfilebrowser.h>
// clang-format on

#include "../include/chippie.h"

namespace fs = std::filesystem;

constexpr auto SCREEN_WIDTH = 850;
constexpr auto SCREEN_HEIGHT = 550;
constexpr std::size_t INSTRUCTIONS_PER_FRAME = 10;  // 600 Hz at 60 frames
constexpr float UI_FONT_SIZE = 16.0f;
constexpr float CONTROL_HEIGHT = 30.0f;

// Pick the scalable font explicitly. AddFontDefault(), which rlImGui would
// call, chooses by display scale before the scale is known, and ImGui asserts
// if the choice would differ on the first frames (as on a high DPI display)
static void load_fonts() {
    ImFontConfig config;
    config.SizePixels = 13.0f;  // matches the icon font rlImGui merges in
    ImGui::GetIO().Fonts->AddFontDefaultVector(&config);
}

// borderless, see-through window that places widgets at a fixed spot over the
// raylib drawing; pair with end_overlay()
static void begin_overlay(const char* name, float x, float y) {
    ImGui::SetNextWindowPos({x, y});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0.0f, 0.0f});
    ImGui::Begin(name, nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
                     ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_AlwaysAutoResize |
                     ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleVar();
}

static void end_overlay() { ImGui::End(); }

// titled box with word-wrapped text, outlined in red while there is an error
static void draw_message_box(Rectangle bounds, const std::string& message) {
    const ImVec4 red = {0.90f, 0.16f, 0.22f, 1.0f};

    ImGui::SetNextWindowPos({bounds.x, bounds.y});
    ImGui::SetNextWindowSize({bounds.width, bounds.height});
    ImGui::PushStyleColor(ImGuiCol_WindowBg, {0.0f, 0.0f, 0.0f, 0.0f});
    ImGui::PushStyleColor(
        ImGuiCol_Border,
        message.empty() ? ImGui::GetStyleColorVec4(ImGuiCol_Border) : red);
    // tight padding, so two lines of text fit without a scrollbar
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {8.0f, 4.0f});
    ImGui::Begin("##message", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_NoSavedSettings);
    ImGui::SeparatorText("Message");
    ImGui::PushStyleColor(ImGuiCol_Text, red);
    ImGui::TextWrapped("%s", message.c_str());
    ImGui::PopStyleColor();
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);
}

int main() {
    // Tell the window to use vsync and work on high DPI displays
    SetConfigFlags(FLAG_VSYNC_HINT | FLAG_WINDOW_HIGHDPI);

    // Create the window and OpenGL context
    InitWindow(SCREEN_WIDTH, SCREEN_HEIGHT, "Chippie-8");
    spdlog::set_level(spdlog::level::err);

    // Set up Dear ImGui on top of raylib
    rlImGuiSetLoadFontsCallback(load_fonts);
    rlImGuiSetup(true);                    // dark theme
    ImGui::GetIO().IniFilename = nullptr;  // don't write imgui.ini
    ImGui::GetStyle().FontSizeBase = UI_FONT_SIZE;

    // name and fully-qualified path of rom file
    std::string default_rom = "Brix_Gustafsson_1990.ch8";
    // roms/ sits next to the program
    const fs::path roms_path = fs::path(GetApplicationDirectory()) / "roms";
    std::string rom_text = default_rom;  // default rom

    Chippie chippie{};
    chippie.try_load_rom(roms_path / default_rom);

    int toggle_x = chippie.display().left_pixel(20);
    int toggle_y = chippie.display().bottom_pixel(10);

    int step_x = chippie.display().left_pixel(toggle_x + 120);
    int step_y = chippie.display().bottom_pixel(10);
    int step_width = 110;

    int op_text_x = step_x + step_width + 10;
    int op_text_y = step_y;
    int op_text_size = 25;

    int status_text_x = toggle_x;
    int status_text_y = SCREEN_HEIGHT - 100;
    int status_text_size = 30;

    int rom_text_x = status_text_x;
    int rom_text_y = status_text_y + 50;
    int rom_text_size = 25;

    // to the right of the status line, filling the rest of the width
    const float message_x = static_cast<float>(
        status_text_x + MeasureText("Status : RUNNING", status_text_size) + 30);
    const Rectangle message_box = {
        message_x, static_cast<float>(status_text_y - 22),
        static_cast<float>(SCREEN_WIDTH - 20) - message_x, 72.0f};

    // starts in roms/; unreadable entries are skipped rather than thrown
    ImGui::FileBrowser file_dialog{ImGuiFileBrowserFlags_SkipItemsCausingError,
                                   roms_path};
    file_dialog.SetTitle("Open ROM");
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
        ClearBackground(DARKGRAY);
        rlImGuiBegin();  // widgets are drawn on top at rlImGuiEnd()

        // load next instruction into memory
        chippie.fetch();

        // run/halt toggle, padded to the same height as the buttons
        begin_overlay("##run_halt", static_cast<float>(toggle_x),
                      static_cast<float>(toggle_y));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                            {4.0f, (CONTROL_HEIGHT - UI_FONT_SIZE) / 2.0f});
        // the label shows the state; the part after ### keeps the widget's ID
        // the same when it changes
        ImGui::Toggle(running ? "RUN###run_halt" : "HALT###run_halt", &running,
                      ImGuiToggleFlags_Animated);
        ImGui::PopStyleVar();
        end_overlay();
        chippie.set_halted(!running);

        // step button, only usable while halted
        begin_overlay("##step", static_cast<float>(step_x),
                      static_cast<float>(step_y));
        ImGui::BeginDisabled(running);
        const bool step_forward = ImGui::Button(
            "Step Forward", {static_cast<float>(step_width), CONTROL_HEIGHT});
        ImGui::EndDisabled();
        end_overlay();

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
            DrawText("next opcode: 0x----", op_text_x, op_text_y, op_text_size,
                     GRAY);
            // DrawText(TextFormat("Status : %s", status.c_str()),
            // status_text_x, status_text_y, status_text_size, GREEN);
        } else {
            // program halted
            DrawText(
                TextFormat("next opcode: 0x%04x", chippie.get_instruction()),
                op_text_x, op_text_y, op_text_size, ORANGE);

            if (step_forward) {
                // execute instruction
                chippie.decode_execute_opcode();
                // update clocks
                chippie.tick();
            }
        }
        const Color status_color =
            chippie.status() == Chippie::State::ERROR ? RED : GREEN;
        DrawText(TextFormat("Status : %s", chippie.status_name()),
                 status_text_x, status_text_y, status_text_size, status_color);
        DrawText(TextFormat("ROM : %s", rom_text.c_str()), rom_text_x,
                 rom_text_y, rom_text_size, SKYBLUE);
        DrawText("Made by Murun", SCREEN_WIDTH - 175, SCREEN_HEIGHT - 25, 20,
                 MAROON);

        chippie.display().render();

        draw_message_box(message_box, chippie.error_message());

        // load button and the (modal) dialog it opens
        begin_overlay("##open_rom", 20.0f, 20.0f);
        if (ImGui::Button(ICON_FA_FOLDER_OPEN " Open ROM",
                          {140.0f, CONTROL_HEIGHT})) {
            file_dialog.Open();
        }
        end_overlay();
        file_dialog.Display();

        // end frame
        rlImGuiEnd();
        EndDrawing();
    }

    // destroy the UI, then the window and the OpenGL context
    rlImGuiShutdown();
    CloseWindow();
    return 0;
}
