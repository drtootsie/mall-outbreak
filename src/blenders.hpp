#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace mall {

enum class FoodId {
    Coffee = 0,
    EnergyDrink,
    Burger,
    HotSauce,
    OrangeJuice,
    Honeycomb,
    ApplePie
};

enum class JuiceId {
    Quickstep = 0,
    Spitfire,
    Nectar
};

struct ConsumableColor {
    uint8_t r = 255;
    uint8_t g = 255;
    uint8_t b = 255;
};

struct FoodDef {
    FoodId id = FoodId::Coffee;
    const char* name = "ESPRESSO";
    float heal_amount = 15.0f;
    ConsumableColor color{120, 53, 15};
};

struct JuiceDef {
    JuiceId id = JuiceId::Quickstep;
    const char* name = "QUICKSTEP";
    float heal_amount = 25.0f;
    float duration = 25.0f;
    float speed_multiplier = 1.55f;
    bool grants_fire_breath = false;
    int queen_bee_count = 0;
    ConsumableColor color{56, 189, 248};
};

struct JuiceRecipe {
    FoodId ingredient_a;
    FoodId ingredient_b;
    JuiceId result;
    const char* name;
};

inline const std::array<FoodDef, 7>& all_food_defs() {
    static const std::array<FoodDef, 7> kFoods{{
        {FoodId::Coffee,      "ESPRESSO",     15.0f, {146,  64,  14}},
        {FoodId::EnergyDrink, "ENERGY SODA",  20.0f, { 34, 211, 238}},
        {FoodId::Burger,      "MEGA BURGER",  40.0f, {217, 119,   6}},
        {FoodId::HotSauce,    "HOT SAUCE",    10.0f, {239,  68,  68}},
        {FoodId::OrangeJuice, "ORANGE JUICE", 25.0f, {249, 115,  22}},
        {FoodId::Honeycomb,   "HONEYCOMB",    30.0f, {250, 204,  21}},
        {FoodId::ApplePie,    "APPLE PIE",    35.0f, {245, 158,  11}},
    }};
    return kFoods;
}

inline const FoodDef& get_food_def(FoodId id) {
    const auto& defs = all_food_defs();
    const auto idx = static_cast<std::size_t>(id);
    return (idx < defs.size()) ? defs[idx] : defs[0];
}

inline const std::array<JuiceDef, 3>& all_juice_defs() {
    static const std::array<JuiceDef, 3> kJuices{{
        {JuiceId::Quickstep, "QUICKSTEP", 25.0f, 25.0f, 1.55f, false, 0, { 56, 189, 248}},
        {JuiceId::Spitfire,  "SPITFIRE",  25.0f, 25.0f, 1.00f, true,  0, {249, 115,  22}},
        {JuiceId::Nectar,    "NECTAR",    60.0f, 30.0f, 1.00f, false, 3, {250, 204,  21}},
    }};
    return kJuices;
}

inline const JuiceDef& get_juice_def(JuiceId id) {
    const auto& defs = all_juice_defs();
    const auto idx = static_cast<std::size_t>(id);
    return (idx < defs.size()) ? defs[idx] : defs[0];
}

inline const std::array<JuiceRecipe, 6>& juice_recipes() {
    static const std::array<JuiceRecipe, 6> kRecipes{{
        {FoodId::Coffee,      FoodId::EnergyDrink, JuiceId::Quickstep, "QUICKSTEP"},
        {FoodId::OrangeJuice, FoodId::EnergyDrink, JuiceId::Quickstep, "QUICKSTEP"},
        {FoodId::Burger,      FoodId::HotSauce,    JuiceId::Spitfire,  "SPITFIRE"},
        {FoodId::ApplePie,    FoodId::HotSauce,    JuiceId::Spitfire,  "SPITFIRE"},
        {FoodId::OrangeJuice, FoodId::Honeycomb,   JuiceId::Nectar,    "NECTAR"},
        {FoodId::Coffee,      FoodId::Honeycomb,   JuiceId::Nectar,    "NECTAR"},
    }};
    return kRecipes;
}

inline std::optional<JuiceRecipe> find_juice_recipe(FoodId a, FoodId b) {
    for (const JuiceRecipe& r : juice_recipes()) {
        if ((r.ingredient_a == a && r.ingredient_b == b) ||
            (r.ingredient_a == b && r.ingredient_b == a)) {
            return r;
        }
    }
    return std::nullopt;
}

struct FoodCourtStall {
    const char* name = "FOOD STALL";
    FoodId food = FoodId::Coffee;
    float x = 0.0f;
    float y = 0.0f;
    int stock = 6;
    int max_stock = 6;
    float restock_timer = 0.0f;
    float restock_interval = 18.0f;

    static FoodCourtStall create(const char* name, FoodId food, float x, float y, int stock = 6) {
        return FoodCourtStall{name, food, x, y, stock, stock, 0.0f, 18.0f};
    }

    bool has_stock() const { return stock > 0; }

    std::optional<FoodId> take_one() {
        if (stock <= 0) {
            return std::nullopt;
        }
        --stock;
        if (stock < max_stock && restock_timer <= 0.0f) {
            restock_timer = restock_interval;
        }
        return food;
    }

    void update(float dt) {
        if (stock >= max_stock || dt <= 0.0f) {
            return;
        }
        restock_timer -= dt;
        while (restock_timer <= 0.0f && stock < max_stock) {
            ++stock;
            restock_timer += restock_interval;
        }
        if (stock >= max_stock) {
            restock_timer = 0.0f;
        }
    }
};

struct BlenderStation {
    float x = 0.0f;
    float y = 0.0f;
    const char* label = "BLENDER";
};

struct WorldFoodPickup {
    FoodId id = FoodId::OrangeJuice;
    float x = 0.0f;
    float y = 0.0f;
    bool collected = false;

    static WorldFoodPickup spawn(FoodId id, float x, float y) {
        return WorldFoodPickup{id, x, y, false};
    }
};

struct ConsumableSlot {
    bool is_juice = false;
    FoodId food = FoodId::Coffee;
    JuiceId juice = JuiceId::Quickstep;

    static ConsumableSlot from_food(FoodId f) {
        return ConsumableSlot{false, f, JuiceId::Quickstep};
    }

    static ConsumableSlot from_juice(JuiceId j) {
        return ConsumableSlot{true, FoodId::Coffee, j};
    }

    const char* name() const {
        return is_juice ? get_juice_def(juice).name : get_food_def(food).name;
    }

    ConsumableColor color() const {
        return is_juice ? get_juice_def(juice).color : get_food_def(food).color;
    }
};

struct BlendablePair {
    std::size_t slot_a = 0;
    std::size_t slot_b = 0;
    JuiceRecipe recipe;
};

/**
 * @brief 4-slot food & mixed-juice belt with Food Court blender crafting.
 */
class FoodInventory {
public:
    static constexpr std::size_t kMaxSlots = 4;

    bool add_food(FoodId id) {
        if (slots_.size() >= kMaxSlots) {
            return false;
        }
        slots_.push_back(ConsumableSlot::from_food(id));
        active_slot_ = slots_.size() - 1;
        return true;
    }

    bool add_juice(JuiceId id) {
        if (slots_.size() >= kMaxSlots) {
            return false;
        }
        slots_.push_back(ConsumableSlot::from_juice(id));
        active_slot_ = slots_.size() - 1;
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

    std::optional<ConsumableSlot> active_item() const {
        if (slots_.empty()) {
            return std::nullopt;
        }
        return slots_[active_slot_];
    }

    std::optional<ConsumableSlot> consume_active() {
        if (slots_.empty()) {
            return std::nullopt;
        }
        const ConsumableSlot item = slots_[active_slot_];
        slots_.erase(slots_.begin() + static_cast<std::ptrdiff_t>(active_slot_));
        if (active_slot_ >= slots_.size() && !slots_.empty()) {
            active_slot_ = slots_.size() - 1;
        } else if (slots_.empty()) {
            active_slot_ = 0;
        }
        return item;
    }

    std::optional<BlendablePair> find_blendable_pair() const {
        for (std::size_t i = 0; i < slots_.size(); ++i) {
            if (slots_[i].is_juice) {
                continue;
            }
            for (std::size_t j = i + 1; j < slots_.size(); ++j) {
                if (slots_[j].is_juice) {
                    continue;
                }
                if (const auto recipe = find_juice_recipe(slots_[i].food, slots_[j].food)) {
                    return BlendablePair{i, j, *recipe};
                }
            }
        }
        return std::nullopt;
    }

    std::optional<JuiceId> blend_at_blender() {
        const auto pair = find_blendable_pair();
        if (!pair.has_value()) {
            return std::nullopt;
        }
        const std::size_t hi = std::max(pair->slot_a, pair->slot_b);
        const std::size_t lo = std::min(pair->slot_a, pair->slot_b);
        slots_.erase(slots_.begin() + static_cast<std::ptrdiff_t>(hi));
        slots_.erase(slots_.begin() + static_cast<std::ptrdiff_t>(lo));

        slots_.push_back(ConsumableSlot::from_juice(pair->recipe.result));
        active_slot_ = slots_.size() - 1;
        return pair->recipe.result;
    }

    const std::vector<ConsumableSlot>& slots() const { return slots_; }
    std::size_t active_slot() const { return active_slot_; }
    bool select_slot(std::size_t idx) {
        if (idx >= slots_.size()) {
            return false;
        }
        active_slot_ = idx;
        return true;
    }
    bool empty() const { return slots_.empty(); }
    bool is_full() const { return slots_.size() >= kMaxSlots; }

private:
    std::vector<ConsumableSlot> slots_;
    std::size_t active_slot_ = 0;
};

} // namespace mall
