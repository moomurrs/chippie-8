#include <raylib.h>
#include <spdlog/fmt/fmt.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <random>
#include <stdexcept>

class Memory {
   public:
    static constexpr std::size_t RAM_SIZE = 4096;
    static constexpr std::size_t ROM_START = 0x200;
    static constexpr std::size_t FONT_START = 0x050;
    static constexpr std::size_t FONT_GLYPH_BYTES =
        5;  // one character, 8x5 pixels
    static constexpr std::size_t REGISTER_COUNT = 16;
    static constexpr std::size_t STACK_DEPTH = 16;
    static constexpr int FLAG_REGISTER = 0xF;  // VF
    static constexpr int INSTRUCTION_BYTES = 2;
    static constexpr int ADDRESS_MASK = 0x0FFF;  // 12-bit addresses
    /* a ROM holds at least one 2-byte opcode and must fit in RAM */
    static constexpr std::size_t MIN_ROM_SIZE = 2;
    static constexpr std::size_t MAX_ROM_SIZE = RAM_SIZE - ROM_START;  // 3584

    /* built-in sprites for the characters 0-F */
    static constexpr std::array<std::uint8_t, 16 * FONT_GLYPH_BYTES> FONT{
        0xF0, 0x90, 0x90, 0x90, 0xF0,  // 0
        0x20, 0x60, 0x20, 0x20, 0x70,  // 1
        0xF0, 0x10, 0xF0, 0x80, 0xF0,  // 2
        0xF0, 0x10, 0xF0, 0x10, 0xF0,  // 3
        0x90, 0x90, 0xF0, 0x10, 0x10,  // 4
        0xF0, 0x80, 0xF0, 0x10, 0xF0,  // 5
        0xF0, 0x80, 0xF0, 0x90, 0xF0,  // 6
        0xF0, 0x10, 0x20, 0x40, 0x40,  // 7
        0xF0, 0x90, 0xF0, 0x90, 0xF0,  // 8
        0xF0, 0x90, 0xF0, 0x10, 0xF0,  // 9
        0xF0, 0x90, 0xF0, 0x90, 0x90,  // A
        0xE0, 0x90, 0xE0, 0x90, 0xE0,  // B
        0xF0, 0x80, 0x80, 0x80, 0xF0,  // C
        0xE0, 0x90, 0x90, 0x90, 0xE0,  // D
        0xF0, 0x80, 0xF0, 0x80, 0xF0,  // E
        0xF0, 0x80, 0xF0, 0x80, 0x80   // F
    };

    /* return the start address of where rom begins
     * which is 0x200 (or item index 512) */
    std::uint8_t* get_ram_rom_start_location() {
        return &ram_memory[ROM_START];
    }

    /* zero out all registers
       ram erased only if flagged  */
    void erase_memory(bool erase_ram) {
        spdlog::trace("erasing memory");
        program_counter = ROM_START;
        index_register = 0;
        stack_pointer = 0;
        delay_timer_count = 0;
        sound_timer_count = 0;
        stack.fill(0);
        vregisters.fill(0);
        // only manually erase ram when flagged
        if (erase_ram) {
            spdlog::trace("|___erasing memory");
            ram_memory.fill(0);
        }
    }

    // seed random generator on creation
    Memory()
        : random_generator(
              static_cast<std::mt19937::result_type>(time(nullptr))) {
        std::copy(FONT.begin(), FONT.end(), ram_memory.begin() + FONT_START);
        InitAudioDevice();
        beep = make_beep();
    }

    /* 0.1 s square wave at 441 Hz, so there is no sound file to ship */
    static Sound make_beep() {
        constexpr unsigned int SAMPLE_RATE = 44100;
        constexpr std::size_t PERIOD = SAMPLE_RATE / 441;  // samples per cycle
        constexpr std::int16_t VOLUME = 6000;              // at most 32767

        std::array<std::int16_t, PERIOD * 44> samples{};
        for (std::size_t i = 0; i < samples.size(); i++) {
            samples[i] = (i % PERIOD < PERIOD / 2)
                             ? VOLUME
                             : static_cast<std::int16_t>(-VOLUME);
        }

        // frames, sample rate, bits per sample, channels, data
        const Wave wave{static_cast<unsigned int>(samples.size()), SAMPLE_RATE,
                        16, 1, samples.data()};
        return LoadSoundFromWave(wave);  // copies the samples
    }

    ~Memory() {
        UnloadSound(beep);
        CloseAudioDevice();
    }

    std::uint16_t pc() const { return program_counter; }

    void pc(std::int32_t new_pc) {
        if (new_pc < 0 || new_pc > 65535) {
            throw std::runtime_error{
                fmt::format("New pc outside range {:d}.", new_pc)};
        }
        // spdlog::info("SETTING: old pc: {:d}, new pc: {:d}", program_counter,
        // new_pc);
        program_counter = static_cast<std::uint16_t>(new_pc);
    }

    std::uint16_t i_reg() const { return index_register; }

    void i_reg(std::int32_t ireg) {
        if (ireg < 0 || ireg > ADDRESS_MASK) {
            throw std::runtime_error{
                fmt::format("New index reg outside range {:d}.", ireg)};
        }
        // spdlog::info("SETTING: old i: {:d}, new i: {:d}", index_register,
        // ireg);
        index_register = static_cast<std::uint16_t>(ireg);
    }

    std::uint8_t sp() const { return stack_pointer; }

    void sp(std::int32_t new_sp) {
        if (new_sp < 0 || new_sp > 255) {
            throw std::runtime_error{
                fmt::format("New sp outside range {:d}.", new_sp)};
        }
        spdlog::trace("\told sp: {:d}, new sp: {:d}", stack_pointer, new_sp);
        stack_pointer = static_cast<std::uint8_t>(new_sp);
    }

    std::uint8_t delay_timer() const { return delay_timer_count; }

    void delay_timer(int new_time) {
        if (new_time < 0 || new_time > 255) {
            throw std::runtime_error{
                fmt::format("New delay timer outside range {:d}.", new_time)};
        }
        delay_timer_count = static_cast<std::uint8_t>(new_time);
    }

    std::uint8_t sound_timer() const { return sound_timer_count; }

    void sound_timer(int new_time) {
        if (new_time < 0 || new_time > 255) {
            throw std::runtime_error{
                fmt::format("New sound timer outside range {:d}.", new_time)};
        }

        if (new_time > 0) {
            // TODO: play beep
            spdlog::trace("playing beep");
        } else {
            // stop beep
            spdlog::trace("stopping beep");
        }

        sound_timer_count = static_cast<std::uint8_t>(new_time);
    }

    void play_sound() {
        if (!IsSoundPlaying(beep)) {
            PlaySound(beep);
        }
    }

    void move_pc() {
        // spdlog::info("\tincrement: old pc: {:d}, new pc: {:d}",
        // program_counter, program_counter + 2);
        program_counter =
            static_cast<std::uint16_t>(program_counter + INSTRUCTION_BYTES);
    }

    void move_back_pc() {
        // spdlog::info("\tincrement back: old pc: {:d}, new pc: {:d}",
        // program_counter, program_counter - 2);
        program_counter =
            static_cast<std::uint16_t>(program_counter - INSTRUCTION_BYTES);
    }

    std::uint8_t v_reg(std::int32_t index) const {
        if (index < 0 || index >= static_cast<std::int32_t>(REGISTER_COUNT)) {
            throw std::runtime_error{
                fmt::format("Bad vregister get index {:d}.", index)};
        }
        return vregisters.at(static_cast<std::size_t>(index));
    }

    void v_reg(std::int32_t index, std::int32_t value) {
        if (index < 0 || index >= static_cast<std::int32_t>(REGISTER_COUNT)) {
            throw std::runtime_error{
                fmt::format("Bad vregister set index {:d}.", index)};
        }
        if (value < 0 || value > 255) {
            throw std::runtime_error{
                fmt::format("Bad vregister set value {:d}.", value)};
        }
        vregisters.at(static_cast<std::size_t>(index)) =
            static_cast<std::uint8_t>(value);
    }

    std::uint16_t stack_layer(std::int32_t index) const {
        if (index < 0 || index >= static_cast<std::int32_t>(STACK_DEPTH)) {
            throw std::runtime_error{
                fmt::format("Bad stack depth index {:d}.", index)};
        }
        return stack.at(static_cast<std::size_t>(index));
    }

    void stack_layer(std::int32_t index, std::int32_t value) {
        if (index < 0 || index >= static_cast<std::int32_t>(STACK_DEPTH)) {
            throw std::runtime_error{
                fmt::format("Bad stack depth index {:d}.", index)};
        }
        if (value < 0 || value > 65535) {
            throw std::runtime_error{
                fmt::format("Bad stack set value {:d}. ", value)};
        }
        stack.at(static_cast<std::size_t>(index)) =
            static_cast<std::uint16_t>(value);
    }

    std::uint8_t random_number() {
        return static_cast<std::uint8_t>(random_generator() % (UINT8_MAX + 1));
    }

    std::uint8_t& ram(std::int32_t index) {
        if (index < 0 || index >= static_cast<std::int32_t>(RAM_SIZE)) {
            throw std::runtime_error{
                fmt::format("Bad ram get index {:d}.", index)};
        }
        return ram_memory.at(static_cast<std::size_t>(index));
    }

    std::uint8_t& font_byte(std::int32_t index) {
        if (index < 0 || index >= static_cast<std::int32_t>(FONT.size())) {
            throw std::runtime_error{
                fmt::format("Bad font get index {:d}.", index)};
        }
        return ram(static_cast<std::int32_t>(FONT_START) + index);
    }

   private:
    /* ram address space is 0x000 - 0xFFF
       0x000 - 0x1FF: not used
       0x050 - 0x0A0: storage space for built-in characters 0-F
       0x200 - 0xFFF: instructions from ROM, after ROM is free to use */

    std::array<std::uint8_t, RAM_SIZE> ram_memory{};

    /* opcodes are 2 bytes long but we can only address
       1 bytes at a time from memory. So, to make a complete opcode,
       grab a byte from PC, then PC+1 to make a full opcode.
       Make sure to increment the PC by 2. */

    std::uint16_t program_counter =
        ROM_START;  // points to the next instruction to be executed
    std::uint16_t index_register =
        0;  // store memory address for in-use operations
    std::array<std::uint16_t, STACK_DEPTH>
        stack{};  // stack is 16 layers deep, keeping track of new and old PC
    std::uint8_t stack_pointer = 0;
    std::uint8_t delay_timer_count = 0;  // decremented 60 times per sec until 0
    std::uint8_t sound_timer_count = 0;  //
    /* general purpose variable registers */
    std::array<std::uint8_t, REGISTER_COUNT> vregisters{};

    std::mt19937 random_generator;

    Sound beep;

    /* get byte value from rom with offset (for testing) */
    const std::uint8_t* _get_rom_offset(std::uint32_t offset) const {
        return &ram_memory[ROM_START + offset];
    }

    // for testing
    const std::uint8_t* ram_offset(std::uint32_t offset) const {
        return &ram_memory[offset];
    }
};
