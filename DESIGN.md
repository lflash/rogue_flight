# Rogue Flight — Design Document

A roguelike 3D spaceflight game. Tight 6DoF flight, emergent combat, and a
deep equipment system built around scavenging materials and crafting upgrades.

Setting, themes, and tone are experimental — they will evolve through playtesting.

---

## Concept

You fly a customised fighter through procedurally generated sectors. Each run is a
loop of combat, scavenging, and crafting. You find blueprints, collect materials,
and build exactly the ship you want — then push deeper until you die or clear the run.

The emphasis is on **feel first**: flight and combat must be satisfying before
any meta-layer is built on top.

---

## Pillars

1. **Flight first** — controls and physics should feel responsive and weighty
2. **Meaningful craft** — blueprints + materials give the player agency, not just
   stat bumps; you decide what to build and when
3. **Roguelike structure** — no two runs the same; permadeath; meaningful choices
4. **Emergent narrative** — setting/faction/encounter variety creates stories naturally
5. **Readable 3D** — enemies, threats, and space must be legible at a glance

---

## Core Game Loop

```
Fight enemies
    ↓
Collect materials from debris / salvage
    ↓
Find blueprints in exploration zones
    ↓
Craft: upgrades / munitions / repairs
    ↓
Fly deeper → harder enemies → better materials
    ↓
(death resets the run; blueprints and some unlocks persist)
```

Each loop iteration is roughly one **sector** — a self-contained zone with
encounters, hazards, and at least one salvage or station opportunity.

---

## Core Systems

### Flight Model
- 6DoF: pitch, yaw, roll + thrust
- Flight-assist damping (toggleable) — arcade feel, Newtonian movement
- Speed cap enforced by thrust
- Directional shields: front/rear/side arcs take different damage ratios

### Combat
- Lead-indicator targeting reticle
- Weapons generate heat; sustained fire risks shutdown
- Enemy AI roles: interceptor, escort, patrol, swarm drone, capital gunship
- Countermeasures: boost, chaff, hard break turns

### Materials
Materials are the core resource. Collected by:
- Destroying enemies (hull fragments, components)
- Salvaging wrecks and debris fields
- Completing encounters with bonus objectives ("destroy engines, not hull")
- Trading at stations

Material types (provisional):
| Tier | Examples | Source |
|------|---------|--------|
| Common | Hull Plate, Wiring, Coolant | Any wreck |
| Uncommon | Composite Alloy, Capacitor Array | Named enemies, salvage pods |
| Rare | Voidsteel, Exotic Cell | Deep sectors, boss drops |
| Crafted | varies | Built from lower tiers |

### Blueprints
Blueprints define what can be built. Found by:
- Exploring derelict stations and wrecks
- Purchasing from traders
- Dropping from elite enemies
- Unlocked permanently in the meta-progression pool (persist across runs)

A blueprint specifies: **component type**, **material cost**, **stat profile**.
You can hold multiple blueprints for the same slot and choose which to build.

### Crafting & Manufacturing
At a station or using a carried fabricator (late-game item):
- **Upgrades** — ship modules built from blueprints + materials
- **Munitions** — missiles, mines, special ammo; consumed on use
- **Repairs** — spend materials to restore hull/shield integrity

Crafting is a deliberate choice: the same materials that repair your hull
could instead build a weapon. Scarcity creates tension.

### Ship Customisation
Ships have **slots** that accept modules built from blueprints:

```
[ Engines ]   [ Reactor ]   [ Shield Gen ]
[ Primary Weapon ]   [ Secondary Weapon ]   [ Utility ]
[ Hull Plating (3 slots) ]
```

Modules have stat profiles (damage, fire rate, heat, weight, power draw).
Heavier loadouts affect handling. Power draw caps total equipment.
No two ships need to be built the same way.

### Roguelike Structure
- **Sector map**: node graph, encounter type visible, details hidden
- **Encounter types**: dogfight, escort, salvage run, stealth pass, anomaly, boss
- **Between sectors**: station stop — repair, trade, craft, choose next route
- **Run structure**: 5–7 sectors per run, escalating difficulty and material quality
- **Permadeath**: ship and carried materials lost on death
- **Meta-progression**: blueprints discovered in a run are added to the unlock pool;
  future runs can find them more readily. Starting ship variants unlock over time.

### Procedural Generation
- Sector layouts (node graph with branch choices)
- Enemy faction + composition per encounter
- Station inventory (seeded, rerolls per visit)
- Environmental hazards: asteroid fields, nebulae, EMP zones, gravity wells
- Wreck and salvage pod placement

---

## Setting (TBD — experimenting)

Options under consideration:
- Far-future space opera (Star Wars / BSG tone)
- Grimy near-future corporate warfare
- Alien / bio-mechanical aesthetic
- Retro pulp sci-fi (Flash Gordon / Buck Rogers)

Nothing is locked. Mechanics come first; setting wraps around them.

---

## Architecture

Uses `3d_engine` (sibling repo) as the rendering/window layer.

```
rogue_flight/
├── src/
│   ├── main.cpp              # Entry point, game loop
│   ├── flight/               # Flight model, physics
│   │   └── ship.h/cpp        # Ship state, 6DoF integration
│   ├── combat/               # Weapons, shields, damage
│   ├── ai/                   # Enemy behaviour (roles, intercept, swarm)
│   ├── world/                # Sector generation, encounter setup
│   ├── inventory/            # Materials, blueprints, crafting
│   ├── ui/                   # HUD, menus, reticle
│   └── meta/                 # Progression, save/load, unlock pool
├── assets/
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

Requires `3d_engine` at `~/Desktop/code/cpp/3d_engine/`.

---

## Implementation Phases

### Engine / Foundation (done)
- ✅ Phase 1 — Ship on screen, 6DoF flight model, chase camera

### Combat Loop
- **Phase 2** — Weapons: projectile, hit detection, enemy destroyed state
- **Phase 3** — One enemy with intercept AI, health, death
- **Phase 4** — Win/lose state, single encounter loop
- **Phase 5** — HUD: speed, heat, shield arcs, target reticle, lead indicator

### World & Progression
- **Phase 6** — Sector map + multi-encounter run structure
- **Phase 7** — Materials: drop on kill, player inventory
- **Phase 8** — Blueprints: find, store, display
- **Phase 9** — Crafting: station screen, build modules, repair
- **Phase 10** — Ship slots: equip modules, stat effects on flight/combat

### Polish & Meta
- **Phase 11** — Procedural sector generation
- **Phase 12** — Multiple enemy types + boss encounter
- **Phase 13** — Meta-progression: blueprint unlock pool, persist across runs
- **Phase 14** — Setting pass: visual identity, audio, factions
