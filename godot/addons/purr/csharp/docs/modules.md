<!-- Written by the framework's docs tool from its shared page modules.md: edit that page and write it again, not this file. -->

# Logic that several scripts share

Write a piece of logic once, with the values it keeps, and use it in any script: a cooldown, a combo counter, a burn
that ticks down. It needs nothing special. It's a small type with fields and methods, held in a field of each script
that uses it.

Here it's a struct.

```csharp
public struct Cooldown
{
    public float Length;
    public float Left;

    public void Tick()
    {
        if (Left > 0) Left -= Match.DeltaTime;
    }

    public bool Use()
    {
        if (Left > 0) return false;
        Left = Length;
        return true;
    }
}
```

A turret reloads with one:

```csharp
public partial class Turret : SimulatedIdentity
{
    public Cooldown Reload = new Cooldown { Length = 0.4f };
    public int Shots;

    [Simulate]
    void Fire()
    {
        Reload.Tick();
        if (Reload.Use()) Shots++;
    }
}
```

A beacon has two:

```csharp
public partial class Beacon : SimulatedIdentity
{
    public Cooldown Blink = new Cooldown { Length = 1 };
    public Cooldown Alarm = new Cooldown { Length = 10 };
    public bool Lit;
    public int Alarms;

    [Simulate]
    void Pulse()
    {
        Blink.Tick();
        Alarm.Tick();
        if (Blink.Use()) Lit = !Lit;
        if (Alarm.Use()) Alarms++;
    }
}
```

- **Its fields are the match's**, as the script's own are: predicted, rolled back and the same on every machine.
- **Nothing in it runs by itself.** Your `[Simulate]` method calls it, so the order is the one you read there. A cooldown whose
  step you never call never ends.
- **Each field is one of its own.** `blink` and `alarm` count apart, and so do two beacons.

Godot can't export a struct. Give the script an `[Export]` field, and set it as the node spawns:
`Reload.Length = ReloadTime;`, in an `[On<Events.Spawned>]` method.

## One that uses others, and its object

One can hold another, and one can be handed the object it's on. Take the object as the base type, and any script can
use it. This one makes whatever has it hop:

```csharp
public struct Hop
{
    public Cooldown Rest;
    public float Height;
    public int Hops;

    public void Tick(SimulatedIdentity owner)
    {
        Rest.Tick();
        if (!Rest.Use()) return;
        Hops++;
        owner.Position += Vector3.Up * Height;
    }
}
```

A frog has one, and hands itself over:

```csharp
public partial class Frog : SimulatedIdentity
{
    public Hop Hop = new Hop { Rest = new Cooldown { Length = 2 }, Height = 0.5f };

    [Simulate]
    void Move() => Hop.Tick(this);
}
```

It can keep the object too, in a field of the same base type, and test which class it is.

`if (owner is Frog frog)` gives the script, to read and change. The base type is `SimulatedIdentity2D` in 2D.

**Moving the object through the parameter has a cost.** The game can't tell which object that is, so the method runs on
one thread. That's fine for a few objects. For thousands, give back how far to move, and let the script move itself.

## Many of them

Several go in an array, as any value does:

```csharp
public partial class Caster : SimulatedIdentity
{
    public Cooldown[] Spells = new Cooldown[4];
    public int Casts;

    [Simulate]
    void Step()
    {
        for (int i = 0; i < Spells.Length; i++)
        {
            Spells[i].Tick();
            if (Spells[i].Use()) Casts++;
        }
    }
}
```

## Generic ones, and callbacks

A struct can be generic, and it can call code you hand it, or keep it in an `Action` or `Func` field:

```csharp
using System;

public struct Best<T> where T : struct
{
    public T Value;
    public int Changes;

    public void Set(T next)
    {
        Value = next;
        Changes++;
    }
}

public struct Countdown
{
    public float Left;

    public void Tick(Action done)
    {
        if (Left <= 0) return;
        Left -= Match.DeltaTime;
        if (Left <= 0) done();
    }
}

public partial class Bomb : SimulatedIdentity
{
    public Countdown Fuse = new Countdown { Left = 3 };
    public Best<int> Score;
    public Best<Vector3> Spot;

    [Simulate]
    void Burn() => Fuse.Tick(() =>
    {
        Score.Set(10);
        Spot.Set(Position);
    });
}
```

A method that calls handed code runs on one thread, which a hint says (PCS0936). Where a `bool` says the same, as
`Use()` does, give that back instead: it's as short, and costs nothing.

## Which way to share

| What you share | Write |
|---|---|
| Values and the code that changes them, in scripts with nothing else in common | A type like the ones on this page |
| A calculation that keeps nothing | A static function, called from anywhere |
| Fields and methods every script of a kind has | [A base class](inheritance.md) |
| Behavior that runs by itself on objects of many kinds | A script of its own on the object ([Code over many objects](scripts.md#code-over-many-objects)) |

## Refused

- **`[Simulate]`, `[On<T>]` or `[Command]` on a method of the struct** (PCS0039): only a script's methods run by
  themselves. Call the struct's from one.
- **A C# `event` in the struct** (PCS0132): give back what happened, or keep an `Action` in a field.
