#include "game.cpp"

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#endif

#ifdef __EMSCRIPTEN__
// One frame for the browser loop: main() never returns under Emscripten,
// so the shutdown happens here once the game asks to stop.
void frame() {
  if (!Game::loop()) {
    emscripten_cancel_main_loop();
    Game::kill();
  }
}
#endif

// Entry point: initializes the game, runs its loop, then shuts it down.
int main(int argc, char *argv[]) {
  if (!Game::init()) {
    return 1;
  }
#ifdef __EMSCRIPTEN__
  // 0 fps = drive by requestAnimationFrame, 1 = simulate an infinite loop.
  emscripten_set_main_loop(frame, 0, 1);
#else
  while (Game::loop()) {
  }
  Game::kill();
#endif
  return 0;
}
