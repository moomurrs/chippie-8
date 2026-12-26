#pragma once

#include <raylib.h>

#include <array>
#include <cstddef>
#include <cstdint>

/* Owns the audio device and the beep sound. Not copyable (or movable), so
 * the sound is unloaded exactly once. */
class Beeper {
   public:
    Beeper() {
        InitAudioDevice();
        beep = make_beep();
    }

    ~Beeper() {
        UnloadSound(beep);
        CloseAudioDevice();
    }

    Beeper(const Beeper&) = delete;
    Beeper& operator=(const Beeper&) = delete;

    // does nothing while the beep is already playing
    void play() {
        if (!IsSoundPlaying(beep)) {
            PlaySound(beep);
        }
    }

   private:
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

    Sound beep{};
};
