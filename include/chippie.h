#include <spdlog/fmt/fmt.h>
#include <spdlog/spdlog.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

#include "display.h"
#include "input.h"
#include "memory.h"

class Chippie {
   public:
    Chippie() { spdlog::info("chip8: initializing..."); }

    /* Enum states and controls for Chippie */
    enum class State { RUNNING = 0, HALTED, ERROR };

    void set_halted(bool halted) {
        if (this->_status != State::ERROR) {
            // only set to halted status from a running state
            this->_status =
                halted ? Chippie::State::HALTED : Chippie::State::RUNNING;
        }
    }

    void set_running() { this->_status = Chippie::State::RUNNING; }

    Chippie::State status() const { return this->_status; }

    // get string versions of enum status
    const char* status_name() const {
        switch (this->_status) {
            case Chippie::State::RUNNING:
                return "RUNNING";
            case Chippie::State::HALTED:
                return "HALTED";
            case Chippie::State::ERROR:
                return "ERROR";
            default:
                return "UNKNOWN";
        }
    }

    /* Fetch, Decode, Execute loop */
    void tick() {
        std::uint8_t previous_delay = _memory.delay_timer();
        std::uint8_t previous_sound = _memory.sound_timer();
        // decrement delay on each tick
        if (previous_delay > 0) {
            _memory.delay_timer(previous_delay - 1);
        }
        // decrement sound on each tick
        if (previous_sound > 0) {
            _memory.sound_timer(previous_sound - 1);
            // play sound
            _memory.play_sound();
        }
    }

    void fetch() {
        if (this->status() == Chippie::State::ERROR) {
            // detected weird/broken ROM address, do not execute
            return;
        }

        try {
            const std::uint16_t pc = _memory.pc();
            first_half = _memory.ram(pc);
            second_half = _memory.ram(pc + 1);
            spdlog::trace("-----------------------------");
            spdlog::trace("first: 0x{:x}, second: 0x{:x}", first_half,
                          second_half);
            instruction_set =
                static_cast<std::uint16_t>((first_half << 8) | second_half);
        } catch (const std::exception& e) {
            report(fmt::format("Broken ROM at 0x{:03x}: {}.", _memory.pc(),
                               e.what()));
        }
    }

    void decode_execute_opcode() {
        // spdlog::info("-----------------------------");
        // spdlog::info("first: 0x{:x}, second: 0x{:x}", first, second);

        if (this->status() == Chippie::State::ERROR) {
            // detected weird/broken ROM address, do not execute
            return;
        }

        try {
            const std::uint16_t opcode = instruction_set;

            constexpr std::uint16_t op_mask = 0xF000;
            constexpr std::uint16_t x_mask = 0x0F00;  // 2nd nibble
            constexpr std::uint16_t y_mask = 0x00F0;  // 3rd nibble
            constexpr std::uint16_t n_mask = 0x000F;  // 4th nibble

            // 8-bit immediate value
            constexpr std::uint16_t nn_mask = 0x00FF;  // 3rd & 4th nibble
            // 12-bit immediate value
            constexpr std::uint16_t nnn_mask =
                0x0FFF;  // 2nd, 3rd, & 4th nibble

            const std::uint8_t command_nibble = (opcode & op_mask) >> 12;

            switch (command_nibble) {
                case 0xD: {
                    // manipulate pixel buffer (which gets drawn from)
                    spdlog::trace("DXYN");
                    const std::uint16_t x_nibble = (opcode & x_mask) >> 8;
                    const std::uint16_t y_nibble = (opcode & y_mask) >> 4;
                    const std::uint16_t n_rows = (opcode & n_mask);

                    // wrap starting position
                    const std::uint16_t x_pos_corner =
                        (_memory.v_reg(x_nibble)) % Display::WIDTH;
                    const std::uint16_t y_pos_corner =
                        (_memory.v_reg(y_nibble)) % Display::HEIGHT;

                    // set vf to 0
                    _memory.v_reg(Memory::FLAG_REGISTER, 0);

                    std::uint8_t bit_mask = 0b10000000;
                    // height of sprite
                    for (std::size_t i = 0; i < n_rows; i++) {
                        // clip sprite height if too long
                        if ((y_pos_corner + i) >= Display::HEIGHT) {
                            // spdlog::warn("too long! y start: {:d}, i:
                            // {:d}", y_pos_corner, i);
                            break;
                        }
                        const auto index =
                            static_cast<std::int32_t>(_memory.i_reg() + i);
                        // spdlog::info("index: {:d}", index);
                        const std::uint8_t sprite = _memory.ram(index);

                        // width of sprite
                        for (std::size_t j = 0; j < SPRITE_WIDTH; j++) {
                            // clip sprite width if too wide
                            if ((x_pos_corner + j) >= Display::WIDTH) {
                                // spdlog::warn("too wide! x start: {:d}, j:
                                // {:d}", x_pos_corner, j);
                                break;
                            }

                            const bool pixel_request = sprite & bit_mask;
                            const bool pixel_status =
                                _display.pixels()[y_pos_corner + i]
                                                 [x_pos_corner + j];

                            // modify pixel buffer
                            if (pixel_request) {     // pixel ON requested
                                if (pixel_status) {  // display pixel current on
                                    // on requested, screen pixel already on -
                                    // do nothing, set vf flag
                                    _display.pixels()[y_pos_corner + i]
                                                     [x_pos_corner + j] = false;
                                    _memory.v_reg(Memory::FLAG_REGISTER, 1);
                                } else {
                                    _display.pixels()[y_pos_corner + i]
                                                     [x_pos_corner + j] = true;
                                }
                            }
                            // read next sprite bit
                            bit_mask >>= 1;
                        }
                        // reset bitmask
                        bit_mask = 0b10000000;
                    }

                    _memory.move_pc();
                    break;
                }

                case 0xA: {
                    // set index register i
                    spdlog::trace("ANNN");
                    const std::uint16_t nnn = opcode & nnn_mask;
                    _memory.i_reg(nnn);
                    _memory.move_pc();
                    break;
                }

                case 0xB: {
                    // jump to address nnn + v0
                    spdlog::trace("BNNN");
                    const std::uint8_t v0 = _memory.v_reg(0);
                    const std::uint16_t nnn = opcode & nnn_mask;
                    // const std::uint8_t x = (opcode & x_mask) >> 8;
                    //  v reg value
                    // const std::uint8_t vx = _memory.v_reg(x);

                    _memory.pc(nnn + v0);
                    //_memory.move_pc();
                    break;
                }

                case 0xC: {
                    // AND random num with nn, put in vx
                    spdlog::trace("CXNN");
                    // v index
                    const std::uint8_t x = (opcode & x_mask) >> 8;
                    // immediate value
                    const std::uint8_t nn = opcode & nn_mask;

                    const std::uint8_t random = _memory.random_number();

                    _memory.v_reg(x, (random & nn));

                    // spdlog::info("\tvx: 0x{:x}", vx);
                    // spdlog::info("\tnn: 0x{:x}", nn);
                    _memory.move_pc();
                    break;
                }

                case 0x1: {
                    // jump to immediate value nnn
                    spdlog::trace("1NNN (jump)");
                    const std::uint16_t val = opcode & nnn_mask;
                    _memory.pc(val);
                    // spdlog::info("1NNN: to location {:x}", val);
                    //  dont increment pc
                    break;
                }

                case 0x2: {
                    // run subroutine at nnn, cache current pc on stack
                    spdlog::trace("2NNN (subroutine)");
                    const std::uint16_t sub_routine = opcode & nnn_mask;

                    const std::uint16_t current_sp = _memory.sp();
                    const std::uint16_t current_pc = _memory.pc();

                    spdlog::trace("\tstack index: {:d} saving pc: {:d}",
                                  current_sp, current_pc);

                    // push program counter to stack
                    _memory.stack_layer(current_sp, current_pc);
                    // increment sp
                    _memory.sp(current_sp + 1);
                    // fast-forward program counter to subroutine
                    // will be executed on next cycle, do not move pc
                    _memory.pc(sub_routine);

                    spdlog::trace("\tnew stack: {:d}, new pc: {:d}",
                                  _memory.sp(), sub_routine);

                    break;
                }

                case 0x0: {
                    // candidate for clear display, continue checking
                    if ((opcode & nn_mask) == 0xE0) {  // checking lower byte
                        // clear screen
                        spdlog::trace("00E0: clear screen");
                        _display.clear();
                        _memory.move_pc();

                    } else if ((opcode & nn_mask) == 0xEE) {
                        // return from subroutine
                        spdlog::trace("00EE: return subroutine");
                        // pop stack depth
                        const std::uint16_t current_sp = _memory.sp();
                        const std::uint16_t return_pc =
                            _memory.stack_layer(current_sp - 1);
                        spdlog::trace(
                            "\tprevious stack: {:d}, returning to pc: {:d}",
                            current_sp - 1, return_pc);

                        _memory.pc(_memory.stack_layer(current_sp - 1));
                        // pop stack
                        const std::uint16_t new_sp = current_sp - 1;
                        _memory.sp(new_sp);
                        // move pc past the old instruction
                        _memory.move_pc();

                    } else {
                        throw std::runtime_error{fmt::format(
                            "0x00?? bad lower bytes: 0x{:x}, rest: 0x{:x}.",
                            opcode, opcode & nn_mask)};
                    }
                    break;
                }

                case 0x3: {
                    // skip instruction(2 bytes) if vx == nn
                    spdlog::trace("3XNN");
                    // v index
                    const std::uint8_t x = (opcode & x_mask) >> 8;
                    // v reg value
                    const std::uint8_t vx = _memory.v_reg(x);
                    // immediate value
                    const std::uint8_t nn = opcode & nn_mask;
                    // skip the next instruction if equal
                    if (vx == nn) {
                        _memory.move_pc();
                    }

                    spdlog::trace("\tvx: 0x{:x}", vx);
                    spdlog::trace("\tnn: 0x{:x}", nn);
                    _memory.move_pc();

                    break;
                }

                case 0x4: {
                    // skip instruction(2 bytes) if vx != nn
                    spdlog::trace("4XNN");
                    // v index
                    const std::uint8_t x = (opcode & x_mask) >> 8;
                    // v reg value
                    const std::uint8_t vx = _memory.v_reg(x);
                    // immediate value
                    const std::uint8_t nn = opcode & nn_mask;
                    // skip the next instruction if not equal
                    if (vx != nn) {
                        spdlog::trace("\tskipped");
                        _memory.move_pc();
                    } else {
                        spdlog::trace("\tnot skipped");
                    }

                    spdlog::trace("\tv{:x}: 0x{:x}", x, vx);
                    spdlog::trace("\tnn: 0x{:x}", nn);
                    _memory.move_pc();

                    break;
                }

                case 0x5: {
                    // skip if vx == vy
                    spdlog::trace("5XY0");
                    // x index
                    const std::uint8_t x = (opcode & x_mask) >> 8;
                    // y index
                    const std::uint8_t y = (opcode & y_mask) >> 4;
                    // vx reg value
                    const std::uint8_t vx = _memory.v_reg(x);
                    // vy reg value
                    const std::uint8_t vy = _memory.v_reg(y);

                    if (vx == vy) {
                        _memory.move_pc();
                    }

                    spdlog::trace("\tvx: 0x{:x}", vx);
                    spdlog::trace("\tvy: 0x{:x}", vy);
                    _memory.move_pc();

                    break;
                }

                case 0x6: {
                    // set register to immediate value nn
                    const std::uint8_t x = (opcode & x_mask) >> 8;
                    const std::uint8_t nn = opcode & nn_mask;
                    spdlog::trace("6XNN");
                    spdlog::trace("\tx: 0x{:x}", x);
                    spdlog::trace("\tnn: 0x{:x}", nn);
                    _memory.v_reg(x, nn);
                    spdlog::trace("\tv{:x} set to {:d}", x, nn);
                    _memory.move_pc();
                    break;
                }

                case 0x7: {
                    // add immediate value nn to register vx
                    const std::uint8_t x = (opcode & x_mask) >> 8;
                    const std::uint8_t nn = opcode & nn_mask;
                    spdlog::trace("7XNN");
                    spdlog::trace("\tx: 0x{:x}", x);
                    spdlog::trace("\tnn: 0x{:x}", nn);

                    const std::uint16_t vx = _memory.v_reg(x);
                    spdlog::trace("\tcurrent reg val: 0x{:x}", vx);
                    _memory.v_reg(x, (vx + nn) % (UINT8_MAX + 1));
                    _memory.move_pc();
                    break;
                }

                case 0x8: {
                    std::uint8_t derivative = opcode & n_mask;
                    // x index
                    const std::uint8_t x = (opcode & x_mask) >> 8;
                    // y index
                    const std::uint8_t y = (opcode & y_mask) >> 4;
                    // vx reg value
                    const std::uint8_t vx = _memory.v_reg(x);
                    // vy reg value
                    const std::uint8_t vy = _memory.v_reg(y);

                    if (derivative == 0) {
                        spdlog::trace("0x8XY version 0");
                        _memory.v_reg(x, vy);
                    } else if (derivative == 0x1) {
                        spdlog::trace("0x8XY version 1");
                        _memory.v_reg(x, vx | vy);
                        _memory.v_reg(Memory::FLAG_REGISTER, 0);
                    } else if (derivative == 0x2) {
                        spdlog::trace("0x8XY version 2");
                        _memory.v_reg(x, vx & vy);
                        _memory.v_reg(Memory::FLAG_REGISTER, 0);
                    } else if (derivative == 0x3) {
                        spdlog::trace("0x8XY version 3");
                        _memory.v_reg(x, vx ^ vy);
                        _memory.v_reg(Memory::FLAG_REGISTER, 0);
                    } else if (derivative == 0x4) {
                        spdlog::trace("0x8XY version 4");
                        // only keep lower byte, if overflowed
                        _memory.v_reg(x, static_cast<std::uint8_t>(vx + vy));
                        if (vx + vy > UINT8_MAX) {
                            // vf carry enable
                            _memory.v_reg(Memory::FLAG_REGISTER, 1);
                        } else {
                            // vf no carry
                            _memory.v_reg(Memory::FLAG_REGISTER, 0);
                        }

                    } else if (derivative == 0x5) {
                        spdlog::trace("0x8XY version 5 (subtract)");
                        // only keep lower byte, if underflowed

                        _memory.v_reg(x, static_cast<std::uint8_t>(vx - vy));

                        spdlog::trace("\tsubtract: {:d} - {:d} = {:d}", vx, vy,
                                      _memory.v_reg(x));

                        if (vx - vy < 0) {
                            _memory.v_reg(Memory::FLAG_REGISTER, 0);
                        } else {
                            _memory.v_reg(Memory::FLAG_REGISTER, 1);
                        }

                    } else if (derivative == 0x6) {
                        spdlog::trace("0x8XY version 6");

                        // vy value to x index
                        _memory.v_reg(x, vy);
                        // shift vx right 1 bit
                        const std::uint8_t bit_mask = 0b00000001;
                        const std::uint8_t last_bit = vy & bit_mask;

                        // grab new vx again
                        const std::uint8_t new_vx = _memory.v_reg(x);

                        // shift vx right 1 bit, update index x
                        _memory.v_reg(x, new_vx >> 1);
                        // carry set, depending on value of bit shifted out
                        _memory.v_reg(Memory::FLAG_REGISTER, last_bit);

                    } else if (derivative == 0x7) {
                        spdlog::trace("0x8XY version 7");
                        // only keep lower byte, if underflowed
                        _memory.v_reg(x, static_cast<std::uint8_t>(vy - vx));
                        if (vy - vx < 0) {
                            _memory.v_reg(Memory::FLAG_REGISTER, 0);
                        } else {
                            _memory.v_reg(Memory::FLAG_REGISTER, 1);
                        }

                    } else if (derivative == 0xE) {
                        spdlog::trace("0x8XY version E");

                        // vy value to x index
                        _memory.v_reg(x, vy);
                        // grab new vx again
                        const std::uint8_t new_vx = _memory.v_reg(x);
                        // shift vx right 1 bit
                        const std::uint8_t bit_mask = 0b10000000;
                        const std::uint8_t last_bit = (new_vx & bit_mask) >> 7;

                        // spdlog::trace("vx: {:x}", vx);
                        std::uint8_t vx_left_shift =
                            static_cast<std::uint8_t>(new_vx << 1);
                        // spdlog::trace("LEFT: {:x}", vx_left_shift);

                        // shift vx left 1 bit, update index x
                        _memory.v_reg(x, vx_left_shift);
                        // carry set, depending on value of bit shifted out
                        _memory.v_reg(Memory::FLAG_REGISTER, last_bit);

                    } else {
                        throw std::runtime_error{"Bad 0x8XY? derivative."};
                    }

                    _memory.move_pc();
                    break;
                }

                case 0x9: {
                    // skip if vx != vy
                    spdlog::trace("9XY0");
                    // x index
                    const std::uint8_t x = (opcode & x_mask) >> 8;
                    // y index
                    const std::uint8_t y = (opcode & y_mask) >> 4;

                    // vx reg value
                    const std::uint8_t vx = _memory.v_reg(x);
                    // vy reg value
                    const std::uint8_t vy = _memory.v_reg(y);

                    if (vx != vy) {
                        _memory.move_pc();
                    }

                    spdlog::trace("\tx: 0x{:x}", x);
                    spdlog::trace("\ty: 0x{:x}", y);

                    spdlog::trace("\tvx: 0x{:x}", vx);
                    spdlog::trace("\tvy: 0x{:x}", vy);
                    _memory.move_pc();
                    break;
                }

                case 0xE: {
                    const std::uint8_t x = (opcode & x_mask) >> 8;
                    const std::uint8_t nn = opcode & nn_mask;
                    // vx reg value
                    const std::uint8_t vx = _memory.v_reg(x);

                    if (nn == 0x9E) {
                        spdlog::trace("0xEX 9E");
                        spdlog::trace("\tkey press check: {:x}", vx);

                        bool key_status =
                            _input.is_pressing(static_cast<Input::Keys>(vx));

                        if (key_status) {
                            // pressed, skip next instruction
                            _memory.move_pc();
                            spdlog::trace("\tpressed");
                        } else {
                            spdlog::trace("\tnot pressed");
                        }

                    } else if (nn == 0xA1) {
                        spdlog::trace("0xEX A1");
                        spdlog::trace("key press check: {:x}", vx);

                        bool key_status =
                            _input.is_pressing(static_cast<Input::Keys>(vx));

                        if (!key_status) {
                            // not pressed, skip next instruction
                            _memory.move_pc();
                        }

                    } else {
                        throw std::runtime_error{"Bad 0xEX?? instruction."};
                    }

                    _memory.move_pc();
                    break;
                }

                case 0xF: {
                    const std::uint8_t x = (opcode & x_mask) >> 8;
                    const std::uint8_t nn = opcode & nn_mask;
                    const std::uint16_t start = _memory.i_reg();

                    if (nn == 0x65) {
                        spdlog::trace("0xFX65");
                        // copy contiguous ram starting at i to registers [0, x]

                        for (int i = 0; i <= x; i++) {
                            const std::uint8_t& location =
                                _memory.ram(start + i);
                            _memory.v_reg(i, location);
                            //_memory.i_reg(start + i);
                        }
                        // TODO: make this quark optional
                        _memory.i_reg((start + 1 + x) & Memory::ADDRESS_MASK);

                    } else if (nn == 0x55) {
                        spdlog::trace("0xFX55");
                        // copy register values [0, x] to ram contiguous
                        // starting at i

                        for (int i = 0; i <= x; i++) {
                            std::uint8_t& location = _memory.ram(start + i);
                            location = _memory.v_reg(i);
                            //_memory.i_reg(start + i);
                        }
                        // TODO: make this quark optional
                        _memory.i_reg((start + 1 + x) & Memory::ADDRESS_MASK);

                    } else if (nn == 0x33) {
                        // binary to decimal conversion
                        spdlog::trace("0xFX33");
                        const std::uint8_t vx = _memory.v_reg(x);

                        // get digit of vx
                        const std::uint8_t digit[3] = {
                            static_cast<std::uint8_t>(vx / 100),
                            static_cast<std::uint8_t>((vx % 100) / 10),
                            static_cast<std::uint8_t>(vx % 10)};
                        // assign each digit to i contiguous
                        for (int i = 0; i < 3; i++) {
                            std::uint8_t& location = _memory.ram(start + i);
                            location = digit[i];
                        }

                    } else if (nn == 0x29) {
                        // load font
                        spdlog::trace("0xFX29");

                        const std::uint8_t font_offset = _memory.v_reg(x);
                        const std::uint16_t font_location =
                            static_cast<std::uint16_t>(
                                Memory::FONT_START +
                                font_offset * Memory::FONT_GLYPH_BYTES);

                        /*spdlog::warn("index: {:d}, font: {:d}, timer:
                           {:d}", font_offset, font_location,
                                         _memory.delay_timer());*/

                        _memory.i_reg(font_location);

                    } else if (nn == 0x1E) {
                        spdlog::trace("0xFX1E");

                        const std::uint8_t vx = _memory.v_reg(x);
                        const std::uint16_t i = _memory.i_reg();

                        const std::uint16_t sum = vx + i;

                        // WARNING: original COSMAC Chip didn't do this
                        // but some chip8 games rely on this
                        if (sum > Memory::ADDRESS_MASK) {
                            // outside the normal addressing range
                            _memory.v_reg(Memory::FLAG_REGISTER, 1);
                        }

                        // add vx to current it
                        _memory.i_reg(sum & Memory::ADDRESS_MASK);

                    } else if (nn == 0x07) {
                        // set vx to delay timer value
                        spdlog::trace("0xFX07");
                        const std::uint8_t dt = _memory.delay_timer();
                        _memory.v_reg(x, dt);

                    } else if (nn == 0x15) {
                        // set delay timer to vx
                        spdlog::trace("0xFX15");
                        // vx reg value
                        const std::uint8_t vx = _memory.v_reg(x);
                        _memory.delay_timer(vx);

                    } else if (nn == 0x18) {
                        spdlog::trace("0xFX18");

                        // vx reg value
                        const std::uint8_t vx = _memory.v_reg(x);
                        _memory.sound_timer(vx);

                    } else if (nn == 0x0A) {
                        // spdlog::info("0xFX 0A");

                        _input.get_pressed_key();  // updates key stage

                        if (_input.is_not_pressed() || !_input.is_released()) {
                            // no input or not released this cycle, repeat
                            // instruction
                            // spdlog::info("\tnot ready to increment");
                            _memory.move_back_pc();
                        } else {
                            // input released, assign to vx

                            Input::Keys released_key =
                                _input.released_key_value();
                            // spdlog::info("\treleased key: {:x}",
                            // (std::uint8_t) released_key);
                            _memory.v_reg(
                                x, static_cast<std::uint8_t>(released_key));
                            _input.reset_key_stage();
                            // spdlog::info("\tpressed + released");
                        }

                    } else {
                        throw std::runtime_error{"Bad 0xF??? instruction."};
                    }

                    _memory.move_pc();
                    break;
                }

                default:
                    throw std::runtime_error{
                        "Bad instruction during decode/execute!"};
            }
        } catch (const std::exception& e) {
            report(fmt::format("Broken ROM at 0x{:03x}, opcode 0x{:04x}: {}.",
                               _memory.pc(), instruction_set, e.what()));
        }
    }

    // empty when nothing has gone wrong
    const std::string& error_message() const { return _error_message; }

    // load_rom_to_ram, but a bad file is reported instead of thrown
    bool try_load_rom(const char* file_path) {
        try {
            load_rom_to_ram(file_path);
            return true;
        } catch (const std::exception& e) {
            report(fmt::format("Could not load ROM: {}", e.what()));
            return false;
        }
    }

    void load_rom_to_ram(const char* file_path) {
        spdlog::info("Loading into ram from rom.");
        _error_message.clear();
        if (this->_status == Chippie::State::ERROR) {
            // clear out error if running loading new rom
            this->_status = Chippie::State::RUNNING;
        }
        // load rom in binary
        std::ifstream rom{file_path, std::ios::binary};
        if (!rom.is_open()) {
            // error
            throw std::runtime_error{"Failed to open file."};
        }
        // file opened successfully
        rom.exceptions(std::ifstream::badbit);  // fail stream on error
        // get rom size, and reject it before touching the machine state
        const auto rom_size = std::filesystem::file_size(file_path);
        if (rom_size < Memory::MIN_ROM_SIZE ||
            rom_size > Memory::MAX_ROM_SIZE) {
            throw std::runtime_error{fmt::format(
                "ROM size must be {} to {} bytes, got {}.",
                Memory::MIN_ROM_SIZE, Memory::MAX_ROM_SIZE, rom_size)};
        }
        // clear pixel buffer
        _display.clear();
        // zero out registers for fresh start
        _memory.erase_memory(false);  // false since it'll be overwritten anyway
        // copy to into chippie ram
        rom.read(reinterpret_cast<char*>(_memory.get_ram_rom_start_location()),
                 static_cast<std::streamsize>(rom_size));
        // close rom file
        rom.close();
    }

    Display& display() { return _display; }
    const Display& display() const { return _display; }

    // for testing
    Memory& memory() { return _memory; }
    const Memory& memory() const { return _memory; }

    Input& input() { return _input; }
    const Input& input() const { return _input; }

    std::uint16_t get_instruction() const { return instruction_set; }

    std::uint8_t get_first_half() const { return first_half; }

    std::uint8_t get_second_half() const { return second_half; }

    bool is_draw_instruction() const {
        const std::uint8_t command_nibble = (instruction_set & 0xF000) >> 12;
        return instruction_set == 0x00E0 || command_nibble == 0xD;
    }

   private:
    static constexpr std::size_t SPRITE_WIDTH = 8;  // pixels per sprite row

    Display _display{1.0f, BLACK, RED};  // graphics helpers
    Memory _memory{};                    // internal chip8 memory
    Input _input{};
    std::uint16_t instruction_set;
    std::uint8_t first_half;
    std::uint8_t second_half;
    State _status = Chippie::State::RUNNING;  // Chippie core status

    std::string _error_message;

    // the one place a failure is recorded: log, screen and status
    void report(const std::string& message) {
        spdlog::error(message);
        _error_message = message;
        set_error();
    }

    void set_error() {
        // only Chippie can internally set error
        this->_status = Chippie::State::ERROR;
    }
};
