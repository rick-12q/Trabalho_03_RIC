/*
 * ESP32-S3 offline voice assistant (C++)
 *
 *   components/inmp441       INMP441 I2S mic(s) -> 16-bit PCM, DC filter, level meter
 *   components/voice_engine  ESP-SR: AFE + WakeNet ("Hi ESP") + MultiNet7 (English commands)
 *   components/rgb_led       on-board WS2812 RGB LED
 *   main/                    this app: wires them together and defines the commands
 */
#include "app_commands.hpp"
#include "esp_log.h"
#include "inmp441.hpp"
#include "rgb_led.hpp"
#include "sdkconfig.h"
#include "voice_engine.hpp"

namespace {
constexpr const char *TAG = "app";
}

extern "C" void app_main(void)
{
    // Static: these must outlive app_main(), the engine's tasks keep using them.
    static va::Inmp441     mic;         // pins/gain from menuconfig > Microphone (INMP441)
    static va::RgbLed      rgb;         // GPIO/brightness from menuconfig > RGB LED (WS2812)
    static GpioOut         light(CONFIG_VA_LIGHT_GPIO);
    static GpioOut         status_led(CONFIG_VA_STATUS_LED_GPIO);
    static va::VoiceEngine engine(mic);
    static Devices         dev{light, status_led, rgb};

    ESP_ERROR_CHECK(light.begin());
    ESP_ERROR_CHECK(status_led.begin());
    if (rgb.begin() != ESP_OK) {
        ESP_LOGW(TAG, "RGB LED not available, continuing without it");
    }
    ESP_ERROR_CHECK(mic.begin());

    register_commands(engine);

    engine.on_state([](va::VoiceState s) {
        const bool listening = (s == va::VoiceState::Listening);
        dev.status_led.set(listening);
#if CONFIG_VA_RGB_SHOWS_LISTENING
        static va::RgbLed::Color before = va::RgbLed::Color::Off;
        if (listening) {
            before = dev.rgb.color();
            dev.rgb.set(va::RgbLed::Color::White);
        } else if (dev.rgb.color() == va::RgbLed::Color::White) {
            dev.rgb.set(before);  // no color command given -> restore
        }
#endif
    });

    engine.on_command([](int id, const char *text, float prob) {
        ESP_LOGI(TAG, ">>> \"%s\" (id %d, p=%.2f)", text, id, prob);
        handle_command(dev, static_cast<Cmd>(id));
    });

    ESP_ERROR_CHECK(engine.start());
}
