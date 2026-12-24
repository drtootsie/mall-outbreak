#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

namespace mall {

/**
 * @brief 10-foot TV title-safe / action-safe margin rectangle in logical pixels.
 */
struct SafeZoneMargins {
    int left = 64;
    int top = 36;
    int right = 1216;
    int bottom = 684;

    int width() const { return std::max(0, right - left); }
    int height() const { return std::max(0, bottom - top); }
};

/**
 * @brief Computes 10-foot TV safe-zone margins (default 5% inset on 1280x720).
 */
inline SafeZoneMargins compute_tv_safe_zone(int logical_w = 1280,
                                            int logical_h = 720,
                                            float margin_ratio = 0.05f) {
    const float clamped_ratio = std::clamp(margin_ratio, 0.0f, 0.25f);
    const int safe_w = std::max(1, logical_w);
    const int safe_h = std::max(1, logical_h);
    const int mx = static_cast<int>(std::lround(static_cast<float>(safe_w) * clamped_ratio));
    const int my = static_cast<int>(std::lround(static_cast<float>(safe_h) * clamped_ratio));
    return SafeZoneMargins{mx, my, safe_w - mx, safe_h - my};
}

/**
 * @brief Returns true if a HUD rectangle fits completely inside the TV safe zone.
 */
inline bool is_rect_within_safe_zone(int x, int y, int w, int h, const SafeZoneMargins& sz) {
    if (w < 0 || h < 0) {
        return false;
    }
    return x >= sz.left && y >= sz.top && (x + w) <= sz.right && (y + h) <= sz.bottom;
}

/**
 * @brief Clamps a HUD rectangle's origin so it stays inside the TV safe zone.
 */
inline void clamp_rect_to_safe_zone(int& x, int& y, int w, int h, const SafeZoneMargins& sz) {
    const int max_x = std::max(sz.left, sz.right - std::max(0, w));
    const int max_y = std::max(sz.top, sz.bottom - std::max(0, h));
    x = std::clamp(x, sz.left, max_x);
    y = std::clamp(y, sz.top, max_y);
}

/**
 * @brief Tracks Xbox XR/TCR controller disconnect & reconnect prompt state.
 */
struct ControllerCertState {
    bool had_controller = false;
    bool controller_connected = false;
    bool disconnect_prompt_active = false;
    bool paused_before_disconnect = false;
    int disconnect_count = 0;

    void init(bool connected_at_boot) {
        had_controller = connected_at_boot;
        controller_connected = connected_at_boot;
        disconnect_prompt_active = false;
        paused_before_disconnect = false;
    }

    /**
     * @brief Called when a gamepad connects. Returns true if the game should auto-unpause.
     */
    bool on_controller_connected() {
        const bool should_unpause = disconnect_prompt_active && !paused_before_disconnect;
        had_controller = true;
        controller_connected = true;
        disconnect_prompt_active = false;
        return should_unpause;
    }

    /**
     * @brief Called when the active gamepad disconnects and no fallback gamepad is present.
     * @return true if the simulation should pause and show the reconnect prompt.
     */
    bool on_controller_disconnected(bool currently_paused) {
        controller_connected = false;
        if (!had_controller) {
            return false;
        }
        if (!disconnect_prompt_active) {
            paused_before_disconnect = currently_paused;
        }
        disconnect_prompt_active = true;
        ++disconnect_count;
        return true;
    }

    /**
     * @brief Allows dismissing the disconnect prompt on PC via keyboard fallback.
     * @return true if the game should auto-unpause.
     */
    bool dismiss_with_keyboard() {
        if (!disconnect_prompt_active) {
            return false;
        }
        const bool should_unpause = !paused_before_disconnect;
        disconnect_prompt_active = false;
        return should_unpause;
    }
};

/**
 * @brief Serializable snapshot for Xbox UWP suspend/resume lifecycle persistence.
 */
struct SuspendResumeState {
    uint32_t version = 1;
    float elapsed_hours = 0.0f;
    float survivor_x = 640.0f;
    float survivor_y = 360.0f;
    float survivor_hp = 100.0f;
    std::size_t kills = 0;
    std::size_t active_wing_index = 0;
    bool was_paused = false;
};

/**
 * @brief Sanitizes loaded suspend/resume state so corrupt values cannot crash gameplay.
 */
inline void sanitize_suspend_state(SuspendResumeState& st,
                                   float min_x = 64.0f,
                                   float min_y = 90.0f,
                                   float max_x = 1216.0f,
                                   float max_y = 652.0f,
                                   std::size_t max_wing_count = 7) {
    if (!std::isfinite(st.elapsed_hours)) {
        st.elapsed_hours = 0.0f;
    }
    st.elapsed_hours = std::clamp(st.elapsed_hours, 0.0f, 72.0f);

    if (!std::isfinite(st.survivor_x)) {
        st.survivor_x = 0.5f * (min_x + max_x);
    }
    if (!std::isfinite(st.survivor_y)) {
        st.survivor_y = 0.5f * (min_y + max_y);
    }
    st.survivor_x = std::clamp(st.survivor_x, min_x, max_x);
    st.survivor_y = std::clamp(st.survivor_y, min_y, max_y);

    if (!std::isfinite(st.survivor_hp)) {
        st.survivor_hp = 100.0f;
    }
    st.survivor_hp = std::clamp(st.survivor_hp, 1.0f, 100.0f);

    if (max_wing_count > 0 && st.active_wing_index >= max_wing_count) {
        st.active_wing_index = 0;
    }
}

/**
 * @brief Serializes suspend/resume state into a deterministic key=value format.
 */
inline std::string serialize_suspend_state(const SuspendResumeState& st) {
    std::ostringstream oss;
    oss << "version=" << st.version << '\n'
        << "elapsed_hours=" << st.elapsed_hours << '\n'
        << "survivor_x=" << st.survivor_x << '\n'
        << "survivor_y=" << st.survivor_y << '\n'
        << "survivor_hp=" << st.survivor_hp << '\n'
        << "kills=" << st.kills << '\n'
        << "active_wing_index=" << st.active_wing_index << '\n'
        << "was_paused=" << (st.was_paused ? 1 : 0) << '\n';
    return oss.str();
}

/**
 * @brief Deserializes suspend/resume state from text; returns false on empty/invalid payload.
 */
inline bool deserialize_suspend_state(const std::string& payload, SuspendResumeState& out) {
    if (payload.empty()) {
        return false;
    }
    SuspendResumeState parsed{};
    bool saw_version = false;
    std::istringstream iss(payload);
    std::string line;
    while (std::getline(iss, line)) {
        const std::size_t eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        const std::string key = line.substr(0, eq);
        const std::string val = line.substr(eq + 1);
        try {
            if (key == "version") {
                parsed.version = static_cast<uint32_t>(std::stoul(val));
                saw_version = true;
            } else if (key == "elapsed_hours") {
                parsed.elapsed_hours = std::stof(val);
            } else if (key == "survivor_x") {
                parsed.survivor_x = std::stof(val);
            } else if (key == "survivor_y") {
                parsed.survivor_y = std::stof(val);
            } else if (key == "survivor_hp") {
                parsed.survivor_hp = std::stof(val);
            } else if (key == "kills") {
                parsed.kills = static_cast<std::size_t>(std::stoull(val));
            } else if (key == "active_wing_index") {
                parsed.active_wing_index = static_cast<std::size_t>(std::stoull(val));
            } else if (key == "was_paused") {
                parsed.was_paused = (std::stoi(val) != 0);
            }
        } catch (...) {
            return false;
        }
    }
    if (!saw_version || parsed.version != 1) {
        return false;
    }
    sanitize_suspend_state(parsed);
    out = parsed;
    return true;
}

/**
 * @brief Writes suspend state atomically-enough for UWP/desktop local storage.
 */
inline bool save_suspend_state_to_file(const std::string& path, const SuspendResumeState& st) {
    if (path.empty()) {
        return false;
    }
    std::ofstream ofs(path, std::ios::trunc);
    if (!ofs.is_open()) {
        return false;
    }
    const std::string data = serialize_suspend_state(st);
    ofs.write(data.data(), static_cast<std::streamsize>(data.size()));
    ofs.flush();
    return ofs.good();
}

/**
 * @brief Loads suspend state from disk if present and valid.
 */
inline bool load_suspend_state_from_file(const std::string& path, SuspendResumeState& out) {
    if (path.empty()) {
        return false;
    }
    std::ifstream ifs(path);
    if (!ifs.is_open()) {
        return false;
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return deserialize_suspend_state(oss.str(), out);
}

/**
 * @brief Summary of Xbox Certification (XR/TCR) runtime readiness checks.
 */
struct XboxCertStatus {
    bool tv_safe_zone_valid = false;
    bool controller_disconnect_handled = false;
    bool suspend_resume_ready = false;

    bool all_passed() const {
        return tv_safe_zone_valid && controller_disconnect_handled && suspend_resume_ready;
    }
};

} // namespace mall
