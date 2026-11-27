# ESP32-S3 Voice + BLE provisioning + FastAPI (PlatformIO)

Este projeto mantém o reconhecimento de voz offline original (INMP441 + ESP-SR/WakeNet/MultiNet), acrescenta provisionamento Wi-Fi por Bluetooth Low Energy e integra a FastAPI que já existe em `Codes/backend`.

## Como funciona a rede

1. Ative o **Hotspot móvel** do Windows no notebook.
2. Na primeira inicialização, o ESP32 anuncia um serviço BLE chamado `ESP32-VOICE-XXXX`.
3. No celular, abra o aplicativo **ESP BLE Provisioning** da Espressif, conecte ao ESP e envie o SSID e a senha do hotspot do notebook.
4. O ESP conecta ao Wi-Fi e recebe seu IP via DHCP.
5. Como o gateway DHCP do hotspot do Windows é o notebook, o firmware usa automaticamente o IP do gateway como endereço da FastAPI na porta 8000.
6. Nas próximas inicializações, as credenciais ficam salvas em NVS e o ESP reconecta sozinho.

**Importante:** o BLE é usado para configurar o Wi-Fi. A comunicação de dados com a FastAPI ocorre por Wi-Fi. O ESP32-S3 não cria Bluetooth PAN nem substitui o hotspot Wi-Fi do Windows.

O firmware usa o gateway como endereço do notebook. Isso é adequado para o Hotspot móvel do Windows. Se você usar outro roteador em vez do hotspot do notebook, o gateway será o roteador e será necessário configurar o endereço do servidor manualmente.

## Hardware considerado

- ESP32-S3 N16R8 (16 MB flash + 8 MB PSRAM octal).
- INMP441: SCK/BCLK GPIO 5, WS GPIO 4, SD GPIO 6; L/R em GND para um microfone.
- Saída de luz/relé GPIO 2.
- RGB WS2812: GPIO 48 (DevKitC-1 v1.0) ou GPIO 38 (v1.1).

O firmware não inventa leituras de temperatura, umidade ou pressão: esses campos são enviados como `null` porque nenhum sensor físico foi especificado. Quando o modelo do sensor for confirmado, a leitura real pode ser adicionada.

## Abrir no VS Code / PlatformIO

Abra diretamente esta pasta:

`Codes/firmware/esp32s3_voice_platformio`

O projeto usa framework **ESP-IDF** dentro do PlatformIO. Não é um sketch Arduino `.ino`: assim os componentes ESP-SR e os modelos offline originais continuam integrados.

No PlatformIO:
- Environment: `esp32-s3-n16r8`
- Build
- Upload
- Monitor (115200 baud)

Requisitos: PlatformIO, ESP-IDF toolchain instalado pelo PlatformIO e placa ESP32-S3 N16R8. A primeira compilação baixa as dependências do ESP-SR.

## Modelos ESP-SR

A partição `model` é necessária para WakeNet/MultiNet. Depois do primeiro build, localize `srmodels.bin` dentro da pasta de componentes gerenciados do ESP-SR e grave-o no offset `0x310000` (início da partição model) usando esptool. Sem esse arquivo, o firmware compila, mas o mecanismo de voz não consegue carregar os modelos.

Exemplo PowerShell (ajuste o caminho do arquivo e a porta COM):
```powershell
python -m esptool --chip esp32s3 --port COM3 --baud 460800 write_flash 0x310000 "CAMINHO_COMPLETO\srmodels.bin"
```

A partição de aplicação termina em 0x310000; não altere o tamanho/offset sem ajustar `partitions.csv`.

## FastAPI no notebook

No PowerShell:
```powershell
cd Codes\backend
py -m venv .venv
.\.venv\Scripts\Activate.ps1
pip install -r requirements.txt
Copy-Item .env.example .env
uvicorn app:app --host 0.0.0.0 --port 8000
```

No painel, selecione **ESP32 real**. Libere a porta TCP 8000 no Firewall do Windows para redes privadas. Não use `localhost` no firmware: ele descobre o endereço do notebook pelo gateway DHCP do hotspot.

## Provisionamento BLE

- Nome do serviço: `ESP32-VOICE-XXXX` (sufixo depende do MAC).
- Security: 1.
- Proof of Possession: `voice-setup-2026`.
- Aplicativo: ESP BLE Provisioning (Espressif).

Se o ESP já tiver credenciais salvas, ele não anuncia o serviço de provisionamento e tenta reconectar. Para trocar a rede, apague a NVS (isso também pode apagar dados salvos; depois confira e regrave `srmodels.bin` se necessário) ou implemente um procedimento de reset de provisionamento antes de mudar de rede.

## Comandos de voz preservados

Diga **“Hi ESP”** e depois, em inglês:
- turn on the light
- turn off the light
- toggle the light
- led red / led green / led blue / led off
- what time is it
- stop

Os comandos de voz continuam sendo reconhecidos localmente. O firmware envia eventos para `POST /api/events/voice`, telemetria para `POST /api/telemetry` e consulta comandos remotos em `GET /api/device/commands`.

## Limitações atuais

- A API existente guarda o estado em memória; ao reiniciar o backend, o histórico/comandos pendentes são perdidos.
- O comando remoto atual controla GPIO 2 (saída de luz/relé).
- O firmware considera o gateway como o notebook, o que corresponde ao Mobile Hotspot do Windows.
- A porta 8000 precisa estar acessível na rede privada do Windows.
