from fastapi import FastAPI, HTTPException
from fastapi.responses import HTMLResponse
from fastapi.staticfiles import StaticFiles
from pydantic import BaseModel
from dotenv import load_dotenv
from pathlib import Path
from collections import deque
from datetime import datetime, timezone
import asyncio, os, random, uuid

BASE = Path(__file__).resolve().parent
load_dotenv(BASE / ".env")

app = FastAPI(title=os.getenv("APP_NAME", "ESP32 Voice Control"))
app.mount("/static", StaticFiles(directory=BASE / "static"), name="static")

REAL_ID = os.getenv("REAL_DEVICE_ID", "esp32-001")
SIM_ID = os.getenv("SIMULATOR_DEVICE_ID", "esp32-simulator-001")
TIMEOUT = int(os.getenv("DEVICE_TIMEOUT_SECONDS", "12"))
state = {
    "source": os.getenv("ACTIVE_SOURCE", "simulator"),
    "devices": {},
    "led": False,
    "rgb_color": "off",
    "rgb_selected_color": "blue",
    "rgb_mode": "off",
    "button_state": False,
    "commands": deque(maxlen=100),
    "history": deque(maxlen=500),
    "events": deque(maxlen=100),
    "simulator_running": False,
}

def now():
    return datetime.now(timezone.utc).isoformat()

def active_id():
    return SIM_ID if state["source"] == "simulator" else REAL_ID

def device_online(device_id):
    d = state["devices"].get(device_id)
    if not d or not d.get("last_seen"):
        return False
    try:
        age = (datetime.now(timezone.utc) - datetime.fromisoformat(d["last_seen"])).total_seconds()
        return age <= TIMEOUT
    except Exception:
        return False

class SourceBody(BaseModel):
    source: str

class Telemetry(BaseModel):
    device_id: str
    temperature: float | None = None
    humidity: float | None = None
    pressure: float | None = None
    button_state: bool = False
    led_state: bool | None = None
    rgb_color: str | None = None
    rgb_selected_color: str | None = None
    rgb_mode: str = "solid"
    sensor_mode: str = "physical"
    rssi: int | None = None

class LedBody(BaseModel):
    state: bool

class CommandBody(BaseModel):
    command: str = "led"
    state: bool | None = None
    color: str | None = None
    origin: str = "panel"

class AckBody(BaseModel):
    device_id: str
    command_id: str
    ok: bool = True

class SimulatorButtonBody(BaseModel):
    state: bool

class VoiceEvent(BaseModel):
    device_id: str
    phrase: str
    action: str
    origin: str = "device"

@app.get("/", response_class=HTMLResponse)
def home():
    return (BASE / "static" / "index.html").read_text(encoding="utf-8")

@app.get("/health")
def health():
    return {"status": "ok", "service": "esp32-voice-panel"}

@app.get("/api/status")
def status():
    did = active_id()
    d = state["devices"].get(did, {})

    # A telemetria do dispositivo ativo é a fonte principal da interface.
    # O estado global é usado como fallback para o simulador e para eventos recentes.
    fallback_color = state["rgb_color"] if state["source"] == "simulator" else "off"
    fallback_selected = state["rgb_selected_color"] if state["source"] == "simulator" else "blue"
    fallback_mode = state["rgb_mode"] if state["source"] == "simulator" else "off"

    rgb_color = str(d.get("rgb_color", fallback_color) or "off").lower()
    selected_color = str(d.get("rgb_selected_color", fallback_selected) or "blue").lower()
    rgb_mode = str(d.get("rgb_mode", fallback_mode) or "off").lower()
    led_state = bool(d.get("led_state", rgb_color != "off" or rgb_mode == "dance"))
    if rgb_mode == "dance":
        led_state = True

    return {
        "source": state["source"], "device_id": did,
        "online": device_online(did) and (state["source"] != "simulator" or state["simulator_running"]),
        "last_seen": d.get("last_seen"),
        "led_state": led_state,
        "rgb_color": rgb_color,
        "rgb_selected_color": selected_color,
        "rgb_mode": rgb_mode,
        "sensor_mode": d.get("sensor_mode", "simulated" if state["source"] == "simulator" else "unknown"),
        "button_state": d.get("button_state", False),
        "simulator_running": state["simulator_running"],
        "temperature": d.get("temperature"), "humidity": d.get("humidity"),
        "pressure": d.get("pressure"), "rssi": d.get("rssi"),
    }

@app.post("/api/source")
def set_source(body: SourceBody):
    if body.source not in ("simulator", "real"):
        raise HTTPException(400, "source deve ser simulator ou real")
    state["source"] = body.source
    return status()

@app.post("/api/telemetry")
def telemetry(body: Telemetry):
    payload = body.model_dump()
    payload["last_seen"] = now()
    state["devices"][body.device_id] = payload
    if body.device_id == active_id():
        if body.led_state is not None:
            state["led"] = body.led_state
        if body.rgb_color is not None:
            state["rgb_color"] = body.rgb_color.lower()
        if body.rgb_selected_color is not None:
            state["rgb_selected_color"] = body.rgb_selected_color.lower()
        state["rgb_mode"] = body.rgb_mode.lower()
    state["history"].append({"timestamp": now(), **payload})
    return {"ok": True}

@app.get("/api/telemetry/latest")
def latest():
    return state["devices"].get(active_id(), {})

@app.get("/api/telemetry/history")
def history(limit: int = 100):
    return list(state["history"])[-max(1, min(limit, 500)):]

@app.post("/api/commands")
def create_command(body: CommandBody):
    if body.command == "led":
        if body.state is None:
            raise HTTPException(400, "O comando led exige state true ou false")
    elif body.command == "rgb":
        if not body.color or body.color.lower() not in {"off", "red", "green", "blue"}:
            raise HTTPException(400, "A cor RGB deve ser off, red, green ou blue")
    elif body.command != "dance":
        raise HTTPException(400, "Comando não suportado")

    color = body.color.lower() if body.color else None
    cmd = {
        "command_id": str(uuid.uuid4()), "device_id": active_id(),
        "command": body.command, "state": body.state, "color": color,
        "origin": body.origin, "created_at": now(), "status": "pending"
    }
    state["commands"].append(cmd)

    if state["source"] == "simulator":
        d = state["devices"].setdefault(SIM_ID, {})
        if body.command == "led":
            if body.state:
                state["rgb_color"] = state["rgb_selected_color"]
                description = f"LED RGB ligado ({state['rgb_selected_color']})"
            else:
                state["rgb_color"] = "off"
                description = "LED RGB desligado"
            state["rgb_mode"] = "solid" if body.state else "off"
        elif body.command == "rgb":
            if color != "off":
                state["rgb_selected_color"] = color
            state["rgb_color"] = color
            state["rgb_mode"] = "solid" if color != "off" else "off"
            description = f"LED RGB {color}"
        else:
            state["rgb_mode"] = "dance"
            state["rgb_color"] = state["rgb_selected_color"]
            description = "LED dance"
        d["rgb_color"] = state["rgb_color"]
        d["rgb_selected_color"] = state["rgb_selected_color"]
        d["rgb_mode"] = state["rgb_mode"]
        state["led"] = state["rgb_color"] != "off" or state["rgb_mode"] == "dance"
        d["led_state"] = state["led"]
        d["last_seen"] = now()
        cmd["status"] = "executed"
        cmd["executed_at"] = now()
        state["events"].appendleft({"time": now(), "text": f"{description} pelo {body.origin}"})

    return {"ok": True, "command": cmd}

@app.post("/api/actuators/led")
def led(body: LedBody):
    return create_command(CommandBody(command="led", state=body.state, origin="panel"))

@app.post("/api/actuators/rgb")
def rgb(body: dict):
    return create_command(CommandBody(command="rgb", color=body.get("color"), origin="panel"))

@app.get("/api/device/commands")
def device_commands(device_id: str):
    pending = [c for c in state["commands"] if c["device_id"] == device_id and c["status"] == "pending"]
    return {"commands": pending}

@app.post("/api/device/ack")
def ack(body: AckBody):
    for c in state["commands"]:
        if c["command_id"] == body.command_id and c["device_id"] == body.device_id:
            c["status"] = "executed" if body.ok else "failed"
            c["ack_at"] = now()

            # O ACK confirma que o ESP32 já aplicou o comando.
            # Atualiza o estado imediatamente, sem esperar a próxima telemetria.
            if body.ok:
                device = state["devices"].setdefault(body.device_id, {})
                command = c["command"]

                if command == "led":
                    if c["state"]:
                        selected = device.get("rgb_selected_color", state["rgb_selected_color"])
                        device["rgb_color"] = selected
                        device["rgb_mode"] = "solid"
                        device["led_state"] = True
                    else:
                        device["rgb_color"] = "off"
                        device["rgb_mode"] = "off"
                        device["led_state"] = False

                elif command == "rgb":
                    color = c["color"]
                    if color != "off":
                        device["rgb_selected_color"] = color
                        state["rgb_selected_color"] = color
                    device["rgb_color"] = color
                    device["rgb_mode"] = "solid" if color != "off" else "off"
                    device["led_state"] = color != "off"

                elif command == "dance":
                    device["rgb_mode"] = "dance"
                    device["led_state"] = True

                if body.device_id == active_id():
                    state["rgb_color"] = device.get("rgb_color", state["rgb_color"])
                    state["rgb_mode"] = device.get("rgb_mode", state["rgb_mode"])
                    state["rgb_selected_color"] = device.get("rgb_selected_color", state["rgb_selected_color"])
                    state["led"] = bool(device.get("led_state", False))

            return {"ok": True}
    raise HTTPException(404, "Comando não encontrado")

@app.post("/api/events/voice")
def voice_event(body: VoiceEvent):
    action = body.action.lower()
    device = state["devices"].setdefault(body.device_id, {})

    # Eventos do microfone embarcado já representam uma ação executada na placa.
    # Atualizar também led_state mantém a lâmpada da casa e o indicador RGB alinhados
    # mesmo antes da próxima telemetria periódica.
    if body.origin == "device" and body.device_id == active_id():
        if action in {"rgb_off", "rgb_red", "rgb_green", "rgb_blue"}:
            selected = action.removeprefix("rgb_")
            if selected != "off":
                state["rgb_selected_color"] = selected
                device["rgb_selected_color"] = selected
            state["rgb_color"] = selected
            state["rgb_mode"] = "off" if selected == "off" else "solid"
            state["led"] = selected != "off"
            device["rgb_color"] = selected
            device["rgb_mode"] = state["rgb_mode"]
            device["led_state"] = state["led"]

        elif action == "rgb_dance":
            current_color = device.get("rgb_color", state["rgb_color"])
            state["rgb_color"] = current_color
            state["rgb_mode"] = "dance"
            state["led"] = True
            device["rgb_color"] = current_color
            device["rgb_mode"] = "dance"
            device["led_state"] = True

        elif action == "led_on":
            selected = device.get("rgb_selected_color", state["rgb_selected_color"])
            state["rgb_selected_color"] = selected
            state["rgb_color"] = selected
            state["rgb_mode"] = "solid"
            state["led"] = True
            device["rgb_selected_color"] = selected
            device["rgb_color"] = selected
            device["rgb_mode"] = "solid"
            device["led_state"] = True

        elif action == "led_off":
            state["rgb_color"] = "off"
            state["rgb_mode"] = "off"
            state["led"] = False
            device["rgb_color"] = "off"
            device["rgb_mode"] = "off"
            device["led_state"] = False

    event = {"time": now(), "device_id": body.device_id, "phrase": body.phrase, "action": body.action}
    state["events"].appendleft(event)
    return {"ok": True}

@app.get("/api/events")
def events():
    return list(state["events"])

@app.post("/api/simulator/start")
def simulator_start():
    state["simulator_running"] = True
    return {"ok": True, "running": True}

@app.post("/api/simulator/stop")
def simulator_stop():
    state["simulator_running"] = False
    state["events"].appendleft({"time": now(), "text": "Simulador desligado — dispositivo offline"})
    return {"ok": True, "running": False, "online": False}

@app.post("/api/simulator/button")
def simulator_button(body: SimulatorButtonBody):
    if state["source"] != "simulator":
        raise HTTPException(409, "Selecione o simulador antes de alterar o botão virtual")
    device = state["devices"].setdefault(SIM_ID, {})
    device["button_state"] = body.state
    device["last_seen"] = now()
    return {"ok": True, "button_state": body.state, "device_id": SIM_ID}

@app.on_event("startup")
async def simulator_loop():
    async def loop():
        while True:
            if state["source"] == "simulator" and state["simulator_running"]:
                d = state["devices"].get(SIM_ID, {})
                payload = Telemetry(
                    device_id=SIM_ID,
                    temperature=round(23.5 + random.uniform(-0.5, 0.8), 1),
                    humidity=round(52 + random.uniform(-2, 2), 1),
                    pressure=round(1012 + random.uniform(-1, 1), 1),
                    button_state=d.get("button_state", False),
                    led_state=state["rgb_color"] != "off" or state["rgb_mode"] == "dance",
                    rgb_color=state["rgb_color"],
                    rgb_selected_color=state["rgb_selected_color"],
                    rgb_mode=state["rgb_mode"],
                    sensor_mode="simulated",
                    rssi=-45
                )
                telemetry(payload)
            await asyncio.sleep(2)
    asyncio.create_task(loop())

@app.get("/api/links")
def links():
    return {
        "repo": os.getenv("PANEL_REPOSITORY_URL", ""),
        "report": os.getenv("PANEL_REPORT_URL", ""),
        "node": os.getenv("NODE_RED_URL", ""),
        "nora": os.getenv("SMART_NORA_URL", "")
    }
