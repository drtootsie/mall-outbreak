#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace mall {

enum class WeaponId {
    Fists = 0,
    // Anything-Is-a-Weapon Pickups
    BaseballBat,
    Chainsaw,
    Lawnmower,
    Guitar,
    PropaneTank,
    TrafficCone,
    BowlingBall,
    // Component Pickups
    KayakPaddle,
    Battery,
    Leafblower,
    TikiTorch,
    BoxingGloves,
    BowieKnife,
    Pitchfork,
    Shotgun,
    // Workbench Combo Weapons
    PaddleSaw,
    ElectrifiedBat,
    FlamingLeafblower,
    KnifeGloves,
    Boomstick
};

struct WeaponColor {
    uint8_t r = 255;
    uint8_t g = 255;
    uint8_t b = 255;
};

struct WeaponDef {
    WeaponId id = WeaponId::Fists;
    const char* name = "FISTS";
    float damage = 50.0f;
    float range = 78.0f;
    float cos_half_angle = 0.35f;
    float knockback = 420.0f;
    float cooldown = 0.28f;
    int max_durability = 0; // 0 = infinite
    bool is_combo = false;
    WeaponColor color{226, 232, 240};
};

struct ComboRecipe {
    WeaponId ingredient_a;
    WeaponId ingredient_b;
    WeaponId result;
    const char* card_name;
};

inline const std::array<WeaponDef, 21>& all_weapon_defs() {
    static const std::array<WeaponDef, 21> kDefs{{
        {WeaponId::Fists,             "FISTS",              50.0f,  74.0f,  0.35f, 400.0f, 0.28f,  0, false, {226, 232, 240}},
        {WeaponId::BaseballBat,       "BASEBALL BAT",       85.0f,  92.0f,  0.25f, 520.0f, 0.30f, 24, false, {217, 119,  6}},
        {WeaponId::Chainsaw,          "CHAINSAW",          140.0f,  88.0f,  0.30f, 360.0f, 0.20f, 30, false, {239,  68,  68}},
        {WeaponId::Lawnmower,         "LAWNMOWER",         130.0f,  96.0f, -0.10f, 580.0f, 0.34f, 22, false, { 34, 197,  94}},
        {WeaponId::Guitar,            "GUITAR",             75.0f,  90.0f,  0.20f, 560.0f, 0.32f, 16, false, {245, 158,  11}},
        {WeaponId::PropaneTank,       "PROPANE TANK",      180.0f, 115.0f, -0.50f, 750.0f, 0.48f,  6, false, {248, 113, 113}},
        {WeaponId::TrafficCone,       "TRAFFIC CONE",       60.0f,  84.0f,  0.30f, 620.0f, 0.28f, 18, false, {249, 115,  22}},
        {WeaponId::BowlingBall,       "BOWLING BALL",      110.0f, 105.0f,  0.55f, 700.0f, 0.40f, 14, false, { 56, 189, 248}},
        {WeaponId::KayakPaddle,       "KAYAK PADDLE",       70.0f, 102.0f,  0.15f, 480.0f, 0.30f, 20, false, { 14, 165, 233}},
        {WeaponId::Battery,           "BATTERY",            55.0f,  72.0f,  0.40f, 440.0f, 0.26f, 12, false, {250, 204,  21}},
        {WeaponId::Leafblower,        "LEAFBLOWER",         45.0f, 110.0f,  0.25f, 680.0f, 0.24f, 24, false, {163, 230,  53}},
        {WeaponId::TikiTorch,         "TIKI TORCH",         80.0f,  88.0f,  0.30f, 420.0f, 0.28f, 18, false, {251, 146,  60}},
        {WeaponId::BoxingGloves,      "BOXING GLOVES",      65.0f,  76.0f,  0.45f, 540.0f, 0.20f, 26, false, {220,  38,  38}},
        {WeaponId::BowieKnife,        "BOWIE KNIFE",        95.0f,  78.0f,  0.50f, 320.0f, 0.18f, 28, false, {148, 163, 184}},
        {WeaponId::Pitchfork,         "PITCHFORK",          90.0f, 108.0f,  0.45f, 500.0f, 0.30f, 22, false, {180,  83,   9}},
        {WeaponId::Shotgun,           "SHOTGUN",           160.0f, 140.0f,  0.55f, 650.0f, 0.42f, 16, false, {100, 116, 139}},
        {WeaponId::PaddleSaw,         "PADDLE SAW",        210.0f, 118.0f, -0.25f, 640.0f, 0.22f, 45, true,  {250, 204,  21}},
        {WeaponId::ElectrifiedBat,    "ELECTRIFIED BAT",   175.0f, 102.0f,  0.15f, 720.0f, 0.24f, 40, true,  { 56, 189, 248}},
        {WeaponId::FlamingLeafblower, "FLAMING LEAFBLOWER",155.0f, 132.0f,  0.10f, 620.0f, 0.20f, 42, true,  {249, 115,  22}},
        {WeaponId::KnifeGloves,       "KNIFE GLOVES",      165.0f,  86.0f,  0.30f, 480.0f, 0.14f, 48, true,  {244,  63,  94}},
        {WeaponId::Boomstick,         "BOOMSTICK",         240.0f, 145.0f,  0.35f, 820.0f, 0.32f, 36, true,  {168,  85, 247}},
    }};
    return kDefs;
}

inline const WeaponDef& get_weapon_def(WeaponId id) {
    const auto& defs = all_weapon_defs();
    const auto idx = static_cast<std::size_t>(id);
    if (idx < defs.size()) {
        return defs[idx];
    }
    return defs[0];
}

inline const std::array<ComboRecipe, 5>& combo_recipes() {
    static const std::array<ComboRecipe, 5> kRecipes{{
        {WeaponId::KayakPaddle,  WeaponId::Chainsaw,   WeaponId::PaddleSaw,         "PADDLE SAW"},
        {WeaponId::BaseballBat,  WeaponId::Battery,    WeaponId::ElectrifiedBat,    "ELECTRIFIED BAT"},
        {WeaponId::Leafblower,   WeaponId::TikiTorch,  WeaponId::FlamingLeafblower, "FLAMING LEAFBLOWER"},
        {WeaponId::BoxingGloves, WeaponId::BowieKnife, WeaponId::KnifeGloves,       "KNIFE GLOVES"},
        {WeaponId::Pitchfork,    WeaponId::Shotgun,    WeaponId::Boomstick,         "BOOMSTICK"},
    }};
    return kRecipes;
}

inline std::optional<ComboRecipe> find_combo_recipe(WeaponId a, WeaponId b) {
    for (const ComboRecipe& r : combo_recipes()) {
        if ((r.ingredient_a == a && r.ingredient_b == b) ||
            (r.ingredient_a == b && r.ingredient_b == a)) {
            return r;
        }
    }
    return std::nullopt;
}

struct WeaponInstance {
    WeaponId id = WeaponId::Fists;
    int durability = 0;
    int max_durability = 0;

    static WeaponInstance create(WeaponId id) {
        const WeaponDef& def = get_weapon_def(id);
        return WeaponInstance{id, def.max_durability, def.max_durability};
    }

    bool is_infinite() const { return max_durability <= 0; }
    bool is_broken() const { return !is_infinite() && durability <= 0; }

    float durability_ratio() const {
        if (is_infinite()) {
            return 1.0f;
        }
        return std::clamp(static_cast<float>(durability) / static_cast<float>(max_durability), 0.0f, 1.0f);
    }

    bool consume(int amount = 1) {
        if (is_infinite() || amount <= 0) {
            return false;
        }
        durability = std::max(0, durability - amount);
        return durability == 0;
    }
};

struct WorldWeaponPickup {
    WeaponId id = WeaponId::BaseballBat;
    float x = 0.0f;
    float y = 0.0f;
    int durability = 0;
    int max_durability = 0;
    bool collected = false;

    static WorldWeaponPickup spawn(WeaponId id, float x, float y) {
        const WeaponDef& def = get_weapon_def(id);
        return WorldWeaponPickup{id, x, y, def.max_durability, def.max_durability, false};
    }
};

struct CraftablePair {
    std::size_t slot_a = 0;
    std::size_t slot_b = 0;
    ComboRecipe recipe;
};

/**
 * @brief 4-slot survivor weapon inventory with durability tracking and workbench combo crafting.
 */
class WeaponInventory {
public:
    static constexpr std::size_t kMaxSlots = 4;

    bool add_or_swap(const WeaponInstance& item, std::optional<WeaponInstance>* dropped_out = nullptr) {
        if (item.id == WeaponId::Fists || item.is_broken()) {
            return false;
        }
        if (slots_.size() < kMaxSlots) {
            slots_.push_back(item);
            active_slot_ = slots_.size() - 1;
            return true;
        }
        if (dropped_out) {
            *dropped_out = slots_[active_slot_];
        }
        slots_[active_slot_] = item;
        return true;
    }

    void cycle(int direction = 1) {
        if (slots_.empty()) {
            active_slot_ = 0;
            return;
        }
        const std::ptrdiff_t n = static_cast<std::ptrdiff_t>(slots_.size());
        const std::ptrdiff_t step = (direction >= 0) ? 1 : -1;
        const std::ptrdiff_t cur = static_cast<std::ptrdiff_t>(active_slot_);
        active_slot_ = static_cast<std::size_t>(((cur + step) % n + n) % n);
    }

    WeaponInstance equipped() const {
        if (slots_.empty()) {
            return WeaponInstance::create(WeaponId::Fists);
        }
        return slots_[active_slot_];
    }

    const WeaponDef& equipped_def() const {
        return get_weapon_def(equipped().id);
    }

    bool consume_equipped_durability(int amount = 1) {
        if (slots_.empty()) {
            return false;
        }
        WeaponInstance& cur = slots_[active_slot_];
        const bool broke = cur.consume(amount);
        if (broke) {
            slots_.erase(slots_.begin() + static_cast<std::ptrdiff_t>(active_slot_));
            if (active_slot_ >= slots_.size() && !slots_.empty()) {
                active_slot_ = slots_.size() - 1;
            } else if (slots_.empty()) {
                active_slot_ = 0;
            }
        }
        return broke;
    }

    std::optional<CraftablePair> find_craftable_pair() const {
        for (std::size_t i = 0; i < slots_.size(); ++i) {
            for (std::size_t j = i + 1; j < slots_.size(); ++j) {
                const auto recipe = find_combo_recipe(slots_[i].id, slots_[j].id);
                if (recipe.has_value()) {
                    return CraftablePair{i, j, *recipe};
                }
            }
        }
        return std::nullopt;
    }

    std::optional<WeaponId> craft_at_workbench() {
        const auto pair = find_craftable_pair();
        if (!pair.has_value()) {
            return std::nullopt;
        }
        // Erase higher index first so lower index stays valid.
        const std::size_t hi = std::max(pair->slot_a, pair->slot_b);
        const std::size_t lo = std::min(pair->slot_a, pair->slot_b);
        slots_.erase(slots_.begin() + static_cast<std::ptrdiff_t>(hi));
        slots_.erase(slots_.begin() + static_cast<std::ptrdiff_t>(lo));

        slots_.push_back(WeaponInstance::create(pair->recipe.result));
        active_slot_ = slots_.size() - 1;
        return pair->recipe.result;
    }

    const std::vector<WeaponInstance>& slots() const { return slots_; }
    std::size_t active_slot() const { return active_slot_; }
    bool empty() const { return slots_.empty(); }

private:
    std::vector<WeaponInstance> slots_;
    std::size_t active_slot_ = 0;
};

} // namespace mall
