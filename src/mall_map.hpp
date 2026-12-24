#pragma once

#include "blenders.hpp"
#include "horde_sim.hpp"
#include "vehicles.hpp"
#include "weapons.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace mall {

enum class WingId {
    EntrancePlaza = 0,
    FoodCourt,
    HardwareStore,
    SportingGoods,
    ToyPlaza,
    SecurityRoom,
    RooftopHelipad,
    MaintenanceTunnels
};

enum class PortalKind {
    Standard = 0,
    MaintenanceTunnel,
    BathroomShortcut
};

struct RgbColor {
    uint8_t r = 42;
    uint8_t g = 34;
    uint8_t b = 40;
};

struct ZonePortal {
    float x = 0.0f;
    float y = 0.0f;
    float radius = 26.0f;
    WingId target_wing = WingId::EntrancePlaza;
    float arrival_x = 640.0f;
    float arrival_y = 360.0f;
    const char* label = "";
    PortalKind kind = PortalKind::Standard;
};

struct WingState {
    WingId id = WingId::EntrancePlaza;
    const char* name = "ENTRANCE PLAZA";
    const char* short_label = "PLAZA";
    RgbColor floor_day{42, 34, 40};
    RgbColor floor_night{32, 20, 28};
    bool has_workbench = false;
    float workbench_x = 0.0f;
    float workbench_y = 0.0f;
    bool has_safe_house = false;
    float safe_house_x = 640.0f;
    float safe_house_y = 360.0f;
    float safe_house_radius = 84.0f;
    int target_horde_size = 360;
    std::vector<ZonePortal> portals;
    std::vector<WorldWeaponPickup> pickups;
    std::vector<WorldMagazinePickup> magazines;
    std::vector<FoodCourtStall> food_stalls;
    std::vector<BlenderStation> blenders;
    std::vector<WorldFoodPickup> food_pickups;
    std::vector<WorldVehicle> vehicles;
};

/**
 * @brief Multi-wing mall map managing the 8 mall zones (including underground tunnels), portals, workbenches, and pickups.
 */
class MallMap {
public:
    static constexpr std::size_t kWingCount = 8;

    MallMap() { reset_default_layout(); }

    void reset_default_layout() {
        current_wing_ = WingId::EntrancePlaza;
        portal_cooldown_ = 0.0f;

        // 0: Entrance Plaza
        {
            WingState& w = wings_[0];
            w.id = WingId::EntrancePlaza;
            w.name = "ENTRANCE PLAZA";
            w.short_label = "PLAZA";
            w.floor_day = {44, 36, 46};
            w.floor_night = {30, 18, 28};
            w.has_workbench = true;
            w.workbench_x = 200.0f;
            w.workbench_y = 560.0f;
            w.target_horde_size = 360;
            w.portals = {
                {  68.0f, 370.0f, 26.0f, WingId::HardwareStore, 1150.0f, 370.0f, "HARDWARE"},
                {1212.0f, 370.0f, 26.0f, WingId::FoodCourt,      130.0f, 370.0f, "FOOD COURT"},
                { 340.0f,  90.0f, 26.0f, WingId::SportingGoods,  640.0f, 595.0f, "SPORTING"},
                { 940.0f,  90.0f, 26.0f, WingId::ToyPlaza,       640.0f, 595.0f, "TOY PLAZA"},
                { 640.0f, 652.0f, 26.0f, WingId::SecurityRoom,   640.0f, 145.0f, "SECURITY"},
                { 160.0f,  90.0f, 24.0f, WingId::MaintenanceTunnels, 180.0f, 180.0f, "TUNNELS", PortalKind::MaintenanceTunnel},
                {1140.0f, 110.0f, 22.0f, WingId::FoodCourt,          1140.0f, 560.0f, "RESTROOM", PortalKind::BathroomShortcut},
            };
            w.pickups = {
                WorldWeaponPickup::spawn(WeaponId::BaseballBat, 480.0f, 280.0f),
                WorldWeaponPickup::spawn(WeaponId::TrafficCone, 780.0f, 440.0f),
                WorldWeaponPickup::spawn(WeaponId::Guitar,      320.0f, 510.0f),
            };
            w.magazines.clear();
            w.food_stalls.clear();
            w.blenders.clear();
            w.food_pickups = {
                WorldFoodPickup::spawn(FoodId::OrangeJuice, 640.0f, 490.0f),
            };
            w.vehicles = {
                WorldVehicle::spawn(VehicleId::ShoppingCart, 380.0f, 360.0f),
                WorldVehicle::spawn(VehicleId::ShoppingCart, 880.0f, 220.0f),
            };
        }

        // 1: Food Court
        {
            WingState& w = wings_[1];
            w.id = WingId::FoodCourt;
            w.name = "FOOD COURT";
            w.short_label = "FOOD";
            w.floor_day = {52, 40, 34};
            w.floor_night = {36, 22, 20};
            w.has_workbench = false;
            w.target_horde_size = 400;
            w.portals = {
                { 68.0f, 370.0f, 26.0f, WingId::EntrancePlaza, 1150.0f, 370.0f, "PLAZA"},
                {640.0f,  90.0f, 26.0f, WingId::ToyPlaza,      1150.0f, 370.0f, "TOY PLAZA"},
                {1140.0f,  90.0f, 24.0f, WingId::MaintenanceTunnels, 1100.0f, 180.0f, "TUNNELS", PortalKind::MaintenanceTunnel},
                {1140.0f, 610.0f, 22.0f, WingId::EntrancePlaza,      1140.0f, 155.0f, "RESTROOM", PortalKind::BathroomShortcut},
            };
            w.pickups = {
                WorldWeaponPickup::spawn(WeaponId::PropaneTank, 920.0f, 240.0f),
                WorldWeaponPickup::spawn(WeaponId::TikiTorch,   760.0f, 480.0f),
                WorldWeaponPickup::spawn(WeaponId::TrafficCone, 420.0f, 260.0f),
            };
            w.magazines = {
                WorldMagazinePickup::spawn(MagazineId::PyroWeekly, 540.0f, 440.0f),
            };
            w.food_stalls = {
                FoodCourtStall::create("JAVA HUT",    FoodId::Coffee,      220.0f, 190.0f),
                FoodCourtStall::create("FIZZ POP",    FoodId::EnergyDrink, 380.0f, 190.0f),
                FoodCourtStall::create("CHILI GRILL", FoodId::Burger,      540.0f, 190.0f),
                FoodCourtStall::create("SPICE SHACK", FoodId::HotSauce,    740.0f, 190.0f),
                FoodCourtStall::create("CITRUS BAR",  FoodId::OrangeJuice, 900.0f, 190.0f),
                FoodCourtStall::create("HIVE STAND",  FoodId::Honeycomb,  1060.0f, 190.0f),
            };
            w.blenders = {
                {360.0f, 360.0f, "BLENDER"},
                {900.0f, 360.0f, "BLENDER"},
            };
            w.food_pickups = {
                WorldFoodPickup::spawn(FoodId::ApplePie, 640.0f, 520.0f),
            };
            w.vehicles = {
                WorldVehicle::spawn(VehicleId::ShoppingCart, 240.0f, 520.0f),
            };
        }

        // 2: Hardware Store
        {
            WingState& w = wings_[2];
            w.id = WingId::HardwareStore;
            w.name = "HARDWARE STORE";
            w.short_label = "HARDW";
            w.floor_day = {38, 44, 48};
            w.floor_night = {24, 24, 30};
            w.has_workbench = true;
            w.workbench_x = 260.0f;
            w.workbench_y = 220.0f;
            w.target_horde_size = 320;
            w.portals = {
                {1212.0f, 370.0f, 26.0f, WingId::EntrancePlaza, 130.0f, 370.0f, "PLAZA"},
                { 640.0f,  90.0f, 26.0f, WingId::SportingGoods, 130.0f, 370.0f, "SPORTING"},
                { 160.0f,  90.0f, 24.0f, WingId::MaintenanceTunnels, 180.0f, 360.0f, "TUNNELS", PortalKind::MaintenanceTunnel},
                { 140.0f, 610.0f, 22.0f, WingId::SecurityRoom,       140.0f, 560.0f, "RESTROOM", PortalKind::BathroomShortcut},
            };
            w.pickups = {
                WorldWeaponPickup::spawn(WeaponId::Chainsaw,   420.0f, 240.0f),
                WorldWeaponPickup::spawn(WeaponId::Lawnmower,  620.0f, 480.0f),
                WorldWeaponPickup::spawn(WeaponId::Battery,    340.0f, 340.0f),
                WorldWeaponPickup::spawn(WeaponId::Leafblower, 840.0f, 280.0f),
                WorldWeaponPickup::spawn(WeaponId::Pitchfork,  960.0f, 520.0f),
            };
            w.magazines = {
                WorldMagazinePickup::spawn(MagazineId::TeslaAlmanac, 520.0f, 220.0f),
            };
            w.food_stalls.clear();
            w.blenders.clear();
            w.food_pickups = {
                WorldFoodPickup::spawn(FoodId::EnergyDrink, 460.0f, 480.0f),
            };
            w.vehicles = {
                WorldVehicle::spawn(VehicleId::LawnMower, 720.0f, 360.0f),
            };
        }

        // 3: Sporting Goods
        {
            WingState& w = wings_[3];
            w.id = WingId::SportingGoods;
            w.name = "SPORTING GOODS";
            w.short_label = "SPORT";
            w.floor_day = {34, 48, 42};
            w.floor_night = {20, 28, 26};
            w.has_workbench = false;
            w.target_horde_size = 340;
            w.portals = {
                { 640.0f, 652.0f, 26.0f, WingId::EntrancePlaza, 340.0f, 145.0f, "PLAZA"},
                {  68.0f, 370.0f, 26.0f, WingId::HardwareStore, 640.0f, 145.0f, "HARDWARE"},
                {1212.0f, 370.0f, 26.0f, WingId::ToyPlaza,      130.0f, 370.0f, "TOY PLAZA"},
                {1140.0f, 630.0f, 24.0f, WingId::MaintenanceTunnels, 180.0f, 540.0f, "TUNNELS", PortalKind::MaintenanceTunnel},
                { 140.0f, 110.0f, 22.0f, WingId::ToyPlaza,          1140.0f, 155.0f, "RESTROOM", PortalKind::BathroomShortcut},
            };
            w.pickups = {
                WorldWeaponPickup::spawn(WeaponId::BaseballBat,  420.0f, 260.0f),
                WorldWeaponPickup::spawn(WeaponId::KayakPaddle,  760.0f, 240.0f),
                WorldWeaponPickup::spawn(WeaponId::BoxingGloves, 540.0f, 460.0f),
                WorldWeaponPickup::spawn(WeaponId::BowlingBall,  880.0f, 440.0f),
            };
            w.magazines = {
                WorldMagazinePickup::spawn(MagazineId::BladeDigest, 640.0f, 340.0f),
            };
            w.food_stalls.clear();
            w.blenders.clear();
            w.food_pickups = {
                WorldFoodPickup::spawn(FoodId::EnergyDrink, 860.0f, 220.0f),
            };
            w.vehicles = {
                WorldVehicle::spawn(VehicleId::LawnMower, 340.0f, 420.0f),
            };
        }

        // 4: Toy Plaza
        {
            WingState& w = wings_[4];
            w.id = WingId::ToyPlaza;
            w.name = "TOY PLAZA";
            w.short_label = "TOYS";
            w.floor_day = {48, 36, 54};
            w.floor_night = {30, 20, 36};
            w.has_workbench = false;
            w.target_horde_size = 420;
            w.portals = {
                { 640.0f, 652.0f, 26.0f, WingId::EntrancePlaza,  940.0f, 145.0f, "PLAZA"},
                {  68.0f, 370.0f, 26.0f, WingId::SportingGoods, 1150.0f, 370.0f, "SPORTING"},
                {1212.0f, 370.0f, 26.0f, WingId::FoodCourt,      640.0f, 145.0f, "FOOD COURT"},
                { 160.0f, 630.0f, 24.0f, WingId::MaintenanceTunnels, 1100.0f, 540.0f, "TUNNELS", PortalKind::MaintenanceTunnel},
                {1140.0f, 110.0f, 22.0f, WingId::SportingGoods,       140.0f, 155.0f, "RESTROOM", PortalKind::BathroomShortcut},
            };
            w.pickups = {
                WorldWeaponPickup::spawn(WeaponId::Guitar,      520.0f, 300.0f),
                WorldWeaponPickup::spawn(WeaponId::BowlingBall, 760.0f, 360.0f),
                WorldWeaponPickup::spawn(WeaponId::TrafficCone, 360.0f, 480.0f),
            };
            w.magazines.clear();
            w.food_stalls.clear();
            w.blenders.clear();
            w.food_pickups = {
                WorldFoodPickup::spawn(FoodId::Honeycomb, 880.0f, 480.0f),
            };
            w.vehicles = {
                WorldVehicle::spawn(VehicleId::Slicecycle,   640.0f, 360.0f),
                WorldVehicle::spawn(VehicleId::ShoppingCart, 360.0f, 260.0f),
            };
        }

        // 5: Security Room (Safe House)
        {
            WingState& w = wings_[5];
            w.id = WingId::SecurityRoom;
            w.name = "SECURITY ROOM";
            w.short_label = "SECUR";
            w.floor_day = {30, 38, 52};
            w.floor_night = {18, 22, 34};
            w.has_workbench = true;
            w.workbench_x = 240.0f;
            w.workbench_y = 220.0f;
            w.has_safe_house = true;
            w.safe_house_x = 640.0f;
            w.safe_house_y = 360.0f;
            w.safe_house_radius = 84.0f;
            w.target_horde_size = 0;
            w.portals = {
                { 640.0f,  90.0f, 26.0f, WingId::EntrancePlaza,  640.0f, 595.0f, "PLAZA"},
                {1212.0f, 370.0f, 26.0f, WingId::RooftopHelipad, 130.0f, 370.0f, "HELIPAD"},
                {1140.0f, 630.0f, 24.0f, WingId::MaintenanceTunnels, 1100.0f, 360.0f, "TUNNELS", PortalKind::MaintenanceTunnel},
                { 140.0f, 610.0f, 22.0f, WingId::HardwareStore,       140.0f, 560.0f, "RESTROOM", PortalKind::BathroomShortcut},
            };
            w.pickups = {
                WorldWeaponPickup::spawn(WeaponId::Shotgun,    480.0f, 240.0f),
                WorldWeaponPickup::spawn(WeaponId::BowieKnife, 820.0f, 320.0f),
                WorldWeaponPickup::spawn(WeaponId::Battery,    360.0f, 480.0f),
            };
            w.magazines = {
                WorldMagazinePickup::spawn(MagazineId::BallisticsGuide, 640.0f, 440.0f),
            };
            w.food_stalls.clear();
            w.blenders = {
                {360.0f, 220.0f, "BLENDER"},
            };
            w.food_pickups = {
                WorldFoodPickup::spawn(FoodId::Coffee,      420.0f, 380.0f),
                WorldFoodPickup::spawn(FoodId::OrangeJuice, 520.0f, 380.0f),
            };
            w.vehicles = {
                WorldVehicle::spawn(VehicleId::MaintenanceCart, 860.0f, 480.0f),
            };
        }

        // 6: Rooftop Helipad
        {
            WingState& w = wings_[6];
            w.id = WingId::RooftopHelipad;
            w.name = "ROOFTOP HELIPAD";
            w.short_label = "HELIPAD";
            w.floor_day = {38, 42, 46};
            w.floor_night = {20, 22, 26};
            w.has_workbench = false;
            w.target_horde_size = 300;
            w.portals = {
                {68.0f, 370.0f, 26.0f, WingId::SecurityRoom, 1150.0f, 370.0f, "SECURITY"},
            };
            w.pickups = {
                WorldWeaponPickup::spawn(WeaponId::PropaneTank, 900.0f, 220.0f),
                WorldWeaponPickup::spawn(WeaponId::Chainsaw,    900.0f, 500.0f),
            };
            w.magazines.clear();
            w.food_stalls.clear();
            w.blenders.clear();
            w.food_pickups.clear();
            w.vehicles = {
                WorldVehicle::spawn(VehicleId::Slicecycle, 420.0f, 370.0f),
            };
        }

        // 7: Maintenance Tunnels (underground vehicle/cart hub connecting wings)
        {
            WingState& w = wings_[7];
            w.id = WingId::MaintenanceTunnels;
            w.name = "MAINTENANCE TUNNELS";
            w.short_label = "TUNNEL";
            w.floor_day = {28, 32, 36};
            w.floor_night = {18, 20, 24};
            w.has_workbench = true;
            w.workbench_x = 640.0f;
            w.workbench_y = 360.0f;
            w.target_horde_size = 240;
            w.portals = {
                { 120.0f, 180.0f, 24.0f, WingId::EntrancePlaza, 160.0f, 145.0f, "PLAZA",      PortalKind::MaintenanceTunnel},
                {1160.0f, 180.0f, 24.0f, WingId::FoodCourt,     1140.0f, 145.0f, "FOOD COURT", PortalKind::MaintenanceTunnel},
                { 120.0f, 360.0f, 24.0f, WingId::HardwareStore,  160.0f, 145.0f, "HARDWARE",   PortalKind::MaintenanceTunnel},
                {1160.0f, 360.0f, 24.0f, WingId::SecurityRoom,  1140.0f, 580.0f, "SECURITY",   PortalKind::MaintenanceTunnel},
                { 120.0f, 540.0f, 24.0f, WingId::SportingGoods, 1140.0f, 580.0f, "SPORTING",   PortalKind::MaintenanceTunnel},
                {1160.0f, 540.0f, 24.0f, WingId::ToyPlaza,       160.0f, 580.0f, "TOY PLAZA",  PortalKind::MaintenanceTunnel},
            };
            w.pickups = {
                WorldWeaponPickup::spawn(WeaponId::Chainsaw,    440.0f, 260.0f),
                WorldWeaponPickup::spawn(WeaponId::PropaneTank, 840.0f, 260.0f),
                WorldWeaponPickup::spawn(WeaponId::Battery,     440.0f, 460.0f),
            };
            w.magazines = {
                WorldMagazinePickup::spawn(MagazineId::EngineeringManual, 640.0f, 220.0f),
            };
            w.food_stalls.clear();
            w.blenders.clear();
            w.food_pickups.clear();
            w.vehicles = {
                WorldVehicle::spawn(VehicleId::MaintenanceCart, 340.0f, 360.0f),
                WorldVehicle::spawn(VehicleId::MaintenanceCart, 940.0f, 180.0f),
                WorldVehicle::spawn(VehicleId::Slicecycle,      940.0f, 540.0f),
            };
        }
    }

    WingId current_wing_id() const { return current_wing_; }
    void set_current_wing(WingId id) { current_wing_ = id; }
    const WingState& current_wing() const { return wing(current_wing_); }
    WingState& current_wing_mut() { return wing_mut(current_wing_); }

    const WingState& wing(WingId id) const {
        return wings_[static_cast<std::size_t>(id)];
    }

    WingState& wing_mut(WingId id) {
        return wings_[static_cast<std::size_t>(id)];
    }

    const std::array<WingState, kWingCount>& wings() const { return wings_; }

    void update_cooldown(float dt) {
        if (portal_cooldown_ > 0.0f) {
            portal_cooldown_ = std::max(0.0f, portal_cooldown_ - dt);
        }
        for (WingState& w : wings_) {
            for (FoodCourtStall& s : w.food_stalls) {
                s.update(dt);
            }
        }
    }

    const ZonePortal* find_nearby_portal(float x, float y, float extra_radius = 12.0f) const {
        const WingState& w = current_wing();
        for (const ZonePortal& p : w.portals) {
            const float r = p.radius + extra_radius;
            const float dx = x - p.x;
            const float dy = y - p.y;
            if (dx * dx + dy * dy <= r * r) {
                return &p;
            }
        }
        return nullptr;
    }

    bool is_near_workbench(float x, float y, float max_dist = 56.0f) const {
        const WingState& w = current_wing();
        if (!w.has_workbench) {
            return false;
        }
        const float dx = x - w.workbench_x;
        const float dy = y - w.workbench_y;
        return (dx * dx + dy * dy) <= (max_dist * max_dist);
    }

    bool is_in_safe_house(float x, float y) const {
        const WingState& w = current_wing();
        if (!w.has_safe_house) {
            return false;
        }
        const float dx = x - w.safe_house_x;
        const float dy = y - w.safe_house_y;
        return (dx * dx + dy * dy) <= (w.safe_house_radius * w.safe_house_radius);
    }

    WorldWeaponPickup* find_nearby_pickup(float x, float y, float max_dist = 46.0f) {
        return find_nearest(current_wing_mut().pickups, x, y, max_dist,
                            [](const WorldWeaponPickup& p) { return !p.collected; });
    }

    WorldMagazinePickup* find_nearby_magazine(float x, float y, float max_dist = 46.0f) {
        return find_nearest(current_wing_mut().magazines, x, y, max_dist,
                            [](const WorldMagazinePickup& m) { return !m.collected; });
    }

    FoodCourtStall* find_nearby_food_stall(float x, float y, float max_dist = 56.0f) {
        return find_nearest(current_wing_mut().food_stalls, x, y, max_dist,
                            [](const FoodCourtStall& s) { return s.has_stock(); });
    }

    const BlenderStation* find_nearby_blender(float x, float y, float max_dist = 56.0f) const {
        return find_nearest(current_wing().blenders, x, y, max_dist,
                            [](const BlenderStation&) { return true; });
    }

    WorldFoodPickup* find_nearby_food_pickup(float x, float y, float max_dist = 46.0f) {
        return find_nearest(current_wing_mut().food_pickups, x, y, max_dist,
                            [](const WorldFoodPickup& f) { return !f.collected; });
    }

    WorldVehicle* find_nearby_vehicle(float x, float y, float max_dist = 56.0f) {
        return find_nearest(current_wing_mut().vehicles, x, y, max_dist,
                            [](const WorldVehicle& v) { return !v.destroyed && v.durability > 0; });
    }

    bool is_in_maintenance_tunnels() const {
        return current_wing_ == WingId::MaintenanceTunnels;
    }

    std::size_t count_portals_of_kind(PortalKind kind) const {
        std::size_t count = 0;
        for (const ZonePortal& p : current_wing().portals) {
            if (p.kind == kind) {
                ++count;
            }
        }
        return count;
    }

    bool try_transition(float& survivor_x, float& survivor_y, bool force = false) {
        if (!force && portal_cooldown_ > 0.0f) {
            return false;
        }
        const ZonePortal* portal = find_nearby_portal(survivor_x, survivor_y, 6.0f);
        if (!portal) {
            return false;
        }
        current_wing_ = portal->target_wing;
        survivor_x = portal->arrival_x;
        survivor_y = portal->arrival_y;
        portal_cooldown_ = 0.75f;
        return true;
    }

    bool location_matches_current_wing(std::string_view location) const {
        return location == current_wing().name;
    }

private:
    template <typename Container, typename Pred>
    static auto find_nearest(Container& items, float x, float y, float max_dist, Pred&& pred)
        -> decltype(&items[0]) {
        decltype(&items[0]) best = nullptr;
        float best_d_sq = max_dist * max_dist;
        for (auto& item : items) {
            if (!pred(item)) {
                continue;
            }
            const float dx = x - item.x;
            const float dy = y - item.y;
            const float d_sq = dx * dx + dy * dy;
            if (d_sq <= best_d_sq) {
                best_d_sq = d_sq;
                best = &item;
            }
        }
        return best;
    }

    std::array<WingState, kWingCount> wings_{};
    WingId current_wing_ = WingId::EntrancePlaza;
    float portal_cooldown_ = 0.0f;
};

} // namespace mall
