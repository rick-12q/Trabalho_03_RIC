# Node-RED + Smart NORA

## Papel de cada bloco
1. **Inject**: inicia leituras periódicas ou dispara teste manual.
2. **HTTP Request**: consulta `GET http://127.0.0.1:8000/api/status`.
3. **JSON**: converte texto JSON em objeto (se o HTTP Request já devolver objeto, não é necessário).
4. **Function**: escolhe quais campos serão publicados/encaminhados.
5. **Debug**: permite inspecionar `msg.payload` no painel Debug.
6. **Smart NORA**: exponha entidades virtuais (por exemplo, um interruptor "Luz da casa") ao Google Home. A configuração exata do nó depende da versão/serviço NORA instalada.

## Fluxo de comando
Google Home recebe a frase → Smart NORA interpreta e aciona a entidade virtual → nó NORA no Node-RED gera evento → Function traduz o evento para `{command:"led", state:true|false}` → HTTP Request faz POST em `http://127.0.0.1:8000/api/commands`.

## Importante
Smart NORA/NORA não é um endpoint REST genérico que possa ser inventado. Instale e configure o serviço/nó NORA seguindo a documentação da versão que estiver usando. Depois conecte a saída do nó NORA ao Function de tradução. O JSON `flows-template.json` abaixo contém a parte HTTP/diagnóstico, não finge incluir credenciais nem IDs de dispositivo NORA.
