# PurrNet web game (React Three Fiber)

A multiplayer game in TypeScript: `@purrnet/cheetah` runs it, `@purrnet/r3f` shows it with React Three Fiber.

- `npm run dev`: builds the game and starts Vite. It builds again on each save.
- `npm run build`: the game and the page, ready to publish, then the type check.
- `npm run share`: builds the game, puts it online and prints a link anyone can play it at. No account is needed. Run it
  again to update the same link.

## Files

- `src/runner.ts`: the game. Every machine in the match runs it the same way.
- `src/controls.ts`: a player's input each tick.
- `src/invite.ts`: the Invite button, which opens the match and copies a link that joins it. Keep it in your own game.
- `src/App.tsx`: the page. What each runner looks like, the camera, the HUD.
- `src/game/`: written by `@purrnet/vite`, ignored by git.

The build finds the game's classes in every file `tsconfig.json` includes, even one the page doesn't import. Delete
`src/runner.ts` and `src/controls.ts` when you write your own.

The guide and the API are in `node_modules/@purrnet/cheetah/README.md` and its `docs/`, and the components and hooks in
`node_modules/@purrnet/r3f/README.md`.
