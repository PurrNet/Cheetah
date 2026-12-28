# PurrNet Cheetah for the Web

Add multiplayer prediction and rollback to a TypeScript game. Use Node.js 24.22.1 or newer.

**Docs**: [purrnet.dev/docs/cheetah](https://purrnet.dev/docs/cheetah)

## Install with a coding agent

The current setup steps, as commands and file edits, are at `https://purrnet.dev/api/mcp?engine=three-js`.
Read that page before installing.

It needs no account. The address is also an [MCP server](https://purrnet.dev/docs/services/ai-assistants), for searching the docs.

## Install in an existing Vite project

```sh
npm install @purrnet/cheetah
npm install -D @purrnet/vite
```

In `vite.config.ts`, import the plugin and add `purr()` to your existing plugins. Keep your other Vite settings.

```ts
import { defineConfig } from "vite";
import purr from "@purrnet/vite";

export default defineConfig({ plugins: [purr()] });
```

Then add the package for what draws your game:

| Drawn with | Package |
|---|---|
| Three.js | [`@purrnet/three`](packages/three/README.md) |
| React Three Fiber | [`@purrnet/r3f`](packages/r3f/README.md) |
| Babylon.js | [`@purrnet/babylon`](packages/babylon/README.md) |
| PixiJS 3D | [`@purrnet/pixi3d`](packages/pixi3d/README.md) |
| PixiJS | [`@purrnet/pixi`](packages/pixi/README.md) |
| Phaser | [`@purrnet/phaser`](packages/phaser/README.md) |

See also the [simulation API](packages/cheetah/README.md) and [Vite options](packages/vite/README.md).

## Start a new project

The [starter](packages/create-purr/README.md) is a small 3D game drawn with Three.js. For another, add
`-- --renderer` and `r3f`, `babylon`, `pixi3d`, `pixi` or `phaser` to the first line (the last two are 2D).

```sh
npm create purr my-game
cd my-game
npm install
npm run dev
```
