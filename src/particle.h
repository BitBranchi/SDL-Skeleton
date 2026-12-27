#pragma once

#include "camera.h"
#include "resource_manager.h"
#include "texture.h"
#include "ui/core/UITypes.h"
#include "util/randomizer.h"
#include "util/vector2.hpp"

#include <SDL.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace detail_particle {
inline constexpr float pi = 3.14159265358979323846f;

inline SDL_Color lerpColor(const SDL_Color &a, const SDL_Color &b, float t) {
  const auto channel = [&](Uint8 lo, Uint8 hi) -> Uint8 {
    const float v = static_cast<float>(lo) +
                    (static_cast<float>(hi) - static_cast<float>(lo)) * t;
    return static_cast<Uint8>(std::clamp(v, 0.0f, 255.0f));
  };
  return {channel(a.r, b.r), channel(a.g, b.g), channel(a.b, b.b),
          channel(a.a, b.a)};
}
} // namespace detail_particle

// One world-space particle. Sizes are in world units, angles in degrees.
struct Particle {
  Vector2f pos{};
  Vector2f vel{};
  Vector2f accel{};
  float life = 0.0f;
  float maxLife = 1.0f;
  float sizeStart = 8.0f;
  float sizeEnd = 0.0f;
  float rotation = 0.0f;
  float rotSpeed = 0.0f; // degrees / sec
  SDL_Color colorStart{255, 255, 255, 255};
  SDL_Color colorEnd{255, 255, 255, 0};
  TextureID texture = TextureID::NoTexture;

  bool alive() const { return life > 0.0f && maxLife > 0.0f; }
};

// Owns a contiguous array of particles and the ranges used to spawn them.
// Simulation is in world space; draw() goes through CameraView for culling
// and world->screen conversion.
struct ParticleEmitter {
  std::vector<Particle> particles;
  size_t maxParticles = 1024;
  float emitRate = 0.0f; // particles per second (0 = manual/burst only)
  float accumulator = 0.0f;

  // Spawn ranges (Random::range for floats is half-open)
  float lifeMin = 0.4f;
  float lifeMax = 1.2f;
  float speedMin = 40.0f;
  float speedMax = 140.0f;
  float angleMin = 0.0f;   // degrees, 0 = +X
  float angleMax = 360.0f; // degrees
  float sizeMin = 6.0f;
  float sizeMax = 18.0f;
  float sizeEndMin = 0.0f;
  float sizeEndMax = 2.0f;
  Vector2f spawnOffsetMin{0.0f, 0.0f};
  Vector2f spawnOffsetMax{0.0f, 0.0f};
  Vector2f accelMin{0.0f, 0.0f};
  Vector2f accelMax{0.0f, 0.0f};
  float rotSpeedMin = -90.0f;
  float rotSpeedMax = 90.0f;

  SDL_Color colorStart{255, 255, 255, 255};
  SDL_Color colorEnd{255, 255, 255, 0};
  TextureID texture = TextureID::NoTexture;
  bool pixelSnap = false;

  Random rng{};

  void clear() {
    particles.clear();
    accumulator = 0.0f;
  }

  size_t count() const { return particles.size(); }
  bool empty() const { return particles.empty(); }

  void spawn(const Particle &p) {
    if (particles.size() < maxParticles)
      particles.push_back(p);
  }

  Particle makeParticle(Vector2f origin) {
    Particle p;
    const float angle = rng.range(angleMin, angleMax) * detail_particle::pi / 180.0f;
    const float speed = rng.range(speedMin, speedMax);

    p.pos = origin + Vector2f{rng.range(spawnOffsetMin.x, spawnOffsetMax.x),
                              rng.range(spawnOffsetMin.y, spawnOffsetMax.y)};
    p.vel = Vector2f{std::cos(angle), std::sin(angle)} * speed;
    p.accel = Vector2f{rng.range(accelMin.x, accelMax.x),
                       rng.range(accelMin.y, accelMax.y)};
    p.maxLife = std::max(0.01f, rng.range(lifeMin, lifeMax));
    p.life = p.maxLife;
    p.sizeStart = std::max(0.0f, rng.range(sizeMin, sizeMax));
    p.sizeEnd = std::max(0.0f, rng.range(sizeEndMin, sizeEndMax));
    p.rotation = rng.range(0.0f, 360.0f);
    p.rotSpeed = rng.range(rotSpeedMin, rotSpeedMax);
    p.colorStart = colorStart;
    p.colorEnd = colorEnd;
    p.texture = texture;
    return p;
  }

  // One-shot spawn, capped at maxParticles.
  void burst(int n, Vector2f origin) {
    if (n <= 0 || particles.size() >= maxParticles)
      return;
    const size_t toSpawn =
        std::min<size_t>(static_cast<size_t>(n), maxParticles - particles.size());
    particles.reserve(std::min(maxParticles, particles.size() + toSpawn));
    for (size_t i = 0; i < toSpawn; ++i)
      spawn(makeParticle(origin));
  }

  // Continuous emission (emitRate) plus integration/death of existing particles.
  void update(float dt, Vector2f origin) {
    if (emitRate > 0.0f) {
      accumulator += emitRate * dt;
      const int n = static_cast<int>(accumulator);
      if (n > 0) {
        burst(n, origin);
        accumulator -= static_cast<float>(n);
      }
    } else {
      accumulator = 0.0f;
    }

    // Swap-remove dead particles; no per-frame allocations or stable ordering.
    for (size_t i = 0; i < particles.size();) {
      Particle &p = particles[i];
      p.life -= dt;
      if (p.life <= 0.0f) {
        p = particles.back();
        particles.pop_back();
        continue;
      }
      p.vel += p.accel * dt;
      p.pos += p.vel * dt;
      p.rotation += p.rotSpeed * dt;
      ++i;
    }
  }

  // Renders in world space; culling and pan/zoom come from the CameraView.
  void draw(SDL_Renderer *r, const CameraView &view) const {
    if (!r)
      return;

    for (const Particle &p : particles) {
      if (!p.alive())
        continue;

      const float t = 1.0f - (p.life / p.maxLife); // 0 at birth, 1 at death
      const float size = p.sizeStart + (p.sizeEnd - p.sizeStart) * t;
      if (size <= 0.01f)
        continue;

      const SDL_FRect world{p.pos.x - size * 0.5f, p.pos.y - size * 0.5f, size,
                            size};
      if (!view.visibleRect(world))
        continue;

      const SDL_FRect screen = view.toScreen(world);
      SDL_FRect out = screen;
      if (pixelSnap) {
        const SDL_Rect snapped = UI::snap(screen);
        out = {static_cast<float>(snapped.x), static_cast<float>(snapped.y),
               static_cast<float>(snapped.w), static_cast<float>(snapped.h)};
      }

      const SDL_Color c = detail_particle::lerpColor(p.colorStart, p.colorEnd, t);
      SDL_Texture *tex = (p.texture != TextureID::NoTexture)
                             ? ResourceManager::get(p.texture)
                             : nullptr;
      if (tex) {
        SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
        SDL_SetTextureColorMod(tex, c.r, c.g, c.b);
        SDL_SetTextureAlphaMod(tex, c.a);
        const SDL_FPoint center{out.w * 0.5f, out.h * 0.5f};
        SDL_RenderCopyExF(r, tex, nullptr, &out,
                          static_cast<double>(p.rotation), &center,
                          SDL_FLIP_NONE);
        // Cached textures are shared; restore the mods before anything else draws.
        SDL_SetTextureColorMod(tex, 255, 255, 255);
        SDL_SetTextureAlphaMod(tex, 255);
      } else {
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
        SDL_RenderFillRectF(r, &out);
      }
    }
  }
};
