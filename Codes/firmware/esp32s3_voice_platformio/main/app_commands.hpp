#pragma once
#include "gpio_out.hpp"
#include "rgb_led.hpp"
#include "voice_engine.hpp"

enum class Cmd : int {
    LightOn = 1, LightOff, LightToggle, WhatTime, Stop,
    LedOff, LedRed, LedGreen, LedBlue, LedDance
};

struct Devices {
    GpioOut &light;
    GpioOut &status_led;
    va::RgbLed &rgb;
};

void register_commands(va::VoiceEngine &engine);
void handle_command(Devices &dev, Cmd cmd);
void set_rgb_enabled(Devices &dev, bool enabled);
void set_rgb_color(Devices &dev, va::RgbLed::Color color);
void start_rgb_dance(Devices &dev);
va::RgbLed::Color selected_rgb_color();
bool rgb_dance_active();
