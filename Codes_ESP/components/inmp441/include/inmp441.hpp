#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "driver/i2s_types.h"
#include "esp_err.h"

namespace va {

struct MicConfig {
    int  sck_gpio     = 5;
    int  ws_gpio      = 4;
    int  sd_gpio      = 6;
    int  sample_rate  = 16000;  // ESP-SR expects 16 kHz
    bool dual         = false;  // two mics on one bus (L/R=GND + L/R=3V3)
    bool lr_high      = false;  // single mic: L/R tied to 3V3 (right slot)
    bool swap         = false;  // dual: swap the two channels
    int  gain_shift   = 16;     // 16 = unity; each step lower = +6 dB
    bool print_levels = false;  // log rms/peak/clipping/DC once per second

    /** Build a config from menuconfig > "Microphone (INMP441)". */
    static MicConfig from_kconfig();
};

/**
 * One or two INMP441 I2S MEMS microphones.
 * Output is 16-bit PCM with the DC offset removed (one-pole high-pass, ~20 Hz).
 */
class Inmp441 {
public:
    explicit Inmp441(const MicConfig &cfg = MicConfig::from_kconfig());
    ~Inmp441();

    Inmp441(const Inmp441 &) = delete;
    Inmp441 &operator=(const Inmp441 &) = delete;

    esp_err_t begin();

    /**
     * Blocking read of `frames` frames. `out` must hold frames * channels() samples;
     * with two mics the samples are interleaved: mic0, mic1, mic0, ...
     */
    esp_err_t read(int16_t *out, size_t frames);

    int channels() const { return cfg_.dual ? 2 : 1; }
    int sample_rate() const { return cfg_.sample_rate; }

    /** ESP-SR AFE input format string for this mic setup ("M" or "MM"). */
    const char *afe_format() const { return cfg_.dual ? "MM" : "M"; }

private:
    struct Channel {
        float  hp_x1 = 0.0f, hp_y1 = 0.0f;  // DC-blocker state
        double sum_sq = 0.0, sum_in = 0.0;  // level-meter accumulators
        int    peak = 0, clipped = 0;
    };

    int16_t process(int32_t raw, Channel &ch);
    void    maybe_print_levels();

    MicConfig              cfg_;
    i2s_chan_handle_t      rx_ = nullptr;
    std::vector<int32_t>   raw_;
    std::array<Channel, 2> ch_{};
    float                  scale_ = 1.0f;
    size_t                 meter_frames_ = 0;
    int64_t                meter_last_us_ = 0;
};

}  // namespace va
