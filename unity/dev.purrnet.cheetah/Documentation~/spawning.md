<!-- Written by the framework's docs tool from its shared page spawning.md: edit that page and write it again, not this file. -->

# Spawning, owners and finding objects

The match's code makes and destroys the match's objects, the same on every machine. What it makes is in the match
from the end of the tick: every machine shows it from then on.

## An object for each player

When the host plays too, the match handles that player's join at the end of the first tick.
If a scene object increments `age` from zero every tick, its join handler already sees `1`.
A check for `age == 0` would skip the first player. For setup that should happen only once,
store a flag in the match and set it when you create the objects. A checkpoint keeps the flag
alongside those objects.

In Unity, the **Player Spawner** component does this without code: give it a player prefab and, if you like, spawn
points. In Godot, add a **PurrPlayerSpawner3D** node (**PurrPlayerSpawner2D** in a 2D game) to the main scene and drag
the player's `.tscn` into its **Player Scene**. Its **Spawn Points** can be `Marker3D` nodes. In Unreal, drag a **Purr
Player Spawner** into the level from **Place Actors > PurrNet Cheetah**. To do more than that, write your own.

Hear each player join, make their object, and give it to them. A player who comes back, or who joins a match loaded
from a checkpoint, may still have theirs ([A player who comes back](events.md#a-player-who-comes-back)), so look for it
first:

```csharp
public class Arena : SimulatedIdentity
{
    public Player playerPrefab;                          // a prefab, set in the Inspector
    public int joined;

    [On<Events.PlayerJoined>]
    void Join(Events.PlayerJoined e)
    {
        if (Match.TryGetPlayer<Player>(e.player, out _)) return;   // they still have theirs

        var player = Instantiate(playerPrefab, new Vector3(joined * 4, 1, 0), Quaternion.identity);
        player.number = joined;                          // its values: the lines right after Instantiate
        player.GiveOwnership(e.player);                  // its owner: their input steers it
        joined++;
    }
}
```

`Instantiate` takes a prefab set in the Inspector: a `GameObject` field, or one of a component on the prefab's root (`public
Player playerPrefab;`, `public PurrRigidbody puckPrefab;`), which gives back the new object's. For the rest of its run, the
code that made an object can use it as any other: its fields, its methods, its transform, its body and its children. All of
that is part of the spawn:

```csharp
public class Rink : SimulatedIdentity
{
    public GameObject puckPrefab;
    public PurrRigidbody puck;

    [On<Events.EarlySpawned>]
    void Begin()
    {
        var spawnedPuck = Instantiate(puckPrefab, transform.position, Quaternion.identity);
        puck = spawnedPuck.GetComponent<PurrRigidbody>();
        puck.isKinematic = true;
    }
}
```

Its `[On<Events.EarlySpawned>]` and `[On<Events.Spawned>]` methods run at the end of the tick, after those lines (Unity
runs `Awake` inside `Instantiate`, before them), so a field that they set still has the prefab's value until then.

An object of the match can't be copied: `Instantiate` of one is refused (PCS0523). Instantiate a prefab asset.

### Reusing a fixed number of projectiles

For a gallery with eight balls, place eight `Shot` objects in the scene and assign them to the gun's
`pool` in the Inspector. Give each a dynamic `PurrRigidbody2D` with **Simulated** off, gravity scale zero,
and a circle collider with a bouncy material. Give the gun to its player with `GiveOwnership`.
The gun checks the current state before reusing a shot. This read and write through a reference runs on
one thread (PCS0902), so a shot already taken this tick cannot be handed out twice.

```csharp
public class GalleryGun : SimulatedIdentity
{
    public Shot[] pool;
    public int ammo = 12;
    public int cooldown;

    void Fire(Vector2 origin, Vector2 velocity)
    {
        if (ammo <= 0 || cooldown > 0) return;
        for (int i = 0; i < pool.Length; i++)
        {
            var shot = pool[i];
            if (shot == null) continue;
            if (shot.active) continue;
            shot.Launch(origin, velocity);
            ammo--;
            cooldown = 6;
            return;
        }
        // All eight are busy. Leave ammo and cooldown alone.
    }

    [Simulate]
    void TickGun()
    {
        if (cooldown > 0) cooldown--;
        if (Input.GetKeyDown(KeyCode.Space)) Fire(Vector2.zero, Vector2.up * 10f);
    }
}
```

Each pooled shot tracks its own flight and hit count.

```csharp
public class Shot : SimulatedIdentity
{
    public bool active;
    public int hits;

    public void Launch(Vector2 origin, Vector2 velocity)
    {
        var body = GetComponent<PurrRigidbody2D>();
        body.simulated = true;
        body.position = origin;
        body.linearVelocity = velocity;
        hits = 0;
        active = true;
    }

    [On<Events.Touched2D>]
    void OnCollisionEnter2D(Collision2D collision)
    {
        if (!active) return;
        hits++;
        if (hits >= 4) Recycle();
    }

    public void Recycle()
    {
        active = false;
        var body = GetComponent<PurrRigidbody2D>();
        body.linearVelocity = Vector2.zero;
        body.angularVelocity = 0f;
        body.simulated = false;
    }
}
```

Call `Recycle()` when a target scores or the shot expires, and on every shot at round reset. In a
`[View]` method, set the sprite's visibility from `active`. Disabling physics alone leaves the sprite visible.

To check a rebound, fire left at a vertical rail with room for the ball to bounce back. First wait for
`hits` to increase. Then allow further ticks for the body's `linearVelocity.x` to become positive before
recycling it. Give each wait a deadline. The [collision message](physics2d.md#touches) can be visible
before the new velocity, and its `relativeVelocity` describes the approach.

## Removing it when they leave

In the player's own script, every player object hears that a player left; the one they owned destroys itself:

```csharp
public class Player : SimulatedIdentity
{
    public int number;

    [On<Events.PlayerLeft>]
    void Leave(Events.PlayerLeft e)
    {
        if (owner == e.player) Destroy(gameObject);
    }
}
```

`Destroy(gameObject)` destroys it at the end of the tick, on every machine. Another object is destroyed the same way through a
reference to it, as an entity you hold is. This machine's code (a HUD, a `[View]` method) doesn't destroy what the
match has: it sends a [command](commands.md) that does. For an explosion or a sound as it goes, hear its destroyed
event in a method marked `[On<T>, Local]` ([Events](events.md)).

The build refuses it at its line: `Destroy(gameObject)` in a `[View]` (PCS0553) or in a click's method (PCS0532).

What this machine's code destroys all the same is made again in the next frame, as the match still has it: the last one
is gone with what your code had put on it.

A scene's own object is the exception. Unity can't make one again, so the Console warns of it and nothing shows it on
this machine from then on. A part destroyed inside a prefab's object is made again from the prefab, and fields that named
it name the new one.

`Destroy(other.gameObject)` destroys another object, and `entity.Destroy()` an `Entity` you hold.

## Owners

Every simulated object can have an owner, one of the match's players. Input read in an object's tick is its owner's
(see [Input](input.md)); an object with no owner reads the host's. Its owner is also who may send its owner-only
commands ([Commands](commands.md)).

A player is the same player on every machine: the one a join or a leave names, an object's owner, a command's sender.
The match's code keeps one in a field and compares two; it doesn't count with one or make one, since what the network
calls a player is this machine's. This machine's code may read a player's number, to show "Player 2" or pick a color.
Whether this machine's player owns an object, `isOwner`, is this machine's answer: read it in a `[View]` method and
plain code, and compare the owner with a player in the match's code.

```csharp
using PurrNet;

public class Round : SimulatedIdentity
{
    public PlayerID seeker;                              // the player who seeks
    public bool hasSeeker;

    [On<Events.PlayerJoined>]
    void Join(Events.PlayerJoined e)
    {
        if (hasSeeker) return;
        seeker = e.player;
        hasSeeker = true;
    }
}
```

- `owner` is the `PlayerID` who owns it, `default` for nobody. `GiveOwnership(player)` and `RemoveOwnership()` change
  it during the match, in the match's code.
- `isOwner` says whether this machine's player owns it: read it in a `[View]`, an `[On<T>, Local]` or plain C#. In the
  match's code it is refused (PCS0587), since every machine runs that code: compare `owner` with a player there.
- Write `using PurrNet;` for `PlayerID` in both setups. Cheetah supplies the type in standalone projects and
  uses PurrNet Lion's own type when it's installed. Match code can store and compare players. Read `sender.id` only in
  a view or plain C# (PCS0586). For a seat or a color, keep a field of your own.
- `[Simulate, With<Owner>]` runs a method only for objects a player owns.

### Its children get the owner too

An owner given to an object is given to the simulated objects under it as well, at any depth: a player's hands, their
weapon, the turret on their tank. It's the same whether you give it as you spawn the object or later. So a child's own
simulated code reads that player's input too, with nothing to write.

- Giving the parent another owner gives it to every child, also to one you had given to somebody else. To have one
  child differ, give it its own owner after the parent's.
- Taking the parent's owner away takes it from the children of that same player. A child of another player keeps theirs.
- What you put under an owned object **later** keeps the owner it has, or none, also when you spawn it there. Give it
  one when you do, as when a player picks up a weapon.
- A child gets an owner if it has simulated code of its own. One that is only a model or a collider needs none.

To give each child its own owner instead, turn off **Project Settings > PurrNet Cheetah > Match > Propagate ownership**,
or write `[assembly: Settings(propagateOwnership = false)]` ([A game's settings](settings.md)).

### A player's own object

Give the object that stands for a player the base `SimulatedPlayerIdentity<T>`, and you can get it from the player. A
command gets the one of whoever sent it:

```csharp
public class Player : SimulatedPlayerIdentity<Player>
{
    public int coins = 100;
}
```

The shop then takes the buyer's coins:

```csharp
public class Shop : SimulatedIdentity
{
    public int sold;

    [Command]
    public void Buy(int price, [Sender] Player buyer = null)   // a button calls shop.Buy(5)
    {
        if (buyer == null || buyer.coins < price) return;
        buyer.coins -= price;
        sold++;
    }
}
```

| To get | Write | Where |
|---|---|---|
| Who sent a command | `[Sender] Player buyer = null` | A `[Command]`, last |
| A player's | `Player.TryGetPlayer(id, out var player)` | Anywhere |
| Everyone's, the oldest first | `Player.allPlayers` | Anywhere |
| This machine's | `Player.TryGetLocal(out var player)` | A `[View]`, an `[On<T>, Local]` or plain C# |

For a class with another base, write `Match.TryGetPlayer<Mover>(id, out var mover)`, `Match.AllPlayers<Mover>()` and
`Match.TryGetLocalPlayer<Mover>(out var mover)`. `[Sender]` takes any simulated class.

- There is nothing to register: it's the object of that class the player owns now. Give it to someone else, and it's
  theirs.
- A player with none gives `null` (or `false`): before their object is spawned, and after it's destroyed. Test it.
- If a player owns several of the class, you get the oldest, the same one on every machine.
- An object that is turned off still counts.

A player takes or hands back an object by sending a command: see [Commands](commands.md).

## Finding objects, and other objects' fields

`FindAll<T>()` gives every object of a class. A field of a simulated class's type names another object: read its
fields and call its methods through it, and test it first, as it may name nothing.

```csharp
public class Turret : SimulatedIdentity
{
    public float reach = 8;

    [Simulate]
    void Shoot()
    {
        Target target = null;
        float best = reach;
        foreach (var t in FindAll<Target>())
        {
            float away = Vector3.Distance(t.transform.localPosition, transform.localPosition);
            if (away >= best) continue;
            best = away;
            target = t;
        }
        if (target != null) target.Hurt(1);             // another object's method
    }
}
```

This machine's code finds them too, to show them:

In plain C#, find active Unity objects by their simulated class:

```csharp
var targets = UnityEngine.Object.FindObjectsByType<Target>(FindObjectsSortMode.None);
```

On Unity 6000.5 and newer, leave out `FindObjectsSortMode.None`: the form with it is deprecated there and
gives a warning.

This searches the objects on this machine. In plain C#, `Match.FindAll<T>()` reads component structs such as
`struct Bullet : IComponent`. Use `FindAll<Target>()` in simulated code to query the match.

Every simulated object is also an entity of the match, an `Entity`. A field of a simulated class's type
(`public Target target;`) names another object and reads better, but an `Entity` kept in a field does the same: it
stays valid after the object is gone, and tests as gone. An entity is sent events (`target.Send(...)`), destroyed
(`entity.Destroy()`) and snapped (`entity.Snap()`, below).

An object's own is its `entity`.

A reference to an object that is gone, or that was never set, names nothing. A read through it gives zeros, a change
through it does nothing and the match goes on. While you develop, the line logs an error once that names the reference.
Test it first, and it says nothing:

```csharp
if (target == null) return;
target.Hurt(1);
```

An object spawned in this tick passes that test in the code that spawned it. For other objects' code it's null until the
tick ends, as its values can't be read before.

## Changing the parent

An object can be put under another, and taken out again. The parent changes at the end of the tick. Where the code has
just made one of the two, that code finds the one under the other at once.

```csharp
public class Rider : SimulatedIdentity
{
    public Seat seat;

    [On<Events.Spawned>]
    void Mount()
    {
        if (seat == null) return;
        transform.SetParent(seat.transform, false);      // false: keep its place under the new parent
        transform.localPosition = Vector3.up;
    }
}
```

Without `false`, it keeps its place in the world instead; set its place under the parent only with `false`, as the
other is worked out when the tick ends. Taking it out again is the same call with no parent (`null`).

`transform.parent`, `transform.childCount`, `transform.GetChild(i)` and Unity's searches up and down read the result.

## Teleporting

An object glides between ticks on screen. After moving one far away, call `entity.Snap()`, and it appears there instead of
sliding across the level:

```csharp
public class Crate : SimulatedIdentity
{
    public Vector3 home;

    [Simulate]
    void Fall()
    {
        if (transform.localPosition.y > -10) return;
        transform.localPosition = home;
        entity.Snap();
    }
}
```

Call it in the same tick as the move: a respawn, a portal, wrapping round the screen's edge. Another object is snapped
through a reference to it.

`other.entity.Snap()`.
