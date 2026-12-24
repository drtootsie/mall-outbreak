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

#include "achievements.hpp"
#include "audio_sfx.hpp"
#include "blenders.hpp"
#include "game_feel.hpp"
#include "horde_sim.hpp"
#include "mall_clock.hpp"
#include "mall_map.hpp"
#include "menus.hpp"
#include "photography.hpp"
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

void draw_text(SDL_Renderer* renderer, int x, int y, int scale, const char* text, SDL_Color color) {
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    mall::draw_pixel_text(x, y, scale, text, [renderer](int rx, int ry, int rw, int rh) {
        SDL_Rect r{rx, ry, rw, rh};
        SDL_RenderFillRect(renderer, &r);
    });
}

void draw_settings_panel(SDL_Renderer* renderer,
                         const mall::MenuSystem& menu,
                         const mall::AudioSettings& audio,
                         const mall::ControllerSettings& pad,
                         const mall::HudSafeZone& safe_zone) {
    const mall::SafeRect safe = safe_zone.rect();
    SDL_SetRenderDrawColor(renderer, 56, 189, 248, 160);
    SDL_Rect safe_outline{safe.x, safe.y, safe.w, safe.h};
    SDL_RenderDrawRect(renderer, &safe_outline);

    SDL_Rect panel{300, 140, 680, 440};
    SDL_SetRenderDrawColor(renderer, 15, 23, 42, 246);
    SDL_RenderFillRect(renderer, &panel);
    SDL_SetRenderDrawColor(renderer, 56, 189, 248, 255);
    SDL_RenderDrawRect(renderer, &panel);

    draw_text(renderer, 340, 164, 3, "SETTINGS", SDL_Color{250, 204, 21, 255});
    draw_text(renderer, 540, 170, 2, "[L/R] ADJUST  [A] TOGGLE  [B] BACK", SDL_Color{148, 163, 184, 255});

    for (int i = 0; i < mall::MenuSystem::kSettingsCount; ++i) {
        const int row_y = 224 + i * 40;
        const bool sel = (menu.settings_cursor() == i);
        if (sel) {
            SDL_Rect bar{324, row_y - 6, 632, 30};
            SDL_SetRenderDrawColor(renderer, 51, 65, 85, 255);
            SDL_RenderFillRect(renderer, &bar);
        }
        const std::string line = mall::MenuSystem::format_settings_row(i, audio, pad, safe_zone);
        draw_text(renderer, 340, row_y, 2, line.c_str(),
                  sel ? SDL_Color{250, 204, 21, 255} : SDL_Color{226, 232, 240, 255});
    }
}

void draw_title_screen(SDL_Renderer* renderer,
                       const mall::MenuSystem& menu,
                       const mall::AudioSettings& audio,
                       const mall::ControllerSettings& pad,
                       const mall::HudSafeZone& safe_zone,
                       float pulse_time) {
    SDL_SetRenderDrawColor(renderer, 12, 16, 28, 255);
    SDL_RenderClear(renderer);

    const mall::SafeRect safe = safe_zone.rect();
    SDL_Rect bg_card{safe.x + 20, safe.y + 20, safe.w - 40, safe.h - 40};
    SDL_SetRenderDrawColor(renderer, 20, 27, 45, 255);
    SDL_RenderFillRect(renderer, &bg_card);
    SDL_SetRenderDrawColor(renderer, 239, 68, 68, 200);
    SDL_RenderDrawRect(renderer, &bg_card);

    draw_text(renderer, 330, 120, 6, "MALL OUTBREAK", SDL_Color{248, 113, 113, 255});
    draw_text(renderer, 420, 190, 3, "72-HOUR HORDE SURVIVAL", SDL_Color{250, 204, 21, 255});

    if (menu.subpage() == mall::MenuSubPage::Settings) {
        draw_settings_panel(renderer, menu, audio, pad, safe_zone);
        return;
    }

    for (int i = 0; i < mall::MenuSystem::kTitleCount; ++i) {
        const int y = 300 + i * 56;
        const bool sel = (menu.title_cursor() == i);
        SDL_Rect btn{390, y - 10, 500, 40};
        if (sel) {
            const Uint8 pulse = static_cast<Uint8>(180 + 50 * std::sin(pulse_time * 6.0f));
            SDL_SetRenderDrawColor(renderer, 51, 65, 85, 255);
            SDL_RenderFillRect(renderer, &btn);
            SDL_SetRenderDrawColor(renderer, 250, 204, 21, pulse);
            SDL_RenderDrawRect(renderer, &btn);
        } else {
            SDL_SetRenderDrawColor(renderer, 30, 41, 59, 255);
            SDL_RenderFillRect(renderer, &btn);
        }
        draw_text(renderer, 415, y, 2, mall::MenuSystem::title_label(i),
                  sel ? SDL_Color{250, 204, 21, 255} : SDL_Color{226, 232, 240, 255});
    }

    draw_text(renderer, safe.x + 40, safe.bottom() - 42, 2,
              "GAMEPAD: [DPAD/STICK] NAVIGATE  [A] CONFIRM  [HOLD RB] RADIAL WHEEL  [START] PAUSE",
              SDL_Color{148, 163, 184, 255});
}

void draw_pause_menu(SDL_Renderer* renderer,
                     const mall::MenuSystem& menu,
                     const mall::AudioSettings& audio,
                     const mall::ControllerSettings& pad,
                     const mall::HudSafeZone& safe_zone) {
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, 8, 12, 22, 190);
    SDL_Rect dim{0, 0, 1280, 720};
    SDL_RenderFillRect(renderer, &dim);

    if (menu.subpage() == mall::MenuSubPage::Settings) {
        draw_settings_panel(renderer, menu, audio, pad, safe_zone);
        return;
    }

    SDL_Rect panel{390, 160, 500, 380};
    SDL_SetRenderDrawColor(renderer, 15, 23, 42, 246);
    SDL_RenderFillRect(renderer, &panel);
    SDL_SetRenderDrawColor(renderer, 250, 204, 21, 255);
    SDL_RenderDrawRect(renderer, &panel);

    draw_text(renderer, 540, 186, 3, "PAUSED", SDL_Color{250, 204, 21, 255});
    for (int i = 0; i < mall::MenuSystem::kPauseCount; ++i) {
        const int y = 250 + i * 48;
        const bool sel = (menu.pause_cursor() == i);
        if (sel) {
            SDL_Rect bar{420, y - 8, 440, 34};
            SDL_SetRenderDrawColor(renderer, 51, 65, 85, 255);
            SDL_RenderFillRect(renderer, &bar);
        }
        draw_text(renderer, 440, y, 2, mall::MenuSystem::pause_label(i),
                  sel ? SDL_Color{250, 204, 21, 255} : SDL_Color{226, 232, 240, 255});
    }
}

void draw_radial_menu(SDL_Renderer* renderer, const mall::RadialMenu& radial) {
    if (!radial.is_open()) {
        return;
    }
    constexpr int cx = 640;
    constexpr int cy = 360;
    constexpr float kRadius = 175.0f;
    constexpr float kTwoPi = 6.28318530718f;

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, 15, 23, 42, 210);
    SDL_Rect hub{cx - 105, cy - 42, 210, 84};
    SDL_RenderFillRect(renderer, &hub);
    SDL_SetRenderDrawColor(renderer, 250, 204, 21, 255);
    SDL_RenderDrawRect(renderer, &hub);

    const auto& active = radial.active_sector();
    draw_text(renderer, cx - 90, cy - 26, 2, active.label.c_str(), active.color);
    draw_text(renderer, cx - 90, cy + 4, 2, active.detail.c_str(), SDL_Color{226, 232, 240, 255});

    for (std::size_t i = 0; i < mall::RadialMenu::kSectorCount; ++i) {
        const float angle = static_cast<float>(i) * (kTwoPi / static_cast<float>(mall::RadialMenu::kSectorCount));
        const int nx = cx + static_cast<int>(std::round(std::sin(angle) * kRadius));
        const int ny = cy - static_cast<int>(std::round(std::cos(angle) * kRadius));
        const auto& slot = radial.sector(i);
        const bool sel = (i == radial.selected_sector());

        SDL_Rect node{nx - 76, ny - 24, 152, 48};
        SDL_SetRenderDrawColor(renderer, sel ? 51 : 15, sel ? 65 : 23, sel ? 85 : 42, 238);
        SDL_RenderFillRect(renderer, &node);
        SDL_SetRenderDrawColor(renderer,
                               sel ? 250 : slot.color.r,
                               sel ? 204 : slot.color.g,
                               sel ? 21 : slot.color.b,
                               255);
        SDL_RenderDrawRect(renderer, &node);
        draw_text(renderer, nx - 66, ny - 14, 1, slot.label.c_str(),
                  slot.occupied ? slot.color : SDL_Color{100, 116, 139, 255});
        draw_text(renderer, nx - 66, ny + 4, 1, slot.detail.c_str(), SDL_Color{203, 213, 225, 255});
    }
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

    mall::AudioEngine audio;
    audio.init();
    mall::ControllerSettings pad_settings;
    mall::RumbleManager rumble;
    mall::ScreenShake shake;
    mall::HudSafeZone safe_zone;
    mall::MenuSystem menu;
    mall::RadialMenu radial;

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
    mall::ScoopManager scoops;
    mall::EscortManager escorts;
    mall::OtisRadio radio;

    mall::PhotographySystem camera;

    std::string pref_dir;
    if (char* raw_pref = SDL_GetPrefPath("drtootsie", "mall_outbreak")) {
        pref_dir = raw_pref;
        SDL_free(raw_pref);
    }
    mall::AchievementStore achievements(pref_dir);
    achievements.load();
    bool show_watch = false;
    bool track_scoop_objective = false;
    std::string status_toast;
    float status_toast_timer = 0.0f;

    auto reset_run = [&]() {
        mall_map = mall::MallMap{};
        inventory = mall::WeaponInventory{};
        food_inv = mall::FoodInventory{};
        sim = mall::HordeSim(play_bounds);
        sim.spawn_ring(mall_map.current_wing().target_horde_size, 180.0f, 34.0f, 100.0f);
        clock = mall::MallClock{};
        cases = mall::CaseManager{};
        cases.load_default_72h_cases();
        cases.update(clock.elapsed_hours());
        scoops = mall::ScoopManager{};
        scoops.load_default_72h_scoops();
        scoops.update(clock.elapsed_hours());
        escorts = mall::EscortManager{};
        escorts.sync_with_scoops(scoops);
        radio = mall::OtisRadio{};
        radio.sync_with_world(clock.elapsed_hours(), cases, scoops);
        show_watch = false;
        track_scoop_objective = false;
        radial.close();
        status_toast.clear();
        status_toast_timer = 0.0f;
    };
    reset_run();

    bool running = true;
    bool prev_melee_held = false;
    bool prev_watch_held = false;
    bool prev_cycle_held = false;
    bool prev_weapon_cycle_held = false;
    bool prev_food_cycle_held = false;
    bool prev_consume_held = false;
    bool prev_resolve_held = false;
    bool prev_photo_held = false;
    bool prev_pause_held = false;
    bool prev_esc_held = false;
    bool prev_nav_up = false;
    bool prev_nav_down = false;
    bool prev_nav_left = false;
    bool prev_nav_right = false;
    bool prev_nav_confirm = false;
    bool prev_nav_back = false;
    float weapon_hold_timer = 0.0f;
    float groan_timer = 2.5f;
    bool prev_was_night = clock.is_night();
    mall::RadioState prev_radio_state = radio.state();
    float pulse_time = 0.0f;
    if (has_resumed_state) {
        status_toast = "RESUMED SAVED SESSION";
        status_toast_timer = 2.5f;
    }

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
        rumble.step(dt);
        shake.step(dt);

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
        float stick_lx = 0.0f;
        float stick_ly = 0.0f;
        float stick_rx = 0.0f;
        float stick_ry = 0.0f;

        bool dpad_up = false, dpad_down = false, dpad_left = false, dpad_right = false;
        bool pad_a = false, pad_b = false, pad_x = false, pad_y = false;
        bool pad_lb = false, pad_rb = false, pad_back = false, pad_start = false;
        bool pad_lt = false, pad_rt = false;

        if (controller) {
            mall::apply_radial_deadzone(
                SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_LEFTX),
                SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_LEFTY),
                pad_settings.left_deadzone, stick_lx, stick_ly);
            mall::apply_radial_deadzone(
                SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_RIGHTX),
                SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_RIGHTY),
                pad_settings.right_deadzone, stick_rx, stick_ry);

            dpad_left  = SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_DPAD_LEFT) != 0;
            dpad_right = SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_DPAD_RIGHT) != 0;
            dpad_up    = SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_DPAD_UP) != 0;
            dpad_down  = SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_DPAD_DOWN) != 0;

            pad_a     = SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_A) != 0;
            pad_b     = SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_B) != 0;
            pad_x     = SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_X) != 0;
            pad_y     = SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_Y) != 0;
            pad_lb    = SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_LEFTSHOULDER) != 0;
            pad_rb    = SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) != 0;
            pad_back  = SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_BACK) != 0;
            pad_start = SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_START) != 0;
            pad_lt    = SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 12000;
            pad_rt    = SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 12000;
        }

        const bool esc_held = keys[SDL_SCANCODE_ESCAPE] != 0;
        const bool esc_pressed = esc_held && !prev_esc_held;
        prev_esc_held = esc_held;

        const bool nav_up_held = keys[SDL_SCANCODE_UP] || keys[SDL_SCANCODE_W] || dpad_up || (stick_ly < -0.55f);
        const bool nav_down_held = keys[SDL_SCANCODE_DOWN] || keys[SDL_SCANCODE_S] || dpad_down || (stick_ly > 0.55f);
        const bool nav_left_held = keys[SDL_SCANCODE_LEFT] || keys[SDL_SCANCODE_A] || dpad_left || (stick_lx < -0.55f);
        const bool nav_right_held = keys[SDL_SCANCODE_RIGHT] || keys[SDL_SCANCODE_D] || dpad_right || (stick_lx > 0.55f);
        const bool nav_confirm_held = keys[SDL_SCANCODE_RETURN] || keys[SDL_SCANCODE_SPACE] || pad_a;
        const bool nav_back_held = esc_held || pad_b || pad_start;

        mall::MenuInput minput{};
        minput.up = nav_up_held && !prev_nav_up;
        minput.down = nav_down_held && !prev_nav_down;
        minput.left = nav_left_held && !prev_nav_left;
        minput.right = nav_right_held && !prev_nav_right;
        minput.confirm = nav_confirm_held && !prev_nav_confirm;
        minput.back = nav_back_held && !prev_nav_back;

        prev_nav_up = nav_up_held;
        prev_nav_down = nav_down_held;
        prev_nav_left = nav_left_held;
        prev_nav_right = nav_right_held;
        prev_nav_confirm = nav_confirm_held;
        prev_nav_back = nav_back_held;

        if (menu.screen() == mall::GameScreen::Title) {
            if (esc_pressed && menu.subpage() == mall::MenuSubPage::Main) {
                running = false;
            } else {
                mall::MenuFeedback fb{};
                const mall::TitleAction act = menu.step_title(
                    minput, audio.settings(), pad_settings, safe_zone, fb);
                if (fb.moved) {
                    audio.play(mall::SfxId::MenuMove, 0.7f);
                    rumble.trigger(controller, pad_settings, mall::RumblePreset::MenuTick);
                }
                if (fb.selected) {
                    audio.play(mall::SfxId::MenuSelect, 0.85f);
                }
                if (fb.rumble_test) {
                    rumble.trigger(controller, pad_settings, mall::RumblePreset::HeavyCraft);
                }
                if (act == mall::TitleAction::StartGame) {
                    reset_run();
                } else if (act == mall::TitleAction::Quit) {
                    running = false;
                }
            }
            draw_title_screen(renderer, menu, audio.settings(), pad_settings, safe_zone, pulse_time);
            SDL_RenderPresent(renderer);
            continue;
        }

        mall::InputState input{};
        if (keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT]) input.move_x -= 1.0f;
        if (keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT]) input.move_x += 1.0f;
        if (keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP]) input.move_y -= 1.0f;
        if (keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN]) input.move_y += 1.0f;

        bool melee_held = keys[SDL_SCANCODE_SPACE] || keys[SDL_SCANCODE_J] || pad_a || pad_rt;
        bool watch_held = keys[SDL_SCANCODE_E] || keys[SDL_SCANCODE_TAB] || pad_y;
        bool cycle_held = keys[SDL_SCANCODE_Q] || pad_lb;
        bool weapon_cycle_held = keys[SDL_SCANCODE_R] || pad_rb;
        bool food_cycle_held = keys[SDL_SCANCODE_C] || pad_back;
        bool consume_held = keys[SDL_SCANCODE_H] || pad_lt;
        bool resolve_held = keys[SDL_SCANCODE_F] || pad_b;
        bool photo_held = keys[SDL_SCANCODE_V] || pad_x;
        bool pause_held = keys[SDL_SCANCODE_P] || pad_start || esc_held;

        if (controller) {
            if (stick_lx != 0.0f) input.move_x = stick_lx;
            if (stick_ly != 0.0f) input.move_y = stick_ly;
            if (dpad_left) input.move_x = -1.0f;
            if (dpad_right) input.move_x = 1.0f;
            if (dpad_up) input.move_y = -1.0f;
            if (dpad_down) input.move_y = 1.0f;
            input.aim_x = stick_rx;
            input.aim_y = stick_ry;
        }

        input.melee_pressed = melee_held && !prev_melee_held;
        const bool watch_pressed = watch_held && !prev_watch_held;
        const bool cycle_pressed = cycle_held && !prev_cycle_held;
        const bool weapon_cycle_released = !weapon_cycle_held && prev_weapon_cycle_held;
        const bool food_cycle_pressed = food_cycle_held && !prev_food_cycle_held;
        const bool consume_pressed = consume_held && !prev_consume_held;
        const bool resolve_pressed = resolve_held && !prev_resolve_held;
        const bool photo_pressed = photo_held && !prev_photo_held;
        const bool pause_pressed = pause_held && !prev_pause_held;

        prev_melee_held = melee_held;
        prev_watch_held = watch_held;
        prev_cycle_held = cycle_held;
        prev_weapon_cycle_held = weapon_cycle_held;
        prev_food_cycle_held = food_cycle_held;
        prev_consume_held = consume_held;
        prev_resolve_held = resolve_held;
        prev_photo_held = photo_held;
        prev_pause_held = pause_held;

        if (menu.screen() == mall::GameScreen::Paused) {
            mall::MenuFeedback fb{};
            const mall::PauseAction act = menu.step_pause(
                minput, audio.settings(), pad_settings, safe_zone, fb);
            if (fb.moved) {
                audio.play(mall::SfxId::MenuMove, 0.7f);
                rumble.trigger(controller, pad_settings, mall::RumblePreset::MenuTick);
            }
            if (fb.selected) {
                audio.play(mall::SfxId::MenuSelect, 0.85f);
            }
            if (fb.rumble_test) {
                rumble.trigger(controller, pad_settings, mall::RumblePreset::HeavyCraft);
            }
            if (act == mall::PauseAction::RestartRun) {
                reset_run();
            } else if (act == mall::PauseAction::Quit) {
                running = false;
            }
        } else {
            if (status_toast_timer > 0.0f) {
                status_toast_timer = std::max(0.0f, status_toast_timer - dt);
            }
            if (pause_pressed) {
                radial.close();
                weapon_hold_timer = 0.0f;
                menu.open_pause();
                audio.play(mall::SfxId::MenuSelect, 0.75f);
            }

            // Hold RB / R (>= 0.18s) for Inventory Radial Wheel; quick tap cycles weapon.
            if (weapon_cycle_held) {
                weapon_hold_timer += dt;
                if (weapon_hold_timer >= 0.18f && !radial.is_open()) {
                    radial.open(inventory, food_inv);
                    audio.play(mall::SfxId::MenuMove, 0.65f);
                }
                if (radial.is_open()) {
                    radial.refresh(inventory, food_inv);
                    const float aim_sx = (std::fabs(stick_rx) > 0.1f || std::fabs(stick_ry) > 0.1f)
                                             ? stick_rx
                                             : input.move_x;
                    const float aim_sy = (std::fabs(stick_rx) > 0.1f || std::fabs(stick_ry) > 0.1f)
                                             ? stick_ry
                                             : input.move_y;
                    if (radial.update_stick(aim_sx, aim_sy)) {
                        audio.play(mall::SfxId::MenuMove, 0.6f);
                        rumble.trigger(controller, pad_settings, mall::RumblePreset::MenuTick);
                    }
                    input.move_x = 0.0f;
                    input.move_y = 0.0f;
                    input.melee_pressed = false;
                }
            } else if (weapon_cycle_released) {
                if (radial.is_open()) {
                    const auto& sel = radial.active_sector();
                    if (sel.occupied) {
                        if (sel.is_food) {
                            food_inv.select_slot(sel.source_index);
                            if (const auto item = food_inv.consume_active()) {
                                if (item->is_juice) {
                                    sim.drink_juice(item->juice);
                                    status_toast = std::string("DRANK ") + mall::get_juice_def(item->juice).name + "!";
                                } else {
                                    sim.consume_food(item->food);
                                    status_toast = std::string("ATE ") + mall::get_food_def(item->food).name + "!";
                                }
                                status_toast_timer = 2.2f;
                                audio.play(mall::SfxId::Pickup, 0.85f);
                            }
                        } else {
                            inventory.select_slot(sel.source_index);
                            status_toast = std::string("EQUIPPED ") + inventory.equipped_def().name;
                            status_toast_timer = 1.6f;
                            audio.play(mall::SfxId::MenuSelect, 0.8f);
                        }
                    }
                    radial.close();
                } else {
                    inventory.cycle(1);
                    audio.play(mall::SfxId::MenuMove, 0.65f);
                }
                weapon_hold_timer = 0.0f;
            }
        }
        achievements.step_toast(dt);
        if (watch_pressed && menu.screen() == mall::GameScreen::Playing) {
            if (radio.state() == mall::RadioState::Ringing ||
                radio.state() == mall::RadioState::Transmitting) {
                radio.answer_or_acknowledge();
                audio.play(mall::SfxId::MenuSelect, 0.75f);
            }
            show_watch = !show_watch;
        }
        if (cycle_pressed && menu.screen() == mall::GameScreen::Playing) {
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
            audio.play(mall::SfxId::MenuMove, 0.6f);
        }
        if (food_cycle_pressed && menu.screen() == mall::GameScreen::Playing) {
            food_inv.cycle(1);
            audio.play(mall::SfxId::MenuMove, 0.6f);
        }
        if (consume_pressed && menu.screen() == mall::GameScreen::Playing && !clock.is_paused()) {
            if (const auto item = food_inv.consume_active()) {
                if (item->is_juice) {
                    sim.drink_juice(item->juice);
                    status_toast = std::string("DRANK ") + mall::get_juice_def(item->juice).name + "!";
                } else {
                    sim.consume_food(item->food);
                    status_toast = std::string("ATE ") + mall::get_food_def(item->food).name + "!";
                }
                status_toast_timer = 2.2f;
                audio.play(mall::SfxId::Pickup, 0.85f);
            }
        }

        const float sim_dt = (menu.screen() == mall::GameScreen::Playing && !clock.is_paused())
                                 ? (radial.is_open() ? dt * 0.20f : dt)
                                 : 0.0f;

        if (sim_dt > 0.0f) {
            clock.step(sim_dt);
            cases.update(clock.elapsed_hours());
            scoops.update(clock.elapsed_hours());
            escorts.sync_with_scoops(scoops);
            radio.sync_with_world(clock.elapsed_hours(), cases, scoops);
            radio.step(sim_dt);
            camera.step(sim_dt);
            mall_map.update_cooldown(sim_dt);
            sim.set_night_mode(clock.is_night());
            sim.set_carrying_survivor(escorts.is_carrying());

            if (clock.is_night() && !prev_was_night) {
                audio.play(mall::SfxId::Alarm, 0.9f);
                rumble.trigger(controller, pad_settings, mall::RumblePreset::AlarmPulse);
            }
            prev_was_night = clock.is_night();

            if (radio.state() == mall::RadioState::Ringing &&
                prev_radio_state != mall::RadioState::Ringing) {
                audio.play(mall::SfxId::Alarm, 0.7f);
                rumble.trigger(controller, pad_settings, mall::RumblePreset::AlarmPulse);
            }
            prev_radio_state = radio.state();

            groan_timer -= sim_dt;
            if (groan_timer <= 0.0f) {
                groan_timer = clock.is_night() ? 2.4f : 4.2f;
                if (sim.zombies().size() > 0) {
                    audio.play(mall::SfxId::ZombieGroan, 0.45f);
                }
            }

            if (input.melee_pressed) {
                audio.play(mall::SfxId::Swing, 0.75f);
            }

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
            sim.step(sim_dt, input);
            const int gained_kills = static_cast<int>(sim.kills() - prev_kills);
            if (gained_kills > 0) {
                achievements.record_kills(static_cast<std::size_t>(gained_kills));
                audio.play(mall::SfxId::ZombieKill, 0.85f);
                rumble.trigger(controller, pad_settings, mall::RumblePreset::ZombieKill);
                shake.add_trauma(0.18f);
            } else if (sim.last_melee_hits() > 0) {
                audio.play(mall::SfxId::Hit, 0.8f);
                rumble.trigger(controller, pad_settings, mall::RumblePreset::MeleeHit);
                shake.add_trauma(0.10f);
            }
            if (!sim.is_mounted() && gained_kills > 0 && inventory.record_equipped_kills(gained_kills)) {
                status_toast = std::string(eq_def.name) + " MAXED! READY TO EVOLVE!";
                status_toast_timer = 2.5f;
                audio.play(mall::SfxId::Craft, 0.9f);
            }
            if (sim.survivor().hp < prev_player_hp) {
                audio.play(mall::SfxId::Hurt, 0.9f);
                rumble.trigger(controller, pad_settings, mall::RumblePreset::PlayerHurt);
                shake.add_trauma(0.45f);
                if (radio.interrupt_call()) {
                    status_toast = "OTIS CUT OFF! CALLING BACK...";
                    status_toast_timer = 2.0f;
                }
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

            const std::size_t prev_rescued = escorts.rescued_count();
            const mall::EscortStepEvents escort_events = escorts.step(dt, mall_map, sim, &scoops);
            if (escorts.rescued_count() > prev_rescued) {
                achievements.record_rescues(
                    escorts.rescued_count() - prev_rescued, escorts.rescued_count());
            }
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

            if (photo_pressed) {
                const mall::PhotoShotResult shot = camera.snap(sim, mall_map.current_wing(), escorts);
                if (shot.snapped) {
                    if (shot.total_pp > 0) {
                        cases.add_bonus_pp(shot.total_pp);
                    }
                    status_toast = shot.summary;
                    status_toast_timer = 2.4f;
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

        if (resolve_pressed && menu.screen() == mall::GameScreen::Playing && !radial.is_open()) {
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
                    audio.play(mall::SfxId::Craft, 1.0f);
                    rumble.trigger(controller, pad_settings, mall::RumblePreset::HeavyCraft);
                    shake.add_trauma(0.32f);
                }
            } else if (craft_pair.has_value()) {
                if (const auto crafted = inventory.craft_at_workbench()) {
                    status_toast = std::string("CRAFTED ") + mall::get_weapon_def(*crafted).name + "!";
                    status_toast_timer = 2.5f;
                    audio.play(mall::SfxId::Craft, 0.9f);
                    rumble.trigger(controller, pad_settings, mall::RumblePreset::HeavyCraft);
                    shake.add_trauma(0.25f);
                }
            } else if (blend_pair.has_value()) {
                if (const auto juice = food_inv.blend_at_blender()) {
                    status_toast = std::string("BLENDED ") + mall::get_juice_def(*juice).name + "!";
                    status_toast_timer = 2.5f;
                    audio.play(mall::SfxId::Craft, 0.85f);
                    rumble.trigger(controller, pad_settings, mall::RumblePreset::HeavyCraft);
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

        // PP Sticker Photography Targets in Current Wing
        for (const mall::PPStickerTarget& st : camera.stickers()) {
            if (st.wing != wing.id) {
                continue;
            }
            const int sx = static_cast<int>(st.x);
            const int sy = static_cast<int>(st.y);
            SDL_Rect sbox{sx - 10, sy - 10, 20, 20};
            if (st.collected) {
                SDL_SetRenderDrawColor(renderer, 71, 85, 105, 255);
                SDL_RenderDrawRect(renderer, &sbox);
            } else {
                const int pulse = 13 + static_cast<int>(std::sin(pulse_time * 6.0f) * 3.0f);
                SDL_Rect outer{sx - pulse, sy - pulse, pulse * 2, pulse * 2};
                SDL_SetRenderDrawColor(renderer, 217, 70, 239, 255);
                SDL_RenderDrawRect(renderer, &outer);
                SDL_SetRenderDrawColor(renderer, 250, 204, 21, 255);
                SDL_RenderFillRect(renderer, &sbox);
                draw_text(renderer, sx - 10, sy - 5, 1, "PP", SDL_Color{15, 23, 42, 255});
                draw_text(renderer, sx - 36, sy + pulse + 4, 1, st.label, SDL_Color{232, 121, 249, 255});
            }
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

        // Camera viewfinder cone & shutter flash
        if (camera.flash_timer() > 0.0f) {
            const float base_ang = std::atan2(s.facing_y, s.facing_x);
            const float half_fov = std::acos(camera.config().cos_half_angle);
            const float r = camera.config().range;
            SDL_SetRenderDrawColor(renderer, 250, 204, 21, 255);
            SDL_RenderDrawLine(renderer, static_cast<int>(s.x), static_cast<int>(s.y),
                               static_cast<int>(s.x + std::cos(base_ang - half_fov) * r),
                               static_cast<int>(s.y + std::sin(base_ang - half_fov) * r));
            SDL_RenderDrawLine(renderer, static_cast<int>(s.x), static_cast<int>(s.y),
                               static_cast<int>(s.x + std::cos(base_ang + half_fov) * r),
                               static_cast<int>(s.y + std::sin(base_ang + half_fov) * r));
            const Uint8 alpha = static_cast<Uint8>(std::clamp(camera.flash_timer() / camera.config().flash_duration, 0.0f, 1.0f) * 110.0f);
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(renderer, 255, 255, 255, alpha);
            SDL_Rect flash_rect{40, 62, 1200, 618};
            SDL_RenderFillRect(renderer, &flash_rect);
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
        }

        // Safe-Zone-Scaled Top HUD Strip
        const mall::SafeRect safe = safe_zone.rect();
        SDL_Rect top_hud{safe.x, safe.y, safe.w, 48};
        SDL_SetRenderDrawColor(renderer, 15, 23, 42, 230);
        SDL_RenderFillRect(renderer, &top_hud);

        const std::string clock_str = clock.format_clock();
        const std::string rem_str = clock.format_remaining();
        draw_text(renderer, safe.x + 14, safe.y + 6, 2, clock_str.c_str(), SDL_Color{248, 250, 252, 255});
        draw_text(renderer, safe.x + 14, safe.y + 26, 2, rem_str.c_str(),
                  is_night ? SDL_Color{248, 113, 113, 255} : SDL_Color{148, 163, 184, 255});

        if (clock.is_paused()) {
            draw_text(renderer, safe.x + 230, safe.y + 16, 2, "PAUSED", SDL_Color{250, 204, 21, 255});
        } else if (is_night) {
            draw_text(renderer, safe.x + 230, safe.y + 16, 2, "NIGHT RAGE!", SDL_Color{239, 68, 68, 255});
        } else {
            draw_text(renderer, safe.x + 230, safe.y + 16, 2, "DAYLIGHT", SDL_Color{74, 222, 128, 255});
        }

        // Survivor HP Bar, Wing, & PP/Kills
        char stats_buf[96];
        std::snprintf(stats_buf, sizeof(stats_buf), "WING:%s  HP:%d  PP:%d  KILLS:%zu",
                      wing.short_label,
                      static_cast<int>(std::ceil(s.hp)),
                      cases.total_pp(),
                      sim.kills());
        draw_text(renderer, safe.x + 380, safe.y + 6, 2, stats_buf, SDL_Color{226, 232, 240, 255});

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
        draw_text(renderer, safe.x + 380, safe.y + 26, 2, wpn_buf, wpn_col);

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
            draw_text(renderer, safe.x + 8, safe.y + 56, 2, belt_buf, SDL_Color{103, 232, 249, 255});
        }

        // Active Objective Summary on Top Right (Case, Rescue Scoop, or Safe House Escort)
        const int obj_x = safe.right() - 410;
        const bool showing_scoop = track_scoop_objective && active_scoop != nullptr;
        if (showing_scoop) {
            char scoop_buf[96];
            const float win_left = std::max(0.0f, active_scoop->end_hour - clock.elapsed_hours());
            std::snprintf(scoop_buf, sizeof(scoop_buf), "%s: %s [%.1fH]",
                          active_scoop->code.c_str(), active_scoop->survivor_name.c_str(), win_left);
            draw_text(renderer, obj_x, safe.y + 6, 2, scoop_buf, SDL_Color{45, 212, 191, 255});

            if (!interact_prompt.empty()) {
                draw_text(renderer, obj_x, safe.y + 26, 2, interact_prompt.c_str(), SDL_Color{74, 222, 128, 255});
            } else if (escorts.active_escort_count() > 0) {
                char esc_buf[64];
                std::snprintf(esc_buf, sizeof(esc_buf), "ESCORT[%zu] -> SECURITY ROOM",
                              escorts.active_escort_count());
                draw_text(renderer, obj_x, safe.y + 26, 2, esc_buf, SDL_Color{74, 222, 128, 255});
            } else {
                char loc_buf[64];
                std::snprintf(loc_buf, sizeof(loc_buf), "LOC: %s", active_scoop->location.c_str());
                draw_text(renderer, obj_x, safe.y + 26, 2, loc_buf, SDL_Color{148, 163, 184, 255});
            }
        } else if (active_case) {
            char case_buf[96];
            const float win_left = std::max(0.0f, active_case->end_hour - clock.elapsed_hours());
            std::snprintf(case_buf, sizeof(case_buf), "%s: %s [%.1fH]",
                          active_case->code.c_str(), active_case->title.c_str(), win_left);
            draw_text(renderer, obj_x, safe.y + 6, 2, case_buf, SDL_Color{250, 204, 21, 255});

            if (!interact_prompt.empty()) {
                draw_text(renderer, obj_x, safe.y + 26, 2, interact_prompt.c_str(), SDL_Color{74, 222, 128, 255});
            } else if (escorts.active_escort_count() > 0) {
                char esc_buf[64];
                std::snprintf(esc_buf, sizeof(esc_buf), "ESCORT[%zu] -> SECURITY ROOM",
                              escorts.active_escort_count());
                draw_text(renderer, obj_x, safe.y + 26, 2, esc_buf, SDL_Color{74, 222, 128, 255});
            } else {
                char loc_buf[64];
                std::snprintf(loc_buf, sizeof(loc_buf), "LOC: %s", active_case->location.c_str());
                draw_text(renderer, obj_x, safe.y + 26, 2, loc_buf, SDL_Color{148, 163, 184, 255});
            }
        } else {
            if (!interact_prompt.empty()) {
                draw_text(renderer, obj_x, safe.y + 16, 2, interact_prompt.c_str(), SDL_Color{74, 222, 128, 255});
            } else {
                char summary_buf[64];
                std::snprintf(summary_buf, sizeof(summary_buf), "CASES:%zu SAVED:%zu",
                              cases.count_by_status(mall::CaseStatus::Completed),
                              escorts.rescued_count());
                draw_text(renderer, obj_x, safe.y + 16, 2, summary_buf, SDL_Color{148, 163, 184, 255});
            }
        }

        if (status_toast_timer > 0.0f && !status_toast.empty()) {
            draw_text(renderer, safe.x + 420, safe.y + 62, 2, status_toast.c_str(), SDL_Color{250, 204, 21, 255});
        }

        // Top-right Achievement Toast Banner
        if (const auto toast = achievements.active_toast()) {
            const int tx = 860;
            const int ty = 68;
            const int tw = 380;
            const int th = 54;
            SDL_Rect tbox{tx, ty, tw, th};
            SDL_SetRenderDrawColor(renderer, 15, 23, 42, 240);
            SDL_RenderFillRect(renderer, &tbox);
            SDL_SetRenderDrawColor(renderer, 250, 204, 21, 255);
            SDL_RenderDrawRect(renderer, &tbox);

            SDL_Rect badge{tx + 10, ty + 11, 32, 32};
            SDL_SetRenderDrawColor(renderer, 250, 204, 21, 255);
            SDL_RenderFillRect(renderer, &badge);
            draw_text(renderer, tx + 19, ty + 20, 2, "!", SDL_Color{15, 23, 42, 255});

            draw_text(renderer, tx + 52, ty + 9, 2, "ACHIEVEMENT UNLOCKED!",
                      SDL_Color{250, 204, 21, 255});
            draw_text(renderer, tx + 52, ty + 30, 2, toast->title.c_str(),
                      SDL_Color{248, 250, 252, 255});
        }

        // Dynamic Otis Radio Transceiver Banner (TV safe-zone aligned)
        if (radio.state() != mall::RadioState::Idle) {
            SDL_Rect rbox{safe.x, safe.bottom() - 96, safe.w, 62};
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
                draw_text(renderer, rbox.x + 18, rbox.y + 8, 2, "OTIS TRANSCEIVER [SIGNAL LOST]", rborder);
                draw_text(renderer, rbox.x + 18, rbox.y + 32, 2, "HEY! DON'T CUT ME OFF! CALLING RIGHT BACK...",
                          SDL_Color{248, 250, 252, 255});
            } else if (radio.current_call().has_value()) {
                const mall::RadioCall& rc = *radio.current_call();
                char hdr[96];
                const char* tag = (radio.state() == mall::RadioState::Ringing) ? "RINGING... [Y] ANSWER" : "LIVE";
                std::snprintf(hdr, sizeof(hdr), "%s [%s] %s - %s",
                              rc.caller.c_str(), tag, rc.code.c_str(), rc.location.c_str());
                draw_text(renderer, rbox.x + 18, rbox.y + 8, 2, hdr, rborder);
                draw_text(renderer, rbox.x + 18, rbox.y + 32, 2, rc.message.c_str(), SDL_Color{248, 250, 252, 255});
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
            char esc_hdr[96];
            std::snprintf(esc_hdr, sizeof(esc_hdr), "SAVED:%zu/6  ESCORT:%zu  STICKERS:%zu/%zu  PHOTO:%dPP",
                          escorts.rescued_count(),
                          escorts.active_escort_count(),
                          camera.collected_sticker_count(),
                          camera.total_sticker_count(),
                          camera.total_photo_pp());
            draw_text(renderer, 580, 96, 2, esc_hdr, SDL_Color{74, 222, 128, 255});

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

        // Bottom Gamepad-First Controls Bar
        SDL_Rect bot_hud{safe.x, safe.bottom() - 28, safe.w, 26};
        SDL_SetRenderDrawColor(renderer, 15, 23, 42, 230);
        SDL_RenderFillRect(renderer, &bot_hud);
        draw_text(renderer, safe.x + 14, safe.bottom() - 22, 2,
                  "[A/RT] ATK [X] PHOTO [B] ACT [LT] DRINK [HOLD RB] RADIAL [BACK] FOOD [LB] CASE [START] PAUSE",
                  SDL_Color{148, 163, 184, 255});

        draw_radial_menu(renderer, radial);
        if (menu.screen() == mall::GameScreen::Paused) {
            draw_pause_menu(renderer, menu, audio.settings(), pad_settings, safe_zone);
        }

        SDL_RenderPresent(renderer);
    }

    achievements.save();
    audio.shutdown();
    if (controller) {
        SDL_GameControllerClose(controller);
    }
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
