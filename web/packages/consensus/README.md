# `@purrnet/consensus`

Ranked matches of PurrNet Cheetah's Consensus, from your own servers: makes a match for the players you name, and checks
what it came to before you grant a rank or a reward.

In a [Consensus room](https://purrnet.dev/docs/cheetah/consensus) the relay signs what every player pressed in every
tick, and purrnet.dev keeps it. When your server asks who won, purrnet.dev runs the match again from that and says how it
ended. No player's machine is asked, so none can lie about it.

```bash
npm install @purrnet/consensus
```

```ts
import { ConsensusServer } from "@purrnet/consensus";

const consensus = new ConsensusServer({
    secretKey: process.env.PURRNET_SECRET_KEY!,   // sk_..., from the project's API keys page
});

// Your matchmaker put two accounts together
const { id, passes } = await consensus.create({ name: "ranked-8841", players: ["acc_1", "acc_2"] });
await send("acc_1", passes["acc_1"]);             // over your own login: the code their game joins with
await send("acc_2", passes["acc_2"]);
```

Whoever joins with a pass is that player, and gets their own seat back after a lost connection. Nobody gets in without
one. The match can be played once.

Once it's over:

```ts
const { status, result } = await consensus.check(id);        // asks purrnet.dev, and waits a few seconds
if (status === "finished") await grant(id, result);          // once for each match ID
```

`result` is what your game marked as [the match's result](https://purrnet.dev/docs/cheetah/match-result). A player
in it is the ID you gave, like `"acc_1"`. In a room anyone could join it's the number of their `PlayerID`.

## Told when a match is over

Have purrnet.dev tell your server when a match is over, and again when it's checked:

```ts
const { secret } = await consensus.setWebhook("https://api.example.com/purrnet");   // once; keep the secret
```

```ts
import { readWebhook } from "@purrnet/consensus";

app.post("/purrnet", express.raw({ type: "*/*" }), async (request, response) => {
    let match;
    try {
        match = readWebhook(secret, request.headers, request.body);   // the bytes as they came, not parsed JSON
    } catch {
        return response.sendStatus(400);          // purrnet.dev didn't send it
    }
    if (match?.check?.status === "finished") await grant(match.id, match.check.result);
    else if (match?.status === "ended" && !match.check) await consensus.askCheck(match);
    response.sendStatus(204);                     // within 10 seconds, or it's sent again
});
```

What your server doesn't take is sent again for three days, so a message can come twice: grant once for each match ID.
Without a webhook, or for what your server missed while it was off, go through the list:

```ts
let after = await load();                         // where you were: null the first time
for (;;) {
    const { matches, next, more } = await consensus.list({ after });
    for (const match of matches) {
        if (!match.players) continue;             // a room anyone could join
        const { status, result } = await consensus.check(match);
        if (status === "finished") await grant(match.id, result);
    }
    await save(after = next);
    if (!more) await new Promise(done => setTimeout(done, 10_000));
}
```

## What a match came to

| `status` | Meaning |
|---|---|
| `finished` | The game finished the match. The result is final |
| `unfinished` | The room closed before the game finished it. The result is how it stood |
| `changed` | The players put another build in during the match, so this one can't say how it ended |
| `unknown-build` | There is no replay file of its build. purrnet.dev gets one from each build of the game made with its project linked, and none from Play Mode |
| `failed` | It can't be run again. `reason` says why |

Grant rewards for `finished` alone. What an `unfinished` one is worth is yours to decide.

A call throws a `ConsensusError` when purrnet.dev refuses or can't be reached. Its `again` says whether the same call may
work later. `usage()` says how many checks the project had this month and what they took.

## On your own machines

`checkHere` runs a match on this machine and answers as `check` does, so you need nobody's word for a result. It takes a
**replay file** (`.prw`) of each build you released, which has the simulation of that build and nothing else, in a folder
you name: `new ConsensusServer({ secretKey, replays: "replays" })`. A match of any other build is `unknown-build`.

For each release, play one match with it and save its file:

```bash
npx purr-consensus add <the match's name, room or ID>
```

Keep the folder with your server's code. `purr replay <the game's folder> --simulation <ID> -o <file>` makes the same file
from source.

## From another language

`purr-consensus check` prints what `check` gives as JSON, and with `--here` what `checkHere` does:

```bash
PURRNET_SECRET_KEY=sk_... npx purr-consensus check <the match's name, room or ID>
```

It's all plain HTTPS besides `--here`. [Ranked matches](https://purrnet.dev/docs/cheetah/ranked-matches#from-another-language)
has the requests.

## Limits

- purrnet.dev runs a match for five minutes at most, with 1 GiB of memory.
- `checkHere` runs each match in a thread of its own, for 300 seconds at most. `seconds` changes that. Time one of your
  longest before you size your servers.
- The secret key reads every match of your project. Never put it in the game.
