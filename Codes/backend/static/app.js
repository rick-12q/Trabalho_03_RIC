const $ = (id) => document.getElementById(id);
let voiceRecognition = null;
let currentStatus = {};

let sourceSelectionPending = false;
let sourceInitialized = false;
const api = async (path, options={}) => {
  const res = await fetch(path, {headers:{"Content-Type":"application/json"}, ...options});
  if (!res.ok) throw new Error(await res.text());
  return res.json();
};
const post = (path, body={}) => api(path,{method:"POST",body:JSON.stringify(body)});
function navigate(page){
  document.querySelectorAll(".page").forEach(p=>p.classList.toggle("active",p.id===`page-${page}`));
  document.querySelectorAll(".nav-item").forEach(b=>b.classList.toggle("active",b.dataset.page===page));
  $("pageTitle").textContent = ({home:"Visão geral",config:"Configurações",links:"Acessos"})[page];
}
document.querySelectorAll(".nav-item").forEach(b=>b.addEventListener("click",()=>navigate(b.dataset.page)));
function setOnline(online){
  $("sideDot").classList.toggle("online",online); $("topDot").classList.toggle("online",online);
  $("topStatus").textContent=online?"Conectado":"Offline";
  $("sideStatus").textContent=online?"Dispositivo conectado":"Dispositivo offline";
  $("connection").textContent=online?"Online":"Offline";
  $("configIndicator").classList.toggle("online",online);
  $("devicePill").textContent=online?"ONLINE":"OFFLINE";
  $("devicePill").classList.toggle("online",online);
  $("serviceDevice").textContent=online?"● Online":"● Offline";
}
function fmt(v,d=1){return v===null||v===undefined||!Number.isFinite(Number(v))?"--":Number(v).toFixed(d)}
function updateHouseSensors(s){
 const hasReading=s.temperature!==null&&s.temperature!==undefined;
 const values={houseTemperature:fmt(s.temperature),houseHumidity:fmt(s.humidity),housePressure:fmt(s.pressure,1)};
 for(const [id,value] of Object.entries(values)) $(id).textContent=value;
 const active=!!s.online&&hasReading;
 for(const id of ["temperatureSensorDot","humiditySensorDot","pressureSensorDot"]) $(id).classList.toggle("sensor-online",active);
 $("sensorSourceLabel").textContent=s.source==="simulator"?"Origem: ESP32 virtual":"Origem: ESP32-S3 físico";
 $("sensorUpdateLabel").textContent=s.last_seen?`Última leitura: ${new Date(s.last_seen).toLocaleTimeString("pt-BR")}`:"Sem leitura recebida";
}
async function refresh(){
 try{
  const s=await api("/api/status"); currentStatus=s; setOnline(s.online);
  $("temperature").textContent=fmt(s.temperature); $("humidity").textContent=fmt(s.humidity);
  $("pressure").textContent=fmt(s.pressure,1); updateHouseSensors(s);
  $("lastSeen").textContent=s.last_seen?`Atualizado ${new Date(s.last_seen).toLocaleTimeString("pt-BR")}`:"Aguardando dados";
  if (!sourceInitialized && !sourceSelectionPending) {
    $("sourceSelect").value = s.source;
    sourceInitialized = true;
  } $("deviceName").textContent=s.device_id;
  $("deviceDetail").textContent=s.source==="simulator"?"Simulador local":"ESP32-S3 físico";
  $("ledToggle").classList.toggle("on",!!s.led_state); $("ledText").textContent=s.led_state?"Ligada":"Desligada";
  $("bulbIcon").style.color=s.led_state?"#e9bd69":"#85949d";
  $("lamp").classList.toggle("on",!!s.led_state); $("lamp").classList.toggle("off",!s.led_state);
  $("windowGlow").style.opacity=s.led_state?".55":".12";
  $("buttonText").textContent=s.button_state?"Pressionado":"Não pressionado";
  $("buttonChip").textContent=s.button_state?"ATIVO":"INATIVO"; $("buttonChip").classList.toggle("active",!!s.button_state);
  $("simButton").hidden=s.source!=="simulator";
  $("simButton").textContent=s.button_state?"Soltar botão":"Pressionar botão";
  $("simButton").setAttribute("aria-pressed",String(!!s.button_state));
  $("simState").textContent=s.simulator_running?"Em execução":"Parado";
  document.querySelector(".pulse-dot").classList.toggle("running",s.simulator_running);
  await refreshEvents();
 }catch(e){setOnline(false);console.warn(e)}
}
async function refreshEvents(){
 const [events,history]=await Promise.all([api("/api/events"),api("/api/telemetry/history?limit=8")]);
 const list=$("eventList");
 const rows=[...events.map(e=>({time:e.time,text:e.phrase?`Voz: “${e.phrase}” → ${e.action}`:e.text})),...history.slice(-3).map(h=>({time:h.timestamp,text:h.temperature==null?"Telemetria recebida do ESP32":`Sensores da casa · ${h.temperature} °C / ${h.humidity}% / ${h.pressure} hPa`}))].slice(0,5);
 list.innerHTML=rows.length?rows.map(e=>`<div class="event"><i class="event-mark"></i><span>${escapeHtml(e.text||"Evento")}</span><time>${new Date(e.time).toLocaleTimeString("pt-BR")}</time></div>`).join(""):'<div class="empty">Nenhum evento registrado ainda.</div>';
 const latestVoice=events.find(e=>e.phrase); $("lastVoice").textContent=latestVoice?`“${latestVoice.phrase}” · ${latestVoice.action}`:"Nenhum comando recebido.";
}
function escapeHtml(s){return String(s).replace(/[&<>"']/g,c=>({"&":"&amp;","<":"&lt;",">":"&gt;",'"':"&quot;","'":"&#39;"}[c]))}
$("ledToggle").addEventListener("click",async()=>{try{await post("/api/actuators/led",{state:!currentStatus.led_state});await refresh()}catch(e){alert("Não foi possível enviar o comando: "+e.message)}});
$("simButton").addEventListener("click",async()=>{
 const nextState=!currentStatus.button_state;
 try{await post("/api/simulator/button",{state:nextState});await refresh()}
 catch(e){alert("Não foi possível alterar o botão virtual: "+e.message)}
});
$("sourceSelect").addEventListener("change", () => {
  sourceSelectionPending = true;
});

$("applySource").onclick = async () => {
  const selectedSource = $("sourceSelect").value;

  try {
    const result = await post("/api/source", {
      source: selectedSource
    });

    currentStatus = result;

    sourceSelectionPending = false;
    sourceInitialized = true;

    $("sourceSelect").value = result.source;

    await refresh();

  } catch (error) {
    alert("Não foi possível alterar a fonte: " + error.message);

    sourceSelectionPending = false;
    sourceInitialized = false;

    await refresh();
  }
};
$("refreshStatus").onclick=refresh;$("refreshBtn").onclick=refresh;
$("startSim").onclick=async()=>{await post("/api/simulator/start");await refresh()};
$("stopSim").onclick=async()=>{await post("/api/simulator/stop");await refresh()};
function setupLinks(){
 const cfg={repo:"repoLink",report:"reportLink"};
 api("/api/links").then(v=>{
  for(const [key,id] of Object.entries(cfg)){
   const a=$(id);
   if(v[key]){a.href=v[key]}
   else{a.href="#";a.addEventListener("click",e=>{e.preventDefault();alert("Configure este endereço em backend/.env e reinicie o servidor.")},{once:true})}
  }
 }).catch(()=>{});
}
const SpeechRecognition=window.SpeechRecognition||window.webkitSpeechRecognition;
async function handleSpeech(text){
 const phrase=text.toLowerCase().normalize("NFD").replace(/[\u0300-\u036f]/g,"");
 $("transcript").textContent=`Reconhecido: “${text}”`;
 let state=null;
 if(/(ligar|acender|liga).*(luz|led)|(luz|led).*(ligar|acender)/.test(phrase))state=true;
 if(/(desligar|apagar|desliga).*(luz|led)|(luz|led).*(desligar|apagar)/.test(phrase))state=false;
 const action=state===true?"led_on":state===false?"led_off":"recognized";
 try{
  await post("/api/events/voice",{device_id:currentStatus.device_id||"esp32-simulator-001",phrase:text,action});
  if(state!==null) await post("/api/commands",{command:"led",state,origin:"browser-voice"});
  await refresh();
 }catch(e){
  $("micHint").textContent="Falha ao enviar o comando ao backend: "+e.message;
  console.error(e);
 }
}
$("startVoice").onclick=()=>{
 if(!SpeechRecognition){$("micHint").textContent="Este navegador não oferece Web Speech API. Use Chrome/Edge e localhost ou HTTPS.";return}
 if(!voiceRecognition){voiceRecognition=new SpeechRecognition();voiceRecognition.lang="pt-BR";voiceRecognition.continuous=true;voiceRecognition.interimResults=false;voiceRecognition.onresult=e=>{const t=e.results[e.results.length-1][0].transcript;handleSpeech(t)};voiceRecognition.onerror=e=>$("micHint").textContent=`Erro: ${e.error}`;voiceRecognition.onend=()=>{$("micStatus").textContent="Microfone desligado";$("micButton").classList.remove("listening")}}
 voiceRecognition.start();$("micStatus").textContent="Ouvindo…";$("micHint").textContent="Diga: ligar luz ou desligar luz";$("micButton").classList.add("listening");
};
$("stopVoice").onclick=()=>{if(voiceRecognition)voiceRecognition.stop();$("micStatus").textContent="Microfone desligado";$("micButton").classList.remove("listening")};
$("clock").textContent=new Date().toLocaleDateString("pt-BR",{day:"2-digit",month:"short",year:"numeric"});
setupLinks();refresh();setInterval(refresh,2500);
