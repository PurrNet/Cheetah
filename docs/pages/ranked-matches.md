---
title: Ranked matches your server checks
features: [networking-purrlay, match-result]
---

In a ranked match, your own server says who plays and finds out who won. It makes the match for the accounts your
matchmaker put together, and each player joins with a **pass** of their own. When the match is over, your server runs it
again from what the relay recorded. No player's machine is asked for the result, so none can lie about it.

Your server never talks to the game while it's played, and purrnet.dev never runs your game's code.

## What you need

- A game that plays in [Consensus rooms](consensus.md), with a PurrNet project linked.
- A [match result](match-result.md), and simulated code that finishes the match.
- A server of yours that knows who is signed in, with any login. The examples use Node.js. [Other languages](#from-another-language)
  can do the same.
- The project's **secret key** (`sk_...`), from the API keys page of your project on [purrnet.dev](https://purrnet.dev).
  Keep it on your server and never put it in the game.

```bash
npm install @purrnet/consensus
```

## 1. Make the match

```js
import { ConsensusServer } from "@purrnet/consensus";

const consensus = new ConsensusServer({ secretKey: process.env.PURRNET_SECRET_KEY, replays: "replays" });

// Your matchmaker put two accounts together
const { passes } = await consensus.create({ name: "ranked-8841", players: ["acc_1", "acc_2"] });
await send("acc_1", passes["acc_1"]);    // `send` is yours: over your own connection to that player
await send("acc_2", passes["acc_2"]);
```

- **`players`** are your own IDs, in order: the first is player 1 of the match. They stay on purrnet.dev. The relay and
  the other players never see them.
- **`name`** is yours for the match. Asking again with the same name and players gives the same passes, so a request that
  timed out is safe to repeat.
- **`region`** picks where the room opens, like `"france"`. Left out, it's the region nearest to whoever comes first.
- **`expiresIn`** is how many seconds the players have to start, an hour by default.

## 2. Join with the pass

A pass is used like a room code. Every player joins, and nobody opens the room: whoever comes first does it by joining.

:::unity
With a **NetworkManager** and PurrTransport, every player starts as a host with the pass as the room's name:

```csharp unity fragment
transport.roomName = pass;
networkManager.StartHost();    // On every machine
```

Without one, join with it. From a menu, load the level in the same method:
:::

```csharp unity fragment
Session.Join(pass);
SceneManager.LoadScene("Arena");
```

```gdscript godot fragment
Session.join(match_pass)
```

```csharp godot-csharp fragment
Session.Join(pass);
```

```ts web fragment
Session.join(pass);
```

```cpp unreal fragment
Match()->Join(Pass);
```

- **A pass is a seat.** Whoever joins with it is that player, so send each player only their own. Nobody gets in without
  one.
- **To come back** after a lost connection or a restarted game, join with the same pass.
- **A match is played once.** When its room has closed, its passes open nothing.
- **Everyone needs the same build**, and nobody can change the code while the match runs.

:::unity unreal
- **The match starts in the level of whoever comes first.** That is the word of a player's machine. If your game has
  several maps, choose one in simulated code, or store the map in the result and have your server compare it.
:::

## 3. Keep a file of each release

To run a match again, your server needs the simulation of the build that was played. That is a **replay file** (`.prw`),
which has nothing else of your game in it. After each release, play one match with it and save its file to the folder you
gave as `replays`:

```bash
npx purr-consensus add <the match's name, room or ID>
```

Keep that folder with your server's code. A match of a build that isn't in it counts for nothing, so a changed game can't
earn a rank.

## 4. Check the result

```js
let after = await load();                     // where you were, null the first time
for (;;) {
    const { matches, next, more } = await consensus.list({ after });
    for (const match of matches) {
        if (!match.players) continue;         // a room anyone could join
        const checked = await consensus.check(match);
        if (checked.outcome === "finished") await grant(match.id, checked.result);
    }
    await save(after = next);
    if (!more) await new Promise(done => setTimeout(done, 10_000));
}
```

`load`, `save` and `grant` are yours. Grant once for each match ID, as a match can come up twice.

`checked.result` is your [match result](match-result.md) with the fields you gave it. A player in it is your own ID, like
`"acc_1"`.

| `outcome` | What it means |
|---|---|
| `finished` | The game finished the match. The result is final |
| `unfinished` | The room closed before that, and the result is how things stood. What it's worth is yours to decide |
| `changed` | The code was changed while it was played, so it can't be checked. Only in rooms anyone could join |
| `unknown-build` | You have no file of its build |
| `failed` | It couldn't be run again. `checked.reason` says why |

A player who loses the connection or quits takes nothing away: the match goes on for the others, and is recorded to
its end.

### Be told instead of asking

purrnet.dev can tell your server about each match a few seconds after it's over. Set the address once and keep the secret
it answers with:

```js
const { secret } = await consensus.setWebhook("https://api.example.com/purrnet");
```

```js
import { readWebhook } from "@purrnet/consensus";

app.post("/purrnet", express.raw({ type: "*/*" }), async (request, response) => {
    let match;
    try {
        match = readWebhook(secret, request.headers, request.body);   // The bytes as they came, not parsed JSON
    } catch {
        return response.sendStatus(400);      // Someone else sent it
    }
    response.sendStatus(204);                 // Answer first, then check: you have 10 seconds
    if (match?.status === "ended") await checkAndGrant(match);
});
```

A message your server doesn't take is sent again for three days. Go through the list once when your server starts, for
what it missed.

## From another language

Everything but the check is plain HTTPS, with your secret key in each request:

```bash
curl https://purrnet.dev/api/consensus/matches \
  -H "Authorization: Bearer $PURRNET_SECRET_KEY" -H "Content-Type: application/json" \
  -d '{ "name": "ranked-8841", "players": ["acc_1", "acc_2"] }'
```

The answer has the match's `id` and its `passes`. A `GET` of the same address lists the finished matches, 50 at a time.
Send the answer's `next` as `?after=` to go on from there. Webhooks are signed as
[Standard Webhooks](https://www.standardwebhooks.com) says, which has libraries for most languages.

To check a match, run the package's command. It prints what `check` gives, as JSON:

```bash
npx purr-consensus check <the match's name, room or ID>
```

## Good to know

- Checking a match takes a while when it's long or the game is heavy. Time one of yours before you size your servers.
- The check proves that the result follows from what the players pressed. It can't tell a person from a program that
  plays for them. Every machine has the whole match, so a changed game can also show its player what they shouldn't see.
- A match is played on players' machines and has no host, so [your own check of who joins](who-joins.md) isn't asked.
  The passes take its place.
