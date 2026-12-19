#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace mall {

struct WorldBounds {
    float min_x = 40.0f;
    float min_y = 40.0f;
    float max_x = 1240.0f;
    float max_y = 680.0f;

    float width() const { return max_x - min_x; }
    float height() const { return max_y - min_y; }
};

struct Zombie {
    float x = 0.0f;
    float y = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float hp = 100.0f;
    float hit_flash_timer = 0.0f;
    bool red_eyed = false;
};

struct Survivor {
    float x = 640.0f;
    float y = 360.0f;
    float facing_x = 1.0f;
    float facing_y = 0.0f;
    float speed = 270.0f;
    float radius = 14.0f;
    float melee_cooldown = 0.0f;
    float melee_swing_timer = 0.0f;
    float hp = 100.0f;
    float max_hp = 100.0f;
    float damage_cooldown = 0.0f;
};

struct InputState {
    float move_x = 0.0f;
    float move_y = 0.0f;
    float aim_x = 0.0f;
    float aim_y = 0.0f;
    bool melee_pressed = false;
};

struct HordeConfig {
    float cell_size = 32.0f;
    float zombie_radius = 8.0f;
    float zombie_speed = 65.0f;
    float knockback_damping = 8.0f;
    float melee_range = 78.0f;
    float melee_cos_half_angle = 0.35f;
    float melee_damage = 50.0f;
    float melee_knockback = 420.0f;
    float melee_cooldown = 0.28f;
    float melee_swing_duration = 0.14f;
    float hit_flash_duration = 0.12f;
    float night_speed_multiplier = 1.65f;
    float night_damage_multiplier = 1.75f;
    float zombie_base_damage = 12.0f;
    float survivor_damage_cooldown = 0.6f;
};

/**
 * @brief Flat-array spatial-hash grid for O(1) cell insertion and fast AABB queries.
 *
 * Pre-allocates cell heads and a next-index linked list to avoid per-frame heap
 * allocations when simulating 300-600+ zombies at 60 FPS.
 */
class SpatialHashGrid {
public:
    void init(WorldBounds bounds, float cell_size) {
        bounds_ = bounds;
        cell_size_ = std::max(8.0f, cell_size);
        cols_ = std::max(1, static_cast<int>(std::ceil(bounds_.width() / cell_size_)));
        rows_ = std::max(1, static_cast<int>(std::ceil(bounds_.height() / cell_size_)));
        cell_heads_.assign(static_cast<std::size_t>(cols_ * rows_), -1);
    }

    void rebuild(const std::vector<Zombie>& zombies) {
        if (cell_heads_.empty()) {
            init(bounds_, cell_size_);
        }
        std::fill(cell_heads_.begin(), cell_heads_.end(), -1);
        next_index_.resize(zombies.size());

        for (std::size_t i = 0; i < zombies.size(); ++i) {
            const int cx = cell_x(zombies[i].x);
            const int cy = cell_y(zombies[i].y);
            const int cell = cy * cols_ + cx;
            next_index_[i] = cell_heads_[static_cast<std::size_t>(cell)];
            cell_heads_[static_cast<std::size_t>(cell)] = static_cast<int32_t>(i);
        }
    }

    template <typename Callback>
    void query_aabb(float min_x, float min_y, float max_x, float max_y, Callback&& cb) const {
        if (cell_heads_.empty()) {
            return;
        }
        const int x0 = cell_x(min_x);
        const int y0 = cell_y(min_y);
        const int x1 = cell_x(max_x);
        const int y1 = cell_y(max_y);

        for (int cy = y0; cy <= y1; ++cy) {
            const int row_offset = cy * cols_;
            for (int cx = x0; cx <= x1; ++cx) {
                int32_t idx = cell_heads_[static_cast<std::size_t>(row_offset + cx)];
                while (idx >= 0) {
                    cb(static_cast<std::size_t>(idx));
                    idx = next_index_[static_cast<std::size_t>(idx)];
                }
            }
        }
    }

    int cols() const { return cols_; }
    int rows() const { return rows_; }
    float cell_size() const { return cell_size_; }

private:
    int cell_x(float x) const {
        const int cx = static_cast<int>(std::floor((x - bounds_.min_x) / cell_size_));
        return std::clamp(cx, 0, cols_ - 1);
    }

    int cell_y(float y) const {
        const int cy = static_cast<int>(std::floor((y - bounds_.min_y) / cell_size_));
        return std::clamp(cy, 0, rows_ - 1);
    }

    WorldBounds bounds_{};
    float cell_size_ = 32.0f;
    int cols_ = 1;
    int rows_ = 1;
    std::vector<int32_t> cell_heads_;
    std::vector<int32_t> next_index_;
};

/**
 * @brief Contiguous-array horde simulation with spatial-hash crowd separation and melee knockback.
 */
class HordeSim {
public:
    struct MeleeProfile {
        float range = 78.0f;
        float cos_half_angle = 0.35f;
        float damage = 50.0f;
        float knockback = 420.0f;
        float cooldown = 0.28f;
    };

    explicit HordeSim(WorldBounds bounds = WorldBounds{}, HordeConfig config = HordeConfig{})
        : bounds_(bounds), config_(config) {
        melee_profile_ = MeleeProfile{
            config_.melee_range,
            config_.melee_cos_half_angle,
            config_.melee_damage,
            config_.melee_knockback,
            config_.melee_cooldown
        };
        grid_.init(bounds_, config_.cell_size);
        survivor_.x = 0.5f * (bounds_.min_x + bounds_.max_x);
        survivor_.y = 0.5f * (bounds_.min_y + bounds_.max_y);
    }

    void spawn_ring(int count, float base_radius = 220.0f, float ring_spacing = 36.0f, float hp = 100.0f) {
        zombies_.reserve(zombies_.size() + static_cast<std::size_t>(std::max(0, count)));
        for (int i = 0; i < count; ++i) {
            const float ang = static_cast<float>(i) * 0.37f;
            const float rad = base_radius + static_cast<float>(i % 7) * ring_spacing;
            Zombie z;
            z.x = std::clamp(survivor_.x + std::cos(ang) * rad,
                             bounds_.min_x + config_.zombie_radius,
                             bounds_.max_x - config_.zombie_radius);
            z.y = std::clamp(survivor_.y + std::sin(ang) * rad,
                             bounds_.min_y + config_.zombie_radius,
                             bounds_.max_y - config_.zombie_radius);
            z.hp = hp;
            zombies_.push_back(z);
        }
        grid_.rebuild(zombies_);
    }

    void add_zombie(Zombie z) {
        z.x = std::clamp(z.x, bounds_.min_x + config_.zombie_radius, bounds_.max_x - config_.zombie_radius);
        z.y = std::clamp(z.y, bounds_.min_y + config_.zombie_radius, bounds_.max_y - config_.zombie_radius);
        zombies_.push_back(z);
    }

    void clear_zombies() {
        zombies_.clear();
        grid_.rebuild(zombies_);
    }

    void step(float dt, const InputState& input) {
        last_melee_hits_ = 0;
        if (dt <= 0.0f) {
            return;
        }
        update_survivor(dt, input);
        update_zombies_motion(dt);
        for (int iter = 0; iter < 2; ++iter) {
            grid_.rebuild(zombies_);
            resolve_zombie_collisions();
            resolve_player_collisions();
        }
        if (input.melee_pressed && survivor_.melee_cooldown <= 0.0f) {
            perform_melee();
            grid_.rebuild(zombies_);
        }
    }

    std::size_t perform_melee() {
        survivor_.melee_cooldown = melee_profile_.cooldown;
        survivor_.melee_swing_timer = config_.melee_swing_duration;

        scratch_hits_.clear();
        const float r = melee_profile_.range;
        const float r_sq = r * r;
        const float point_blank_sq = (survivor_.radius + config_.zombie_radius + 8.0f) *
                                     (survivor_.radius + config_.zombie_radius + 8.0f);

        grid_.query_aabb(survivor_.x - r, survivor_.y - r, survivor_.x + r, survivor_.y + r,
                         [&](std::size_t idx) {
            const Zombie& z = zombies_[idx];
            const float dx = z.x - survivor_.x;
            const float dy = z.y - survivor_.y;
            const float d_sq = dx * dx + dy * dy;
            if (d_sq > r_sq) {
                return;
            }
            if (d_sq <= point_blank_sq) {
                scratch_hits_.push_back(idx);
                return;
            }
            const float d = std::sqrt(d_sq);
            const float dot = (dx / d) * survivor_.facing_x + (dy / d) * survivor_.facing_y;
            if (dot >= melee_profile_.cos_half_angle) {
                scratch_hits_.push_back(idx);
            }
        });

        for (std::size_t idx : scratch_hits_) {
            Zombie& z = zombies_[idx];
            z.hp -= melee_profile_.damage;
            z.hit_flash_timer = config_.hit_flash_duration;

            float dx = z.x - survivor_.x;
            float dy = z.y - survivor_.y;
            float d = std::hypot(dx, dy);
            if (d < 1e-4f) {
                dx = survivor_.facing_x;
                dy = survivor_.facing_y;
                d = 1.0f;
            }
            z.vx += (dx / d) * melee_profile_.knockback;
            z.vy += (dy / d) * melee_profile_.knockback;
        }

        // Compact dead zombies (swap-and-pop) to keep contiguous array dense.
        std::size_t i = 0;
        while (i < zombies_.size()) {
            if (zombies_[i].hp <= 0.0f) {
                zombies_[i] = zombies_.back();
                zombies_.pop_back();
                ++kills_;
            } else {
                ++i;
            }
        }
        last_melee_hits_ = scratch_hits_.size();
        return last_melee_hits_;
    }

    const Survivor& survivor() const { return survivor_; }
    Survivor& survivor_mut() { return survivor_; }
    const std::vector<Zombie>& zombies() const { return zombies_; }
    std::vector<Zombie>& zombies_mut() { return zombies_; }
    const SpatialHashGrid& grid() const { return grid_; }
    const WorldBounds& bounds() const { return bounds_; }
    const HordeConfig& config() const { return config_; }
    void set_melee_profile(const MeleeProfile& profile) { melee_profile_ = profile; }
    const MeleeProfile& melee_profile() const { return melee_profile_; }
    std::size_t last_melee_hits() const { return last_melee_hits_; }
    std::size_t kills() const { return kills_; }

    void set_night_mode(bool is_night) {
        if (night_mode_ == is_night) {
            return;
        }
        night_mode_ = is_night;
        for (Zombie& z : zombies_) {
            z.red_eyed = night_mode_;
        }
    }

    bool night_mode() const { return night_mode_; }
    float active_zombie_speed() const {
        return config_.zombie_speed * (night_mode_ ? config_.night_speed_multiplier : 1.0f);
    }
    float active_zombie_damage() const {
        return config_.zombie_base_damage * (night_mode_ ? config_.night_damage_multiplier : 1.0f);
    }

private:
    void update_survivor(float dt, const InputState& input) {
        if (survivor_.melee_cooldown > 0.0f) {
            survivor_.melee_cooldown = std::max(0.0f, survivor_.melee_cooldown - dt);
        }
        if (survivor_.melee_swing_timer > 0.0f) {
            survivor_.melee_swing_timer = std::max(0.0f, survivor_.melee_swing_timer - dt);
        }
        if (survivor_.damage_cooldown > 0.0f) {
            survivor_.damage_cooldown = std::max(0.0f, survivor_.damage_cooldown - dt);
        }

        float mx = input.move_x;
        float my = input.move_y;
        const float mlen = std::hypot(mx, my);
        if (mlen > 1.0f) {
            mx /= mlen;
            my /= mlen;
        }
        survivor_.x = std::clamp(survivor_.x + mx * survivor_.speed * dt,
                                 bounds_.min_x + survivor_.radius,
                                 bounds_.max_x - survivor_.radius);
        survivor_.y = std::clamp(survivor_.y + my * survivor_.speed * dt,
                                 bounds_.min_y + survivor_.radius,
                                 bounds_.max_y - survivor_.radius);

        const float aim_len = std::hypot(input.aim_x, input.aim_y);
        if (aim_len > 0.25f) {
            survivor_.facing_x = input.aim_x / aim_len;
            survivor_.facing_y = input.aim_y / aim_len;
        } else if (mlen > 0.1f) {
            survivor_.facing_x = mx / std::min(mlen, 1.0f);
            survivor_.facing_y = my / std::min(mlen, 1.0f);
        }
    }

    void update_zombies_motion(float dt) {
        const float damp = std::exp(-config_.knockback_damping * dt);
        const float stop_dist = survivor_.radius + config_.zombie_radius;
        const float move_speed = active_zombie_speed();

        for (Zombie& z : zombies_) {
            z.red_eyed = night_mode_;
            if (z.hit_flash_timer > 0.0f) {
                z.hit_flash_timer = std::max(0.0f, z.hit_flash_timer - dt);
            }

            const float to_px = survivor_.x - z.x;
            const float to_py = survivor_.y - z.y;
            const float dist = std::hypot(to_px, to_py);
            if (dist > stop_dist) {
                z.x += (to_px / dist) * move_speed * dt;
                z.y += (to_py / dist) * move_speed * dt;
            }

            z.x += z.vx * dt;
            z.y += z.vy * dt;
            z.vx *= damp;
            z.vy *= damp;
        }
    }

    void resolve_zombie_collisions() {
        const float min_sep = config_.zombie_radius * 2.0f;
        const float min_sep_sq = min_sep * min_sep;

        for (std::size_t i = 0; i < zombies_.size(); ++i) {
            Zombie& a = zombies_[i];
            grid_.query_aabb(a.x - min_sep, a.y - min_sep, a.x + min_sep, a.y + min_sep,
                             [&](std::size_t j) {
                if (j <= i) {
                    return;
                }
                Zombie& b = zombies_[j];
                float dx = b.x - a.x;
                float dy = b.y - a.y;
                float d_sq = dx * dx + dy * dy;
                if (d_sq >= min_sep_sq) {
                    return;
                }

                float nx = 1.0f;
                float ny = 0.0f;
                float d = 0.0f;
                if (d_sq > 1e-6f) {
                    d = std::sqrt(d_sq);
                    nx = dx / d;
                    ny = dy / d;
                } else {
                    const float angle = static_cast<float>((i + j) % 8) * 0.785398f;
                    nx = std::cos(angle);
                    ny = std::sin(angle);
                }

                const float push = 0.5f * (min_sep - d);
                a.x -= nx * push;
                a.y -= ny * push;
                b.x += nx * push;
                b.y += ny * push;
            });
        }
    }

    void resolve_player_collisions() {
        const float player_sep = survivor_.radius + config_.zombie_radius;
        const float player_sep_sq = player_sep * player_sep;
        const float z_min_x = bounds_.min_x + config_.zombie_radius;
        const float z_max_x = bounds_.max_x - config_.zombie_radius;
        const float z_min_y = bounds_.min_y + config_.zombie_radius;
        const float z_max_y = bounds_.max_y - config_.zombie_radius;

        bool contacted_player = false;
        for (Zombie& z : zombies_) {
            const float dx = z.x - survivor_.x;
            const float dy = z.y - survivor_.y;
            const float d_sq = dx * dx + dy * dy;
            if (d_sq < player_sep_sq && d_sq > 1e-6f) {
                contacted_player = true;
                const float d = std::sqrt(d_sq);
                const float push = player_sep - d;
                z.x += (dx / d) * push;
                z.y += (dy / d) * push;
            }
            z.x = std::clamp(z.x, z_min_x, z_max_x);
            z.y = std::clamp(z.y, z_min_y, z_max_y);
        }
        if (contacted_player && survivor_.damage_cooldown <= 0.0f && survivor_.hp > 0.0f) {
            survivor_.hp = std::max(0.0f, survivor_.hp - active_zombie_damage());
            survivor_.damage_cooldown = config_.survivor_damage_cooldown;
        }
    }

    WorldBounds bounds_{};
    HordeConfig config_{};
    MeleeProfile melee_profile_{};
    SpatialHashGrid grid_{};
    Survivor survivor_{};
    std::vector<Zombie> zombies_;
    std::vector<std::size_t> scratch_hits_;
    std::size_t kills_ = 0;
    std::size_t last_melee_hits_ = 0;
    bool night_mode_ = false;
};

} // namespace mall
