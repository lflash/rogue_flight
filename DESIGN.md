# Rogue Flight — Design Document

A roguelike 3D spaceflight game. Think Star Wars Squadrons meets roguelike structure:
procedurally generated missions, permadeath, tight 6DoF flight, and emergent stories
through run variety.

Setting, themes, and tone are experimental — they will evolve through playtesting.

---

## Concept

You fly a single fighter through a sequence of procedurally generated sectors.
Each run is a loop of combat, exploration, and ship building.

The emphasis is on **feel**: the flight model should be satisfying before anything else.

---

## Core Game Loop

1. Fight enemies
2. Find upgrade materials in the environment
3. Explore new areas
4. Find blueprints for new components
5. Use materials to build from blueprints — upgrade your ship how you want
6. Repeat with harder enemies and better rewards

Materials can be used to manufacture **munitions**, **upgrades**, or **repairs**.

---

## Pillars

1. **Flight first** — controls and physics should feel responsive and weighty
2. **Roguelike structure** — no two runs the same; meaningful choices; permadeath
3. **Emergent narrative** — setting/faction/encounter variety creates stories naturally
4. **Readable 3D** — enemies, threats, and space must be legible at a glance

---

## Setting (TBD — experimenting)

Options under consideration:
- Far-future space opera (Star Wars / BSG tone)
- Grimy near-future corporate warfare
- Alien / bio-mechanical aesthetic
- Retro pulp sci-fi (Flash Gordon / Buck Rogers)

Nothing is locked. Mechanics come first; setting wraps around them.

---

## Core Systems

### Flight Model
- 6DoF: pitch, yaw, roll + strafe/thrust
- Newtonian with optional flight-assist dampening (toggle)
- Speed cap enforced by thrust, not physics (feels arcade, moves Newtonian)
- Shield arcs: front/rear/sides take different damage (directional shielding)

### Combat
- Lead-indicator targeting reticle
- Heat/energy weapon system (fire rate vs. heat buildup)
- Countermeasures: chaff, boost, hard turns
- Enemy AI: intercept, escort, patrol, swarm roles

### Roguelike Structure
- Sector map: choose next node (encounter type visible; details hidden)
- Encounter types: dogfight, escort, stealth pass, debris salvage, anomaly
- Between sectors: restock, repair, upgrade at stations
- Meta-progression: unlock ship variants, starting loadouts, faction perks

### Procedural Generation
- Sector layouts (node graph)
- Enemy composition per encounter
- Station inventory
- Environmental hazards (asteroid fields, nebulae, debris)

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

---

## Phases

- **Phase 1** — Get a ship mesh on screen, fly it with keyboard input ✅
- **Phase 2** — Flight model: thrust, drag, rotation ✅
- **Phase 3** — One enemy, basic intercept AI, shooting
- **Phase 4** — Single-sector encounter loop (win/lose state)
- **Phase 5** — Sector map + multi-encounter run
- **Phase 6** — HUD: speed, shields, target reticle
- **Phase 7** — Procedural encounter generation
- **Phase 8** — Meta-progression skeleton
