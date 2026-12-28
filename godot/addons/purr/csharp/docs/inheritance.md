<!-- Written by the framework's docs tool from its shared page inheritance.md: edit that page and write it again, not this file. -->

# Simulated classes under other classes

A class that derives from `SimulatedIdentity` (or one of the simulated Godot body base classes) can derive from another simulated class, abstract ones included. Override its methods, call the
base's body, find every object of the base and test which class one is, as you would anywhere else.

Here the base, `Pickup`, is abstract. It has a method each class under it gives a body, and a tick method a class may
override. A coin gives its own points; a jump boost gives one point, and overrides the tick: it calls the base's body
first, then bobs.

```csharp
public abstract partial class Pickup : SimulatedIdentity
{
    public abstract int Points();

    [Simulate]
    protected virtual void Spin()
    {
        Rotation += new Vector3(0, Match.DeltaTime, 0);
    }
}
```

The coin, in a file of its own:

```csharp
public partial class Coin : Pickup
{
    [Export] public int BonusPoints = 5;

    public override int Points() => BonusPoints;
}
```

The jump boost, in a file of its own:

```csharp
public partial class JumpBoost : Pickup
{
    [Export] public float Duration = 5f;

    public override int Points() => 1;

    [Simulate]
    protected override void Spin()
    {
        base.Spin();                                   // Pickup's turn, then a bob of its own
        Position += Vector3.Up * Mathf.Sin(Match.Time * 3) * 0.01f;
    }
}
```

A collector finds every pickup near it, whichever class it is:

```csharp
public partial class Collector : SimulatedIdentity
{
    public int Score;
    public float Boosted;

    [Simulate]
    void Collect()
    {
        foreach (var pickup in FindAll<Pickup>())     // every Coin and every JumpBoost
        {
            if (pickup.GlobalPosition.DistanceTo(GlobalPosition) > 1) continue;
            Score += pickup.Points();                  // the Coin's or the JumpBoost's
            if (pickup is JumpBoost boost) Boosted = boost.Duration;
            pickup.QueueFree();
        }
    }
}
```

## How it works in the match

- **Each class holds the fields it declares.** A `Coin` holds its own fields and `Pickup`'s, and is found as both.
- **Finding the base finds every class under it**: a search for `Pickup`, in simulated code and in this machine's code,
  gives every `Coin` and every `JumpBoost`. Test which one it is as your language does, and read the class's own
  fields after the test.
- **An override runs for the objects of its class**, both where the base's own code calls the method and where it is
  called through a reference of the base's type. Which body runs is known when the game is built, so a call costs what
  a plain call does; only a call through a reference tests the object's class.
- **An override runs in the base's order**, unless it says an order of its own. What is ordered against the base's method
  is ordered against every override of it too.
- **An override calls the base's body** where it wants it, before its own lines, after them, or not at all.
- **This machine's code is inherited too**: the base's views and local handlers run for the classes under it, an
  override in its place.

## Interfaces

What classes with no base in common all do is an interface. Here it's being hurt:

```csharp
public interface IDamageable
{
    void TakeHit(int amount);
}
```

A crate has planks to lose:

```csharp
public partial class Crate : SimulatedRigidBody3D, IDamageable
{
    public int Planks = 3;

    public void TakeHit(int amount)
    {
        Planks -= amount;
        if (Planks <= 0) QueueFree();
    }
}
```

And a knight has armor:

```csharp
public partial class Knight : SimulatedCharacterBody3D, IDamageable
{
    public int Hp = 100, Armor = 2;

    public void TakeHit(int amount) => Hp -= Mathf.Max(amount - Armor, 1);
}
```

Spikes hurt whatever touches them and has the interface, with no word of crates or knights:

```csharp
public partial class Spikes : SimulatedArea3D
{
    [On<Events.Touched>]
    void OnTouched(Events.Touched t)
    {
        if (t.Other is IDamageable hurt) hurt.TakeHit(10);
    }
}
```

A field, a list and a parameter can be of an interface: it's a reference to the object. One object answers to an interface once.

## Refused

- **Hiding a member of the base** (`new`, or the same name without `override`), and an override marked as another
  kind (PCS0501): mark the base's `virtual` and write `override`, or give the member its own name.
- **An abstract method called where no class the code runs for gives it a body** (PCS0501): give it a body under that
  class, or make it `virtual` with a body in the base.
- **A `[Command]` overridden** (PCS0501): a command is one for every class. Call a `virtual` method in it, which each
  class overrides.
- **A generic simulated class** (PCS0500): write a class for each type, with what they share in a base class.
- **`is` or `as` on the method's own object** (PCS0534): write a virtual method each class overrides.
