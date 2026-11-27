# Integração da voz embarcada

O reconhecimento de keywords já executado no ESP32-S3 permanece no firmware do seu colega. A ideia é não implementar um segundo motor de reconhecimento embarcado.

Exemplo conceitual:
```cpp
void quandoKeywordLigarLuz() {
    onVoiceKeyword("LIGAR_LUZ");
}
```

Associe cada keyword existente a uma ação:
- "LIGAR_LUZ" → `onVoiceKeyword("LIGAR_LUZ")`
- "DESLIGAR_LUZ" → `onVoiceKeyword("DESLIGAR_LUZ")`

A função `onVoiceKeyword()` altera o LED e registra o comando na API. Para acionar relé, servo ou outro atuador, crie comandos específicos no backend e no firmware, sempre validando o identificador do comando.

O reconhecimento de voz do navegador na página Config é uma função separada: usa Web Speech API do Chrome/Edge e envia comandos HTTP ao backend. Não é o microfone do ESP32.

## Leituras ambientais exibidas na casinha

O painel apresenta temperatura, umidade relativa e pressão atmosférica tanto nos indicadores gerais quanto nos cartões de sensores abaixo da ilustração da casa. O navegador consulta `/api/status` automaticamente e atualiza esses valores a cada 2,5 segundos.

O ESP32 deve enviar as três grandezas para `POST /api/telemetry` no formato JSON abaixo (os valores são apenas ilustrativos):

```json
{
  "device_id": "esp32-001",
  "temperature": 24.6,
  "humidity": 58.2,
  "pressure": 1012.8,
  "button_state": false,
  "led_state": true,
  "rssi": -55
}
```

Unidades esperadas: temperatura em °C, umidade em porcentagem relativa (%) e pressão em hPa. Os nomes das propriedades devem ser exatamente `temperature`, `humidity` e `pressure`. Na tela Configurações, selecione `ESP32-S3 físico` para que o painel exiba os dados enviados pelo dispositivo real. Os indicadores dos sensores ficam verdes quando o dispositivo está conectado e há uma leitura disponível.
