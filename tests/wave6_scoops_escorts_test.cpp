#include "horde_sim.hpp"
#include "mall_clock.hpp"
#include "mall_map.hpp"
#include "scoops.hpp"
#include "survivors.hpp"
#include "weapons.hpp"

#include <cassert>
#include <cmath>
#include <iostream>

namespace {

void test_timed_scoops_and_otis_radio_alerts() {
    mall::CaseManager cases;
    cases.load_default_72h_cases();
    mall::ScoopManager scoops;
    scoops.load_default_72h_scoops();
    mall::OtisRadio radio;

    assert(scoops.scoops().size() == 6);

    // At t = 0.0h: CASE 1-1 active, all 6 scoops upcoming
    cases.update(0.0f);
    scoops.update(0.0f);
    assert(scoops.count_by_status(mall::CaseStatus::Upcoming) == 6);

    radio.sync_with_world(0.0f, cases, scoops);
    assert(radio.state() == mall::RadioState::Ringing);
    assert(radio.current_call().has_value());
    assert(radio.current_call()->urgency == mall::RadioUrgency::MainCase);
    assert(radio.current_call()->linked_case_id == 1);

    // Duplicate sync at same timestamp must not re-enqueue
    radio.sync_with_world(0.0f, cases, scoops);
    assert(radio.queued_calls().empty());

    // Answer and test Otis interruption + automatic callback
    assert(radio.answer_or_acknowledge());
    assert(radio.state() == mall::RadioState::Transmitting);

    assert(radio.interrupt_call());
    assert(radio.state() == mall::RadioState::Interrupted);
    assert(radio.interrupt_count() == 1);

    // After interrupt cooldown (3.5s), Otis calls back with the interrupted call
    radio.step(3.6f);
    assert(radio.state() == mall::RadioState::Ringing);
    assert(radio.current_call().has_value());
    assert(radio.current_call()->linked_case_id == 1);

    // Finish the call and verify it moves to history
    assert(radio.answer_or_acknowledge()); // Ringing -> Transmitting
    assert(radio.answer_or_acknowledge()); // Transmitting -> Idle + history
    assert(radio.state() == mall::RadioState::Idle);
    assert(radio.history().size() == 1);

    // At t = 0.6h: SCOOP 1 (SOPHIE in Entrance Plaza) activates and Otis alerts
    cases.update(0.6f);
    scoops.update(0.6f);
    assert(scoops.count_by_status(mall::CaseStatus::Active) == 1);
    assert(scoops.selected_scoop() != nullptr);
    assert(scoops.selected_scoop()->id == 101);

    radio.sync_with_world(0.6f, cases, scoops);
    assert(radio.state() == mall::RadioState::Ringing);
    assert(radio.current_call().has_value());
    assert(radio.current_call()->urgency == mall::RadioUrgency::RescueScoop);
    assert(radio.current_call()->linked_scoop_id == 101);
    assert(radio.answer_or_acknowledge());
    assert(radio.answer_or_acknowledge());

    // At t = 4.6h: CASE 1-1 [0..6] has <= 1.5h left -> ExpiringSoon warning fires
    cases.update(4.6f);
    scoops.update(4.6f);
    radio.sync_with_world(4.6f, cases, scoops);
    assert(radio.state() == mall::RadioState::Ringing);
    assert(radio.current_call().has_value());
    assert(radio.current_call()->urgency == mall::RadioUrgency::ExpiringSoon);
    assert(radio.answer_or_acknowledge());
    assert(radio.answer_or_acknowledge());

    // Drain any queued scoop calls, then advance past SCOOP 1 expiration (10.0h)
    // Mark SCOOP 2 (id 102) recruited so it stays protected from expiration mid-escort
    assert(scoops.mark_recruited(102));
    cases.update(10.5f);
    scoops.update(10.5f);
    assert(scoops.find_scoop(101)->status == mall::CaseStatus::Expired);
    assert(scoops.find_scoop(102)->status == mall::CaseStatus::Active);

    radio.sync_with_world(10.5f, cases, scoops);
    bool saw_expired_alert = false;
    while (radio.state() != mall::RadioState::Idle) {
        if (radio.current_call().has_value() &&
            radio.current_call()->urgency == mall::RadioUrgency::CaseExpired &&
            radio.current_call()->linked_scoop_id == 101) {
            saw_expired_alert = true;
        }
        radio.step(10.0f);
    }
    assert(saw_expired_alert);
    (void)saw_expired_alert;
}

void test_carry_injured_survivor_and_safe_house_rescue() {
    mall::MallMap mall_map;
    mall::CaseManager cases;
    cases.load_default_72h_cases();
    mall::ScoopManager scoops;
    scoops.load_default_72h_scoops();
    mall::EscortManager escorts;
    mall::HordeSim sim;

    // Activate SCOOP 2 (BURT, injured, Hardware Store, 18000 PP) and SCOOP 4 (LEAH, injured)
    scoops.update(16.5f);
    escorts.sync_with_scoops(scoops);

    const mall::EscortSurvivor* burt_const = escorts.find_by_scoop(102);
    const mall::EscortSurvivor* leah_const = escorts.find_by_scoop(104);
    assert(burt_const != nullptr && burt_const->injured);
    assert(leah_const != nullptr && leah_const->injured);
    const int burt_id = burt_const->id;
    const int leah_id = leah_const->id;

    // Move player to Hardware Store
    float sx = 68.0f;
    float sy = 370.0f;
    assert(mall_map.try_transition(sx, sy, true));
    assert(mall_map.current_wing_id() == mall::WingId::HardwareStore);

    const float base_speed = sim.effective_survivor_speed();

    // Pick up injured BURT -> BeingCarried + 82% carry speed penalty
    sim.survivor_mut().x = burt_const->x;
    sim.survivor_mut().y = burt_const->y;
    mall::EscortSurvivor* near_burt = escorts.find_nearby_recruitable(
        mall_map.current_wing_id(), sim.survivor().x, sim.survivor().y);
    assert(near_burt != nullptr && near_burt->id == burt_id);
    assert(escorts.recruit_or_carry(burt_id, sim.survivor().x, sim.survivor().y, &scoops));
    assert(escorts.is_carrying());
    assert(escorts.carried_survivor()->id == burt_id);

    // Cannot carry a second injured survivor at the same time
    assert(!escorts.recruit_or_carry(leah_id, sim.survivor().x, sim.survivor().y, &scoops));

    escorts.step(1.0f / 60.0f, mall_map, sim, &scoops);
    const float carry_speed = sim.effective_survivor_speed();
    assert(std::fabs(carry_speed - base_speed * 0.82f) < 0.05f);
    (void)carry_speed;

    // Set down and pick back up
    assert(escorts.set_down_carried(sim.survivor().x, sim.survivor().y, sim.bounds()));
    assert(!escorts.is_carrying());
    assert(escorts.find(burt_id)->state == mall::EscortState::WaitingInWing);
    assert(escorts.recruit_or_carry(burt_id, sim.survivor().x, sim.survivor().y, &scoops));
    assert(escorts.is_carrying());

    // Take Bathroom Shortcut from Hardware Store -> Security Room Safe House
    sim.survivor_mut().x = 140.0f;
    sim.survivor_mut().y = 610.0f;
    assert(mall_map.try_transition(sim.survivor_mut().x, sim.survivor_mut().y, true));
    assert(mall_map.current_wing_id() == mall::WingId::SecurityRoom);
    assert(mall_map.current_wing().has_safe_house);
    assert(mall_map.current_wing().target_horde_size == 0);

    escorts.on_player_wing_transition(
        mall_map.current_wing_id(), sim.survivor().x, sim.survivor().y, sim.bounds());
    assert(escorts.find(burt_id)->wing == mall::WingId::SecurityRoom);

    // Enter Safe House pad (640, 360) -> automatic massive PP rescue
    sim.survivor_mut().x = mall_map.current_wing().safe_house_x;
    sim.survivor_mut().y = mall_map.current_wing().safe_house_y;
    const mall::EscortStepEvents ev = escorts.step(1.0f / 60.0f, mall_map, sim, &scoops);
    assert(ev.rescued_ids.size() == 1 && ev.rescued_ids[0] == burt_id);
    assert(ev.pp_awarded == 18000);
    assert(!escorts.is_carrying());
    assert(std::fabs(sim.effective_survivor_speed() - base_speed) < 0.05f);
    assert(escorts.find(burt_id)->state == mall::EscortState::Rescued);
    assert(scoops.find_scoop(102)->status == mall::CaseStatus::Completed);
    assert(escorts.rescued_count() == 1);

    cases.add_bonus_pp(ev.pp_awarded);
    assert(cases.total_pp() == 18000);
}

void test_hand_weapon_to_escort_combat_and_injury_transition() {
    mall::MallMap mall_map;
    mall::ScoopManager scoops;
    scoops.load_default_72h_scoops();
    mall::EscortManager escorts;
    mall::WeaponInventory inv;
    mall::HordeSim sim;

    // Activate SCOOP 1 (SOPHIE, healthy, Entrance Plaza, 12000 PP)
    scoops.update(1.0f);
    escorts.sync_with_scoops(scoops);
    const mall::EscortSurvivor* sophie_const = escorts.find_by_scoop(101);
    assert(sophie_const != nullptr && !sophie_const->injured);
    const int sophie_id = sophie_const->id;

    // Recruit SOPHIE -> Following
    sim.survivor_mut().x = sophie_const->x;
    sim.survivor_mut().y = sophie_const->y;
    assert(escorts.recruit_or_carry(sophie_id, sim.survivor().x, sim.survivor().y, &scoops));
    assert(escorts.find(sophie_id)->state == mall::EscortState::Following);

    // Give player BaseballBat + Chainsaw, hand Chainsaw to SOPHIE
    inv.add_or_swap(mall::WeaponInstance::create(mall::WeaponId::BaseballBat));
    inv.add_or_swap(mall::WeaponInstance::create(mall::WeaponId::Chainsaw));
    assert(inv.equipped().id == mall::WeaponId::Chainsaw);

    assert(escorts.hand_weapon(sophie_id, inv));
    assert(escorts.find(sophie_id)->weapon.id == mall::WeaponId::Chainsaw);
    assert(inv.slots().size() == 1);
    assert(inv.equipped().id == mall::WeaponId::BaseballBat);

    // Handing BaseballBat swaps SOPHIE's Chainsaw back into player's inventory
    assert(escorts.hand_weapon(sophie_id, inv));
    assert(escorts.find(sophie_id)->weapon.id == mall::WeaponId::BaseballBat);
    assert(inv.slots().size() == 1);
    assert(inv.equipped().id == mall::WeaponId::Chainsaw);

    // Place a zombie right next to SOPHIE; she attacks and kills it with BaseballBat
    const mall::EscortSurvivor* sophie_live = escorts.find(sophie_id);
    sim.add_zombie({sophie_live->x + 30.0f, sophie_live->y, 0.0f, 0.0f, 60.0f, 0.0f});
    sim.step(1.0f / 60.0f, mall::InputState{});
    const mall::EscortStepEvents combat_ev = escorts.step(1.0f / 60.0f, mall_map, sim, &scoops);
    assert(combat_ev.escort_kills == 1);
    assert(sim.kills() == 1);
    assert(escorts.find(sophie_id)->weapon.durability ==
           mall::get_weapon_def(mall::WeaponId::BaseballBat).max_durability - 1);

    // If a Following survivor drops <= 35% HP from zombie hits, they become injured & carryable
    mall::EscortSurvivor* sophie_mut = escorts.find_mut(sophie_id);
    sophie_mut->hp = 38.0f;
    sophie_mut->damage_cooldown = 0.0f;
    sim.add_zombie({sophie_mut->x + 6.0f, sophie_mut->y, 0.0f, 0.0f, 100.0f, 0.0f});
    sim.step(1.0f / 60.0f, mall::InputState{});
    const mall::EscortStepEvents hurt_ev = escorts.step(1.0f / 60.0f, mall_map, sim, &scoops);
    assert(hurt_ev.became_injured_ids.size() == 1);
    assert(escorts.find(sophie_id)->injured);

    // Now player can pick up injured SOPHIE and escort her to Security Room
    assert(escorts.recruit_or_carry(sophie_id, sim.survivor().x, sim.survivor().y, &scoops));
    assert(escorts.is_carrying());

    sim.survivor_mut().x = 640.0f;
    sim.survivor_mut().y = 652.0f;
    assert(mall_map.try_transition(sim.survivor_mut().x, sim.survivor_mut().y, true));
    assert(mall_map.current_wing_id() == mall::WingId::SecurityRoom);
    escorts.on_player_wing_transition(
        mall_map.current_wing_id(), sim.survivor().x, sim.survivor().y, sim.bounds());

    sim.survivor_mut().x = mall_map.current_wing().safe_house_x;
    sim.survivor_mut().y = mall_map.current_wing().safe_house_y;
    const mall::EscortStepEvents rescue_ev = escorts.step(1.0f / 60.0f, mall_map, sim, &scoops);
    assert(rescue_ev.pp_awarded == 12000);
    assert(scoops.find_scoop(101)->status == mall::CaseStatus::Completed);
}

} // namespace

int main() {
    test_timed_scoops_and_otis_radio_alerts();
    test_carry_injured_survivor_and_safe_house_rescue();
    test_hand_weapon_to_escort_combat_and_injury_transition();
    std::cout << "All mall_outbreak_wave6_scoops_escorts tests passed.\n";
    return 0;
}
