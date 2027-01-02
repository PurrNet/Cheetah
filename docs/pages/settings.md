---
title: A game's settings
features: [tick-scheduling, should-predict]
---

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

:::unity
**Edit > Project Settings > PurrNet Cheetah > Match** has all of them but the tick rate, which is on the
`PurrRunner` ([below](#the-tick-rate)). It is saved in `ProjectSettings/PurrCheetahMatch.asset`: commit that file.

Or set them in C#, with one line in any script of the game. That line is then all its settings: a field it leaves out has
its default, not the page's value, and the page shows what the line says.
:::

:::godot-csharp
One line of C#, once, in any script of the game:
:::

:::unity godot-csharp
```csharp unity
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

```csharp godot-csharp file=Ship.cs
using Godot;
using PurrNet.Cheetah;

[assembly: Settings(tickRate = 30, maxPlayers = 4, hostMigration = true)]

public partial class Ship : SimulatedIdentity
{
    public float Speed = 5f;

    [Simulate]
    void Fly() => Position += Vector3.Forward * Speed * Match.DeltaTime;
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
:::

:::unity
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
:::

:::godot-csharp
A game with no `[assembly: Settings(...)]` takes **Project Settings > Cheetah**, as GDScript does (below): Max
Players (16 unless you change it), Timeout, Late Joiners, Host Migration, Propagate Ownership, Max Rewind, Prediction, Prediction Range and Early Inputs. It ticks at Godot's own rate, **Physics > Common >
Physics Ticks per Second**. Once the game has the attribute, whatever it sets, the attribute is all its settings: a
field it leaves out has the attribute's default, not the Project Settings' value, and the tick rate is 60 unless it sets
`tickRate`. The build warns you of each project setting that then does nothing. Only an **Authenticator** script named
there is still asked, unless the attribute names a class. The game's title is Godot's **Application > Config > Name**.
:::

:::godot godot-csharp
For a headless build, set `cheetah/max_players` in `project.godot` before building. For example, to allow eight
players, put `max_players=8` under `[cheetah]`. The other keys are `cheetah/timeout` (seconds),
`cheetah/late_joiners` (`0` Checked, `1` Always Checked, `2` Never Checked), `cheetah/late_join_limit` (seconds),
`cheetah/host_migration`, `cheetah/propagate_ownership`, `cheetah/max_rewind` (seconds), `cheetah/prediction` (`0` Rollback, `1` Delay, `2` Owned), `cheetah/prediction_range`, `cheetah/early_inputs`,
`cheetah/correction_smoothing`, `cheetah/separate_thread`, `cheetah/authenticator`, `cheetah/debug/desync_check`, `cheetah/debug/console_key`
(a number of Godot's `Key` enum: `4194341` is F10, `0` is no key) and `cheetah/debug/resume_match`.
:::

:::godot
**Project Settings > Cheetah** (**Debug > Desync Check** shows with **Advanced Settings** on):

| Setting | What it is | Default |
|---|---|---|
| **Max Players** | Max players | `16` |
| **Timeout** | Timeout, in whole seconds | `5` |
| **Late Joiners** | How a player who joins a [Consensus](consensus.md#late-joiners) match under way gets its state: **Checked**, **Always Checked** or **Never Checked**. Each machine goes by its own | Checked |
| **Late Join Limit** | With **Checked**, how many seconds a late joiner's machine may take to play the match from its start, from 1 to 3600. If it would take longer, they take a player's copy | `20` |
| **Host Migration** | Host migration | off |
| **Propagate Ownership** | Propagate ownership | on |
| **Max Rewind** | Max rewind, in seconds | `0` |
| **Prediction** | How clients keep up. **Rollback** has little or no input delay: a client guesses others' inputs and runs ticks again when a guess was wrong. **Delay** never guesses, and delays input until it reaches the host in time. **Owned** predicts what this player owns (and its children), and shows everything else from the host's confirmed ticks | Rollback |
| **Prediction Range** | With **Rollback**, how far from this player's nodes a client predicts, in world units: meters in 3D, pixels in 2D. Nodes farther away show their last confirmed state. `0` predicts everything | `0` |
| **Early Inputs** | With **Rollback**, players hear each other's inputs a little before the tick they're for, as they reach the host or the relay. Clients then guess less, and other players look more up to date. Turn it off in a game where a changed client that sees an input a moment early would be unfair | on |
| **Correction Smoothing** | How softly objects move to their right place after a wrong prediction ([Softer or sharper corrections](views.md#make-corrections-softer-or-sharper)). Each machine's own: players can differ in it | `1` |
| **Separate Thread** | Runs the simulation on its own thread ([Run the simulation on its own thread](#run-the-simulation-on-its-own-thread)). Each machine's own | off |
| **Authenticator** | Who may join: the script of your `MatchAuthenticator` | anyone can join |
| **Debug > Desync Check** | Runs each tick again to find what doesn't agree ([the desync check](testing.md#find-what-doesnt-agree-the-desync-check)) | off |
| **Debug > Console Key** | The key that opens the [dev console](dev.md#open-it-with-another-key), in Play and debug exports | Backquote |
| **Debug > Resume Match** | The next Play goes on from where you stopped the last one ([go on where you stopped](testing.md#go-on-where-you-stopped)). The editor's Play only | off |
| **Privacy > Send Telemetry** | Sends PurrNet anonymous usage data ([Telemetry](telemetry.md)) | on |

The tick rate is Godot's own, **Physics > Common > Physics Ticks per Second**, and a tick's `delta` is one tick. The
`Purr` runner's `tick_rate`, in its Inspector, runs the game at another rate (0 keeps the game's). The game's title is
**Application > Config > Name**.
:::

:::unreal
**Project Settings > Plugins > PurrNet Cheetah**. The next Play or package has a change:

| Setting | What it is | Default |
|---|---|---|
| **Tick Rate** | Tick rate. `Match::DeltaTime()` is one tick | `60` |
| **Max Players** | Max players | `16` |
| **Timeout** | Timeout, in whole seconds | `5` |
| **Late Joiners** | How a player who joins a [Consensus](consensus.md#late-joiners) match under way gets its state: **Checked**, **Always Checked** or **Never Checked**. Each machine goes by its own | Checked |
| **Late Join Limit** | With **Checked**, how many seconds a late joiner's machine may take to play the match from its start, from 1 to 3600. If it would take longer, they take a player's copy | `20` |
| **Host Migration** | Host migration. It works with **Hosting Mode** at **Player Hosted** | off |
| **Propagate Ownership** | Propagate ownership, to the Actors attached to it | on |
| **Max Rewind** | Max rewind, in seconds | `0` |
| **Prediction** | How clients keep up. **Rollback** has little or no input delay: a client guesses others' inputs and runs ticks again when a guess was wrong. **Delay** never guesses, and delays input until it reaches the host in time. **Owned** predicts the Actors this player owns (and those attached to them), and shows everything else from the host's confirmed ticks | Rollback |
| **Prediction Range** | With **Rollback**, how far from this player's Actors a client predicts, in centimeters. Actors farther away show their last confirmed state. `0` predicts everything | `0` |
| **Early Inputs** | With **Rollback**, players hear each other's inputs a little before the tick they're for, as they reach the host or the relay. Clients then guess less, and other players look more up to date. Turn it off in a game where a changed client that sees an input a moment early would be unfair | on |
| **Correction Smoothing** | How softly Actors move to their right place after a wrong prediction ([Softer or sharper corrections](views.md#make-corrections-softer-or-sharper)) | `1` |
| **Unreal Collision** | Simulated Actors keep Unreal's own collision, beside the match's. Turn it off for a crowd that moves ([Unreal's own collision](physics.md#unreals-own-collision)) | on |
| **Separate Thread** | Runs the simulation on its own thread ([Run the simulation on its own thread](#run-the-simulation-on-its-own-thread)) | off |
| **Authenticator** | Who may join: your `UMatchAuthenticator` class | anyone can join |
| **Desync Check** | Runs each tick again to find what doesn't agree ([the desync check](testing.md#find-what-doesnt-agree-the-desync-check)) | off |
| **Send Telemetry** | Sends PurrNet anonymous usage data ([Telemetry](telemetry.md)) | on |

**Correction Smoothing**, **Unreal Collision**, **Separate Thread** and **Desync Check** are each machine's own: players can differ in them.
:::

:::web
The options of `purr()` in `vite.config.ts`:

```ts web fragment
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
:::

## Predict less in a big world

When a client guessed wrong, it runs the last few ticks again, with everything in the world. In a big world that's mostly
work for things this player can't see. Two settings make a wrong guess cheaper:

:::unity
- **Predict only what's near**: set **Prediction range** to `40` in Project Settings (`predictionRange = 40` in C#). What's
  within 40 units of this player's objects reacts to them right away. Everything farther away is shown as the host last
  confirmed it.
- **Predict only what's yours**: set **Prediction** to **Owned** (`prediction = Prediction.Owned` in C#). Everything else is
  shown slightly in the past, also right beside you.
:::

:::godot-csharp
- **Predict only what's near**: `predictionRange = 40`. What's within 40 meters of this player's nodes reacts to them
  right away. Everything farther away is shown as the host last confirmed it. A 2D game's range is in pixels, so set more
  there, like `4000`.
- **Predict only what's yours**: `prediction = Prediction.Owned`. Everything else is shown slightly in the past, also right
  beside you.
:::

:::godot
- **Predict only what's near**: set **Prediction Range** to `40`. What's within 40 meters of this player's nodes reacts to
  them right away. Everything farther away is shown as the host last confirmed it. A 2D game's range is in pixels, so set
  more there, like `4000`.
- **Predict only what's yours**: set **Prediction** to **Owned**. Everything else is shown slightly in the past, also right
  beside you.
:::

:::unreal
- **Predict only what's near**: set **Prediction Range** to `4000`. What's within 40 meters of this player's Actors reacts
  to them right away. Everything farther away is shown as the host last confirmed it.
- **Predict only what's yours**: set **Prediction** to **Owned**. Everything else is shown slightly in the past, also right
  beside you.
:::

:::web
- **Predict only what's near**: `predictionRange: 40`. What's within 40 units of this player's entities reacts to them
  right away. Everything farther away is shown as the host last confirmed it.
- **Predict only what's yours**: `prediction: "owned"`. Everything else is shown slightly in the past, also right beside
  you.
:::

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

```csharp unity project=chase
using PurrNet;

public class Enemy : SimulatedIdentity
{
    public PlayerID target;

    [ShouldPredict]
    bool ChasesMe(PlayerID player) => target == player;
}
```

```csharp godot-csharp file=Enemy.cs project=chase
public partial class Enemy : SimulatedIdentity
{
    public PlayerID Target;

    [ShouldPredict]
    bool ChasesMe(PlayerID player) => Target == player;
}
```

```gdscript godot file=enemy.gd project=chase
class_name Enemy
extends SimulatedIdentity

var target := 0   # the player it chases

#@should_predict
func chases_me(player: int) -> bool:
	return target == player
```

```cpp unreal project=chase
UCLASS()
class AEnemy : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FPlayerID Target;

	SHOULD_PREDICT() bool ChasesMe(FPlayerID Player) const { return Target == Player; }
};
```

```ts web file=enemy.ts project=chase
import { noPlayer, shouldPredict, Simulated, type PlayerID } from "@purrnet/cheetah";

export class Enemy extends Simulated {
    target: PlayerID = noPlayer;

    @shouldPredict chasesMe(player: PlayerID): boolean { return this.target === player; }
}
```

:::unreal
In a Blueprint, override **Should Predict** (My Blueprint > Functions > Override) and connect its **Return Node**.
:::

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

```csharp unity project=chase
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

```csharp godot-csharp file=Turret.cs project=chase
public partial class Turret : SimulatedIdentity
{
    [ShouldPredict]
    bool IsInView(PlayerID player)
    {
        var camera = PlayerCamera.Of(player);
        var away = GlobalPosition - camera.Position;
        return away.Length() < 40 && (camera.Rotation * Vector3.Forward).AngleTo(away) < Mathf.DegToRad(45);
    }
}
```

```gdscript godot file=turret.gd project=chase
class_name Turret
extends SimulatedIdentity

#@should_predict
func is_in_view(player: int) -> bool:
	var camera := PlayerCamera.of(player)
	var away := global_position - camera.position
	return away.length() < 40.0 and (camera.rotation * Vector3.FORWARD).dot(away.normalized()) > 0.7
```

```cpp unreal project=chase
UCLASS()
class ATurret : public ASimulatedActor
{
	GENERATED_BODY()
public:
	SHOULD_PREDICT() bool IsInView(FPlayerID Player) const
	{
		const FPlayerCamera Camera = FPlayerCamera::Of(Player);
		const FVector Away = GetActorLocation() - Camera.Location;
		return Away.Size() < 4000 && FVector::DotProduct(Camera.Rotation.Vector(), Away.GetSafeNormal()) > 0.7f;
	}
};
```

```ts web file=turret.ts project=chase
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

:::unity godot-csharp
- **Show others from confirmed ticks**: `prediction = Prediction.Owned`. They no longer overshoot, and are shown slightly
  in the past. So is everything else you don't own: a ball you push moves once the host has confirmed it.
- **Guess less**: give your own input an `Extrapolate` method ([Input](input.md#guess-less-of-another-players-input)).
- **Ease back more softly**: set **Correction Smoothing** to `2`. They still go as far.
:::

:::godot
- **Show others from confirmed ticks**: set **Prediction** to **Owned**. They no longer overshoot, and are shown slightly
  in the past. So is everything else you don't own: a ball you push moves once the host has confirmed it.
- **Guess less**: mark the movement in your own input with `#@dont_extrapolate`
  ([Input from your own script](input.md#input-from-your-own-script)). Others then stop at once in a guess.
- **Ease back more softly**: set **Correction Smoothing** to `2`. They still go as far.
:::

:::unreal
- **Show others from confirmed ticks**: set **Prediction** to **Owned**. They no longer overshoot, and are shown slightly
  in the past. So is everything else you don't own: a ball you push moves once the host has confirmed it.
- **Guess less**: mark the movement in your own input with `DontExtrapolate`
  ([Input from your own script](input.md#input-from-your-own-script)). Others then stop at once in a guess.
- **Ease back more softly**: set **Correction Smoothing** to `2`. They still go as far.
:::

:::web
- **Show others from confirmed ticks**: `prediction: "owned"`. They no longer overshoot, and are shown slightly in the
  past. So is everything else you don't own: a ball you push moves once the host has confirmed it.
- **Guess less**: mark the movement in your own input with `@dontExtrapolate`
  ([Input from your own script](input.md#input-from-your-own-script)). Others then stop at once in a guess.
- **Ease back more softly**: pass `correctionSmoothing: 2` to `Simulation.load`. They still go as far.
:::

:::unity godot godot-csharp unreal
## Run the simulation on its own thread

A tick that takes long holds up the frame it runs in. That shows most on a client, which runs several ticks again when a
guess was wrong. With a **separate thread**, your game keeps drawing while the simulation works.

It is off by default, as it has a cost: everything you see is one frame later, your own input included, and later still
while ticks are slow. Turn it on if the profiler shows frames held up by the simulation. A game whose ticks are short
gains nothing from it. Each player can have their own setting.

```csharp unity
using PurrNet.Cheetah.Unity;
using UnityEngine;

public class ThreadOption : MonoBehaviour
{
    // A toggle in your options menu calls this
    public void Set(bool on) => PurrRunner.current.separateThread = on;
}
```

```gdscript godot
extends CheckButton

func _ready() -> void:
	toggled.connect(func(on: bool) -> void: Purr.separate_thread = on)
```

```csharp godot-csharp
public partial class ThreadOption : Node
{
    // The toggled signal of a check button in your options menu calls this
    public void Set(bool on) => Session.SeparateThread = on;
}
```

```cpp unreal fragment
GetGameInstance()->GetSubsystem<UPurrMatch>()->SetSeparateThread(true); // a Blueprint node too
```
:::

:::unity
The value it starts with is **Separate Thread** on the `PurrRunner`, under **Advanced Settings**. It does nothing in a web
build.
:::
:::godot godot-csharp
The value it starts with is **Project Settings > Cheetah > Separate Thread**. It does nothing in a web build.
:::
:::unreal
The value it starts with is **Project Settings > Plugins > PurrNet Cheetah > Separate Thread**.
:::

:::unity godot godot-csharp unreal
Your own scripts work as before. A command you send while a tick runs goes out right after it. Most other calls on the
session wait for that tick, so call them only when something happens, and not every frame. A component your code reads for
the first time can take a frame more to have its values.
:::
