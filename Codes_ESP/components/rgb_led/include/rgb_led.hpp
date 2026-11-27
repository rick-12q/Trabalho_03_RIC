#pragma once

#include <cstdint>

#include "esp_err.h"

struct led_strip_t;  // from led_strip (kept out of this header on purpose)

namespace va {

/** Single addressable WS2812 RGB LED, e.g. the one on ESP32-S3 DevKits. */
class RgbLed {
public:
    enum class Color { Off, Red, Green, Blue, White, Yellow, Cyan, Magenta };

    /** Defaults come from menuconfig > "RGB LED (WS2812)". */
    RgbLed();
    RgbLed(int gpio, uint8_t brightness);
    ~RgbLed();

    RgbLed(const RgbLed &) = delete;
    RgbLed &operator=(const RgbLed &) = delete;

    esp_err_t begin();

    /** Named color at the configured brightness. */
    void set(Color color);
    /** Raw color, 0-255 per channel (brightness not applied). */
    void set(uint8_t r, uint8_t g, uint8_t b);
    void off() { set(Color::Off); }

    void    set_brightness(uint8_t b) { brightness_ = b; }
    Color   color() const { return color_; }

    static const char *name(Color c);

private:
    int          gpio_;
    uint8_t      brightness_;
    Color        color_ = Color::Off;
    led_strip_t *strip_ = nullptr;
};

}  // namespace va
