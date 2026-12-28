#pragma once

#include <raylib.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>

class Display {
   public:
    static constexpr std::size_t WIDTH = 64;
    static constexpr std::size_t HEIGHT = 32;
    using PixelBuffer = std::array<std::array<bool, WIDTH>, HEIGHT>;
    // when flicker-free, a pixel stays lit on screen until it has been off for
    // this many ticks
    static constexpr std::uint8_t HOLD_TICKS = 4;

    Display() = delete;
    Display(float mag, Color background, Color pixel)
        : magnifier(mag), background_color(background), pixel_color(pixel) {
        // draw the blank pixels on startup
        spdlog::trace("display: initializing...");
    }

    // render screen pixels, according to pixel buffer data
    void render(bool flicker_free) const {
        // ClearBackground(DARKGRAY);
        for (std::size_t i = 0; i < HEIGHT; i++) {
            for (std::size_t j = 0; j < WIDTH; j++) {
                draw_block(j, i,
                           is_lit(j, i, flicker_free) ? pixel_color
                                                      : background_color);
            }
        }
    }

    // whether render() shows the pixel at column x, row y as on
    bool is_lit(std::size_t x, std::size_t y, bool flicker_free) const {
        return pixel_buffer[y][x] || (flicker_free && hold_ticks[y][x] > 0);
    }

    // call once per 60 Hz tick, to track which pixels were lit recently
    void update_hold() {
        for (std::size_t i = 0; i < HEIGHT; i++) {
            for (std::size_t j = 0; j < WIDTH; j++) {
                if (pixel_buffer[i][j]) {
                    hold_ticks[i][j] = HOLD_TICKS;
                } else if (hold_ticks[i][j] > 0) {
                    hold_ticks[i][j]--;
                }
            }
        }
    }

    // forget recently lit pixels, so that they don't carry over to a new ROM
    void reset_hold() { hold_ticks = {}; }

    // for testing
    void render_pixel(int x, int y, bool is_on) const {
        if (x < 0 || x >= static_cast<int>(WIDTH)) {
            throw std::runtime_error{"Pixel x out of range."};
        }
        if (y < 0 || y >= static_cast<int>(HEIGHT)) {
            throw std::runtime_error{"Pixel y out of range."};
        }

        Color color = is_on ? pixel_color : background_color;

        // spdlog::info("rendering pixel: ({:d},{:d}), color: {:d}", x, y, a);

        draw_block(static_cast<std::size_t>(x), static_cast<std::size_t>(y),
                   color);
    }

    // clear entire screen
    void clear() {
        // if(!timer.is_timer_done()) return
        for (auto& row : pixel_buffer) {
            std::fill(row.begin(), row.end(), false);
        }
        /*
        DrawRectangle(width_offset,
                      height_offset,
                      (64 * pixel_width) + (padding * 64 - 1),
                      (32 * pixel_height) + (padding * 32 - 1),
                      background_color);*/
        // timer.start_timer();
    }

    PixelBuffer& pixels() { return pixel_buffer; }
    const PixelBuffer& pixels() const { return pixel_buffer; }

    // size of the area render() draws into
    int width_pixels() const {
        return static_cast<int>(pixel_width) * static_cast<int>(WIDTH);
    }
    int height_pixels() const {
        return static_cast<int>(pixel_height) * static_cast<int>(HEIGHT);
    }

   private:
    // draw the screen block at column x, row y
    void draw_block(std::size_t x, std::size_t y, Color color) const {
        const float column = static_cast<float>(x);
        const float row = static_cast<float>(y);
        DrawRectangle(static_cast<int>(static_cast<float>(width_offset) +
                                       pixel_width * column +
                                       static_cast<float>(padding) * column),
                      static_cast<int>(static_cast<float>(height_offset) +
                                       pixel_height * row +
                                       static_cast<float>(padding) * row),
                      static_cast<int>(pixel_width),
                      static_cast<int>(pixel_height), color);
    }

    float magnifier = 1.0f;  // scaling

    const int padding = 0;  // spacing between pixel blocks

    const int height_offset = 0;
    const int width_offset = 0;

    const float pixel_height = 10 * magnifier;
    const float pixel_width = 10 * magnifier;

    PixelBuffer pixel_buffer{};  // HEIGHT rows, WIDTH cols
    // ticks left for which each pixel is still shown when flicker-free
    std::array<std::array<std::uint8_t, WIDTH>, HEIGHT> hold_ticks{};

    const Color background_color;
    const Color pixel_color;
};
