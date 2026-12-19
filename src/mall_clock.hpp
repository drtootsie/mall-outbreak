#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace mall {

struct ClockConfig {
    int start_hour_of_day = 12;          // 12:00 PM on Day 1
    float total_hours = 72.0f;           // 72-hour survival window
    float game_minutes_per_real_sec = 12.0f; // 1 real sec = 12 game min (5s = 1h)
    int night_start_hour = 19;           // 7:00 PM: zombies turn red-eyed & faster
    int night_end_hour = 6;              // 6:00 AM: daylight returns
};

/**
 * @brief 72-hour real-time mall countdown clock with Dead Rising-style 7 PM nightfall.
 */
class MallClock {
public:
    explicit MallClock(ClockConfig config = ClockConfig{}) : config_(config) {}

    void step(float dt_real_seconds) {
        if (paused_ || dt_real_seconds <= 0.0f) {
            return;
        }
        const float delta_hours = (dt_real_seconds * config_.game_minutes_per_real_sec) / 60.0f;
        elapsed_hours_ = std::min(config_.total_hours, elapsed_hours_ + delta_hours);
    }

    void advance_hours(float game_hours) {
        if (game_hours <= 0.0f) {
            return;
        }
        elapsed_hours_ = std::min(config_.total_hours, elapsed_hours_ + game_hours);
    }

    void set_paused(bool paused) { paused_ = paused; }
    void toggle_paused() { paused_ = !paused_; }
    bool is_paused() const { return paused_; }

    float elapsed_hours() const { return elapsed_hours_; }
    float remaining_hours() const { return std::max(0.0f, config_.total_hours - elapsed_hours_); }
    bool is_extraction_time() const { return elapsed_hours_ >= config_.total_hours; }

    float absolute_hours() const {
        return static_cast<float>(config_.start_hour_of_day) + elapsed_hours_;
    }

    int day() const {
        return 1 + static_cast<int>(std::floor(absolute_hours() / 24.0f));
    }

    int hour_24() const {
        return static_cast<int>(std::floor(absolute_hours())) % 24;
    }

    int minute() const {
        const float abs_h = absolute_hours();
        const float frac = abs_h - std::floor(abs_h);
        return static_cast<int>(std::floor(frac * 60.0f)) % 60;
    }

    bool is_night() const {
        const int h = hour_24();
        if (config_.night_start_hour > config_.night_end_hour) {
            return h >= config_.night_start_hour || h < config_.night_end_hour;
        }
        return h >= config_.night_start_hour && h < config_.night_end_hour;
    }

    std::string format_clock() const {
        const int h24 = hour_24();
        const int m = minute();
        const bool pm = h24 >= 12;
        int h12 = h24 % 12;
        if (h12 == 0) {
            h12 = 12;
        }
        char buf[32];
        std::snprintf(buf, sizeof(buf), "DAY %d %02d:%02d %s",
                      day(), h12, m, pm ? "PM" : "AM");
        return std::string(buf);
    }

    std::string format_remaining() const {
        const float rem = remaining_hours();
        const int total_mins = static_cast<int>(std::ceil(rem * 60.0f));
        const int hrs = total_mins / 60;
        const int mins = total_mins % 60;
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%02d:%02d LEFT", hrs, mins);
        return std::string(buf);
    }

    const ClockConfig& config() const { return config_; }

private:
    ClockConfig config_{};
    float elapsed_hours_ = 0.0f;
    bool paused_ = false;
};

enum class CaseStatus {
    Upcoming,
    Active,
    Completed,
    Expired
};

struct CaseFile {
    int id = 0;
    std::string code;
    std::string title;
    std::string location;
    float start_hour = 0.0f; // Elapsed mall hours [0, 72]
    float end_hour = 6.0f;   // Expiration in elapsed mall hours
    int reward_pp = 5000;
    float target_x = 640.0f;
    float target_y = 360.0f;
    CaseStatus status = CaseStatus::Upcoming;
};

/**
 * @brief Tracks scheduled 72-hour mall case files/scoops with active/expired/completed states.
 */
class CaseManager {
public:
    void clear() {
        cases_.clear();
        selected_case_id_ = -1;
        total_pp_ = 0;
    }

    void add_case(CaseFile c) {
        cases_.push_back(std::move(c));
    }

    void load_default_72h_cases() {
        clear();
        // Day 1 starts at 12:00 PM (elapsed 0.0h)
        add_case({1, "CASE 1-1", "BACKUP FOR BRAD", "ENTRANCE PLAZA", 0.0f, 6.0f, 5000, 260.0f, 220.0f});
        // Elapsed 7.0h = 7:00 PM Day 1 (Nightfall!)
        add_case({2, "CASE 1-2", "NIGHTFALL LOCKDOWN", "SECURITY ROOM", 7.0f, 13.0f, 7500, 1020.0f, 200.0f});
        add_case({3, "SCOOP 1", "HUNGRY SURVIVOR", "FOOD COURT", 14.0f, 22.0f, 6000, 960.0f, 540.0f});
        add_case({4, "CASE 2-1", "HARDWARE BARRICADE", "HARDWARE STORE", 24.0f, 34.0f, 10000, 280.0f, 520.0f});
        add_case({5, "CASE 3-1", "TUNNEL GENERATOR", "MAINTENANCE", 44.0f, 56.0f, 15000, 640.0f, 160.0f});
        add_case({6, "CASE 4-1", "HELIPAD EXTRACTION", "ROOFTOP HELIPAD", 64.0f, 72.0f, 25000, 640.0f, 360.0f});
    }

    void update(float elapsed_hours) {
        for (CaseFile& c : cases_) {
            if (c.status == CaseStatus::Completed || c.status == CaseStatus::Expired) {
                continue;
            }
            if (elapsed_hours >= c.end_hour) {
                c.status = CaseStatus::Expired;
            } else if (elapsed_hours >= c.start_hour) {
                c.status = CaseStatus::Active;
            } else {
                c.status = CaseStatus::Upcoming;
            }
        }
        ensure_valid_selection();
    }

    bool complete_case(int case_id) {
        for (CaseFile& c : cases_) {
            if (c.id == case_id && c.status == CaseStatus::Active) {
                c.status = CaseStatus::Completed;
                total_pp_ += c.reward_pp;
                ensure_valid_selection();
                return true;
            }
        }
        return false;
    }

    bool complete_selected_case() {
        if (selected_case_id_ < 0) {
            return false;
        }
        return complete_case(selected_case_id_);
    }

    void cycle_selected_case(int direction = 1) {
        std::vector<int> active_ids;
        for (const CaseFile& c : cases_) {
            if (c.status == CaseStatus::Active) {
                active_ids.push_back(c.id);
            }
        }
        if (active_ids.empty()) {
            selected_case_id_ = -1;
            return;
        }
        auto it = std::find(active_ids.begin(), active_ids.end(), selected_case_id_);
        if (it == active_ids.end()) {
            selected_case_id_ = active_ids.front();
            return;
        }
        const std::ptrdiff_t n = static_cast<std::ptrdiff_t>(active_ids.size());
        const std::ptrdiff_t idx = std::distance(active_ids.begin(), it);
        const std::ptrdiff_t step = (direction >= 0) ? 1 : -1;
        const std::ptrdiff_t next_idx = ((idx + step) % n + n) % n;
        selected_case_id_ = active_ids[static_cast<std::size_t>(next_idx)];
    }

    const CaseFile* selected_case() const {
        for (const CaseFile& c : cases_) {
            if (c.id == selected_case_id_ && c.status == CaseStatus::Active) {
                return &c;
            }
        }
        return nullptr;
    }

    std::size_t count_by_status(CaseStatus status) const {
        std::size_t count = 0;
        for (const CaseFile& c : cases_) {
            if (c.status == status) {
                ++count;
            }
        }
        return count;
    }

    const std::vector<CaseFile>& cases() const { return cases_; }
    int selected_case_id() const { return selected_case_id_; }
    int total_pp() const { return total_pp_; }
    void add_bonus_pp(int pp) {
        if (pp > 0) {
            total_pp_ += pp;
        }
    }

private:
    void ensure_valid_selection() {
        for (const CaseFile& c : cases_) {
            if (c.id == selected_case_id_ && c.status == CaseStatus::Active) {
                return;
            }
        }
        selected_case_id_ = -1;
        for (const CaseFile& c : cases_) {
            if (c.status == CaseStatus::Active) {
                selected_case_id_ = c.id;
                return;
            }
        }
    }

    std::vector<CaseFile> cases_;
    int selected_case_id_ = -1;
    int total_pp_ = 0;
};

} // namespace mall
