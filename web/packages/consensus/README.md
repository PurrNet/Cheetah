# `@purrnet/consensus`

Checks the results of PurrNet Cheetah's Consensus matches on your own servers, before you grant a rank or a reward.

In a [Consensus room](https://purrnet.dev/docs/cheetah/consensus) the relay signs what every player pressed in every
tick, and purrnet.dev keeps it. This package reads a match from there with your project's secret key, runs it again on
your machine and says what it came to. No player's machine is asked, so none can lie about it.

```bash
npm install @purrnet/consensus
```

```ts
import { ConsensusServer } from "@purrnet/consensus";

const consensus = new ConsensusServer({
    secretKey: process.env.PURRNET_SECRET_KEY!,   // sk_..., from the project's API keys page
    replays: "replays",                           // the builds you released (see below)
});

let after = await load();                         // where you were: null the first time
for (;;) {
    const { matches, next, more } = await consensus.list({ after });
    for (const match of matches) {
        const checked = await consensus.check(match);
        if (checked.outcome === "finished") await grant(match.id, checked.result);   // once for each match ID
    }
    await save(after = next);
    if (!more) await new Promise(done => setTimeout(done, 10_000));
}
```

`checked.result` is what your game marked as [the match's result](https://purrnet.dev/docs/cheetah/match-result). A player
in it is the number of their `PlayerID`.

## What a match came to

| `outcome` | Meaning |
|---|---|
| `finished` | The game finished the match. The result is final |
| `unfinished` | The room closed before the game finished it. The result is how it stood |
| `changed` | The players put another build in during the match, so this one can't say how it ended |
| `unknown-build` | You have no replay file of its build |
| `failed` | It can't be run again. `reason` says why |

Grant rewards for `finished` alone. What an `unfinished` one is worth is yours to decide.

`check` throws a `ConsensusError` when purrnet.dev refuses or can't be reached. Its `again` says whether the same call may
work later.

## The builds you accept

A **replay file** (`.prw`) has the simulation of one build and nothing else. `replays` is a folder with one for each build
you released, named by its simulation's ID. A match of any other build is `unknown-build`, so a changed game counts for
nothing.

For each release, play one match with it and save its file:

```bash
npx purr-consensus add <the room's name or the match's ID>
```

Keep the folder with your server's code. `purr replay <the game's folder> --simulation <ID> -o <file>` makes the same file
from source.

## From another language

`purr-consensus check` prints what `check` gives, as JSON:

```bash
PURRNET_SECRET_KEY=sk_... npx purr-consensus check <the match's ID>
```

## Limits

- Each match runs in a thread of its own, for 300 seconds at the most. `seconds` changes that.
- A long match of a heavy game takes a while. Time one of yours before you size your servers.
- The secret key reads every match of your project. Never put it in the game.
