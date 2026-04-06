# Rogue Flight — Design Document

A roguelike 3D spaceflight game. Think Star Wars Squadrons.
Setting, themes, and tone are experimental — they will evolve through playtesting.

---

## Core Game Loop

1. Fight enemies
2. Find upgrade materials
3. Find blueprints for new components
4. Use materials to build from blueprints — upgrade your ship how you want
5. Explore new areas
6. Repeat

Materials can be used to manufacture **munitions**, **upgrades**, or **repairs**.

---

## Architecture

Uses `3d_engine` (sibling repo) as the rendering/window layer.

```
rogue_flight/
├── src/
│   ├── main.cpp           # Entry point, game loop
│   ├── flight/            # Flight model, physics
│   ├── combat/            # Weapons, shields, damage
│   ├── ai/                # Enemy behaviour
│   ├── world/             # Sector generation, encounter setup
│   ├── ui/                # HUD, menus
│   └── meta/              # Progression, save/load
├── assets/
│   ├── shaders/
│   ├── models/
│   └── textures/
└── CMakeLists.txt
```

---

## Build

```bash
cd ~/Desktop/code/cpp/rogue_flight
cmake -B build -S .
cmake --build build
./build/rogue_flight
```

Requires `3d_engine` checked out at `~/Desktop/code/cpp/3d_engine/`.
