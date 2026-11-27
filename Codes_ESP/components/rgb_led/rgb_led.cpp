#include "rgb_led.hpp"

#include "esp_log.h"
#include "led_strip.h"
#include "sdkconfig.h"

namespace va {

namespace {
constexpr const char *TAG = "rgb_led";
}

RgbLed::RgbLed() : RgbLed(CONFIG_VA_RGB_LED_GPIO, CONFIG_VA_RGB_LED_BRIGHTNESS) {}

RgbLed::RgbLed(int gpio, uint8_t brightness) : gpio_(gpio), brightness_(brightness) {}

RgbLed::~RgbLed()
{
    if (strip_) led_strip_del(strip_);
}

esp_err_t RgbLed::begin()
{
    led_strip_config_t strip_cfg = {};
    strip_cfg.strip_gpio_num = gpio_;
    strip_cfg.max_leds       = 1;
    strip_cfg.led_model      = LED_MODEL_WS2812;  // color format left at default (GRB)

    led_strip_rmt_config_t rmt_cfg = {};
    rmt_cfg.clk_src       = RMT_CLK_SRC_DEFAULT;
    rmt_cfg.resolution_hz = 10 * 1000 * 1000;     // 10 MHz

    esp_err_t err = led_strip_new_rmt_device(&strip_cfg, &rmt_cfg, &strip_);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "init failed on GPIO %d: %s", gpio_, esp_err_to_name(err));
        strip_ = nullptr;
        return err;
    }
    led_strip_clear(strip_);
    ESP_LOGI(TAG, "ready on GPIO %d, brightness %d", gpio_, brightness_);
    return ESP_OK;
}

void RgbLed::set(uint8_t r, uint8_t g, uint8_t b)
{
    if (!strip_) return;
    if (r == 0 && g == 0 && b == 0) {
        led_strip_clear(strip_);
        return;
    }
    led_strip_set_pixel(strip_, 0, r, g, b);
    led_strip_refresh(strip_);
}

void RgbLed::set(Color c)
{
    const uint8_t v = brightness_;
    color_ = c;
    switch (c) {
    case Color::Off:     set(0, 0, 0); break;
    case Color::Red:     set(v, 0, 0); break;
    case Color::Green:   set(0, v, 0); break;
    case Color::Blue:    set(0, 0, v); break;
    case Color::White:   set(v, v, v); break;
    case Color::Yellow:  set(v, v, 0); break;
    case Color::Cyan:    set(0, v, v); break;
    case Color::Magenta: set(v, 0, v); break;
    }
}

const char *RgbLed::name(Color c)
{
    switch (c) {
    case Color::Off:     return "OFF";
    case Color::Red:     return "RED";
    case Color::Green:   return "GREEN";
    case Color::Blue:    return "BLUE";
    case Color::White:   return "WHITE";
    case Color::Yellow:  return "YELLOW";
    case Color::Cyan:    return "CYAN";
    case Color::Magenta: return "MAGENTA";
    }
    return "?";
}

}  // namespace va
