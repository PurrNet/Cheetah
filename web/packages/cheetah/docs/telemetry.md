<!-- Written by the framework's docs tool from its shared page telemetry.md: edit that page and write it again, not this file. -->

# Telemetry

Cheetah sends us anonymous usage data, so we know which engine versions to support and what to work on.

## What is sent

| When | What |
|---|---|
| You start the dev server | Cheetah's version, Vite's version and your operating system |
| A page opens a room, or is in a match with others | Cheetah's version, how it's connected (such as `Consensus` or `Direct`) and how many players are in it |

Each also says whether it came from the dev server or a built page, and has a random ID. Your own is made once on your machine. A
player's is made by your game's page and kept in their browser's local storage, as `purrnet_installation`. Nothing in it says which
project it is.

We never send names, room codes, file names, code or anything a player types. Our server doesn't store IP addresses with it.

Builds of your game send the second row too, from your players' machines. Mention it in your game's privacy policy, or turn it off.

## Turn it off

Set it in `vite.config.ts`, then build your game again. It's off for everyone who works on the project:

```ts
plugins: [purr({ telemetry: false })]
```

## Never sent

- By a browser with no window or run by a program, or by a dedicated server
- By a dev server where the `CI` environment variable is `true`
- By a page built without `@purrnet/vite`

- For a match you play alone, unless you open a room for it
