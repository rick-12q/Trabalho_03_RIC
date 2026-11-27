@echo off
setlocal
cd /d "%~dp0"

echo ==========================================
echo  ESP32 Voice Panel - inicializacao
echo ==========================================
echo.

powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0start_hotspot.ps1"
if errorlevel 1 (
  echo.
  echo O hotspot nao foi iniciado. O backend nao sera iniciado.
  pause
  exit /b 1
)

echo.
echo Iniciando FastAPI...
cd /d "%~dp0backend"

if not exist .venv\Scripts\python.exe (
  py -m venv .venv
  if errorlevel 1 goto :error
  call .venv\Scripts\activate.bat
  python -m pip install --upgrade pip
  pip install -r requirements.txt
  if errorlevel 1 goto :error
) else (
  call .venv\Scripts\activate.bat
)

if not exist .env copy .env.example .env

echo.
echo Painel: http://localhost:8000
echo API:    http://localhost:8000/health
echo.
uvicorn app:app --host 0.0.0.0 --port 8000
pause
exit /b 0

:error
echo Falha ao preparar o ambiente Python.
pause
exit /b 1
