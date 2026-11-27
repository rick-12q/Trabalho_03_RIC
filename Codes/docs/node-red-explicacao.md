# Como o Node-RED participa do sistema

Node-RED é um ambiente de programação visual orientado a mensagens. Cada nó executa uma etapa e passa um objeto `msg` ao próximo nó. O conteúdo mais usado é `msg.payload`; também podem existir `msg.topic`, `msg.url`, `msg.headers` etc.

## Fluxo de telemetria
1. Inject gera um disparo periódico.
2. HTTP Request consulta a API FastAPI.
3. A resposta chega em `msg.payload`.
4. Function seleciona os campos úteis e padroniza a mensagem.
5. Debug mostra o objeto; outros nós podem armazená-lo, publicar MQTT ou atualizar dashboards.

## Fluxo de comando
1. O usuário fala com Google Home.
2. Smart NORA expõe uma entidade virtual (por exemplo, "Luz da casa") ao Google Home.
3. O usuário diz "Ok Google, ligar luz da casa".
4. O serviço NORA encaminha a mudança ao nó NORA no Node-RED.
5. Um Function traduz o evento para o contrato do projeto.
6. HTTP Request envia `POST /api/commands`.
7. O backend cria um comando pendente para o dispositivo selecionado.
8. ESP32 consulta `GET /api/device/commands`, executa a ação física e confirma em `POST /api/device/ack`.

## Por que usar o mesmo contrato
O painel, Node-RED e Google Home não controlam pinos diretamente. Eles enviam comandos à API. A API escolhe o dispositivo ativo e o ESP32 executa a ação. Isso evita que cada interface tenha uma lógica diferente.

## Teste manual
- Importe `flows-template.json` em Menu → Import.
- Abra o painel Debug.
- Confirme a URL do backend.
- Injete o fluxo e veja `device_id`, `online`, sensores e LED.
- Para comandos Google Home, configure o nó Smart NORA e inspecione primeiro o objeto real recebido no Debug. Adapte o Function ao payload real da sua instalação.
