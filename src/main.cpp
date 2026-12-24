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

#include "blenders.hpp"
#include "horde_sim.hpp"
#include "mall_clock.hpp"
#include "mall_map.hpp"
#include "pixel_font.hpp"
#include "scoops.hpp"
#include "survivors.hpp"
#include "vehicles.hpp"
#include "weapons.hpp"
#include "xbox_cert.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>

namespace {

std::string get_suspend_save_path() {
    char* pref = SDL_GetPrefPath("PepperPancoast", "MallOutbreak");
    if (!pref) {
        return {};
    }
    std::string path(pref);
    SDL_free(pref);
    path += "suspend_state.cfg";
    return path;
}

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
    mall::ControllerCertState cert_controller{};
    cert_controller.init(controller != nullptr);

    const mall::SafeZoneMargins tv_safe = mall::compute_tv_safe_zone(1280, 720, 0.05f);
    const mall::WorldBounds play_bounds{
        static_cast<float>(tv_safe.left),
        static_cast<float>(tv_safe.top + 54),
        static_cast<float>(tv_safe.right),
        static_cast<float>(tv_safe.bottom - 32)
    };
    mall::MallMap mall_map;
    mall::WeaponInventory inventory;
    mall::FoodInventory food_inv;
    mall::HordeSim sim(play_bounds);

    mall::MallClock clock;
    const std::string suspend_path = get_suspend_save_path();
    mall::SuspendResumeState resumed_state{};
    const bool has_resumed_state = mall::load_suspend_state_from_file(suspend_path, resumed_state);
    if (has_resumed_state) {
        mall::sanitize_suspend_state(
            resumed_state,
            play_bounds.min_x, play_bounds.min_y,
            play_bounds.max_x, play_bounds.max_y,
            mall::MallMap::kWingCount);
        mall_map.set_current_wing(static_cast<mall::WingId>(resumed_state.active_wing_index));
        sim.survivor_mut().x = resumed_state.survivor_x;
        sim.survivor_mut().y = resumed_state.survivor_y;
        sim.survivor_mut().hp = resumed_state.survivor_hp;
        sim.set_kills(resumed_state.kills);
        clock.advance_hours(resumed_state.elapsed_hours);
        clock.set_paused(resumed_state.was_paused);
    }

    sim.spawn_ring(mall_map.current_wing().target_horde_size, 180.0f, 34.0f, 100.0f);

    mall::CaseManager cases;
    cases.load_default_72h_cases();
    cases.update(clock.elapsed_hours());

    mall::ScoopManager scoops;
    scoops.load_default_72h_scoops();
    scoops.update(clock.elapsed_hours());

    mall::EscortManager escorts;
    escorts.sync_with_scoops(scoops);

    mall::OtisRadio radio;
    radio.sync_with_world(clock.elapsed_hours(), cases, scoops);

    bool running = true;
    bool show_watch = false;
    bool track_scoop_objective = false;
    bool prev_melee_held = false;
    bool prev_watch_held = false;
    bool prev_cycle_held = false;
    bool prev_weapon_cycle_held = false;
    bool prev_food_cycle_held = false;
    bool prev_consume_held = false;
    bool prev_resolve_held = false;
    bool prev_pause_held = false;
    float pulse_time = 0.0f;
    std::string status_toast = has_resumed_state ? "RESUMED SAVED SESSION" : "";
    float status_toast_timer = has_resumed_state ? 2.5f : 0.0f;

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

        auto save_suspend_snapshot = [&]() {
            mall::SuspendResumeState st{};
            st.elapsed_hours = clock.elapsed_hours();
            st.survivor_x = sim.survivor().x;
            st.survivor_y = sim.survivor().y;
            st.survivor_hp = sim.survivor().hp;
            st.kills = sim.kills();
            st.active_wing_index = static_cast<std::size_t>(mall_map.current_wing_id());
            st.was_paused = clock.is_paused();
            mall::save_suspend_state_to_file(suspend_path, st);
        };

        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) {
                save_suspend_snapshot();
                running = false;
            } else if (e.type == SDL_APP_WILLENTERBACKGROUND || e.type == SDL_APP_TERMINATING) {
                clock.set_paused(true);
                save_suspend_snapshot();
            } else if (e.type == SDL_APP_DIDENTERFOREGROUND) {
                last = SDL_GetPerformanceCounter();
            } else if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE) {
                save_suspend_snapshot();
                running = false;
            } else if (e.type == SDL_KEYDOWN &&
                       cert_controller.disconnect_prompt_active &&
                       (e.key.keysym.sym == SDLK_SPACE || e.key.keysym.sym == SDLK_RETURN)) {
                if (cert_controller.dismiss_with_keyboard()) {
                    clock.set_paused(false);
                }
            } else if (e.type == SDL_CONTROLLERDEVICEADDED && !controller) {
                controller = SDL_GameControllerOpen(e.cdevice.which);
                if (controller && cert_controller.on_controller_connected()) {
                    clock.set_paused(false);
                    status_toast = "CONTROLLER RECONNECTED";
                    status_toast_timer = 2.0f;
                }
            } else if (e.type == SDL_CONTROLLERDEVICEREMOVED && controller) {
                if (SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller)) == e.cdevice.which) {
                    SDL_GameControllerClose(controller);
                    controller = open_first_controller();
                    if (!controller && cert_controller.on_controller_disconnected(clock.is_paused())) {
                        clock.set_paused(true);
                    }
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
        bool food_cycle_held = keys[SDL_SCANCODE_C];
        bool consume_held = keys[SDL_SCANCODE_H];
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
            food_cycle_held = food_cycle_held || (SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_BACK) != 0);
            consume_held = consume_held || (SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 12000);
            resolve_held = resolve_held || (SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_B) != 0);
            pause_held = pause_held || (SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_START) != 0);
        }

        input.melee_pressed = melee_held && !prev_melee_held;
        const bool watch_pressed = watch_held && !prev_watch_held;
        const bool cycle_pressed = cycle_held && !prev_cycle_held;
        const bool weapon_cycle_pressed = weapon_cycle_held && !prev_weapon_cycle_held;
        const bool food_cycle_pressed = food_cycle_held && !prev_food_cycle_held;
        const bool consume_pressed = consume_held && !prev_consume_held;
        const bool resolve_pressed = resolve_held && !prev_resolve_held;
        const bool pause_pressed = pause_held && !prev_pause_held;

        prev_melee_held = melee_held;
        prev_watch_held = watch_held;
        prev_cycle_held = cycle_held;
        prev_weapon_cycle_held = weapon_cycle_held;
        prev_food_cycle_held = food_cycle_held;
        prev_consume_held = consume_held;
        prev_resolve_held = resolve_held;
        prev_pause_held = pause_held;

        if (status_toast_timer > 0.0f) {
            status_toast_timer = std::max(0.0f, status_toast_timer - dt);
        }
        if (pause_pressed) {
            clock.toggle_paused();
        }
        if (watch_pressed) {
            if (radio.state() == mall::RadioState::Ringing ||
                radio.state() == mall::RadioState::Transmitting) {
                radio.answer_or_acknowledge();
            }
            show_watch = !show_watch;
        }
        if (cycle_pressed) {
            const bool has_case = cases.selected_case() != nullptr;
            const bool has_scoop = scoops.selected_scoop() != nullptr;
            if (track_scoop_objective && has_scoop) {
                const int prev_id = scoops.selected_scoop_id();
                scoops.cycle_selected_scoop(1);
                if (has_case && scoops.selected_scoop_id() == prev_id) {
                    track_scoop_objective = false;
                }
            } else if (has_case) {
                const int prev_id = cases.selected_case_id();
                cases.cycle_selected_case(1);
                if (has_scoop && cases.selected_case_id() == prev_id) {
                    track_scoop_objective = true;
                }
            } else if (has_scoop) {
                track_scoop_objective = true;
                scoops.cycle_selected_scoop(1);
            }
        }
        if (weapon_cycle_pressed) {
            inventory.cycle(1);
        }
        if (food_cycle_pressed) {
            food_inv.cycle(1);
        }
        if (consume_pressed && !clock.is_paused()) {
            if (const auto item = food_inv.consume_active()) {
                if (item->is_juice) {
                    sim.drink_juice(item->juice);
                    status_toast = std::string("DRANK ") + mall::get_juice_def(item->juice).name + "!";
                } else {
                    sim.consume_food(item->food);
                    status_toast = std::string("ATE ") + mall::get_food_def(item->food).name + "!";
                }
                status_toast_timer = 2.2f;
            }
        }

        if (!clock.is_paused()) {
            clock.step(dt);
            cases.update(clock.elapsed_hours());
            scoops.update(clock.elapsed_hours());
            escorts.sync_with_scoops(scoops);
            radio.sync_with_world(clock.elapsed_hours(), cases, scoops);
            radio.step(dt);
            mall_map.update_cooldown(dt);
            sim.set_night_mode(clock.is_night());
            sim.set_carrying_survivor(escorts.is_carrying());

            const mall::WeaponDef& eq_def = inventory.equipped_def();
            sim.set_melee_profile({
                eq_def.range,
                eq_def.cos_half_angle,
                eq_def.damage,
                eq_def.knockback,
                eq_def.cooldown
            });

            const float prev_player_hp = sim.survivor().hp;
            const std::size_t prev_kills = sim.kills();
            sim.step(dt, input);
            const int gained_kills = static_cast<int>(sim.kills() - prev_kills);
            if (!sim.is_mounted() && gained_kills > 0 && inventory.record_equipped_kills(gained_kills)) {
                status_toast = std::string(eq_def.name) + " MAXED! READY TO EVOLVE!";
                status_toast_timer = 2.5f;
            }
            if (sim.survivor().hp < prev_player_hp && radio.interrupt_call()) {
                status_toast = "OTIS CUT OFF! CALLING BACK...";
                status_toast_timer = 2.0f;
            }

            if (sim.last_vehicle_broke()) {
                status_toast = "VEHICLE WRECKED!";
                status_toast_timer = 2.2f;
            }

            if (!sim.is_mounted() && sim.last_melee_hits() > 0) {
                const std::string broken_name = eq_def.name;
                if (inventory.consume_equipped_durability(1)) {
                    status_toast = broken_name + " BROKE!";
                    status_toast_timer = 2.0f;
                }
            }

            // Auto-transition when walking onto a wing portal.
            if (mall_map.try_transition(sim.survivor_mut().x, sim.survivor_mut().y, false)) {
                sim.clear_zombies();
                if (mall_map.current_wing().target_horde_size > 0) {
                    sim.spawn_ring(mall_map.current_wing().target_horde_size, 180.0f, 34.0f, 100.0f);
                }
                escorts.on_player_wing_transition(
                    mall_map.current_wing_id(), sim.survivor().x, sim.survivor().y, play_bounds);
                status_toast = std::string("ENTERED ") + mall_map.current_wing().name;
                status_toast_timer = 2.0f;
            }

            const mall::EscortStepEvents escort_events = escorts.step(dt, mall_map, sim, &scoops);
            if (escort_events.pp_awarded > 0) {
                cases.add_bonus_pp(escort_events.pp_awarded);
                radio.push_call(mall::RadioCall{
                    0,
                    "OTIS",
                    "SAFE HOUSE",
                    "SURVIVOR RESCUED",
                    "SECURITY ROOM",
                    "GREAT WORK! ESCORT SAFE! +" + std::to_string(escort_events.pp_awarded) + " PP!",
                    mall::RadioUrgency::SafeHouse,
                    -1,
                    -1,
                    4.5f
                });
                status_toast = "SAFE HOUSE RESCUE! +" + std::to_string(escort_events.pp_awarded) + " PP!";
                status_toast_timer = 3.0f;
            } else if (!escort_events.died_ids.empty()) {
                status_toast = "A SURVIVOR DIED!";
                status_toast_timer = 2.5f;
            } else if (!escort_events.became_injured_ids.empty()) {
                status_toast = "SURVIVOR INJURED! [B] CARRY!";
                status_toast_timer = 2.5f;
            } else if (!escort_events.broken_weapon_names.empty()) {
                status_toast = "ALLY " + escort_events.broken_weapon_names.front() + " BROKE!";
                status_toast_timer = 2.0f;
            }

            // Keep horde density scaled to the current wing (Security Room Safe House stays zombie-free).
            const int target_horde = mall_map.current_wing().target_horde_size;
            if (target_horde > 0) {
                const std::size_t min_horde = static_cast<std::size_t>(std::max(30, (target_horde * 2) / 3));
                if (sim.zombies().size() < min_horde) {
                    sim.spawn_ring(std::max(40, target_horde / 3), 300.0f, 30.0f, 100.0f);
                }
            }
        }

        const mall::CaseFile* active_case = cases.selected_case();
        const mall::RescueScoop* active_scoop = scoops.selected_scoop();
        if (!active_case && active_scoop) {
            track_scoop_objective = true;
        } else if (!active_scoop) {
            track_scoop_objective = false;
        }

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
        const mall::BlenderStation* near_blender = mall_map.find_nearby_blender(sim.survivor().x, sim.survivor().y);
        const auto blend_pair = near_blender ? food_inv.find_blendable_pair() : std::nullopt;
        mall::FoodCourtStall* near_stall = mall_map.find_nearby_food_stall(sim.survivor().x, sim.survivor().y);
        mall::WorldFoodPickup* near_food = mall_map.find_nearby_food_pickup(sim.survivor().x, sim.survivor().y);
        mall::EscortSurvivor* near_recruit = escorts.find_nearby_recruitable(
            mall_map.current_wing_id(), sim.survivor().x, sim.survivor().y);
        mall::EscortSurvivor* near_weapon_target = escorts.find_nearby_weapon_recipient(
            mall_map.current_wing_id(), sim.survivor().x, sim.survivor().y);
        const bool carrying_survivor = escorts.is_carrying();
        const bool holding_real_weapon = !inventory.empty();
        mall::WorldVehicle* near_vehicle = (!sim.is_mounted() && !carrying_survivor)
                                               ? mall_map.find_nearby_vehicle(sim.survivor().x, sim.survivor().y)
                                               : nullptr;
        mall::WorldMagazinePickup* near_magazine = mall_map.find_nearby_magazine(sim.survivor().x, sim.survivor().y);
        mall::WorldWeaponPickup* near_pickup = mall_map.find_nearby_pickup(sim.survivor().x, sim.survivor().y);
        const mall::ZonePortal* near_portal = mall_map.find_nearby_portal(sim.survivor().x, sim.survivor().y, 14.0f);

        std::string interact_prompt;
        if (near_case_beacon) {
            interact_prompt = "[B] RESOLVE CASE";
        } else if (sim.is_mounted()) {
            interact_prompt = std::string("[B] DISMOUNT ") + mall::get_vehicle_def(sim.mounted_vehicle()->id).name;
        } else if (near_recruit) {
            if (near_recruit->injured) {
                interact_prompt = carrying_survivor
                                      ? "ALREADY CARRYING!"
                                      : (std::string("[B] CARRY ") + near_recruit->name);
            } else {
                interact_prompt = std::string("[B] ESCORT ") + near_recruit->name;
            }
        } else if (evolve_pair.has_value()) {
            interact_prompt = std::string("[B] EVOLVE ") + evolve_pair->recipe.title;
        } else if (craft_pair.has_value()) {
            interact_prompt = std::string("[B] CRAFT ") + craft_pair->recipe.card_name;
        } else if (blend_pair.has_value()) {
            interact_prompt = std::string("[B] BLEND ") + blend_pair->recipe.name;
        } else if (near_blender) {
            interact_prompt = "BLENDER: NEED 2 FOODS";
        } else if (near_stall) {
            interact_prompt = std::string("[B] TAKE ") + mall::get_food_def(near_stall->food).name;
        } else if (near_food) {
            interact_prompt = std::string("[B] PICK UP ") + mall::get_food_def(near_food->id).name;
        } else if (near_vehicle) {
            interact_prompt = std::string("[B] RIDE ") + mall::get_vehicle_def(near_vehicle->id).name;
        } else if (near_magazine) {
            interact_prompt = std::string("[B] READ ") + mall::get_magazine_def(near_magazine->id).name;
        } else if (near_pickup) {
            interact_prompt = std::string("[B] PICK UP ") + mall::get_weapon_def(near_pickup->id).name;
        } else if (near_weapon_target && holding_real_weapon) {
            interact_prompt = std::string("[B] GIVE ") + inventory.equipped_def().name + " TO " + near_weapon_target->name;
        } else if (near_portal) {
            const char* verb = "ENTER ";
            if (near_portal->kind == mall::PortalKind::MaintenanceTunnel) {
                verb = "TUNNEL ";
            } else if (near_portal->kind == mall::PortalKind::BathroomShortcut) {
                verb = "SHORTCUT ";
            }
            interact_prompt = std::string("[B] ") + verb + near_portal->label;
        } else if (carrying_survivor) {
            interact_prompt = std::string("[B] SET DOWN ") + escorts.carried_survivor()->name;
        }

        if (resolve_pressed) {
            if (near_case_beacon) {
                cases.complete_selected_case();
                active_case = cases.selected_case();
                status_toast = "CASE RESOLVED!";
                status_toast_timer = 2.0f;
            } else if (sim.is_mounted()) {
                if (const auto parked = sim.dismount_vehicle()) {
                    if (!parked->destroyed) {
                        mall_map.current_wing_mut().vehicles.push_back(*parked);
                    }
                    status_toast = std::string("DISMOUNTED ") + mall::get_vehicle_def(parked->id).name;
                    status_toast_timer = 1.8f;
                }
            } else if (near_recruit) {
                const std::string sname = near_recruit->name;
                const bool was_injured = near_recruit->injured;
                if (escorts.recruit_or_carry(near_recruit->id, sim.survivor().x, sim.survivor().y, &scoops)) {
                    sim.set_carrying_survivor(escorts.is_carrying());
                    status_toast = (was_injured ? "CARRYING " : "ESCORTING ") + sname + " TO SECURITY!";
                    status_toast_timer = 2.5f;
                } else {
                    status_toast = "ALREADY CARRYING A SURVIVOR!";
                    status_toast_timer = 2.0f;
                }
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
            } else if (blend_pair.has_value()) {
                if (const auto juice = food_inv.blend_at_blender()) {
                    status_toast = std::string("BLENDED ") + mall::get_juice_def(*juice).name + "!";
                    status_toast_timer = 2.5f;
                }
            } else if (near_stall) {
                if (!food_inv.is_full()) {
                    if (const auto taken = near_stall->take_one()) {
                        food_inv.add_food(*taken);
                        status_toast = std::string("TOOK ") + mall::get_food_def(*taken).name;
                        status_toast_timer = 2.0f;
                    }
                } else if (sim.survivor().hp < sim.survivor().max_hp) {
                    if (const auto taken = near_stall->take_one()) {
                        sim.consume_food(*taken);
                        status_toast = std::string("ATE ") + mall::get_food_def(*taken).name;
                        status_toast_timer = 2.0f;
                    }
                } else {
                    status_toast = "FOOD BELT FULL! [LT] EAT";
                    status_toast_timer = 2.0f;
                }
            } else if (near_food) {
                if (food_inv.add_food(near_food->id)) {
                    near_food->collected = true;
                    status_toast = std::string("FOOD: ") + mall::get_food_def(near_food->id).name;
                    status_toast_timer = 2.0f;
                } else {
                    sim.consume_food(near_food->id);
                    near_food->collected = true;
                    status_toast = std::string("ATE ") + mall::get_food_def(near_food->id).name;
                    status_toast_timer = 2.0f;
                }
            } else if (near_vehicle) {
                if (sim.mount_vehicle(near_vehicle->id, near_vehicle->durability, near_vehicle->max_durability)) {
                    const mall::VehicleId vid = near_vehicle->id;
                    near_vehicle->destroyed = true;
                    status_toast = std::string("RIDING ") + mall::get_vehicle_def(vid).name + "!";
                    status_toast_timer = 2.2f;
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
            } else if (near_weapon_target && holding_real_weapon) {
                const std::string wpn_name = inventory.equipped_def().name;
                if (escorts.hand_weapon(near_weapon_target->id, inventory)) {
                    status_toast = "GAVE " + wpn_name + " TO " + near_weapon_target->name + "!";
                    status_toast_timer = 2.2f;
                }
            } else if (near_portal) {
                if (mall_map.try_transition(sim.survivor_mut().x, sim.survivor_mut().y, true)) {
                    sim.clear_zombies();
                    if (mall_map.current_wing().target_horde_size > 0) {
                        sim.spawn_ring(mall_map.current_wing().target_horde_size, 180.0f, 34.0f, 100.0f);
                    }
                    escorts.on_player_wing_transition(
                        mall_map.current_wing_id(), sim.survivor().x, sim.survivor().y, play_bounds);
                    status_toast = std::string("ENTERED ") + mall_map.current_wing().name;
                    status_toast_timer = 2.0f;
                }
            } else if (carrying_survivor) {
                const std::string sname = escorts.carried_survivor()->name;
                if (escorts.set_down_carried(sim.survivor().x, sim.survivor().y, play_bounds)) {
                    sim.set_carrying_survivor(false);
                    status_toast = "SET DOWN " + sname;
                    status_toast_timer = 1.8f;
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

        // Security Room Safe House Pad
        if (wing.has_safe_house) {
            const int sr = static_cast<int>(wing.safe_house_radius);
            SDL_Rect sh_pad{
                static_cast<int>(wing.safe_house_x) - sr,
                static_cast<int>(wing.safe_house_y) - sr,
                sr * 2,
                sr * 2
            };
            SDL_SetRenderDrawColor(renderer, 20, 83, 45, 190);
            SDL_RenderFillRect(renderer, &sh_pad);
            const bool escort_here = escorts.active_escort_count() > 0;
            SDL_SetRenderDrawColor(renderer, escort_here ? 74 : 34, escort_here ? 222 : 197, escort_here ? 128 : 94, 255);
            SDL_RenderDrawRect(renderer, &sh_pad);
            draw_text(renderer,
                      static_cast<int>(wing.safe_house_x) - 60,
                      static_cast<int>(wing.safe_house_y) - sr - 18,
                      2,
                      "SAFE HOUSE",
                      SDL_Color{74, 222, 128, 255});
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

        // Food Court Stalls
        for (const mall::FoodCourtStall& st : wing.food_stalls) {
            const mall::FoodDef& fdef = mall::get_food_def(st.food);
            SDL_Rect counter{
                static_cast<int>(st.x) - 28,
                static_cast<int>(st.y) - 14,
                56,
                28
            };
            SDL_SetRenderDrawColor(renderer, 51, 65, 85, 255);
            SDL_RenderFillRect(renderer, &counter);
            SDL_SetRenderDrawColor(renderer, fdef.color.r, fdef.color.g, fdef.color.b, 255);
            SDL_RenderDrawRect(renderer, &counter);
            SDL_Rect awning{
                static_cast<int>(st.x) - 28,
                static_cast<int>(st.y) - 14,
                56,
                7
            };
            SDL_RenderFillRect(renderer, &awning);
            draw_text(renderer,
                      static_cast<int>(st.x) - 32,
                      static_cast<int>(st.y) - 26,
                      1,
                      st.name,
                      SDL_Color{fdef.color.r, fdef.color.g, fdef.color.b, 255});
            char stock_buf[24];
            std::snprintf(stock_buf, sizeof(stock_buf), "%s %d", fdef.name, st.stock);
            draw_text(renderer,
                      static_cast<int>(st.x) - 34,
                      static_cast<int>(st.y) + 18,
                      1,
                      stock_buf,
                      SDL_Color{226, 232, 240, 255});
        }

        // Blender Stations
        for (const mall::BlenderStation& bl : wing.blenders) {
            SDL_Rect base{
                static_cast<int>(bl.x) - 14,
                static_cast<int>(bl.y) - 14,
                28,
                28
            };
            SDL_SetRenderDrawColor(renderer, 14, 116, 144, 255);
            SDL_RenderFillRect(renderer, &base);
            SDL_SetRenderDrawColor(renderer, 103, 232, 249, 255);
            SDL_RenderDrawRect(renderer, &base);
            draw_text(renderer,
                      static_cast<int>(bl.x) - 22,
                      static_cast<int>(bl.y) - 26,
                      1,
                      bl.label,
                      SDL_Color{103, 232, 249, 255});
        }

        // World Food Pickups
        for (const mall::WorldFoodPickup& fp : wing.food_pickups) {
            if (fp.collected) {
                continue;
            }
            const mall::FoodDef& fdef = mall::get_food_def(fp.id);
            SDL_Rect frect{
                static_cast<int>(fp.x) - 8,
                static_cast<int>(fp.y) - 8,
                16,
                16
            };
            SDL_SetRenderDrawColor(renderer, fdef.color.r, fdef.color.g, fdef.color.b, 255);
            SDL_RenderFillRect(renderer, &frect);
            SDL_SetRenderDrawColor(renderer, 254, 249, 195, 255);
            SDL_RenderDrawRect(renderer, &frect);
            draw_text(renderer,
                      static_cast<int>(fp.x) - 28,
                      static_cast<int>(fp.y) + 12,
                      1,
                      fdef.name,
                      SDL_Color{254, 249, 195, 255});
        }

        // Parked Rideable Mall Vehicles
        for (const mall::WorldVehicle& v : wing.vehicles) {
            if (v.destroyed || v.durability <= 0) {
                continue;
            }
            const mall::VehicleDef& vdef = mall::get_vehicle_def(v.id);
            const int vr = static_cast<int>(vdef.radius);
            SDL_Rect vrect{
                static_cast<int>(v.x) - vr,
                static_cast<int>(v.y) - vr + 4,
                vr * 2,
                vr * 2 - 8
            };
            SDL_SetRenderDrawColor(renderer, vdef.color.r, vdef.color.g, vdef.color.b, 255);
            SDL_RenderFillRect(renderer, &vrect);
            SDL_SetRenderDrawColor(renderer, 15, 23, 42, 255);
            SDL_RenderDrawRect(renderer, &vrect);
            if (vdef.has_side_blades) {
                SDL_SetRenderDrawColor(renderer, 253, 224, 71, 255);
                SDL_Rect blade_top{static_cast<int>(v.x) - vr - 4, static_cast<int>(v.y) - vr, 8, 6};
                SDL_Rect blade_bot{static_cast<int>(v.x) - vr - 4, static_cast<int>(v.y) + vr - 6, 8, 6};
                SDL_RenderFillRect(renderer, &blade_top);
                SDL_RenderFillRect(renderer, &blade_bot);
            }
            draw_text(renderer,
                      static_cast<int>(v.x) - 34,
                      static_cast<int>(v.y) + vr + 4,
                      1,
                      vdef.name,
                      SDL_Color{vdef.color.r, vdef.color.g, vdef.color.b, 255});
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

        // Active Rescue Scoop Waypoint Beacons (when waiting in current wing)
        for (const mall::RescueScoop& sc : scoops.scoops()) {
            if (sc.status != mall::CaseStatus::Active || sc.wing != wing.id || sc.recruited) {
                continue;
            }
            const int pulse = 18 + static_cast<int>(std::sin(pulse_time * 5.0f) * 4.0f);
            SDL_Rect sc_outer{
                static_cast<int>(sc.spawn_x) - pulse,
                static_cast<int>(sc.spawn_y) - pulse,
                pulse * 2,
                pulse * 2
            };
            SDL_SetRenderDrawColor(renderer, 45, 212, 191, 255);
            SDL_RenderDrawRect(renderer, &sc_outer);
            draw_text(renderer,
                      static_cast<int>(sc.spawn_x) - 36,
                      static_cast<int>(sc.spawn_y) - pulse - 16,
                      2,
                      sc.code.c_str(),
                      SDL_Color{45, 212, 191, 255});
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
        if (sim.juice_buffs().fire_breath_visual_timer > 0.0f) {
            const float base_ang = std::atan2(s.facing_y, s.facing_x);
            for (int step = -4; step <= 4; ++step) {
                const float a = base_ang + static_cast<float>(step) * 0.16f;
                const int ex = static_cast<int>(s.x + std::cos(a) * 195.0f);
                const int ey = static_cast<int>(s.y + std::sin(a) * 195.0f);
                SDL_SetRenderDrawColor(renderer, (step % 2 == 0) ? 249 : 253, (step % 2 == 0) ? 115 : 224, 22, 255);
                SDL_RenderDrawLine(renderer, static_cast<int>(s.x), static_cast<int>(s.y), ex, ey);
            }
        }
        if (s.melee_swing_timer > 0.0f) {
            const mall::WeaponDef& eq_def = inventory.equipped_def();
            SDL_SetRenderDrawColor(renderer, eq_def.color.r, eq_def.color.g, eq_def.color.b, 255);
            const float range = sim.is_mounted()
                                    ? (mall::get_vehicle_def(sim.mounted_vehicle()->id).radius + 44.0f)
                                    : sim.melee_profile().range;
            const float base_ang = std::atan2(s.facing_y, s.facing_x);
            for (int step = -3; step <= 3; ++step) {
                const float a = base_ang + static_cast<float>(step) * 0.28f;
                const int ex = static_cast<int>(s.x + std::cos(a) * range);
                const int ey = static_cast<int>(s.y + std::sin(a) * range);
                SDL_RenderDrawLine(renderer, static_cast<int>(s.x), static_cast<int>(s.y), ex, ey);
            }
        }

        if (sim.is_mounted()) {
            const mall::VehicleDef& vdef = mall::get_vehicle_def(sim.mounted_vehicle()->id);
            const int vr = static_cast<int>(vdef.radius);
            SDL_Rect chassis{
                static_cast<int>(s.x) - vr,
                static_cast<int>(s.y) - vr + 3,
                vr * 2,
                vr * 2 - 6
            };
            SDL_SetRenderDrawColor(renderer, vdef.color.r, vdef.color.g, vdef.color.b, 255);
            SDL_RenderFillRect(renderer, &chassis);
            SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
            SDL_RenderDrawRect(renderer, &chassis);
            if (vdef.has_side_blades) {
                SDL_SetRenderDrawColor(renderer, 253, 224, 71, 255);
                SDL_Rect blade_l{static_cast<int>(s.x) - vr - 5, static_cast<int>(s.y) - 5, 10, 10};
                SDL_Rect blade_r{static_cast<int>(s.x) + vr - 5, static_cast<int>(s.y) - 5, 10, 10};
                SDL_RenderFillRect(renderer, &blade_l);
                SDL_RenderFillRect(renderer, &blade_r);
            }
            SDL_Rect rider{static_cast<int>(s.x) - 8, static_cast<int>(s.y) - 8, 16, 16};
            SDL_SetRenderDrawColor(renderer, 251, 146, 60, 255);
            SDL_RenderFillRect(renderer, &rider);
        } else {
            const int p_half = static_cast<int>(s.radius);
            SDL_Rect pr{
                static_cast<int>(s.x) - p_half,
                static_cast<int>(s.y) - p_half,
                p_half * 2,
                p_half * 2
            };
            SDL_SetRenderDrawColor(renderer, sim.has_quickstep() ? 56 : 251, sim.has_quickstep() ? 189 : 146, sim.has_quickstep() ? 248 : 60, 255);
            SDL_RenderFillRect(renderer, &pr);
        }

        // Nectar Queen Bees
        for (const mall::HordeSim::QueenBee& bee : sim.queen_bees()) {
            SDL_Rect brect{static_cast<int>(bee.x) - 4, static_cast<int>(bee.y) - 4, 8, 8};
            SDL_SetRenderDrawColor(renderer, 250, 204, 21, 255);
            SDL_RenderFillRect(renderer, &brect);
            SDL_SetRenderDrawColor(renderer, 15, 23, 42, 255);
            SDL_RenderDrawRect(renderer, &brect);
        }

        // Escort Survivors in Current Wing
        for (const mall::EscortSurvivor& es : escorts.survivors()) {
            if (es.wing != wing.id ||
                es.state == mall::EscortState::Dead ||
                es.state == mall::EscortState::Expired) {
                continue;
            }
            const int draw_x = static_cast<int>(es.x);
            const int draw_y = (es.state == mall::EscortState::BeingCarried)
                                   ? static_cast<int>(es.y) - 18
                                   : static_cast<int>(es.y);
            const int er = static_cast<int>(es.radius);
            if (es.swing_visual_timer > 0.0f) {
                const mall::WeaponDef& ew = mall::get_weapon_def(es.weapon.id);
                SDL_SetRenderDrawColor(renderer, ew.color.r, ew.color.g, ew.color.b, 255);
                const float base_ang = std::atan2(es.facing_y, es.facing_x);
                for (int step = -2; step <= 2; ++step) {
                    const float a = base_ang + static_cast<float>(step) * 0.25f;
                    SDL_RenderDrawLine(renderer, draw_x, draw_y,
                                       static_cast<int>(es.x + std::cos(a) * ew.range),
                                       static_cast<int>(es.y + std::sin(a) * ew.range));
                }
            }
            SDL_Rect er_rect{draw_x - er, draw_y - er, er * 2, er * 2};
            SDL_Color body_col{45, 212, 191, 255};
            if (es.state == mall::EscortState::Rescued) {
                body_col = {74, 222, 128, 255};
            } else if (es.injured) {
                body_col = {248, 113, 113, 255};
            }
            SDL_SetRenderDrawColor(renderer, body_col.r, body_col.g, body_col.b, 255);
            SDL_RenderFillRect(renderer, &er_rect);
            SDL_SetRenderDrawColor(renderer, 248, 250, 252, 255);
            SDL_RenderDrawRect(renderer, &er_rect);

            char es_label[64];
            if (es.state == mall::EscortState::Rescued) {
                std::snprintf(es_label, sizeof(es_label), "%s SAFE", es.name.c_str());
            } else if (es.state == mall::EscortState::BeingCarried) {
                std::snprintf(es_label, sizeof(es_label), "CARRY:%s", es.name.c_str());
            } else if (es.injured) {
                std::snprintf(es_label, sizeof(es_label), "%s [INJURED]", es.name.c_str());
            } else if (es.weapon.id != mall::WeaponId::Fists) {
                std::snprintf(es_label, sizeof(es_label), "%s [%s]",
                              es.name.c_str(), mall::get_weapon_def(es.weapon.id).name);
            } else {
                std::snprintf(es_label, sizeof(es_label), "%s %dHP",
                              es.name.c_str(), static_cast<int>(std::ceil(es.hp)));
            }
            draw_text(renderer, draw_x - 36, draw_y - er - 14, 1, es_label, body_col);
        }

        // Facing indicator
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
        SDL_RenderDrawLine(
            renderer,
            static_cast<int>(s.x),
            static_cast<int>(s.y),
            static_cast<int>(s.x + s.facing_x * (s.radius + 10.0f)),
            static_cast<int>(s.y + s.facing_y * (s.radius + 10.0f)));

        // Top HUD Strip (10-foot TV safe-zone aligned)
        const int hud_x = tv_safe.left;
        const int hud_y = tv_safe.top;
        const int hud_w = tv_safe.width();
        SDL_Rect top_hud{hud_x, hud_y, hud_w, 48};
        SDL_SetRenderDrawColor(renderer, 15, 23, 42, 230);
        SDL_RenderFillRect(renderer, &top_hud);

        const std::string clock_str = clock.format_clock();
        const std::string rem_str = clock.format_remaining();
        draw_text(renderer, hud_x + 12, hud_y + 6, 2, clock_str.c_str(), SDL_Color{248, 250, 252, 255});
        draw_text(renderer, hud_x + 12, hud_y + 26, 2, rem_str.c_str(),
                  is_night ? SDL_Color{248, 113, 113, 255} : SDL_Color{148, 163, 184, 255});

        if (clock.is_paused()) {
            draw_text(renderer, hud_x + 224, hud_y + 16, 2, "PAUSED", SDL_Color{250, 204, 21, 255});
        } else if (is_night) {
            draw_text(renderer, hud_x + 224, hud_y + 16, 2, "NIGHT RAGE!", SDL_Color{239, 68, 68, 255});
        } else {
            draw_text(renderer, hud_x + 224, hud_y + 16, 2, "DAYLIGHT", SDL_Color{74, 222, 128, 255});
        }

        // Survivor HP Bar, Wing, & PP/Kills
        char stats_buf[96];
        std::snprintf(stats_buf, sizeof(stats_buf), "WING:%s  HP:%d  PP:%d  KILLS:%zu",
                      wing.short_label,
                      static_cast<int>(std::ceil(s.hp)),
                      cases.total_pp(),
                      sim.kills());
        draw_text(renderer, hud_x + 368, hud_y + 6, 2, stats_buf, SDL_Color{226, 232, 240, 255});

        // Equipped Weapon / Mounted Vehicle + Held Food/Juice + Active Buffs
        char wpn_buf[96];
        SDL_Color wpn_col{56, 189, 248, 255};
        if (sim.is_mounted()) {
            const auto& mv = *sim.mounted_vehicle();
            const mall::VehicleDef& vdef = mall::get_vehicle_def(mv.id);
            std::snprintf(wpn_buf, sizeof(wpn_buf), "RIDE: %s [%d/%d]",
                          vdef.name, mv.durability, mv.max_durability);
            wpn_col = SDL_Color{vdef.color.r, vdef.color.g, vdef.color.b, 255};
        } else {
            const mall::WeaponInstance eq = inventory.equipped();
            const mall::WeaponDef& eq_def = mall::get_weapon_def(eq.id);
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
            if (eq_def.is_evolved) {
                wpn_col = SDL_Color{217, 70, 239, 255};
            } else if (eq_def.is_combo) {
                wpn_col = SDL_Color{250, 204, 21, 255};
            }
        }
        draw_text(renderer, hud_x + 368, hud_y + 26, 2, wpn_buf, wpn_col);

        // Held Food / Juice & Active Juice Buffs badge below top HUD
        if (!food_inv.empty() || sim.has_quickstep() || sim.has_spitfire() || sim.has_nectar()) {
            char belt_buf[128];
            const auto active_food = food_inv.active_item();
            std::snprintf(
                belt_buf, sizeof(belt_buf), "BELT[%zu]: %s%s%s%s",
                food_inv.slots().size(),
                active_food ? active_food->name() : "EMPTY",
                sim.has_quickstep() ? " [QS]" : "",
                sim.has_spitfire() ? " [SF]" : "",
                sim.has_nectar() ? " [NEC]" : "");
            draw_text(renderer, hud_x + 8, hud_y + 56, 2, belt_buf, SDL_Color{103, 232, 249, 255});
        }

        // Active Objective Summary on Top Right (Case, Rescue Scoop, or Safe House Escort)
        const int obj_x = hud_x + 768;
        const bool showing_scoop = track_scoop_objective && active_scoop != nullptr;
        if (showing_scoop) {
            char scoop_buf[96];
            const float win_left = std::max(0.0f, active_scoop->end_hour - clock.elapsed_hours());
            std::snprintf(scoop_buf, sizeof(scoop_buf), "%s: %s [%.1fH]",
                          active_scoop->code.c_str(), active_scoop->survivor_name.c_str(), win_left);
            draw_text(renderer, obj_x, hud_y + 6, 2, scoop_buf, SDL_Color{45, 212, 191, 255});

            if (!interact_prompt.empty()) {
                draw_text(renderer, obj_x, hud_y + 26, 2, interact_prompt.c_str(), SDL_Color{74, 222, 128, 255});
            } else if (escorts.active_escort_count() > 0) {
                char esc_buf[64];
                std::snprintf(esc_buf, sizeof(esc_buf), "ESCORT[%zu] -> SECURITY ROOM",
                              escorts.active_escort_count());
                draw_text(renderer, obj_x, hud_y + 26, 2, esc_buf, SDL_Color{74, 222, 128, 255});
            } else {
                char loc_buf[64];
                std::snprintf(loc_buf, sizeof(loc_buf), "LOC: %s", active_scoop->location.c_str());
                draw_text(renderer, obj_x, hud_y + 26, 2, loc_buf, SDL_Color{148, 163, 184, 255});
            }
        } else if (active_case) {
            char case_buf[96];
            const float win_left = std::max(0.0f, active_case->end_hour - clock.elapsed_hours());
            std::snprintf(case_buf, sizeof(case_buf), "%s: %s [%.1fH]",
                          active_case->code.c_str(), active_case->title.c_str(), win_left);
            draw_text(renderer, obj_x, hud_y + 6, 2, case_buf, SDL_Color{250, 204, 21, 255});

            if (!interact_prompt.empty()) {
                draw_text(renderer, obj_x, hud_y + 26, 2, interact_prompt.c_str(), SDL_Color{74, 222, 128, 255});
            } else if (escorts.active_escort_count() > 0) {
                char esc_buf[64];
                std::snprintf(esc_buf, sizeof(esc_buf), "ESCORT[%zu] -> SECURITY ROOM",
                              escorts.active_escort_count());
                draw_text(renderer, obj_x, hud_y + 26, 2, esc_buf, SDL_Color{74, 222, 128, 255});
            } else {
                char loc_buf[64];
                std::snprintf(loc_buf, sizeof(loc_buf), "LOC: %s", active_case->location.c_str());
                draw_text(renderer, obj_x, hud_y + 26, 2, loc_buf, SDL_Color{148, 163, 184, 255});
            }
        } else {
            if (!interact_prompt.empty()) {
                draw_text(renderer, obj_x, hud_y + 16, 2, interact_prompt.c_str(), SDL_Color{74, 222, 128, 255});
            } else {
                char summary_buf[64];
                std::snprintf(summary_buf, sizeof(summary_buf), "CASES:%zu SAVED:%zu",
                              cases.count_by_status(mall::CaseStatus::Completed),
                              escorts.rescued_count());
                draw_text(renderer, obj_x, hud_y + 16, 2, summary_buf, SDL_Color{148, 163, 184, 255});
            }
        }

        if (status_toast_timer > 0.0f && !status_toast.empty()) {
            draw_text(renderer, hud_x + 410, hud_y + 62, 2, status_toast.c_str(), SDL_Color{250, 204, 21, 255});
        }

        // Dynamic Otis Radio Transceiver Banner (TV safe-zone aligned)
        if (radio.state() != mall::RadioState::Idle) {
            const int rbox_y = tv_safe.bottom - 94;
            SDL_Rect rbox{hud_x, rbox_y, hud_w, 62};
            SDL_SetRenderDrawColor(renderer, 15, 23, 42, 240);
            SDL_RenderFillRect(renderer, &rbox);

            SDL_Color rborder{45, 212, 191, 255};
            if (radio.state() == mall::RadioState::Interrupted) {
                rborder = {248, 113, 113, 255};
            } else if (radio.state() == mall::RadioState::Ringing) {
                rborder = (static_cast<int>(pulse_time * 8.0f) % 2 == 0)
                              ? SDL_Color{250, 204, 21, 255}
                              : SDL_Color{74, 222, 128, 255};
            } else if (radio.current_call().has_value()) {
                switch (radio.current_call()->urgency) {
                    case mall::RadioUrgency::MainCase:     rborder = {250, 204, 21, 255}; break;
                    case mall::RadioUrgency::RescueScoop:  rborder = {45, 212, 191, 255}; break;
                    case mall::RadioUrgency::ExpiringSoon: rborder = {251, 146, 60, 255}; break;
                    case mall::RadioUrgency::CaseExpired:  rborder = {248, 113, 113, 255}; break;
                    case mall::RadioUrgency::SafeHouse:    rborder = {74, 222, 128, 255}; break;
                }
            }
            SDL_SetRenderDrawColor(renderer, rborder.r, rborder.g, rborder.b, 255);
            SDL_RenderDrawRect(renderer, &rbox);

            if (radio.state() == mall::RadioState::Interrupted) {
                draw_text(renderer, hud_x + 16, rbox_y + 8, 2, "OTIS TRANSCEIVER [SIGNAL LOST]", rborder);
                draw_text(renderer, hud_x + 16, rbox_y + 32, 2, "HEY! DON'T CUT ME OFF! CALLING RIGHT BACK...",
                          SDL_Color{248, 250, 252, 255});
            } else if (radio.current_call().has_value()) {
                const mall::RadioCall& rc = *radio.current_call();
                char hdr[96];
                const char* tag = (radio.state() == mall::RadioState::Ringing) ? "RINGING... [Y] ANSWER" : "LIVE";
                std::snprintf(hdr, sizeof(hdr), "%s [%s] %s - %s",
                              rc.caller.c_str(), tag, rc.code.c_str(), rc.location.c_str());
                draw_text(renderer, hud_x + 16, rbox_y + 8, 2, hdr, rborder);
                draw_text(renderer, hud_x + 16, rbox_y + 32, 2, rc.message.c_str(), SDL_Color{248, 250, 252, 255});
            }
        }

        // Optional Case, Scoop & Radio Watch Overlay ([Y] / [E])
        if (show_watch) {
            SDL_Rect panel{110, 76, 1060, 524};
            SDL_SetRenderDrawColor(renderer, 15, 23, 42, 244);
            SDL_RenderFillRect(renderer, &panel);
            SDL_SetRenderDrawColor(renderer, 250, 204, 21, 255);
            SDL_RenderDrawRect(renderer, &panel);

            draw_text(renderer, 134, 92, 3, "72H TRANSCEIVER WATCH", SDL_Color{250, 204, 21, 255});
            char esc_hdr[64];
            std::snprintf(esc_hdr, sizeof(esc_hdr), "SAVED:%zu/6  ESCORTING:%zu  ESCORT PP:%d",
                          escorts.rescued_count(), escorts.active_escort_count(), escorts.total_escort_pp());
            draw_text(renderer, 640, 96, 2, esc_hdr, SDL_Color{74, 222, 128, 255});

            draw_text(renderer, 134, 134, 2, "MAIN CASE FILES", SDL_Color{250, 204, 21, 255});
            int row_y = 160;
            for (const mall::CaseFile& c : cases.cases()) {
                const bool is_sel = (!track_scoop_objective && c.id == cases.selected_case_id());
                if (is_sel) {
                    SDL_Rect sel_bar{126, row_y - 4, 510, 24};
                    SDL_SetRenderDrawColor(renderer, 51, 65, 85, 255);
                    SDL_RenderFillRect(renderer, &sel_bar);
                }
                char row_buf[96];
                std::snprintf(row_buf, sizeof(row_buf), "%s %-15s %2.0f-%2.0fH",
                              c.code.c_str(), c.title.c_str(), c.start_hour, c.end_hour);
                draw_text(renderer, 134, row_y, 2, row_buf, SDL_Color{241, 245, 249, 255});
                draw_text(renderer, 550, row_y, 2, status_label(c.status), status_color(c.status));
                row_y += 28;
            }

            draw_text(renderer, 660, 134, 2, "OTIS RESCUE SCOOPS", SDL_Color{45, 212, 191, 255});
            int srow_y = 160;
            for (const mall::RescueScoop& sc : scoops.scoops()) {
                const bool is_sel = (track_scoop_objective && sc.id == scoops.selected_scoop_id());
                if (is_sel) {
                    SDL_Rect sel_bar{652, srow_y - 4, 500, 24};
                    SDL_SetRenderDrawColor(renderer, 30, 58, 74, 255);
                    SDL_RenderFillRect(renderer, &sel_bar);
                }
                char sbuf[96];
                std::snprintf(sbuf, sizeof(sbuf), "%s %-8s %5dPP",
                              sc.code.c_str(), sc.survivor_name.c_str(), sc.escort_pp);
                draw_text(renderer, 660, srow_y, 2, sbuf, SDL_Color{226, 232, 240, 255});
                draw_text(renderer, 1060, srow_y, 2, status_label(sc.status), status_color(sc.status));
                srow_y += 28;
            }

            draw_text(renderer, 134, 356, 2, "RECENT OTIS RADIO LOG", SDL_Color{250, 204, 21, 255});
            int log_y = 384;
            const auto& hist = radio.history();
            const std::size_t start_idx = (hist.size() > 6) ? (hist.size() - 6) : 0;
            for (std::size_t i = start_idx; i < hist.size(); ++i) {
                draw_text(renderer, 134, log_y, 2, hist[i].message.c_str(), SDL_Color{203, 213, 225, 255});
                log_y += 26;
            }
        }

        // Xbox Certification Controller Disconnect Prompt Overlay
        if (cert_controller.disconnect_prompt_active) {
            SDL_Rect modal{320, 260, 640, 176};
            SDL_SetRenderDrawColor(renderer, 15, 23, 42, 248);
            SDL_RenderFillRect(renderer, &modal);
            SDL_SetRenderDrawColor(renderer, 248, 113, 113, 255);
            SDL_RenderDrawRect(renderer, &modal);
            draw_text(renderer, 360, 286, 3, "CONTROLLER DISCONNECTED", SDL_Color{248, 113, 113, 255});
            draw_text(renderer, 360, 332, 2, "PLEASE RECONNECT YOUR XBOX CONTROLLER", SDL_Color{248, 250, 252, 255});
            draw_text(renderer, 360, 370, 2, "[SPACE / ENTER] CONTINUE WITH KEYBOARD", SDL_Color{148, 163, 184, 255});
        }

        // Bottom Gamepad-First Controls Bar (10-foot TV safe-zone aligned)
        const int bot_y = tv_safe.bottom - 26;
        SDL_Rect bot_hud{hud_x, bot_y, hud_w, 26};
        SDL_SetRenderDrawColor(renderer, 15, 23, 42, 230);
        SDL_RenderFillRect(renderer, &bot_hud);
        draw_text(renderer, hud_x + 12, bot_y + 6, 2,
                  "[A/X/RT] ATK [B] ACT/RIDE [LT] DRINK [RB] WPN [BACK] FOOD [LB] CASE [Y] WATCH",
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
