#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>

#include "horde.hpp"

#define CHECK(cond)                                                                 \
    do {                                                                            \
        if (!(cond)) {                                                              \
            std::fprintf(stderr, "CHECK failed: %s (%s:%d)\n", #cond, __FILE__, __LINE__); \
            std::abort();                                                           \
        }                                                                           \
    } while (false)

namespace {

void test_horde_spawn_and_bounds() {
    mall::HordeSimulation sim;
    sim.spawn_ring(450, 640.0f, 360.0f, 180.0f, 460.0f);
    CHECK(sim.zombies().size() == 450);
    CHECK(sim.alive_count() == 450);

    const auto& b = sim.bounds();
    for (const auto& z : sim.zombies()) {
        CHECK(z.x >= b.min_x && z.x <= b.max_x);
        CHECK(z.y >= b.min_y && z.y <= b.max_y);
        CHECK(z.hp == 100.0f);
    }
}

void test_spatial_hash_separation() {
    mall::HordeSimulation sim;
    sim.add_zombie({640.0f, 360.0f, 0.0f, 0.0f, 100.0f});
    sim.add_zombie({640.0f, 360.0f, 0.0f, 0.0f, 100.0f});

    for (int i = 0; i < 20; ++i) {
        sim.step(640.0f, 360.0f, 1.0f / 60.0f);
    }

    const auto& zs = sim.zombies();
    const float dist = std::hypot(zs[0].x - zs[1].x, zs[0].y - zs[1].y);
    CHECK(dist > 8.0f);
}

void test_knockback_and_damage() {
    mall::HordeSimulation sim;
    sim.add_zombie({670.0f, 360.0f, 0.0f, 0.0f, 100.0f});  // Within 80px radius
    sim.add_zombie({900.0f, 360.0f, 0.0f, 0.0f, 100.0f});  // Outside radius
    sim.add_zombie({650.0f, 360.0f, 0.0f, 0.0f, 40.0f});   // Lethal hit

    const int hit = sim.apply_knockback(640.0f, 360.0f, 80.0f, 420.0f, 50.0f);
    CHECK(hit == 2);
    CHECK(sim.alive_count() == 2);
    CHECK(sim.zombies()[0].vx > 100.0f);
    CHECK(sim.zombies()[0].hp == 50.0f);
    CHECK(sim.zombies()[1].vx == 0.0f);
    CHECK(sim.zombies()[1].hp == 100.0f);
    CHECK(!sim.zombies()[2].alive());

    const float x_before = sim.zombies()[0].x;
    sim.step(640.0f, 360.0f, 1.0f / 60.0f);
    CHECK(sim.zombies()[0].x > x_before);

    // Dead zombie should not be re-hit in subsequent spatial queries.
    const int hit_again = sim.apply_knockback(640.0f, 360.0f, 80.0f, 100.0f, 0.0f);
    CHECK(hit_again == 1);
}

void test_large_horde_stability() {
    mall::HordeSimulation sim;
    sim.spawn_ring(500, 640.0f, 360.0f, 120.0f, 440.0f);
    for (int frame = 0; frame < 120; ++frame) {
        sim.step(640.0f, 360.0f, 1.0f / 60.0f);
    }
    const auto& b = sim.bounds();
    for (const auto& z : sim.zombies()) {
        CHECK(std::isfinite(z.x) && std::isfinite(z.y));
        CHECK(z.x >= b.min_x && z.x <= b.max_x);
        CHECK(z.y >= b.min_y && z.y <= b.max_y);
    }
}

}  // namespace

int main() {
    test_horde_spawn_and_bounds();
    test_spatial_hash_separation();
    test_knockback_and_damage();
    test_large_horde_stability();
    return 0;
}
