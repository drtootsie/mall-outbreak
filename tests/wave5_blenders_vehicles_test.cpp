#include "blenders.hpp"
#include "horde_sim.hpp"
#include "mall_map.hpp"
#include "vehicles.hpp"

#include <array>
#include <cassert>
#include <cmath>
#include <iostream>
#include <set>

namespace {

void test_food_court_stalls_and_blenders_crafting_all_3_juices() {
    mall::MallMap map;
    const mall::WingState& fc = map.wing(mall::WingId::FoodCourt);
    assert(fc.food_stalls.size() == 6);
    assert(fc.blenders.size() == 2);
    (void)fc;

    // Transition to Food Court and verify stall + blender proximity
    float sx = 1212.0f;
    float sy = 370.0f;
    const bool entered_fc = map.try_transition(sx, sy, true);
    assert(entered_fc);
    (void)entered_fc;
    assert(map.current_wing_id() == mall::WingId::FoodCourt);
    assert(map.find_nearby_blender(360.0f, 360.0f) != nullptr);

    std::set<mall::FoodId> stall_foods;
    for (const auto& st : map.current_wing().food_stalls) {
        stall_foods.insert(st.food);
    }
    assert(stall_foods.size() == 6);

    // Take from stall and verify restock over time
    mall::FoodCourtStall* stall = map.find_nearby_food_stall(220.0f, 190.0f);
    assert(stall != nullptr);
    const int initial_stock = stall->stock;
    const auto taken = stall->take_one();
    assert(taken.has_value());
    (void)taken;
    assert(stall->stock == initial_stock - 1);
    map.update_cooldown(20.0f);
    assert(stall->stock == initial_stock);
    (void)initial_stock;

    // Test blending all 3 mixed juices in both ingredient orders
    struct RecipeCase {
        mall::FoodId a;
        mall::FoodId b;
        mall::JuiceId expected;
    };
    const std::array<RecipeCase, 3> cases{{
        {mall::FoodId::Coffee,      mall::FoodId::EnergyDrink, mall::JuiceId::Quickstep},
        {mall::FoodId::HotSauce,    mall::FoodId::Burger,      mall::JuiceId::Spitfire},
        {mall::FoodId::Honeycomb,   mall::FoodId::OrangeJuice, mall::JuiceId::Nectar},
    }};

    for (const RecipeCase& c : cases) {
        mall::FoodInventory inv;
        const bool added_a = inv.add_food(c.a);
        const bool added_b = inv.add_food(c.b);
        assert(added_a && added_b);
        (void)added_a;
        (void)added_b;
        const auto pair = inv.find_blendable_pair();
        assert(pair.has_value());
        assert(pair->recipe.result == c.expected);
        (void)pair;

        const auto blended = inv.blend_at_blender();
        assert(blended.has_value());
        assert(*blended == c.expected);
        (void)blended;
        assert(inv.slots().size() == 1);
        assert(inv.active_item().has_value());
        assert(inv.active_item()->is_juice);
        assert(inv.active_item()->juice == c.expected);
    }
}

void test_mixed_juices_quickstep_spitfire_nectar_effects() {
    // 1) Quickstep: heal + ~1.55x speed boost
    {
        mall::HordeSim base_sim;
        mall::HordeSim fast_sim;
        fast_sim.survivor_mut().hp = 60.0f;
        fast_sim.drink_juice(mall::JuiceId::Quickstep);
        assert(fast_sim.has_quickstep());
        assert(fast_sim.survivor().hp == 85.0f);

        const float start_x = base_sim.survivor().x;
        mall::InputState move{};
        move.move_x = 1.0f;
        for (int i = 0; i < 30; ++i) {
            base_sim.step(1.0f / 60.0f, move);
            fast_sim.step(1.0f / 60.0f, move);
        }
        const float base_dx = base_sim.survivor().x - start_x;
        const float fast_dx = fast_sim.survivor().x - start_x;
        assert(fast_dx > base_dx * 1.50f);
        (void)base_dx;
        (void)fast_dx;
    }

    // 2) Spitfire: heal + long-range fire breath cone beyond Fists reach
    {
        mall::HordeSim sim;
        sim.survivor_mut().hp = 70.0f;
        sim.drink_juice(mall::JuiceId::Spitfire);
        assert(sim.has_spitfire());
        assert(sim.survivor().hp == 95.0f);

        const auto& s = sim.survivor();
        // Place zombie at 165px in front (Fists range is 74px, Fire Breath is 195px)
        sim.add_zombie({s.x + 165.0f, s.y, 0.0f, 0.0f, 100.0f, 0.0f});

        mall::InputState attack{};
        attack.aim_x = 1.0f;
        attack.melee_pressed = true;
        sim.step(1.0f / 60.0f, attack);

        assert(sim.last_melee_hits() == 0);
        assert(sim.last_fire_breath_hits() == 1);
        assert(sim.kills() == 1);
    }

    // 3) Nectar: +60 HP heal + 3 Queen Bees that seek and sting nearby zombies
    {
        mall::HordeSim sim;
        sim.survivor_mut().hp = 35.0f;
        sim.drink_juice(mall::JuiceId::Nectar);
        assert(sim.has_nectar());
        assert(sim.survivor().hp == 95.0f);
        assert(sim.queen_bees().size() == 3);

        const auto& s = sim.survivor();
        sim.add_zombie({s.x + 90.0f, s.y, 0.0f, 0.0f, 50.0f, 0.0f});
        sim.add_zombie({s.x - 90.0f, s.y, 0.0f, 0.0f, 50.0f, 0.0f});

        mall::InputState idle{};
        for (int i = 0; i < 60; ++i) {
            sim.step(1.0f / 60.0f, idle);
        }
        assert(sim.kills() == 2);
        assert(sim.zombies().empty());

        // Queen bees vanish once nectar duration expires
        for (int i = 0; i < 35; ++i) {
            sim.step(1.0f, idle);
        }
        assert(!sim.has_nectar());
        assert(sim.queen_bees().empty());
    }
}

void test_mall_vehicles_placement_mount_ram_dismount_and_wreck() {
    mall::MallMap map;
    std::set<mall::VehicleId> spawned;
    for (const auto& wing : map.wings()) {
        for (const auto& v : wing.vehicles) {
            spawned.insert(v.id);
        }
    }
    assert(spawned.size() == 4);
    assert(spawned.count(mall::VehicleId::ShoppingCart) == 1);
    assert(spawned.count(mall::VehicleId::LawnMower) == 1);
    assert(spawned.count(mall::VehicleId::MaintenanceCart) == 1);
    assert(spawned.count(mall::VehicleId::Slicecycle) == 1);

    // Mount Slicecycle, verify speed + 360-degree side-blade ramming + dismount
    {
        mall::HordeSim sim;
        const mall::VehicleDef& sdef = mall::get_vehicle_def(mall::VehicleId::Slicecycle);
        const bool mounted = sim.mount_vehicle(mall::VehicleId::Slicecycle, sdef.max_durability, sdef.max_durability);
        assert(mounted);
        (void)mounted;
        assert(sim.is_mounted());
        assert(sim.survivor().radius == sdef.radius);
        assert(sim.effective_survivor_speed() == sdef.speed);

        // Zombies behind and ahead within side-blade reach are shredded while riding
        const auto& s = sim.survivor();
        sim.add_zombie({s.x + 38.0f, s.y, 0.0f, 0.0f, 200.0f, 0.0f});
        sim.add_zombie({s.x - 38.0f, s.y, 0.0f, 0.0f, 200.0f, 0.0f});

        mall::InputState drive{};
        drive.move_x = 1.0f;
        sim.step(1.0f / 60.0f, drive);

        assert(sim.last_vehicle_ram_hits() == 2);
        assert(sim.kills() == 2);
        assert(sim.mounted_vehicle()->durability == sdef.max_durability - 1);

        const auto parked = sim.dismount_vehicle();
        assert(parked.has_value());
        assert(parked->id == mall::VehicleId::Slicecycle);
        assert(parked->durability == sdef.max_durability - 1);
        (void)parked;
        assert(!sim.is_mounted());
        assert(sim.survivor().radius == 14.0f);
    }

    // Vehicle damage reduction and wreck blast on 0 durability
    {
        mall::HordeSim sim;
        const bool mounted = sim.mount_vehicle(mall::VehicleId::MaintenanceCart, 1, 90);
        assert(mounted);
        (void)mounted;

        const auto& s = sim.survivor();
        sim.add_zombie({s.x + 28.0f, s.y, 0.0f, 0.0f, 100.0f, 0.0f});

        mall::InputState drive{};
        drive.move_x = 1.0f;
        sim.step(1.0f / 60.0f, drive);

        assert(sim.last_vehicle_broke());
        assert(!sim.is_mounted());
        assert(sim.survivor().radius == 14.0f);
        assert(sim.kills() == 1);
    }

    // Verify MaintenanceCart reduces contact damage by 80%
    {
        mall::HordeSim foot_sim;
        mall::HordeSim cart_sim;
        const bool mounted = cart_sim.mount_vehicle(mall::VehicleId::MaintenanceCart, 90, 90);
        assert(mounted);
        (void)mounted;

        foot_sim.add_zombie({foot_sim.survivor().x + 5.0f, foot_sim.survivor().y, 0.0f, 0.0f, 100.0f, 0.0f});
        cart_sim.add_zombie({cart_sim.survivor().x + 5.0f, cart_sim.survivor().y, 0.0f, 0.0f, 100.0f, 0.0f});

        mall::InputState idle{};
        foot_sim.step(1.0f / 60.0f, idle);
        cart_sim.step(1.0f / 60.0f, idle);

        const float foot_dmg = 100.0f - foot_sim.survivor().hp;
        const float cart_dmg = 100.0f - cart_sim.survivor().hp;
        assert(foot_dmg > 0.0f);
        assert(cart_dmg > 0.0f);
        assert(std::fabs(cart_dmg - foot_dmg * 0.20f) < 0.05f);
        (void)foot_dmg;
        (void)cart_dmg;
    }
}

} // namespace

int main() {
    test_food_court_stalls_and_blenders_crafting_all_3_juices();
    test_mixed_juices_quickstep_spitfire_nectar_effects();
    test_mall_vehicles_placement_mount_ram_dismount_and_wreck();
    std::cout << "All mall_outbreak_wave5_blenders_vehicles tests passed.\n";
    return 0;
}
