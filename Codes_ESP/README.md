# ESP32-S3 Voice Assistant (ESP-SR, INMP441, C++)

Offline voice control: say **"Hi ESP"**, then a command such as **"turn on the light"**.
Everything runs on the chip. No Wi-Fi or cloud is needed.

```
INMP441 ──I2S──► AFE (noise suppression) ──► WakeNet9 "Hi ESP"
                                        └──► MultiNet7 (English commands) ──► main/app_commands.cpp
```

The default is **one microphone**. A second INMP441 can be added later; see "Adding the second mic" below.

## Hardware

* ESP32-S3 **with PSRAM** (ESP-SR needs it). The defaults assume an **N16R8** module (16 MB flash, 8 MB octal PSRAM), like most ESP32-S3-DevKitC-1 boards.
* 1× INMP441 breakout board
* Optional: an LED (with a resistor) or a relay module on GPIO 2. This is the "light" that the commands switch.

### Wiring (one mic)

| INMP441 pin | ESP32-S3 |
|-------------|----------|
| VDD         | 3V3      |
| GND         | GND      |
| SCK         | GPIO 5   |
| WS          | GPIO 4   |
| SD          | GPIO 6   |
| **L/R**     | **GND**  |

* **Tie L/R to GND; don't leave it floating.** GND puts the mic in the left slot, which the firmware reads.
  If your board has L/R tied to 3V3 instead, turn on `Single mic: L/R pin is tied to 3V3` in menuconfig.
* Keep the I2S wires short (under about 15 cm), and keep the mic's sound hole unobstructed.
* Don't use GPIO 26–37 on N16R8/N8R8 boards. Flash and octal PSRAM use them.

You can change every pin in `idf.py menuconfig` → **Microphone (INMP441)**.

## Build and flash

You need ESP-IDF **v5.3 or newer** (v5.4 recommended).

```bash
cd esp_voice_assistant
idf.py set-target esp32s3
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor     # Windows: -p COM5
```

The first build downloads `esp-sr` from the Espressif component registry.
`idf.py flash` also writes the voice models (`srmodels.bin`, ~3 MB) into the `model` partition. Use it rather than flashing only the app.

## First run: check the mics

With `Print per-mic levels` enabled (it is on by default), the log shows this once per second:

```
I (5123) inmp441: mic0  rms   210  peak  1800  clipped    0  dc-offset    -35
```

* Talk near the mic. The numbers should rise. In a quiet room `rms` should drop to roughly 20–300. The `dc-offset` the mic adds is filtered out automatically, so it doesn't count against you.
* `rms 0 / peak 0`: check SCK, WS, SD and power, and make sure L/R goes to GND (or flip the L/R option in menuconfig).
* `clipped` above 0 while you speak normally: raise **Mic gain shift** (16 → 17).
* Speech peaks stay under about 2000: lower it (16 → 15).

When the mics look good, turn the level print off in menuconfig so the log stays readable.

## Use it

```
I (6000) voice: Ready. Say the wake word (default "Hi ESP").
"Hi ESP"
I (9000) voice: wake word detected (model 1)
I (9000) voice: listening for a command...
"Led blue"
I (10500) voice: command 9 "led blue" (p=0.87)
I (10500) app: >>> "led blue" (id 9, p=0.87)
I (10500) cmd: RGB LED -> BLUE
```

After the wake word, the assistant listens for 6 s (set in menuconfig). Each wake word takes one command.

### Built-in commands

| Say (after "Hi ESP") | Action |
|---|---|
| "turn on / switch on the light" | GPIO 2 HIGH |
| "turn off / switch off the light" | GPIO 2 LOW |
| "toggle the light" | GPIO 2 flips |
| "led red" / "led green" / "led blue" | On-board RGB LED changes color |
| "led off" / "turn off the led" | On-board RGB LED off |
| "what time is it" | Prints the time (since boot, until Wi-Fi/SNTP is added) |
| "stop" / "never mind" | Logs it |

"LED" works said as a word ("led") or spelled out ("L-E-D").
The RGB LED is the WS2812 on the DevKit. It's on GPIO 48 (DevKitC-1 v1.0) or GPIO 38 (v1.1); set this in menuconfig → **RGB LED (WS2812)** → **On-board RGB LED GPIO**, where you can also set the brightness.

## Add your own commands

1. Add an ID to `enum class Cmd` in `main/app_commands.hpp`:
   ```cpp
   LedYellow,
   ```
2. Add phrases to `kPhrases` in `main/app_commands.cpp` (synonyms share an ID):
   ```cpp
   {Cmd::LedYellow, "led yellow"},
   {Cmd::LedYellow, "l e d yellow"},
   ```
3. Add a `case` in `handle_command()`:
   ```cpp
   case Cmd::LedYellow: set_rgb(dev.rgb, Color::Yellow); break;
   ```

MultiNet7 turns plain English text into phonemes at boot, so you don't need any extra tools. If a phrase is rejected, the log names it.
Guidelines: use 2–6 words per phrase, avoid commands that sound alike, and stay under about 200 phrases.

## Change the wake word

`idf.py menuconfig` → **ESP Speech Recognition** → **Load Multiple Wake Words**. Pick one, for example "Alexa", "Jarvis" or "Computer", and turn off "Hi ESP".

## Adding the second mic

1. Wire the second INMP441 in parallel: same 3V3, GND, SCK (GPIO 5), WS (GPIO 4) **and SD (GPIO 6)**, but with its **L/R pin to 3V3**.
2. Add a **100 kΩ pull-down from SD to GND**, as the datasheet recommends. The shared line is undriven between slots.
3. Place the mics **about 5–7 cm apart**, facing the same direction.
4. `idf.py menuconfig` → **Microphone (INMP441)** → enable **Use two INMP441 microphones**, then rebuild and flash.

The AFE then switches from `"M"` to `"MM"` and adds 2-mic source separation (BSS), which helps in noisy rooms.
The level meter shows both mics. If they're swapped, turn on `Swap left/right mic channels`.

## Other boards

* **8 MB flash (N8R2/N8R8):** set the flash size to 8 MB. In `partitions.csv`, set `factory` to `2M` and `model` to `4M`. The app is about 1.6 MB and the models about 3 MB, so both fit.
* **Quad PSRAM (R2):** set `CONFIG_SPIRAM_MODE_QUAD=y` instead of `OCT`.

## Project structure

The project is C++17, with each piece in its own ESP-IDF component under `components/`. `main/` only wires them together.

```
esp_voice_assistant/
├── main/                          the app
│   ├── main.cpp                   creates the objects, connects callbacks, starts the engine
│   ├── app_commands.hpp/.cpp      Cmd enum, phrase table, what each command does
│   ├── gpio_out.hpp               tiny GPIO output class (pin -1 = disabled)
│   └── Kconfig.projbuild          menu "Voice Assistant App"
├── components/
│   ├── inmp441/                   va::Inmp441: I2S capture (1 or 2 mics), DC filter, level meter
│   │   └── Kconfig                menu "Microphone (INMP441)"
│   ├── voice_engine/              va::VoiceEngine: ESP-SR AFE + WakeNet + MultiNet, feed/detect tasks
│   │   ├── idf_component.yml      depends on espressif/esp-sr
│   │   └── Kconfig                menu "Voice Engine (ESP-SR)"
│   └── rgb_led/                   va::RgbLed: on-board WS2812
│       ├── idf_component.yml      depends on espressif/led_strip
│       └── Kconfig                menu "RGB LED (WS2812)"
├── partitions.csv                 3 MB app + 5 MB "model" partition
└── sdkconfig.defaults             PSRAM, 240 MHz, caches, WakeNet9 "Hi ESP" + MultiNet7 English
```

Each component pulls in its own registry dependencies, and ESP-SR types stay inside `voice_engine` (the public header uses an opaque `Impl`). That makes the components easy to copy into other projects.

How `main.cpp` uses them:

```cpp
static va::Inmp441     mic;            // config from menuconfig
static va::VoiceEngine engine(mic);
register_commands(engine);             // engine.add_command(id, "phrase") for each entry
engine.on_state([](va::VoiceState s) { /* Idle / Listening */ });
engine.on_command([](int id, const char *text, float prob) { /* do it */ });
engine.start();
```

Callbacks run on the recognition task, so keep them short. For slow work (HTTP, audio playback), post to a queue and handle it in your own task.

### menuconfig menus

| Menu | Options |
|---|---|
| **Microphone (INMP441)** | 1 or 2 mics, L/R slot, pins, gain shift, swap, level meter |
| **Voice Engine (ESP-SR)** | command timeout, aggressive wake-word mode |
| **RGB LED (WS2812)** | GPIO (48 or 38), brightness |
| **Voice Assistant App** | light GPIO, status LED GPIO, flash the RGB LED white while listening |
| **ESP Speech Recognition** | (from ESP-SR) wake word and MultiNet model selection |
