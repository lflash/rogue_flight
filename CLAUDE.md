# CLAUDE.md — rogue_flight

A roguelike 3D spaceflight game. See DESIGN.md for game design and phases.
Uses `3d_engine` (at `~/Desktop/code/cpp/3d_engine/`) as the rendering library.

## Build

```bash
cmake -B build -S .
cmake --build build
./build/rogue_flight
```

Requires `3d_engine` checked out at `~/Desktop/code/cpp/3d_engine/`.

## Working Style

- **Ask before acting on anything ambiguous.** Design decisions (setting, mechanics) belong to the user.
- **Read before writing.** Understand existing code before suggesting changes.
- **Don't add unrequested features.**
- **Commit after each completed phase.**
- **Phases are in DESIGN.md** — implement in order.

## Structure

- `src/main.cpp` — entry point and game loop
- `src/flight/` — flight model and physics
- `src/combat/` — weapons, shields, damage
- `src/ai/` — enemy behaviour
- `src/world/` — sector and encounter generation
- `src/ui/` — HUD and menus
- `src/meta/` — progression and save/load
- `assets/` — shaders, models, textures
