#include "app_commands.hpp"

#include <ctime>

#include "esp_log.h"

namespace {

constexpr const char *TAG = "cmd";

struct Phrase {
    Cmd         id;
    const char *text;
};

/*
 * Phrase table. MultiNet7 (English) turns plain lowercase text into phonemes at boot.
 *   - 2 to 6 words per phrase, avoid phrases that sound alike
 *   - add synonyms by reusing the same ID
 *   - max ~200 phrases
 */
constexpr Phrase kPhrases[] = {
    {Cmd::LightOn,     "turn on the light"},
    {Cmd::LightOn,     "switch on the light"},
    {Cmd::LightOff,    "turn off the light"},
    {Cmd::LightOff,    "switch off the light"},
    {Cmd::LightToggle, "toggle the light"},
    {Cmd::WhatTime,    "what time is it"},
    {Cmd::Stop,        "stop"},
    {Cmd::Stop,        "never mind"},

    // On-board RGB LED: "led" said as a word, plus spelled out "L E D".
    {Cmd::LedOff,      "led off"},
    {Cmd::LedOff,      "l e d off"},
    {Cmd::LedOff,      "turn off the led"},
    {Cmd::LedRed,      "led red"},
    {Cmd::LedRed,      "l e d red"},
    {Cmd::LedGreen,    "led green"},
    {Cmd::LedGreen,    "l e d green"},
    {Cmd::LedBlue,     "led blue"},
    {Cmd::LedBlue,     "l e d blue"},
};

void set_rgb(va::RgbLed &rgb, va::RgbLed::Color c)
{
    rgb.set(c);
    ESP_LOGI(TAG, "RGB LED -> %s", va::RgbLed::name(c));
}

}  // namespace

void register_commands(va::VoiceEngine &engine)
{
    for (const auto &p : kPhrases) {
        engine.add_command(static_cast<int>(p.id), p.text);
    }
}

void handle_command(Devices &dev, Cmd cmd)
{
    using Color = va::RgbLed::Color;

    switch (cmd) {
    case Cmd::LightOn:
        dev.light.set(true);
        ESP_LOGI(TAG, "light -> ON");
        break;
    case Cmd::LightOff:
        dev.light.set(false);
        ESP_LOGI(TAG, "light -> OFF");
        break;
    case Cmd::LightToggle:
        dev.light.toggle();
        ESP_LOGI(TAG, "light -> %s", dev.light.is_on() ? "ON" : "OFF");
        break;
    case Cmd::WhatTime: {
        // Real time needs Wi-Fi + SNTP; until then this is time since boot.
        std::time_t now = std::time(nullptr);
        std::tm t{};
        localtime_r(&now, &t);
        ESP_LOGI(TAG, "time: %02d:%02d:%02d", t.tm_hour, t.tm_min, t.tm_sec);
        break;
    }
    case Cmd::Stop:
        ESP_LOGI(TAG, "ok, stopping");
        break;
    case Cmd::LedOff:   set_rgb(dev.rgb, Color::Off);   break;
    case Cmd::LedRed:   set_rgb(dev.rgb, Color::Red);   break;
    case Cmd::LedGreen: set_rgb(dev.rgb, Color::Green); break;
    case Cmd::LedBlue:  set_rgb(dev.rgb, Color::Blue);  break;
    default:
        ESP_LOGW(TAG, "no handler for id %d", static_cast<int>(cmd));
        break;
    }
}
