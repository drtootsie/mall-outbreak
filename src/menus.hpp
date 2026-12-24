#pragma once

#include "audio_sfx.hpp"
#include "blenders.hpp"
#include "game_feel.hpp"
#include "weapons.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>

namespace mall {

enum class GameScreen {
    Title,
    Playing,
    Paused
};

enum class MenuSubPage {
    Main,
    Settings
};

enum class TitleAction {
    None,
    StartGame,
    OpenSettings,
    Quit
};

enum class PauseAction {
    None,
    Resume,
    OpenSettings,
    RestartRun,
    ReturnToTitle,
    Quit
};

enum class SettingsRow : int {
    SfxVolume = 0,
    MuteAudio,
    RumbleEnabled,
    RumbleStrength,
    LeftDeadzone,
    RightDeadzone,
    HudSafeZone,
    Back,
    Count
};

struct MenuInput {
    bool up = false;
    bool down = false;
    bool left = false;
    bool right = false;
    bool confirm = false;
    bool back = false;
};

struct MenuFeedback {
    bool moved = false;
    bool selected = false;
    bool rumble_test = false;
};

/**
 * @brief Title, Pause, and Settings menu state machine (100% gamepad & keyboard navigable).
 */
class MenuSystem {
public:
    static constexpr int kTitleCount = 3;
    static constexpr int kPauseCount = 5;
    static constexpr int kSettingsCount = static_cast<int>(SettingsRow::Count);

    GameScreen screen() const { return screen_; }
    MenuSubPage subpage() const { return subpage_; }
    int title_cursor() const { return title_cursor_; }
    int pause_cursor() const { return pause_cursor_; }
    int settings_cursor() const { return settings_cursor_; }

    void set_screen(GameScreen s) {
        screen_ = s;
        subpage_ = MenuSubPage::Main;
    }

    void open_pause() {
        screen_ = GameScreen::Paused;
        subpage_ = MenuSubPage::Main;
        pause_cursor_ = 0;
    }

    TitleAction step_title(const MenuInput& in,
                           AudioSettings& audio,
                           ControllerSettings& pad,
                           HudSafeZone& safe_zone,
                           MenuFeedback& fb) {
        fb = {};
        if (subpage_ == MenuSubPage::Settings) {
            if (step_settings(in, audio, pad, safe_zone, fb)) {
                subpage_ = MenuSubPage::Main;
            }
            return TitleAction::None;
        }
        if (in.up) {
            title_cursor_ = (title_cursor_ + kTitleCount - 1) % kTitleCount;
            fb.moved = true;
        }
        if (in.down) {
            title_cursor_ = (title_cursor_ + 1) % kTitleCount;
            fb.moved = true;
        }
        if (in.confirm) {
            fb.selected = true;
            if (title_cursor_ == 0) {
                screen_ = GameScreen::Playing;
                return TitleAction::StartGame;
            }
            if (title_cursor_ == 1) {
                subpage_ = MenuSubPage::Settings;
                settings_cursor_ = 0;
                return TitleAction::OpenSettings;
            }
            return TitleAction::Quit;
        }
        return TitleAction::None;
    }

    PauseAction step_pause(const MenuInput& in,
                           AudioSettings& audio,
                           ControllerSettings& pad,
                           HudSafeZone& safe_zone,
                           MenuFeedback& fb) {
        fb = {};
        if (subpage_ == MenuSubPage::Settings) {
            if (step_settings(in, audio, pad, safe_zone, fb)) {
                subpage_ = MenuSubPage::Main;
            }
            return PauseAction::None;
        }
        if (in.back) {
            fb.selected = true;
            screen_ = GameScreen::Playing;
            return PauseAction::Resume;
        }
        if (in.up) {
            pause_cursor_ = (pause_cursor_ + kPauseCount - 1) % kPauseCount;
            fb.moved = true;
        }
        if (in.down) {
            pause_cursor_ = (pause_cursor_ + 1) % kPauseCount;
            fb.moved = true;
        }
        if (in.confirm) {
            fb.selected = true;
            switch (pause_cursor_) {
                case 0:
                    screen_ = GameScreen::Playing;
                    return PauseAction::Resume;
                case 1:
                    subpage_ = MenuSubPage::Settings;
                    settings_cursor_ = 0;
                    return PauseAction::OpenSettings;
                case 2:
                    screen_ = GameScreen::Playing;
                    return PauseAction::RestartRun;
                case 3:
                    screen_ = GameScreen::Title;
                    title_cursor_ = 0;
                    return PauseAction::ReturnToTitle;
                case 4:
                    return PauseAction::Quit;
            }
        }
        return PauseAction::None;
    }

    static const char* title_label(int idx) {
        switch (idx) {
            case 0: return "START 72H SURVIVAL";
            case 1: return "SETTINGS (AUDIO / PAD / HUD)";
            case 2: return "QUIT";
        }
        return "";
    }

    static const char* pause_label(int idx) {
        switch (idx) {
            case 0: return "RESUME";
            case 1: return "SETTINGS";
            case 2: return "RESTART 72H RUN";
            case 3: return "RETURN TO TITLE";
            case 4: return "QUIT";
        }
        return "";
    }

    static std::string format_settings_row(int idx,
                                           const AudioSettings& audio,
                                           const ControllerSettings& pad,
                                           const HudSafeZone& safe_zone) {
        char buf[64];
        switch (static_cast<SettingsRow>(idx)) {
            case SettingsRow::SfxVolume:
                std::snprintf(buf, sizeof(buf), "SFX VOLUME:       <%3d%%>",
                              static_cast<int>(std::round(audio.sfx_volume * 100.0f)));
                return buf;
            case SettingsRow::MuteAudio:
                std::snprintf(buf, sizeof(buf), "MUTE AUDIO:       <%s>",
                              audio.muted ? "ON" : "OFF");
                return buf;
            case SettingsRow::RumbleEnabled:
                std::snprintf(buf, sizeof(buf), "RUMBLE:           <%s>",
                              pad.rumble_enabled ? "ON" : "OFF");
                return buf;
            case SettingsRow::RumbleStrength:
                std::snprintf(buf, sizeof(buf), "RUMBLE POWER:     <%3d%%>",
                              static_cast<int>(std::round(pad.rumble_strength * 100.0f)));
                return buf;
            case SettingsRow::LeftDeadzone:
                std::snprintf(buf, sizeof(buf), "LEFT DEADZONE:    <%.2f>",
                              pad.left_deadzone);
                return buf;
            case SettingsRow::RightDeadzone:
                std::snprintf(buf, sizeof(buf), "RIGHT DEADZONE:   <%.2f>",
                              pad.right_deadzone);
                return buf;
            case SettingsRow::HudSafeZone:
                std::snprintf(buf, sizeof(buf), "HUD SAFE ZONE:    <%2d%%>",
                              static_cast<int>(std::round(safe_zone.margin_pct * 100.0f)));
                return buf;
            case SettingsRow::Back:
                return "BACK";
            case SettingsRow::Count:
                break;
        }
        return "";
    }

private:
    bool step_settings(const MenuInput& in,
                       AudioSettings& audio,
                       ControllerSettings& pad,
                       HudSafeZone& safe_zone,
                       MenuFeedback& fb) {
        if (in.back) {
            fb.selected = true;
            return true;
        }
        if (in.up) {
            settings_cursor_ = (settings_cursor_ + kSettingsCount - 1) % kSettingsCount;
            fb.moved = true;
        }
        if (in.down) {
            settings_cursor_ = (settings_cursor_ + 1) % kSettingsCount;
            fb.moved = true;
        }

        const int dir = (in.right ? 1 : 0) - (in.left ? 1 : 0);
        const auto row = static_cast<SettingsRow>(settings_cursor_);
        if (in.confirm && row == SettingsRow::Back) {
            fb.selected = true;
            return true;
        }

        if (dir != 0 || (in.confirm && (row == SettingsRow::MuteAudio || row == SettingsRow::RumbleEnabled))) {
            switch (row) {
                case SettingsRow::SfxVolume:
                    audio.sfx_volume = std::clamp(audio.sfx_volume + dir * 0.1f, 0.0f, 1.0f);
                    fb.moved = true;
                    break;
                case SettingsRow::MuteAudio:
                    audio.muted = !audio.muted;
                    fb.selected = true;
                    break;
                case SettingsRow::RumbleEnabled:
                    pad.rumble_enabled = !pad.rumble_enabled;
                    fb.selected = true;
                    fb.rumble_test = pad.rumble_enabled;
                    break;
                case SettingsRow::RumbleStrength:
                    pad.rumble_strength = std::clamp(pad.rumble_strength + dir * 0.25f, 0.0f, 1.0f);
                    pad.clamp();
                    fb.moved = true;
                    fb.rumble_test = pad.rumble_enabled;
                    break;
                case SettingsRow::LeftDeadzone:
                    pad.left_deadzone = std::clamp(pad.left_deadzone + dir * 0.05f, 0.05f, 0.45f);
                    pad.clamp();
                    fb.moved = true;
                    break;
                case SettingsRow::RightDeadzone:
                    pad.right_deadzone = std::clamp(pad.right_deadzone + dir * 0.05f, 0.05f, 0.45f);
                    pad.clamp();
                    fb.moved = true;
                    break;
                case SettingsRow::HudSafeZone:
                    safe_zone.margin_pct = std::clamp(safe_zone.margin_pct + dir * 0.01f, 0.0f, 0.10f);
                    safe_zone.clamp();
                    fb.moved = true;
                    break;
                case SettingsRow::Back:
                case SettingsRow::Count:
                    break;
            }
        }
        return false;
    }

    GameScreen screen_ = GameScreen::Title;
    MenuSubPage subpage_ = MenuSubPage::Main;
    int title_cursor_ = 0;
    int pause_cursor_ = 0;
    int settings_cursor_ = 0;
};

struct RadialSlotInfo {
    bool occupied = false;
    bool is_food = false;
    std::size_t source_index = 0;
    std::string label;
    std::string detail;
    SDL_Color color{148, 163, 184, 255};
};

/**
 * @brief 8-sector Inventory Radial Wheel (4 Weapon slots + 4 Food/Juice belt slots).
 */
class RadialMenu {
public:
    static constexpr std::size_t kSectorCount = 8;

    bool is_open() const { return open_; }
    std::size_t selected_sector() const { return selected_sector_; }

    void open(const WeaponInventory& weapons, const FoodInventory& foods) {
        open_ = true;
        selected_sector_ = weapons.empty() ? 0 : weapons.active_slot();
        refresh(weapons, foods);
    }

    void close() {
        open_ = false;
    }

    void refresh(const WeaponInventory& weapons, const FoodInventory& foods) {
        slots_ = {};
        const auto& wslots = weapons.slots();
        for (std::size_t i = 0; i < WeaponInventory::kMaxSlots; ++i) {
            auto& dst = slots_[i];
            dst.is_food = false;
            dst.source_index = i;
            if (i < wslots.size()) {
                const WeaponInstance& wi = wslots[i];
                const WeaponDef& wd = get_weapon_def(wi.id);
                dst.occupied = true;
                dst.label = wd.name;
                char buf[32];
                if (wi.is_infinite()) {
                    std::snprintf(buf, sizeof(buf), "INF");
                } else {
                    std::snprintf(buf, sizeof(buf), "%d/%d", wi.durability, wi.max_durability);
                }
                dst.detail = buf;
                dst.color = SDL_Color{wd.color.r, wd.color.g, wd.color.b, 255};
            } else {
                dst.occupied = false;
                dst.label = "EMPTY WPN";
                dst.detail = "---";
            }
        }

        const auto& fslots = foods.slots();
        for (std::size_t i = 0; i < FoodInventory::kMaxSlots; ++i) {
            auto& dst = slots_[WeaponInventory::kMaxSlots + i];
            dst.is_food = true;
            dst.source_index = i;
            if (i < fslots.size()) {
                const ConsumableSlot& cs = fslots[i];
                dst.occupied = true;
                dst.label = cs.name();
                dst.detail = cs.is_juice ? "JUICE" : "FOOD";
                const auto c = cs.color();
                dst.color = SDL_Color{c.r, c.g, c.b, 255};
            } else {
                dst.occupied = false;
                dst.label = "EMPTY BELT";
                dst.detail = "---";
            }
        }
    }

    /**
     * @brief Update highlighted sector from stick vector (returns true if sector changed).
     */
    bool update_stick(float stick_x, float stick_y) {
        const float mag = std::sqrt(stick_x * stick_x + stick_y * stick_y);
        if (mag < 0.35f) {
            return false;
        }
        // Angle starting at 12 o'clock (-Y) and advancing clockwise.
        constexpr float kTwoPi = 6.28318530718f;
        float angle = std::atan2(stick_x, -stick_y);
        if (angle < 0.0f) {
            angle += kTwoPi;
        }
        const float sector_w = kTwoPi / static_cast<float>(kSectorCount);
        const std::size_t next = static_cast<std::size_t>(
            std::floor((angle + sector_w * 0.5f) / sector_w)) % kSectorCount;
        if (next != selected_sector_) {
            selected_sector_ = next;
            return true;
        }
        return false;
    }

    void step_sector(int delta) {
        const std::ptrdiff_t n = static_cast<std::ptrdiff_t>(kSectorCount);
        const std::ptrdiff_t cur = static_cast<std::ptrdiff_t>(selected_sector_);
        selected_sector_ = static_cast<std::size_t>(((cur + delta) % n + n) % n);
    }

    const RadialSlotInfo& sector(std::size_t idx) const {
        return slots_[idx % kSectorCount];
    }

    const RadialSlotInfo& active_sector() const {
        return slots_[selected_sector_];
    }

private:
    bool open_ = false;
    std::size_t selected_sector_ = 0;
    std::array<RadialSlotInfo, kSectorCount> slots_{};
};

} // namespace mall
