<!-- Written by the framework's docs tool from its shared page settings.md: edit that page and write it again, not this file. -->

# A game's settings

What the match is (how fast it ticks, how many play, whether another player takes it over when its host leaves) is
set once for the whole game. Every machine in a match needs a build with the same settings; the host's tick rate is
the one every player uses.

| Setting | What it does |
|---|---|
| Tick rate | Ticks per second, from 1 to 1000. The match's delta time is one tick. A change takes effect in the next match |
| Max players | The most players in a match. Network traffic grows with the square of it. Players need builds with the same value to play together |
| Timeout | How many seconds a player can go silent before they're dropped, and how long players wait for a silent host, from 2 to 3600 ([When a player's game freezes](network.md#when-a-players-game-freezes)). It can change without a new build for the others: each machine goes by its own |
| Max rewind | How many seconds back physics queries can look, for lag compensation ([Physics](physics.md)). `0` keeps no collider history |
| Host migration | When the host leaves, another player's machine takes the match over ([Where a match is played](network.md#when-the-host-leaves)). It can only restore what that player could see, so leave it off in a game that hides state from players ([Visibility](visibility.md)) |
| Authenticator | Who may join ([Who may join a match](who-joins.md)). Without one, anyone can join |

One line of C#, once, in any script of the game:

```csharp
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
| `prediction` | How clients keep up. `Prediction.Rollback` has little or no input delay: a client guesses others' inputs and runs ticks again when a guess was wrong. `Prediction.Delay` never guesses, and delays input until it reaches the host in time. `Prediction.Owned` predicts what this player owns (and its children), and shows everything else from the host's confirmed ticks | `Prediction.Rollback` |
| `predictionRange` | With `Prediction.Rollback`, how far from this player's objects a client predicts, in world units; objects farther away show their last confirmed state. Needs a place (a `Transform`, a node's position) | everything is predicted |
| `maxRewind` | Max rewind, in seconds | `0` |
| `hostMigration` | Host migration | `false` |
| `shards` | Splits the world between several servers by position, for worlds too big for one. Needs `reach` | `false` |
| `reach` | With `shards`, how far anything in the game can see or act, in world units | none |
| `authenticator` | Who may join: `typeof` a `MatchAuthenticator<T>` of yours | anyone can join |

A game with no `[assembly: Settings(...)]` takes **Project Settings > Cheetah**, as GDScript does (below): Max
Players (16 unless you change it), Timeout, Host Migration and Max Rewind. It ticks at Godot's own rate, **Physics > Common >
Physics Ticks per Second**. Once the game has the attribute, the attribute is all its settings: a field it leaves out
has the attribute's default, not the Project Settings' value. The game's title is Godot's **Application > Config > Name**.

For a headless build, set `cheetah/max_players` in `project.godot` before building. For example, to allow eight
players, put `max_players=8` under `[cheetah]`. The other keys are `cheetah/timeout` (seconds),
`cheetah/host_migration`, `cheetah/max_rewind` (seconds), `cheetah/correction_smoothing`, `cheetah/authenticator` and `cheetah/debug/desync_check`.
