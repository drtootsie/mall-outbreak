#pragma once

#include "horde_sim.hpp"
#include "mall_map.hpp"
#include "survivors.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

namespace mall {

enum class PhotoGenre {
    None = 0,
    Horror,
    Drama,
    Outtake,
    Brutality,
    Sticker
};

struct PPStickerTarget {
    int id = 0;
    WingId wing = WingId::EntrancePlaza;
    float x = 0.0f;
    float y = 0.0f;
    const char* label = "";
    int bonus_pp = 1500;
    bool collected = false;
};

struct PhotoConfig {
    float range = 290.0f;
    float cos_half_angle = 0.52f;
    float shutter_cooldown = 0.85f;
    float flash_duration = 0.22f;
    float banner_duration = 2.6f;
};

struct PhotoShotResult {
    bool snapped = false;
    int total_pp = 0;
    int horror_pp = 0;
    int drama_pp = 0;
    int outtake_pp = 0;
    int brutality_pp = 0;
    int sticker_pp = 0;
    int zombies_in_frame = 0;
    int red_eyed_in_frame = 0;
    int action_zombies_in_frame = 0;
    int survivors_in_frame = 0;
    int injured_survivors_in_frame = 0;
    int stickers_newly_collected = 0;
    PhotoGenre primary_genre = PhotoGenre::None;
    const char* grade_label = "NO SUBJECT";
    std::string summary;
};

inline const char* photo_genre_label(PhotoGenre genre) {
    switch (genre) {
        case PhotoGenre::None:      return "NONE";
        case PhotoGenre::Horror:    return "HORROR";
        case PhotoGenre::Drama:     return "DRAMA";
        case PhotoGenre::Outtake:   return "OUTTAKE";
        case PhotoGenre::Brutality: return "BRUTALITY";
        case PhotoGenre::Sticker:   return "PP STICKER";
    }
    return "NONE";
}

/**
 * @brief Dead Rising-style Photography & PP Sticker scoring system.
 *
 * Evaluates subjects inside the player's camera cone (zombies, red-eyed night
 * horrors, mid-attack brutality, survivors, vehicles/blenders, and hidden
 * mall-wide PP Stickers) and awards Prestige Points (PP).
 */
class PhotographySystem {
public:
    explicit PhotographySystem(PhotoConfig config = PhotoConfig{}) : config_(config) {
        reset_default_stickers();
    }

    void reset_default_stickers() {
        stickers_ = {
            {1,  WingId::EntrancePlaza,      640.0f, 120.0f, "CLOCK TOWER",    1500, false},
            {2,  WingId::EntrancePlaza,      340.0f, 360.0f, "PLAZA FOUNTAIN", 1500, false},
            {3,  WingId::FoodCourt,          640.0f, 110.0f, "NEON FOOD SIGN", 1500, false},
            {4,  WingId::HardwareStore,      960.0f, 190.0f, "CHAINSAW RACK",  1500, false},
            {5,  WingId::SportingGoods,      640.0f, 140.0f, "TROPHY CASE",    1500, false},
            {6,  WingId::ToyPlaza,           640.0f, 360.0f, "SERVBOT STATUE", 1500, false},
            {7,  WingId::ToyPlaza,           980.0f, 220.0f, "MEGA ROBOT",     1500, false},
            {8,  WingId::SecurityRoom,       640.0f, 140.0f, "MONITOR BANK",   1500, false},
            {9,  WingId::RooftopHelipad,     640.0f, 360.0f, "CHOPPER PAD",    1500, false},
            {10, WingId::MaintenanceTunnels, 640.0f, 160.0f, "BIOHAZARD DOOR", 1500, false}
        };
        shots_taken_ = 0;
        total_photo_pp_ = 0;
        best_shot_pp_ = 0;
        cooldown_timer_ = 0.0f;
        flash_timer_ = 0.0f;
        banner_timer_ = 0.0f;
        last_shot_ = PhotoShotResult{};
    }

    void step(float dt) {
        if (dt <= 0.0f) {
            return;
        }
        cooldown_timer_ = std::max(0.0f, cooldown_timer_ - dt);
        flash_timer_ = std::max(0.0f, flash_timer_ - dt);
        banner_timer_ = std::max(0.0f, banner_timer_ - dt);
    }

    bool is_in_frame(float ox, float oy, float fx, float fy, float tx, float ty) const {
        const float dx = tx - ox;
        const float dy = ty - oy;
        const float dist_sq = dx * dx + dy * dy;
        if (dist_sq > config_.range * config_.range) {
            return false;
        }
        if (dist_sq <= 1.0f) {
            return true;
        }
        const float f_len = std::hypot(fx, fy);
        const float nfx = (f_len > 1e-4f) ? (fx / f_len) : 1.0f;
        const float nfy = (f_len > 1e-4f) ? (fy / f_len) : 0.0f;
        const float inv_dist = 1.0f / std::sqrt(dist_sq);
        const float dot = (dx * inv_dist) * nfx + (dy * inv_dist) * nfy;
        return dot >= config_.cos_half_angle;
    }

    PhotoShotResult snap(const HordeSim& sim, const WingState& wing, const EscortManager& escorts) {
        if (cooldown_timer_ > 0.0f) {
            return PhotoShotResult{};
        }

        const Survivor& s = sim.survivor();
        PhotoShotResult res;
        res.snapped = true;

        // 1. Horror: Zombies, night red-eyed zombies, and horde density
        for (const Zombie& z : sim.zombies()) {
            if (!is_in_frame(s.x, s.y, s.facing_x, s.facing_y, z.x, z.y)) {
                continue;
            }
            ++res.zombies_in_frame;
            if (z.red_eyed) {
                ++res.red_eyed_in_frame;
            }
            if (z.hit_flash_timer > 0.0f || std::hypot(z.vx, z.vy) > 45.0f) {
                ++res.action_zombies_in_frame;
            }
        }
        if (res.zombies_in_frame > 0) {
            res.horror_pp = std::min(res.zombies_in_frame, 35) * 30 + res.red_eyed_in_frame * 40;
            if (res.zombies_in_frame >= 25) {
                res.horror_pp += 500;
            } else if (res.zombies_in_frame >= 12) {
                res.horror_pp += 200;
            }
        }

        // 2. Brutality: Mid-swing / fire-breath action shot hitting zombies
        const bool player_in_action =
            (s.melee_swing_timer > 0.0f) || (sim.juice_buffs().fire_breath_visual_timer > 0.0f);
        if (player_in_action && res.action_zombies_in_frame > 0) {
            res.brutality_pp = 250 + std::min(res.action_zombies_in_frame, 15) * 60;
        }

        // 3. Drama: Survivors in the current wing
        for (const EscortSurvivor& es : escorts.survivors()) {
            if (es.wing != wing.id ||
                es.state == EscortState::Dead ||
                es.state == EscortState::Expired) {
                continue;
            }
            if (!is_in_frame(s.x, s.y, s.facing_x, s.facing_y, es.x, es.y)) {
                continue;
            }
            ++res.survivors_in_frame;
            if (es.injured) {
                ++res.injured_survivors_in_frame;
                res.drama_pp += 550;
            } else if (es.swing_visual_timer > 0.0f) {
                res.drama_pp += 450;
            } else if (es.state == EscortState::Rescued) {
                res.drama_pp += 200;
            } else {
                res.drama_pp += 350;
            }
        }

        // 4. Outtake: Vehicles, blenders, and mall pickups
        if (sim.is_mounted() && res.zombies_in_frame >= 3) {
            res.outtake_pp += 350;
        }
        for (const WorldVehicle& v : wing.vehicles) {
            if (!v.destroyed && v.durability > 0 &&
                is_in_frame(s.x, s.y, s.facing_x, s.facing_y, v.x, v.y)) {
                res.outtake_pp += 120;
            }
        }
        for (const BlenderStation& bl : wing.blenders) {
            if (is_in_frame(s.x, s.y, s.facing_x, s.facing_y, bl.x, bl.y)) {
                res.outtake_pp += 120;
            }
        }
        int pickup_bonus = 0;
        for (const WorldWeaponPickup& wp : wing.pickups) {
            if (!wp.collected && is_in_frame(s.x, s.y, s.facing_x, s.facing_y, wp.x, wp.y)) {
                pickup_bonus += 50;
            }
        }
        for (const WorldFoodPickup& fp : wing.food_pickups) {
            if (!fp.collected && is_in_frame(s.x, s.y, s.facing_x, s.facing_y, fp.x, fp.y)) {
                pickup_bonus += 50;
            }
        }
        res.outtake_pp += std::min(pickup_bonus, 250);

        // 5. PP Stickers: Hidden one-time bonus targets per wing
        for (PPStickerTarget& st : stickers_) {
            if (st.wing == wing.id && !st.collected &&
                is_in_frame(s.x, s.y, s.facing_x, s.facing_y, st.x, st.y)) {
                st.collected = true;
                res.sticker_pp += st.bonus_pp;
                ++res.stickers_newly_collected;
            }
        }

        res.total_pp = res.horror_pp + res.drama_pp + res.outtake_pp + res.brutality_pp + res.sticker_pp;

        if (res.sticker_pp > 0) {
            res.primary_genre = PhotoGenre::Sticker;
        } else {
            int best_cat = 0;
            if (res.brutality_pp > best_cat) {
                best_cat = res.brutality_pp;
                res.primary_genre = PhotoGenre::Brutality;
            }
            if (res.drama_pp > best_cat) {
                best_cat = res.drama_pp;
                res.primary_genre = PhotoGenre::Drama;
            }
            if (res.horror_pp > best_cat) {
                best_cat = res.horror_pp;
                res.primary_genre = PhotoGenre::Horror;
            }
            if (res.outtake_pp > best_cat) {
                res.primary_genre = PhotoGenre::Outtake;
            }
        }

        if (res.total_pp >= 2500) {
            res.grade_label = "MASTER SHOT!";
        } else if (res.total_pp >= 1200) {
            res.grade_label = "FANTASTIC!";
        } else if (res.total_pp >= 600) {
            res.grade_label = "GREAT";
        } else if (res.total_pp >= 200) {
            res.grade_label = "GOOD";
        } else if (res.total_pp > 0) {
            res.grade_label = "NICE";
        } else {
            res.grade_label = "NO SUBJECT";
        }

        if (res.total_pp > 0) {
            res.summary = std::string(res.grade_label) + " +" + std::to_string(res.total_pp) +
                          " PP [" + photo_genre_label(res.primary_genre) + "]";
        } else {
            res.summary = "NO SUBJECT IN FRAME!";
        }

        cooldown_timer_ = config_.shutter_cooldown;
        flash_timer_ = config_.flash_duration;
        banner_timer_ = config_.banner_duration;
        ++shots_taken_;
        total_photo_pp_ += res.total_pp;
        best_shot_pp_ = std::max(best_shot_pp_, res.total_pp);
        last_shot_ = res;
        return res;
    }

    const std::vector<PPStickerTarget>& stickers() const { return stickers_; }
    std::size_t total_sticker_count() const { return stickers_.size(); }
    std::size_t collected_sticker_count() const {
        std::size_t count = 0;
        for (const PPStickerTarget& st : stickers_) {
            if (st.collected) {
                ++count;
            }
        }
        return count;
    }

    int shots_taken() const { return shots_taken_; }
    int total_photo_pp() const { return total_photo_pp_; }
    int best_shot_pp() const { return best_shot_pp_; }
    float cooldown_timer() const { return cooldown_timer_; }
    float flash_timer() const { return flash_timer_; }
    float banner_timer() const { return banner_timer_; }
    const PhotoShotResult& last_shot() const { return last_shot_; }
    const PhotoConfig& config() const { return config_; }

private:
    PhotoConfig config_{};
    std::vector<PPStickerTarget> stickers_;
    int shots_taken_ = 0;
    int total_photo_pp_ = 0;
    int best_shot_pp_ = 0;
    float cooldown_timer_ = 0.0f;
    float flash_timer_ = 0.0f;
    float banner_timer_ = 0.0f;
    PhotoShotResult last_shot_{};
};

} // namespace mall
