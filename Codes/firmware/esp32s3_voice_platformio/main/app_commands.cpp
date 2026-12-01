#include "app_commands.hpp"
#include <ctime>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace {
constexpr const char *TAG = "cmd";
struct Phrase { Cmd id; const char *text; };
constexpr Phrase kPhrases[] = {
    {Cmd::LightOn, "turn on the light"},
    {Cmd::LightOn, "switch on the light"},
    {Cmd::LightOff, "turn off the light"},
    {Cmd::LightOff, "switch off the light"},
    {Cmd::LightToggle, "toggle the light"},
    {Cmd::WhatTime, "what time is it"},
    {Cmd::Stop, "stop"},
    {Cmd::Stop, "never mind"},
    {Cmd::LedOff, "led off"},
    {Cmd::LedOff, "l e d off"},
    {Cmd::LedOff, "turn off the led"},
    {Cmd::LedRed, "led red on"},
    {Cmd::LedRed, "led red"},
    {Cmd::LedGreen, "led green on"},
    {Cmd::LedGreen, "led green"},
    {Cmd::LedBlue, "led blue on"},
    {Cmd::LedBlue, "led blue"},
    {Cmd::LedDance, "led dance"}
};
va::RgbLed::Color selected_color = va::RgbLed::Color::Blue;
volatile bool dancing = false;
volatile bool rgb_enabled = false;
TaskHandle_t dance_handle = nullptr;

void dance_task(void *arg) {
    auto *dev = static_cast<Devices *>(arg);
    constexpr va::RgbLed::Color colors[] = {
        va::RgbLed::Color::Red,
        va::RgbLed::Color::Green,
        va::RgbLed::Color::Blue
    };
    size_t index = 0;
    while (dancing) {
        if (dancing) dev->rgb.set(colors[index]);
        index = (index + 1) % 3;
        vTaskDelay(pdMS_TO_TICKS(250));
    }
    dev->rgb.set(rgb_enabled ? selected_color : va::RgbLed::Color::Off);
    dance_handle = nullptr;
    vTaskDelete(nullptr);
}
}

void register_commands(va::VoiceEngine &engine) {
    for (const auto &phrase : kPhrases)
        engine.add_command(static_cast<int>(phrase.id), phrase.text);
}

void set_rgb_enabled(Devices &dev, bool enabled) {
    rgb_enabled = enabled;
    dancing = false;
    dev.rgb.set(enabled ? selected_color : va::RgbLed::Color::Off);
    ESP_LOGI(TAG, "RGB %s (%s)", enabled ? "ON" : "OFF",
             va::RgbLed::name(dev.rgb.color()));
}

void set_rgb_color(Devices &dev, va::RgbLed::Color color) {
    if (color == va::RgbLed::Color::Off) {
        set_rgb_enabled(dev, false);
        return;
    }
    dancing = false;
    rgb_enabled = true;
    selected_color = color;
    dev.rgb.set(selected_color);
    ESP_LOGI(TAG, "RGB color -> %s", va::RgbLed::name(color));
}

void start_rgb_dance(Devices &dev) {
    rgb_enabled = true;
    if (dance_handle != nullptr) {
        dancing = true;
        return;
    }
    dancing = true;
    if (xTaskCreate(dance_task, "rgb_dance", 3072, &dev, 3, &dance_handle) != pdPASS) {
        dancing = false;
        dev.rgb.set(selected_color);
        ESP_LOGE(TAG, "Could not start RGB dance task");
    } else {
        ESP_LOGI(TAG, "RGB dance started");
    }
}

va::RgbLed::Color selected_rgb_color() {
    return selected_color;
}

bool rgb_dance_active() {
    return dancing;
}

void handle_command(Devices &dev, Cmd cmd) {
    using Color = va::RgbLed::Color;
    switch (cmd) {
    case Cmd::LightOn: set_rgb_enabled(dev, true); break;
    case Cmd::LightOff: set_rgb_enabled(dev, false); break;
    case Cmd::LightToggle: set_rgb_enabled(dev, dev.rgb.color() == Color::Off); break;
    case Cmd::WhatTime: {
        std::time_t now = std::time(nullptr);
        std::tm t{};
        localtime_r(&now, &t);
        ESP_LOGI(TAG, "time %02d:%02d:%02d", t.tm_hour, t.tm_min, t.tm_sec);
        break;
    }
    case Cmd::Stop: ESP_LOGI(TAG, "stop"); break;
    case Cmd::LedOff: set_rgb_enabled(dev, false); break;
    case Cmd::LedRed: set_rgb_color(dev, Color::Red); break;
    case Cmd::LedGreen: set_rgb_color(dev, Color::Green); break;
    case Cmd::LedBlue: set_rgb_color(dev, Color::Blue); break;
    case Cmd::LedDance: start_rgb_dance(dev); break;
    default: ESP_LOGW(TAG, "unknown command %d", static_cast<int>(cmd)); break;
    }
}
