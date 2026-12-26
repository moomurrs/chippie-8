#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "../include/chippie.h"

#include <doctest/doctest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>

void print_char_hex(std::uint8_t decimal) {
    std::cout << "byte: 0x" << std::setw(2) << std::setfill('0') << std::hex
              << std::uppercase << (0xFF & decimal) << std::dec << "\n";
}

constexpr auto ROM_START = static_cast<std::int32_t>(Memory::ROM_START);

TEST_CASE("memory ram test") {
    Chippie chippie{};
    // make sure a non-existant file throws error
    REQUIRE_THROWS_AS(chippie.load_rom_to_ram("./dummy-test"),
                      std::runtime_error);
    chippie.load_rom_to_ram("./1-chip8-logo.ch8");

    // check if the 2nd byte in ram matches rom hex 0XE0
    // check if the 2nd byte in ram matches rom hex 0XE0
    REQUIRE(chippie.memory().ram(ROM_START + 1) == 0xE0);

    // check if the last byte in ram matches last rom byte
    REQUIRE(chippie.memory().ram(ROM_START + 259) == 0x70);

    // manually erase all memory
    chippie.memory().erase_memory(true);
    // verify ram is zeroed by checking 1st and ram bytes are 0
    REQUIRE(*(chippie.memory().get_ram_rom_start_location()) == 0);
    REQUIRE(*(chippie.memory().get_ram_rom_start_location() + 3583) == 0);
    // verify pc and sp are zeroed
    REQUIRE(chippie.memory().pc() == 0x200);
    REQUIRE(chippie.memory().sp() == 0);
    // verify timers are reset
    REQUIRE(chippie.memory().delay_timer() == 0);
    REQUIRE(chippie.memory().sound_timer() == 0);

    // verify pc sets properly
    chippie.memory().pc(5);
    REQUIRE(chippie.memory().pc() == 5);

    // verify sp sets properly
    chippie.memory().sp(15);
    REQUIRE(chippie.memory().sp() == 15);

    // verify index reg sets properly
    chippie.memory().i_reg(1001);
    REQUIRE(chippie.memory().i_reg() == 1001);

    // verify pc cannot be set outside valid range
    REQUIRE_THROWS(chippie.memory().pc(70000));
    REQUIRE_THROWS(chippie.memory().pc(-1));

    // verify sp cannot be set outside valid range
    REQUIRE_THROWS(chippie.memory().sp(256));
    REQUIRE_THROWS(chippie.memory().sp(-1));
    // verify setting and getting vreg
    chippie.memory().v_reg(0, 100);
    REQUIRE(chippie.memory().v_reg(0) == 100);
    // error out on bad vreg index
    REQUIRE_THROWS(chippie.memory().v_reg(-1));
    REQUIRE_THROWS(chippie.memory().v_reg(16));

    REQUIRE_THROWS(chippie.memory().v_reg(-1, 100));
    REQUIRE_THROWS(chippie.memory().v_reg(16, 100));
    REQUIRE_THROWS(chippie.memory().v_reg(0, 256));
    REQUIRE_THROWS(chippie.memory().v_reg(0, -1));

    chippie.memory().stack_layer(0, 200);
    REQUIRE(chippie.memory().stack_layer(0) == 200);

    REQUIRE_THROWS(chippie.memory().stack_layer(-1));
    REQUIRE_THROWS(chippie.memory().stack_layer(16));

    REQUIRE_THROWS(chippie.memory().stack_layer(-1, 300));
    REQUIRE_THROWS(chippie.memory().stack_layer(16, 300));
    REQUIRE_THROWS(chippie.memory().stack_layer(0, -1));
    REQUIRE_THROWS(chippie.memory().stack_layer(0, 70000));

    REQUIRE_THROWS(chippie.memory().ram(-1));
    REQUIRE_THROWS(chippie.memory().ram(4096));

    REQUIRE_THROWS(chippie.memory().i_reg(-1));
    REQUIRE_THROWS(chippie.memory().i_reg(4096));
}

TEST_CASE("font Test") {
    Chippie chippie{};

    // probe a couple font data
    REQUIRE(chippie.memory().font_byte(0) == 0xF0);   // first font byte
    REQUIRE(chippie.memory().font_byte(79) == 0x80);  // last font byte

    REQUIRE_THROWS(chippie.memory().font_byte(-1));
    REQUIRE_THROWS(chippie.memory().font_byte(80));
}