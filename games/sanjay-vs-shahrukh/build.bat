@echo off
REM Builds the browser version of the game (creates game.js + game.wasm).
REM Run this from the "emsdk command prompt" (or after running emsdk_env.bat).
cd /d "%~dp0"
em++ sanjay-vs-shahrukh.cpp web_io.cpp -O2 -sASYNCIFY -sEXIT_RUNTIME=1 -o game.js
if %errorlevel%==0 (echo Build succeeded: game.js and game.wasm created.) else (echo Build failed.)
icacls game.js /reset >nul
icacls game.wasm /reset >nul
pause
