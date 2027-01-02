<!-- Written by the framework's docs tool from its shared page settings.md: edit that page and write it again, not this file. -->

# A game's settings

What the match is (how fast it ticks, how many play, whether another player takes it over when its host leaves) is
set once for the whole game. Every machine in a match needs a build with the same settings; the host's tick rate is
the one every player uses.

| Setting | What it does |
|---|---|
| Tick rate | Ticks per second, from 1 to 1000. The match's delta time is one tick. A change takes effect in the next match |
| Max players | The most players in a match. Network traffic grows with the square of it. Players need builds with the same value to play together |
| Timeout | How many seconds a player can go silent before they're dropped, and how long players wait for a silent host, from 2 to 3600 ([When a player's game freezes](network.md#when-a-players-game-freezes)). It can change without a new build for the others: each machine goes by its own, and a Consensus room by that of whoever opened it |
| Late joiners | How a player who joins a [Consensus](consensus.md#late-joiners) match under way gets its state: checked by their own machine, or a player's copy. Each machine goes by its own |
| Max rewind | How many seconds back physics queries can look, for lag compensation ([Physics](physics.md)). `0` keeps no collider history |
| Host migration | When the host leaves, another player's machine takes the match over ([Where a match is played](network.md#when-the-host-leaves)). It can only restore what that player could see, so leave it off in a game that hides state from players ([Visibility](visibility.md)) |
| Propagate ownership | An owner given to an object is given to its children too, and taken from them with it ([Owners](spawning.md#its-children-get-the-owner-too)). Turn it off to give each child its own |
| Authenticator | Who may join ([Who may join a match](who-joins.md)). Without one, anyone can join |

The options of `purr()` in `vite.config.ts`:

```ts
import { defineConfig } from "vite";
import purr from "@purrnet/vite";

export default defineConfig({
    plugins: [purr({ tickRate: 30, maxPlayers: 4, hostMigration: true })],
});
```

| Option | What it is | Default |
|---|---|---|
| `tickRate` | Tick rate. `Match.deltaTime` is one tick | `60` |
| `maxPlayers` | Max players | `16` |
| `timeout` | Timeout, in whole seconds | `5` |
| `lateJoiners` | How a player who joins a [Consensus](consensus.md#late-joiners) match under way gets its state: `"checked"`, `"always-checked"` or `"never-checked"`. Each page goes by its own | `"checked"` |
| `lateJoinLimit` | With `"checked"`, how many seconds a late joiner's machine may take to play the match from its start, from 1 to 3600. If it would take longer, they take a player's copy | `20` |
| `maxRewind` | Max rewind, in seconds | `0` |
| `prediction` | How clients keep up. `"rollback"` has little or no input delay: a client guesses others' inputs and runs ticks again when a guess was wrong. `"delay"` never guesses, and delays input until it reaches the host in time. `"owned"` predicts what this player owns (and its children), and shows everything else from the host's confirmed ticks | `"rollback"` |
| `predictionRange` | With `"rollback"`, how far from this player's entities a client predicts, in world units. Entities farther away show their last confirmed state | everything is predicted |
| `earlyInputs` | With `"rollback"`, players hear each other's inputs a little before the tick they're for, as they reach the host or the relay. Clients then guess less, and other players look more up to date. Set it to `false` in a game where a changed client that sees an input a moment early would be unfair | `true` |
| `hostMigration` | Host migration. It works in Player Hosted rooms | `false` |
| `propagateOwnership` | Propagate ownership | `true` |
| `pixels` | For a 2D game: the match counts in pixels with y down, as Phaser and PixiJS do ([Count in pixels](physics2d.md#count-in-pixels)). `false` counts in meters with y up | `false` |
| `authenticator` | Who may join: the module of your `MatchAuthenticator`, like `"./src/auth.ts"`. A dedicated server built with `purr-server` uses the same one | anyone can join |
| `telemetry` | Sends PurrNet anonymous usage data ([Telemetry](telemetry.md)) | `true` |
| `title` | The game's name | the name in `package.json` |

## Predict less in a big world

When a client guessed wrong, it runs the last few ticks again, with everything in the world. In a big world that's mostly
work for things this player can't see. Two settings make a wrong guess cheaper:

- **Predict only what's near**: `predictionRange: 40`. What's within 40 units of this player's entities reacts to them
  right away. Everything farther away is shown as the host last confirmed it.
- **Predict only what's yours**: `prediction: "owned"`. Everything else is shown slightly in the past, also right beside
  you.

Which one to use:

- **Most of the world is near each player** (an arena, a small map): keep the default. A range costs more there than it
  saves.
- **Players are spread out, and touch what's around them**: a range, a bit larger than the farthest thing a player can
  push, hit or pick up.
- **Players mostly move only their own things**: Owned. It's the cheapest.

With a range, a few things are always predicted: what has no position, like a score or a team, and the state the whole
match shares. So keep big lists that change all the time, like one of every item in the world, out of that shared state:
each change to one makes the client predict again.

A physics joint has no position either, but it goes with the bodies it connects: it's predicted when one of them is.

The range goes around everything this player owns at once. Someone with things at both ends of the world predicts all
that's between them too, so a game like that is better off with Owned. Someone who owns nothing with a place in the world,
like a spectator, predicts everything.

### Choose what is predicted yourself

A range and Owned look at where things are and whose they are. Your game can know better. An enemy that chases you should
react to you right away, however far it is, and one that chases somebody else doesn't have to.

Say so on the object itself, with a method that gets a player and answers whether that player's game should predict it:

```ts
import { noPlayer, shouldPredict, Simulated, type PlayerID } from "@purrnet/cheetah";

export class Enemy extends Simulated {
    target: PlayerID = noPlayer;

    @shouldPredict chasesMe(player: PlayerID): boolean { return this.target === player; }
}
```

- **It replaces the setting for this object**, whether that is a range, Owned or neither. Objects without such a method go
  by the setting as before.
- **It decides for what's attached to the object too**, unless that has a method of its own.
- **One yes is enough** when an object has several.
- **It can read everything in the match**: fields, other objects, owners, raycasts. It can't change anything.
- **A yes counts right away, a no after a quarter of a second.** So an object at the edge doesn't switch back and forth.
- **It counts for your own objects too.** If it says no to the owner, their input moves the object only once the host has
  confirmed it.

It can read the player's camera too. This turret is predicted for the players who have it in front of them, up to
40 meters away:

```ts
import { PlayerCamera, shouldPredict, Simulated, Vec3, type PlayerID } from "@purrnet/cheetah";

export class Turret extends Simulated {
    @shouldPredict isInView(player: PlayerID): boolean {
        const camera = PlayerCamera.of(player);
        const away = this.position.sub(camera.position);
        return away.length() < 40 && away.normalized().dot(camera.quaternion.rotate(new Vec3(0, 0, -1))) > 0.7;
    }
}
```

## Other players overshoot when they stop

A client guesses that another player still holds what they last held, for up to 0.15 seconds. So when they let go, you
see them go a little too far and ease back. Your own player never does this. To have less of it:

- **Show others from confirmed ticks**: `prediction: "owned"`. They no longer overshoot, and are shown slightly in the
  past. So is everything else you don't own: a ball you push moves once the host has confirmed it.
- **Guess less**: mark the movement in your own input with `@dontExtrapolate`
  ([Input from your own script](input.md#input-from-your-own-script)). Others then stop at once in a guess.
- **Ease back more softly**: pass `correctionSmoothing: 2` to `Simulation.load`. They still go as far.
