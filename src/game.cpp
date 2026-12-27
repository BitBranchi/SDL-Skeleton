#include "camera.h"
#include "input.h"
#include "particle.h"
#include "resource_manager.h"
#include "sound_manager.h"
#include "texture.h"
#include "ui/ImWidgets.h"
#include "util/vector2.hpp"

#include <SDL.h>
#include <SDL_image.h>
#include <SDL_mixer.h>
#include <SDL_ttf.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <string>

namespace Game {
std::string TITLE = "SDL2";
SDL_Window *WINDOW = nullptr;
SDL_Renderer *RENDERER = nullptr;
SDL_Event EVENT;
const int SCREEN_DIMENSION[2] = {1600, 900};
Camera CAMERA;
CameraView VIEW;
const float PERFORMANCE_FREQUENCY = SDL_GetPerformanceFrequency();
Uint64 last_tick = SDL_GetPerformanceCounter();

// Demo state / constants
ParticleEmitter particles;
float zoomTarget = 1.0f;
constexpr float ZOOM_MIN = 0.25f;
constexpr float ZOOM_MAX = 4.0f;

enum DemoWidget : int {
  HUD_STATS = 1,
  HUD_CONTROLS,
  HUD_NOTE,
};

static void drawWorldGrid() {
  const Vector2f worldMin = CAMERA.worldMin;
  const Vector2f worldMax = CAMERA.worldMax;
  constexpr int GRID_STEP = 100;

  SDL_SetRenderDrawBlendMode(RENDERER, SDL_BLENDMODE_BLEND);
  for (int x = static_cast<int>(worldMin.x); x <= worldMax.x; x += GRID_STEP) {
    const bool major = (x % 500) == 0;
    SDL_SetRenderDrawColor(RENDERER, 60, 70, 90, major ? 180 : 70);
    const Vector2f a = VIEW.toScreen(Vector2f{static_cast<float>(x), worldMin.y});
    const Vector2f b = VIEW.toScreen(Vector2f{static_cast<float>(x), worldMax.y});
    SDL_RenderDrawLineF(RENDERER, a.x, a.y, b.x, b.y);
  }
  for (int y = static_cast<int>(worldMin.y); y <= worldMax.y; y += GRID_STEP) {
    const bool major = (y % 500) == 0;
    SDL_SetRenderDrawColor(RENDERER, 60, 70, 90, major ? 180 : 70);
    const Vector2f a = VIEW.toScreen(Vector2f{worldMin.x, static_cast<float>(y)});
    const Vector2f b = VIEW.toScreen(Vector2f{worldMax.x, static_cast<float>(y)});
    SDL_RenderDrawLineF(RENDERER, a.x, a.y, b.x, b.y);
  }

  SDL_SetRenderDrawColor(RENDERER, 120, 160, 220, 220);
  const SDL_FRect bounds =
      VIEW.toScreen(SDL_FRect{worldMin.x, worldMin.y,
                              worldMax.x - worldMin.x, worldMax.y - worldMin.y});
  SDL_RenderDrawRectF(RENDERER, &bounds);

  // Fixed world markers: useful references while panning/zooming.
  const SDL_FRect markers[] = {
      {200.0f, 200.0f, 120.0f, 120.0f},
      {800.0f, 300.0f, 160.0f, 100.0f},
      {1500.0f, 700.0f, 220.0f, 180.0f},
      {400.0f, 900.0f, 140.0f, 140.0f},
  };
  for (const SDL_FRect &m : markers) {
    if (!VIEW.visibleRect(m))
      continue;
    const SDL_FRect s = VIEW.toScreen(m);
    SDL_SetRenderDrawColor(RENDERER, 90, 120, 170, 90);
    SDL_RenderFillRectF(RENDERER, &s);
    SDL_SetRenderDrawColor(RENDERER, 140, 190, 255, 180);
    SDL_RenderDrawRectF(RENDERER, &s);
  }
}

static void updateCameraControls(float dt) {
  const float speed = 500.0f / std::max(ZOOM_MIN, CAMERA.zoom);
  Vector2f move{0.0f, 0.0f};
  if (Input::isKeyHeld(SDL_SCANCODE_A) || Input::isKeyHeld(SDL_SCANCODE_LEFT))
    move.x -= 1.0f;
  if (Input::isKeyHeld(SDL_SCANCODE_D) || Input::isKeyHeld(SDL_SCANCODE_RIGHT))
    move.x += 1.0f;
  if (Input::isKeyHeld(SDL_SCANCODE_W) || Input::isKeyHeld(SDL_SCANCODE_UP))
    move.y -= 1.0f;
  if (Input::isKeyHeld(SDL_SCANCODE_S) || Input::isKeyHeld(SDL_SCANCODE_DOWN))
    move.y += 1.0f;
  if (move != Vector2f::zero()) {
    move.normalize();
    CAMERA.target += move * speed * dt;
  }

  if (Input::isKeyHeld(SDL_SCANCODE_Q))
    zoomTarget -= 1.2f * dt;
  if (Input::isKeyHeld(SDL_SCANCODE_E))
    zoomTarget += 1.2f * dt;
  if (Input::isKeyPressed(SDL_SCANCODE_R)) {
    zoomTarget = 1.0f;
    CAMERA.target = (CAMERA.worldMin + CAMERA.worldMax) * 0.5f;
  }
  if (Input::isKeyPressed(SDL_SCANCODE_C))
    particles.clear();

  zoomTarget = std::clamp(zoomTarget, ZOOM_MIN, ZOOM_MAX);
  const float k = 1.0f - std::exp(-8.0f * dt);
  CAMERA.zoom += (zoomTarget - CAMERA.zoom) * k;

  CAMERA.target.x =
      std::clamp(CAMERA.target.x, CAMERA.worldMin.x, CAMERA.worldMax.x);
  CAMERA.target.y =
      std::clamp(CAMERA.target.y, CAMERA.worldMin.y, CAMERA.worldMax.y);
}

static void configureParticles() {
  particles.texture = TextureID::KnobBright;
  particles.maxParticles = 1500;
  particles.emitRate = 0.0f;
  particles.lifeMin = 0.4f;
  particles.lifeMax = 1.4f;
  particles.speedMin = 30.0f;
  particles.speedMax = 220.0f;
  particles.angleMin = 0.0f;
  particles.angleMax = 360.0f;
  particles.sizeMin = 10.0f;
  particles.sizeMax = 28.0f;
  particles.sizeEndMin = 0.0f;
  particles.sizeEndMax = 4.0f;
  particles.accelMin = {-20.0f, 40.0f};
  particles.accelMax = {20.0f, 140.0f}; // slight downward pull
  particles.rotSpeedMin = -180.0f;
  particles.rotSpeedMax = 180.0f;
  particles.colorStart = {255, 220, 120, 255};
  particles.colorEnd = {255, 80, 40, 0};
  particles.pixelSnap = false;
}

// Advances one frame. Returns false when the game should stop.
bool loop() {
  // Event Polling
  while (SDL_PollEvent(&EVENT)) {
    switch (EVENT.type) {
    case SDL_QUIT:
      return false;
    case SDL_MOUSEWHEEL:
      zoomTarget = std::clamp(
          zoomTarget * (EVENT.wheel.y > 0 ? 1.1f : 0.9f), ZOOM_MIN, ZOOM_MAX);
      break;
    default:
      break;
    }
  }

  // Clear Display
  SDL_SetRenderDrawColor(RENDERER, 18, 20, 28, 255);
  SDL_RenderClear(RENDERER);

  // Game Update
  const Uint64 current_tick = SDL_GetPerformanceCounter();
  const float dt = static_cast<float>(current_tick - last_tick) /
                   PERFORMANCE_FREQUENCY; // Delta Time
  last_tick = current_tick;
  Input::update();
  UI::beginFrame(UI::readMouse(), dt);

  updateCameraControls(dt);

  // Camera follows CAMERA.target; VIEW is the transform for all world draws.
  CAMERA.update(dt);
  VIEW = CameraView(CAMERA);

  // Particle demo: screen mouse -> world point for this frame's emission.
  const Vector2i mouse = Input::getMousePos();
  const Vector2f mouseWorld = VIEW.toWorld(
      Vector2f{static_cast<float>(mouse.x), static_cast<float>(mouse.y)});

  particles.emitRate = Input::isMouseButtonHeld(SDL_BUTTON_LEFT) ? 180.0f : 0.0f;
  if (Input::isMouseButtonPressed(SDL_BUTTON_LEFT) ||
      Input::isKeyPressed(SDL_SCANCODE_SPACE)) {
    particles.burst(40, mouseWorld);
  }
  particles.update(dt, mouseWorld);

  // World rendering (camera-controlled)
  drawWorldGrid();
  {
    const SDL_FRect markerW{mouseWorld.x - 4.0f, mouseWorld.y - 4.0f, 8.0f, 8.0f};
    const SDL_FRect markerS = VIEW.toScreen(markerW);
    SDL_SetRenderDrawColor(RENDERER, 255, 220, 120, 220);
    SDL_RenderFillRectF(RENDERER, &markerS);
  }
  particles.draw(RENDERER, VIEW);

  // UI / HUD (screen space)
  char hud[256];
  std::snprintf(hud, sizeof(hud),
                "Particles: %zu  Zoom: %.2f  Cam: (%.0f, %.0f)  MouseWorld: (%.0f, %.0f)",
                particles.count(), CAMERA.zoom, CAMERA.pos.x, CAMERA.pos.y,
                mouseWorld.x, mouseWorld.y);
  UI::label(HUD_STATS, {20, 20, 1200, 28}, hud, UI::Align::Left);
  UI::label(HUD_CONTROLS, {20, 52, 1200, 28},
            "WASD/Arrows: move camera  Q/E or Wheel: zoom  LMB hold: emit  Click/Space: burst  R: reset  C: clear",
            UI::Align::Left);
  UI::label(HUD_NOTE, {20, 84, 1200, 28},
            "Particles are simulated in world space and rendered via CameraView (pan/zoom/cull).",
            UI::Align::Left);

  // Rendering
  SDL_RenderPresent(RENDERER);

  // End-frame update
  UI::endFrame();
  Input::lateUpdate();
  return true;
}

// Game::init initializes every component. Call it once before the loop starts.
// Returns false on failure.
bool init() {
  // The Emscripten SDL2 port has no haptic/force-feedback subsystem.
#ifdef __EMSCRIPTEN__
  const Uint32 INIT_FLAGS = SDL_INIT_EVERYTHING & ~SDL_INIT_HAPTIC;
#else
  const Uint32 INIT_FLAGS = SDL_INIT_EVERYTHING;
#endif
  if (SDL_Init(INIT_FLAGS) < 0) {
    std::cout << "Failed to init SDL2 : " << SDL_GetError() << "\n";
    return false;
  }

  // -------- Init Window and Renderer --------
  WINDOW = SDL_CreateWindow(TITLE.c_str(), SDL_WINDOWPOS_CENTERED,
                            SDL_WINDOWPOS_CENTERED, SCREEN_DIMENSION[0],
                            SCREEN_DIMENSION[1], SDL_WINDOW_SHOWN);
  if (!WINDOW) {
    std::cout << "Failed creating window : " << SDL_GetError() << "\n";
    return false;
  }
  RENDERER = SDL_CreateRenderer(
      WINDOW, 0, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
  if (!RENDERER) {
    std::cout << "Failed creating renderer : " << SDL_GetError() << "\n";
    return false;
  }
  // -------- Init other SDL2 extensions --------
  // SDL_Image, SDL_Mixer, and audio
  int FLAGS = IMG_INIT_PNG | IMG_INIT_JPG;
  int INITTED = IMG_Init(FLAGS);
  if ((INITTED & FLAGS) != FLAGS) {
    std::cout << "Failed to init SDL_Image : " << IMG_GetError() << "\n";
    return false;
  }
  FLAGS = MIX_INIT_OGG;
  INITTED = Mix_Init(FLAGS);
  if ((FLAGS & INITTED) != FLAGS) {
    std::cout << "Failed to init SDL_Mixer : " << Mix_GetError() << "\n";
    return false;
  }
  if (Mix_OpenAudio(44100, MIX_DEFAULT_FORMAT, 2, 2048) < 0) {
    std::cout << "Failed to open audio : " << Mix_GetError() << "\n";
    return false;
  }
  Mix_Volume(-1, (50.0f / 100.0f) * 128.0f); // Temp

  if (TTF_Init() < 0) {
    std::cout << "Failed to init SDL_TTF : " << TTF_GetError() << "\n";
    return false;
  }

  // -------- Init Component Contexts --------
  CAMERA.deadzone = Vector2f{0.0f, 0.0f};
  CAMERA.viewSize = Vector2f{static_cast<float>(SCREEN_DIMENSION[0]),
                             static_cast<float>(SCREEN_DIMENSION[1])};
  CAMERA.worldMin = Vector2f{0.0f, 0.0f};
  CAMERA.worldMax = Vector2f{2000.0f, 1200.0f};
  CAMERA.target = (CAMERA.worldMin + CAMERA.worldMax) * 0.5f;
  CAMERA.pos = CAMERA.target;
  zoomTarget = CAMERA.zoom;
  ResourceManager::init(RENDERER);
  UI::init(RENDERER);
  UI::Draw::initNineSlice();
  SoundManager::init();
  configureParticles();
  return true;
}

// Game::kill tears down components in reverse init order. Call it once on
// shutdown.
void kill() {
  SoundManager::kill();
  UI::kill();
  ResourceManager::kill();
  SDL_DestroyRenderer(RENDERER);
  SDL_DestroyWindow(WINDOW);
  Mix_CloseAudio();
  IMG_Quit();
  Mix_Quit();
  TTF_Quit();
  SDL_Quit();
}
} // namespace Game
