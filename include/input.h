#pragma once

#include <raylib.h>
#include <spdlog/fmt/fmt.h>
#include <spdlog/spdlog.h>

#include <map>
#include <stdexcept>

class Input {
   public:
    // key enum (must remap to raylib)
    enum class Keys {
        ZERO,
        ONE,
        TWO,
        THREE,
        FOUR,
        FIVE,
        SIX,
        SEVEN,
        EIGHT,
        NINE,
        A,
        B,
        C,
        D,
        E,
        F,
        NONE
    };

    // return the status of the supplied keypad
    // used by EX?? input instructions
    bool is_pressing(Keys key) const {
        if (key >= Keys::NONE) {
            throw std::runtime_error{
                fmt::format("Key enum out of range {} (are you using "
                            "key raylib values?).",
                            static_cast<int>(key))};
        }
        return IsKeyDown(key_map.at(static_cast<int>(key)));
    }

    Keys get_pressed_key() {
        // consumes pressed key from queue
        // subsequent calls will be blank (even if pressing)
        int raylib_key = GetKeyPressed();

        Keys key = Keys::NONE;

        for (const auto& [index_key, value_raylib] : key_map) {
            if (value_raylib == raylib_key) {
                // raylib -> Keys mapping match found
                key = static_cast<Keys>(index_key);

                if (key == Keys::NONE) {
                    // key is either not pressed at all, or pressed but not
                    // released
                    if (key_stage == 1) {
                        // key is held
                        if (IsKeyUp(
                                key_map.at(static_cast<int>(released_key)))) {
                            // key is released, move to last stage
                            key_stage = 2;
                        }
                    }
                } else {
                    // key is pressed
                    key_stage = 1;
                    released_key = key;
                }
            }
        }
        return key;
    }

    int get_key_stage() const { return key_stage; }

    Keys released_key_value() const { return released_key; }

    bool is_not_pressed() const { return key_stage == 0; }

    bool is_released() const { return key_stage == 2; }

    void reset_key_stage() {
        key_stage = 0;
        released_key = Keys::NONE;
    }

   private:
    // remap 0-15 to raylib key values
    // remap the second value for each entry to remap as needed
    std::map<int, int> key_map = {
        {static_cast<int>(Keys::ONE), KEY_ONE},
        {static_cast<int>(Keys::TWO), KEY_TWO},
        {static_cast<int>(Keys::THREE), KEY_THREE},
        {static_cast<int>(Keys::C), KEY_FOUR},
        {static_cast<int>(Keys::FOUR), KEY_Q},
        {static_cast<int>(Keys::FIVE), KEY_W},
        {static_cast<int>(Keys::SIX), KEY_E},
        {static_cast<int>(Keys::D), KEY_R},
        {static_cast<int>(Keys::SEVEN), KEY_A},
        {static_cast<int>(Keys::EIGHT), KEY_S},
        {static_cast<int>(Keys::NINE), KEY_D},
        {static_cast<int>(Keys::E), KEY_F},
        {static_cast<int>(Keys::A), KEY_Z},
        {static_cast<int>(Keys::ZERO), KEY_X},
        {static_cast<int>(Keys::B), KEY_C},
        {static_cast<int>(Keys::F), KEY_V},
        {16, KEY_NULL}  // no press
    };

    Keys released_key = Keys::NONE;
    // 0: not pressed
    // 1: pressing
    // 2: released
    int key_stage = 0;
};
