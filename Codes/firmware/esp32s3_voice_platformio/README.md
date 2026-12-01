# Firmware ESP32-S3 — PlatformIO + ESP-IDF

Este firmware preserva os componentes originais de `Codes_ESP`: INMP441, ESP-SR (WakeNet/MultiNet), controle GPIO e RGB WS2812. Também conecta ao hotspot do notebook e integra a FastAPI.

## Hardware original preservado

| Função | GPIO |
|---|---:|
| INMP441 SCK/BCLK | 5 |
| INMP441 WS/LRCLK | 4 |
| INMP441 SD | 6 |
| Luz/relé | 2 |
| WS2812 RGB (DevKitC-1 v1.0) | 48 |
| LED de status externo | desativado (-1) |

Microfone único, 16 kHz, L/R em GND, ganho shift 16. Para DevKitC-1 v1.1, confirme se o RGB onboard está no GPIO 38 e altere `CONFIG_VA_RGB_LED_GPIO`.

## Hotspot e credenciais

1. Copie `Codes/hotspot_config.example.h` para `Codes/hotspot_config.h`.
2. Edite `HOTSPOT_SSID` e `HOTSPOT_PASSWORD` no arquivo novo.
3. Use exatamente os mesmos dados no hotspot que o script do Windows vai configurar.
4. O `Codes/start_backend.bat` chama `start_hotspot.ps1`, que configura e inicia o Mobile Hotspot do Windows usando a API nativa de tethering.
5. O ESP usa as mesmas credenciais compiladas em `hotspot_config.h`, conecta por Wi-Fi e recebe seu IP via DHCP.
6. O gateway DHCP do hotspot é usado pelo ESP como IP do notebook/servidor FastAPI na porta 8000.

O SSID/senha do hotspot são próprios. Eles não são necessariamente os dados da rede Wi-Fi à qual o notebook está conectado. O Windows compartilha a conexão de Internet ativa através do hotspot, mas publica uma rede com nome/senha configurados separadamente.

Se a API de tethering do Windows ou o adaptador não suportar início automático, ative manualmente Configurações > Rede e Internet > Hotspot móvel e rode novamente o BAT.

## Compilar no PlatformIO

Abra esta pasta no VS Code. Selecione `esp32-s3-n16r8`, compile, faça upload e abra o monitor serial (115200).

O projeto usa `framework = espidf` intencionalmente: o reconhecimento offline ESP-SR original não é um sketch Arduino simples.

## Modelos de voz

A partição `model` é necessária para WakeNet/MultiNet. O projeto original grava `srmodels.bin` nessa partição durante o fluxo `idf.py flash`. No PlatformIO, confirme se o arquivo de modelos foi gerado/obtido pelo componente ESP-SR e grave-o no offset `0x310000`:

```powershell
python -m esptool --chip esp32s3 --port COM3 --baud 460800 write_flash 0x310000 "CAMINHO_COMPLETO\srmodels.bin"
```

Sem os modelos na partição, o firmware pode iniciar, mas o reconhecimento de voz não consegue carregar WakeNet/MultiNet.

## Comandos de voz

Diga `Hi ESP` e depois:
- `turn on the light`
- `turn off the light`
- `toggle the light`
- `Led blue on`, `Led green on`, `Led red on`, `Led off`, `Led dance`
- `what time is it`
- `stop`

## Controle RGB

Os botões de cor do painel enviam a cor escolhida ao ESP32-S3 e acendem o LED RGB onboard. O controle **Luz interna** liga/desliga esse mesmo LED, preservando a última cor selecionada. A ilustração da casa acompanha a cor e o estado reportados pela placa. `Led dance` alterna vermelho, verde e azul; um novo comando de cor ou `Led off` encerra a animação.

## API

- Telemetria: `POST /api/telemetry`
- Comandos: `GET /api/device/commands?device_id=esp32-001`
- ACK: `POST /api/device/ack`
- Eventos de voz: `POST /api/events/voice`

Não há sensor físico de temperatura, umidade ou pressão definido no projeto de hardware fornecido; esses campos são enviados como `null` em vez de inventar medições.
