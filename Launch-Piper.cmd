@echo off
setlocal
cd /d "%~dp0"
set "PYTHONUTF8=1"
set "VENV=%LOCALAPPDATA%\BuzzRecomp\Narrator\piper-env"
if not exist "dist\BuzzQuizWorldRecomp.exe" (
  echo Prepare the game from this version before launching Piper.
  exit /b 1
)
if not exist "%VENV%\Scripts\python.exe" (
  python -m venv "%VENV%" || exit /b 1
)
"%VENV%\Scripts\python.exe" -c "from importlib.metadata import version; import sys; sys.exit(version('piper-tts')!='1.9.2')" >nul 2>nul
if errorlevel 1 (
  "%VENV%\Scripts\python.exe" -m pip install --only-binary=:all: piper-tts==1.9.2 || exit /b 1
)
if not exist "dist\narrator" mkdir "dist\narrator"
for %%F in (narrator.py narrator_piper.py piper_service.py piper_models.json) do (
  copy /y "tools\%%F" "dist\narrator\%%F" >nul || exit /b 1
)
start "" "dist\BuzzQuizWorldRecomp.exe"
