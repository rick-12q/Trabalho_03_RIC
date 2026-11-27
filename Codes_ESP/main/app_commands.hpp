#pragma once

#include "gpio_out.hpp"
#include "rgb_led.hpp"
#include "voice_engine.hpp"

/* Command IDs. IDs must start at 1 (0 is reserved). Several phrases can share one ID. */
enum class Cmd : int {
    LightOn = 1,
    LightOff,
    LightToggle,
    WhatTime,
    Stop,
    LedOff,
    LedRed,
    LedGreen,
    LedBlue,
};

/** Things the voice commands control. */
struct Devices {
    GpioOut    &light;
    GpioOut    &status_led;
    va::RgbLed &rgb;
};

/** Add every phrase in the command table to the engine. */
void register_commands(va::VoiceEngine &engine);

/** Run the action for a recognized command. */
void handle_command(Devices &dev, Cmd cmd);
