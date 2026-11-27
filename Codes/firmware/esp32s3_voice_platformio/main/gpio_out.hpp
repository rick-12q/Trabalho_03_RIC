#pragma once
#include "driver/gpio.h"

class GpioOut {
public:
    explicit GpioOut(int pin) : pin_(pin) {}

    esp_err_t begin() {
        if (pin_ < 0) return ESP_OK;
        gpio_config_t cfg = {};
        cfg.pin_bit_mask = 1ULL << pin_;
        cfg.mode = GPIO_MODE_OUTPUT;
        esp_err_t err = gpio_config(&cfg);
        if (err == ESP_OK) set(false);
        return err;
    }

    void set(bool on) {
        on_ = on;
        if (pin_ >= 0) gpio_set_level(static_cast<gpio_num_t>(pin_), on ? 1 : 0);
    }
    void toggle() { set(!on_); }
    bool is_on() const { return on_; }

private:
    int pin_;
    bool on_ = false;
};
