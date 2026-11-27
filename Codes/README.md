# ESP32-S3 Voice Control Panel

Projeto isolado para acrescentar um painel web ao projeto IoT existente sem sobrescrever o backend atual.

## Arquitetura
- Frontend: HTML/CSS/JS servido pelo FastAPI.
- Backend: FastAPI, estado em memória para o protótipo e API HTTP.
- ESP32 real: envia telemetria e consulta comandos via HTTP.
- Simulador: gera telemetria e executa os mesmos comandos sem hardware.
- Node-RED: consome a API e faz a integração com Smart NORA / Google Home.

IDs: `esp32-001` (placa real), `esp32-simulator-001` (simulador).

## Executar no Windows PowerShell
```powershell
cd backend
py -m venv .venv
.\.venv\Scripts\Activate.ps1
pip install -r requirements.txt
Copy-Item .env.example .env
uvicorn app:app --reload --host 0.0.0.0 --port 8000
```
Abra `http://localhost:8000`.

Para testar em outro dispositivo da mesma rede, use `http://IP_DO_PC:8000`.
O ESP32 não pode usar `localhost`: configure `API_BASE_URL` com o IP LAN do computador.

## Simulador
Na página Configurações, selecione `Simulador` e clique em `Iniciar simulador`.
O simulador envia leituras e recebe comandos exatamente pelos endpoints usados pelo ESP32 real.

## ESP32 real
1. Instale ArduinoJson (v7) no Library Manager.
2. Edite `firmware/esp32_voice_panel.ino`: Wi-Fi, URL do backend, pinos e leitura dos sensores.
3. Grave na placa ESP32-S3.
4. Na página Configurações, selecione `ESP32 real`.

O sketch traz um adaptador `executeVoiceAction()` para ligar às funções chamadas pela biblioteca de reconhecimento de voz do seu colega. Como o nome/API da biblioteca e o modelo do microfone ainda não foram informados, a chamada `onVoiceKeyword()` é o ponto de integração; não invente nem substitua a biblioteca já funcional.

## Endpoints
- `GET /api/status`
- `POST /api/source` body `{"source":"simulator"}` ou `{"source":"real"}`
- `POST /api/telemetry`
- `GET /api/telemetry/latest`
- `GET /api/telemetry/history`
- `POST /api/actuators/led` body `{"state":true}`
- `POST /api/actuators/led` body `{"state":false}`
- `POST /api/commands` body `{"command":"led","state":true,"origin":"panel"}`
- `GET /api/device/commands?device_id=esp32-001`
- `POST /api/device/ack` body `{"device_id":"esp32-001","command_id":"...","ok":true}`
- `POST /api/events/voice` body `{"device_id":"esp32-001","phrase":"ligar luz","action":"led_on"}`

## Segurança / rede
Este é um protótipo para rede local de laboratório. Não exponha a API diretamente à Internet sem autenticação, HTTPS e regras de firewall. O CORS aberto deve ser restringido antes de publicar.
