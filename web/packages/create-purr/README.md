# `create-purr`

Makes a ready-to-run multiplayer game project with Vite and TypeScript, 3D or 2D, drawn with the library you pick. Needs Node.js 24.22.1 or newer.

**Docs**: [purrnet.dev/docs/cheetah](https://purrnet.dev/docs/cheetah)

## Install with a coding agent

The current setup steps, as commands and file edits, are at `https://purrnet.dev/api/mcp?engine=three-js`.
Read that page before installing.

It needs no account. The address is also an [MCP server](https://purrnet.dev/docs/services/ai-assistants), for searching the docs.

## Make a game

```bash
npm create purr my-game
cd my-game
npm install
npm run dev
```

That one is 3D, with Three.js. For another, add `-- --renderer` and its name:

```bash
npm create purr my-game -- --renderer phaser
```

| `--renderer` | Game | Drawn with |
|---|---|---|
| `three` | 3D | Three.js |
| `r3f` | 3D | React Three Fiber |
| `babylon` | 3D | Babylon.js |
| `pixi3d` | 3D | PixiJS 3D |
| `pixi` | 2D | PixiJS |
| `phaser` | 2D | Phaser |

The starter has the newest version of each. Your own page can have an older one:

| Package | Versions |
|---|---|
| `@purrnet/three` | Three.js 0.170 and newer |
| `@purrnet/r3f` | React Three Fiber 8.13 and newer with React 18, or 9 with React 19 |
| `@purrnet/babylon` | Babylon.js 7.30 and newer |
| `@purrnet/pixi3d` | PixiJS 3D 0.2.1 and newer, with PixiJS 8.24 or newer |
| `@purrnet/pixi` | PixiJS 8 |
| `@purrnet/phaser` | Phaser 3.60 and newer, or 4 |

## From a checkout

`--packages` takes the folder of a checkout: the `Cheetah-Web` checkout's root (the released packages, built), or the
framework's repository, its root or its `web/` folder. Run it from wherever you like:

```bash
node <checkout>/packages/create-purr/index.mjs my-game --packages <checkout>          # Cheetah-Web
node <repository>/web/packages/create-purr/index.mjs my-game --packages <repository>  # the framework's repository
cd my-game
npm install
npm run dev
```

The project depends on the checkout's packages by path, and its `.npmrc` (`install-links=true`, written by
`create-purr`) makes every `npm install` copy them into `node_modules`, also one that adds a package later (`npm
install -D playwright`): linked in place, they'd look for their own dependencies in the checkout.

- **`Cheetah-Web`**: `@purrnet/vite` fetches the matching `purr` on the first build.
- **The framework's repository**: its packages need building first, in its `web/` folder (`npm ci`, then `npm run
  build`), and `PURR_COMMAND` set to the absolute path of an installed `purr` that matches the checkout (or `purr` on
  `PATH`). The compiler must support `purr web`. If it reports `unknown command 'web'`, check the path in the
  error and update `PURR_COMMAND` or the higher-priority `purr` option in `vite.config.ts` before restarting Vite.

## The project

- `npm run dev`: compiles the simulation to WebAssembly and starts the Vite dev server.
- `npm run build`: builds the simulation + production bundle (`vite build`) and type-checks with `tsc`.
- `npm run preview`: serves the build, as a test does. Its page plays alone: rooms work on `npm run dev`'s pages and on the
  link of `npm run share`.
- `npm run share`: builds the game, puts it online and prints a link anyone can play it at, with no account. Run it again to
  update the same link. The link is temporary: it stays up until nobody has played it for 7 days.

The **Invite** button on the page opens the match to others and copies a link that joins it. It is `src/invite.ts`, which
works with any renderer: keep it when you replace the starter's game.

`src/runner.ts` defines the runner, `src/controls.ts` defines its input and `src/main.ts` draws it (`src/App.tsx` with React).
When replacing the game, remove both starter simulation files or edit them in place. The build
discovers classes in files included by `tsconfig.json` even if the page never imports them. See `node_modules/@purrnet/cheetah/README.md`
for the TypeScript simulation guide and API, and its `docs/testing.md` for headless tests. `AGENTS.md` and `.mcp.json` are notes and
the docs server for coding tools. The game doesn't need them.
