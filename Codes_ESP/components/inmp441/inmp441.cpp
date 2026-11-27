#include "inmp441.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "driver/i2s_std.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "sdkconfig.h"

namespace va {

namespace {
constexpr const char *TAG = "inmp441";
constexpr float kDcPole = 0.992f;  // ~20 Hz high-pass at 16 kHz
}  // namespace

MicConfig MicConfig::from_kconfig()
{
    MicConfig c;
    c.sck_gpio   = CONFIG_VA_I2S_SCK_GPIO;
    c.ws_gpio    = CONFIG_VA_I2S_WS_GPIO;
    c.sd_gpio    = CONFIG_VA_I2S_SD_GPIO;
    c.gain_shift = CONFIG_VA_MIC_GAIN_SHIFT;
#if CONFIG_VA_DUAL_MIC
    c.dual = true;
#endif
#if CONFIG_VA_MIC_LR_HIGH
    c.lr_high = true;
#endif
#if CONFIG_VA_SWAP_MICS
    c.swap = true;
#endif
#if CONFIG_VA_PRINT_MIC_LEVELS
    c.print_levels = true;
#endif
    return c;
}

Inmp441::Inmp441(const MicConfig &cfg) : cfg_(cfg)
{
    // Top 24 bits of each slot are the sample; scale to 16-bit for the chosen gain.
    scale_ = 1.0f / static_cast<float>(1 << (std::clamp(cfg_.gain_shift, 8, 24) - 8));
}

Inmp441::~Inmp441()
{
    if (rx_) {
        i2s_channel_disable(rx_);
        i2s_del_channel(rx_);
    }
}

esp_err_t Inmp441::begin()
{
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num  = 6;
    chan_cfg.dma_frame_num = 256;
    ESP_RETURN_ON_ERROR(i2s_new_channel(&chan_cfg, nullptr, &rx_), TAG, "i2s_new_channel");

    // INMP441: 24-bit, MSB first, 32-bit slots, Philips timing.
    i2s_std_config_t std_cfg = {};
    std_cfg.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(static_cast<uint32_t>(cfg_.sample_rate));
    if (cfg_.dual) {
        std_cfg.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO);
        std_cfg.slot_cfg.slot_mask = I2S_STD_SLOT_BOTH;
    } else {
        std_cfg.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO);
        std_cfg.slot_cfg.slot_mask = cfg_.lr_high ? I2S_STD_SLOT_RIGHT : I2S_STD_SLOT_LEFT;
    }
    std_cfg.gpio_cfg.mclk = I2S_GPIO_UNUSED;
    std_cfg.gpio_cfg.bclk = static_cast<gpio_num_t>(cfg_.sck_gpio);
    std_cfg.gpio_cfg.ws   = static_cast<gpio_num_t>(cfg_.ws_gpio);
    std_cfg.gpio_cfg.dout = I2S_GPIO_UNUSED;
    std_cfg.gpio_cfg.din  = static_cast<gpio_num_t>(cfg_.sd_gpio);

    ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(rx_, &std_cfg), TAG, "init_std_mode");
    ESP_RETURN_ON_ERROR(i2s_channel_enable(rx_), TAG, "enable");

    ESP_LOGI(TAG, "ready: SCK=%d WS=%d SD=%d, %d Hz, %d mic(s), gain shift %d",
             cfg_.sck_gpio, cfg_.ws_gpio, cfg_.sd_gpio, cfg_.sample_rate, channels(), cfg_.gain_shift);
    return ESP_OK;
}

int16_t Inmp441::process(int32_t raw, Channel &ch)
{
    const float x = static_cast<float>(raw >> 8) * scale_;

    // DC blocker: y[n] = x[n] - x[n-1] + a * y[n-1]
    const float y = x - ch.hp_x1 + kDcPole * ch.hp_y1;
    ch.hp_x1 = x;
    ch.hp_y1 = y;

    long v = std::lrintf(y);
    const bool clipped = v > INT16_MAX || v < INT16_MIN;
    v = std::clamp<long>(v, INT16_MIN, INT16_MAX);

    if (cfg_.print_levels) {
        ch.sum_in += x;
        ch.sum_sq += static_cast<double>(v) * v;
        ch.peak = std::max(ch.peak, static_cast<int>(std::labs(v)));
        ch.clipped += clipped;
    }
    return static_cast<int16_t>(v);
}

void Inmp441::maybe_print_levels()
{
    const int64_t now = esp_timer_get_time();
    if (now - meter_last_us_ < 1000000 || meter_frames_ == 0) return;

    for (int c = 0; c < channels(); c++) {
        Channel &ch = ch_[c];
        ESP_LOGI(TAG, "mic%d  rms %5d  peak %5d  clipped %4d  dc-offset %6d", c,
                 static_cast<int>(std::sqrt(ch.sum_sq / meter_frames_)), ch.peak, ch.clipped,
                 static_cast<int>(ch.sum_in / meter_frames_));
        if (ch.peak == 0) {
            ESP_LOGW(TAG, "mic%d reads pure zero -> check its L/R pin, SD, SCK/WS and power", c);
        }
        ch.sum_sq = ch.sum_in = 0.0;
        ch.peak = ch.clipped = 0;
    }
    meter_frames_ = 0;
    meter_last_us_ = now;
}

esp_err_t Inmp441::read(int16_t *out, size_t frames)
{
    if (!rx_) return ESP_ERR_INVALID_STATE;

    const size_t samples = frames * channels();
    if (raw_.size() < samples) raw_.resize(samples);

    const size_t want = samples * sizeof(int32_t);
    size_t got = 0;
    auto *dst = reinterpret_cast<uint8_t *>(raw_.data());
    while (got < want) {
        size_t n = 0;
        ESP_RETURN_ON_ERROR(i2s_channel_read(rx_, dst + got, want - got, &n, portMAX_DELAY), TAG, "read");
        got += n;
    }

    if (cfg_.dual) {
        const int a = cfg_.swap ? 1 : 0;  // which slot becomes output channel 0
        for (size_t i = 0; i < frames; i++) {
            out[i * 2 + 0] = process(raw_[i * 2 + a], ch_[0]);
            out[i * 2 + 1] = process(raw_[i * 2 + (1 - a)], ch_[1]);
        }
    } else {
        for (size_t i = 0; i < frames; i++) {
            out[i] = process(raw_[i], ch_[0]);
        }
    }

    if (cfg_.print_levels) {
        meter_frames_ += frames;
        maybe_print_levels();
    }
    return ESP_OK;
}

}  // namespace va
