// Coloque este código em um nó Function após o nó Smart NORA.
// Ajuste somente a leitura de msg.payload ao formato real emitido pelo nó NORA.
const p = msg.payload || {};
// Exemplos de normalização; confira o Debug do Node-RED antes de usar.
const state = (p.state === true || p.state === "ON" || p.value === true);
msg.method = "POST";
msg.url = "http://127.0.0.1:8000/api/commands";
msg.headers = {"Content-Type":"application/json"};
msg.payload = {command:"led", state:state, origin:"google-home"};
return msg;
// Ligue a saída a um nó HTTP Request configurado para usar msg.method/msg.url.
