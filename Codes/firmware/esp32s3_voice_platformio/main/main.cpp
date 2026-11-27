#include "app_commands.hpp"
#include "esp_log.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_wifi_default.h"
#include "lwip/ip4_addr.h"
#include "esp_wifi.h"
#include "esp_mac.h"
#include "nvs_flash.h"
#include "esp_http_client.h"
#include "wifi_provisioning/manager.h"
#include "wifi_provisioning/scheme_ble.h"
#include "cJSON.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "inmp441.hpp"
#include "rgb_led.hpp"
#include "sdkconfig.h"
#include "voice_engine.hpp"
#include <cstdio>
#include <cstring>
#include <string>

namespace {
constexpr char TAG[] = "voice_panel";
constexpr char DEVICE_ID[] = "esp32-001";
constexpr char POP[] = "voice-setup-2026";
constexpr int API_PORT = 8000;
constexpr EventBits_t WIFI_CONNECTED_BIT = BIT0;
constexpr uint32_t TELEMETRY_MS = 3000;
constexpr uint32_t COMMAND_POLL_MS = 1200;

EventGroupHandle_t wifi_events;
QueueHandle_t voice_events;
char api_base[64] = {};
Devices *devices_ptr = nullptr;

struct VoiceNetEvent {
    int command_id;
    float confidence;
    char phrase[80];
    char action[24];
};

static esp_err_t http_event(esp_http_client_event_t *evt) {
    if (evt->event_id == HTTP_EVENT_ON_DATA && evt->user_data && evt->data && evt->data_len > 0) {
        auto *body = static_cast<std::string *>(evt->user_data);
        body->append(static_cast<const char *>(evt->data), evt->data_len);
    }
    return ESP_OK;
}

bool request_api(const char *method, const char *path, const char *body, std::string *response = nullptr) {
    if (api_base[0] == '\0') return false;
    std::string url = std::string(api_base) + path;
    esp_http_client_config_t cfg = {};
    cfg.url = url.c_str();
    cfg.timeout_ms = 3500;
    cfg.event_handler = http_event;
    cfg.user_data = response;
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (!client) return false;
    esp_http_client_set_method(client, strcmp(method, "POST") == 0 ? HTTP_METHOD_POST : HTTP_METHOD_GET);
    if (body) {
        esp_http_client_set_header(client, "Content-Type", "application/json");
        esp_http_client_set_post_field(client, body, strlen(body));
    }
    esp_err_t err = esp_http_client_perform(client);
    int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);
    return err == ESP_OK && status >= 200 && status < 300;
}

void update_api_host_from_gateway() {
    esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    if (!netif) return;
    esp_netif_ip_info_t info = {};
    if (esp_netif_get_ip_info(netif, &info) != ESP_OK || info.gw.addr == 0) return;
    char gateway[16] = {};
    ip4addr_ntoa_r(&info.gw, gateway, sizeof(gateway));
    snprintf(api_base, sizeof(api_base), "http://%s:%d", gateway, API_PORT);
    ESP_LOGI(TAG, "Notebook/API inferred from hotspot gateway: %s", api_base);
}

void wifi_event(void *, esp_event_base_t base, int32_t id, void *) {
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupClearBits(wifi_events, WIFI_CONNECTED_BIT);
        ESP_LOGW(TAG, "Wi-Fi disconnected; reconnecting");
        esp_wifi_connect();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        xEventGroupSetBits(wifi_events, WIFI_CONNECTED_BIT);
        update_api_host_from_gateway();
        ESP_LOGI(TAG, "Wi-Fi connected; DHCP address received");
    }
}

void provisioning_event(void *, esp_event_base_t base, int32_t id, void *) {
    if (base == WIFI_PROV_EVENT && id == WIFI_PROV_CRED_SUCCESS) {
        ESP_LOGI(TAG, "Wi-Fi credentials received");
        wifi_prov_mgr_stop_provisioning();
    } else if (base == WIFI_PROV_EVENT && id == WIFI_PROV_END) {
        wifi_prov_mgr_deinit();
        ESP_LOGI(TAG, "BLE provisioning stopped");
    } else if (base == WIFI_PROV_EVENT && id == WIFI_PROV_CRED_FAIL) {
        ESP_LOGE(TAG, "Wi-Fi credentials rejected; retry BLE provisioning");
    }
}

void start_network_and_ble_provisioning() {
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t wifi_cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wifi_cfg));
    wifi_events = xEventGroupCreate();

    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event, nullptr));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event, nullptr));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_PROV_EVENT, ESP_EVENT_ANY_ID, &provisioning_event, nullptr));

    wifi_prov_mgr_config_t prov_cfg = {};
    prov_cfg.scheme = wifi_prov_scheme_ble;
    prov_cfg.scheme_event_handler = WIFI_PROV_SCHEME_BLE_EVENT_HANDLER_FREE_BTDM;
    ESP_ERROR_CHECK(wifi_prov_mgr_init(prov_cfg));

    bool provisioned = false;
    ESP_ERROR_CHECK(wifi_prov_mgr_is_provisioned(&provisioned));
    if (!provisioned) {
        uint8_t mac[6] = {};
        ESP_ERROR_CHECK(esp_read_mac(mac, ESP_MAC_WIFI_STA));
        char service_name[24] = {};
        snprintf(service_name, sizeof(service_name), "ESP32-VOICE-%02X%02X", mac[4], mac[5]);
        ESP_LOGW(TAG, "BLE setup active. Service=%s, PoP=%s", service_name, POP);
        ESP_ERROR_CHECK(wifi_prov_mgr_start_provisioning(
            WIFI_PROV_SECURITY_1, POP, service_name, nullptr));
    } else {
        ESP_LOGI(TAG, "Wi-Fi already provisioned; reconnecting automatically");
        wifi_prov_mgr_deinit();
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
        ESP_ERROR_CHECK(esp_wifi_start());
        ESP_ERROR_CHECK(esp_wifi_connect());
    }
}

void send_voice_event(const VoiceNetEvent &event) {
    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "device_id", DEVICE_ID);
    cJSON_AddStringToObject(root, "phrase", event.phrase);
    cJSON_AddStringToObject(root, "action", event.action);
    char *json = cJSON_PrintUnformatted(root);
    if (json) {
        request_api("POST", "/api/events/voice", json);
        cJSON_free(json);
    }
    cJSON_Delete(root);
}

void send_telemetry() {
    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "device_id", DEVICE_ID);
    cJSON_AddNullToObject(root, "temperature");
    cJSON_AddNullToObject(root, "humidity");
    cJSON_AddNullToObject(root, "pressure");
    cJSON_AddBoolToObject(root, "button_state", false);
    cJSON_AddBoolToObject(root, "led_state", devices_ptr->light.is_on());
    esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    wifi_ap_record_t ap_info = {};
    if (esp_wifi_sta_get_ap_info(&ap_info) == ESP_OK)
        cJSON_AddNumberToObject(root, "rssi", ap_info.rssi);
    else
        cJSON_AddNullToObject(root, "rssi");
    char *json = cJSON_PrintUnformatted(root);
    if (json) {
        request_api("POST", "/api/telemetry", json);
        cJSON_free(json);
    }
    cJSON_Delete(root);
}

void send_ack(const char *command_id, bool ok) {
    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "device_id", DEVICE_ID);
    cJSON_AddStringToObject(root, "command_id", command_id);
    cJSON_AddBoolToObject(root, "ok", ok);
    char *json = cJSON_PrintUnformatted(root);
    if (json) {
        request_api("POST", "/api/device/ack", json);
        cJSON_free(json);
    }
    cJSON_Delete(root);
}

void poll_panel_commands() {
    char path[96] = {};
    snprintf(path, sizeof(path), "/api/device/commands?device_id=%s", DEVICE_ID);
    std::string response;
    if (!request_api("GET", path, nullptr, &response) || response.empty()) return;
    cJSON *root = cJSON_Parse(response.c_str());
    if (!root) return;
    cJSON *commands = cJSON_GetObjectItemCaseSensitive(root, "commands");
    cJSON *cmd = nullptr;
    cJSON_ArrayForEach(cmd, commands) {
        cJSON *id = cJSON_GetObjectItemCaseSensitive(cmd, "command_id");
        cJSON *name = cJSON_GetObjectItemCaseSensitive(cmd, "command");
        cJSON *state = cJSON_GetObjectItemCaseSensitive(cmd, "state");
        bool ok = false;
        if (cJSON_IsString(id) && cJSON_IsString(name) &&
            strcmp(name->valuestring, "led") == 0 && cJSON_IsBool(state)) {
            devices_ptr->light.set(cJSON_IsTrue(state));
            ok = true;
        }
        if (cJSON_IsString(id)) send_ack(id->valuestring, ok);
    }
    cJSON_Delete(root);
}

void network_task(void *) {
    TickType_t last_telemetry = 0;
    TickType_t last_poll = 0;
    while (true) {
        xEventGroupWaitBits(wifi_events, WIFI_CONNECTED_BIT, pdFALSE, pdTRUE, pdMS_TO_TICKS(1000));
        if (!(xEventGroupGetBits(wifi_events) & WIFI_CONNECTED_BIT)) continue;

        VoiceNetEvent event{};
        while (xQueueReceive(voice_events, &event, 0) == pdTRUE) send_voice_event(event);

        TickType_t now = xTaskGetTickCount();
        if (now - last_telemetry >= pdMS_TO_TICKS(TELEMETRY_MS)) {
            last_telemetry = now;
            send_telemetry();
        }
        if (now - last_poll >= pdMS_TO_TICKS(COMMAND_POLL_MS)) {
            last_poll = now;
            poll_panel_commands();
        }
        vTaskDelay(pdMS_TO_TICKS(20));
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

    esp_err_t nvs_err = nvs_flash_init();
    if (nvs_err == ESP_ERR_NVS_NO_FREE_PAGES || nvs_err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        nvs_err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(nvs_err);
    ESP_ERROR_CHECK(light.begin());
    ESP_ERROR_CHECK(status_led.begin());
    if (rgb.begin() != ESP_OK) ESP_LOGW(TAG, "RGB LED unavailable");
    ESP_ERROR_CHECK(mic.begin());

    voice_events = xQueueCreate(12, sizeof(VoiceNetEvent));
    if (!voice_events) ESP_LOGE(TAG, "Could not create voice event queue");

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
        handle_command(*devices_ptr, static_cast<Cmd>(id));
        if (!voice_events) return;
        VoiceNetEvent event{};
        event.command_id = id;
        event.confidence = confidence;
        snprintf(event.phrase, sizeof(event.phrase), "%s", phrase ? phrase : "");
        snprintf(event.action, sizeof(event.action), "recognized");
        if (id == static_cast<int>(Cmd::LightOn) || id == static_cast<int>(Cmd::LightToggle))
            snprintf(event.action, sizeof(event.action), "%s", devices_ptr->light.is_on() ? "led_on" : "led_off");
        else if (id == static_cast<int>(Cmd::LightOff))
            snprintf(event.action, sizeof(event.action), "led_off");
        xQueueSend(voice_events, &event, 0);
    });

    start_network_and_ble_provisioning();
    xTaskCreate(network_task, "network_task", 8192, nullptr, 4, nullptr);
    ESP_ERROR_CHECK(engine.start());
    ESP_LOGI(TAG, "Voice assistant ready. Say 'Hi ESP' followed by an English command.");
}
