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

**Edit > Project Settings > PurrNet Cheetah > Match** has all of them but the tick rate, which is on the
`PurrRunner` ([below](#the-tick-rate)). It is saved in `ProjectSettings/PurrCheetahMatch.asset`: commit that file.

Or set them in C#, with one line in any script of the game. That line is then all its settings: a field it leaves out has
its default, not the page's value, and the page shows what the line says.

```csharp
using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(maxPlayers = 4, hostMigration = true)]

public class Ship : SimulatedIdentity
{
    public float speed = 5;

    [Simulate]
    void Fly() => transform.localPosition += transform.localRotation * Vector3.forward * speed * Match.deltaTime;
}
```

A field you leave out keeps its default.

| Field | What it does | Default |
|---|---|---|
| `tickRate` | Godot only: ticks per second. `Match.DeltaTime` is one tick. Unity sets it in the Inspector (below) | `60` |
| `maxPlayers` | Max players, from 1 to 65536 | `16` |
| `timeout` | Timeout, in whole seconds. In Unity the `PurrRunner` can override it (below) | `5` |
| `lateJoiners` | How a player who joins a [Consensus](consensus.md#late-joiners) match under way gets its state: `LateJoiners.Checked`, `LateJoiners.AlwaysChecked` or `LateJoiners.NeverChecked`. In Unity the `PurrRunner` can override it | `LateJoiners.Checked` |
| `lateJoinLimit` | With `LateJoiners.Checked`, how many seconds a late joiner's machine may take to play the match from its start, from 1 to 3600. If it would take longer, they take a player's copy | `20` |
| `prediction` | How clients keep up. `Prediction.Rollback` has little or no input delay: a client guesses others' inputs and runs ticks again when a guess was wrong. `Prediction.Delay` never guesses, and delays input until it reaches the host in time. `Prediction.Owned` predicts what this player owns (and its children), and shows everything else from the host's confirmed ticks | `Prediction.Rollback` |
| `predictionRange` | With `Prediction.Rollback`, how far from this player's objects a client predicts, in world units; objects farther away show their last confirmed state. Needs a place (a `Transform`, a node's position) | everything is predicted |
| `earlyInputs` | With `Prediction.Rollback`, players hear each other's inputs a little before the tick they're for, as they reach the host or the relay. Clients then guess less, and other players look more up to date. Set it to `false` in a game where a changed client that sees an input a moment early would be unfair | `true` |
| `maxRewind` | Max rewind, in seconds | `0` |
| `hostMigration` | Host migration | `false` |
| `propagateOwnership` | Propagate ownership | `true` |
| `shards` | Splits the world between several servers by position, for worlds too big for one. Needs `reach`. [Events sent to the match](events.md#in-a-world-split-between-servers) reach all of it | `false` |
| `reach` | With `shards`, how far anything in the game can see or act, in world units | none |
| `authenticator` | Who may join: `typeof` a `MatchAuthenticator<T>` of yours | anyone can join |

## The tick rate

It is set in the Inspector:

- **With a PurrNet NetworkManager**: its **Tick Rate**. The match and PurrNet's own RPCs and SyncVars run at the same
  rate. A new NetworkManager starts at 20.
- **Without one**: the **Tick Rate** of the scene's `PurrRunner`, 60 unless you change it.
- **With one, at another rate**: turn on **Override NetworkManager** on the `PurrRunner` and set its **Tick Rate**. The
  match runs at the runner's, and PurrNet's RPCs and SyncVars stay at the NetworkManager's.

The `PurrRunner` always shows the rate the match gets and where it comes from.

`Match.deltaTime` is one tick. The rate is read as the game starts and stays the same for the whole match. Players who
join run at the rate of the match or Consensus room they join, whatever their own build says. Consensus rooms take up
to 120. From plain C#, set `NetworkManager.tickRate` before it starts, or `PurrRunner.current.tickRate` for the next
match, which overrides the NetworkManager's. Unity's **Fixed Timestep** is only for Unity's own physics and doesn't change the match. A dedicated server is
built with the rate of the build's scenes, and `--tick-rate <n>` starts it at another.

## The timeout

**Timeout** in **Project Settings > PurrNet Cheetah > Match**, or `[assembly: Settings(timeout = 10)]`, sets it for the
game. The `PurrRunner`'s Inspector shows it too; turn on **Override Timeout** there to use another. From plain C#, `PurrRunner.current.timeout = 30` changes it at once, in a
running match too, and `0` goes back to the game's.

**On PurrNet, its transport's timeout is used instead.** When the transport disconnects a player, they leave the match
right away, and until then nobody is dropped for being silent. Set it on the transport: **Timeout In Seconds** on PurrNet's UDP Transport and Purr Transport,
5 unless you change it. Cheetah's own is still
used in [Consensus rooms](consensus.md) and for machines joined with `Session.Connect`.

A dedicated server is built with the timeout of the build's scenes, and `--timeout <n>` starts it with another.

## More settings

The attribute has seven more fields, for games built by `purr` with no engine: `title`, `appId`, `version`,
`startScene`, `stats`, `debugViews` and `ticksAlongsideViews`. In Unity they change nothing. A Unity build's title,
app ID and version are its Player Settings, the match starts in the first simulated scene of the Scene List
([Scenes](scenes.md)), and the match's ticks run on Unity's frames.

## Predict less in a big world

When a client guessed wrong, it runs the last few ticks again, with everything in the world. In a big world that's mostly
work for things this player can't see. Two settings make a wrong guess cheaper:

- **Predict only what's near**: set **Prediction range** to `40` in Project Settings (`predictionRange = 40` in C#). What's
  within 40 units of this player's objects reacts to them right away. Everything farther away is shown as the host last
  confirmed it.
- **Predict only what's yours**: set **Prediction** to **Owned** (`prediction = Prediction.Owned` in C#). Everything else is
  shown slightly in the past, also right beside you.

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

```csharp
using PurrNet;

public class Enemy : SimulatedIdentity
{
    public PlayerID target;

    [ShouldPredict]
    bool ChasesMe(PlayerID player) => target == player;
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

```csharp
using PurrNet;

public class Turret : SimulatedIdentity
{
    [ShouldPredict]
    bool IsInView(PlayerID player)
    {
        var camera = PlayerCamera.Of(player);
        var away = transform.position - camera.position;
        return away.magnitude < 40 && Vector3.Angle(camera.rotation * Vector3.forward, away) < camera.fieldOfView;
    }
}
```

## Other players overshoot when they stop

A client guesses that another player still holds what they last held, for up to 0.15 seconds. So when they let go, you
see them go a little too far and ease back. Your own player never does this. To have less of it:

- **Show others from confirmed ticks**: `prediction = Prediction.Owned`. They no longer overshoot, and are shown slightly
  in the past. So is everything else you don't own: a ball you push moves once the host has confirmed it.
- **Guess less**: give your own input an `Extrapolate` method ([Input](input.md#guess-less-of-another-players-input)).
- **Ease back more softly**: set **Correction Smoothing** to `2`. They still go as far.

## Run the simulation on its own thread

A tick that takes long holds up the frame it runs in. That shows most on a client, which runs several ticks again when a
guess was wrong. With a **separate thread**, your game keeps drawing while the simulation works.

It is off by default, as it has a cost: everything you see is one frame later, your own input included, and later still
while ticks are slow. Turn it on if the profiler shows frames held up by the simulation. A game whose ticks are short
gains nothing from it. Each player can have their own setting.

```csharp
using PurrNet.Cheetah.Unity;
using UnityEngine;

public class ThreadOption : MonoBehaviour
{
    // A toggle in your options menu calls this
    public void Set(bool on) => PurrRunner.current.separateThread = on;
}
```

The value it starts with is **Separate Thread** on the `PurrRunner`, under **Advanced Settings**. It does nothing in a web
build.

Your own scripts work as before. A command you send while a tick runs goes out right after it. Most other calls on the
session wait for that tick, so call them only when something happens, and not every frame. A component your code reads for
the first time can take a frame more to have its values.
