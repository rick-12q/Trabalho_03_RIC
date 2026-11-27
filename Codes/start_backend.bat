@echo off
cd /d "%~dp0backend"
if not exist .venv\Scripts\python.exe (
  py -m venv .venv
  call .venv\Scripts\activate.bat
  python -m pip install --upgrade pip
  pip install -r requirements.txt
) else (
  call .venv\Scripts\activate.bat
)
if not exist .env copy .env.example .env
uvicorn app:app --reload --host 0.0.0.0 --port 8000
pause
