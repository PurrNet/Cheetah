# PurrNet 3D Arena Demo (Three.js + TypeScript)

Playable deterministic 3D multiplayer Arena demo built with `@purrnet/cheetah`, `@purrnet/three`, and `@purrnet/vite`.

## Features

- **3D Character Controller (`Physics3D.CharacterController`)**: kinematic capsule player controller with slope/step handling, jumping, and smooth rollback prediction.
- **Box3D Rigid Bodies & Trigger Projectiles**: high-speed continuous-collision (`bullet: true`) trigger bullets colliding with swaying static targets via `@on(Physics3D.Touched)`.
- **Deterministic Commands & Views**: `@command resetArena(sender?: Sender)` resets scores, targets, and positions across all peers; `View(() => ...)` drives page-side hit flashes and HUD notifications.
- **Live Multiplayer Rooms**: Open Room, Join Room, and Leave buttons wired directly to `Session.open()`, `Session.join(code)`, and `Session.leave()`.

## Controls

- **WASD / Arrow Keys**: Move
- **Space**: Jump
- **Left Click** (or **F**): Fire bullet

## Running locally

From `web/demos/arena/`:

```bash
npm install
npm run dev
```

To verify lowering, `purrc` compilation, and TypeScript types from the repository root:

```bash
node web/tests/arena_demo_check.mjs
```

## Files

- `src/arena.ts`: simulated TypeScript (`ArenaControls`, `PlayerState`/`Player`, `BulletState`/`Bullet`, `TargetState`/`Target`, `Floor`).
- `src/main.ts`: Three.js scene, lighting, models (`sim.models(...)`), camera, hit bursts, and multiplayer HUD.
- `vite.config.ts`: configures `@purrnet/vite`'s `purr()` plugin.
- `index.html`: canvas and HUD overlay.
