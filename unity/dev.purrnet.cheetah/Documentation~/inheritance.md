<!-- Written by the framework's docs tool from its shared page inheritance.md: edit that page and write it again, not this file. -->

# Simulated classes under other classes

A class that derives from `SimulatedIdentity` can derive from another simulated class, abstract ones included. Override its methods, call the
base's body, find every object of the base and test which class one is, as you would anywhere else.

Here the base, `Pickup`, is abstract. It has a method each class under it gives a body, and a tick method a class may
override. A coin gives its own points; a jump boost gives one point, and overrides the tick: it calls the base's body
first, then bobs.

```csharp
public abstract class Pickup : SimulatedIdentity
{
    public abstract int Points();

    [Simulate]
    protected virtual void Spin()
    {
        transform.Rotate(0, 90 * Match.deltaTime, 0);
    }
}
```

The coin, in a file of its own:

```csharp
public class Coin : Pickup
{
    public int bonusPoints = 5;

    public override int Points() => bonusPoints;
}
```

The jump boost, in a file of its own:

```csharp
public class JumpBoost : Pickup
{
    public float duration = 5f;

    public override int Points() => 1;

    [Simulate]
    protected override void Spin()
    {
        base.Spin();                                   // Pickup's turn, then a bob of its own
        transform.localPosition += Vector3.up * Mathf.Sin(Match.time * 3) * 0.01f;
    }
}
```

A collector finds every pickup near it, whichever class it is:

```csharp
public class Collector : SimulatedIdentity
{
    public int score;
    public float boosted;

    [Simulate]
    void Collect()
    {
        foreach (var pickup in FindAll<Pickup>())     // every Coin and every JumpBoost
        {
            if (Vector3.Distance(pickup.transform.position, transform.position) > 1) continue;
            score += pickup.Points();                  // the Coin's or the JumpBoost's
            if (pickup is JumpBoost boost) boosted = boost.duration;
            Destroy(pickup.gameObject);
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

In plain C#, `UnityEngine.Object.FindObjectsByType<Pickup>(FindObjectsSortMode.None)` finds active Unity objects
of the base class and its subclasses. On Unity 6000.5 and newer, leave out `FindObjectsSortMode.None`: the form with
it is deprecated there and gives a warning. In simulated code use `FindAll<Pickup>()`. A scene's field
typed by the base (`public Pickup next;`) takes an object of any class under it.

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
public class Crate : SimulatedIdentity, IDamageable
{
    public int planks = 3;

    public void TakeHit(int amount)
    {
        planks -= amount;
        if (planks <= 0) Destroy(gameObject);
    }
}
```

And a knight has armor:

```csharp
public class Knight : SimulatedIdentity, IDamageable
{
    public int hp = 100, armor = 2;

    public void TakeHit(int amount) => hp -= Mathf.Max(amount - armor, 1);
}
```

Spikes hurt whatever touches them and has the interface, with no word of crates or knights:

```csharp
public class Spikes : SimulatedIdentity
{
    [On<Events.Touched>]
    void OnTriggerEnter(Collider other)
    {
        if (other.TryGetComponent(out IDamageable hurt)) hurt.TakeHit(10);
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

- **A base class in another assembly** (PCS0501): keep both classes in one assembly.
