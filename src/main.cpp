#if __has_include(<SDL2/SDL.h>)
#include <SDL2/SDL.h>
#else
#include <SDL.h>
#endif
#if defined(WINAPI_FAMILY) && (WINAPI_FAMILY == WINAPI_FAMILY_APP)
#include <windows.h>
int SDL_main(int argc, char* argv[]);
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    return SDL_WinRTRunApp(SDL_main, nullptr);
}
#endif
#include <algorithm>
#include <cmath>
#include <cstdint>

#include "horde.hpp"

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) return 1;

    SDL_Window* window = SDL_CreateWindow(
        "Mall Outbreak - 72H Survival",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        1280, 720, SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
    if (!window) { SDL_Quit(); return 1; }

    SDL_Renderer* renderer = SDL_CreateRenderer(
        window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer) { SDL_DestroyWindow(window); SDL_Quit(); return 1; }
    SDL_RenderSetLogicalSize(renderer, 1280, 720);

    SDL_GameController* controller = nullptr;
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        if (SDL_IsGameController(i)) { controller = SDL_GameControllerOpen(i); break; }
    }

    float px = 640.0f, py = 360.0f;
    mall::HordeSimulation horde;
    horde.spawn_ring(450, 640.0f, 360.0f, 180.0f, 460.0f);
    float shove_cooldown = 0.0f;
    float pulse_timer = 0.0f;

    bool running = true;
    uint64_t last = SDL_GetPerformanceCounter();
    const double freq = static_cast<double>(SDL_GetPerformanceFrequency());

    while (running) {
        uint64_t now = SDL_GetPerformanceCounter();
        float dt = static_cast<float>((now - last) / freq);
        if (dt > 0.05f) dt = 0.05f;
        last = now;
        shove_cooldown = std::max(0.0f, shove_cooldown - dt);
        pulse_timer = std::max(0.0f, pulse_timer - dt);

        bool shove_requested = false;
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = false;
            if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE) running = false;
            if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_SPACE && !e.key.repeat) {
                shove_requested = true;
            }
            if (e.type == SDL_CONTROLLERBUTTONDOWN &&
                e.cbutton.button == SDL_CONTROLLER_BUTTON_A) {
                shove_requested = true;
            }
        }

        const uint8_t* keys = SDL_GetKeyboardState(nullptr);
        float dx = 0.0f, dy = 0.0f;
        if (keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT]) dx -= 1.0f;
        if (keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT]) dx += 1.0f;
        if (keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP]) dy -= 1.0f;
        if (keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN]) dy += 1.0f;
        if (controller) {
            float ax = SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_LEFTX) / 32767.0f;
            float ay = SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_LEFTY) / 32767.0f;
            if (std::fabs(ax) > 0.2f) dx = ax;
            if (std::fabs(ay) > 0.2f) dy = ay;
        }
        float len = std::hypot(dx, dy);
        if (len > 1.0f) { dx /= len; dy /= len; }
        const auto& bounds = horde.bounds();
        px = std::clamp(px + dx * 270.0f * dt, bounds.min_x + 14.0f, bounds.max_x - 14.0f);
        py = std::clamp(py + dy * 270.0f * dt, bounds.min_y + 14.0f, bounds.max_y - 14.0f);

        if (shove_requested && shove_cooldown <= 0.0f) {
            horde.apply_knockback(px, py, 96.0f, 440.0f, 35.0f);
            shove_cooldown = 0.45f;
            pulse_timer = 0.14f;
        }

        horde.step(px, py, dt);

        SDL_SetRenderDrawColor(renderer, 24, 16, 20, 255);
        SDL_RenderClear(renderer);

        SDL_Rect plaza{
            static_cast<int>(bounds.min_x),
            static_cast<int>(bounds.min_y),
            static_cast<int>(bounds.max_x - bounds.min_x),
            static_cast<int>(bounds.max_y - bounds.min_y)};
        SDL_SetRenderDrawColor(renderer, 42, 34, 40, 255);
        SDL_RenderFillRect(renderer, &plaza);

        if (pulse_timer > 0.0f) {
            SDL_SetRenderDrawColor(renderer, 251, 191, 36, 255);
            SDL_Rect pulse{static_cast<int>(px - 96), static_cast<int>(py - 96), 192, 192};
            SDL_RenderDrawRect(renderer, &pulse);
        }

        SDL_SetRenderDrawColor(renderer, 110, 231, 183, 255);
        for (const auto& z : horde.zombies()) {
            if (!z.alive()) continue;
            SDL_Rect zr{static_cast<int>(z.x - 8), static_cast<int>(z.y - 8), 16, 16};
            SDL_RenderFillRect(renderer, &zr);
        }

        SDL_Rect pr{static_cast<int>(px - 14), static_cast<int>(py - 14), 28, 28};
        SDL_SetRenderDrawColor(renderer, 251, 146, 60, 255);
        SDL_RenderFillRect(renderer, &pr);

        SDL_RenderPresent(renderer);
    }

    if (controller) SDL_GameControllerClose(controller);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
