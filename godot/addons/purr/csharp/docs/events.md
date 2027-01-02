<!-- Written by the framework's docs tool from its shared page events.md: edit that page and write it again, not this file. -->

# Events

An event is something that happens in the match: a hit, a round that ends. Simulated code sends it, to one entity or
to the whole match, with the values it carries. Its handlers hear it in the match, on every machine, at the end of the
tick it was sent in.

```csharp
public struct Hit : IEvent
{
    public int Damage;
    public Vector3 From;
}

public partial class Player : SimulatedIdentity
{
    public int Hp = 3;
    public Vector3 Home;

    [On<Events.Spawned>]
    void Placed() => Home = Position;

    [On<Hit>]                                        // in the match: every machine agrees on the health
    void Hurt(Hit hit)
    {
        Hp -= hit.Damage;
        if (Hp > 0) return;
        Hp = 3;
        Position = Home;
    }
}
```

Something sends it to the entity it happens to:

```csharp
public partial class Spikes : SimulatedIdentity
{
    public float Reach = 1f;

    [Simulate]
    void Prick()
    {
        foreach (var player in FindAll<Player>())
            if (player.Position.DistanceTo(Position) < Reach)
                player.Send(new Hit { Damage = 1, From = Position });       // to that player
    }
}
```

- **An event** carries what a field holds: numbers, bools, enums, vectors, text, a reference to an entity.
- **Sent to an entity**, it is heard by the handlers of that entity's scripts. One that is destroyed no longer hears what is
  sent to it after that: when an entity tells itself of its end, send the event first and destroy it on the next line.
- **Heard at the end of the tick**, after every per-tick method ran, on every machine alike. What a handler changes is
  the match's, rolled back and checked as any field.

A handler takes the event, or nothing where it reads none of it (`[On<Events.Spawned>] void Placed()`).

## To the whole match

An event sent to the whole match reaches every script that has a handler for it.

```csharp
public struct RoundOver : IEvent
{
    public int Number;
}

public partial class Arena : SimulatedIdentity
{
    public int Rounds;
    public float TimeLeft = 60f;

    [Simulate]
    void Count()
    {
        TimeLeft -= Match.DeltaTime;
        if (TimeLeft > 0f) return;
        TimeLeft = 60f;
        Match.Send(new RoundOver { Number = Rounds + 1 });                  // to the whole match
    }

    [On<RoundOver>]
    void Begin(RoundOver round) => Rounds = round.Number;
}
```

Each `Match.Send` queues one event. At the end of the tick, `Begin` runs once for every matching `Arena` entity.
A `static` handler with only the event or singleton parameters runs once per send, even if there are no arenas.

On this machine, each matching instance currently shown hears the broadcast in its
`[On<RoundOver>, Local]` method. Add `Verified` to wait for confirmation. For one banner per broadcast
regardless of how many arenas are shown, subscribe once with `PurrEvents.Subscribe<RoundOver>`.
An individual object's `Subscribe<RoundOver>` only hears events sent directly to that object.

Use separate event types for broadcasts and targeted sends when a handler needs an entity. For example, send
`RoundOver` to the match and `Hit` to one player. To wait inside a handler, send a separate event to that entity.

### In a world split between servers

With [`shards`](settings.md), an event sent to the whole match goes to the whole world, whichever region's code sent it:

- An object's `[On<RoundOver>]` method runs once for each object, in every region.
- A `static` one runs once for the match, in the region that sent it.
- `[Local]` methods and `PurrEvents.Subscribe` run on every player's machine, wherever the player is. An event from a
  region the player isn't near comes once the server confirmed it, a few ticks later.

An event sent to one object still reaches only the players who are near it.

**An object in the event may be `null`** on a machine whose player isn't near it. Send what a banner needs along with it,
such as the boss's name.

**In order:** events of one type from one region are heard in the order they were sent. Others can change places by a few
ticks. A player who joins later hears what's sent from then on.

**What it costs:** it depends on who hears the event.

- Only `[Local]` methods and `PurrEvents.Subscribe`: eight regions that each send 50 a second cost a player about 5 KB a
  second. The game's play never waits for these, and they never cost a player more than about 35 KB a second. Past some
  3,000 a second from all regions together, players near a region still hear all it sends, and the others miss some of the
  type that's sent most.
- `[On<RoundOver>]` methods of objects too: every region gets every one. A region takes in 64 messages a tick from the
  others, and the rest waits for the next tick, so send what a whole world should know, not every shot.

## Built-in events

The match sends its own events: an entity made and destroyed, shown and hidden on this machine, a player joining and
leaving, bodies touching.

| Event | When |
|---|---|
| `Events.EarlySpawned` | The entity is made, before its first tick |
| `Events.Spawned` | Then, once every `EarlySpawned` of what was made with it has run |
| `Events.Destroyed` | The entity is destroyed |
| `Events.Shown`, `Events.Hidden` | This machine starts showing it (made, or there as it joined) / stops without its destruction (a rollback took it back). `[On<T>, Local]` only |
| `Events.PlayerJoined`, `Events.PlayerLeft` | A player (`e.Player`) joined or left. A join says whether they [were here before](#a-player-who-comes-back): `e.Rejoined` |
| `Events.Touched`, `Events.Parted`, `Events.Hit`; `Events.Touched2D`, `Events.Parted2D`, `Events.Hit2D` | Bodies start touching, stop, meet fast (`t.Other`, see [Physics](physics.md)) |
| `Events.JointBroke` | A joint broke |
| `Events.TargetReached`, `Events.NavigationFinished` | A node's [agent](navigation.md#an-agent) came to its target, or to the end of its path |
| `Events.Disconnected` | This machine left a match or couldn't join it. `[On<T>, Local]` only (see [When a join is refused](refused-join.md)) |

Godot's own `_Ready`, `_Process` and `_ExitTree` stay Godot's, on this machine; marking one `[Simulate]` or `[On<T>]`
is refused (`PGC0001`).

**A plain script**, such as a menu's, isn't simulated, so none of these reach it. `Session` tells it who joined and left:
[Show who is in the match](network.md#show-who-is-in-the-match).

### A player who comes back

A player who left, or whose connection was lost, joins again when they come back. `e.Rejoined` says so:

- **True**: this player was in this match before. After a [checkpoint](saved.md#who-comes-back-to-a-saved-match) is loaded,
  it's true for every player number the saved match had seen.
- **False**: someone new, also where a full match gave them the number of a player who left long ago. Start over what
  you keep for each player, such as a score.
- **False** as a scene opens and its objects hear the players already in the match: nobody left.

Whether they still have a body is another question, since your game may have removed it as they left. Look for it:

```csharp
using System.Collections.Generic;
using PurrNet;

public partial class Lobby : SimulatedIdentity
{
    [Export] public PackedScene PlayerScene;
    public Dictionary<PlayerID, int> Scores = new Dictionary<PlayerID, int>();

    [On<Events.PlayerJoined>]
    void Joined(Events.PlayerJoined e)
    {
        if (!e.Rejoined) Scores[e.Player] = 0;         // someone new
        if (Match.TryGetPlayer<Player>(e.Player, out _)) return;   // they still have their body

        var made = PlayerScene.Instantiate<Player>();
        made.GiveOwnership(e.Player);
        AddSibling(made);
    }
}
```

A player is known by the run of the game they joined with. One who closes the game and starts it again comes back as
someone new, unless your game [checks who joins](who-joins.md): the same account is the same player.

## On this machine

The same event can start an effect on this machine: a method marked `[On<T>, Local]` hears it as this machine predicted the tick,
and a method marked `[On<T>, Local, Verified]` once the server confirmed it. A field that changes has handlers of its own. Both are in
[What only this machine shows](views.md), with its "Reacting when a field changes".

| Handler | Runs | For |
|---|---|---|
| In the match | On every machine, in the match | Rules: health, score, spawning |
| method marked `[On<T>, Local]` | On this machine, at once | Effects that should feel instant |
| method marked `[On<T>, Local, Verified]` | On this machine, once the server confirmed it | What must never be wrong: a "you won" screen, an achievement |

A confirmed event can arrive without a predicted one. For example, your machine may predict
that a remote musician pressed no keys, then hear the chord only when the server confirms the tick.
If you want immediate feedback for your own notes and one sound for each remote chord, play
your own notes on prediction and other players' chords on confirmation. Include the player
in the event so each handler can tell which sounds to play.

**A machine that falls behind still hears the confirmed ones,** each once and in order, for as long as it stays in the
match ([timeout](settings.md)). Where a player or a server runs the match, one that skips more than about four seconds of
it hears the latest 64 KB of them at most, and its log says how many were left out. The predicted ones it skipped aren't
heard.

A player who joins hears nothing that was sent before, and neither does one who was dropped and comes back. Show what
lasts, such as the score or who won, from a field.

Plain code, a HUD or a sound player, hears the match's events too, as predicted or once confirmed:

```csharp
public partial class Hud : Control
{
    [Export] public Player Target;

    public override void _EnterTree()
    {
        PurrEvents.Subscribe<RoundOver>(ShowBanner, verified: true);         // the whole match's
        Target.Subscribe<Hit>(Flash);                                        // what is sent to Target
    }

    public override void _ExitTree()
    {
        PurrEvents.Unsubscribe<RoundOver>(ShowBanner, verified: true);
        Target.Unsubscribe<Hit>(Flash);
    }

    void ShowBanner(RoundOver round) { }
    void Flash(Hit hit) { }
}
```

## C# events between simulated scripts

A C# event that one simulated script raises and another subscribes to is part of the match. A raise calls the subscribed
methods right there, while an event sent with `Send` is heard at the end of the tick. The subscriptions are the match's
too: rolled back with it, and there for a player who joins later.

```csharp
using System;

public partial class Enemy : SimulatedIdentity
{
    public int Hp = 10;
    public event Action<Enemy> Died;

    public void TakeDamage(int amount)
    {
        if (Hp <= 0) return;
        Hp -= amount;
        if (Hp <= 0) Died?.Invoke(this);     // Kills has gone up when this line is done
    }
}
```

Another one subscribes as it spawns:

```csharp
public partial class Arena : SimulatedIdentity
{
    [Export] public Enemy Enemy;
    public int Kills;

    [On<Events.Spawned>]
    void Listen() => Enemy.Died += Count;

    [Simulate]
    void Strike() => Enemy.TakeDamage(1);    // a hit a tick

    void Count(Enemy dead) => Kills++;
}
```

Subscribe with `+=` and unsubscribe with `-=` in a `[Simulate]`, `[On<T>]` or `[Command]` method, or in what they call. A
destroyed node's methods are no longer called.
