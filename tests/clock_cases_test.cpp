#include "mall_clock.hpp"
#include "horde_sim.hpp"

#include <cassert>
#include <cmath>
#include <iostream>

namespace {

void test_72h_clock_progression_and_nightfall() {
    mall::MallClock clock;
    assert(clock.day() == 1);
    assert(clock.hour_24() == 12);
    assert(!clock.is_night());
    assert(!clock.is_extraction_time());
    assert(clock.format_clock() == "DAY 1 12:00 PM");
    assert(clock.format_remaining() == "72:00 LEFT");

    // Advance 6.5 hours -> 6:30 PM (still daylight)
    clock.advance_hours(6.5f);
    assert(clock.day() == 1);
    assert(clock.hour_24() == 18);
    assert(clock.minute() == 30);
    assert(!clock.is_night());

    // Advance 0.5 hours -> 7:00 PM (Nightfall!)
    clock.advance_hours(0.5f);
    assert(clock.hour_24() == 19);
    assert(clock.is_night());
    assert(clock.format_clock() == "DAY 1 07:00 PM");

    // Pause blocks step()
    clock.toggle_paused();
    assert(clock.is_paused());
    clock.step(10.0f);
    assert(std::fabs(clock.elapsed_hours() - 7.0f) < 1e-4f);
    clock.toggle_paused();

    // Advance to 6:00 AM Day 2 (+11 hours -> 18.0h elapsed)
    clock.advance_hours(11.0f);
    assert(clock.day() == 2);
    assert(clock.hour_24() == 6);
    assert(!clock.is_night());

    // Advance past 72h -> clamps at 72.0h
    clock.advance_hours(100.0f);
    assert(clock.is_extraction_time());
    assert(std::fabs(clock.remaining_hours()) < 1e-5f);
    assert(clock.format_remaining() == "00:00 LEFT");
}

void test_case_manager_windows_completion_and_expiration() {
    mall::CaseManager mgr;
    mgr.load_default_72h_cases();
    assert(mgr.cases().size() == 6);

    // At t = 0.0h, CASE 1-1 [0..6] is Active, others Upcoming
    mgr.update(0.0f);
    assert(mgr.count_by_status(mall::CaseStatus::Active) == 1);
    assert(mgr.count_by_status(mall::CaseStatus::Upcoming) == 5);
    assert(mgr.selected_case() != nullptr);
    assert(mgr.selected_case()->id == 1);

    // Complete CASE 1-1
    assert(mgr.complete_selected_case());
    assert(mgr.total_pp() == 5000);
    assert(mgr.count_by_status(mall::CaseStatus::Completed) == 1);
    assert(mgr.selected_case() == nullptr);

    // At t = 7.0h, CASE 1-2 [7..13] becomes Active
    mgr.update(7.0f);
    assert(mgr.count_by_status(mall::CaseStatus::Active) == 1);
    assert(mgr.selected_case() != nullptr);
    assert(mgr.selected_case()->id == 2);

    // At t = 14.0h, CASE 1-2 expires, SCOOP 1 [14..22] becomes Active
    mgr.update(14.0f);
    assert(mgr.count_by_status(mall::CaseStatus::Expired) == 1);
    assert(mgr.count_by_status(mall::CaseStatus::Active) == 1);
    assert(mgr.selected_case()->id == 3);

    // Add overlapping custom active case to test cycling
    mgr.add_case({99, "SCOOP 2", "OVERLAP TEST", "TOY PLAZA", 14.0f, 20.0f, 2500, 500.0f, 500.0f});
    mgr.update(14.5f);
    assert(mgr.count_by_status(mall::CaseStatus::Active) == 2);
    const int first_id = mgr.selected_case()->id;
    mgr.cycle_selected_case(1);
    const int second_id = mgr.selected_case()->id;
    assert(first_id != second_id);
    mgr.cycle_selected_case(1);
    assert(mgr.selected_case()->id == first_id);
}

void test_night_rage_zombie_speed_eyes_and_damage() {
    mall::HordeSim day_sim;
    day_sim.add_zombie({900.0f, 360.0f, 0.0f, 0.0f, 100.0f, 0.0f});
    day_sim.set_night_mode(false);

    mall::HordeSim night_sim;
    night_sim.add_zombie({900.0f, 360.0f, 0.0f, 0.0f, 100.0f, 0.0f});
    night_sim.set_night_mode(true);
    assert(night_sim.zombies()[0].red_eyed);

    for (int f = 0; f < 30; ++f) {
        day_sim.step(1.0f / 60.0f, mall::InputState{});
        night_sim.step(1.0f / 60.0f, mall::InputState{});
    }

    // Night zombie should travel noticeably closer to the survivor (at x=640)
    const float day_dist = day_sim.zombies()[0].x - day_sim.survivor().x;
    const float night_dist = night_sim.zombies()[0].x - night_sim.survivor().x;
    assert(night_dist < day_dist - 10.0f);

    // Night contact damage should be deadlier than daytime contact damage
    mall::HordeSim day_dmg;
    day_dmg.set_night_mode(false);
    day_dmg.add_zombie({day_dmg.survivor().x + 15.0f, day_dmg.survivor().y, 0.0f, 0.0f, 100.0f, 0.0f});
    day_dmg.step(1.0f / 60.0f, mall::InputState{});

    mall::HordeSim night_dmg;
    night_dmg.set_night_mode(true);
    night_dmg.add_zombie({night_dmg.survivor().x + 15.0f, night_dmg.survivor().y, 0.0f, 0.0f, 100.0f, 0.0f});
    night_dmg.step(1.0f / 60.0f, mall::InputState{});

    assert(day_dmg.survivor().hp < 100.0f);
    assert(night_dmg.survivor().hp < day_dmg.survivor().hp);
}

} // namespace

int main() {
    test_72h_clock_progression_and_nightfall();
    test_case_manager_windows_completion_and_expiration();
    test_night_rage_zombie_speed_eyes_and_damage();
    std::cout << "All mall_outbreak_clock_cases tests passed.\n";
    return 0;
}
