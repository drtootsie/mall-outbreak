#pragma once

#include "mall_clock.hpp"
#include "mall_map.hpp"

#include <algorithm>
#include <cstddef>
#include <deque>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace mall {

struct RescueScoop {
    int id = 0;
    std::string code;
    std::string title;
    std::string survivor_name;
    WingId wing = WingId::EntrancePlaza;
    std::string location;
    float start_hour = 0.0f;
    float end_hour = 10.0f;
    float spawn_x = 420.0f;
    float spawn_y = 480.0f;
    bool survivor_injured = false;
    int escort_pp = 12000;
    CaseStatus status = CaseStatus::Upcoming;
    bool recruited = false;
};

/**
 * @brief Manages timed optional survivor rescue scoops across mall wings.
 */
class ScoopManager {
public:
    void clear() {
        scoops_.clear();
        selected_scoop_id_ = -1;
        total_scoop_pp_ = 0;
    }

    void add_scoop(RescueScoop scoop) {
        scoops_.push_back(std::move(scoop));
    }

    void load_default_72h_scoops() {
        clear();
        add_scoop({101, "SCOOP 1", "PANICKED SHOPPER", "SOPHIE",
                   WingId::EntrancePlaza, "ENTRANCE PLAZA",
                   0.5f, 10.0f, 420.0f, 480.0f, false, 12000, CaseStatus::Upcoming, false});
        add_scoop({102, "SCOOP 2", "INJURED CLERK", "BURT",
                   WingId::HardwareStore, "HARDWARE STORE",
                   2.0f, 18.0f, 460.0f, 420.0f, true, 18000, CaseStatus::Upcoming, false});
        add_scoop({103, "SCOOP 3", "CHEF IN TROUBLE", "RONALD",
                   WingId::FoodCourt, "FOOD COURT",
                   8.0f, 22.0f, 780.0f, 320.0f, false, 15000, CaseStatus::Upcoming, false});
        add_scoop({104, "SCOOP 4", "SPRAINED RUNNER", "LEAH",
                   WingId::SportingGoods, "SPORTING GOODS",
                   16.0f, 30.0f, 520.0f, 320.0f, true, 20000, CaseStatus::Upcoming, false});
        add_scoop({105, "SCOOP 5", "TRAPPED TOYMAKER", "GREG",
                   WingId::ToyPlaza, "TOY PLAZA",
                   26.0f, 42.0f, 640.0f, 240.0f, false, 22000, CaseStatus::Upcoming, false});
        add_scoop({106, "SCOOP 6", "DOWNED MECHANIC", "CARLOS",
                   WingId::MaintenanceTunnels, "MAINTENANCE TUNNELS",
                   38.0f, 56.0f, 640.0f, 480.0f, true, 25000, CaseStatus::Upcoming, false});
    }

    void update(float elapsed_hours) {
        for (RescueScoop& s : scoops_) {
            if (s.status == CaseStatus::Completed || s.status == CaseStatus::Expired) {
                continue;
            }
            if (s.recruited && s.status == CaseStatus::Active) {
                continue;
            }
            if (elapsed_hours >= s.end_hour) {
                s.status = CaseStatus::Expired;
            } else if (elapsed_hours >= s.start_hour) {
                s.status = CaseStatus::Active;
            } else {
                s.status = CaseStatus::Upcoming;
            }
        }
        ensure_valid_selection();
    }

    bool mark_recruited(int scoop_id) {
        if (RescueScoop* s = find_scoop_mut(scoop_id)) {
            if (s->status == CaseStatus::Active || s->status == CaseStatus::Upcoming) {
                s->status = CaseStatus::Active;
                s->recruited = true;
                return true;
            }
        }
        return false;
    }

    int complete_scoop(int scoop_id) {
        if (RescueScoop* s = find_scoop_mut(scoop_id)) {
            if (s->status == CaseStatus::Active) {
                s->status = CaseStatus::Completed;
                total_scoop_pp_ += s->escort_pp;
                ensure_valid_selection();
                return s->escort_pp;
            }
        }
        return 0;
    }

    bool fail_scoop(int scoop_id) {
        if (RescueScoop* s = find_scoop_mut(scoop_id)) {
            if (s->status == CaseStatus::Active || s->status == CaseStatus::Upcoming) {
                s->status = CaseStatus::Expired;
                ensure_valid_selection();
                return true;
            }
        }
        return false;
    }

    void cycle_selected_scoop(int direction = 1) {
        std::vector<int> active_ids;
        for (const RescueScoop& s : scoops_) {
            if (s.status == CaseStatus::Active) {
                active_ids.push_back(s.id);
            }
        }
        if (active_ids.empty()) {
            selected_scoop_id_ = -1;
            return;
        }
        auto it = std::find(active_ids.begin(), active_ids.end(), selected_scoop_id_);
        if (it == active_ids.end()) {
            selected_scoop_id_ = active_ids.front();
            return;
        }
        const std::ptrdiff_t n = static_cast<std::ptrdiff_t>(active_ids.size());
        const std::ptrdiff_t idx = std::distance(active_ids.begin(), it);
        const std::ptrdiff_t step = (direction >= 0) ? 1 : -1;
        const std::ptrdiff_t next_idx = ((idx + step) % n + n) % n;
        selected_scoop_id_ = active_ids[static_cast<std::size_t>(next_idx)];
    }

    const RescueScoop* selected_scoop() const {
        for (const RescueScoop& s : scoops_) {
            if (s.id == selected_scoop_id_ && s.status == CaseStatus::Active) {
                return &s;
            }
        }
        return nullptr;
    }

    RescueScoop* find_scoop_mut(int scoop_id) {
        for (RescueScoop& s : scoops_) {
            if (s.id == scoop_id) {
                return &s;
            }
        }
        return nullptr;
    }

    const RescueScoop* find_scoop(int scoop_id) const {
        for (const RescueScoop& s : scoops_) {
            if (s.id == scoop_id) {
                return &s;
            }
        }
        return nullptr;
    }

    std::size_t count_by_status(CaseStatus status) const {
        std::size_t count = 0;
        for (const RescueScoop& s : scoops_) {
            if (s.status == status) {
                ++count;
            }
        }
        return count;
    }

    const std::vector<RescueScoop>& scoops() const { return scoops_; }
    int selected_scoop_id() const { return selected_scoop_id_; }
    int total_scoop_pp() const { return total_scoop_pp_; }

private:
    void ensure_valid_selection() {
        for (const RescueScoop& s : scoops_) {
            if (s.id == selected_scoop_id_ && s.status == CaseStatus::Active) {
                return;
            }
        }
        selected_scoop_id_ = -1;
        for (const RescueScoop& s : scoops_) {
            if (s.status == CaseStatus::Active) {
                selected_scoop_id_ = s.id;
                return;
            }
        }
    }

    std::vector<RescueScoop> scoops_;
    int selected_scoop_id_ = -1;
    int total_scoop_pp_ = 0;
};

enum class RadioUrgency {
    MainCase = 0,
    RescueScoop,
    ExpiringSoon,
    CaseExpired,
    SafeHouse
};

enum class RadioState {
    Idle = 0,
    Ringing,
    Transmitting,
    Interrupted
};

struct RadioCall {
    int id = 0;
    std::string caller = "OTIS";
    std::string code;
    std::string title;
    std::string location;
    std::string message;
    RadioUrgency urgency = RadioUrgency::MainCase;
    int linked_case_id = -1;
    int linked_scoop_id = -1;
    float duration = 5.0f;
};

/**
 * @brief Dynamic Otis-style radio alert transceiver with queue, warning chimes, and call interruption/callback.
 */
class OtisRadio {
public:
    static constexpr float kRingDuration = 1.2f;
    static constexpr float kInterruptCooldown = 3.5f;
    static constexpr float kExpiringThresholdHours = 1.5f;
    static constexpr std::size_t kMaxHistory = 16;

    void clear() {
        queue_.clear();
        history_.clear();
        current_call_.reset();
        interrupted_call_.reset();
        state_ = RadioState::Idle;
        timer_ = 0.0f;
        next_call_id_ = 1;
        interrupt_count_ = 0;
        case_active_announced_.clear();
        case_warn_announced_.clear();
        case_expired_announced_.clear();
        scoop_active_announced_.clear();
        scoop_warn_announced_.clear();
        scoop_expired_announced_.clear();
    }

    void sync_with_world(float elapsed_hours, const CaseManager& cases, const ScoopManager& scoops) {
        for (const CaseFile& c : cases.cases()) {
            if (c.status == CaseStatus::Active) {
                if (case_active_announced_.insert(c.id).second) {
                    push_call(RadioCall{
                        0,
                        "OTIS",
                        c.code,
                        c.title,
                        c.location,
                        c.code + ": " + c.title + " IN " + c.location + "!",
                        RadioUrgency::MainCase,
                        c.id,
                        -1,
                        5.5f
                    });
                }
                const float rem = c.end_hour - elapsed_hours;
                if (rem <= kExpiringThresholdHours && rem > 0.0f &&
                    case_warn_announced_.insert(c.id).second) {
                    push_call(RadioCall{
                        0,
                        "OTIS",
                        c.code,
                        "TIME RUNNING OUT",
                        c.location,
                        "HURRY! " + c.code + " AT " + c.location + " EXPIRES SOON!",
                        RadioUrgency::ExpiringSoon,
                        c.id,
                        -1,
                        4.5f
                    });
                }
            } else if (c.status == CaseStatus::Expired) {
                if (case_expired_announced_.insert(c.id).second) {
                    push_call(RadioCall{
                        0,
                        "OTIS",
                        c.code,
                        "CASE EXPIRED",
                        c.location,
                        c.code + " EXPIRED! STAY SHARP OUT THERE!",
                        RadioUrgency::CaseExpired,
                        c.id,
                        -1,
                        4.0f
                    });
                }
            }
        }

        for (const RescueScoop& s : scoops.scoops()) {
            if (s.status == CaseStatus::Active) {
                if (scoop_active_announced_.insert(s.id).second) {
                    const std::string tag = s.survivor_injured ? "INJURED - CARRY" : "ARM & ESCORT";
                    push_call(RadioCall{
                        0,
                        "OTIS",
                        s.code,
                        s.title,
                        s.location,
                        "RESCUE " + s.survivor_name + " IN " + s.location + " [" + tag + "]!",
                        RadioUrgency::RescueScoop,
                        -1,
                        s.id,
                        5.5f
                    });
                }
                const float rem = s.end_hour - elapsed_hours;
                if (!s.recruited && rem <= kExpiringThresholdHours && rem > 0.0f &&
                    scoop_warn_announced_.insert(s.id).second) {
                    push_call(RadioCall{
                        0,
                        "OTIS",
                        s.code,
                        "SCOOP EXPIRING",
                        s.location,
                        "HURRY! " + s.survivor_name + " IN " + s.location + " ALMOST OUT OF TIME!",
                        RadioUrgency::ExpiringSoon,
                        -1,
                        s.id,
                        4.5f
                    });
                }
            } else if (s.status == CaseStatus::Expired) {
                if (scoop_expired_announced_.insert(s.id).second) {
                    push_call(RadioCall{
                        0,
                        "OTIS",
                        s.code,
                        "SCOOP LOST",
                        s.location,
                        "LOST CONTACT WITH " + s.survivor_name + " IN " + s.location + "!",
                        RadioUrgency::CaseExpired,
                        -1,
                        s.id,
                        4.0f
                    });
                }
            }
        }
    }

    int push_call(RadioCall call) {
        if (call.id <= 0) {
            call.id = next_call_id_++;
        }
        queue_.push_back(std::move(call));
        if (state_ == RadioState::Idle && !current_call_.has_value()) {
            start_next_from_queue();
        }
        return queue_.empty() && current_call_.has_value() ? current_call_->id : queue_.back().id;
    }

    bool answer_or_acknowledge() {
        if (state_ == RadioState::Ringing && current_call_.has_value()) {
            state_ = RadioState::Transmitting;
            timer_ = current_call_->duration;
            return true;
        }
        if (state_ == RadioState::Transmitting && current_call_.has_value()) {
            finish_current_call();
            return true;
        }
        return false;
    }

    bool interrupt_call() {
        if ((state_ == RadioState::Ringing || state_ == RadioState::Transmitting) &&
            current_call_.has_value()) {
            interrupted_call_ = std::move(current_call_);
            current_call_.reset();
            state_ = RadioState::Interrupted;
            timer_ = kInterruptCooldown;
            ++interrupt_count_;
            return true;
        }
        return false;
    }

    void step(float dt) {
        if (dt <= 0.0f) {
            return;
        }
        if (state_ == RadioState::Idle) {
            if (!queue_.empty()) {
                start_next_from_queue();
            }
            return;
        }

        timer_ -= dt;
        if (timer_ > 0.0f) {
            return;
        }

        if (state_ == RadioState::Ringing) {
            state_ = RadioState::Transmitting;
            timer_ = current_call_.has_value() ? current_call_->duration : 4.0f;
        } else if (state_ == RadioState::Transmitting) {
            finish_current_call();
        } else if (state_ == RadioState::Interrupted) {
            if (interrupted_call_.has_value()) {
                queue_.push_front(std::move(*interrupted_call_));
                interrupted_call_.reset();
            }
            state_ = RadioState::Idle;
            timer_ = 0.0f;
            if (!queue_.empty()) {
                start_next_from_queue();
            }
        }
    }

    RadioState state() const { return state_; }
    const std::optional<RadioCall>& current_call() const { return current_call_; }
    const std::optional<RadioCall>& interrupted_call() const { return interrupted_call_; }
    const std::deque<RadioCall>& queued_calls() const { return queue_; }
    const std::vector<RadioCall>& history() const { return history_; }
    int interrupt_count() const { return interrupt_count_; }
    float state_timer() const { return timer_; }
    bool has_active_or_pending() const {
        return state_ != RadioState::Idle || !queue_.empty() || interrupted_call_.has_value();
    }

private:
    void start_next_from_queue() {
        if (queue_.empty()) {
            state_ = RadioState::Idle;
            timer_ = 0.0f;
            current_call_.reset();
            return;
        }
        current_call_ = std::move(queue_.front());
        queue_.pop_front();
        state_ = RadioState::Ringing;
        timer_ = kRingDuration;
    }

    void finish_current_call() {
        if (current_call_.has_value()) {
            history_.push_back(*current_call_);
            if (history_.size() > kMaxHistory) {
                history_.erase(history_.begin());
            }
            current_call_.reset();
        }
        if (!queue_.empty()) {
            start_next_from_queue();
        } else {
            state_ = RadioState::Idle;
            timer_ = 0.0f;
        }
    }

    std::deque<RadioCall> queue_;
    std::vector<RadioCall> history_;
    std::optional<RadioCall> current_call_;
    std::optional<RadioCall> interrupted_call_;
    RadioState state_ = RadioState::Idle;
    float timer_ = 0.0f;
    int next_call_id_ = 1;
    int interrupt_count_ = 0;
    std::set<int> case_active_announced_;
    std::set<int> case_warn_announced_;
    std::set<int> case_expired_announced_;
    std::set<int> scoop_active_announced_;
    std::set<int> scoop_warn_announced_;
    std::set<int> scoop_expired_announced_;
};

} // namespace mall
