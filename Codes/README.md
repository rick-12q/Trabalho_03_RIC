# Codes — painel ESP32-S3 e integração FastAPI

Este diretório contém o backend/painel, o firmware ESP32-S3 e a integração de rede. O firmware recomendado está em `firmware/esp32s3_voice_platformio`.

## Arquitetura
- ESP32-S3: reconhecimento offline com INMP441 + ESP-SR (WakeNet/MultiNet).
- BLE: provisiona SSID e senha do hotspot Wi-Fi do notebook na primeira inicialização.
- Wi-Fi: o ESP recebe seu IP por DHCP e identifica o IP do notebook pelo gateway do hotspot Windows.
- FastAPI: executa no notebook na porta 8000; recebe telemetria/eventos e entrega comandos.
- Painel: HTML/CSS/JS servido pelo FastAPI.

## Iniciar o backend no Windows
Execute `start_backend.bat` dentro desta pasta ou use:

```powershell
cd backend
py -m venv .venv
.\.venv\Scripts\Activate.ps1
pip install -r requirements.txt
Copy-Item .env.example .env
uvicorn app:app --host 0.0.0.0 --port 8000
```

Abra `http://localhost:8000` e selecione **ESP32 real** em Configurações quando a placa estiver conectada.

## Firmware recomendado
Abra `firmware/esp32s3_voice_platformio` no VS Code com PlatformIO. O projeto usa o framework ESP-IDF dentro do PlatformIO para preservar os componentes originais do ESP-SR. Consulte o README dessa pasta para provisionamento BLE, compilação e gravação dos modelos de voz.

## Hotspot do notebook
Ative o Hotspot móvel do Windows e use o aplicativo Espressif **ESP BLE Provisioning** no celular para enviar as credenciais ao ESP. O Bluetooth é usado somente na configuração inicial; a telemetria e os comandos usam Wi-Fi. O gateway DHCP do hotspot do Windows é usado como endereço do backend no notebook.

## Observações
- O ESP32-S3 não cria Bluetooth PAN; o hotspot é Wi-Fi do notebook.
- Não há sensor de temperatura/umidade/pressão especificado no hardware atual. O ESP envia esses campos como nulos até que o sensor real seja identificado.
- A API atual é um protótipo local com estado em memória. Não exponha a porta 8000 à Internet sem autenticação e HTTPS.
