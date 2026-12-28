#pragma once

#include <imgui.h>
#include <raylib.h>

#include <filesystem>
#include <string>

// clang-format off: sorting would move this above imgui.h, which it needs first
#include <imfilebrowser.h>
// clang-format on

#include "chippie.h"
#include "log_history.h"

/* Everything drawn with Dear ImGui: the menu bar, the panels and the file
 * dialog. The panels are laid out to fill the window. */
namespace ui {

// call after the raylib window is open, and before it closes
void setup();
void shutdown();

// the "Open ROM" dialog, centered in a window of the given size
ImGui::FileBrowser make_rom_dialog(const std::filesystem::path& start_folder,
                                   int window_width, int window_height);

void draw_menu_bar(ImGui::FileBrowser& rom_dialog);

struct Controls {
    bool step_pressed;  // the Step Forward button was clicked
    float height;       // of the panel, so that others can go below it
};

// the RUN/HALT toggle, which updates running, the step button and the
// flicker-free toggle, which updates flicker_free
Controls draw_controls_panel(bool& running, bool& flicker_free);

void draw_display_panel(const RenderTexture2D& screen, bool paused);

// emulator state, next opcode, loaded ROM and logs, below the controls
void draw_status_panel(const Chippie& chippie, const LogHistory& logs,
                       const std::string& rom_name, bool running,
                       float controls_height);

}  // namespace ui
