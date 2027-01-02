# `@purrnet/vite`

Vite plugin for PurrNet Cheetah web games. Lowers simulated TypeScript (`Simulated`, `Input`, `MatchEvent`, `@simulate`, `@on`, `@command`, `View(() => ...)`) to Purr, compiles the deterministic WebAssembly module via `purr web`, emits `src/game/game.js` + `src/game/game.d.ts`, and strips simulated bodies from the browser bundle while preserving `@view`, `@local`, and `View(() => ...)` code.

**Docs**: [purrnet.dev/docs/cheetah](https://purrnet.dev/docs/cheetah)

## Install with a coding agent

The current setup steps, as commands and file edits, are at `https://purrnet.dev/api/mcp?engine=three-js`.
Read that page before installing.

It needs no account. The address is also an [MCP server](https://purrnet.dev/docs/services/ai-assistants), for searching the docs.

## Setup (`vite.config.ts`)

```ts
import { defineConfig } from "vite";
import purr from "@purrnet/vite";

export default defineConfig({
  plugins: [purr({ tickRate: 60, maxPlayers: 4 })],
});
```

## Options

`purr({ ... })` takes these, all optional. An option it doesn't know, or a value it can't use, stops the build with what to write.

| Option | Default | Meaning |
|---|---|---|
| `tickRate` | `60` | Match ticks per second, a whole number of at least 1 |
| `maxPlayers` | `16` | Most players in a match, the host included. The next one to join is refused with the reason `"full"` |
| `title` | `package.json`'s `name` | The game's name |
| `pixels` | `false` | For 2D games: the match counts in the page's pixels, y down, as Phaser and PixiJS do. A sprite's place on the page is its place in the match, and a meter is 100 pixels to `Physics2D` |
| `mode` | `"debug"` for `vite dev`, `"distribution"` for `vite build` | `"debug"`, `"release"` (optimized, keeps names) or `"distribution"` (optimized and smallest) |
| `timeout` | `5` | Seconds a silent player stays in the match before they're dropped, and that players wait for a silent host. A whole number from 2 to 3600 |
| `lateJoiners` | `"checked"` | How a player who joins a [Consensus](https://purrnet.github.io/Cheetah/consensus.html?engine=web#late-joiners) match under way gets its state. `"checked"`: their page plays every tick since the start itself, so a cheater can't give them a false one, and takes a player's copy only if that would take longer than `lateJoinLimit`. `"always-checked"` never takes a copy. `"never-checked"` takes one right away, for the fastest joins |
| `lateJoinLimit` | `20` | With `"checked"`, how many seconds that may take, from 1 to 3600 |
| `maxRewind` | `0` (off) | Seconds of collider history for lag compensation (`{ rewind: true }` on bodies and queries) |
| `prediction` | `"rollback"` | How clients keep up. `"rollback"` guesses other players' inputs and runs ticks again when a guess was wrong. `"delay"` never guesses, and delays input until it reaches the host in time. `"owned"` predicts what this player owns (and its children), and shows everything else from the host's confirmed ticks |
| `predictionRange` | everything is predicted | With `"rollback"`, how far from this player's entities a client predicts, in world units. Entities farther away show their last confirmed state |
| `earlyInputs` | `true` | With `"rollback"`, players hear each other's inputs a little before the tick they're for, as they reach the host or the relay. Clients then guess less, and other players look more up to date. Set it to `false` in a game where a changed client that sees an input a moment early would be unfair |
| `hostMigration` | `false` | Moves the match to another player when the host leaves. Needs PurrLay or a relay, and can't be used with hidden state (`Visibility`, `Chunks`) |
| `propagateOwnership` | `true` | Gives an entity's owner to its children too, and takes it from them with it |
| `authenticator` | none: anyone may join | The module that checks who joins, like `"./src/auth.ts"`, exporting a class that extends `MatchAuthenticator` ([Who may join a match](https://purrnet.github.io/Cheetah/who-joins.html?engine=web)). Dedicated servers use the same one |
| `telemetry` | `true` | Sends PurrNet anonymous usage data, from the dev server and the built game ([what is sent](https://purrnet.github.io/Cheetah/telemetry.html?engine=web)) |
| `out` | `"src/game"` | Folder for the generated module the page imports, relative to the project root |
| `purr` | this package's own | Path to a `purr` to build with, in place of the one this package fetches |

What the page passes at run time (`relay`, `projectKey`, `hosting`, `region`, `desyncCheck`, `canvas`) are `Simulation.load`'s options, in [`@purrnet/cheetah`'s README](https://www.npmjs.com/package/@purrnet/cheetah#simulation-and-loadoptions).

## Shared simulation libraries

Keep a library in the project as `.purr` files, or list a package such as `../combat` in the
project's `purr.packages`. The library's namespace is available in simulated TypeScript.
For example, `Combat.CalculateDamage` appears as `Combat.calculateDamage`, and `Combat.Stats`
keeps its name. No import is needed.

Vite and `purr-server build` write `src/purr.generated.d.ts`. Start Vite before type checking a
fresh checkout. The development server watches the project and resolved packages for edits.
Keep the generated file out of source control. The shared code runs in the simulation.

## Workflow notes

- **`npm run dev`**: builds the simulation on startup, serves with `Cross-Origin-Opener-Policy` / `Cross-Origin-Embedder-Policy` headers for threaded WebAssembly, rebuilds on save, and reports lowering/compiler diagnostics in Vite's error overlay at the TypeScript file and line.
- **The order a tick's methods run in**: with the dev server running, open `/@purrnet/vite/schedule` on it (`http://localhost:5173/@purrnet/vite/schedule`). It lists each method with what it reads and writes, which it waits for and why, and what keeps one on one thread. A name opens your editor at its line.
- **What a tick costs**: with the game open, open `/@purrnet/vite/profiler` on the dev server in another tab. It lists how long each method of a tick and each view took, slowest first, with what rollbacks cost and the last 16 seconds as bars. It sees any page of the dev server that plays the game, a phone's too. The game is timed only while this page is open with Record on.
- **`npm run build`**: runs `vite build` first (which writes `src/game/game.js` and `src/game/game.d.ts`), then `tsc --noEmit`. On a fresh checkout, run `vite build` (or start `vite dev`) before running `tsc --noEmit` so `src/game/game.d.ts` exists.
- **`npm run preview`** (`vite preview`): serves the built `dist/` with the same headers. A test serves it this way ([Testing a game](https://purrnet.github.io/Cheetah/testing.html?engine=web)).
- **Toolchain**. Vite uses the `purr` that `PURR_COMMAND` or `PURR` names, then `purr({ purr })` in the config. With no override, a released package fetches its matching compiler once per version. A source checkout with no archives in `purr.json` uses `PATH` instead.
  If you see `unknown command 'web'`, check the executable named in the error. Set `PURR_COMMAND` to the absolute path of the matching Cheetah installation's `bin/purr` (`bin/purr.exe` on Windows). Update the config path if present, then restart Vite.
- **Dedicated servers**: the `purr-server` command, and `buildDedicatedServer` / `spawnDedicatedServer` from this package, build and run the game as a headless native server.

## Matching the browser build

`npx purr-server build` and `npx purr-server run` read `title`, `pixels`, `tickRate`, `maxPlayers`, `timeout`,
`maxRewind`, `prediction`, `predictionRange`, `earlyInputs`, `hostMigration`, `propagateOwnership` and `authenticator` from the production build's `purr(...)` in Vite config.
Explicit command-line or `buildDedicatedServer` options take precedence. Keep the simulation settings
identical on both sides so the server accepts the browser's build.

The server defaults to debug for `vite dev`. For the default `vite build`, use `--distribution`
to strip symbols or `--release` to keep them. Both use the same simulation identity.
To use a local relay, pass `--relay ws://127.0.0.1:5280` to `npx purr-server run`. When starting
the compiled executable directly, set the `PURR_RELAY` environment variable to that URL.

## Consensus rooms

Unless a page is loaded with `hosting: "player-hosted"`, it opens rooms no player hosts ([`@purrnet/cheetah`'s README](https://www.npmjs.com/package/@purrnet/cheetah#consensus-rooms)). With no `projectKey`, rooms work on the dev server's pages and on a temporary link (`npm run share`), and `npm run build` warns that they won't on any other site. With one, your PurrNet project must know the build that opens a room:

- **`npm run dev`** registers the build when the page opens a room. The first time, `Session.open()` is refused with a link. Open it, sign in to purrnet.dev as a member of the project, then open the room again.
- **`npm run build`** registers what it built, with the same sign-in. It reads `projectKey` from your `Simulation.load` call, as text or as a variable like `import.meta.env.VITE_PURRNET_PROJECT`, and warns if it can't register.
- **On a build machine**, set `PURR_CONSENSUS_PUBLISHER_TOKEN` to a publisher token from the project's Relay page on purrnet.dev.

The sign-in is kept in your user folder, never in the project or the built page.

## A relay on this machine: `npx purr-relay`

Players find each other's matches through a relay. By default that's PurrLay, over the internet. To play on a LAN, or
with no internet at all, run Purr's own relay on one machine of the network:

```bash
npx purr-relay
# ws://192.168.1.20:5280
# Load the game with { relay: "ws://192.168.1.20:5280", hosting: "player-hosted" } on each machine on this network; Ctrl+C stops the relay.
```

and give every machine's page that address:

```ts
const sim = await Simulation.load(game, { scene, canvas, relay: "ws://192.168.1.20:5280", hosting: "player-hosted" });
Session.open();            // the host; the others Session.join(code) with the host's sim.status.room
```

- The relay only introduces the players: their packets then go straight between their browsers, so it costs the
  machine nearly nothing. It needs Node and nothing else, and runs until Ctrl+C.
- It listens on port 5280. Another port: set `PORT` (`PORT=5281 npx purr-relay`; in PowerShell `$env:PORT=5281; npx
  purr-relay`). A port in use, or a machine on no network, is said with what to do.
- Serve the page over `http://` on the LAN (`vite --host`, or `vite preview --host`): a page served over `https://`
  can't reach a `ws://` relay.
- Players on different networks need PurrLay, the default.
- A test with no internet starts it the same way ([Testing a game](https://purrnet.github.io/Cheetah/testing.html?engine=web#two-machines)).
