#if __has_include(<SDL2/SDL.h>)
#include <SDL2/SDL.h>
#else
#include <SDL.h>
#endif
#if defined(WINAPI_FAMILY) && (WINAPI_FAMILY == WINAPI_FAMILY_APP)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
int SDL_main(int argc, char* argv[]);
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    return SDL_WinRTRunApp(SDL_main, nullptr);
}
#endif
#include <cmath>
#include <cstdint>
#include <vector>

struct Zombie { float x, y, hp; };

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
    std::vector<Zombie> horde;
    for (int i = 0; i < 60; ++i) {
        float ang = i * 0.4f;
        float rad = 220.0f + (i % 5) * 45.0f;
        horde.push_back({640.0f + std::cos(ang) * rad, 360.0f + std::sin(ang) * rad, 100.0f});
    }

    bool running = true;
    uint64_t last = SDL_GetPerformanceCounter();
    const double freq = static_cast<double>(SDL_GetPerformanceFrequency());

    while (running) {
        uint64_t now = SDL_GetPerformanceCounter();
        float dt = static_cast<float>((now - last) / freq);
        if (dt > 0.05f) dt = 0.05f;
        last = now;

        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = false;
            if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE) running = false;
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
        px += dx * 270.0f * dt;
        py += dy * 270.0f * dt;

        for (auto& z : horde) {
            float vx = px - z.x, vy = py - z.y;
            float d = std::hypot(vx, vy);
            if (d > 24.0f) {
                z.x += (vx / d) * 65.0f * dt;
                z.y += (vy / d) * 65.0f * dt;
            }
        }

        SDL_SetRenderDrawColor(renderer, 24, 16, 20, 255);
        SDL_RenderClear(renderer);

        SDL_Rect plaza{40, 40, 1200, 640};
        SDL_SetRenderDrawColor(renderer, 42, 34, 40, 255);
        SDL_RenderFillRect(renderer, &plaza);

        SDL_SetRenderDrawColor(renderer, 110, 231, 183, 255);
        for (const auto& z : horde) {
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
