#pragma once

#include <functional>
#include <memory>

#include "esp_err.h"
#include "inmp441.hpp"

namespace va {

enum class VoiceState {
    Idle,       // waiting for the wake word
    Listening,  // wake word heard, waiting for a command
};

/**
 * Wake word + offline command recognition on top of ESP-SR.
 *
 *   Inmp441 --feed task (core 0)--> AFE --detect task (core 1)--> WakeNet / MultiNet
 *
 * Usage:
 *   VoiceEngine engine(mic);
 *   engine.add_command(1, "turn on the light");
 *   engine.on_command([](int id, const char *text, float prob) { ... });
 *   engine.start();
 *
 * Callbacks run on the detect task; keep them short (no long blocking work).
 */
class VoiceEngine {
public:
    using CommandHandler = std::function<void(int id, const char *text, float prob)>;
    using StateHandler   = std::function<void(VoiceState state)>;

    explicit VoiceEngine(Inmp441 &mic);
    ~VoiceEngine();

    VoiceEngine(const VoiceEngine &) = delete;
    VoiceEngine &operator=(const VoiceEngine &) = delete;

    /**
     * Register a phrase (plain lowercase English, 2-6 words works best).
     * IDs start at 1; several phrases may share one ID (synonyms). Call before start().
     */
    void add_command(int id, const char *phrase);

    void on_command(CommandHandler handler);
    void on_state(StateHandler handler);

    /** Load models from the "model" partition, set up AFE + MultiNet, start the tasks. */
    esp_err_t start();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace va
