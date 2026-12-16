#include <cassert>
#include <cmath>
#include <cstdint>
#include <vector>

struct SmokeZombie {
    float x;
    float y;
    float hp;
};

int main() {
    std::vector<SmokeZombie> horde;
    for (int i = 0; i < 60; ++i) {
        float ang = i * 0.4f;
        float rad = 220.0f + (i % 5) * 45.0f;
        horde.push_back({640.0f + std::cos(ang) * rad, 360.0f + std::sin(ang) * rad, 100.0f});
    }
    assert(horde.size() == 60);
    assert(horde.front().hp == 100.0f);
    return 0;
}
