@echo off
REM Builds the visual (raylib) version of the game: creates game.js + game.wasm.
REM Run from a Command Prompt where emsdk_env.bat has been run.
cd /d "%~dp0"

if not exist raylib\lib\libraylib.a (
  echo raylib not found. Download raylib-5.5_webassembly.zip, extract it here,
  echo and rename the extracted folder to "raylib". See README.md.
  pause
  exit /b 1
)

em++ battle.cpp -o game.js -std=c++17 -O2 -DPLATFORM_WEB -Iraylib\include raylib\lib\libraylib.a -sUSE_GLFW=3 -sGL_ENABLE_GET_PROC_ADDRESS
if %errorlevel%==0 (echo Build succeeded: game.js and game.wasm created.) else (echo Build failed.)

REM Reset file permissions so the browser/editor can read the output
icacls game.js /reset >nul
icacls game.wasm /reset >nul
pause
