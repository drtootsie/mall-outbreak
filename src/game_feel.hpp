#pragma once

#if __has_include(<SDL2/SDL.h>)
#include <SDL2/SDL.h>
#else
#include <SDL.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace mall {

struct ControllerSettings {
    float left_deadzone = 0.20f;   // 0.05 .. 0.45
    float right_deadzone = 0.25f;  // 0.05 .. 0.45
    bool rumble_enabled = true;
    float rumble_strength = 1.0f;  // 0.0 .. 1.0

    void clamp() {
        left_deadzone = std::clamp(left_deadzone, 0.05f, 0.45f);
        right_deadzone = std::clamp(right_deadzone, 0.05f, 0.45f);
        rumble_strength = std::clamp(rumble_strength, 0.0f, 1.0f);
    }
};

/**
 * @brief Scaled radial deadzone so diagonal movement stays smooth and linear.
 */
inline void apply_radial_deadzone(
    Sint16 raw_x, Sint16 raw_y, float deadzone, float& out_x, float& out_y) {
    const float fx = std::clamp(static_cast<float>(raw_x) / 32767.0f, -1.0f, 1.0f);
    const float fy = std::clamp(static_cast<float>(raw_y) / 32767.0f, -1.0f, 1.0f);
    const float mag = std::sqrt(fx * fx + fy * fy);
    const float dz = std::clamp(deadzone, 0.0f, 0.90f);
    if (mag <= dz || mag < 1e-6f) {
        out_x = 0.0f;
        out_y = 0.0f;
        return;
    }
    const float scaled = std::min(1.0f, (mag - dz) / (1.0f - dz));
    const float scale = scaled / mag;
    out_x = fx * scale;
    out_y = fy * scale;
}

enum class RumblePreset {
    MenuTick,
    MeleeHit,
    ZombieKill,
    HeavyCraft,
    PlayerHurt,
    AlarmPulse
};

struct RumblePattern {
    Uint16 low_freq = 0;
    Uint16 high_freq = 0;
    Uint32 duration_ms = 0;
    int priority = 0;
};

inline RumblePattern get_rumble_pattern(RumblePreset preset) {
    switch (preset) {
        case RumblePreset::MenuTick:   return {6000,  14000, 35,  1};
        case RumblePreset::MeleeHit:   return {24000, 36000, 80,  2};
        case RumblePreset::ZombieKill: return {32000, 46000, 110, 3};
        case RumblePreset::AlarmPulse: return {18000, 28000, 120, 2};
        case RumblePreset::HeavyCraft: return {48000, 52000, 200, 4};
        case RumblePreset::PlayerHurt: return {60000, 48000, 240, 5};
    }
    return {};
}

class RumbleManager {
public:
    void step(float dt) {
        if (cooldown_ > 0.0f) {
            cooldown_ = std::max(0.0f, cooldown_ - dt);
            if (cooldown_ == 0.0f) {
                active_priority_ = 0;
            }
        }
    }

    bool trigger(SDL_GameController* controller,
                 const ControllerSettings& settings,
                 RumblePreset preset) {
        if (!settings.rumble_enabled || settings.rumble_strength <= 0.0f) {
            return false;
        }
        const RumblePattern pat = get_rumble_pattern(preset);
        if (cooldown_ > 0.0f && pat.priority < active_priority_) {
            return false;
        }
        active_priority_ = pat.priority;
        cooldown_ = static_cast<float>(pat.duration_ms) / 1000.0f;

        if (!controller) {
            return false;
        }
        const Uint16 low = static_cast<Uint16>(std::clamp(
            static_cast<float>(pat.low_freq) * settings.rumble_strength, 0.0f, 65535.0f));
        const Uint16 high = static_cast<Uint16>(std::clamp(
            static_cast<float>(pat.high_freq) * settings.rumble_strength, 0.0f, 65535.0f));
        return SDL_GameControllerRumble(controller, low, high, pat.duration_ms) == 0;
    }

private:
    float cooldown_ = 0.0f;
    int active_priority_ = 0;
};

class ScreenShake {
public:
    void add_trauma(float amount) {
        trauma_ = std::clamp(trauma_ + amount, 0.0f, 1.0f);
    }

    void step(float dt) {
        if (trauma_ > 0.0f) {
            trauma_ = std::max(0.0f, trauma_ - dt * 2.4f);
            phase_ += dt * 42.0f;
        }
    }

    void current_offset(int& out_x, int& out_y) const {
        if (trauma_ <= 0.001f) {
            out_x = 0;
            out_y = 0;
            return;
        }
        const float mag = trauma_ * trauma_ * 9.0f;
        out_x = static_cast<int>(std::round(std::sin(phase_ * 1.13f) * mag));
        out_y = static_cast<int>(std::round(std::cos(phase_ * 1.47f) * mag));
    }

    float trauma() const { return trauma_; }

private:
    float trauma_ = 0.0f;
    float phase_ = 0.0f;
};

struct SafeRect {
    int x = 0;
    int y = 0;
    int w = 1280;
    int h = 720;

    int right() const { return x + w; }
    int bottom() const { return y + h; }
};

/**
 * @brief Computes TV/console overscan safe-zone bounds (0%..10% margin) on 1280x720.
 */
struct HudSafeZone {
    static constexpr int kLogicalW = 1280;
    static constexpr int kLogicalH = 720;

    float margin_pct = 0.02f; // 2% default, tunable 0%..10%

    void clamp() {
        margin_pct = std::clamp(margin_pct, 0.0f, 0.10f);
    }

    SafeRect rect() const {
        const float pct = std::clamp(margin_pct, 0.0f, 0.10f);
        const int ix = static_cast<int>(std::round(static_cast<float>(kLogicalW) * pct));
        const int iy = static_cast<int>(std::round(static_cast<float>(kLogicalH) * pct));
        return SafeRect{ix, iy, kLogicalW - 2 * ix, kLogicalH - 2 * iy};
    }
};

} // namespace mall
