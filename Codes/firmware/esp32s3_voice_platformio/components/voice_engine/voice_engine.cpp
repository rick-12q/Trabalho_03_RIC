#include "voice_engine.hpp"

#include <string>
#include <utility>
#include <vector>

#include "esp_afe_config.h"
#include "esp_afe_sr_iface.h"
#include "esp_afe_sr_models.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_mn_iface.h"
#include "esp_mn_models.h"
#include "esp_mn_speech_commands.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "model_path.h"
#include "sdkconfig.h"

namespace va {

namespace {
constexpr const char *TAG = "voice";
}

struct VoiceEngine::Impl {
    explicit Impl(Inmp441 &m) : mic(m) {}

    Inmp441 &mic;
    std::vector<std::pair<int, std::string>> phrases;
    CommandHandler on_command;
    StateHandler   on_state;

    srmodel_list_t           *models   = nullptr;
    const esp_afe_sr_iface_t *afe      = nullptr;
    esp_afe_sr_data_t        *afe_data = nullptr;
    esp_mn_iface_t           *mn       = nullptr;
    model_iface_data_t       *mn_data  = nullptr;

    void register_commands();
    void set_state(VoiceState s)
    {
        if (on_state) on_state(s);
    }

    void feed_loop();
    void detect_loop();

    static void feed_task(void *arg)
    {
        static_cast<Impl *>(arg)->feed_loop();
    }
    static void detect_task(void *arg)
    {
        static_cast<Impl *>(arg)->detect_loop();
    }
};

VoiceEngine::VoiceEngine(Inmp441 &mic) : impl_(std::make_unique<Impl>(mic)) {}

// Tasks hold a pointer to Impl, so in practice this object lives forever (static).
VoiceEngine::~VoiceEngine() = default;

void VoiceEngine::add_command(int id, const char *phrase)
{
    impl_->phrases.emplace_back(id, phrase);
}

void VoiceEngine::on_command(CommandHandler handler)
{
    impl_->on_command = std::move(handler);
}

void VoiceEngine::on_state(StateHandler handler)
{
    impl_->on_state = std::move(handler);
}

esp_err_t VoiceEngine::start()
{
    Impl &d = *impl_;

    // 1. Models (WakeNet + MultiNet picked in menuconfig, flashed by `idf.py flash`).
    d.models = esp_srmodel_init("model");
    if (!d.models) {
        ESP_LOGE(TAG, "esp_srmodel_init failed. Flash with `idf.py flash` so srmodels.bin is written.");
        return ESP_FAIL;
    }

    // 2. Audio front end. "M" = 1 mic, "MM" = 2 mics; no playback reference -> no AEC.
    ESP_LOGI(TAG, "AFE input format: \"%s\"", d.mic.afe_format());
    afe_config_t *cfg = afe_config_init(d.mic.afe_format(), d.models, AFE_TYPE_SR, AFE_MODE_LOW_COST);
    if (!cfg) return ESP_FAIL;
    cfg->aec_init     = false;
    cfg->wakenet_init = true;
#if CONFIG_VA_WAKENET_AGGRESSIVE
    cfg->wakenet_mode = DET_MODE_95;
#else
    cfg->wakenet_mode = DET_MODE_90;
#endif
    afe_config_print(cfg);

    d.afe      = esp_afe_handle_from_config(cfg);
    d.afe_data = d.afe->create_from_config(cfg);
    afe_config_free(cfg);
    if (!d.afe_data) return ESP_FAIL;

    // 3. MultiNet (English).
    char *mn_name = esp_srmodel_filter(d.models, ESP_MN_PREFIX, ESP_MN_ENGLISH);
    if (!mn_name) {
        ESP_LOGE(TAG, "No English MultiNet model. Enable one in menuconfig > ESP Speech Recognition.");
        return ESP_FAIL;
    }
    ESP_LOGI(TAG, "MultiNet model: %s", mn_name);
    d.mn      = esp_mn_handle_from_name(mn_name);
    d.mn_data = d.mn->create(mn_name, CONFIG_VA_COMMAND_TIMEOUT_MS);
    if (!d.mn_data) return ESP_FAIL;

    if (d.mn->get_samp_chunksize(d.mn_data) != d.afe->get_fetch_chunksize(d.afe_data)) {
        ESP_LOGE(TAG, "MultiNet/AFE chunk size mismatch");
        return ESP_FAIL;
    }
    d.register_commands();

    // 4. Tasks: audio in on core 0, recognition on core 1.
    if (xTaskCreatePinnedToCore(&Impl::detect_task, "va_detect", 8 * 1024, &d, 5, nullptr, 1) != pdPASS ||
        xTaskCreatePinnedToCore(&Impl::feed_task, "va_feed", 8 * 1024, &d, 5, nullptr, 0) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

void VoiceEngine::Impl::register_commands()
{
    esp_mn_commands_alloc(mn, mn_data);
    esp_mn_commands_clear();

    for (const auto &[id, text] : phrases) {
        if (esp_mn_commands_add(id, text.c_str()) != ESP_OK) {
            ESP_LOGE(TAG, "could not add \"%s\"", text.c_str());
        }
    }

    if (esp_mn_error_t *err = esp_mn_commands_update()) {
        for (int i = 0; i < err->num; i++) {
            ESP_LOGE(TAG, "rejected phrase: id %d \"%s\"", err->phrases[i]->command_id, err->phrases[i]->string);
        }
    }
    mn->print_active_speech_commands(mn_data);
}

void VoiceEngine::Impl::feed_loop()
{
    const int chunk = afe->get_feed_chunksize(afe_data);    // samples per channel
    const int nch   = afe->get_feed_channel_num(afe_data);  // must equal mic.channels()
    if (nch != mic.channels()) {
        ESP_LOGE(TAG, "AFE expects %d channel(s), mic provides %d", nch, mic.channels());
        vTaskDelete(nullptr);
    }

    // Internal RAM; allocation failure here is unrecoverable.
    auto *buf = static_cast<int16_t *>(
        heap_caps_malloc(chunk * nch * sizeof(int16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    configASSERT(buf);
    ESP_LOGI(TAG, "feed: %d samples x %d ch per chunk", chunk, nch);

    while (true) {
        if (mic.read(buf, chunk) == ESP_OK) {
            afe->feed(afe_data, buf);
        }
    }
}

void VoiceEngine::Impl::detect_loop()
{
    bool listening = false;
    set_state(VoiceState::Idle);
    ESP_LOGI(TAG, "Ready. Say the wake word (default \"Hi ESP\").");

    while (true) {
        afe_fetch_result_t *res = afe->fetch(afe_data);
        if (!res || res->ret_value == ESP_FAIL) {
            ESP_LOGE(TAG, "fetch error");
            continue;
        }

        bool start_listening = false;
        if (res->wakeup_state == WAKENET_DETECTED) {
            ESP_LOGI(TAG, "wake word detected (model %d)", res->wake_word_index);
            mn->clean(mn_data);
            start_listening = (res->raw_data_channels == 1);
        } else if (res->wakeup_state == WAKENET_CHANNEL_VERIFIED) {
            // Multi-mic: wait until the AFE has picked the channel the speaker is on.
            ESP_LOGI(TAG, "channel verified: %d", res->trigger_channel_id);
            start_listening = true;
        }

        if (start_listening && !listening) {
            listening = true;
            afe->disable_wakenet(afe_data);
            ESP_LOGI(TAG, "listening for a command...");
            set_state(VoiceState::Listening);
        }
        if (!listening) continue;

        const esp_mn_state_t st = mn->detect(mn_data, res->data);
        if (st == ESP_MN_STATE_DETECTING) continue;

        if (st == ESP_MN_STATE_DETECTED) {
            esp_mn_results_t *r = mn->get_results(mn_data);
            ESP_LOGI(TAG, "command %d \"%s\" (p=%.2f)", r->command_id[0], r->string, r->prob[0]);
            if (on_command) on_command(r->command_id[0], r->string, r->prob[0]);
        } else if (st == ESP_MN_STATE_TIMEOUT) {
            ESP_LOGI(TAG, "no command heard, going back to sleep");
        }

        // One command per wake word.
        listening = false;
        mn->clean(mn_data);
        afe->enable_wakenet(afe_data);
        set_state(VoiceState::Idle);
    }
}

}  // namespace va
