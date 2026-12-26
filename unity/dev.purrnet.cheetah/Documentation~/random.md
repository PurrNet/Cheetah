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

These `UnityEngine.Random` members roll the match's numbers: `Random.Range(float min, float max)`,
`Random.Range(int min, int max)`, `Random.value` (from 0 to 1), `Random.insideUnitCircle`, `Random.insideUnitSphere`,
`Random.onUnitSphere`, `Random.rotation` and `Random.rotationUniform`. Nothing of `PurrNet.Cheetah` is named
`Random`, so write `Random` as in any Unity script.

## A number from a position

A hash turns a value into a whole number, the same on every machine and every time the game starts. Use one to give
each cell of a map its own look or loot, without keeping it:

```csharp
public class Tile : SimulatedIdentity
{
    public Vector3Int cell;
    public int look;
    public int seed;

    [Simulate]
    void Pick()
    {
        look = PurrNet.Cheetah.Math.Hash(cell) % 6;   // 0 to 5
        seed = cell.GetHashCode();                    // Unity's own number for it, which can be negative
    }
}
```

- `PurrNet.Cheetah.Math.Hash` takes a number, a vector (`Vector3`, `Vector3Int`, `float3`, `int3` and the like), and
  gives 0 to 2147483647, so `%` never goes negative. Neighboring cells get unrelated numbers.
- `GetHashCode()` of a number, an enum, a vector, a `Quaternion` or a `Color` gives the number Unity gives. It follows
  the value closely, so `% 6` of it can show stripes, and it can be negative.
- `math.hash` gives Unity's number too. It's a `uint`, so cast it where it's made: `(int)math.hash(cell)` or
  `(int)(math.hash(cell) % 6)`.
- `HashCode.Combine` is refused (PCS0200), since .NET's gives another number each time the game starts. Write
  `a.GetHashCode() * 31 + b.GetHashCode()`.

`Math.Hash` gives 0 and -0 different numbers, and `GetHashCode()` the same one.

Positions that look equal can differ slightly, and then their hashes have nothing in common. Hash a cell of whole
numbers instead of a position.

## What only this machine shows

In this machine's code, a `[View]` method, a method marked `[On<T>, Local]` or a View, the same calls are the engine's own: each
machine rolls its own numbers. Use them for what only shows, such as a particle's jitter or which of three hit
sounds plays.

Never call `System.Random` in simulated code: its seed and its state are outside the match.

## A generator of an object's own

Where an object should roll a sequence of its own, kept in a field (loot, or an AI whose rolls shouldn't change when
other code rolls), use `PurrNet.Cheetah.Builtins.Random`:

```csharp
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
