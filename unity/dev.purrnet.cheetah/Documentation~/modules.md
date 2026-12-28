<!-- Written by the framework's docs tool from its shared page modules.md: edit that page and write it again, not this file. -->

# Logic that several scripts share

Write a piece of logic once, with the values it keeps, and use it in any script: a cooldown, a combo counter, a burn
that ticks down. It needs nothing special. It's a small type with fields and methods, held in a field of each script
that uses it.

Here it's a struct.

```csharp
using System;

[Serializable]                                   // its fields show in the Inspector
public struct Cooldown
{
    public float length;
    public float left;

    public void Tick()
    {
        if (left > 0) left -= Match.deltaTime;
    }

    public bool Use()
    {
        if (left > 0) return false;
        left = length;
        return true;
    }
}
```

A turret reloads with one:

```csharp
public class Turret : SimulatedIdentity
{
    public Cooldown reload = new Cooldown { length = 0.4f };
    public int shots;

    [Simulate]
    void Fire()
    {
        reload.Tick();
        if (reload.Use()) shots++;
    }
}
```

A beacon has two:

```csharp
public class Beacon : SimulatedIdentity
{
    public Cooldown blink = new Cooldown { length = 1 };
    public Cooldown alarm = new Cooldown { length = 10 };
    public bool lit;
    public int alarms;

    [Simulate]
    void Pulse()
    {
        blink.Tick();
        alarm.Tick();
        if (blink.Use()) lit = !lit;
        if (alarm.Use()) alarms++;
    }
}
```

- **Its fields are the match's**, as the script's own are: predicted, rolled back and the same on every machine.
- **Nothing in it runs by itself.** Your `[Simulate]` method calls it, so the order is the one you read there. A cooldown whose
  step you never call never ends.
- **Each field is one of its own.** `blink` and `alarm` count apart, and so do two beacons.

`[Serializable]` lets the Inspector set each object's `reload.length`, as in any Unity script.

## One that uses others, and its object

One can hold another, and one can be handed the object it's on. Take the object as the base type, and any script can
use it. This one makes whatever has it hop:

```csharp
using System;

[Serializable]
public struct Hop
{
    public Cooldown rest;
    public float height;
    public int hops;

    public void Tick(SimulatedIdentity owner)
    {
        rest.Tick();
        if (!rest.Use()) return;
        hops++;
        owner.transform.position += Vector3.up * height;
    }
}
```

A frog has one, and hands itself over:

```csharp
public class Frog : SimulatedIdentity
{
    public Hop hop = new Hop { rest = new Cooldown { length = 2 }, height = 0.5f };

    [Simulate]
    void Move() => hop.Tick(this);
}
```

It can keep the object too, in a field of the same base type, and test which class it is.

`if (owner is Frog frog)` and `owner.TryGetComponent(out Frog frog)` both give the script, to read and change.

**Moving the object through the parameter has a cost.** The game can't tell which object that is, so the method runs on
one thread. That's fine for a few objects. For thousands, give back how far to move, and let the script move itself.

The build says it with a hint (PCS0903) at the line that moves the object.

## Many of them

Several go in an array, as any value does:

```csharp
public class Caster : SimulatedIdentity
{
    public Cooldown[] spells = new Cooldown[4];
    public int casts;

    [Simulate]
    void Step()
    {
        for (int i = 0; i < spells.Length; i++)
        {
            spells[i].Tick();
            if (spells[i].Use()) casts++;
        }
    }
}
```

## Generic ones, and callbacks

A struct can be generic, and it can call code you hand it, or keep it in an `Action` or `Func` field:

```csharp
using System;

[Serializable]
public struct Best<T> where T : struct
{
    public T value;
    public int changes;

    public void Set(T next)
    {
        value = next;
        changes++;
    }
}

[Serializable]
public struct Countdown
{
    public float left;

    public void Tick(Action done)
    {
        if (left <= 0) return;
        left -= Match.deltaTime;
        if (left <= 0) done();
    }
}

public class Bomb : SimulatedIdentity
{
    public Countdown fuse = new Countdown { left = 3 };
    public Best<int> score;
    public Best<Vector3> spot;

    [Simulate]
    void Burn() => fuse.Tick(() =>
    {
        score.Set(10);
        spot.Set(transform.position);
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

- **`Destroy(owner)`** (PCS0512): that would take only the script off the object. Write `Destroy(owner.gameObject)`.
