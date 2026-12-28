#include <raylib.h>
#include <rlImGui.h>
#include <rlImGuiColors.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <string>

#include "chippie.h"
#include "log_history.h"
#include "theme.h"
#include "ui.h"

namespace fs = std::filesystem;

constexpr int WINDOW_WIDTH = 1140;
constexpr int WINDOW_HEIGHT = 560;
constexpr int MIN_WINDOW_WIDTH = 900;
constexpr int MIN_WINDOW_HEIGHT = 520;
constexpr const char* DEFAULT_ROM = "Brix_Gustafsson_1990.ch8";

constexpr double TICK_SECONDS = 1.0 / 60.0;        // 60 Hz timers
constexpr double MAX_PENDING_SECONDS = 0.1;        // most to catch up on
constexpr std::size_t INSTRUCTIONS_PER_TICK = 10;  // 600 Hz CPU

// fetch and run one instruction
static void execute_instruction(Chippie& chippie) {
    chippie.fetch();
    chippie.decode_execute_opcode();
}

// one 60 Hz tick: a batch of instructions, then the timers
static void run_tick(Chippie& chippie) {
    for (std::size_t i = 0; i < INSTRUCTIONS_PER_TICK; i++) {
        execute_instruction(chippie);
        // the original CHIP-8 waits for the display after drawing a sprite
        if ((chippie.get_instruction() & 0xF000) == 0xD000) {
            break;
        }
    }
    chippie.tick();
}

// fetch the next opcode so that it can be shown. This happens every frame, so
// it is left out of the trace log
static void peek_next_opcode(Chippie& chippie) {
    const auto level = spdlog::get_level();
    spdlog::set_level(spdlog::level::info);
    chippie.fetch();
    spdlog::set_level(level);
}

int main() {
    // Tell the window to use vsync and work on high DPI displays
    SetConfigFlags(FLAG_VSYNC_HINT | FLAG_WINDOW_HIGHDPI |
                   FLAG_WINDOW_RESIZABLE);

    // Create the window and OpenGL context
    InitWindow(WINDOW_WIDTH, WINDOW_HEIGHT, "Chippie-8");
    SetWindowMinSize(MIN_WINDOW_WIDTH, MIN_WINDOW_HEIGHT);
    SetExitKey(KEY_NULL);  // Esc is handled in the game loop
    ui::setup();

    // before Chippie is created, so that its startup messages are caught
    const LogHistory logs = install_log_history();

    // roms/ sits next to the program
    const fs::path roms_path = fs::path(GetApplicationDirectory()) / "roms";
    std::string rom_name = DEFAULT_ROM;

    Chippie chippie{};
    chippie.try_load_rom(roms_path / DEFAULT_ROM);

    // the CHIP-8 screen is drawn here, then shown inside the display panel
    const RenderTexture2D screen = LoadRenderTexture(
        chippie.display().width_pixels(), chippie.display().height_pixels());

    ImGui::FileBrowser rom_dialog =
        ui::make_rom_dialog(roms_path, WINDOW_WIDTH, WINDOW_HEIGHT);

    bool running = true;         // state of the RUN/HALT toggle
    bool flicker_free = true;    // turn off to flicker like the original
    double pending_seconds = 0;  // time not yet turned into ticks
    bool quit = false;           // set by Esc

    // game loop
    while (!quit && !WindowShouldClose()) {
        if (rom_dialog.HasSelected()) {
            const fs::path rom_path = rom_dialog.GetSelected();
            if (chippie.try_load_rom(rom_path)) {
                rom_name = rom_path.filename().u8string();
            }
            rom_dialog.ClearSelected();
        }

        BeginDrawing();
        ClearBackground(rlImGuiColors::Convert(theme::BACKGROUND));
        rlImGuiBegin();  // widgets are drawn on top at rlImGuiEnd()

        // Esc quits, unless a menu or the file dialog is open
        if (IsKeyPressed(KEY_ESCAPE) &&
            !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup)) {
            quit = true;
        }

        peek_next_opcode(chippie);
        ui::draw_menu_bar(rom_dialog);
        const ui::Controls controls =
            ui::draw_controls_panel(running, flicker_free);

        // pause behind the file dialog, so that typing there doesn't play
        const bool emulating = running && !rom_dialog.IsOpened();
        chippie.set_halted(!emulating);
        if (emulating) {
            // run as many ticks as the elapsed time covers, dropping the
            // backlog after a stall
            pending_seconds =
                std::min(pending_seconds + GetFrameTime(), MAX_PENDING_SECONDS);
            while (pending_seconds >= TICK_SECONDS) {
                pending_seconds -= TICK_SECONDS;
                run_tick(chippie);
            }
        } else if (controls.step_pressed) {
            execute_instruction(chippie);
            chippie.tick();
        }

        BeginTextureMode(screen);
        // while halted, show the true screen, for stepping through the ROM
        chippie.display().render(flicker_free && running);
        EndTextureMode();

        ui::draw_display_panel(screen,
                               chippie.status() == Chippie::State::HALTED);
        ui::draw_status_panel(chippie, logs, rom_name, running,
                              controls.height);
        rom_dialog.Display();  // the (modal) dialog opened from the File menu

        rlImGuiEnd();
        EndDrawing();
    }

    // destroy the UI, then the window and the OpenGL context
    UnloadRenderTexture(screen);
    ui::shutdown();
    CloseWindow();
    return 0;
}
