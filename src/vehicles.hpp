#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace mall {

enum class VehicleId {
    ShoppingCart = 0,
    LawnMower,
    MaintenanceCart,
    Slicecycle
};

struct VehicleColor {
    uint8_t r = 255;
    uint8_t g = 255;
    uint8_t b = 255;
};

struct VehicleDef {
    VehicleId id = VehicleId::ShoppingCart;
    const char* name = "SHOPPING CART";
    float speed = 350.0f;
    float radius = 20.0f;
    float ram_damage = 85.0f;
    float ram_reach_bonus = 12.0f;
    float ram_knockback = 560.0f;
    int max_durability = 45;
    float damage_reduction = 0.50f;
    bool has_side_blades = false;
    VehicleColor color{203, 213, 225};
};

inline const std::array<VehicleDef, 4>& all_vehicle_defs() {
    static const std::array<VehicleDef, 4> kVehicles{{
        {VehicleId::ShoppingCart,    "SHOPPING CART", 350.0f, 20.0f,  85.0f, 12.0f, 560.0f, 45, 0.50f, false, {203, 213, 225}},
        {VehicleId::LawnMower,       "LAWN MOWER",    330.0f, 19.0f, 170.0f, 16.0f, 460.0f, 55, 0.65f, false, { 34, 197,  94}},
        {VehicleId::MaintenanceCart, "MAINT CART",    430.0f, 25.0f, 140.0f, 14.0f, 760.0f, 90, 0.80f, false, {250, 204,  21}},
        {VehicleId::Slicecycle,      "SLICECYCLE",    495.0f, 20.0f, 240.0f, 26.0f, 660.0f, 80, 0.75f, true,  {239,  68,  68}},
    }};
    return kVehicles;
}

inline const VehicleDef& get_vehicle_def(VehicleId id) {
    const auto& defs = all_vehicle_defs();
    const auto idx = static_cast<std::size_t>(id);
    return (idx < defs.size()) ? defs[idx] : defs[0];
}

struct WorldVehicle {
    VehicleId id = VehicleId::ShoppingCart;
    float x = 0.0f;
    float y = 0.0f;
    int durability = 45;
    int max_durability = 45;
    float facing_x = 1.0f;
    float facing_y = 0.0f;
    bool destroyed = false;

    static WorldVehicle spawn(VehicleId id, float x, float y) {
        const VehicleDef& def = get_vehicle_def(id);
        return WorldVehicle{id, x, y, def.max_durability, def.max_durability, 1.0f, 0.0f, false};
    }

    float durability_ratio() const {
        if (max_durability <= 0) {
            return 0.0f;
        }
        const float ratio = static_cast<float>(durability) / static_cast<float>(max_durability);
        return (ratio < 0.0f) ? 0.0f : ((ratio > 1.0f) ? 1.0f : ratio);
    }
};

} // namespace mall
