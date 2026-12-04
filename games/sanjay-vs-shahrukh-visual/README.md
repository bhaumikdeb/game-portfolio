# Sanjay vs Shah Rukh: Visual Edition

The same turn-based battle as the text version, rebuilt with [raylib](https://www.raylib.com/) (a C++ graphics library) and compiled to WebAssembly.

## One-time setup
1. Download **raylib-5.5_webassembly.zip** from the raylib 5.5 release page:
   https://github.com/raysan5/raylib/releases/tag/5.5 (expand "Assets").
2. Extract it into this folder and rename the extracted folder to `raylib`, so you have:
   - `raylib\include\raylib.h`
   - `raylib\lib\libraylib.a`

## Build
In your emsdk Command Prompt:
```
C:\Windows\System32\emsdk\emsdk_env.bat
cd path\to\gamedev-portfolio\games\sanjay-vs-shahrukh-visual
build.bat
```
Then preview the site with Live Server and open the Play page.

## Controls
- Mouse: click the buttons
- Keyboard: **H** / **T** to call the coin, **A** to attack, **D** for Thunderbolt, **Enter** to continue

## Files
- `battle.cpp`: game logic (Fighter / ShahRukh / Sanjay classes) plus drawing and animation
- `index.html`: web page that hosts the game canvas
- `build.bat`: compiles to `game.js` + `game.wasm`

Upload `index.html`, `game.js`, and `game.wasm` to GitHub. The `raylib` folder is only needed for building.
