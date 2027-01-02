<!-- Written by the framework's docs tool from its shared page upgrade.md: edit that page and write it again, not this file. -->

# Installing and upgrading

The package and the `purr` command go together: `purr` builds your game, and each version of the package fits one
version of it. A released package downloads its own `purr` the first time it's needed, and the build waits for it.
Each version is kept in its own folder under your local application data (`PurrNet/Cheetah/purr/`), so projects on
different versions don't get in each other's way, and a Unity, a Godot and a web project of one version share it.

## Installing

A new project, with a small game that plays:

```
npm create purr my-game
cd my-game
npm install
npm run dev
```

Or in a Vite project you have:

```
npm install @purrnet/cheetah @purrnet/three three
npm install -D @purrnet/vite
```

and add the plugin to `vite.config.ts`:

```ts
import { defineConfig } from "vite";
import purr from "@purrnet/vite";

export default defineConfig({ plugins: [purr()] });
```

The plugin builds the game when the dev server starts, on each save and before `vite build`, and fetches its `purr`
the first time a build needs it. A build that asks while it comes waits for it.

To draw with something else, install its package in place of `@purrnet/three`:

| Package | What it draws with |
|---|---|
| `@purrnet/three` | Three.js 0.170 and newer |
| `@purrnet/r3f` (with `@purrnet/three`) | React Three Fiber 8.13 and newer with React 18, or 9 with React 19 |
| `@purrnet/babylon` | Babylon.js 7.30 and newer |
| `@purrnet/pixi3d` | PixiJS 3D 0.2.1 and newer, with PixiJS 8.24 or newer |
| `@purrnet/pixi` | PixiJS 8 |
| `@purrnet/phaser` | Phaser 3.60 and newer, or 4 |

## Another purr

A `purr` you built yourself, or a cache of your own on a build server, is named here. It must be the version of the
package, or a development build of it: another one is refused, with both versions.

On a build server, or for one run, name it in the `PURR_COMMAND` environment variable. That comes before the project's own
setting. `PURR_TOOLCHAINS` names the folder downloads are kept in.

The setting is `purr({ purr: "<path to bin/purr>" })` in `vite.config.ts`.

## What purr writes

The build writes `src/game` (the game's module and its types, `game.js` and `game.d.ts`) and keeps it out of git. It
changes with your game, and an edit there doesn't last. On a fresh checkout, run `npm run dev` or `vite build` once
before `tsc`, so the types are there.

## Upgrading

Move the three packages to the new version together:

```
npm install @purrnet/cheetah@latest @purrnet/three@latest
npm install -D @purrnet/vite@latest
```

The next build fetches the new version's `purr` and writes `src/game` again. (If you set `PURR_COMMAND` or
`purr({ purr })`, update it to the matching version or take it out so the plugin uses its own.)

## From 0.60 and older

**A state that `play` or `crossFade` starts** now shows its first frame for a tick before it moves on, so its events, and the
hits they time, come a tick later. If a hit has to land when it did, move its event earlier in the clip.

## From 0.59 and older

**Animations look smoother, and show up to a tick later**: a character's bones now move between ticks, in step with its body.

**`new Bullet(...)` and `Bullet.spawn({ ... })`** now create the whole entity when a `defineEntity` has the class, with its body,
its colliders and its other classes, where they created an object without them before. If two or more have it, both are an
error: spawn the one you mean, like `BulletEntity.spawn({ ... })`. To keep an object without a body, give it an entity of its
own, `export const Ghost = defineEntity({ bullet: Bullet })`, and call `Ghost.spawn({ ... })`.

**A `rotation` given to the `spawn` of an entity with a 2D body** now turns it. Before, it did nothing.

## From 0.58 and older

Players now hear each other's inputs a little before the tick they're for. A changed client could see an input early and
answer it. Turn **Early Inputs** off in [the game's settings](settings.md) where that would be unfair, such as in a game
decided by what two players do in the same tick.

**A `TilemapCollider` or a `ChainCollider`** is now one collider to what touches it, and to `raycastAll` and `castAll`, where
each of its shapes was met by itself before. Code that worked around that, such as a count of the tiles touched, can go.

**`Physics2D.sweep`** along a floor made of several bodies no longer meets the next one of them as a wall, and neither does a
`Physics2D.cast` with a `skin`.

A program of your own in C that runs matches with `purr/session.h` sends packets where it sent local data. Each packet has a
type, a number you choose:

| Before | Now |
|---|---|
| `purr_session_listen_data(s, receive, user)` | `purr_session_hear_packets(s, &type, 1, receive, user)`. `receive` is given the packet's type in place of the sender's connection |
| `purr_session_send_data(s, data, size)` | `purr_session_send_packet(s, type, NULL, 0, data, size)`, which returns `PURR_PACKET_SENT` or why it wasn't sent |
| `purr_session_data_generation(s)` | `purr_session_generation(s)` |

## From 0.55 and older

A match no longer starts by itself as a level loads: it starts when
[something starts it](network.md#what-starts-a-match), the start flags or your code. With no flag set and no call to
`Session`, pressing Play starts no match and spawns no player.

- **`Simulation.load`** used to start a match of the page's own. Add `start: true` to its options to keep that, or let your menu
  call `Session.start()`, `Session.open()` or `Session.join(code)`. In no match, `Session.open()` starts one.
- **`hosting`** has two more choices, `"dedicated-server"` and `"single-player"`.

## From PurrNet Simulation (0.15 and older)

Replace `@purrnet/simulation` with `@purrnet/cheetah` in `package.json` and in your imports, then `npm install`.
