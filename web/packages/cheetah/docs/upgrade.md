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

## From PurrNet Simulation (0.15 and older)

Replace `@purrnet/simulation` with `@purrnet/cheetah` in `package.json` and in your imports, then `npm install`.
