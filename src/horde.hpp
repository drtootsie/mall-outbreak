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
};

struct Zombie {
    float x = 0.0f;
    float y = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float hp = 100.0f;

    bool alive() const { return hp > 0.0f; }
};

class HordeSimulation {
public:
    static constexpr float kCellSize = 32.0f;
    static constexpr float kZombieRadius = 8.0f;
    static constexpr float kSeparationDist = 17.0f;
    static constexpr float kSeekSpeed = 65.0f;
    static constexpr float kStopRadius = 24.0f;

    explicit HordeSimulation(WorldBounds bounds = {})
        : bounds_(bounds) {
        cols_ = std::max(1, static_cast<int>(std::ceil((bounds_.max_x - bounds_.min_x) / kCellSize)));
        rows_ = std::max(1, static_cast<int>(std::ceil((bounds_.max_y - bounds_.min_y) / kCellSize)));
        cell_heads_.assign(static_cast<std::size_t>(cols_ * rows_), -1);
    }

    void spawn_ring(int count, float cx, float cy, float min_radius, float max_radius) {
        zombies_.reserve(zombies_.size() + static_cast<std::size_t>(std::max(0, count)));
        const float span = std::max(0.0f, max_radius - min_radius);
        for (int i = 0; i < count; ++i) {
            const float ang = static_cast<float>(i) * 0.37f;
            const float t = static_cast<float>(i % 9) / 8.0f;
            const float rad = min_radius + t * span;
            Zombie z;
            z.x = std::clamp(cx + std::cos(ang) * rad, bounds_.min_x + kZombieRadius, bounds_.max_x - kZombieRadius);
            z.y = std::clamp(cy + std::sin(ang) * rad, bounds_.min_y + kZombieRadius, bounds_.max_y - kZombieRadius);
            z.hp = 100.0f;
            zombies_.push_back(z);
        }
        next_in_cell_.resize(zombies_.size(), -1);
    }

    void add_zombie(Zombie z) {
        z.x = std::clamp(z.x, bounds_.min_x + kZombieRadius, bounds_.max_x - kZombieRadius);
        z.y = std::clamp(z.y, bounds_.min_y + kZombieRadius, bounds_.max_y - kZombieRadius);
        zombies_.push_back(z);
        next_in_cell_.resize(zombies_.size(), -1);
    }

    void rebuild_grid() {
        std::fill(cell_heads_.begin(), cell_heads_.end(), -1);
        if (next_in_cell_.size() != zombies_.size()) {
            next_in_cell_.resize(zombies_.size(), -1);
        }
        for (std::size_t i = 0; i < zombies_.size(); ++i) {
            if (!zombies_[i].alive()) {
                next_in_cell_[i] = -1;
                continue;
            }
            const int cell = cell_index(zombies_[i].x, zombies_[i].y);
            next_in_cell_[i] = cell_heads_[static_cast<std::size_t>(cell)];
            cell_heads_[static_cast<std::size_t>(cell)] = static_cast<int>(i);
        }
    }

    void step(float player_x, float player_y, float dt) {
        if (dt <= 0.0f || zombies_.empty()) return;

        rebuild_grid();

        const float sep_sq = kSeparationDist * kSeparationDist;
        const float damping = std::max(0.0f, 1.0f - 8.0f * dt);

        for (std::size_t i = 0; i < zombies_.size(); ++i) {
            Zombie& z = zombies_[i];
            if (!z.alive()) continue;

            float move_x = 0.0f;
            float move_y = 0.0f;

            const float to_px = player_x - z.x;
            const float to_py = player_y - z.y;
            const float dist = std::hypot(to_px, to_py);
            if (dist > kStopRadius) {
                move_x += (to_px / dist) * kSeekSpeed;
                move_y += (to_py / dist) * kSeekSpeed;
            }

            const int cx = cell_col(z.x);
            const int cy = cell_row(z.y);
            float push_x = 0.0f;
            float push_y = 0.0f;

            for (int ny = std::max(0, cy - 1); ny <= std::min(rows_ - 1, cy + 1); ++ny) {
                for (int nx = std::max(0, cx - 1); nx <= std::min(cols_ - 1, cx + 1); ++nx) {
                    int other_idx = cell_heads_[static_cast<std::size_t>(ny * cols_ + nx)];
                    while (other_idx != -1) {
                        const auto j = static_cast<std::size_t>(other_idx);
                        if (j != i) {
                            const float dx = z.x - zombies_[j].x;
                            const float dy = z.y - zombies_[j].y;
                            const float d2 = dx * dx + dy * dy;
                            if (d2 < sep_sq) {
                                if (d2 > 1e-4f) {
                                    const float d = std::sqrt(d2);
                                    const float strength = (kSeparationDist - d) / kSeparationDist;
                                    push_x += (dx / d) * strength * 140.0f;
                                    push_y += (dy / d) * strength * 140.0f;
                                } else {
                                    // Deterministic tie-breaker when two zombies share exact coordinates.
                                    const float angle = static_cast<float>((i * 73 + j * 31) % 360) * 0.0174533f;
                                    push_x += std::cos(angle) * 90.0f;
                                    push_y += std::sin(angle) * 90.0f;
                                }
                            }
                        }
                        other_idx = next_in_cell_[j];
                    }
                }
            }

            z.x += (move_x + push_x + z.vx) * dt;
            z.y += (move_y + push_y + z.vy) * dt;
            z.vx *= damping;
            z.vy *= damping;

            z.x = std::clamp(z.x, bounds_.min_x + kZombieRadius, bounds_.max_x - kZombieRadius);
            z.y = std::clamp(z.y, bounds_.min_y + kZombieRadius, bounds_.max_y - kZombieRadius);
        }
    }

    int apply_knockback(float cx, float cy, float radius, float impulse, float damage = 0.0f) {
        if (radius <= 0.0f || zombies_.empty()) return 0;

        rebuild_grid();

        const int min_cx = std::max(0, cell_col(cx - radius));
        const int max_cx = std::min(cols_ - 1, cell_col(cx + radius));
        const int min_cy = std::max(0, cell_row(cy - radius));
        const int max_cy = std::min(rows_ - 1, cell_row(cy + radius));
        const float r2 = radius * radius;
        int affected = 0;

        for (int gy = min_cy; gy <= max_cy; ++gy) {
            for (int gx = min_cx; gx <= max_cx; ++gx) {
                int idx = cell_heads_[static_cast<std::size_t>(gy * cols_ + gx)];
                while (idx != -1) {
                    Zombie& z = zombies_[static_cast<std::size_t>(idx)];
                    const float dx = z.x - cx;
                    const float dy = z.y - cy;
                    const float d2 = dx * dx + dy * dy;
                    if (d2 <= r2) {
                        const float d = std::sqrt(d2);
                        const float falloff = 1.0f - (d / radius) * 0.5f;
                        const float nx = (d > 1e-4f) ? (dx / d) : 1.0f;
                        const float ny = (d > 1e-4f) ? (dy / d) : 0.0f;
                        z.vx += nx * impulse * falloff;
                        z.vy += ny * impulse * falloff;
                        if (damage > 0.0f) {
                            z.hp = std::max(0.0f, z.hp - damage);
                        }
                        ++affected;
                    }
                    idx = next_in_cell_[static_cast<std::size_t>(idx)];
                }
            }
        }
        return affected;
    }

    std::size_t alive_count() const {
        std::size_t count = 0;
        for (const auto& z : zombies_) {
            if (z.alive()) ++count;
        }
        return count;
    }

    const std::vector<Zombie>& zombies() const { return zombies_; }
    const WorldBounds& bounds() const { return bounds_; }
    int cols() const { return cols_; }
    int rows() const { return rows_; }

private:
    int cell_col(float x) const {
        const int c = static_cast<int>((x - bounds_.min_x) / kCellSize);
        return std::clamp(c, 0, cols_ - 1);
    }

    int cell_row(float y) const {
        const int r = static_cast<int>((y - bounds_.min_y) / kCellSize);
        return std::clamp(r, 0, rows_ - 1);
    }

    int cell_index(float x, float y) const {
        return cell_row(y) * cols_ + cell_col(x);
    }

    WorldBounds bounds_;
    int cols_ = 1;
    int rows_ = 1;
    std::vector<Zombie> zombies_;
    std::vector<int> cell_heads_;
    std::vector<int> next_in_cell_;
};

}  // namespace mall
