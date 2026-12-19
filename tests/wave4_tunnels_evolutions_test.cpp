#include "horde_sim.hpp"
#include "mall_map.hpp"
#include "weapons.hpp"

#include <array>
#include <cassert>
#include <iostream>
#include <set>
#include <string>

namespace {

void check_transition(mall::MallMap& map, float& sx, float& sy, mall::WingId expected_wing) {
    const bool ok = map.try_transition(sx, sy, true);
    assert(ok);
    (void)ok;
    assert(map.current_wing_id() == expected_wing);
    (void)expected_wing;
}

void test_maintenance_tunnels_and_bathroom_shortcuts() {
    mall::MallMap map;
    assert(map.current_wing_id() == mall::WingId::EntrancePlaza);
    assert(!map.is_in_maintenance_tunnels());
    assert(map.count_portals_of_kind(mall::PortalKind::MaintenanceTunnel) == 1);
    assert(map.count_portals_of_kind(mall::PortalKind::BathroomShortcut) == 1);

    // Enter Maintenance Tunnels from Entrance Plaza
    float sx = 160.0f;
    float sy = 90.0f;
    const mall::ZonePortal* tunnel_in = map.find_nearby_portal(sx, sy);
    assert(tunnel_in != nullptr);
    assert(tunnel_in->kind == mall::PortalKind::MaintenanceTunnel);
    (void)tunnel_in;
    check_transition(map, sx, sy, mall::WingId::MaintenanceTunnels);
    assert(map.is_in_maintenance_tunnels());
    assert(map.current_wing().has_workbench);
    assert(map.is_near_workbench(640.0f, 360.0f));
    assert(map.count_portals_of_kind(mall::PortalKind::MaintenanceTunnel) == 6);

    // Tunnel directly to Hardware Store
    sx = 120.0f;
    sy = 360.0f;
    check_transition(map, sx, sy, mall::WingId::HardwareStore);

    // Use secret Bathroom Shortcut from Hardware Store -> Security Room
    sx = 140.0f;
    sy = 610.0f;
    const mall::ZonePortal* restroom = map.find_nearby_portal(sx, sy);
    assert(restroom != nullptr);
    assert(restroom->kind == mall::PortalKind::BathroomShortcut);
    (void)restroom;
    check_transition(map, sx, sy, mall::WingId::SecurityRoom);

    // Return to Hardware Store via Bathroom Shortcut
    sx = 140.0f;
    sy = 610.0f;
    check_transition(map, sx, sy, mall::WingId::HardwareStore);

    // Verify Entrance Plaza <-> Food Court and Sporting Goods <-> Toy Plaza bathroom shortcuts
    map.reset_default_layout();
    sx = 1140.0f;
    sy = 110.0f;
    check_transition(map, sx, sy, mall::WingId::FoodCourt);
    sx = 1140.0f;
    sy = 610.0f;
    check_transition(map, sx, sy, mall::WingId::EntrancePlaza);

    sx = 340.0f;
    sy = 90.0f;
    check_transition(map, sx, sy, mall::WingId::SportingGoods);
    sx = 140.0f;
    sy = 110.0f;
    check_transition(map, sx, sy, mall::WingId::ToyPlaza);
}

void test_magazine_pickups_placed_across_mall() {
    mall::MallMap map;
    std::set<mall::MagazineId> spawned;
    for (const auto& wing : map.wings()) {
        for (const auto& mag : wing.magazines) {
            spawned.insert(mag.id);
        }
    }
    assert(spawned.size() == 5);
    assert(spawned.count(mall::MagazineId::EngineeringManual) == 1);
    assert(spawned.count(mall::MagazineId::TeslaAlmanac) == 1);
    assert(spawned.count(mall::MagazineId::PyroWeekly) == 1);
    assert(spawned.count(mall::MagazineId::BladeDigest) == 1);
    assert(spawned.count(mall::MagazineId::BallisticsGuide) == 1);

    // Test nearby magazine detection in Maintenance Tunnels
    float sx = 160.0f;
    float sy = 90.0f;
    check_transition(map, sx, sy, mall::WingId::MaintenanceTunnels);
    mall::WorldMagazinePickup* mag = map.find_nearby_magazine(640.0f, 220.0f);
    assert(mag != nullptr);
    assert(mag->id == mall::MagazineId::EngineeringManual);
    mag->collected = true;
    assert(map.find_nearby_magazine(640.0f, 220.0f) == nullptr);
}

void test_weapon_evolutions_mastery_and_all_5_ultimates() {
    struct EvoCase {
        mall::WeaponId combo;
        mall::MagazineId mag;
        mall::WeaponId expected;
    };
    const std::array<EvoCase, 5> cases{{
        {mall::WeaponId::PaddleSaw,         mall::MagazineId::EngineeringManual, mall::WeaponId::RipperSaw},
        {mall::WeaponId::ElectrifiedBat,    mall::MagazineId::TeslaAlmanac,      mall::WeaponId::StormBreaker},
        {mall::WeaponId::FlamingLeafblower, mall::MagazineId::PyroWeekly,        mall::WeaponId::InfernoCannon},
        {mall::WeaponId::KnifeGloves,       mall::MagazineId::BladeDigest,       mall::WeaponId::CrimsonClaws},
        {mall::WeaponId::Boomstick,         mall::MagazineId::BallisticsGuide,   mall::WeaponId::DoomsdayCannon},
    }};

    for (const EvoCase& c : cases) {
        mall::WeaponInventory inv;
        const bool added_wpn = inv.add_or_swap(mall::WeaponInstance::create(c.combo));
        assert(added_wpn);
        (void)added_wpn;
        const bool added_mag = inv.add_magazine(c.mag);
        assert(added_mag);
        (void)added_mag;
        const bool dup_mag = inv.add_magazine(c.mag);
        assert(!dup_mag); // duplicate magazine ignored
        (void)dup_mag;

        // Cannot evolve before maxing combo weapon kills
        assert(!inv.equipped().is_maxed_combo());
        assert(!inv.find_evolvable_pair().has_value());
        assert(!inv.evolve_at_workbench().has_value());

        const int req_kills = mall::get_weapon_def(c.combo).max_mastery_kills;
        assert(req_kills > 0);
        for (int k = 0; k < req_kills - 1; ++k) {
            const bool maxed_early = inv.record_equipped_kills(1);
            assert(!maxed_early);
            (void)maxed_early;
        }
        const bool maxed_now = inv.record_equipped_kills(1);
        assert(maxed_now); // hits max mastery
        (void)maxed_now;
        assert(inv.equipped().is_maxed_combo());

        const auto pair = inv.find_evolvable_pair();
        assert(pair.has_value());
        assert(pair->recipe.result == c.expected);
        (void)pair;

        const auto evolved = inv.evolve_at_workbench();
        assert(evolved.has_value());
        assert(*evolved == c.expected);
        (void)evolved;
        assert(inv.equipped().id == c.expected);
        assert(inv.equipped_def().is_evolved);
        assert(inv.equipped_def().damage > mall::get_weapon_def(c.combo).damage);
        assert(!inv.find_evolvable_pair().has_value()); // already evolved
    }
}

void test_evolved_ultimate_horde_clearing() {
    mall::HordeSim sim;
    mall::WeaponInventory inv;
    inv.add_or_swap(mall::WeaponInstance::create(mall::WeaponId::PaddleSaw));
    inv.add_magazine(mall::MagazineId::EngineeringManual);
    const bool maxed = inv.record_equipped_kills(10);
    assert(maxed);
    (void)maxed;
    const auto evolved = inv.evolve_at_workbench();
    assert(evolved.has_value() && *evolved == mall::WeaponId::RipperSaw);
    (void)evolved;

    const mall::WeaponDef& def = inv.equipped_def();
    assert(def.cos_half_angle <= -0.99f); // 360-degree horde clear
    sim.set_melee_profile({def.range, def.cos_half_angle, def.damage, def.knockback, def.cooldown});

    const auto& s = sim.survivor();
    // Surround survivor on all 4 sides within RipperSaw's 155px radius
    sim.add_zombie({s.x + 80.0f, s.y, 0.0f, 0.0f, 300.0f, 0.0f});
    sim.add_zombie({s.x - 80.0f, s.y, 0.0f, 0.0f, 300.0f, 0.0f});
    sim.add_zombie({s.x, s.y + 80.0f, 0.0f, 0.0f, 300.0f, 0.0f});
    sim.add_zombie({s.x, s.y - 80.0f, 0.0f, 0.0f, 300.0f, 0.0f});

    mall::InputState attack{};
    attack.aim_x = 1.0f;
    attack.melee_pressed = true;
    sim.step(1.0f / 60.0f, attack);

    assert(sim.last_melee_hits() == 4);
    assert(sim.kills() == 4); // RipperSaw deals 360 dmg -> 1-hits 300 HP zombies all around
}

} // namespace

int main() {
    test_maintenance_tunnels_and_bathroom_shortcuts();
    test_magazine_pickups_placed_across_mall();
    test_weapon_evolutions_mastery_and_all_5_ultimates();
    test_evolved_ultimate_horde_clearing();
    std::cout << "All mall_outbreak_wave4_tunnels_evolutions tests passed.\n";
    return 0;
}
