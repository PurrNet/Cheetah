<!-- Written by the framework's docs tool from its shared page random.md: edit that page and write it again, not this file. -->

# Random numbers

In simulated code, the engine's own random calls give the match's numbers: every machine rolls the same ones, and a
rollback replays the same values. The server seeds each match as it starts, so separate matches can roll differently.

A guest can replay the same rolls. To keep a deal private, keep both the deal and its source off
the guest. See [predicting without a secret](visibility.md#predicting-without-a-secret).

The world hash covers the match's state. If the game never uses the match seed (no match rolls, seed reads or
generator fields in match state), the seed is left out of that state. Two solo runs with the same build, starting
state and inputs can then have identical hashes at the same tick. To try the random calls, record the rolls
themselves. A single roll can repeat even with different seeds.

```csharp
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

`GD.Randf()`, `GD.Randi()` and `GD.RandRange(from, to)` roll the match's numbers:

- `GD.Randf()`: a `float` from 0 up to 1.
- `GD.RandRange(from, to)` of two `double`s: a `double` between them.
- `GD.RandRange(from, to)` of two `int`s: from `from` to `to`, both ends included, either way round, each value as
  likely, as Godot's: `GD.RandRange(1, 6)` rolls a die, and `GD.RandRange(int.MinValue, int.MaxValue)` can give
  either end.
- `GD.Randi()`: a `uint` from 0 to 2147483647. `Random.NextInt()` (below) gives an `int`.

`PurrNet.Cheetah.Random` rolls the same numbers in Unity's spelling: `Random.NextFloat()` and `Random.Value` (0 up
to 1), `Random.NextInt()` (any non-negative `int`), `Random.Range(min, max)` of two `float`s, and of two `int`s from
`min` up to `max`, `max` left out, as Unity's `Random.Range` is (`Random.Range(10, 20)` gives 10 to 19).
`Random.InsideUnitCircle`, `Random.InsideUnitSphere` and `Random.OnUnitSphere` are points, and `Random.Rotation` any way
round. Write
`PurrNet.Cheetah.Random` in full where the file has `using System;`, whose `Random` is another class.

`GD.Seed` and `GD.Randomize` are refused in simulated code, as is any other `GD` call that neither rolls, hashes nor
prints, with the calls to use instead: the match seeds its rolls as it starts, and a roll depends on the tick, the
object and the method it's in, so the order machines run things in can't change it. A generator of your own (an
xorshift in a field) works too, but there's no need.

## A number from a position

A hash turns a value into a whole number, the same on every machine and every time the game starts. Use one to give
each cell of a map its own look or loot, without keeping it:

```csharp
public partial class Tile : SimulatedIdentity
{
    public Vector3I Cell;
    public int Look;

    [Simulate]
    void Pick()
    {
        Look = Cell.GetHashCode() % 6;    // 0 to 5
    }
}
```

`GetHashCode()` and `GD.Hash()` take an `int`, a `float`, a `bool`, a vector, a `Quaternion` or a `Color`. A vector's is
from 0 to 2147483647. In simulated code the number is the match's: in a view, GodotSharp's `GetHashCode()` gives a
vector another number each time the game starts. `HashCode.Combine` is refused (PCS0200): write
`a.GetHashCode() * 31 + b.GetHashCode()`.

Positions that look equal can differ slightly, and then their hashes have nothing in common. Hash a cell of whole
numbers instead of a position.

## What only this machine shows

In this machine's code, a `[View]` method (or unmarked `_Process`), a method marked `[On<T>, Local]` or a View, the same calls are the engine's own: each
machine rolls its own numbers. Use them for what only shows, such as a particle's jitter or which of three hit
sounds plays.
