#pragma once
#include "gpio_out.hpp"
#include "rgb_led.hpp"
#include "voice_engine.hpp"

enum class Cmd : int {
    LightOn = 1, LightOff, LightToggle, WhatTime, Stop,
    LedOff, LedRed, LedGreen, LedBlue
};

struct Devices {
    GpioOut &light;
    GpioOut &status_led;
    va::RgbLed &rgb;
};

void register_commands(va::VoiceEngine &engine);
void handle_command(Devices &dev, Cmd cmd);
