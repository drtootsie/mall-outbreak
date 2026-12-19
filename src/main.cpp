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
#include "mall_clock.hpp"
#include "mall_map.hpp"
#include "pixel_font.hpp"
#include "weapons.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>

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

void draw_text(SDL_Renderer* renderer, int x, int y, int scale, const char* text, SDL_Color color) {
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    mall::draw_pixel_text(x, y, scale, text, [renderer](int rx, int ry, int rw, int rh) {
        SDL_Rect r{rx, ry, rw, rh};
        SDL_RenderFillRect(renderer, &r);
    });
}

const char* status_label(mall::CaseStatus st) {
    switch (st) {
        case mall::CaseStatus::Upcoming:  return "SOON";
        case mall::CaseStatus::Active:    return "ACTIVE";
        case mall::CaseStatus::Completed: return "DONE";
        case mall::CaseStatus::Expired:   return "EXPIRED";
    }
    return "";
}

SDL_Color status_color(mall::CaseStatus st) {
    switch (st) {
        case mall::CaseStatus::Upcoming:  return SDL_Color{148, 163, 184, 255};
        case mall::CaseStatus::Active:    return SDL_Color{250, 204, 21, 255};
        case mall::CaseStatus::Completed: return SDL_Color{74, 222, 128, 255};
        case mall::CaseStatus::Expired:   return SDL_Color{248, 113, 113, 255};
    }
    return SDL_Color{255, 255, 255, 255};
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

    const mall::WorldBounds play_bounds{40.0f, 62.0f, 1240.0f, 680.0f};
    mall::MallMap mall_map;
    mall::WeaponInventory inventory;
    mall::HordeSim sim(play_bounds);
    sim.spawn_ring(mall_map.current_wing().target_horde_size, 180.0f, 34.0f, 100.0f);

    mall::MallClock clock;
    mall::CaseManager cases;
    cases.load_default_72h_cases();
    cases.update(clock.elapsed_hours());

    bool running = true;
    bool show_watch = false;
    bool prev_melee_held = false;
    bool prev_watch_held = false;
    bool prev_cycle_held = false;
    bool prev_weapon_cycle_held = false;
    bool prev_resolve_held = false;
    bool prev_pause_held = false;
    float pulse_time = 0.0f;
    std::string status_toast;
    float status_toast_timer = 0.0f;

    uint64_t last = SDL_GetPerformanceCounter();
    const double freq = static_cast<double>(SDL_GetPerformanceFrequency());

    while (running) {
        const uint64_t now = SDL_GetPerformanceCounter();
        float dt = static_cast<float>((now - last) / freq);
        if (dt > 0.05f) {
            dt = 0.05f;
        }
        last = now;
        pulse_time += dt;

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
        bool watch_held = keys[SDL_SCANCODE_E] || keys[SDL_SCANCODE_TAB];
        bool cycle_held = keys[SDL_SCANCODE_Q];
        bool weapon_cycle_held = keys[SDL_SCANCODE_R];
        bool resolve_held = keys[SDL_SCANCODE_F];
        bool pause_held = keys[SDL_SCANCODE_P];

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
                SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 12000;
            melee_held = melee_held || pad_melee;

            watch_held = watch_held || (SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_Y) != 0);
            cycle_held = cycle_held || (SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_LEFTSHOULDER) != 0);
            weapon_cycle_held = weapon_cycle_held || (SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) != 0);
            resolve_held = resolve_held || (SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_B) != 0);
            pause_held = pause_held || (SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_START) != 0);
        }

        input.melee_pressed = melee_held && !prev_melee_held;
        const bool watch_pressed = watch_held && !prev_watch_held;
        const bool cycle_pressed = cycle_held && !prev_cycle_held;
        const bool weapon_cycle_pressed = weapon_cycle_held && !prev_weapon_cycle_held;
        const bool resolve_pressed = resolve_held && !prev_resolve_held;
        const bool pause_pressed = pause_held && !prev_pause_held;

        prev_melee_held = melee_held;
        prev_watch_held = watch_held;
        prev_cycle_held = cycle_held;
        prev_weapon_cycle_held = weapon_cycle_held;
        prev_resolve_held = resolve_held;
        prev_pause_held = pause_held;

        if (status_toast_timer > 0.0f) {
            status_toast_timer = std::max(0.0f, status_toast_timer - dt);
        }
        if (pause_pressed) {
            clock.toggle_paused();
        }
        if (watch_pressed) {
            show_watch = !show_watch;
        }
        if (cycle_pressed) {
            cases.cycle_selected_case(1);
        }
        if (weapon_cycle_pressed) {
            inventory.cycle(1);
        }

        if (!clock.is_paused()) {
            clock.step(dt);
            cases.update(clock.elapsed_hours());
            mall_map.update_cooldown(dt);
            sim.set_night_mode(clock.is_night());

            const mall::WeaponDef& eq_def = inventory.equipped_def();
            sim.set_melee_profile({
                eq_def.range,
                eq_def.cos_half_angle,
                eq_def.damage,
                eq_def.knockback,
                eq_def.cooldown
            });

            const std::size_t prev_kills = sim.kills();
            sim.step(dt, input);
            const int gained_kills = static_cast<int>(sim.kills() - prev_kills);
            if (gained_kills > 0 && inventory.record_equipped_kills(gained_kills)) {
                status_toast = std::string(eq_def.name) + " MAXED! READY TO EVOLVE!";
                status_toast_timer = 2.5f;
            }

            if (sim.last_melee_hits() > 0) {
                const std::string broken_name = eq_def.name;
                if (inventory.consume_equipped_durability(1)) {
                    status_toast = broken_name + " BROKE!";
                    status_toast_timer = 2.0f;
                }
            }

            // Auto-transition when walking onto a wing portal.
            if (mall_map.try_transition(sim.survivor_mut().x, sim.survivor_mut().y, false)) {
                sim.clear_zombies();
                sim.spawn_ring(mall_map.current_wing().target_horde_size, 180.0f, 34.0f, 100.0f);
                status_toast = std::string("ENTERED ") + mall_map.current_wing().name;
                status_toast_timer = 2.0f;
            }

            // Keep horde density scaled to the current wing.
            const int target_horde = mall_map.current_wing().target_horde_size;
            const std::size_t min_horde = static_cast<std::size_t>(std::max(30, (target_horde * 2) / 3));
            if (sim.zombies().size() < min_horde) {
                sim.spawn_ring(std::max(40, target_horde / 3), 300.0f, 30.0f, 100.0f);
            }
        }

        const mall::CaseFile* active_case = cases.selected_case();
        const bool case_in_wing = active_case && mall_map.location_matches_current_wing(active_case->location);
        bool near_case_beacon = false;
        if (case_in_wing) {
            const float dx = sim.survivor().x - active_case->target_x;
            const float dy = sim.survivor().y - active_case->target_y;
            near_case_beacon = (dx * dx + dy * dy) <= (72.0f * 72.0f);
        }

        const bool near_workbench = mall_map.is_near_workbench(sim.survivor().x, sim.survivor().y);
        const auto evolve_pair = near_workbench ? inventory.find_evolvable_pair() : std::nullopt;
        const auto craft_pair = near_workbench ? inventory.find_craftable_pair() : std::nullopt;
        mall::WorldMagazinePickup* near_magazine = mall_map.find_nearby_magazine(sim.survivor().x, sim.survivor().y);
        mall::WorldWeaponPickup* near_pickup = mall_map.find_nearby_pickup(sim.survivor().x, sim.survivor().y);
        const mall::ZonePortal* near_portal = mall_map.find_nearby_portal(sim.survivor().x, sim.survivor().y, 14.0f);

        std::string interact_prompt;
        if (near_case_beacon) {
            interact_prompt = "[B] RESOLVE CASE";
        } else if (evolve_pair.has_value()) {
            interact_prompt = std::string("[B] EVOLVE ") + evolve_pair->recipe.title;
        } else if (craft_pair.has_value()) {
            interact_prompt = std::string("[B] CRAFT ") + craft_pair->recipe.card_name;
        } else if (near_magazine) {
            interact_prompt = std::string("[B] READ ") + mall::get_magazine_def(near_magazine->id).name;
        } else if (near_pickup) {
            interact_prompt = std::string("[B] PICK UP ") + mall::get_weapon_def(near_pickup->id).name;
        } else if (near_portal) {
            const char* verb = "ENTER ";
            if (near_portal->kind == mall::PortalKind::MaintenanceTunnel) {
                verb = "TUNNEL ";
            } else if (near_portal->kind == mall::PortalKind::BathroomShortcut) {
                verb = "SHORTCUT ";
            }
            interact_prompt = std::string("[B] ") + verb + near_portal->label;
        }

        if (resolve_pressed) {
            if (near_case_beacon) {
                cases.complete_selected_case();
                active_case = cases.selected_case();
                status_toast = "CASE RESOLVED!";
                status_toast_timer = 2.0f;
            } else if (evolve_pair.has_value()) {
                if (const auto evolved = inventory.evolve_at_workbench()) {
                    status_toast = std::string("EVOLVED ") + mall::get_weapon_def(*evolved).name + "!";
                    status_toast_timer = 3.0f;
                }
            } else if (craft_pair.has_value()) {
                if (const auto crafted = inventory.craft_at_workbench()) {
                    status_toast = std::string("CRAFTED ") + mall::get_weapon_def(*crafted).name + "!";
                    status_toast_timer = 2.5f;
                }
            } else if (near_magazine) {
                if (inventory.add_magazine(near_magazine->id)) {
                    near_magazine->collected = true;
                    status_toast = std::string("BOOK: ") + mall::get_magazine_def(near_magazine->id).name;
                    status_toast_timer = 2.5f;
                }
            } else if (near_pickup) {
                std::optional<mall::WeaponInstance> dropped;
                mall::WeaponInstance picked{near_pickup->id, near_pickup->durability, near_pickup->max_durability};
                if (inventory.add_or_swap(picked, &dropped)) {
                    near_pickup->collected = true;
                    status_toast = std::string("EQUIPPED ") + mall::get_weapon_def(picked.id).name;
                    status_toast_timer = 2.0f;
                    if (dropped.has_value()) {
                        mall_map.current_wing_mut().pickups.push_back(mall::WorldWeaponPickup{
                            dropped->id,
                            sim.survivor().x,
                            sim.survivor().y,
                            dropped->durability,
                            dropped->max_durability,
                            false
                        });
                    }
                }
            } else if (near_portal) {
                if (mall_map.try_transition(sim.survivor_mut().x, sim.survivor_mut().y, true)) {
                    sim.clear_zombies();
                    sim.spawn_ring(mall_map.current_wing().target_horde_size, 180.0f, 34.0f, 100.0f);
                    status_toast = std::string("ENTERED ") + mall_map.current_wing().name;
                    status_toast_timer = 2.0f;
                }
            }
        }

        const bool is_night = clock.is_night();
        if (is_night) {
            SDL_SetRenderDrawColor(renderer, 20, 10, 16, 255);
        } else {
            SDL_SetRenderDrawColor(renderer, 24, 16, 20, 255);
        }
        SDL_RenderClear(renderer);

        const mall::WorldBounds& b = sim.bounds();
        const mall::WingState& wing = mall_map.current_wing();
        SDL_Rect plaza{
            static_cast<int>(b.min_x),
            static_cast<int>(b.min_y),
            static_cast<int>(b.width()),
            static_cast<int>(b.height())
        };
        const mall::RgbColor floor_col = is_night ? wing.floor_night : wing.floor_day;
        SDL_SetRenderDrawColor(renderer, floor_col.r, floor_col.g, floor_col.b, 255);
        SDL_RenderFillRect(renderer, &plaza);

        // Underground cart tunnel lane markings
        if (mall_map.is_in_maintenance_tunnels()) {
            SDL_SetRenderDrawColor(renderer, 71, 85, 105, 180);
            for (int lane_y : {180, 360, 540}) {
                SDL_Rect lane{static_cast<int>(b.min_x) + 60, lane_y - 4, static_cast<int>(b.width()) - 120, 8};
                SDL_RenderFillRect(renderer, &lane);
            }
        }

        // Wing Zone Portals (Standard, Maintenance Tunnel, Bathroom Shortcut)
        for (const mall::ZonePortal& p : wing.portals) {
            const int pr = static_cast<int>(p.radius);
            SDL_Rect door{
                static_cast<int>(p.x) - pr,
                static_cast<int>(p.y) - pr,
                pr * 2,
                pr * 2
            };
            SDL_Color fill_col{30, 58, 138, 180};
            SDL_Color border_col{96, 165, 250, 255};
            SDL_Color label_col{191, 219, 254, 255};
            if (p.kind == mall::PortalKind::MaintenanceTunnel) {
                fill_col = {120, 53, 15, 200};
                border_col = {245, 158, 11, 255};
                label_col = {253, 230, 138, 255};
            } else if (p.kind == mall::PortalKind::BathroomShortcut) {
                fill_col = {17, 94, 89, 200};
                border_col = {45, 212, 191, 255};
                label_col = {153, 246, 228, 255};
            }
            SDL_SetRenderDrawColor(renderer, fill_col.r, fill_col.g, fill_col.b, fill_col.a);
            SDL_RenderFillRect(renderer, &door);
            SDL_SetRenderDrawColor(renderer, border_col.r, border_col.g, border_col.b, border_col.a);
            SDL_RenderDrawRect(renderer, &door);
            draw_text(renderer,
                      static_cast<int>(p.x) - 34,
                      static_cast<int>(p.y) - 6,
                      1,
                      p.label,
                      label_col);
        }

        // Workbench Station
        if (wing.has_workbench) {
            SDL_Rect wb{
                static_cast<int>(wing.workbench_x) - 24,
                static_cast<int>(wing.workbench_y) - 16,
                48,
                32
            };
            SDL_SetRenderDrawColor(renderer, 30, 64, 175, 255);
            SDL_RenderFillRect(renderer, &wb);
            SDL_SetRenderDrawColor(renderer, 250, 204, 21, 255);
            SDL_RenderDrawRect(renderer, &wb);
            draw_text(renderer,
                      static_cast<int>(wing.workbench_x) - 36,
                      static_cast<int>(wing.workbench_y) - 28,
                      1,
                      "WORKBENCH",
                      SDL_Color{250, 204, 21, 255});
        }

        // World Weapon Pickups
        for (const mall::WorldWeaponPickup& p : wing.pickups) {
            if (p.collected) {
                continue;
            }
            const mall::WeaponDef& def = mall::get_weapon_def(p.id);
            SDL_Rect item_rect{
                static_cast<int>(p.x) - 9,
                static_cast<int>(p.y) - 9,
                18,
                18
            };
            SDL_SetRenderDrawColor(renderer, def.color.r, def.color.g, def.color.b, 255);
            SDL_RenderFillRect(renderer, &item_rect);
            SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
            SDL_RenderDrawRect(renderer, &item_rect);
            draw_text(renderer,
                      static_cast<int>(p.x) - 28,
                      static_cast<int>(p.y) + 12,
                      1,
                      def.name,
                      SDL_Color{226, 232, 240, 255});
        }

        // World Magazine Pickups
        for (const mall::WorldMagazinePickup& m : wing.magazines) {
            if (m.collected) {
                continue;
            }
            const mall::MagazineDef& mdef = mall::get_magazine_def(m.id);
            SDL_Rect mag_rect{
                static_cast<int>(m.x) - 9,
                static_cast<int>(m.y) - 11,
                18,
                22
            };
            SDL_SetRenderDrawColor(renderer, 147, 51, 234, 255);
            SDL_RenderFillRect(renderer, &mag_rect);
            SDL_SetRenderDrawColor(renderer, 233, 213, 255, 255);
            SDL_RenderDrawRect(renderer, &mag_rect);
            draw_text(renderer,
                      static_cast<int>(m.x) - 30,
                      static_cast<int>(m.y) + 14,
                      1,
                      mdef.name,
                      SDL_Color{233, 213, 255, 255});
        }

        // Active Case File Waypoint Beacon (when in matching wing)
        if (case_in_wing) {
            const int pulse = 18 + static_cast<int>(std::sin(pulse_time * 5.0f) * 5.0f);
            SDL_Rect outer{
                static_cast<int>(active_case->target_x) - pulse,
                static_cast<int>(active_case->target_y) - pulse,
                pulse * 2,
                pulse * 2
            };
            SDL_SetRenderDrawColor(renderer, 250, 204, 21, 255);
            SDL_RenderDrawRect(renderer, &outer);

            SDL_Rect inner{
                static_cast<int>(active_case->target_x) - 8,
                static_cast<int>(active_case->target_y) - 8,
                16,
                16
            };
            SDL_SetRenderDrawColor(renderer, near_case_beacon ? 74 : 56, near_case_beacon ? 222 : 189, 128, 255);
            SDL_RenderFillRect(renderer, &inner);

            draw_text(renderer,
                      static_cast<int>(active_case->target_x) - 36,
                      static_cast<int>(active_case->target_y) - pulse - 16,
                      2,
                      active_case->code.c_str(),
                      SDL_Color{250, 204, 21, 255});
        }

        const int z_half = static_cast<int>(sim.config().zombie_radius);
        const int z_size = z_half * 2;
        for (const mall::Zombie& z : sim.zombies()) {
            if (z.hit_flash_timer > 0.0f) {
                SDL_SetRenderDrawColor(renderer, 254, 240, 138, 255);
            } else if (z.red_eyed) {
                SDL_SetRenderDrawColor(renderer, 88, 180, 140, 255);
            } else {
                SDL_SetRenderDrawColor(renderer, 110, 231, 183, 255);
            }
            const int zx = static_cast<int>(z.x) - z_half;
            const int zy = static_cast<int>(z.y) - z_half;
            SDL_Rect zr{zx, zy, z_size, z_size};
            SDL_RenderFillRect(renderer, &zr);

            if (z.red_eyed && z.hit_flash_timer <= 0.0f) {
                SDL_SetRenderDrawColor(renderer, 239, 68, 68, 255);
                SDL_Rect eye_l{zx + 3, zy + 4, 3, 3};
                SDL_Rect eye_r{zx + z_size - 6, zy + 4, 3, 3};
                SDL_RenderFillRect(renderer, &eye_l);
                SDL_RenderFillRect(renderer, &eye_r);
            }
        }

        const mall::Survivor& s = sim.survivor();
        if (s.melee_swing_timer > 0.0f) {
            const mall::WeaponDef& eq_def = inventory.equipped_def();
            SDL_SetRenderDrawColor(renderer, eq_def.color.r, eq_def.color.g, eq_def.color.b, 255);
            const float range = sim.melee_profile().range;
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

        // Top HUD Strip
        SDL_Rect top_hud{40, 8, 1200, 48};
        SDL_SetRenderDrawColor(renderer, 15, 23, 42, 230);
        SDL_RenderFillRect(renderer, &top_hud);

        const std::string clock_str = clock.format_clock();
        const std::string rem_str = clock.format_remaining();
        draw_text(renderer, 54, 14, 2, clock_str.c_str(), SDL_Color{248, 250, 252, 255});
        draw_text(renderer, 54, 34, 2, rem_str.c_str(),
                  is_night ? SDL_Color{248, 113, 113, 255} : SDL_Color{148, 163, 184, 255});

        if (clock.is_paused()) {
            draw_text(renderer, 270, 24, 2, "PAUSED", SDL_Color{250, 204, 21, 255});
        } else if (is_night) {
            draw_text(renderer, 270, 24, 2, "NIGHT RAGE!", SDL_Color{239, 68, 68, 255});
        } else {
            draw_text(renderer, 270, 24, 2, "DAYLIGHT", SDL_Color{74, 222, 128, 255});
        }

        // Survivor HP Bar, Wing, & PP/Kills
        char stats_buf[96];
        std::snprintf(stats_buf, sizeof(stats_buf), "WING:%s  HP:%d  PP:%d  KILLS:%zu",
                      wing.short_label,
                      static_cast<int>(std::ceil(s.hp)),
                      cases.total_pp(),
                      sim.kills());
        draw_text(renderer, 420, 14, 2, stats_buf, SDL_Color{226, 232, 240, 255});

        // Equipped Weapon + Durability & Evolution Mastery Meter
        const mall::WeaponInstance eq = inventory.equipped();
        const mall::WeaponDef& eq_def = mall::get_weapon_def(eq.id);
        char wpn_buf[80];
        if (eq.is_infinite()) {
            std::snprintf(wpn_buf, sizeof(wpn_buf), "WPN: %s [INF]", eq_def.name);
        } else if (eq_def.is_combo && !eq_def.is_evolved && eq_def.max_mastery_kills > 0) {
            if (eq.is_maxed_combo()) {
                std::snprintf(wpn_buf, sizeof(wpn_buf), "WPN: %s [%d/%d] MAX",
                              eq_def.name, eq.durability, eq.max_durability);
            } else {
                std::snprintf(wpn_buf, sizeof(wpn_buf), "WPN: %s [%d/%d] %d/%dK",
                              eq_def.name, eq.durability, eq.max_durability,
                              eq.mastery_kills, eq_def.max_mastery_kills);
            }
        } else {
            std::snprintf(wpn_buf, sizeof(wpn_buf), "WPN: %s [%d/%d]",
                          eq_def.name, eq.durability, eq.max_durability);
        }
        SDL_Color wpn_col{56, 189, 248, 255};
        if (eq_def.is_evolved) {
            wpn_col = SDL_Color{217, 70, 239, 255};
        } else if (eq_def.is_combo) {
            wpn_col = SDL_Color{250, 204, 21, 255};
        }
        draw_text(renderer, 420, 34, 2, wpn_buf, wpn_col);

        // Active Case Summary on Top Right
        if (active_case) {
            char case_buf[96];
            const float win_left = std::max(0.0f, active_case->end_hour - clock.elapsed_hours());
            std::snprintf(case_buf, sizeof(case_buf), "%s: %s [%.1fH]",
                          active_case->code.c_str(), active_case->title.c_str(), win_left);
            draw_text(renderer, 830, 14, 2, case_buf, SDL_Color{250, 204, 21, 255});

            if (!interact_prompt.empty()) {
                draw_text(renderer, 830, 34, 2, interact_prompt.c_str(), SDL_Color{74, 222, 128, 255});
            } else {
                char loc_buf[64];
                std::snprintf(loc_buf, sizeof(loc_buf), "LOC: %s", active_case->location.c_str());
                draw_text(renderer, 830, 34, 2, loc_buf, SDL_Color{148, 163, 184, 255});
            }
        } else {
            if (!interact_prompt.empty()) {
                draw_text(renderer, 830, 24, 2, interact_prompt.c_str(), SDL_Color{74, 222, 128, 255});
            } else {
                char summary_buf[64];
                std::snprintf(summary_buf, sizeof(summary_buf), "CASES DONE:%zu EXP:%zu",
                              cases.count_by_status(mall::CaseStatus::Completed),
                              cases.count_by_status(mall::CaseStatus::Expired));
                draw_text(renderer, 830, 24, 2, summary_buf, SDL_Color{148, 163, 184, 255});
            }
        }

        if (status_toast_timer > 0.0f && !status_toast.empty()) {
            draw_text(renderer, 460, 72, 2, status_toast.c_str(), SDL_Color{250, 204, 21, 255});
        }

        // Optional Case Watch Overlay ([Y] / [E])
        if (show_watch) {
            SDL_Rect panel{180, 96, 920, 460};
            SDL_SetRenderDrawColor(renderer, 15, 23, 42, 240);
            SDL_RenderFillRect(renderer, &panel);
            SDL_SetRenderDrawColor(renderer, 250, 204, 21, 255);
            SDL_RenderDrawRect(renderer, &panel);

            draw_text(renderer, 204, 114, 3, "72H TRANSCEIVER CASE WATCH", SDL_Color{250, 204, 21, 255});

            int row_y = 165;
            for (const mall::CaseFile& c : cases.cases()) {
                const bool is_sel = (c.id == cases.selected_case_id());
                if (is_sel) {
                    SDL_Rect sel_bar{196, row_y - 6, 888, 36};
                    SDL_SetRenderDrawColor(renderer, 51, 65, 85, 255);
                    SDL_RenderFillRect(renderer, &sel_bar);
                }
                char row_buf[128];
                std::snprintf(row_buf, sizeof(row_buf), "%s  %-18s  %2.0fH-%2.0fH  %5d PP",
                              c.code.c_str(), c.title.c_str(), c.start_hour, c.end_hour, c.reward_pp);
                draw_text(renderer, 208, row_y, 2, row_buf, SDL_Color{241, 245, 249, 255});
                draw_text(renderer, 960, row_y, 2, status_label(c.status), status_color(c.status));
                row_y += 46;
            }
        }

        // Bottom Gamepad-First Controls Bar
        SDL_Rect bot_hud{40, 686, 1200, 26};
        SDL_SetRenderDrawColor(renderer, 15, 23, 42, 230);
        SDL_RenderFillRect(renderer, &bot_hud);
        draw_text(renderer, 54, 692, 2,
                  "[A/X/RT] MELEE  [RB] WPN  [B] INTERACT/CRAFT  [LB] CASE  [Y] WATCH  [START] PAUSE",
                  SDL_Color{148, 163, 184, 255});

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
