
#include "app_commands.hpp"
#include "hotspot_config.h"

#include "esp_event.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "lwip/ip4_addr.h"
#include "nvs_flash.h"
#include "cJSON.h"

#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#include "inmp441.hpp"
#include "rgb_led.hpp"
#include "voice_engine.hpp"
#include "sdkconfig.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <ctime>

namespace {
constexpr char TAG[] = "voice_panel";
constexpr char DEVICE_ID[] = "esp32-001";
constexpr int API_PORT = 8000;
constexpr EventBits_t WIFI_CONNECTED_BIT = BIT0;
constexpr uint32_t TELEMETRY_INTERVAL_MS = 3000;
constexpr uint32_t COMMAND_POLL_INTERVAL_MS = 200;

EventGroupHandle_t wifi_events = nullptr;
QueueHandle_t voice_events = nullptr;
char api_base[64] = {};
Devices *devices_ptr = nullptr;

struct VoiceEvent {
    char phrase[80];
    char action[24];
};

static esp_err_t http_event_handler(esp_http_client_event_t *event) {
    if (event->event_id == HTTP_EVENT_ON_DATA &&
        event->user_data && event->data && event->data_len > 0) {
        auto *response = static_cast<std::string *>(event->user_data);
        response->append(static_cast<const char *>(event->data), event->data_len);
    }
    return ESP_OK;
}

bool api_request(const char *method, const char *path, const char *body,
                 std::string *response = nullptr) {
    if (api_base[0] == '\0') return false;

    const std::string url = std::string(api_base) + path;
    esp_http_client_config_t config = {};
    config.url = url.c_str();
    config.timeout_ms = 4000;
    config.event_handler = http_event_handler;
    config.user_data = response;

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client) return false;

    esp_http_client_set_method(
        client, strcmp(method, "POST") == 0 ? HTTP_METHOD_POST : HTTP_METHOD_GET);

    if (body) {
        esp_http_client_set_header(client, "Content-Type", "application/json");
        esp_http_client_set_post_field(client, body, strlen(body));
    }

    const esp_err_t err = esp_http_client_perform(client);
    const int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);

    if (err != ESP_OK) {
        ESP_LOGW(TAG, "HTTP request failed: %s %s (%s)", method, path,
                 esp_err_to_name(err));
        return false;
    }

    if (status < 200 || status >= 300) {
        ESP_LOGW(TAG, "HTTP status %d for %s %s", status, method, path);
        return false;
    }

    return true;
}

void update_api_address_from_gateway() {
    esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");

    if (!netif) {
        ESP_LOGE(TAG, "Default Wi-Fi station interface not found");
        return;
    }

    esp_netif_ip_info_t info = {};

    if (esp_netif_get_ip_info(netif, &info) != ESP_OK || info.gw.addr == 0) {
        ESP_LOGE(TAG, "Could not read the hotspot gateway address");
        return;
    }

    char gateway[16] = {};

    // Conversão de esp_ip4_addr_t para ip4_addr_t
    ip4_addr_t gateway_ip = {};
    gateway_ip.addr = info.gw.addr;

    ip4addr_ntoa_r(&gateway_ip, gateway, sizeof(gateway));

    snprintf(api_base, sizeof(api_base), "http://%s:%d", gateway, API_PORT);

    ESP_LOGI(TAG, "Notebook/API address discovered from DHCP gateway: %s", api_base);
}


void wifi_event_handler(void *, esp_event_base_t base, int32_t id, void *event_data) {

    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {

        auto *disconnect_info =
            static_cast<wifi_event_sta_disconnected_t *>(event_data);

        ESP_LOGE(TAG, "Wi-Fi disconnect reason: %d",
                 disconnect_info ? disconnect_info->reason : -1);

        xEventGroupClearBits(wifi_events, WIFI_CONNECTED_BIT);

        ESP_LOGW(TAG, "Wi-Fi disconnected; retrying in 2 seconds");

        vTaskDelay(pdMS_TO_TICKS(2000));
        esp_wifi_connect();

        return;
    }

    if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {

        xEventGroupSetBits(wifi_events, WIFI_CONNECTED_BIT);

        update_api_address_from_gateway();

        esp_netif_t *netif =
            esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");

        esp_netif_ip_info_t ip = {};

        if (netif && esp_netif_get_ip_info(netif, &ip) == ESP_OK) {

            char address[16] = {};

            ip4_addr_t local_ip = {};
            local_ip.addr = ip.ip.addr;

            ip4addr_ntoa_r(&local_ip, address, sizeof(address));

            ESP_LOGI(TAG, "ESP32 connected. Its DHCP IP is %s", address);
        }
    }
}


void start_wifi_station() {
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    esp_netif_create_default_wifi_sta();

    wifi_init_config_t init_config = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init_config));

    wifi_events = xEventGroupCreate();

    if (!wifi_events) ESP_ERROR_CHECK(ESP_ERR_NO_MEM);

    ESP_ERROR_CHECK(esp_event_handler_register(
        WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, nullptr));

    ESP_ERROR_CHECK(esp_event_handler_register(
        IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, nullptr));

    wifi_config_t station_config = {};

    snprintf(reinterpret_cast<char *>(station_config.sta.ssid),
             sizeof(station_config.sta.ssid), "%s", HOTSPOT_SSID);

    snprintf(reinterpret_cast<char *>(station_config.sta.password),
             sizeof(station_config.sta.password), "%s", HOTSPOT_PASSWORD);

    station_config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;

    ESP_LOGI(TAG, "Connecting to notebook hotspot SSID: %s", HOTSPOT_SSID);

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &station_config));
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_connect());
}

void send_voice_event(const VoiceEvent &event) {
    cJSON *root = cJSON_CreateObject();

    cJSON_AddStringToObject(root, "device_id", DEVICE_ID);
    cJSON_AddStringToObject(root, "phrase", event.phrase);
    cJSON_AddStringToObject(root, "action", event.action);

    char *json = cJSON_PrintUnformatted(root);

    if (json) {
        api_request("POST", "/api/events/voice", json);
        cJSON_free(json);
    }

    cJSON_Delete(root);
}

void send_telemetry() {
    cJSON *root = cJSON_CreateObject();

    cJSON_AddStringToObject(root, "device_id", DEVICE_ID);

    // Valores sintéticos para demonstrar telemetria enquanto não há sensores ambientais físicos.
    const float temperature = 23.0f + static_cast<float>(esp_random() % 501) / 100.0f;
    const float humidity = 45.0f + static_cast<float>(esp_random() % 2001) / 100.0f;
    const float pressure = 1008.0f + static_cast<float>(esp_random() % 1001) / 100.0f;

    cJSON_AddNumberToObject(root, "temperature", temperature);
    cJSON_AddNumberToObject(root, "humidity", humidity);
    cJSON_AddNumberToObject(root, "pressure", pressure);
    cJSON_AddStringToObject(root, "sensor_mode", "simulated");

    cJSON_AddBoolToObject(root, "button_state", false);
    cJSON_AddBoolToObject(root, "led_state", devices_ptr->rgb.color() != va::RgbLed::Color::Off || rgb_dance_active());
    cJSON_AddStringToObject(root, "rgb_color", va::RgbLed::name(devices_ptr->rgb.color()));
    cJSON_AddStringToObject(root, "rgb_selected_color", va::RgbLed::name(selected_rgb_color()));
    cJSON_AddStringToObject(root, "rgb_mode", rgb_dance_active() ? "dance" :
                            (devices_ptr->rgb.color() == va::RgbLed::Color::Off ? "off" : "solid"));

    wifi_ap_record_t ap_info = {};

    if (esp_wifi_sta_get_ap_info(&ap_info) == ESP_OK)
        cJSON_AddNumberToObject(root, "rssi", ap_info.rssi);
    else
        cJSON_AddNullToObject(root, "rssi");

    char *json = cJSON_PrintUnformatted(root);

    if (json) {
        api_request("POST", "/api/telemetry", json);
        cJSON_free(json);
    }

    cJSON_Delete(root);
}

void acknowledge_command(const char *command_id, bool ok) {
    cJSON *root = cJSON_CreateObject();

    cJSON_AddStringToObject(root, "device_id", DEVICE_ID);
    cJSON_AddStringToObject(root, "command_id", command_id);
    cJSON_AddBoolToObject(root, "ok", ok);

    char *json = cJSON_PrintUnformatted(root);

    if (json) {
        api_request("POST", "/api/device/ack", json);
        cJSON_free(json);
    }

    cJSON_Delete(root);
}

void poll_backend_commands() {
    char path[96] = {};

    snprintf(path, sizeof(path),
             "/api/device/commands?device_id=%s", DEVICE_ID);

    std::string response;

    if (!api_request("GET", path, nullptr, &response) || response.empty())
        return;

    cJSON *root = cJSON_Parse(response.c_str());

    if (!root) return;

    cJSON *commands = cJSON_GetObjectItemCaseSensitive(root, "commands");
    cJSON *command = nullptr;

    cJSON_ArrayForEach(command, commands) {
        cJSON *id = cJSON_GetObjectItemCaseSensitive(command, "command_id");
        cJSON *name = cJSON_GetObjectItemCaseSensitive(command, "command");
        cJSON *value = cJSON_GetObjectItemCaseSensitive(command, "state");
        cJSON *color = cJSON_GetObjectItemCaseSensitive(command, "color");

        bool ok = false;

        if (cJSON_IsString(name) && strcmp(name->valuestring, "led") == 0 &&
            cJSON_IsBool(value)) {
            set_rgb_enabled(*devices_ptr, cJSON_IsTrue(value));
            ok = true;
            ESP_LOGI(TAG, "Remote RGB light command executed: %s",
                     cJSON_IsTrue(value) ? "ON" : "OFF");
        } else if (cJSON_IsString(name) && strcmp(name->valuestring, "dance") == 0) {
            start_rgb_dance(*devices_ptr);
            ok = true;
        } else if (cJSON_IsString(name) && strcmp(name->valuestring, "rgb") == 0 &&
                   cJSON_IsString(color)) {
            using Color = va::RgbLed::Color;
            const char *requested = color->valuestring;
            if (strcmp(requested, "off") == 0) {
                set_rgb_enabled(*devices_ptr, false);
                ok = true;
            } else if (strcmp(requested, "red") == 0) {
                set_rgb_color(*devices_ptr, Color::Red);
                ok = true;
            } else if (strcmp(requested, "green") == 0) {
                set_rgb_color(*devices_ptr, Color::Green);
                ok = true;
            } else if (strcmp(requested, "blue") == 0) {
                set_rgb_color(*devices_ptr, Color::Blue);
                ok = true;
            }
            if (ok) ESP_LOGI(TAG, "Remote RGB command executed: %s", requested);
        }

        if (cJSON_IsString(id))
            acknowledge_command(id->valuestring, ok);
    }

    cJSON_Delete(root);
}

void network_task(void *) {
    TickType_t last_telemetry = 0;
    TickType_t last_poll = 0;

    while (true) {
        xEventGroupWaitBits(
            wifi_events,
            WIFI_CONNECTED_BIT,
            pdFALSE,
            pdTRUE,
            pdMS_TO_TICKS(1000)
        );

        if (!(xEventGroupGetBits(wifi_events) & WIFI_CONNECTED_BIT))
            continue;

        VoiceEvent event{};

        while (xQueueReceive(voice_events, &event, 0) == pdTRUE)
            send_voice_event(event);

        const TickType_t now = xTaskGetTickCount();

        // Prioriza comandos remotos para que a telemetria não atrase o acionamento.
        if (now - last_poll >= pdMS_TO_TICKS(COMMAND_POLL_INTERVAL_MS)) {
            last_poll = now;
            poll_backend_commands();
        }

        if (now - last_telemetry >= pdMS_TO_TICKS(TELEMETRY_INTERVAL_MS)) {
            last_telemetry = now;
            send_telemetry();
        }

        vTaskDelay(pdMS_TO_TICKS(25));
    }
}

} // namespace

extern "C" void app_main(void) {
    static va::Inmp441 mic;
    static va::RgbLed rgb;
    static GpioOut light(CONFIG_VA_LIGHT_GPIO);
    static GpioOut status_led(CONFIG_VA_STATUS_LED_GPIO);
    static va::VoiceEngine engine(mic);

    static Devices devices{light, status_led, rgb};
    devices_ptr = &devices;

    esp_err_t nvs_status = nvs_flash_init();

    if (nvs_status == ESP_ERR_NVS_NO_FREE_PAGES ||
        nvs_status == ESP_ERR_NVS_NEW_VERSION_FOUND) {

        ESP_ERROR_CHECK(nvs_flash_erase());
        nvs_status = nvs_flash_init();
    }

    ESP_ERROR_CHECK(nvs_status);

    ESP_ERROR_CHECK(light.begin());
    ESP_ERROR_CHECK(status_led.begin());

    if (rgb.begin() != ESP_OK)
        ESP_LOGW(TAG, "On-board WS2812 unavailable; voice control will continue");

    ESP_ERROR_CHECK(mic.begin());

    voice_events = xQueueCreate(12, sizeof(VoiceEvent));

    if (!voice_events)
        ESP_ERROR_CHECK(ESP_ERR_NO_MEM);

    register_commands(engine);

    engine.on_state([](va::VoiceState state) {
        const bool listening = state == va::VoiceState::Listening;

        devices_ptr->status_led.set(listening);

#if CONFIG_VA_RGB_SHOWS_LISTENING
        static va::RgbLed::Color previous = va::RgbLed::Color::Off;

        if (listening) {
            previous = devices_ptr->rgb.color();
            devices_ptr->rgb.set(va::RgbLed::Color::White);
        } else if (devices_ptr->rgb.color() == va::RgbLed::Color::White) {
            devices_ptr->rgb.set(previous);
        }
#endif
    });

    engine.on_command([](int id, const char *phrase, float confidence) {
        ESP_LOGI(TAG, "Recognized: '%s' (id=%d, confidence=%.2f)",
                 phrase ? phrase : "", id, confidence);

        handle_command(*devices_ptr, static_cast<Cmd>(id));

        VoiceEvent event{};

        snprintf(event.phrase, sizeof(event.phrase), "%s",
                 phrase ? phrase : "");

        snprintf(event.action, sizeof(event.action), "recognized");

        if (id == static_cast<int>(Cmd::LightOn) ||
            id == static_cast<int>(Cmd::LightToggle)) {
            snprintf(event.action, sizeof(event.action), "%s",
                     devices_ptr->rgb.color() != va::RgbLed::Color::Off ? "led_on" : "led_off");
        } else if (id == static_cast<int>(Cmd::LightOff)) {

            snprintf(event.action, sizeof(event.action), "led_off");
        } else if (id == static_cast<int>(Cmd::LedOff)) {
            snprintf(event.action, sizeof(event.action), "rgb_off");
        } else if (id == static_cast<int>(Cmd::LedRed)) {
            snprintf(event.action, sizeof(event.action), "rgb_red");
        } else if (id == static_cast<int>(Cmd::LedGreen)) {
            snprintf(event.action, sizeof(event.action), "rgb_green");
        } else if (id == static_cast<int>(Cmd::LedBlue)) {
            snprintf(event.action, sizeof(event.action), "rgb_blue");
        } else if (id == static_cast<int>(Cmd::LedDance)) {
            snprintf(event.action, sizeof(event.action), "rgb_dance");
        }

        xQueueSend(voice_events, &event, 0);
    });

    start_wifi_station();

    xTaskCreate(
        network_task,
        "network_task",
        8192,
        nullptr,
        4,
        nullptr
    );

    ESP_ERROR_CHECK(engine.start());

    ESP_LOGI(TAG, "Ready. Say 'Hi ESP', then an English command.");
}
