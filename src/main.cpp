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

#include "horde_sim.hpp"

#include <cmath>
#include <cstdint>

namespace {

SDL_GameController* open_first_controller() {
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        if (SDL_IsGameController(i)) {
            return SDL_GameControllerOpen(i);
        }
    }
    return nullptr;
}

float norm_axis(Sint16 raw, float deadzone = 0.2f) {
    const float v = static_cast<float>(raw) / 32767.0f;
    return (std::fabs(v) > deadzone) ? v : 0.0f;
}

} // namespace

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) {
        return 1;
    }

    SDL_Window* window = SDL_CreateWindow(
        "Mall Outbreak - 72H Survival",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        1280, 720, SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
    if (!window) {
        SDL_Quit();
        return 1;
    }

    SDL_Renderer* renderer = SDL_CreateRenderer(
        window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer) {
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    SDL_RenderSetLogicalSize(renderer, 1280, 720);

    SDL_GameController* controller = open_first_controller();

    mall::HordeSim sim;
    sim.spawn_ring(450, 180.0f, 34.0f, 100.0f);

    bool running = true;
    bool prev_melee_held = false;
    uint64_t last = SDL_GetPerformanceCounter();
    const double freq = static_cast<double>(SDL_GetPerformanceFrequency());

    while (running) {
        const uint64_t now = SDL_GetPerformanceCounter();
        float dt = static_cast<float>((now - last) / freq);
        if (dt > 0.05f) {
            dt = 0.05f;
        }
        last = now;

        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) {
                running = false;
            } else if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE) {
                running = false;
            } else if (e.type == SDL_CONTROLLERDEVICEADDED && !controller) {
                controller = SDL_GameControllerOpen(e.cdevice.which);
            } else if (e.type == SDL_CONTROLLERDEVICEREMOVED && controller) {
                if (SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller)) == e.cdevice.which) {
                    SDL_GameControllerClose(controller);
                    controller = open_first_controller();
                }
            }
        }

        const uint8_t* keys = SDL_GetKeyboardState(nullptr);
        mall::InputState input{};
        if (keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT]) input.move_x -= 1.0f;
        if (keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT]) input.move_x += 1.0f;
        if (keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP]) input.move_y -= 1.0f;
        if (keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN]) input.move_y += 1.0f;

        bool melee_held = keys[SDL_SCANCODE_SPACE] || keys[SDL_SCANCODE_J];

        if (controller) {
            const float lx = norm_axis(SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_LEFTX));
            const float ly = norm_axis(SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_LEFTY));
            if (lx != 0.0f) input.move_x = lx;
            if (ly != 0.0f) input.move_y = ly;

            if (SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_DPAD_LEFT)) input.move_x = -1.0f;
            if (SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) input.move_x = 1.0f;
            if (SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_DPAD_UP)) input.move_y = -1.0f;
            if (SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_DPAD_DOWN)) input.move_y = 1.0f;

            input.aim_x = norm_axis(SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_RIGHTX), 0.25f);
            input.aim_y = norm_axis(SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_RIGHTY), 0.25f);

            const bool pad_melee =
                SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_A) != 0 ||
                SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_X) != 0 ||
                SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) != 0 ||
                SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 12000;
            melee_held = melee_held || pad_melee;
        }

        input.melee_pressed = melee_held && !prev_melee_held;
        prev_melee_held = melee_held;

        sim.step(dt, input);

        // Keep horde density between 300 and 450+ zombies for continuous crowd action.
        if (sim.zombies().size() < 300) {
            sim.spawn_ring(150, 320.0f, 30.0f, 100.0f);
        }

        SDL_SetRenderDrawColor(renderer, 24, 16, 20, 255);
        SDL_RenderClear(renderer);

        const mall::WorldBounds& b = sim.bounds();
        SDL_Rect plaza{
            static_cast<int>(b.min_x),
            static_cast<int>(b.min_y),
            static_cast<int>(b.width()),
            static_cast<int>(b.height())
        };
        SDL_SetRenderDrawColor(renderer, 42, 34, 40, 255);
        SDL_RenderFillRect(renderer, &plaza);

        const int z_half = static_cast<int>(sim.config().zombie_radius);
        const int z_size = z_half * 2;
        for (const mall::Zombie& z : sim.zombies()) {
            if (z.hit_flash_timer > 0.0f) {
                SDL_SetRenderDrawColor(renderer, 254, 240, 138, 255);
            } else {
                SDL_SetRenderDrawColor(renderer, 110, 231, 183, 255);
            }
            SDL_Rect zr{
                static_cast<int>(z.x) - z_half,
                static_cast<int>(z.y) - z_half,
                z_size,
                z_size
            };
            SDL_RenderFillRect(renderer, &zr);
        }

        const mall::Survivor& s = sim.survivor();
        if (s.melee_swing_timer > 0.0f) {
            SDL_SetRenderDrawColor(renderer, 253, 224, 71, 255);
            const float range = sim.config().melee_range;
            const float base_ang = std::atan2(s.facing_y, s.facing_x);
            for (int step = -3; step <= 3; ++step) {
                const float a = base_ang + static_cast<float>(step) * 0.28f;
                const int ex = static_cast<int>(s.x + std::cos(a) * range);
                const int ey = static_cast<int>(s.y + std::sin(a) * range);
                SDL_RenderDrawLine(renderer, static_cast<int>(s.x), static_cast<int>(s.y), ex, ey);
            }
        }

        const int p_half = static_cast<int>(s.radius);
        SDL_Rect pr{
            static_cast<int>(s.x) - p_half,
            static_cast<int>(s.y) - p_half,
            p_half * 2,
            p_half * 2
        };
        SDL_SetRenderDrawColor(renderer, 251, 146, 60, 255);
        SDL_RenderFillRect(renderer, &pr);

        // Facing indicator
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
        SDL_RenderDrawLine(
            renderer,
            static_cast<int>(s.x),
            static_cast<int>(s.y),
            static_cast<int>(s.x + s.facing_x * (s.radius + 10.0f)),
            static_cast<int>(s.y + s.facing_y * (s.radius + 10.0f)));

        SDL_RenderPresent(renderer);
    }

    if (controller) {
        SDL_GameControllerClose(controller);
    }
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
