#include "horde_sim.hpp"
#include "mall_clock.hpp"
#include "mall_map.hpp"
#include "photography.hpp"
#include "scoops.hpp"
#include "survivors.hpp"

#include <cassert>
#include <iostream>

namespace {

void test_empty_frame_and_shutter_cooldown() {
    mall::HordeSim sim;
    mall::MallMap map;
    map.current_wing_mut().pickups.clear();
    map.current_wing_mut().magazines.clear();
    map.current_wing_mut().food_pickups.clear();
    map.current_wing_mut().vehicles.clear();
    map.current_wing_mut().blenders.clear();

    mall::EscortManager escorts;
    mall::PhotographySystem cam;

    // Face away from any stickers (south-west)
    sim.survivor_mut().x = 120.0f;
    sim.survivor_mut().y = 600.0f;
    sim.survivor_mut().facing_x = -1.0f;
    sim.survivor_mut().facing_y = 0.0f;

    const mall::PhotoShotResult empty_shot = cam.snap(sim, map.current_wing(), escorts);
    assert(empty_shot.snapped);
    assert(empty_shot.total_pp == 0);
    assert(empty_shot.primary_genre == mall::PhotoGenre::None);
    assert(cam.shots_taken() == 1);

    // Immediate snap should be blocked by shutter cooldown
    const mall::PhotoShotResult blocked = cam.snap(sim, map.current_wing(), escorts);
    assert(!blocked.snapped);
    assert(cam.shots_taken() == 1);

    // Advance past cooldown
    cam.step(1.0f);
    assert(cam.cooldown_timer() == 0.0f);
}

void test_horror_horde_and_night_red_eyes() {
    mall::HordeSim sim;
    sim.set_night_mode(true);
    sim.survivor_mut().x = 300.0f;
    sim.survivor_mut().y = 360.0f;
    sim.survivor_mut().facing_x = 1.0f;
    sim.survivor_mut().facing_y = 0.0f;

    for (int i = 0; i < 26; ++i) {
        const float zx = 380.0f + static_cast<float>((i % 6) * 20);
        const float zy = 310.0f + static_cast<float>((i / 6) * 20);
        sim.add_zombie(mall::Zombie{zx, zy, 0.0f, 0.0f, 100.0f, 0.0f, (i % 2 == 0)});
    }

    mall::WingState empty_wing;
    empty_wing.id = mall::WingId::SecurityRoom;
    mall::EscortManager escorts;
    mall::PhotographySystem cam;

    const mall::PhotoShotResult shot = cam.snap(sim, empty_wing, escorts);
    assert(shot.snapped);
    assert(shot.zombies_in_frame == 26);
    assert(shot.red_eyed_in_frame == 13);
    assert(shot.horror_pp == (26 * 30 + 13 * 40 + 500));
    assert(shot.primary_genre == mall::PhotoGenre::Horror);
    assert(shot.total_pp >= 1200);
}

void test_brutality_drama_and_outtake() {
    mall::HordeSim sim;
    sim.survivor_mut().x = 400.0f;
    sim.survivor_mut().y = 360.0f;
    sim.survivor_mut().facing_x = 1.0f;
    sim.survivor_mut().facing_y = 0.0f;
    sim.add_zombie(mall::Zombie{450.0f, 360.0f, 0.0f, 0.0f, 200.0f, 0.0f, false});
    sim.add_zombie(mall::Zombie{460.0f, 370.0f, 0.0f, 0.0f, 200.0f, 0.0f, false});

    // Swing melee to put zombies into hit_flash_timer & survivor into melee_swing_timer
    mall::InputState in;
    in.melee_pressed = true;
    sim.step(0.016f, in);
    assert(sim.survivor().melee_swing_timer > 0.0f);
    assert(sim.last_melee_hits() == 2);

    mall::WingState wing;
    wing.id = mall::WingId::FoodCourt;
    wing.vehicles.push_back(mall::WorldVehicle::spawn(mall::VehicleId::ShoppingCart, 500.0f, 360.0f));
    wing.blenders.push_back(mall::BlenderStation{520.0f, 340.0f, "BLENDER"});

    mall::ScoopManager scoops;
    scoops.load_default_72h_scoops();
    scoops.update(1.0f);
    mall::EscortManager escorts;
    mall::RescueScoop s1 = *scoops.find_scoop(101);
    s1.wing = mall::WingId::FoodCourt;
    s1.spawn_x = 490.0f;
    s1.spawn_y = 350.0f;
    s1.survivor_injured = true;
    escorts.spawn_from_scoop(s1);

    mall::RescueScoop s2 = *scoops.find_scoop(102);
    s2.wing = mall::WingId::FoodCourt;
    s2.spawn_x = 510.0f;
    s2.spawn_y = 380.0f;
    s2.survivor_injured = false;
    escorts.spawn_from_scoop(s2);

    mall::PhotographySystem cam;
    const mall::PhotoShotResult shot = cam.snap(sim, wing, escorts);
    assert(shot.snapped);
    assert(shot.action_zombies_in_frame == 2);
    assert(shot.brutality_pp == (250 + 2 * 60));
    assert(shot.survivors_in_frame == 2);
    assert(shot.injured_survivors_in_frame == 1);
    assert(shot.drama_pp == (550 + 350));
    assert(shot.outtake_pp == 240); // 1 vehicle (120) + 1 blender (120)
    assert(shot.total_pp == shot.horror_pp + shot.brutality_pp + shot.drama_pp + shot.outtake_pp);
}

void test_pp_sticker_one_time_collection_and_case_pp() {
    mall::HordeSim sim;
    mall::MallMap map;
    mall::EscortManager escorts;
    mall::CaseManager cases;
    cases.load_default_72h_cases();
    mall::PhotographySystem cam;

    assert(cam.total_sticker_count() == 10);
    assert(cam.collected_sticker_count() == 0);

    // Position near Entrance Plaza's CLOCK TOWER sticker at (640, 120)
    sim.survivor_mut().x = 640.0f;
    sim.survivor_mut().y = 220.0f;
    sim.survivor_mut().facing_x = 0.0f;
    sim.survivor_mut().facing_y = -1.0f;

    const mall::PhotoShotResult first = cam.snap(sim, map.current_wing(), escorts);
    assert(first.snapped);
    assert(first.stickers_newly_collected == 1);
    assert(first.sticker_pp == 1500);
    assert(first.primary_genre == mall::PhotoGenre::Sticker);
    assert(cam.collected_sticker_count() == 1);

    cases.add_bonus_pp(first.total_pp);
    assert(cases.total_pp() >= 1500);

    // Second shot of the same sticker should not re-award sticker PP
    cam.step(1.0f);
    const mall::PhotoShotResult second = cam.snap(sim, map.current_wing(), escorts);
    assert(second.snapped);
    assert(second.stickers_newly_collected == 0);
    assert(second.sticker_pp == 0);
    assert(cam.collected_sticker_count() == 1);
}

} // namespace

int main() {
    test_empty_frame_and_shutter_cooldown();
    test_horror_horde_and_night_red_eyes();
    test_brutality_drama_and_outtake();
    test_pp_sticker_one_time_collection_and_case_pp();
    std::cout << "All photography / PP sticker tests passed.\n";
    return 0;
}
