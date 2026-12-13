# Mall Outbreak

*Dead Rising*-style 72-Hour Mall Zombie Survival & Combo Crafting built in **C++20 + SDL2** targeting **Linux, Windows, and Xbox One Dev Mode (`.appx`)**.

## Core Loop
- **72-Hour Mall Countdown:** Food Court, Sporting Goods, Hardware Store, Toy Plaza, Rooftop Helipad.
- **Anything-Is-a-Weapon + Combo Crafting:** Combine everyday items into absurd power weapons (*Paddle Saw*, *Electrified Bat*, *Explosive Football*).
- **Massive Hordes:** Spatial-hash grid targeting 300-600+ zombies at 60 FPS.
- **Survivor Escorts, Psychopath Bosses & Achievements (`SDL_GetPrefPath()`).**

## Build (Linux)
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j
./build/mall_outbreak
```
