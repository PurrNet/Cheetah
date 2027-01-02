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

For a headless build, set `cheetah/max_players` in `project.godot` before building. For example, to allow eight
players, put `max_players=8` under `[cheetah]`. The other keys are `cheetah/timeout` (seconds),
`cheetah/late_joiners` (`0` Checked, `1` Always Checked, `2` Never Checked), `cheetah/late_join_limit` (seconds),
`cheetah/host_migration`, `cheetah/propagate_ownership`, `cheetah/max_rewind` (seconds), `cheetah/prediction` (`0` Rollback, `1` Delay, `2` Owned), `cheetah/prediction_range`, `cheetah/early_inputs`,
`cheetah/correction_smoothing`, `cheetah/separate_thread`, `cheetah/authenticator`, `cheetah/debug/desync_check`, `cheetah/debug/console_key`
(a number of Godot's `Key` enum: `4194341` is F10, `0` is no key) and `cheetah/debug/resume_match`.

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

## Predict less in a big world

When a client guessed wrong, it runs the last few ticks again, with everything in the world. In a big world that's mostly
work for things this player can't see. Two settings make a wrong guess cheaper:

- **Predict only what's near**: set **Prediction Range** to `40`. What's within 40 meters of this player's nodes reacts to
  them right away. Everything farther away is shown as the host last confirmed it. A 2D game's range is in pixels, so set
  more there, like `4000`.
- **Predict only what's yours**: set **Prediction** to **Owned**. Everything else is shown slightly in the past, also right
  beside you.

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

```gdscript
class_name Enemy
extends SimulatedIdentity

var target := 0   # the player it chases

#@should_predict
func chases_me(player: int) -> bool:
	return target == player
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

```gdscript
class_name Turret
extends SimulatedIdentity

#@should_predict
func is_in_view(player: int) -> bool:
	var camera := PlayerCamera.of(player)
	var away := global_position - camera.position
	return away.length() < 40.0 and (camera.rotation * Vector3.FORWARD).dot(away.normalized()) > 0.7
```

## Other players overshoot when they stop

A client guesses that another player still holds what they last held, for up to 0.15 seconds. So when they let go, you
see them go a little too far and ease back. Your own player never does this. To have less of it:

- **Show others from confirmed ticks**: set **Prediction** to **Owned**. They no longer overshoot, and are shown slightly
  in the past. So is everything else you don't own: a ball you push moves once the host has confirmed it.
- **Guess less**: mark the movement in your own input with `#@dont_extrapolate`
  ([Input from your own script](input.md#input-from-your-own-script)). Others then stop at once in a guess.
- **Ease back more softly**: set **Correction Smoothing** to `2`. They still go as far.

## Run the simulation on its own thread

A tick that takes long holds up the frame it runs in. That shows most on a client, which runs several ticks again when a
guess was wrong. With a **separate thread**, your game keeps drawing while the simulation works.

It is off by default, as it has a cost: everything you see is one frame later, your own input included, and later still
while ticks are slow. Turn it on if the profiler shows frames held up by the simulation. A game whose ticks are short
gains nothing from it. Each player can have their own setting.

```gdscript
extends CheckButton

func _ready() -> void:
	toggled.connect(func(on: bool) -> void: Purr.separate_thread = on)
```

The value it starts with is **Project Settings > Cheetah > Separate Thread**. It does nothing in a web build.

Your own scripts work as before. A command you send while a tick runs goes out right after it. Most other calls on the
session wait for that tick, so call them only when something happens, and not every frame. A component your code reads for
the first time can take a frame more to have its values.
