#pragma once

#include "horde_sim.hpp"
#include "mall_map.hpp"
#include "scoops.hpp"
#include "weapons.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace mall {

enum class EscortState {
    WaitingInWing = 0,
    Following,
    BeingCarried,
    Rescued,
    Dead,
    Expired
};

struct EscortSurvivor {
    int id = 0;
    int scoop_id = 0;
    std::string name;
    WingId wing = WingId::EntrancePlaza;
    float x = 0.0f;
    float y = 0.0f;
    float facing_x = 1.0f;
    float facing_y = 0.0f;
    float radius = 13.0f;
    float hp = 100.0f;
    float max_hp = 100.0f;
    bool injured = false;
    int reward_pp = 12000;
    WeaponInstance weapon = WeaponInstance::create(WeaponId::Fists);
    float attack_cooldown = 0.0f;
    float swing_visual_timer = 0.0f;
    float damage_cooldown = 0.0f;
    EscortState state = EscortState::WaitingInWing;
};

struct EscortStepEvents {
    std::vector<int> rescued_ids;
    int pp_awarded = 0;
    std::vector<int> died_ids;
    std::vector<int> became_injured_ids;
    std::vector<std::string> broken_weapon_names;
    std::size_t escort_kills = 0;
};

/**
 * @brief Manages survivor escorts, carrying injured survivors, arming followers, and Security Room rescues.
 */
class EscortManager {
public:
    static constexpr float kCarrySpeedMultiplier = 0.82f;
    static constexpr float kInjuredThresholdRatio = 0.35f;

    void clear() {
        survivors_.clear();
        next_survivor_id_ = 1;
        total_rescued_ = 0;
        total_escort_pp_ = 0;
    }

    int spawn_from_scoop(const RescueScoop& scoop) {
        if (const EscortSurvivor* existing = find_by_scoop(scoop.id)) {
            return existing->id;
        }
        EscortSurvivor s;
        s.id = next_survivor_id_++;
        s.scoop_id = scoop.id;
        s.name = scoop.survivor_name;
        s.wing = scoop.wing;
        s.x = scoop.spawn_x;
        s.y = scoop.spawn_y;
        s.injured = scoop.survivor_injured;
        s.hp = scoop.survivor_injured ? 60.0f : 100.0f;
        s.max_hp = 100.0f;
        s.reward_pp = scoop.escort_pp;
        s.weapon = WeaponInstance::create(WeaponId::Fists);
        s.state = EscortState::WaitingInWing;
        survivors_.push_back(std::move(s));
        return survivors_.back().id;
    }

    void sync_with_scoops(const ScoopManager& scoops) {
        for (const RescueScoop& sc : scoops.scoops()) {
            if (sc.status == CaseStatus::Active) {
                spawn_from_scoop(sc);
            } else if (sc.status == CaseStatus::Expired) {
                for (EscortSurvivor& s : survivors_) {
                    if (s.scoop_id == sc.id && s.state == EscortState::WaitingInWing) {
                        s.state = EscortState::Expired;
                    }
                }
            }
        }
    }

    bool is_carrying() const {
        return carried_survivor() != nullptr;
    }

    float carry_speed_multiplier() const {
        return is_carrying() ? kCarrySpeedMultiplier : 1.0f;
    }

    const EscortSurvivor* carried_survivor() const {
        for (const EscortSurvivor& s : survivors_) {
            if (s.state == EscortState::BeingCarried) {
                return &s;
            }
        }
        return nullptr;
    }

    EscortSurvivor* carried_survivor_mut() {
        for (EscortSurvivor& s : survivors_) {
            if (s.state == EscortState::BeingCarried) {
                return &s;
            }
        }
        return nullptr;
    }

    EscortSurvivor* find_nearby_recruitable(WingId wing, float px, float py, float max_dist = 56.0f) {
        EscortSurvivor* best = nullptr;
        float best_d_sq = max_dist * max_dist;
        for (EscortSurvivor& s : survivors_) {
            if (s.wing != wing) {
                continue;
            }
            const bool needs_recruit = (s.state == EscortState::WaitingInWing);
            const bool needs_carry = (s.state == EscortState::Following && s.injured);
            if (!needs_recruit && !needs_carry) {
                continue;
            }
            const float dx = s.x - px;
            const float dy = s.y - py;
            const float d_sq = dx * dx + dy * dy;
            if (d_sq <= best_d_sq) {
                best_d_sq = d_sq;
                best = &s;
            }
        }
        return best;
    }

    EscortSurvivor* find_nearby_weapon_recipient(WingId wing, float px, float py, float max_dist = 56.0f) {
        EscortSurvivor* best = nullptr;
        float best_d_sq = max_dist * max_dist;
        for (EscortSurvivor& s : survivors_) {
            if (s.wing != wing || s.state != EscortState::Following || s.injured) {
                continue;
            }
            const float dx = s.x - px;
            const float dy = s.y - py;
            const float d_sq = dx * dx + dy * dy;
            if (d_sq <= best_d_sq) {
                best_d_sq = d_sq;
                best = &s;
            }
        }
        return best;
    }

    bool recruit_or_carry(int survivor_id, float px, float py, ScoopManager* scoops = nullptr) {
        EscortSurvivor* s = find_mut(survivor_id);
        if (!s) {
            return false;
        }
        if (s->state != EscortState::WaitingInWing &&
            !(s->state == EscortState::Following && s->injured)) {
            return false;
        }
        if (s->injured) {
            if (is_carrying()) {
                return false;
            }
            s->state = EscortState::BeingCarried;
            s->x = px;
            s->y = py;
        } else {
            s->state = EscortState::Following;
        }
        if (scoops) {
            scoops->mark_recruited(s->scoop_id);
        }
        return true;
    }

    bool set_down_carried(float px, float py, const WorldBounds& bounds = WorldBounds{}) {
        EscortSurvivor* carried = carried_survivor_mut();
        if (!carried) {
            return false;
        }
        carried->x = std::clamp(px + 22.0f, bounds.min_x + carried->radius, bounds.max_x - carried->radius);
        carried->y = std::clamp(py, bounds.min_y + carried->radius, bounds.max_y - carried->radius);
        carried->state = carried->injured ? EscortState::WaitingInWing : EscortState::Following;
        return true;
    }

    bool hand_weapon(int survivor_id, WeaponInventory& player_inv, WeaponInstance* previous_weapon_out = nullptr) {
        EscortSurvivor* s = find_mut(survivor_id);
        if (!s || s->state != EscortState::Following || s->injured) {
            return false;
        }
        const std::optional<WeaponInstance> handed = player_inv.take_equipped();
        if (!handed.has_value()) {
            return false;
        }
        const WeaponInstance old_weapon = s->weapon;
        s->weapon = *handed;
        s->attack_cooldown = 0.0f;
        if (previous_weapon_out) {
            *previous_weapon_out = old_weapon;
        }
        if (old_weapon.id != WeaponId::Fists && !old_weapon.is_broken()) {
            player_inv.add_or_swap(old_weapon);
        }
        return true;
    }

    void on_player_wing_transition(WingId new_wing, float arrival_x, float arrival_y,
                                    const WorldBounds& bounds = WorldBounds{}) {
        int follower_idx = 0;
        for (EscortSurvivor& s : survivors_) {
            if (s.state == EscortState::BeingCarried) {
                s.wing = new_wing;
                s.x = arrival_x;
                s.y = arrival_y;
            } else if (s.state == EscortState::Following) {
                s.wing = new_wing;
                const float angle = static_cast<float>(follower_idx) * 1.4f;
                const float offset = 28.0f + static_cast<float>(follower_idx % 2) * 10.0f;
                s.x = std::clamp(arrival_x + std::cos(angle) * offset,
                                 bounds.min_x + s.radius, bounds.max_x - s.radius);
                s.y = std::clamp(arrival_y + std::sin(angle) * offset,
                                 bounds.min_y + s.radius, bounds.max_y - s.radius);
                ++follower_idx;
            }
        }
    }

    EscortStepEvents step(float dt, const MallMap& mall_map, HordeSim& sim, ScoopManager* scoops = nullptr) {
        EscortStepEvents events;
        const WingId current_wing = mall_map.current_wing_id();
        const Survivor& player = sim.survivor();
        const WorldBounds& bounds = sim.bounds();

        sim.set_carrying_survivor(is_carrying());

        int follower_idx = 0;
        for (EscortSurvivor& s : survivors_) {
            if (s.attack_cooldown > 0.0f) {
                s.attack_cooldown = std::max(0.0f, s.attack_cooldown - dt);
            }
            if (s.swing_visual_timer > 0.0f) {
                s.swing_visual_timer = std::max(0.0f, s.swing_visual_timer - dt);
            }
            if (s.damage_cooldown > 0.0f) {
                s.damage_cooldown = std::max(0.0f, s.damage_cooldown - dt);
            }

            if (s.state == EscortState::BeingCarried) {
                s.wing = current_wing;
                s.x = player.x;
                s.y = player.y;
                s.facing_x = player.facing_x;
                s.facing_y = player.facing_y;
            } else if (s.state == EscortState::Following && s.wing == current_wing) {
                step_following_motion(s, follower_idx++, dt, player, sim.effective_survivor_speed(), bounds);
                step_following_combat(s, sim, events);
                step_zombie_hazard(s, sim, scoops, events);
            } else if (s.state == EscortState::WaitingInWing && s.wing == current_wing) {
                step_zombie_hazard(s, sim, scoops, events);
            }

            // Safe House Extraction check inside Security Room
            if ((s.state == EscortState::BeingCarried || s.state == EscortState::Following) &&
                s.wing == WingId::SecurityRoom &&
                mall_map.is_in_safe_house(s.x, s.y)) {
                rescue_to_safe_house(s, mall_map.wing(WingId::SecurityRoom), scoops, events);
            }
        }

        sim.set_carrying_survivor(is_carrying());
        return events;
    }

    std::size_t active_escort_count() const {
        std::size_t count = 0;
        for (const EscortSurvivor& s : survivors_) {
            if (s.state == EscortState::Following || s.state == EscortState::BeingCarried) {
                ++count;
            }
        }
        return count;
    }

    std::size_t rescued_count() const { return total_rescued_; }
    int total_escort_pp() const { return total_escort_pp_; }
    const std::vector<EscortSurvivor>& survivors() const { return survivors_; }

    const EscortSurvivor* find(int id) const {
        for (const EscortSurvivor& s : survivors_) {
            if (s.id == id) {
                return &s;
            }
        }
        return nullptr;
    }

    EscortSurvivor* find_mut(int id) {
        for (EscortSurvivor& s : survivors_) {
            if (s.id == id) {
                return &s;
            }
        }
        return nullptr;
    }

    const EscortSurvivor* find_by_scoop(int scoop_id) const {
        for (const EscortSurvivor& s : survivors_) {
            if (s.scoop_id == scoop_id) {
                return &s;
            }
        }
        return nullptr;
    }

private:
    static void step_following_motion(EscortSurvivor& s, int follower_idx, float dt,
                                      const Survivor& player, float player_speed,
                                      const WorldBounds& bounds) {
        if (dt <= 0.0f) {
            return;
        }
        const float slot_angle = std::atan2(-player.facing_y, -player.facing_x) +
                                 (static_cast<float>(follower_idx % 3) - 1.0f) * 0.75f;
        const float follow_dist = 46.0f + static_cast<float>(follower_idx / 3) * 22.0f;
        const float goal_x = std::clamp(player.x + std::cos(slot_angle) * follow_dist,
                                        bounds.min_x + s.radius, bounds.max_x - s.radius);
        const float goal_y = std::clamp(player.y + std::sin(slot_angle) * follow_dist,
                                        bounds.min_y + s.radius, bounds.max_y - s.radius);

        const float dx = goal_x - s.x;
        const float dy = goal_y - s.y;
        const float dist = std::hypot(dx, dy);
        if (dist > 8.0f) {
            const float move_speed = s.injured ? 95.0f : std::max(245.0f, player_speed * 0.94f);
            const float step_d = std::min(dist, move_speed * dt);
            s.x = std::clamp(s.x + (dx / dist) * step_d,
                             bounds.min_x + s.radius, bounds.max_x - s.radius);
            s.y = std::clamp(s.y + (dy / dist) * step_d,
                             bounds.min_y + s.radius, bounds.max_y - s.radius);
            s.facing_x = dx / dist;
            s.facing_y = dy / dist;
        }
    }

    static void step_following_combat(EscortSurvivor& s, HordeSim& sim, EscortStepEvents& events) {
        if (s.injured || s.attack_cooldown > 0.0f) {
            return;
        }
        const WeaponDef& wdef = get_weapon_def(s.weapon.id);
        const float engage_range = wdef.range + 22.0f;
        const float engage_r_sq = engage_range * engage_range;

        std::optional<std::size_t> target_idx;
        float best_d_sq = engage_r_sq;
        sim.grid().query_aabb(s.x - engage_range, s.y - engage_range,
                              s.x + engage_range, s.y + engage_range,
                              [&](std::size_t idx) {
            const Zombie& z = sim.zombies()[idx];
            if (z.hp <= 0.0f) {
                return;
            }
            const float dx = z.x - s.x;
            const float dy = z.y - s.y;
            const float d_sq = dx * dx + dy * dy;
            if (d_sq <= best_d_sq) {
                best_d_sq = d_sq;
                target_idx = idx;
            }
        });

        if (!target_idx.has_value()) {
            return;
        }

        const Zombie& target = sim.zombies()[*target_idx];
        const float dx = target.x - s.x;
        const float dy = target.y - s.y;
        const float dist = std::hypot(dx, dy);
        if (dist > 1e-4f) {
            s.facing_x = dx / dist;
            s.facing_y = dy / dist;
        }

        const float cd_scale = (s.weapon.id == WeaponId::Fists) ? 1.8f : 1.25f;
        const float dmg_scale = (s.weapon.id == WeaponId::Fists) ? 0.6f : 0.85f;
        s.attack_cooldown = wdef.cooldown * cd_scale;
        s.swing_visual_timer = 0.14f;

        const std::size_t kills_before = sim.kills();
        const std::size_t hits = sim.perform_ally_attack(
            s.x, s.y, s.facing_x, s.facing_y, s.radius,
            wdef.range, wdef.cos_half_angle, wdef.damage * dmg_scale, wdef.knockback * 0.85f);
        events.escort_kills += (sim.kills() - kills_before);

        if (hits > 0 && !s.weapon.is_infinite()) {
            if (s.weapon.consume(1)) {
                events.broken_weapon_names.push_back(std::string(wdef.name));
                s.weapon = WeaponInstance::create(WeaponId::Fists);
            }
        }
    }

    static void step_zombie_hazard(EscortSurvivor& s, const HordeSim& sim,
                                   ScoopManager* scoops, EscortStepEvents& events) {
        if (s.damage_cooldown > 0.0f || s.hp <= 0.0f) {
            return;
        }
        const float hit_r = s.radius + sim.config().zombie_radius + 4.0f;
        const float hit_r_sq = hit_r * hit_r;
        bool touched = false;
        sim.grid().query_aabb(s.x - hit_r, s.y - hit_r, s.x + hit_r, s.y + hit_r,
                              [&](std::size_t idx) {
            if (touched) {
                return;
            }
            const Zombie& z = sim.zombies()[idx];
            if (z.hp <= 0.0f) {
                return;
            }
            const float dx = z.x - s.x;
            const float dy = z.y - s.y;
            if (dx * dx + dy * dy <= hit_r_sq) {
                touched = true;
            }
        });
        if (!touched) {
            return;
        }
        s.hp = std::max(0.0f, s.hp - sim.active_zombie_damage() * 0.8f);
        s.damage_cooldown = 0.85f;
        if (s.hp <= 0.0f) {
            s.state = EscortState::Dead;
            events.died_ids.push_back(s.id);
            if (scoops) {
                scoops->fail_scoop(s.scoop_id);
            }
        } else if (s.state == EscortState::Following && !s.injured &&
                   s.hp <= s.max_hp * kInjuredThresholdRatio) {
            s.injured = true;
            events.became_injured_ids.push_back(s.id);
        }
    }

    void rescue_to_safe_house(EscortSurvivor& s, const WingState& sec_wing,
                              ScoopManager* scoops, EscortStepEvents& events) {
        s.state = EscortState::Rescued;
        s.injured = false;
        s.hp = s.max_hp;
        const float ang = static_cast<float>(total_rescued_) * 1.05f;
        s.x = sec_wing.safe_house_x + std::cos(ang) * 44.0f;
        s.y = sec_wing.safe_house_y + std::sin(ang) * 44.0f;
        ++total_rescued_;

        int awarded = s.reward_pp;
        if (scoops) {
            const int scoop_pp = scoops->complete_scoop(s.scoop_id);
            if (scoop_pp > 0) {
                awarded = scoop_pp;
            }
        }
        total_escort_pp_ += awarded;
        events.rescued_ids.push_back(s.id);
        events.pp_awarded += awarded;
    }

    std::vector<EscortSurvivor> survivors_;
    int next_survivor_id_ = 1;
    std::size_t total_rescued_ = 0;
    int total_escort_pp_ = 0;
};

} // namespace mall
