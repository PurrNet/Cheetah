---
title: Random numbers
features: [types-math-random]
---

In simulated code, the engine's own random calls give the match's numbers: every machine rolls the same ones, and a
rollback replays the same values. The server seeds each match as it starts, so separate matches can roll differently.

A guest can replay the same rolls. To keep a deal private, keep both the deal and its source off
the guest. See [predicting without a secret](visibility.md#predicting-without-a-secret).

The world hash covers the match's state. If the game never uses the match seed (no match rolls, seed reads or
generator fields in match state), the seed is left out of that state. Two solo runs with the same build, starting
state and inputs can then have identical hashes at the same tick. To try the random calls, record the rolls
themselves. A single roll can repeat even with different seeds.

```csharp unity
public class Wanderer : SimulatedIdentity
{
    public float arenaHalfSize = 8f;
    public Vector3 target;
    public int kind;
    public bool bonus;

    [Simulate]
    void Pick()
    {
        target = new Vector3(Random.Range(-arenaHalfSize, arenaHalfSize), 0, Random.Range(-arenaHalfSize, arenaHalfSize));
        kind = Random.Range(0, 3);        // 0, 1 or 2: the int form leaves out its max, as Unity's does
        bonus = Random.value < 0.05f;
    }
}
```

```gdscript godot file=wanderer.gd
class_name Wanderer
extends SimulatedIdentity

@export var arena_half_size := 8.0
var target := Vector3.ZERO
var kind := 0
var bonus := false


func _ready() -> void:
	Simulated.on(tick, _pick)


func _pick(_delta: float) -> void:
	target = Vector3(randf_range(-arena_half_size, arena_half_size), 0.0, randf_range(-arena_half_size, arena_half_size))
	kind = randi_range(0, 2)          # 0, 1 or 2: both ends in, as Godot's
	bonus = randf() < 0.05
```

```csharp godot-csharp file=Wanderer.cs
public partial class Wanderer : SimulatedIdentity
{
    [Export] public float ArenaHalfSize = 8f;
    public Vector3 Target;
    public int Kind;
    public bool Bonus;

    [Simulate]
    void Pick()
    {
        float x = (float)GD.RandRange(-ArenaHalfSize, ArenaHalfSize);
        float z = (float)GD.RandRange(-ArenaHalfSize, ArenaHalfSize);
        Target = new Vector3(x, 0, z);
        Kind = GD.RandRange(0, 2);        // 0, 1 or 2: both ends in, as Godot's
        Bonus = GD.Randf() < 0.05f;
    }
}
```

```ts web
import { simulate, Simulated, Vec3, type i32 } from "@purrnet/cheetah";

export class Wanderer extends Simulated {
    arenaHalfSize = 8;
    target = Vec3.zero;
    kind: i32 = 0;
    bonus = false;

    @simulate pick() {
        const h = this.arenaHalfSize;
        this.target = new Vec3((Math.random() * 2 - 1) * h, 0, (Math.random() * 2 - 1) * h);
        this.kind = Math.floor(Math.random() * 3);   // 0, 1 or 2
        this.bonus = Math.random() < 0.05;
    }
}
```

```cpp unreal
UCLASS()
class AWanderer : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) float ArenaHalfSize = 800;
	UPROPERTY() FVector Target = FVector::ZeroVector;
	UPROPERTY() int32 Kind = 0;
	UPROPERTY() bool bBonus = false;

	SIMULATE() void Pick()
	{
		Target = FVector(Match::FRandRange(-ArenaHalfSize, ArenaHalfSize), Match::FRandRange(-ArenaHalfSize, ArenaHalfSize), 0);
		Kind = Match::RandRange(0, 2);      // 0, 1 or 2: both ends included, as FMath::RandRange's
		bBonus = Match::FRand() < 0.05f;
	}
};
```

:::unity
These `UnityEngine.Random` members roll the match's numbers: `Random.Range(float min, float max)`,
`Random.Range(int min, int max)`, `Random.value` (from 0 to 1), `Random.insideUnitCircle`, `Random.insideUnitSphere`,
`Random.onUnitSphere`, `Random.rotation` and `Random.rotationUniform`. Nothing of `PurrNet.Cheetah` is named
`Random`, so write `Random` as in any Unity script.
:::
:::godot
`randf()`, `randi()`, `randf_range(from, to)` and `randi_range(from, to)` roll the match's numbers. `randomize()`,
`seed()`, `randfn()`, `rand_from_seed()` and `RandomNumberGenerator` are refused in simulated code (PGD0020): the
match seeds itself.
:::
:::godot-csharp
`GD.Randf()`, `GD.Randi()` and `GD.RandRange(from, to)` roll the match's numbers:

- `GD.Randf()`: a `float` from 0 up to 1.
- `GD.RandRange(from, to)` of two `double`s: a `double` between them.
- `GD.RandRange(from, to)` of two `int`s: from `from` to `to`, both ends included, either way round, each value as
  likely, as Godot's: `GD.RandRange(1, 6)` rolls a die, and `GD.RandRange(int.MinValue, int.MaxValue)` can give
  either end.
- `GD.Randi()`: any non-negative `int`.

`PurrNet.Cheetah.Random` rolls the same numbers in Unity's spelling: `Random.NextFloat()` and `Random.Value` (0 up
to 1), `Random.NextInt()` (any non-negative `int`), `Random.Range(min, max)` of two `float`s, and of two `int`s from
`min` up to `max`, `max` left out, as Unity's `Random.Range` is (`Random.Range(10, 20)` gives 10 to 19).
`Random.InsideUnitCircle`, `Random.InsideUnitSphere` and `Random.OnUnitSphere` are points, and `Random.Rotation` any way
round. Write
`PurrNet.Cheetah.Random` in full where the file has `using System;`, whose `Random` is another class.

`GD.Seed` and `GD.Randomize` are refused in simulated code, as is any other `GD` call that isn't `GD.Print`, with the
calls to use instead: the match seeds its rolls as it starts, and a roll depends on the tick, the object and the
method it's in, so the order machines run things in can't change it. A generator of your own (an xorshift in a field)
works too, but there's no need.
:::
:::web
`Math.random()` rolls the match's numbers, from 0 up to 1.
:::
:::unreal
The match's have Unreal's names, under `Match::`: `Match::RandRange(Min, Max)` of whole numbers, both ends included,
`Match::FRandRange(Min, Max)`, `Match::FRand()` (from 0 up to 1) and `Match::VRand()` (a direction). `FMath::RandRange` and
an `FRandomStream` in simulated code are refused, and the message names the one to write. An array's `Shuffle` in a Blueprint rolls the
match's. The nodes are **Match Random Integer** and **Match Random Float**.
:::

## What only this machine shows

In this machine's code, a {{view-method}}, a {{local-handler}} or a View, the same calls are the engine's own: each
machine rolls its own numbers. Use them for what only shows, such as a particle's jitter or which of three hit
sounds plays.

:::unity
Never call `System.Random` in simulated code: its seed and its state are outside the match.

## A generator of an object's own

Where an object should roll a sequence of its own, kept in a field (loot, or an AI whose rolls shouldn't change when
other code rolls), use `PurrNet.Cheetah.Builtins.Random`:

```csharp unity
using SimRandom = PurrNet.Cheetah.Builtins.Random;

public class LootChest : SimulatedIdentity
{
    public SimRandom rng;   // no `= new SimRandom(1)` here: see below
    public int coins;
    public float bonus;

    [On<Events.EarlySpawned>]
    void Seed()
    {
        rng = new SimRandom(Random.Range(1, int.MaxValue)); // a seed of its own, the same on every machine
    }

    [Command, WithOwnership]
    public void Open()
    {
        coins += rng.NextInt(1, 7);          // 1 to 6
        bonus = rng.NextFloat(0.5f, 1.5f);
    }
}
```

**Seed it in `[On<Events.EarlySpawned>]`, never in the field's initializer.** Unity runs a field's initializer as
plain C# while it makes the component, outside the match, where a generator can't be made:
`public SimRandom rng = new SimRandom(1);` throws an `InvalidOperationException`. `[On<Events.EarlySpawned>]` runs in
the match, once, before the object's first tick. Generators with the same seed roll the same numbers: seed each from
the match's own `Random.Range`, as above, or with a number you chose where the rolls should be the same every match.

| Call | Gives |
|---|---|
| `rng.NextInt(min, max)` | a whole number from `min` up to, not including, `max` |
| `rng.NextInt(max)` | ...from 0 |
| `rng.NextInt()` | any `int` |
| `rng.NextFloat(min, max)` | a number from `min` to `max` |
| `rng.NextFloat(max)`, `rng.NextFloat()` | ...from 0 to `max`, or to 1 |
| `rng.NextBool()` | `true` or `false` |
| `rng.NextFloat2Direction()`, `rng.NextFloat3Direction()` | a direction, of length 1 |
| `rng.NextQuaternionRotation()` | a rotation |

Each call moves the generator on, so call it on the field (`rng.NextInt(6)`). A copy (`var r = rng;`) rolls the same
numbers again, and the field stays where it was.
:::
