#include "horde_sim.hpp"

#include <cassert>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <vector>

namespace {

void test_spatial_hash_query() {
    mall::HordeSim sim;
    sim.add_zombie({200.0f, 200.0f, 0.0f, 0.0f, 100.0f, 0.0f});
    sim.add_zombie({210.0f, 210.0f, 0.0f, 0.0f, 100.0f, 0.0f});
    sim.add_zombie({900.0f, 500.0f, 0.0f, 0.0f, 100.0f, 0.0f});

    // Rebuild grid via a tiny zero-input step
    sim.step(1.0f / 60.0f, mall::InputState{});

    std::size_t near_count = 0;
    sim.grid().query_aabb(180.0f, 180.0f, 240.0f, 240.0f, [&](std::size_t idx) {
        const auto& z = sim.zombies()[idx];
        if (z.x >= 180.0f && z.x <= 240.0f && z.y >= 180.0f && z.y <= 240.0f) {
            ++near_count;
        }
    });
    assert(near_count == 2);
}

void test_550_zombie_crowd_collision() {
    mall::HordeSim sim;
    // Spawn 550 zombies in a dense ring around the survivor
    sim.spawn_ring(550, 80.0f, 36.0f, 100.0f);
    assert(sim.zombies().size() == 550);

    const auto t0 = std::chrono::steady_clock::now();
    mall::InputState idle{};
    for (int frame = 0; frame < 60; ++frame) {
        sim.step(1.0f / 60.0f, idle);
    }
    const auto t1 = std::chrono::steady_clock::now();
    const auto elapsed_ms =
        std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();

    assert(sim.zombies().size() == 550);

    // Verify all zombies stay finite and inside world bounds, and none overlap the survivor core.
    const auto& b = sim.bounds();
    const auto& s = sim.survivor();
    const float zr = sim.config().zombie_radius;
    std::size_t overlapping_pairs = 0;
    const float severe_overlap_sq = (zr * 1.2f) * (zr * 1.2f);

    for (std::size_t i = 0; i < sim.zombies().size(); ++i) {
        const auto& z = sim.zombies()[i];
        assert(std::isfinite(z.x) && std::isfinite(z.y));
        assert(z.x >= b.min_x + zr - 0.01f && z.x <= b.max_x - zr + 0.01f);
        assert(z.y >= b.min_y + zr - 0.01f && z.y <= b.max_y - zr + 0.01f);

        const float pd = std::hypot(z.x - s.x, z.y - s.y);
        assert(pd >= (s.radius + zr) - 1.0f);

        sim.grid().query_aabb(z.x - zr * 2.0f, z.y - zr * 2.0f, z.x + zr * 2.0f, z.y + zr * 2.0f,
                              [&](std::size_t j) {
            if (j <= i) return;
            const auto& other = sim.zombies()[j];
            const float dx = other.x - z.x;
            const float dy = other.y - z.y;
            if (dx * dx + dy * dy < severe_overlap_sq) {
                ++overlapping_pairs;
            }
        });
    }

    std::cout << "[550-zombie 60-frame sim] elapsed_ms=" << elapsed_ms
              << " severe_overlaps=" << overlapping_pairs << "\n";
    // With 2-pass spatial-hash separation active, severe overlaps (< 1.2 * zr) should be near zero.
    assert(overlapping_pairs < 15);
}

void test_550_zombie_melee_knockback_and_kills() {
    mall::HordeSim sim;
    // Place 540 background zombies far to the left, and 10 zombies directly in front (+X) of survivor.
    for (int i = 0; i < 540; ++i) {
        const float x = 80.0f + static_cast<float>(i % 18) * 18.0f;
        const float y = 80.0f + static_cast<float>(i / 18) * 18.0f;
        sim.add_zombie({x, y, 0.0f, 0.0f, 100.0f, 0.0f});
    }
    const auto& s = sim.survivor();
    for (int i = 0; i < 10; ++i) {
        const float x_off = (i < 5) ? 36.0f : 54.0f;
        const float y_off = (static_cast<float>(i % 5) - 2.0f) * 16.0f;
        sim.add_zombie({s.x + x_off, s.y + y_off, 0.0f, 0.0f, 100.0f, 0.0f});
    }
    assert(sim.zombies().size() == 550);

    // Step once with melee_pressed while facing +X
    mall::InputState attack{};
    attack.aim_x = 1.0f;
    attack.aim_y = 0.0f;
    attack.melee_pressed = true;
    sim.step(1.0f / 60.0f, attack);

    std::size_t damaged_count = 0;
    std::size_t knocked_right_count = 0;
    for (const auto& z : sim.zombies()) {
        if (z.hp < 100.0f) {
            ++damaged_count;
            assert(z.hp == 50.0f);
            assert(z.hit_flash_timer > 0.0f);
            if (z.vx > 100.0f) {
                ++knocked_right_count;
            }
        }
    }
    assert(damaged_count == 10);
    assert(knocked_right_count == 10);

    // Advance past melee cooldown while closing half the knockback gap, then finish them off.
    mall::InputState chase{};
    chase.move_x = 1.0f;
    for (int f = 0; f < 10; ++f) {
        sim.step(1.0f / 60.0f, chase);
    }
    mall::InputState idle{};
    for (int f = 0; f < 8; ++f) {
        sim.step(1.0f / 60.0f, idle);
    }
    sim.step(1.0f / 60.0f, attack);

    assert(sim.kills() == 10);
    assert(sim.zombies().size() == 540);
}

void test_survivor_movement_and_bounds() {
    mall::HordeSim sim;
    mall::InputState move{};
    move.move_x = 1.0f;
    move.move_y = 1.0f;
    for (int f = 0; f < 300; ++f) {
        sim.step(1.0f / 60.0f, move);
    }
    const auto& s = sim.survivor();
    const auto& b = sim.bounds();
    assert(s.x <= b.max_x - s.radius + 0.001f);
    assert(s.y <= b.max_y - s.radius + 0.001f);
    assert(s.facing_x > 0.6f && s.facing_y > 0.6f);
}

} // namespace

int main() {
    test_spatial_hash_query();
    test_550_zombie_crowd_collision();
    test_550_zombie_melee_knockback_and_kills();
    test_survivor_movement_and_bounds();
    std::cout << "All mall_outbreak_horde tests passed.\n";
    return 0;
}
