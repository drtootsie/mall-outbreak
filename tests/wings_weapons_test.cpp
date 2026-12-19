#include "horde_sim.hpp"
#include "mall_map.hpp"
#include "weapons.hpp"

#include <array>
#include <cassert>
#include <cmath>
#include <iostream>
#include <set>
#include <string>

namespace {

void test_multi_wing_mall_map_and_transitions() {
    mall::MallMap map;
    assert(map.current_wing_id() == mall::WingId::EntrancePlaza);
    assert(std::string(map.current_wing().name) == "ENTRANCE PLAZA");
    assert(map.wings().size() == 8);

    // Verify all 8 wings have expected names
    assert(std::string(map.wing(mall::WingId::EntrancePlaza).name) == "ENTRANCE PLAZA");
    assert(std::string(map.wing(mall::WingId::FoodCourt).name) == "FOOD COURT");
    assert(std::string(map.wing(mall::WingId::HardwareStore).name) == "HARDWARE STORE");
    assert(std::string(map.wing(mall::WingId::SportingGoods).name) == "SPORTING GOODS");
    assert(std::string(map.wing(mall::WingId::ToyPlaza).name) == "TOY PLAZA");
    assert(std::string(map.wing(mall::WingId::SecurityRoom).name) == "SECURITY ROOM");
    assert(std::string(map.wing(mall::WingId::RooftopHelipad).name) == "ROOFTOP HELIPAD");
    assert(std::string(map.wing(mall::WingId::MaintenanceTunnels).name) == "MAINTENANCE TUNNELS");

    // Walk into West portal in Entrance Plaza -> Hardware Store
    float sx = 68.0f;
    float sy = 370.0f;
    assert(map.try_transition(sx, sy, false));
    assert(map.current_wing_id() == mall::WingId::HardwareStore);
    assert(sx > 1000.0f);

    // Cooldown prevents immediate bounce back unless forced
    assert(!map.try_transition(sx, sy, false));
    map.update_cooldown(1.0f);

    // Hardware Store has a workbench at (260, 220)
    assert(map.current_wing().has_workbench);
    assert(map.is_near_workbench(260.0f, 220.0f));
    assert(!map.is_near_workbench(900.0f, 500.0f));

    // Traverse Hardware -> Sporting Goods -> Toy Plaza -> Food Court -> Entrance Plaza -> Security Room -> Rooftop Helipad
    sx = 640.0f; sy = 90.0f;
    assert(map.try_transition(sx, sy, true));
    assert(map.current_wing_id() == mall::WingId::SportingGoods);

    sx = 1212.0f; sy = 370.0f;
    assert(map.try_transition(sx, sy, true));
    assert(map.current_wing_id() == mall::WingId::ToyPlaza);

    sx = 1212.0f; sy = 370.0f;
    assert(map.try_transition(sx, sy, true));
    assert(map.current_wing_id() == mall::WingId::FoodCourt);

    sx = 68.0f; sy = 370.0f;
    assert(map.try_transition(sx, sy, true));
    assert(map.current_wing_id() == mall::WingId::EntrancePlaza);

    sx = 640.0f; sy = 652.0f;
    assert(map.try_transition(sx, sy, true));
    assert(map.current_wing_id() == mall::WingId::SecurityRoom);

    sx = 1212.0f; sy = 370.0f;
    assert(map.try_transition(sx, sy, true));
    assert(map.current_wing_id() == mall::WingId::RooftopHelipad);
}

void test_anything_is_a_weapon_pickups_and_durability() {
    const std::array<mall::WeaponId, 7> core_pickups{{
        mall::WeaponId::BaseballBat,
        mall::WeaponId::Chainsaw,
        mall::WeaponId::Lawnmower,
        mall::WeaponId::Guitar,
        mall::WeaponId::PropaneTank,
        mall::WeaponId::TrafficCone,
        mall::WeaponId::BowlingBall,
    }};

    for (mall::WeaponId id : core_pickups) {
        const mall::WeaponDef& def = mall::get_weapon_def(id);
        assert(def.max_durability > 0);
        assert(def.damage > 50.0f);
        assert(!def.is_combo);
    }

    // Verify all 7 core pickups are placed across the mall wings
    mall::MallMap map;
    std::set<mall::WeaponId> spawned;
    for (const auto& wing : map.wings()) {
        for (const auto& p : wing.pickups) {
            spawned.insert(p.id);
        }
    }
    for (mall::WeaponId id : core_pickups) {
        assert(spawned.count(id) == 1);
    }

    // Inventory capacity, cycling, swapping, and durability break
    mall::WeaponInventory inv;
    assert(inv.equipped().id == mall::WeaponId::Fists);
    assert(inv.equipped().is_infinite());

    assert(inv.add_or_swap(mall::WeaponInstance::create(mall::WeaponId::BaseballBat)));
    assert(inv.add_or_swap(mall::WeaponInstance::create(mall::WeaponId::Chainsaw)));
    assert(inv.add_or_swap(mall::WeaponInstance::create(mall::WeaponId::Guitar)));
    assert(inv.add_or_swap(mall::WeaponInstance::create(mall::WeaponId::PropaneTank)));
    assert(inv.slots().size() == 4);
    assert(inv.equipped().id == mall::WeaponId::PropaneTank);

    // Swap when full drops active weapon
    std::optional<mall::WeaponInstance> dropped;
    assert(inv.add_or_swap(mall::WeaponInstance::create(mall::WeaponId::TrafficCone), &dropped));
    assert(dropped.has_value());
    assert(dropped->id == mall::WeaponId::PropaneTank);
    assert(inv.equipped().id == mall::WeaponId::TrafficCone);

    // Cycle weapon slots
    inv.cycle(1);
    assert(inv.equipped().id == mall::WeaponId::BaseballBat);

    // Consume durability down to 0 -> weapon breaks and is removed
    const int bat_max = inv.equipped().max_durability;
    for (int i = 0; i < bat_max - 1; ++i) {
        assert(!inv.consume_equipped_durability(1));
        assert(inv.equipped().durability == bat_max - 1 - i);
    }
    assert(inv.consume_equipped_durability(1));
    assert(inv.slots().size() == 3);
    assert(inv.equipped().id != mall::WeaponId::BaseballBat);
}

void test_workbench_combo_crafting_all_5_cards() {
    struct Case {
        mall::WeaponId a;
        mall::WeaponId b;
        mall::WeaponId expected;
    };
    const std::array<Case, 5> cases{{
        {mall::WeaponId::KayakPaddle,  mall::WeaponId::Chainsaw,   mall::WeaponId::PaddleSaw},
        {mall::WeaponId::Battery,      mall::WeaponId::BaseballBat, mall::WeaponId::ElectrifiedBat}, // reversed order
        {mall::WeaponId::Leafblower,   mall::WeaponId::TikiTorch,  mall::WeaponId::FlamingLeafblower},
        {mall::WeaponId::BowieKnife,   mall::WeaponId::BoxingGloves, mall::WeaponId::KnifeGloves}, // reversed order
        {mall::WeaponId::Pitchfork,    mall::WeaponId::Shotgun,    mall::WeaponId::Boomstick},
    }};

    for (const Case& c : cases) {
        mall::WeaponInventory inv;
        inv.add_or_swap(mall::WeaponInstance::create(c.a));
        inv.add_or_swap(mall::WeaponInstance::create(c.b));

        const auto pair = inv.find_craftable_pair();
        assert(pair.has_value());
        assert(pair->recipe.result == c.expected);

        const auto crafted = inv.craft_at_workbench();
        assert(crafted.has_value());
        assert(*crafted == c.expected);
        assert(inv.slots().size() == 1);
        assert(inv.equipped().id == c.expected);
        assert(inv.equipped_def().is_combo);
        assert(inv.equipped().durability == inv.equipped_def().max_durability);
    }

    // Non-matching pair cannot craft
    mall::WeaponInventory bad_inv;
    bad_inv.add_or_swap(mall::WeaponInstance::create(mall::WeaponId::TrafficCone));
    bad_inv.add_or_swap(mall::WeaponInstance::create(mall::WeaponId::BowlingBall));
    assert(!bad_inv.find_craftable_pair().has_value());
    assert(!bad_inv.craft_at_workbench().has_value());
    assert(bad_inv.slots().size() == 2);
}

void test_combo_weapon_horde_integration() {
    mall::HordeSim sim;
    mall::WeaponInventory inv;
    inv.add_or_swap(mall::WeaponInstance::create(mall::WeaponId::KayakPaddle));
    inv.add_or_swap(mall::WeaponInstance::create(mall::WeaponId::Chainsaw));
    const auto crafted = inv.craft_at_workbench();
    assert(crafted.has_value() && *crafted == mall::WeaponId::PaddleSaw);

    const mall::WeaponDef& def = inv.equipped_def();
    sim.set_melee_profile({def.range, def.cos_half_angle, def.damage, def.knockback, def.cooldown});

    const auto& s = sim.survivor();
    sim.add_zombie({s.x + 50.0f, s.y, 0.0f, 0.0f, 150.0f, 0.0f});
    sim.add_zombie({s.x + 65.0f, s.y + 10.0f, 0.0f, 0.0f, 150.0f, 0.0f});

    mall::InputState attack{};
    attack.aim_x = 1.0f;
    attack.melee_pressed = true;
    sim.step(1.0f / 60.0f, attack);

    assert(sim.last_melee_hits() == 2);
    assert(sim.kills() == 2); // PaddleSaw deals 210 damage -> 1-hit kill on 150 HP zombies
    assert(!inv.consume_equipped_durability(1));
    assert(inv.equipped().durability == def.max_durability - 1);
}

} // namespace

int main() {
    test_multi_wing_mall_map_and_transitions();
    test_anything_is_a_weapon_pickups_and_durability();
    test_workbench_combo_crafting_all_5_cards();
    test_combo_weapon_horde_integration();
    std::cout << "All mall_outbreak_wings_weapons tests passed.\n";
    return 0;
}
