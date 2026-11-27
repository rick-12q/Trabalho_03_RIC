# Codes — painel ESP32-S3 e integração FastAPI

Este diretório contém o backend/painel, o firmware ESP32-S3 e a inicialização automática do hotspot Wi-Fi do notebook.

## Arquitetura
- ESP32-S3: reconhecimento offline com INMP441 + ESP-SR (WakeNet/MultiNet).
- Notebook: inicia o Mobile Hotspot do Windows ao executar `start_backend.bat`.
- Hotspot: SSID e senha próprios, definidos uma única vez em `hotspot_config.h`.
- ESP32: conecta automaticamente ao hotspot, recebe IP por DHCP e usa o gateway como endereço do notebook.
- FastAPI: recebe telemetria/eventos e disponibiliza comandos para o ESP.

## Configuração inicial
1. Copie `hotspot_config.example.h` para `hotspot_config.h`.
2. Edite SSID e senha no arquivo novo. Use uma senha WPA2 de 8 a 63 caracteres.
3. Compile e grave o firmware em `firmware/esp32s3_voice_platformio`.
4. Execute `start_backend.bat`. Ele configura/inicia o hotspot e depois inicia a FastAPI.

O hotspot tem SSID e senha próprios; não são automaticamente os mesmos da rede Wi-Fi à qual o notebook está conectado. O Windows compartilha a conexão ativa através do hotspot.

## Firmware
Abra `firmware/esp32s3_voice_platformio` no VS Code com PlatformIO. O projeto usa ESP-IDF para preservar os componentes ESP-SR originais. Consulte o README dessa pasta para pinos, gravação dos modelos e comandos de voz.

## Backend
O BAT cria o ambiente virtual Python, instala os requisitos, cria `.env` se necessário e inicia o servidor em `0.0.0.0:8000`. Acesse `http://localhost:8000`.

## Observações
- O ESP32-S3 não cria Bluetooth PAN; a rede de dados é Wi-Fi.
- A automação do hotspot depende do suporte do adaptador e da API Mobile Hotspot do Windows. Se não iniciar, ative-o manualmente em Configurações > Rede e Internet > Hotspot móvel.
- Não há sensor físico de temperatura/umidade/pressão especificado. Esses campos são enviados como nulos.
- A API é um protótipo local com estado em memória. Não exponha a porta 8000 à Internet sem autenticação e HTTPS.
