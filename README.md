# SDL-Skeleton
SDL2 boilerplate for personal use in further projects.

## Build & run
Set `SDL2_ROOT` (currently `E:\SDL2`) to the SDL2 dev root. CMake also expects sibling dirs `${SDL2_ROOT}_image`, `${SDL2_ROOT}_ttf`, and `${SDL2_ROOT}_mixer`, each containing `x86_64-w64-mingw32/`.

```sh
cmake -S . -B build
cmake --build build -j
```

Choose the config with `-DCMAKE_BUILD_TYPE=Debug` or `Release` (default). Output is `build/<Config>/SDL2-Skeleton.exe`; run from `build/<Config>` or the repo root since asset paths are relative. `POST_BUILD` copies `assets/` next to the exe; Debug also copies the SDL DLLs, while Release links static SDL with `-static`. Prefer Debug for iteration.

### Web (Emscripten)
Requires emsdk with `emcc`/`emcmake` on `PATH`. `SDL2_ROOT` is not used on web: SDL2, image (PNG/JPG), ttf and mixer (OGG) come from emsdk ports.

```sh
emcmake cmake -S . -B build-web -DCMAKE_BUILD_TYPE=Debug
cmake --build build-web -j
```

Output is `build-web/<Config>/SDL2-Skeleton.html` (+ `.js`, `.wasm`, `.data`). `assets/` is preloaded into the virtual FS, so relative `assets/...` paths work unchanged. Serve the output folder over HTTP, for example `python -m http.server 8000` from `build-web/Debug`; opening the `.html` via `file://` cannot load the `.wasm`/`.data`.

## Structure
Only `src/main.cpp` is compiled, and it includes `src/game.cpp`. Lifecycle is `Game::init()` → `Game::loop()` → `Game::kill()`. Assets are registered by ID in `texture.h` / `sound.h`. Includes a follow camera (`camera.h`), a world-space particle emitter (`particle.h`), and header-only immediate-mode UI under `src/ui/`.

## Documentation
Check out a brief guide at [GUIDE.md](docs/GUIDE.md) and [DOCUMENT.md](docs/DOCUMENT.md).

## Note
You should **treat this code as boilerplate** not engine.
