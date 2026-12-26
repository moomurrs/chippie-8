#pragma once

#include <raylib.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <stdexcept>

class Display {
   public:
    static constexpr std::size_t WIDTH = 64;
    static constexpr std::size_t HEIGHT = 32;
    using PixelBuffer = std::array<std::array<bool, WIDTH>, HEIGHT>;

    Display() = delete;
    Display(float mag, Color background, Color pixel)
        : magnifier(mag), background_color(background), pixel_color(pixel) {
        // draw the blank pixels on startup
        spdlog::trace("display: initializing...");
    }

    // render screen pixels, according to pixel buffer data
    void render() const {
        // ClearBackground(DARKGRAY);
        for (std::size_t i = 0; i < HEIGHT; i++) {
            for (std::size_t j = 0; j < WIDTH; j++) {
                draw_block(j, i,
                           pixel_buffer[i][j] ? pixel_color : background_color);
            }
        }
    }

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

    // get bottom of pixel of screen
    int bottom_pixel(int offset) const {
        constexpr int rows = static_cast<int>(HEIGHT);
        return static_cast<int>(static_cast<float>(height_offset) +
                                pixel_height * static_cast<float>(rows) +
                                static_cast<float>(padding * rows + offset));
    }

    // get left most pixel side of screen
    int left_pixel(int offset) const { return offset; }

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

    const int height_offset = 20;
    const int width_offset = 20;

    const float pixel_height = 10 * magnifier;
    const float pixel_width = 10 * magnifier;

    PixelBuffer pixel_buffer{};  // HEIGHT rows, WIDTH cols

    const Color background_color;
    const Color pixel_color;
};
