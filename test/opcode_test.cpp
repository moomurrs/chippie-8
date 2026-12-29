// Tests that run single instructions. main() is in chippie_test.cpp
#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>

#include "../include/chippie.h"

namespace {

constexpr int START = static_cast<int>(Memory::ROM_START);
constexpr int VF = Memory::FLAG_REGISTER;
constexpr int SPRITE = 0x300;  // where the drawing tests keep sprite data

// puts `opcode` at the program counter, then fetches and runs it
void run(Chippie& chippie, int opcode) {
    Memory& memory = chippie.memory();
    const int pc = memory.pc();
    memory.ram(pc) = static_cast<std::uint8_t>(opcode >> 8);
    memory.ram(pc + 1) = static_cast<std::uint8_t>(opcode & 0xFF);
    chippie.fetch();
    chippie.decode_execute_opcode();
}

int lit_pixels(const Chippie& chippie) {
    int count = 0;
    for (const auto& row : chippie.display().pixels()) {
        for (const bool pixel : row) {
            count += pixel ? 1 : 0;
        }
    }
    return count;
}

// Key presses are injected through raylib's automation events, which need no
// window. raylib.h doesn't name the event types: these are INPUT_KEY_UP and
// INPUT_KEY_DOWN from AutomationEventType in raylib's rcore.c
void set_key(int key, bool down) {
    constexpr unsigned int KEY_UP_EVENT = 1;
    constexpr unsigned int KEY_DOWN_EVENT = 2;
    PlayAutomationEvent(
        {0, down ? KEY_DOWN_EVENT : KEY_UP_EVENT, {key, 0, 0, 0}});
}

// holds a key down, and releases it even if an assertion fails
struct HeldKey {
    explicit HeldKey(int raylib_key) : key(raylib_key) { set_key(key, true); }
    ~HeldKey() { set_key(key, false); }
    HeldKey(const HeldKey&) = delete;
    HeldKey& operator=(const HeldKey&) = delete;

    const int key;
};

// the keyboard key for each CHIP-8 key 0-F, as listed in the README
constexpr int KEYBOARD[16] = {
    KEY_X, KEY_ONE, KEY_TWO, KEY_THREE, KEY_Q,    KEY_W, KEY_E, KEY_A,
    KEY_S, KEY_D,   KEY_Z,   KEY_C,     KEY_FOUR, KEY_R, KEY_F, KEY_V};

}  // namespace

/* ---- Flow control ---------------------------------------------------- */

TEST_CASE("1NNN jumps to NNN") {
    Chippie chippie{};
    run(chippie, 0x1ABC);
    REQUIRE(chippie.memory().pc() == 0xABC);
}

TEST_CASE("BNNN jumps to NNN plus V0") {
    Chippie chippie{};
    chippie.memory().v_reg(0, 4);
    chippie.memory().v_reg(2, 0x40);  // not used, despite the 2 in B210
    run(chippie, 0xB210);
    REQUIRE(chippie.memory().pc() == 0x214);
}

TEST_CASE("2NNN calls a subroutine and 00EE returns from it") {
    Chippie chippie{};
    Memory& memory = chippie.memory();

    run(chippie, 0x2400);
    REQUIRE(memory.pc() == 0x400);
    REQUIRE(memory.sp() == 1);
    REQUIRE(memory.stack_layer(0) == START);

    run(chippie, 0x2500);  // nested call
    REQUIRE(memory.pc() == 0x500);
    REQUIRE(memory.sp() == 2);
    REQUIRE(memory.stack_layer(1) == 0x400);

    // each return lands on the instruction after its call
    run(chippie, 0x00EE);
    REQUIRE(memory.pc() == 0x402);
    REQUIRE(memory.sp() == 1);
    run(chippie, 0x00EE);
    REQUIRE(memory.pc() == START + 2);
    REQUIRE(memory.sp() == 0);
}

TEST_CASE("calling deeper than the stack is an error") {
    Chippie chippie{};
    for (std::size_t i = 0; i < Memory::STACK_DEPTH; i++) {
        run(chippie, 0x2300);
    }
    REQUIRE(chippie.status() == Chippie::State::RUNNING);
    REQUIRE(chippie.memory().sp() == Memory::STACK_DEPTH);

    run(chippie, 0x2400);
    REQUIRE(chippie.status() == Chippie::State::ERROR);
    REQUIRE(chippie.memory().pc() == 0x300);
    REQUIRE(chippie.memory().sp() == Memory::STACK_DEPTH);
}

TEST_CASE("returning with an empty stack is an error") {
    Chippie chippie{};
    run(chippie, 0x00EE);
    REQUIRE(chippie.status() == Chippie::State::ERROR);
    REQUIRE(chippie.memory().pc() == START);
    REQUIRE(chippie.memory().sp() == 0);
}

TEST_CASE("3XNN, 4XNN, 5XY0 and 9XY0 skip the next instruction") {
    struct Case {
        int opcode, v1, v2;
        bool skips;
    };
    constexpr Case cases[] = {
        {0x3142, 0x42, 0, true}, {0x3142, 0x41, 0, false},
        {0x4142, 0x41, 0, true}, {0x4142, 0x42, 0, false},
        {0x5120, 7, 7, true},    {0x5120, 7, 8, false},
        {0x9120, 7, 8, true},    {0x9120, 7, 7, false},
    };

    Chippie chippie{};
    Memory& memory = chippie.memory();
    for (const Case& c : cases) {
        CAPTURE(c.opcode);
        CAPTURE(c.v1);
        CAPTURE(c.v2);
        memory.pc(START);
        memory.v_reg(1, c.v1);
        memory.v_reg(2, c.v2);
        run(chippie, c.opcode);
        REQUIRE(memory.pc() == START + (c.skips ? 4 : 2));
    }
}

/* ---- Arithmetic and logic -------------------------------------------- */

TEST_CASE("6XNN sets a register, 7XNN adds to it without a carry flag") {
    Chippie chippie{};
    Memory& memory = chippie.memory();
    memory.v_reg(VF, 7);

    run(chippie, 0x63F0);
    REQUIRE(memory.v_reg(3) == 0xF0);

    run(chippie, 0x7320);  // 0xF0 + 0x20 wraps around
    REQUIRE(memory.v_reg(3) == 0x10);
    REQUIRE(memory.v_reg(VF) == 7);
    REQUIRE(memory.pc() == START + 4);
}

TEST_CASE("8XY0 copies VY into VX") {
    Chippie chippie{};
    Memory& memory = chippie.memory();
    memory.v_reg(2, 99);
    memory.v_reg(VF, 7);
    run(chippie, 0x8120);
    REQUIRE(memory.v_reg(1) == 99);
    REQUIRE(memory.v_reg(2) == 99);
    REQUIRE(memory.v_reg(VF) == 7);
    REQUIRE(memory.pc() == START + 2);
}

TEST_CASE("8XY1, 8XY2 and 8XY3 reset VF") {
    struct Case {
        int opcode, result;
    };
    constexpr Case cases[] = {
        {0x8121, 0xFC},  // OR
        {0x8122, 0xC0},  // AND
        {0x8123, 0x3C},  // XOR
    };

    Chippie chippie{};
    Memory& memory = chippie.memory();
    for (const Case& c : cases) {
        CAPTURE(c.opcode);
        memory.pc(START);
        memory.v_reg(1, 0xF0);
        memory.v_reg(2, 0xCC);
        memory.v_reg(VF, 1);
        run(chippie, c.opcode);
        REQUIRE(memory.v_reg(1) == c.result);
        REQUIRE(memory.v_reg(VF) == 0);
        REQUIRE(memory.pc() == START + 2);

        // the reset also wins when VF is the destination
        memory.v_reg(VF, 0xF0);
        run(chippie, (c.opcode & 0xF0FF) | 0x0F00);
        REQUIRE(memory.v_reg(VF) == 0);
    }
}

TEST_CASE("8XY4, 8XY5 and 8XY7 set VF to the carry or 'no borrow' flag") {
    struct Case {
        int opcode, v1, v2, result, flag;
    };
    constexpr Case cases[] = {
        // VX + VY, VF = carry
        {0x8124, 100, 50, 150, 0},
        {0x8124, 200, 55, 255, 0},
        {0x8124, 200, 56, 0, 1},
        {0x8124, 255, 255, 254, 1},
        // VX - VY, VF = 1 unless it borrows
        {0x8125, 10, 3, 7, 1},
        {0x8125, 3, 3, 0, 1},
        {0x8125, 3, 10, 249, 0},
        // VY - VX, VF = 1 unless it borrows
        {0x8127, 3, 10, 7, 1},
        {0x8127, 3, 3, 0, 1},
        {0x8127, 10, 3, 249, 0},
    };

    Chippie chippie{};
    Memory& memory = chippie.memory();
    for (const Case& c : cases) {
        CAPTURE(c.opcode);
        CAPTURE(c.v1);
        CAPTURE(c.v2);
        memory.pc(START);
        memory.v_reg(1, c.v1);
        memory.v_reg(2, c.v2);
        memory.v_reg(VF, 1 - c.flag);  // must be overwritten
        run(chippie, c.opcode);
        REQUIRE(memory.v_reg(1) == c.result);
        REQUIRE(memory.v_reg(2) == c.v2);
        REQUIRE(memory.v_reg(VF) == c.flag);
        REQUIRE(memory.pc() == START + 2);
    }
}

TEST_CASE("8XY4, 8XY5 and 8XY7 with VF as an operand") {
    // VF is read before it's overwritten, and the flag is written last
    struct Case {
        int opcode, v1, vf, expected_v1, expected_vf;
    };
    constexpr Case cases[] = {
        // VF as VY
        {0x81F4, 100, 200, 44, 1},
        {0x81F5, 10, 3, 7, 1},
        {0x81F7, 3, 10, 7, 1},
        // VF as VX: the flag replaces the result
        {0x8F14, 100, 200, 100, 1},
        {0x8F15, 3, 10, 3, 1},
        {0x8F17, 3, 10, 3, 0},
        // VF as both
        {0x8FF4, 0, 200, 0, 1},
    };

    Chippie chippie{};
    Memory& memory = chippie.memory();
    for (const Case& c : cases) {
        CAPTURE(c.opcode);
        memory.pc(START);
        memory.v_reg(1, c.v1);
        memory.v_reg(VF, c.vf);
        run(chippie, c.opcode);
        REQUIRE(memory.v_reg(1) == c.expected_v1);
        REQUIRE(memory.v_reg(VF) == c.expected_vf);
    }
}

TEST_CASE("8XY6 and 8XYE shift VY into VX, and VF gets the lost bit") {
    struct Case {
        int opcode, vy, result, flag;
    };
    constexpr Case cases[] = {
        {0x8126, 0x05, 0x02, 1},  // right
        {0x8126, 0x04, 0x02, 0},
        {0x812E, 0x81, 0x02, 1},  // left
        {0x812E, 0x41, 0x82, 0},
    };

    Chippie chippie{};
    Memory& memory = chippie.memory();
    for (const Case& c : cases) {
        CAPTURE(c.opcode);
        CAPTURE(c.vy);
        memory.pc(START);
        memory.v_reg(1, 0xFF);  // VX's old value must not matter
        memory.v_reg(2, c.vy);
        memory.v_reg(VF, 1 - c.flag);
        run(chippie, c.opcode);
        REQUIRE(memory.v_reg(1) == c.result);
        REQUIRE(memory.v_reg(2) == c.vy);
        REQUIRE(memory.v_reg(VF) == c.flag);
        REQUIRE(memory.pc() == START + 2);
    }
}

TEST_CASE("8XY6 and 8XYE with VF as an operand") {
    Chippie chippie{};
    Memory& memory = chippie.memory();

    // VF as VY
    memory.v_reg(VF, 0x05);
    run(chippie, 0x81F6);
    REQUIRE(memory.v_reg(1) == 0x02);
    REQUIRE(memory.v_reg(VF) == 1);

    memory.v_reg(VF, 0x81);
    run(chippie, 0x81FE);
    REQUIRE(memory.v_reg(1) == 0x02);
    REQUIRE(memory.v_reg(VF) == 1);

    // VF as VX: the flag replaces the result
    memory.v_reg(2, 0x04);
    run(chippie, 0x8F26);
    REQUIRE(memory.v_reg(VF) == 0);

    memory.v_reg(2, 0x81);
    run(chippie, 0x8F2E);
    REQUIRE(memory.v_reg(VF) == 1);
}

TEST_CASE("CXNN masks a random number with NN") {
    Chippie chippie{};
    Memory& memory = chippie.memory();
    for (int i = 0; i < 100; i++) {
        memory.pc(START);
        memory.v_reg(1, 0xFF);
        run(chippie, 0xC100);
        REQUIRE(memory.v_reg(1) == 0);
        run(chippie, 0xC20F);
        REQUIRE(memory.v_reg(2) <= 0x0F);
        REQUIRE(memory.pc() == START + 4);
    }
}

/* ---- Index register and memory --------------------------------------- */

TEST_CASE("ANNN sets I") {
    Chippie chippie{};
    run(chippie, 0xAFFF);
    REQUIRE(chippie.memory().i_reg() == 0xFFF);
    REQUIRE(chippie.memory().pc() == START + 2);
}

TEST_CASE("FX1E adds VX to I, and sets VF if I overflows") {
    Chippie chippie{};
    Memory& memory = chippie.memory();
    memory.i_reg(0xFF0);
    memory.v_reg(1, 0x0F);
    memory.v_reg(VF, 7);
    run(chippie, 0xF11E);
    REQUIRE(memory.i_reg() == 0xFFF);
    REQUIRE(memory.v_reg(VF) == 7);  // left alone

    memory.v_reg(1, 2);
    run(chippie, 0xF11E);
    REQUIRE(memory.i_reg() == 1);
    REQUIRE(memory.v_reg(VF) == 1);
    REQUIRE(memory.pc() == START + 4);
}

TEST_CASE("FX29 points I at the font glyph for VX") {
    Chippie chippie{};
    Memory& memory = chippie.memory();
    for (int digit = 0; digit <= 0xF; digit++) {
        CAPTURE(digit);
        memory.pc(START);
        memory.v_reg(1, digit);
        run(chippie, 0xF129);
        const auto offset =
            static_cast<std::size_t>(digit) * Memory::FONT_GLYPH_BYTES;
        REQUIRE(memory.i_reg() == Memory::FONT_START + offset);
        REQUIRE(memory.ram(memory.i_reg()) == Memory::FONT[offset]);
        REQUIRE(memory.pc() == START + 2);
    }
}

TEST_CASE("FX33 stores VX as three decimal digits") {
    struct Case {
        int value, hundreds, tens, ones;
    };
    constexpr Case cases[] = {
        {0, 0, 0, 0}, {7, 0, 0, 7}, {42, 0, 4, 2}, {255, 2, 5, 5}};

    Chippie chippie{};
    Memory& memory = chippie.memory();
    memory.i_reg(SPRITE);
    for (const Case& c : cases) {
        CAPTURE(c.value);
        memory.pc(START);
        memory.v_reg(1, c.value);
        run(chippie, 0xF133);
        REQUIRE(memory.ram(SPRITE) == c.hundreds);
        REQUIRE(memory.ram(SPRITE + 1) == c.tens);
        REQUIRE(memory.ram(SPRITE + 2) == c.ones);
        REQUIRE(memory.i_reg() == SPRITE);
        REQUIRE(memory.pc() == START + 2);
    }
}

TEST_CASE("FX55 stores V0 to VX and advances I") {
    Chippie chippie{};
    Memory& memory = chippie.memory();
    memory.i_reg(SPRITE);
    for (int i = 0; i < 4; i++) {
        memory.v_reg(i, 10 + i);
    }

    run(chippie, 0xF255);
    REQUIRE(memory.ram(SPRITE) == 10);
    REQUIRE(memory.ram(SPRITE + 1) == 11);
    REQUIRE(memory.ram(SPRITE + 2) == 12);
    REQUIRE(memory.ram(SPRITE + 3) == 0);  // V3 is past X
    REQUIRE(memory.i_reg() == SPRITE + 3);
    REQUIRE(memory.pc() == START + 2);
}

TEST_CASE("FX65 loads V0 to VX and advances I") {
    Chippie chippie{};
    Memory& memory = chippie.memory();
    memory.i_reg(SPRITE);
    for (int i = 0; i < 4; i++) {
        memory.ram(SPRITE + i) = static_cast<std::uint8_t>(20 + i);
    }

    run(chippie, 0xF265);
    REQUIRE(memory.v_reg(0) == 20);
    REQUIRE(memory.v_reg(1) == 21);
    REQUIRE(memory.v_reg(2) == 22);
    REQUIRE(memory.v_reg(3) == 0);  // V3 is past X
    REQUIRE(memory.i_reg() == SPRITE + 3);
    REQUIRE(memory.pc() == START + 2);
}

TEST_CASE("reading or writing past the end of RAM is an error") {
    Chippie chippie{};
    Memory& memory = chippie.memory();
    memory.i_reg(0xFFF);
    memory.v_reg(0, 1);  // non-zero so FX33 and DXYN have something to do

    for (const int opcode : {0xF155, 0xF165, 0xF033, 0xD012}) {
        CAPTURE(opcode);
        chippie.set_running();
        memory.pc(START);
        run(chippie, opcode);
        REQUIRE(chippie.status() == Chippie::State::ERROR);
        REQUIRE(memory.pc() == START);
    }
}

/* ---- Display --------------------------------------------------------- */

TEST_CASE("00E0 clears the screen") {
    Chippie chippie{};
    chippie.display().pixels()[0][0] = true;
    chippie.display().pixels()[31][63] = true;
    run(chippie, 0x00E0);
    REQUIRE(lit_pixels(chippie) == 0);
    REQUIRE(chippie.memory().pc() == START + 2);
}

TEST_CASE("DXYN draws an N-row sprite from I at VX, VY") {
    Chippie chippie{};
    Memory& memory = chippie.memory();
    const auto& pixels = chippie.display().pixels();
    memory.i_reg(SPRITE);
    memory.ram(SPRITE) = 0b10100001;
    memory.ram(SPRITE + 1) = 0b01000000;
    memory.ram(SPRITE + 2) = 0xFF;  // past N, so not drawn
    memory.v_reg(1, 10);
    memory.v_reg(2, 5);
    memory.v_reg(VF, 1);

    run(chippie, 0xD122);
    REQUIRE(pixels[5][10]);
    REQUIRE(pixels[5][12]);
    REQUIRE(pixels[5][17]);
    REQUIRE(pixels[6][11]);
    REQUIRE(lit_pixels(chippie) == 4);
    REQUIRE(memory.v_reg(VF) == 0);  // nothing was turned off
    REQUIRE(memory.i_reg() == SPRITE);
    REQUIRE(memory.pc() == START + 2);
}

TEST_CASE("DXYN XORs pixels and sets VF when it turns one off") {
    Chippie chippie{};
    Memory& memory = chippie.memory();
    const auto& pixels = chippie.display().pixels();
    memory.i_reg(SPRITE);
    memory.ram(SPRITE) = 0b11000000;
    run(chippie, 0xD011);

    memory.ram(SPRITE) = 0b01100000;  // overlaps by one pixel
    run(chippie, 0xD011);
    REQUIRE(pixels[0][0]);
    REQUIRE_FALSE(pixels[0][1]);
    REQUIRE(pixels[0][2]);
    REQUIRE(memory.v_reg(VF) == 1);
}

TEST_CASE("DXYN wraps the starting position") {
    Chippie chippie{};
    Memory& memory = chippie.memory();
    memory.i_reg(SPRITE);
    memory.ram(SPRITE) = 0x80;
    memory.v_reg(1, 64 + 2);
    memory.v_reg(2, 32 + 3);

    run(chippie, 0xD121);
    REQUIRE(chippie.display().pixels()[3][2]);
    REQUIRE(lit_pixels(chippie) == 1);
}

TEST_CASE("DXYN clips at the right and bottom edges") {
    Chippie chippie{};
    Memory& memory = chippie.memory();
    const auto& pixels = chippie.display().pixels();
    memory.i_reg(SPRITE);
    for (int i = 0; i < 3; i++) {
        memory.ram(SPRITE + i) = 0xFF;
    }
    memory.v_reg(1, 62);
    memory.v_reg(2, 30);

    run(chippie, 0xD123);
    REQUIRE(pixels[30][62]);
    REQUIRE(pixels[30][63]);
    REQUIRE(pixels[31][62]);
    REQUIRE(pixels[31][63]);
    REQUIRE(lit_pixels(chippie) == 4);  // nothing wrapped around
}

TEST_CASE("DXYN reads VF as a coordinate before clearing it") {
    Chippie chippie{};
    Memory& memory = chippie.memory();
    memory.i_reg(SPRITE);
    memory.ram(SPRITE) = 0x80;
    memory.v_reg(VF, 5);

    run(chippie, 0xDFF1);
    REQUIRE(chippie.display().pixels()[5][5]);
    REQUIRE(memory.v_reg(VF) == 0);
}

/* ---- Timers ---------------------------------------------------------- */

TEST_CASE("FX15, FX07 and FX18 use the timers") {
    Chippie chippie{};
    Memory& memory = chippie.memory();
    memory.v_reg(1, 30);
    run(chippie, 0xF115);
    REQUIRE(memory.delay_timer() == 30);

    run(chippie, 0xF207);
    REQUIRE(memory.v_reg(2) == 30);

    run(chippie, 0xF118);
    REQUIRE(memory.sound_timer() == 30);
    REQUIRE(memory.pc() == START + 6);
}

/* ---- Keypad ---------------------------------------------------------- */

TEST_CASE("EX9E and EXA1 with no key pressed") {
    Chippie chippie{};
    Memory& memory = chippie.memory();
    memory.v_reg(1, 5);

    run(chippie, 0xE19E);
    REQUIRE(memory.pc() == START + 2);  // no skip

    memory.pc(START);
    run(chippie, 0xE1A1);
    REQUIRE(memory.pc() == START + 4);  // skip
}

TEST_CASE("EX9E and EXA1 check the key named by VX") {
    Chippie chippie{};
    Memory& memory = chippie.memory();
    for (int key = 0; key <= 0xF; key++) {
        CAPTURE(key);
        const HeldKey held{KEYBOARD[key]};
        memory.v_reg(1, key);
        memory.v_reg(2, (key + 1) % 16);  // a key that is up

        memory.pc(START);
        run(chippie, 0xE19E);
        REQUIRE(memory.pc() == START + 4);
        memory.pc(START);
        run(chippie, 0xE1A1);
        REQUIRE(memory.pc() == START + 2);

        memory.pc(START);
        run(chippie, 0xE29E);
        REQUIRE(memory.pc() == START + 2);
        memory.pc(START);
        run(chippie, 0xE2A1);
        REQUIRE(memory.pc() == START + 4);
    }
}

TEST_CASE("EX9E and EXA1 with VX above 0xF are errors") {
    Chippie chippie{};
    Memory& memory = chippie.memory();
    memory.v_reg(1, 16);
    for (const int opcode : {0xE19E, 0xE1A1}) {
        CAPTURE(opcode);
        chippie.set_running();
        run(chippie, opcode);
        REQUIRE(chippie.status() == Chippie::State::ERROR);
        REQUIRE(memory.pc() == START);
    }
}

TEST_CASE("FX0A waits for a key to be pressed and released") {
    Chippie chippie{};
    Memory& memory = chippie.memory();
    memory.v_reg(3, 0xAA);

    run(chippie, 0xF30A);  // nothing pressed
    REQUIRE(memory.pc() == START);

    {
        const HeldKey held{KEY_W};
        run(chippie, 0xF30A);
        run(chippie, 0xF30A);  // still held
        REQUIRE(memory.pc() == START);
        REQUIRE(memory.v_reg(3) == 0xAA);
    }

    run(chippie, 0xF30A);  // released
    REQUIRE(memory.pc() == START + 2);
    REQUIRE(memory.v_reg(3) == 5);

    // the next FX0A waits for a new press
    run(chippie, 0xF40A);
    REQUIRE(memory.pc() == START + 2);
}

/* ---- Errors ---------------------------------------------------------- */

TEST_CASE("unknown opcodes are errors") {
    constexpr int opcodes[] = {
        0x0000, 0x0123, 0x00E1, 0x00C4, 0x00FF, 0x8128,
        0x812F, 0xE100, 0xE19F, 0xF100, 0xF175, 0xF1FF,
    };

    Chippie chippie{};
    for (const int opcode : opcodes) {
        CAPTURE(opcode);
        chippie.set_running();
        run(chippie, opcode);
        REQUIRE(chippie.status() == Chippie::State::ERROR);
        REQUIRE(chippie.memory().pc() == START);
    }
}

TEST_CASE("nothing runs after an error") {
    Chippie chippie{};
    run(chippie, 0x0000);
    REQUIRE(chippie.status() == Chippie::State::ERROR);

    run(chippie, 0x6142);
    REQUIRE(chippie.memory().v_reg(1) == 0);
    REQUIRE(chippie.memory().pc() == START);
    REQUIRE(chippie.get_instruction() == 0x0000);
}

TEST_CASE("fetching past the end of RAM is an error") {
    Chippie chippie{};
    chippie.memory().pc(0xFFF);  // room for only one of the two bytes
    chippie.fetch();
    REQUIRE(chippie.status() == Chippie::State::ERROR);
}
