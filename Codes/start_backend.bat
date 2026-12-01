@echo off
setlocal
cd /d "%~dp0"


title ESP32 Voice Panel - Inicializacao

echo.
echo ==========================================
echo  ESP32 VOICE PANEL
echo ==========================================
echo.

REM ==================================================
REM 1. Inicializar hotspot
REM ==================================================

powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0start_hotspot.ps1"

if errorlevel 1 (
echo.
echo O HOTSPOT NAO FOI INICIADO AUTOMATICAMENTE.
echo.
echo Ative manualmente em:
echo Configuracoes ^> Rede e Internet ^> Hotspot movel
echo.
echo Configure o SSID e a senha do hotspot_config.h.
echo.

choice /C SN /N /M "Deseja continuar com o FastAPI? [S/N]: "

if errorlevel 2 (
echo Inicializacao cancelada.
pause
exit /b 1
)
)

REM ==================================================
REM 2. Entrar na pasta backend
REM ==================================================

cd /d "%~dp0backend"

if not exist "app.py" (
echo ERRO: app.py nao encontrado.
pause
exit /b 1
)

if not exist "requirements.txt" (
echo ERRO: requirements.txt nao encontrado.
pause
exit /b 1
)

REM ==================================================
REM 3. Criar ambiente virtual
REM ==================================================

if not exist ".venv\Scripts\python.exe" (
echo Criando ambiente virtual...

py -m venv .venv

if errorlevel 1 goto :error
)

REM ==================================================
REM 4. Ativar ambiente
REM ==================================================

call ".venv\Scripts\activate.bat"

if errorlevel 1 goto :error

REM ==================================================
REM 5. Instalar dependencias
REM ==================================================

echo.
echo Verificando dependencias...

python -m pip install --upgrade pip

if errorlevel 1 goto :error

pip install -r requirements.txt

if errorlevel 1 goto :error

REM ==================================================
REM 6. Criar .env
REM ==================================================

if not exist ".env" (
if exist ".env.example" (
copy ".env.example" ".env" >nul
)
)

REM ==================================================
REM 7. Iniciar FastAPI
REM ==================================================

echo.
echo ==========================================
echo  FASTAPI INICIADO
echo ==========================================
echo.
echo Painel: http://localhost:8000
echo API:    http://localhost:8000/health
echo.
echo Aguardando conexoes...
echo.

uvicorn app:app --host 0.0.0.0 --port 8000

pause
exit /b 0

:error

echo.
echo ERRO AO INICIAR O BACKEND.
echo Verifique Python e requirements.txt.
echo.

pause
exit /b 1
