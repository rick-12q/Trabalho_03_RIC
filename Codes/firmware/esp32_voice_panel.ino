/*
  ESP32-S3 - painel de controle via HTTP.
  Bibliotecas: WiFi, HTTPClient, ArduinoJson (v7).
  IMPORTANTE: ajuste pinos, sensores e credenciais para seu hardware.
*/
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

// ---------- CONFIGURE AQUI ----------
const char* WIFI_SSID = "Laptop_Rick";
const char* WIFI_PASSWORD = "Rick2006@";
String API_BASE_URL;

void connectWiFi() {
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

    Serial.print("Conectando ao Wi-Fi");

    while (WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.print(".");
    }

    Serial.println("\nWi-Fi conectado!");

    IPAddress gateway = WiFi.gatewayIP();

    API_BASE_URL = "http://" + gateway.toString() + ":8000";

    Serial.print("IP do ESP32: ");
    Serial.println(WiFi.localIP());

    Serial.print("Gateway/API: ");
    Serial.println(API_BASE_URL);
}
const char* DEVICE_ID = "esp32-001";

constexpr int LED_PIN = 2;       // confirme o LED disponível na sua placa
constexpr int BUTTON_PIN = 0;    // ajuste para o botão físico usado
constexpr int TEMP_PIN = 4;      // exemplo: entrada analógica, ajuste ao sensor real
constexpr unsigned long TELEMETRY_INTERVAL = 3000;
constexpr unsigned long COMMAND_INTERVAL = 700;

bool ledState = false;
bool lastButtonState = false;
unsigned long lastTelemetry = 0;
unsigned long lastCommandCheck = 0;

void setLed(bool on) {
  ledState = on;
  digitalWrite(LED_PIN, on ? HIGH : LOW);
}

// Troque esta implementação pela leitura real do seu sensor.
// Não é correto fingir que um ADC genérico é BME280: para BME280 use a biblioteca
// do sensor e preencha temperature/humidity/pressure com suas leituras.
float readTemperaturePlaceholder() { return 24.0f; }
float readHumidityPlaceholder() { return 55.0f; }
float readPressurePlaceholder() { return 1013.0f; }

void sendTelemetry() {
  if (WiFi.status() != WL_CONNECTED) return;
  HTTPClient http;
  http.begin(String(API_BASE_URL) + "/api/telemetry");
  http.addHeader("Content-Type", "application/json");

  StaticJsonDocument<256> doc;
  doc["device_id"] = DEVICE_ID;
  doc["temperature"] = readTemperaturePlaceholder();
  doc["humidity"] = readHumidityPlaceholder();
  doc["pressure"] = readPressurePlaceholder();
  doc["button_state"] = digitalRead(BUTTON_PIN) == LOW;
  doc["led_state"] = ledState;
  doc["rssi"] = WiFi.RSSI();

  String body;
  serializeJson(doc, body);
  http.POST(body);
  http.end();
}

void acknowledge(const String& commandId, bool ok) {
  HTTPClient http;
  http.begin(String(API_BASE_URL) + "/api/device/ack");
  http.addHeader("Content-Type", "application/json");
  StaticJsonDocument<160> doc;
  doc["device_id"] = DEVICE_ID;
  doc["command_id"] = commandId;
  doc["ok"] = ok;
  String body; serializeJson(doc, body);
  http.POST(body); http.end();
}

void pollCommands() {
  if (WiFi.status() != WL_CONNECTED) return;
  HTTPClient http;
  http.begin(String(API_BASE_URL) + "/api/device/commands?device_id=" + DEVICE_ID);
  int code = http.GET();
  if (code == 200) {
    DynamicJsonDocument doc(2048);
    if (deserializeJson(doc, http.getString()) == DeserializationError::Ok) {
      for (JsonObject cmd : doc["commands"].as<JsonArray>()) {
        String id = cmd["command_id"] | "";
        String command = cmd["command"] | "";
        bool target = cmd["state"] | false;
        bool ok = false;
        if (command == "led") { setLed(target); ok = true; }
        acknowledge(id, ok);
      }
    }
  }
  http.end();
}

// PONTO DE INTEGRAÇÃO COM O RECONHECIMENTO DE VOZ DO SEU COLEGA.
// Faça a biblioteca chamar onVoiceKeyword("LIGAR_LUZ"), por exemplo.
// Não substitua a biblioteca que já funciona sem antes saber seu nome/API.
void onVoiceKeyword(const String& keyword) {
  String action = keyword;
  action.toUpperCase();
  bool handled = false;
  if (action == "LIGAR_LUZ" || action == "ACENDER_LUZ") {
    setLed(true); handled = true;
  } else if (action == "DESLIGAR_LUZ" || action == "APAGAR_LUZ") {
    setLed(false); handled = true;
  }
  if (handled) {
    HTTPClient http;
    http.begin(String(API_BASE_URL) + "/api/events/voice");
    http.addHeader("Content-Type", "application/json");
    StaticJsonDocument<256> doc;
    doc["device_id"] = DEVICE_ID;
    doc["phrase"] = keyword;
    doc["action"] = action;
    String body; serializeJson(doc, body);
    http.POST(body); http.end();
  }
}

// Exemplo de adaptação: dentro da função acionada pela keyword da biblioteca,
// chame onVoiceKeyword("LIGAR_LUZ"). O formato exato depende da biblioteca usada.

void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) delay(400);
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  setLed(false);
  connectWiFi();

  // Inicialize aqui a biblioteca de voz existente do ESP32-S3.
  // Registre as keywords e, na função de callback, chame onVoiceKeyword(...).
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) connectWiFi();
  const unsigned long now = millis();
  if (now - lastTelemetry >= TELEMETRY_INTERVAL) {
    lastTelemetry = now;
    sendTelemetry();
  }
  if (now - lastCommandCheck >= COMMAND_INTERVAL) {
    lastCommandCheck = now;
    pollCommands();
  }
  lastButtonState = digitalRead(BUTTON_PIN) == LOW;
  delay(10);
}
