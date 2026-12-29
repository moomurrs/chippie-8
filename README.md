# Chippie-8 [![build status](https://github.com/moomurrs/chippie-8/actions/workflows/build.yml/badge.svg)](https://github.com/moomurrs/chippie-8/actions/workflows/build.yml) [![test suite](https://github.com/moomurrs/chippie-8/actions/workflows/tests.yml/badge.svg)](https://github.com/moomurrs/chippie-8/actions/workflows/tests.yml)

A [CHIP-8](https://en.wikipedia.org/wiki/CHIP-8) emulator written in C++17 with [raylib](https://www.raylib.com/). It runs on Windows, Linux and macOS from one CMake project.

![Chippie-8 running Brix](resources/chippie.gif)

CHIP-8 is a small virtual machine from the 1970s, used to write games for early home computers. Chippie-8 reads a CHIP-8 program (a "ROM"), then fetches, decodes and runs its instructions one at a time.

## C++17 highlights

- **Resource ownership:** [`Beeper`](include/beeper.h) uses RAII to open and close the audio device and can't be copied. The project's own code has no manual `new` or `delete`.
- **Standard library and types:** `std::filesystem` for ROM paths, `std::array` for RAM, registers and the stack, `enum class` for the emulator's state, and `constexpr` in place of magic numbers.
- **Error handling:** [memory access](include/memory.h) is bounds-checked, so a broken ROM shows an error instead of crashing.
- **Timing:** the [main loop](src/main.cpp) uses a fixed 60 Hz timestep that doesn't depend on the display's refresh rate.
- **Build:** [CMake](CMakeLists.txt) pins each downloaded dependency by SHA-256 and embeds the fonts into the program at build time.

## Features

- All the original CHIP-8 instructions except `0NNN`, which calls native machine code
- 64×32 monochrome display, keypad input, delay and sound timers, and a beep
- Chippie-8 runs at 600 Hz. The delay and sound timers count down at 60 Hz. Neither depends on your display's refresh rate.
- Separate display, controls and status panels that resize with the window
- **File > Open ROM** file browser for loading any `.ch8` file
- **Run / Halt** switch to pause the program
- **Flicker-free** switch that keeps a pixel on screen briefly after it is turned off (on by default, and not applied while halted)
- **Step Forward** to run one instruction at a time while halted, with the next opcode shown in the status panel
- **Messages** and **Debug** tabs in the status panel, showing recent log messages and an instruction trace
- Unit tests for instruction execution (including flags, compatibility choices and error cases), memory, registers, stack, fonts and ROM loading

## Controls

The CHIP-8 keypad has 16 keys, mapped to the left side of a QWERTY keyboard:

```
CHIP-8 keypad          Your keyboard

1  2  3  C             1  2  3  4
4  5  6  D             Q  W  E  R
7  8  9  E             A  S  D  F
A  0  B  F             Z  X  C  V
```

Press `Esc` to close the **Open ROM** dialog, or to quit when no dialog or menu is open. The program pauses while the dialog is open.

The two included games use these keys:

| Game | Move | Keys |
| --- | --- | --- |
| Brix (loads on startup) | Left / right | `Q` / `E` |
| Pong (1 player) | Up / down | `1` / `Q` |

## Prerequisites

All platforms need:

- A C++17 compiler
- CMake 3.21 or newer
- Git, to clone the repository
- An internet connection for the first configure, which downloads raylib 6.2, Dear ImGui 1.93.1, rlImGui, imgui-filebrowser, imgui_toggle, spdlog 1.17.0 and doctest 2.5.3

### Windows 11

Install [Visual Studio](https://visualstudio.microsoft.com/) 2022 or newer with the **Desktop development with C++** workload. It includes the compiler and CMake.

Run the commands below in **Developer PowerShell for VS** (find it in the Start menu), where `cmake` and `ctest` are available.

### Ubuntu 22.04 or newer

```bash
sudo apt update
```

```bash
sudo apt install -y build-essential cmake git libasound2-dev libx11-dev libxrandr-dev libxi-dev libxcursor-dev libxinerama-dev libgl1-mesa-dev libglu1-mesa-dev libwayland-dev libxkbcommon-dev
```

### macOS (Apple Silicon)

Install Apple's command line tools:

```bash
xcode-select --install
```

Install CMake with [Homebrew](https://brew.sh):

```bash
brew install cmake
```

## Build

These commands are the same on all three platforms.

```bash
git clone https://github.com/moomurrs/chippie-8.git
```

```bash
cd chippie-8
```

```bash
cmake --preset release
```

```bash
cmake --build --preset release --parallel
```

For rebuilding from scratch to avoid stale binaries:
```bash
cmake --build out --config Release --clean-first
```

The program is written to `out/bin/`, next to a copy of the `roms` folder. The beep and the UI fonts (Roboto, Apache 2.0, and Cousine, SIL OFL 1.1) are built into the program. To share a build, copy the whole `out/bin` folder.

For a debug build, use the `debug` preset in place of `release`. It's written to `out/debug/bin/`.

For IntelliSense in VS Code, install the C/C++ and CMake Tools extensions, then run **CMake: Select Configure Preset** from the Command Palette and pick `release`.

## Run

Windows:

```powershell
.\out\bin\chippie-8.exe
```

Ubuntu and macOS:

```bash
./out/bin/chippie-8
```

## Test

Build first, then run the tests (all platforms):

```bash
ctest --preset release
```

For a debug build:

```bash
ctest --preset debug
```

On Windows only, this PowerShell command rebuilds and then runs the tests, so you don't run a stale test program:

```powershell
cmake --build out --config Release --parallel; if ($?) { ctest --test-dir out -C Release --output-on-failure }
```

To see the test program's own output, run it from the `test` folder, where its ROMs are.

Windows:

```powershell
cd test; ..\out\Release\chippie_test.exe; cd ..
```

Ubuntu and macOS:

```bash
(cd test && ../out/chippie_test)
```

The `test` folder also has ROMs that exercise specific instructions and behaviours. Load them with **File > Open ROM** to check them by eye.

## How it works

| Part | File | What it does |
| --- | --- | --- |
| Interpreter | [`include/chippie.h`](include/chippie.h) | Fetches, decodes and runs each instruction |
| Memory | [`include/memory.h`](include/memory.h) | 4 KB of RAM, 16 registers, the stack, built-in font and timers |
| Display | [`include/display.h`](include/display.h) | 64×32 pixel buffer, drawn with raylib |
| Beeper | [`include/beeper.h`](include/beeper.h) | Plays the beep via raylib |
| Input | [`include/input.h`](include/input.h) | Maps the keyboard to the CHIP-8 keypad |
| Program | [`src/main.cpp`](src/main.cpp) | Window setup, main loop and CPU timing |
| UI | [`src/ui.cpp`](src/ui.cpp) | Menu bar, panels and file dialog |
| Theme | [`include/theme.h`](include/theme.h) | UI colors, fonts and spacing |
| Log history | [`include/log_history.h`](include/log_history.h) | Keeps recent log lines for the status panel |

Programs are loaded at address `0x200`, and the built-in font for the characters `0`–`F` sits at `0x050`.

### Compatibility choices

CHIP-8 interpreters disagree on how some instructions behave. Chippie-8 does the following:

| Instruction | Behaviour |
| --- | --- |
| `8XY1`, `8XY2`, `8XY3` | Reset `VF` to 0 |
| `8XY6`, `8XYE` | Copy `VY` into `VX`, then shift |
| `FX55`, `FX65` | Advance the index register `I` |
| `BNNN` | Jump to `NNN` plus `V0` |
| `DXYN` | Wrap the starting position, clip sprites at the screen edges, then wait for the next 60 Hz frame |
| `FX0A` | Wait for a key to be pressed and then released |
| `FX1E` | Set `VF` to 1 if `I` goes past `0xFFF`, and wrap `I` to 12 bits; otherwise leave `VF` unchanged |

## Known limitations

- SUPER-CHIP and XO-CHIP are not supported. Most of their instructions stop the ROM and show an error on screen, but a few are misread or do nothing.

## Credits

- [raylib](https://github.com/raysan5/raylib) for graphics, audio and input
- [Dear ImGui](https://github.com/ocornut/imgui) for the on-screen controls, with [rlImGui](https://github.com/raylib-extras/rlImGui) connecting it to raylib
- [imgui-filebrowser](https://github.com/AirGuanZ/imgui-filebrowser) for the **Open ROM** dialog
- [imgui_toggle](https://github.com/cmdwtf/imgui_toggle) for the switches
- [spdlog](https://github.com/gabime/spdlog) for logging
- [doctest](https://github.com/doctest/doctest) for unit tests
- [Timendus' CHIP-8 test suite](https://github.com/Timendus/chip8-test-suite) for the numbered test ROMs
- [raylib-quickstart](https://github.com/raylib-extras/raylib-quickstart), which the project started from

Made by Murun.
