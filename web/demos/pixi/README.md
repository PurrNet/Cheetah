# PurrNet Cheetah with PixiJS

A small 2D multiplayer game drawn with [PixiJS](https://pixijs.com) instead of Three.js: run, jump and throw balls at crates.

```bash
npm install
npm run dev
```

A/D or the arrows run, W, Up or Space jumps, a click throws at the pointer. Open Room gives a code others join with.

- `src/crates.ts`: the game, simulated TypeScript with `Physics2D`. Its `@view` methods are handed PixiJS containers.
- `src/main.ts`: the page, with a PixiJS model for each kind of entity.

[`@purrnet/pixi`](../../packages/pixi/README.md) connects the two. For a game of your own, start with
`npm create purr my-game -- --renderer pixi`.
