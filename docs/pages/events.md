---
title: Events
features: [events-local-verified]
---

An event is something that happens in the match: a hit, a round that ends. Simulated code sends it, to one entity or
to the whole match, with the values it carries. Its handlers hear it in the match, on every machine, at the end of the
tick it was sent in.

```csharp unity
public struct Hit : IEvent
{
    public int damage;
    public Vector3 from;
}

public class Player : SimulatedIdentity
{
    public int hp = 3;
    public Vector3 home;

    [On<Events.Spawned>]
    void Placed() => home = transform.position;

    [On<Hit>]                                        // in the match: every machine agrees on the health
    void Hurt(Hit hit)
    {
        hp -= hit.damage;
        if (hp > 0) return;
        hp = 3;
        transform.position = home;
    }
}
```

```gdscript godot file=player.gd
class_name Player
extends SimulatedIdentity

signal hit(damage: int, from: Vector3)

var hp := 3
var home := Vector3.ZERO


#@on(spawned)
func _placed() -> void:
	home = position


#@on(hit)   # in the match: every machine agrees on the health
func _hurt(damage: int, _from: Vector3) -> void:
	hp -= damage
	if hp > 0:
		return
	hp = 3
	position = home
```

```csharp godot-csharp file=Player.cs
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

```ts web file=player.ts
import { Events, MatchEvent, on, Simulated, Vec3, type i32 } from "@purrnet/cheetah";

export class Hit extends MatchEvent {
    damage: i32 = 1;
    from = Vec3.zero;
}

export class Player extends Simulated {
    hp: i32 = 3;
    home = Vec3.zero;

    @on(Events.Spawned) placed() {
        this.home = this.position;
    }

    @on(Hit) hurt(hit: Hit) {                        // in the match: every machine agrees on the health
        this.hp -= hit.damage;
        if (this.hp > 0) return;
        this.hp = 3;
        this.position = this.home;
    }
}
```

```cpp unreal
USTRUCT()
struct FStruck : public FMatchEvent
{
	GENERATED_BODY()
	UPROPERTY() int32 Damage = 0;
	UPROPERTY() FVector From = FVector::ZeroVector;
};

UCLASS()
class AHero : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Hp = 3;
	UPROPERTY() FVector Home = FVector::ZeroVector;

	ON(Spawned) void Placed() { Home = GetActorLocation(); }

	ON(Struck) void Hurt(const FStruck& Struck)          // in the match: every machine agrees on the health
	{
		Hp -= Struck.Damage;
		if (Hp > 0) return;
		Hp = 3;
		SetActorLocation(Home);
	}
};
```

Something sends it to the entity it happens to:

```csharp unity
public class Spikes : SimulatedIdentity
{
    public float reach = 1;

    [Simulate]
    void Prick()
    {
        foreach (var player in FindAll<Player>())
            if (Vector3.Distance(player.transform.position, transform.position) < reach)
                player.Send(new Hit { damage = 1, from = transform.position });     // to that player
    }
}
```

```gdscript godot file=spikes.gd
class_name Spikes
extends SimulatedIdentity

var reach := 1.0


#@simulate
func _prick(_delta: float) -> void:
	for player: Player in Simulated.find_all(Player):
		if player.position.distance_to(position) < reach:
			player.hit.emit(1, position)               # to that player
```

```csharp godot-csharp file=Spikes.cs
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

```ts web
import { simulate, Simulated } from "@purrnet/cheetah";
import { Hit, Player } from "./player.js";

export class Spikes extends Simulated {
    reach = 1;

    @simulate prick() {
        for (const player of Player.findAll()) {
            if (player.position.distance(this.position) < this.reach)
                player.send(Hit, { damage: 1, from: this.position });       // to that player
        }
    }
}
```

```cpp unreal
UCLASS()
class ASpikes : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) float Reach = 100;

	SIMULATE() void Prick()
	{
		for (AHero* Hero : Match::FindAll<AHero>())
			if (FVector::Dist(Hero->GetActorLocation(), GetActorLocation()) < Reach)
				Hero->Send(FStruck{.Damage = 1, .From = GetActorLocation()});     // to that hero
	}
};
```

- **An event** carries what a field holds: numbers, bools, enums, vectors, text, a reference to an entity.
- **Sent to an entity**, it is heard by the handlers of that entity's scripts. One that is destroyed no longer hears what is
  sent to it after that: when an entity tells itself of its end, send the event first and destroy it on the next line.
- **Heard at the end of the tick**, after every per-tick method ran, on every machine alike. What a handler changes is
  the match's, rolled back and checked as any field.

:::unity godot-csharp
A handler takes the event, or nothing where it reads none of it (`[On<Events.Spawned>] void Placed()`).
:::

:::web
Declare an event class before the classes whose `@on(...)` names it. A handler takes the event, or nothing where it
reads none of it (`@on(Events.Spawned) placed()`).
:::

:::godot
A signal declared on a simulated script is one of the match's events. Write `#@on(hit)` on the line above the function
that handles it, which takes the signal's values, each typed. Emit it on the node it's sent to:
`player.hit.emit(1, position)`.

A signal of one name is one event of the match, so two unrelated scripts can't both have a signal of one name with
different parameters: give them different names. Godot warns of a signal that only other scripts emit, as most of these
are, so the addon turns that warning off when it sets your project up (`debug/gdscript/warnings/unused_signal`).
:::

:::unreal
A handler takes the event, or nothing where it reads none of it (`ON(Struck) void Flinch()`). `ON` names the event without
its `F`. In a Blueprint, **On Struck (Simulated)** is its event, listed under Cheetah with one for each `FMatchEvent` of
the project, and **Match Send** sends one. With no C++, make a Structure in the Content Browser: wire its Make node to
**Match Send To**, and hear it with **On S_Struck (Simulated)**, or **(Local)** for this machine's sounds and effects.
:::

## To the whole match

An event sent to the whole match reaches every script that has a handler for it.

:::godot
The whole match's signals live in a script that extends `SimulatedEvents`, added as an autoload (**Project Settings >
Globals > Autoload**, here named `Events`). Simulated code reaches its signals alone: its fields and functions stay
this machine's.

```gdscript godot file=events.gd
extends SimulatedEvents

signal round_over(number: int)
signal match_restarted
```
:::

```csharp unity
public struct RoundOver : IEvent
{
    public int number;
}

public class Arena : SimulatedIdentity
{
    public int rounds;
    public float timeLeft = 60;

    [Simulate]
    void Count()
    {
        timeLeft -= Match.deltaTime;
        if (timeLeft > 0) return;
        timeLeft = 60;
        Match.Send(new RoundOver { number = rounds + 1 });                  // to the whole match
    }

    [On<RoundOver>]
    void Begin(RoundOver round) => rounds = round.number;
}
```

```gdscript godot file=arena.gd
class_name Arena
extends SimulatedIdentity

var rounds := 0
var time_left := 60.0


#@simulate
func _count(delta: float) -> void:
	time_left -= delta
	if time_left > 0.0:
		return
	time_left = 60.0
	Events.round_over.emit(rounds + 1)                # to the whole match


#@on(Events.round_over)
func _begin(number: int) -> void:
	rounds = number
```

```csharp godot-csharp file=Arena.cs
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

```ts web
import { Match, MatchEvent, on, simulate, Simulated, type i32 } from "@purrnet/cheetah";

export class RoundOver extends MatchEvent {
    number: i32 = 0;
}

export class Arena extends Simulated {
    static rounds: i32 = 0;
    timeLeft = 60;

    @simulate count() {
        this.timeLeft -= Match.deltaTime;
        if (this.timeLeft > 0) return;
        this.timeLeft = 60;
        Match.send(RoundOver, { number: Arena.rounds + 1 });              // to the whole match
    }

    @on(RoundOver) static begin(round: RoundOver) {
        Arena.rounds = round.number;
    }
}
```

```cpp unreal
USTRUCT()
struct FRoundOver : public FMatchEvent
{
	GENERATED_BODY()
	UPROPERTY() int32 Number = 0;
};

UCLASS()
class AArena : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Rounds = 0;
	UPROPERTY() float TimeLeft = 60;

	SIMULATE() void Count()
	{
		TimeLeft -= Match::DeltaTime();
		if (TimeLeft > 0) return;
		TimeLeft = 60;
		Match::Send(FRoundOver{.Number = Rounds + 1});                    // to the whole match
	}

	ON(RoundOver) void Begin(const FRoundOver& Round) { Rounds = Round.Number; }
};
```

:::godot
A handler of `Simulated.player_joined`, `Simulated.player_left` or a whole match's signal isn't one node's: it runs
once for every node of the script that has it, and each time it reads and changes that node as the node's own
handlers do: its fields (its own and those it inherits), its place and turn, its body, its parent. It may also read
and change other nodes, spawn nodes and give them owners, and free itself.

It may `await` too, and goes on as that node's: the wait ends if the node is freed.

```gdscript godot file=ball.gd
class_name Ball
extends SimulatedIdentity

signal sent_home

var home := Vector3.ZERO


# For every ball. It may move itself here, but it waits first, so it tells itself
#@on(Events.match_restarted)
func _on_match_restarted() -> void:
	await get_tree().create_timer(1.0).timeout
	sent_home.emit()


# One ball's own handler, a second later
#@on(sent_home)
func _on_sent_home() -> void:
	position = home
	Simulated.snap(self)
```
:::

:::unity godot-csharp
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
:::

:::web
An event sent to the whole match is heard by `static` `@on(...)` methods, once.
:::

:::unreal
Each `Match::Send` is one event. At the end of the tick, `Begin` runs once for every `AArena` there is, and an
`ON(RoundOver, Local)` method once for each one this machine shows.

An event is sent to the whole match or to one Actor, not both, since a handler hears it by its own: `Match::Send` of an
event another line sends to an Actor is refused (PUE0003). Make two of it.
:::

## Built-in events

The match sends its own events: an entity made and destroyed, shown and hidden on this machine, a player joining and
leaving, bodies touching.

:::unity
| Event | When |
|---|---|
| `Events.EarlySpawned` | The entity is made, before its first tick |
| `Events.Spawned` | Then, once every `EarlySpawned` of what was made with it has run |
| `Events.Destroyed` | The entity is destroyed |
| `Events.Shown`, `Events.Hidden` | This machine starts showing it (made, or there as it joined) / stops without its destruction (a rollback took it back). `[On<T>, Local]` only |
| `Events.PlayerJoined`, `Events.PlayerLeft` | A player (`e.player`) joined or left. A join says whether they [were here before](#a-player-who-comes-back): `e.rejoined` |
| `Events.Enabled`, `Events.Disabled` | The object is turned on or off (see [Turning objects off](active.md)) |
| `Events.Touched`, `Events.Parted`, `Events.Hit`; `Events.Touched2D`, `Events.Parted2D`, `Events.Hit2D` | Bodies start touching, stop, meet fast (see [Physics](physics.md), [2D physics](physics2d.md)) |
| `Events.JointBroke` | A joint broke |
| `Events.Disconnected` | This machine left a match or couldn't join it. `[On<T>, Local]` only (see [When a join is refused](refused-join.md)) |

Unity's own `Awake`, `Start`, `OnEnable`, `OnDisable` and `OnDestroy` stay Unity's, on this machine: the match's are
`[On<Events.EarlySpawned>]`, `Spawned`, `Enabled`, `Disabled` and `Destroyed`, on a method of your own name
(`PCS0584` says so, with a quick fix).

`EarlySpawned`, `Spawned` and `Destroyed` are about the whole object, not one script:

- **A script added later with `AddComponent` doesn't hear `Spawned`**, as its object was made before. Set it up on the
  lines after `AddComponent`.
- **A script removed with `Destroy(this)` doesn't hear `Destroyed`**, as its object is still there. Clean up on the line
  before.
:::

:::godot-csharp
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
:::

:::godot
| Signal | When |
|---|---|
| `early_spawned` | The entity is made, before its first tick |
| `spawned` | Then, once every `early_spawned` of what was made with it has run |
| `destroyed` | The entity is destroyed |
| `shown`, `hidden` | This machine starts showing it (made, or there as it joined) / stops without its destruction (a rollback took it back). With `@local` only |
| `Simulated.player_joined`, `Simulated.player_left` | A player (the handler's `int`) joined or left. A join's handler may take a second parameter, `rejoined: bool`: whether they [were here before](#a-player-who-comes-back) |
| `body_entered`, `body_exited` | On an area: a body comes in or goes out (see [Physics](physics.md)) |
| `agent.target_reached`, `agent.navigation_finished` | A node's [agent](navigation.md#an-agent) came to its target, or to the end of its path |

A tick has a mark of its own, `#@simulate`. `early_spawned` is the match's alone: `#@on(early_spawned) @local` is refused
(`PGD0097`), as is `#@on(shown)` or `#@on(hidden)` with no `@local`.
:::

:::web
| Event | When |
|---|---|
| `Events.Started` | The match began, before any player joined. A `static` method |
| `Events.EarlySpawned` | The entity is made, before its first tick |
| `Events.Spawned` | Then, once every `EarlySpawned` of what was made with it has run |
| `Events.Destroyed` | The entity is destroyed |
| `Events.Shown`, `Events.Hidden` | This machine starts showing it (made, or there as it joined) / stops without its destruction (a rollback took it back). `@local` only |
| `Events.PlayerJoined`, `Events.PlayerLeft` | A player (`e.player`) joined or left. A join says whether they [were here before](#a-player-who-comes-back): `e.rejoined`. A `static` method |
| `Physics3D.Touched`, `Physics3D.Parted`, `Physics3D.Hit`; `Physics2D.Touched`, `Physics2D.Parted`, `Physics2D.Hit` | Bodies start touching, stop, meet fast (see [Physics](physics.md)) |
:::

:::unreal
| Mark | When |
|---|---|
| `ON(EarlySpawned)` | The Actor is made, before its first tick |
| `ON(Spawned)` | Then, once every `EarlySpawned` of what was made with it has run |
| `ON(Destroyed)` | The Actor is destroyed |
| `ON(Shown, Local)`, `ON(Hidden, Local)` | This machine starts showing it (made, or there as it joined) / stops without its destruction (a rollback took it back) |
| `ON(PlayerJoined)`, `ON(PlayerLeft)` | A player (`FPlayerID Player`) joined or left. A join's method may take a second parameter, `bool bRejoined`: whether they [were here before](#a-player-who-comes-back) |
| `ON(Touched)`, `ON(Parted)`, `ON(Hit)` | Bodies start touching, stop, meet fast (see [Physics](physics.md)) |
| `ON(MoveCompleted)` | The Actor's [Purr Path Following](navigation.md#an-agent) ended a move: it arrived, was blocked or was stopped |
| `ON(SmartLinkReached)` | The Actor's path goes over a smart link, and it's where that begins: [your code takes it across](navigation.md#jumps-and-ladders) |

Unreal's own `BeginPlay`, `EndPlay` and `Tick` stay Unreal's, on this machine. So are `NotifyHit` and
`OnComponentBeginOverlap`, which come of Unreal's own physics: the match's bodies are heard by `ON(Hit)` and `ON(Touched)`.
:::

**A plain script**, such as a menu's, isn't simulated, so none of these reach it. `Session` tells it who joined and left:
[Show who is in the match](network.md#show-who-is-in-the-match).

### A player who comes back

A player who left, or whose connection was lost, joins again when they come back. {{rejoined}} says so:

- **True**: this player was in this match before. After a [checkpoint](saved.md#who-comes-back-to-a-saved-match) is loaded,
  it's true for every player number the saved match had seen.
- **False**: someone new, also where a full match gave them the number of a player who left long ago. Start over what
  you keep for each player, such as a score.
- **False** as a scene opens and its objects hear the players already in the match: nobody left.

Whether they still have a body is another question, since your game may have removed it as they left. Look for it:

```csharp unity
using System.Collections.Generic;
using PurrNet;

public class Lobby : SimulatedIdentity
{
    public Player player;                                                       // a prefab
    public Dictionary<PlayerID, int> scores = new Dictionary<PlayerID, int>();
    public Dictionary<PlayerID, Player> bodies = new Dictionary<PlayerID, Player>();

    [On<Events.PlayerJoined>]
    void Joined(Events.PlayerJoined e)
    {
        if (!e.rejoined) scores[e.player] = 0;                                  // someone new
        if (bodies.TryGetValue(e.player, out var body) && body != null) return; // they still have their body

        var made = Instantiate(player);
        made.GiveOwnership(e.player);
        bodies[e.player] = made;
    }
}
```

```gdscript godot project=lobby file=lobby.gd
class_name Lobby
extends SimulatedIdentity

@export var player_scene: PackedScene
var scores: Dictionary[int, int] = {}


#@on(Simulated.player_joined)
func _joined(player: int, rejoined: bool) -> void:
	if not rejoined:
		scores[player] = 0                     # someone new
	for body: Runner in Simulated.find_all(Runner):
		if body.owner_id == player:
			return                             # they still have their body

	var made := player_scene.instantiate() as Runner
	made.give_ownership(player)
	add_sibling(made)
```

```gdscript godot support project=lobby file=runner.gd
class_name Runner
extends SimulatedIdentity

var hp := 3
```

```tscn godot support project=lobby file=player.tscn
[gd_scene load_steps=2 format=3]

[ext_resource type="Script" path="res://runner.gd" id="1"]

[node name="Player" type="Node3D"]
script = ExtResource("1")
```

```tscn godot support project=lobby file=main.tscn
[gd_scene load_steps=3 format=3]

[ext_resource type="Script" path="res://lobby.gd" id="1"]
[ext_resource type="PackedScene" path="res://player.tscn" id="2"]

[node name="Main" type="Node3D"]

[node name="Lobby" type="Node3D" parent="."]
script = ExtResource("1")
player_scene = ExtResource("2")
```

```csharp godot-csharp file=Lobby.cs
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

```ts web file=lobby.ts
import { Events, on, Simulated, type i32, type PlayerID } from "@purrnet/cheetah";
import { Player } from "./player.js";

export class Lobby extends Simulated {
    static scores = new Map<PlayerID, i32>();

    @on(Events.PlayerJoined) static joined(e: Events.PlayerJoined) {
        if (!e.rejoined) Lobby.scores.set(e.player, 0);      // someone new
        for (const body of Player.findAll())
            if (body.owner === e.player) return;             // they still have their body

        Player.spawn({ owner: e.player });
    }
}
```

```cpp unreal
UCLASS()
class ALobby : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TSubclassOf<AHero> HeroClass;
	UPROPERTY() TMap<FPlayerID, int32> Scores;

	ON(PlayerJoined) void Join(FPlayerID Player, bool bRejoined)
	{
		if (!bRejoined) Scores.Add(Player, 0);                   // someone new
		for (AHero* Body : Match::FindAll<AHero>())
		{
			if (Body->OwnerId == Player) return;                 // they still have their body
		}

		AHero* Made = Match::Spawn(HeroClass, GetActorLocation());
		Made->GiveOwnership(Player);
	}
};
```

A player is known by the run of the game they joined with. One who closes the game and starts it again comes back as
someone new, unless your game [checks who joins](who-joins.md): the same account is the same player.

## On this machine

The same event can start an effect on this machine: a {{local-handler}} hears it as this machine predicted the tick,
and a {{verified-handler}} once the server confirmed it. A field that changes has handlers of its own. Both are in
[What only this machine shows](views.md), with its "Reacting when a field changes".

| Handler | Runs | For |
|---|---|---|
| In the match | On every machine, in the match | Rules: health, score, spawning |
| {{local-handler}} | On this machine, at once | Effects that should feel instant |
| {{verified-handler}} | On this machine, once the server confirmed it | What must never be wrong: a "you won" screen, an achievement |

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

:::unity godot
**In a web build, a tab in the background hears its events late.** The match goes on, but the browser stops the frames your
scripts run in. When the player comes back, the handlers hear what happened meanwhile, in order and all in one frame. Only the
latest 1024 events are kept, and the browser's console says how many were lost. So keep what must be right after a break, such
as the score or whose turn it is, in a field, and show it from there. Events are for what matters as it happens.
:::

:::web
A handler finds its object's model with `sim.modelOf(this)`, that of an object made in the same tick too: the frame's
models are in their places before its handlers run. An object the match destroyed keeps its model until they have.

**Inspecting a tick can play its effects again.** Verification protects against prediction errors. When
`sim.frame()` displays an earlier tick selected with `sim.showTick(tick)`, the page can hear its local and
verified events again. Entities can trigger `Events.Shown` again too. Holding the same tick for another frame
doesn't repeat its events.

To skip a sound or notification while paused or replaying, read `const travel = sim.travel;` in the page code
that plays it and return early with `if (travel.paused || travel.replaying) return;`. This also mutes manual
steps while paused. For a permanent reward, have the service granting it remember a unique award ID and ignore
duplicates. For example, if each winner can earn one trophy per race, key the award by match,
race and winner. When the same winner finishes again after a history cut, both verified deliveries
use the same key. Keep the trophy in match state too, so a late joiner can display it without hearing
the original event. See [Testing](testing.md#continue-from-an-earlier-tick) for a two-page check.
:::

:::godot
A `static var` watched in the match with `#@on_changed(...)` is the whole match's: its function runs once for every
node of the script, and may do what a handler of a whole match's signal does (To the whole match, above).
:::

:::unreal
A handler of this machine's is a method of an Actor, marked `Local`, and a `UFUNCTION()`:

```cpp unreal
UCLASS()
class AHeroShown : public AHero
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TObjectPtr<USoundBase> Grunt;

	ON(Struck, Local) UFUNCTION() void Flash(const FStruck& Struck)            // as this machine predicted it
	{
		UGameplayStatics::PlaySoundAtLocation(this, Grunt, GetActorLocation());
	}
	ON(RoundOver, Local, Verified) UFUNCTION() void Banner(const FRoundOver& Round);   // once the server confirmed it
	ON(PlayerJoined, Local) UFUNCTION() void Welcome(FPlayerID Player);
};
```

A widget hears one through an Actor: bind it to a delegate of yours that such a method broadcasts.
:::

:::unity godot godot-csharp
Plain code, a HUD or a sound player, hears the match's events too, as predicted or once confirmed:

```csharp unity
public class Hud : MonoBehaviour
{
    public Player target;

    void OnEnable()
    {
        PurrEvents.Subscribe<RoundOver>(ShowBanner, verified: true);         // the whole match's
        target.Subscribe<Hit>(Flash);                                        // what is sent to target
    }

    void OnDisable()
    {
        PurrEvents.Unsubscribe<RoundOver>(ShowBanner, verified: true);
        target.Unsubscribe<Hit>(Flash);
    }

    void ShowBanner(RoundOver round) { }
    void Flash(Hit hit) { }
}
```

```gdscript godot file=hud.gd
extends Control

@export var target: Player


func _ready() -> void:
	Simulated.local(target.hit, _flash)                         # what is sent to target, at once
	Simulated.verified(Events.round_over, _banner)              # the whole match's, once confirmed
	Simulated.local(Simulated.player_joined, _welcome)


func _flash(_damage: int, _from: Vector3) -> void:
	pass


func _banner(_number: int) -> void:
	pass


func _welcome(_player: int) -> void:
	pass
```

```csharp godot-csharp file=Hud.cs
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
:::

:::web
The page hears the match's events through the class's `@on(T) @local` methods, which run on the page. Any other code of the
page, a HUD or a sound player, hears them with `sim.on`, as predicted or once confirmed:

```ts web fragment
sim.on(Hit, (hit, target) => flash(target, hit.damage));                   // each one, with what it was sent to
sim.on(RoundOver, round => showBanner(round.number), { verified: true });  // once confirmed
```

It returns a function that stops it.
:::

:::godot-csharp
## C# events between simulated scripts

A C# event that one simulated script raises and another subscribes to is part of the match. A raise calls the subscribed
methods right there, while an event sent with `Send` is heard at the end of the tick. The subscriptions are the match's
too: rolled back with it, and there for a player who joins later.

```csharp godot-csharp project=csevents file=Enemy.cs allow=PCS0920,PCS0936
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

```csharp godot-csharp project=csevents file=Arena.cs allow=PCS0904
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
:::

:::unity
## C# events between simulated scripts

A C# event or a `UnityEvent` that one simulated script raises and another subscribes to works as you write it in
Unity: subscribe a method or a lambda with `+=` or `AddListener`, take it off with `-=` or `RemoveListener`, raise the
event with `?.Invoke(...)`. When your simulated code subscribes, the subscription is part of the match: it is the same
on every machine, rolled back and replayed with the match, kept in a snapshot and checked every tick, like any field. A
raise calls the methods subscribed right there, inside the match, in the order they were subscribed. A tick is one step
of the match.

Plain C# scripts (a HUD, a sound player) can subscribe to the same event, and they hear each raise as before, on each
machine once the tick has run there, as a View runs (see [What only this machine shows](views.md)).

Listeners you set in the Inspector are called in the match too (see "Listeners set in the Inspector").

### Subscribing and raising

```csharp unity project=csevents file=Enemy.cs allow=PCS0920,PCS0936
using System;

public partial class Enemy : SimulatedIdentity
{
    public int hp = 10;
    public event Action<Enemy> Died;

    public void TakeDamage(int amount)
    {
        hp -= amount;
        if (hp <= 0) Died?.Invoke(this);   // calls Tally, then the Spawner's Respawn, inside the match
    }
}
```

A manager subscribes to it:

```csharp unity project=csevents file=TurnManager.cs allow=PCS0904
public class TurnManager : SimulatedIdentity
{
    public Enemy enemy;
    public Spawner spawner;
    public int kills;

    [On<Events.Spawned>]
    void OnSpawned()
    {
        if (enemy == null) return;
        enemy.Died += Tally;               // this object's method
        enemy.Died += spawner.Respawn;     // another simulated object's method
    }

    [Simulate]
    void Strike()
    {
        if (enemy != null) enemy.TakeDamage(1);   // a hit a tick, as a sword would
    }

    void Tally(Enemy dead) => kills++;
}
```

And the spawner whose method it subscribes:

```csharp unity project=csevents file=Spawner.cs
public class Spawner : SimulatedIdentity
{
    public int respawns;

    public void Respawn(Enemy dead) => respawns++;
}
```

What you can subscribe:

- a method of a simulated script, the script's own (`Tally`) or another's through a reference (`spawner.Respawn`);
- a static method of a simulated script (`Enemy.AnyDied += Record;`);
- a lambda written there (`enemy.Died += e => kills++;`), see "Lambdas" below.

Where you can subscribe: in a `[Simulate]` method, an `[On<T>]` method (`OnSpawned`, ...) or a `[Command]`, and in
what they call. You can subscribe to the script's own event (`Died += OnDied;`), to another object's through a field
that references it (`enemy.Died += Tally;`), and to a `static event`.

A raise is `Died?.Invoke(x)`, `Died.Invoke(x)` or `Died(x)`. `Died != null` and `Died == null` ask whether anything
is subscribed, and `Died = null;` (in the event's own script) takes every subscription off.

### UnityEvents

A `UnityEvent` or `UnityEvent<T>` field of a simulated script works the same way, with Unity's names:

```csharp unity project=unityevents file=Health.cs allow=PCS0920,PCS0921,PCS0936
using UnityEngine.Events;

public partial class Health : SimulatedIdentity
{
    public int hp = 3;
    public UnityEvent onDeath;
    public UnityEvent<int> onHit;

    [Simulate]
    void OnTick()
    {
        hp -= 1;
        onHit?.Invoke(hp);
        if (hp == 0) onDeath.Invoke();      // calls OnDied and GameOver, inside the match
    }
}
```

An enemy adds a listener to its own `Health`:

```csharp unity project=unityevents file=EnemyChaser.cs
public class EnemyChaser : SimulatedIdentity
{
    [On<Events.Spawned>] void OnSpawned() { GetComponent<Health>().onDeath.AddListener(OnDied); }
    void OnDied() { transform.localPosition += Vector3.up; }
}
```

And a manager to the player's, which takes `onDeath`'s listeners off when the game is over:

```csharp unity project=unityevents file=GameManager.cs
public class GameManager : SimulatedIdentity
{
    public Health playerHealth;

    [On<Events.Spawned>]
    void OnSpawned()
    {
        if (playerHealth == null) return;
        playerHealth.onDeath.AddListener(GameOver);
    }

    void GameOver() { playerHealth.onDeath.RemoveAllListeners(); }
}
```

- `AddListener` is `+=`: at the end, and twice is twice.
- `RemoveListener` takes off **every** place the method has for that object, as Unity's does (C#'s `-=` takes off the
  last one).
- `RemoveAllListeners()` takes off what your simulated code added and leaves the listeners set in the Inspector, as
  Unity's does, and those plain scripts added. `onDeath = new UnityEvent();` drops the Inspector's too.
- A line that would take nothing off is an error that says where to take listeners off instead: `RemoveAllListeners()`
  or `RemoveListener(M)` of an event your simulated code adds no listener to (or never adds `M` to), and `-=` or
  `RemoveListener` of a lambda (a lambda is a delegate of its own, so in C# too it takes nothing off). Take plain
  scripts' listeners off where they were added, such as an unmarked `void OnDisable()`.
- `onDeath != null` is always true: Unity makes a `UnityEvent` for each field it saves.
- Plain scripts that add listeners (a health bar) hear each `Invoke` as before, once the tick has run, as a View runs.

A `UnityEvent` of one of Unity's own objects, such as a Button's `onClick`, is Unity's: a click happens on one machine.
Add its listeners in plain C# (a message with no `[On<T>]`, such as `void OnEnable()`, or a script that isn't simulated);
a `[Command]` the listener calls is sent to the match from there (PCS0108).

### Listeners set in the Inspector

Wire `Health.onDeath` to `GameManager.GameOver` in the Inspector, as you would in any Unity project, and save the scene
or the prefab. That's all: the match calls `GameOver` when the simulation raises `onDeath`, once, on every machine
alike, in Unity's order (the Inspector's listeners first, then what code added).

**What happens.** The build reads the listeners of your simulated scripts' UnityEvents from the scenes and the prefabs,
and lists each pair (`Health.onDeath -> GameManager.GameOver void`) in a file beside the publisher's script,
`PurrListeners.g.cs`: comments alone, which Unity compiles into that script's assembly and no other. That compile is
what makes the call part of the simulation. **Commit the file with your scenes**: a build server's batch build, or a
fresh clone, builds right in one go from it, and a batch build stops with an error (saying which pair) where the file
doesn't match the scenes and the prefabs. Open the project in the editor and it writes the file again.

**What the match calls**: a method of a simulated script of the same assembly, on an object that is in the match, that
returns nothing and takes what the Inspector hands:

- nothing;
- the event's values (Unity's "Dynamic" list);
- an `int`, `float`, `string` or `bool` you typed in the Inspector, kept per object;
- an object you set in the Inspector (a simulated object is handed as itself, as any reference is).

Each object keeps its own listeners: two instances of a prefab, or one whose instance changes the listener, each call
their own. The Off / Editor and Runtime / Runtime Only switch is Unity's: Off is not called, the other two are.

A method you write to wire (`public void Score(int points) { score += points; }`) compiles before you wire it, so the
Inspector can list it: until then a hint (PCS0937) says nothing calls it yet. Called another way, from a Button's
OnClick or from plain C#, its changes would be that machine's alone, so the build stops and names the button, its scene
and the method: make such a method a `[Command]` instead.

**What stays Unity's**: a listener on one of Unity's own objects (a GameObject's `SetActive`, an AudioSource's `Play`),
or on a plain script's method, is called by Unity on each machine once the tick has run, as before. The runner
switches Unity's own call of a listener the match calls off, so it never runs twice.

**What the build says and doesn't compile** (a warning at the object, and the game still builds):

- **A `[Command]` method**: every machine would send it as the raise plays, and the match would run it once for each.
  Take `[Command]` off: the match then calls it, once, as the event is raised.
- **A `[Simulate]`, `[On<T>]` or `[View]` method**: the simulation runs those itself. Wire a plain method of the script's,
  and call it from there.
- **A missing object or method** (the Inspector shows it as missing): Unity calls nothing, and the match neither.
- **An object the prefab's instance removed**: restore it, or take the listener off. (An inactive one is called, as in
  Unity.)
- **A method of a simulated script of another assembly**: the simulation's code of one assembly can't call another's.
  Move the script into the publisher's assembly, or raise an event of the other assembly's own and listen there.
- **A UnityEvent the simulation never raises** (only plain C# does): its listeners stay Unity's.

The script whose UnityEvent the Inspector wires needs to be `partial` where it has no View of its own (PCS0540): the
part made for you is what switches Unity's own call off.

Not yet: an Inspector's listener on a method of a base class of the script's, which the Inspector may name by that
base class; a `static` `UnityEvent` field.

### Lambdas

```csharp unity fragment
[On<Events.Spawned>]
void OnSpawned()
{
    player.Died += c => SetPhase(Phase.Defeat);    // reaches its script's members: fine
    int reward = 5 + bonus;
    player.Died += _ => bonus += reward;           // takes a local that nothing changes later: fine
}
```

A lambda can use its script's fields and methods, its own parameters, and the locals and parameters of the method it
is written in. Those locals are kept **as they are when the lambda is subscribed**, which is what C# does as long as
nothing changes them later. So a lambda that takes a local that is changed after it, in a loop around it (a `for`
loop's counter), or by another lambda or a local function is refused (PCS0580). Write one of:

```csharp unity fragment
var levelNow = level;                  // the value it has now
player.Died += _ => Reward(levelNow);

player.Died += _ => Reward(level);     // ...or keep `level` in a field, read when the lambda runs
```

A local the lambda keeps must be something a script's field can hold: a number, a bool, an enum, a vector or other
struct, a string, or a simulated object (PCS0580 otherwise). A `foreach` loop's variable is a new one each time round,
so a lambda can take it.

`-=` of a lambda takes nothing off, as in C#: each lambda you write is a delegate of its own. To take one off later,
subscribe a method instead.

### Code kept in a field: `Action`, `Func`

```csharp unity fragment
using System;

public partial class Door : SimulatedIdentity
{
    public Action onDone;
    public Func<int, int> scale;
    public Func<int> Bonus { get; set; }
    public int ticks, done;

    [On<Events.Spawned>]
    void OnSpawned()
    {
        onDone = Finish;                  // a method of this script
        int factor = 3;
        scale = x => x * factor;          // a lambda, with the local it takes
        Bonus = () => ticks;
    }

    [Simulate]
    void OnTick()
    {
        if (onDone != null) { onDone(); onDone = null; }
        done += scale(1) + Bonus();
        Later(Count);                     // a parameter
        Action step = Pick();             // a local, from a method's result
        step();
    }

    void Later(Action then) { then(); }
    Action Pick() => ticks % 2 == 0 ? (Action)Finish : Count;
    void Finish() { done += 10; }
    void Count() { ticks++; }
}
```

An `Action` or a `Func` your simulated code keeps (a field, an auto-property, a parameter, a local, what a method
returns, a field of a class of your game's data such as an upgrade's `Action<Hero> apply`) works as you write it. The
match keeps *which* method or lambda it holds and the object it was set for, so it is the same on every machine, rolled
back and replayed, and kept in a snapshot. Calling it calls that method for that object, right there; calling it while
it holds nothing does nothing (a `Func` gives `0`, `false` or the type's default), where C# would throw. A method of
another simulated object (`wave = helper.Wave;`) is called for that object, and **not called once that object is
destroyed**. A lambda keeps the locals it takes as a subscribed lambda does (see "Lambdas").

A field or an auto-property that you add to with `+=` is a list, as an event is: `+=`, `-=`, a raise with
`?.Invoke(...)`, and `onRing = Count;` makes the list `Count` alone, `= null` empties it.

What it can hold: a method of a simulated script (called for its object), a lambda written in one, or a static method
of your game. Refused, each with what to write (PCS0583):

- **Code from somewhere the game can't see when it is built**: a static field that holds code (keep it in a field of a
  simulated script), a method of .NET's or Unity's (`scale = Math.Abs;`: keep a lambda that calls it, `value =>
  Math.Abs(value)`), a method of a plain class's object (keep a method of a simulated script that changes it), code kept
  in a list or an array (keep which one, an enum or a number, and pick the method with a `switch`), a local function.
- **Two delegates compared** (`onDone == other`): compare what they are for, or test each against `null`.
- **A `Func`'s result where it may be null** (`scale?.Invoke(2) ?? 0`): test it first, `scale != null ? scale(2) : 0`.
- **A list you `+=` to, handed on as one value** (`Later(onRing)`): hand on a lambda that raises it,
  `() => onRing?.Invoke()`.
- **A call that can't end** (a method that calls the field that holds it again on every path, PCS0582), **a method that
  starts a coroutine** (PCS0581), and **a call in a `[View]` method** (PCS0581), as for events.

Unity doesn't save delegates, so these fields are never set in the Inspector: every object starts with them empty.

### Order, twice, and taking off

As in C#:

- the methods are called in the order they were subscribed;
- a method subscribed twice is called twice; `-=` takes off its last subscription for that object, and does nothing
  where it has none;
- a raise calls the methods subscribed when it began: a method taken off by one the raise called is still called in that
  raise, and one put on is called from the next raise;
- the lines after the raise see what the methods it called changed.

### Objects that are destroyed, off or disabled

- **A destroyed subscriber is not called, and its subscription goes.** This differs from C#, where a destroyed
  object's method would still be called (Unity's object is gone, the C# object isn't). Its subscription is taken off at
  the next `+=` to that event, so the list doesn't grow with objects that are gone.
- **A destroyed publisher's subscriptions go with it.**
- **An object that is off, and a script whose `enabled` is false, still hear their events**, as in C#: being off stops
  Unity's messages and `[Simulate]` methods, not a delegate. To stop hearing while off, do what you would in Unity's
  `OnEnable` and `OnDisable`: subscribe as the object hears `Enabled` and take it off at `Disabled`. Both come as the
  object is turned on and off (see [Turning objects off](active.md)).

```csharp unity fragment
[On<Events.Enabled>] void OnEnabled()   { bell.Rang += Count; }
[On<Events.Disabled>] void OnDisabled() { bell.Rang -= Count; }
```

### What a method subscribed can do

A raise calls the method from the code that raises it, for the object it was subscribed for. It can change its own
script's fields, move its own `transform`, use its object's other components (`GetComponent<...>()`) and its own
`PurrRigidbody` or `PurrRigidbody2D`, read what it is handed, use statics, call other methods and raise other events.
Refused, each with what to write instead (PCS0581, said at the `+=`):

- **A coroutine, or a method that starts one.** Have the method send its object an event
  (`Send(new DiedHeard())`) and start the coroutine in that object's `[On<DiedHeard>]` method for it.
- **A method that loops over `FindAll`/`FindObjectsOfType`, reads a player's devices or the screen, or asks the
  physics.** Do it in a `[Simulate]` method and keep what you need in a field.
- **A method that changes the object it is handed** (`dead.hp = 0;`): call a method of that object's instead
  (`dead.Hit(...)`), which changes the object itself.
- **A method that uses the engine's objects.** Subscribe it in an unmarked method such as `Start`, which runs on each
  machine.
- **A method with another count of values than the event hands.**

### Raises that can't end

A method that raises the event it was subscribed to again works as in C#, as long as something ends it (a test, a
raise of another object's). One that can't end is refused (PCS0582): a method of the publisher's own script that only
the publisher subscribes, or a method subscribed to a `static event`, that raises the same event again on every path.
Raise it again only under a test that ends (`if (chain < 3)`), or send an event that the script's `[On<T>]` method hears
once the raise is done.

### What it costs

A raise is a call of each method subscribed, made right there. A method subscribed that changes its object's fields
changes another object in the middle of the raiser's code, so the method that raises the event runs on one thread: each
raise has to see what the one before changed. The Schedule window and a hint (PCS0936) say so, by the event's name and
the methods'. That is right where few objects raise it in a tick; where many do, have the method subscribed send its
object an event and change the fields in that object's `[On<T>]` method, which runs at the end of the tick and keeps the
threads.

### Also refused

- **A `+=` that hands no method or lambda** (a local that holds an `Action`): subscribe a method or write the lambda
  there (PCS0580).
- **An event set to a delegate** (`Died = OnDied;`): subscribe with `+=`, or clear with `= null` (PCS0580).
- **A subscription through a loop's row**, or through `Previous()`: subscribe through a field that references the object
  (PCS0580).
- **An event whose methods return a value** (`event Func<int>`): have the methods set what they give where the raiser
  reads it, or make it a method the publisher calls (PCS0581).
- **A `+=` or a raise in a `[View]` method or an `[On<T>, Local]` handler**: a view shows the match and changes nothing
  of it. Subscribe and raise in a `[Simulate]` method, an `[On<T>]` method or a `[Command]` (PCS0580, PCS0581).
- **A raise in plain C#** (a method nothing in the match calls, or one of Unity's messages such as `OnMouseDown`): it
  calls plain C#'s listeners alone, on this machine, and none of the methods your simulated code subscribed. Make the
  method that raises it a `[Command]` (your IDE offers it), or call it from a `[Simulate]` or `[On<T>]` method (PCS0506).
  **Make Simulated** does this for you: it makes the method that raises the event the command, and leaves the methods
  subscribed as you wrote them.
- **A script that raises an event and isn't `partial`**: plain C# may listen, so the raise also runs for it on each
  machine, from a part of the class made for you, which needs `partial` (PCS0540).

## Messages by a name: `SendMessage`, `BroadcastMessage`, `SendMessageUpwards`

`SendMessage("Heal", amount)` calls the method named `Heal` of each script of the object that has one, as in Unity.
In your simulated code, write the name in the line: the scripts with such a method are then known when your game is
compiled, and the message calls each of them that the object has, right there, inside the match.

```csharp unity fragment
SendMessage("Heal", 5);                                              // this object's scripts with a Heal
other.SendMessage("OnHit");                                          // another object's
SendMessage("Heal", amount, SendMessageOptions.DontRequireReceiver); // fine where no script has one
```

The first does what these lines would do, for a game whose scripts `Health` and `Shield` have a `Heal`:

```csharp unity fragment
if (TryGetComponent(out Health health)) health.Heal(5);
if (TryGetComponent(out Shield shield)) shield.Heal(5);
```

- **Which methods hear it**: the method of that name of each simulated script of your game, private or public, that
  takes the value's type, or nothing (a method that takes nothing hears a message with a value, as in Unity). A method
  that overrides another hears it as the one it overrides, with the body of the object's own class.
- **The order**: the scripts in the order of their files in your project (by their path), where Unity calls them in
  the order of the object's components. It matters only where two scripts of one object that hear the message change
  the same thing; there, call them yourself in the order you want.
- **The value** is worked out once, before any script hears it, and also where none does, as in Unity.
- **An object that is off, and a disabled script, still hear it.** Unity sends no message to an object that is off. The
  match turns objects on and off at the end of the tick, so a message sent right after `SetActive(true)`, which Unity
  delivers, would otherwise be lost. To leave an object that is off out, test it: `if (other.gameObject.activeInHierarchy)`.
- **With no script that hears it**: with `SendMessageOptions.DontRequireReceiver`, nothing is called, as in Unity.
  Without it, the line is refused, as Unity would log an error each time it is sent.
- **What it costs**: what the calls written by hand cost. A message to the object's own scripts, like a
  `TryGetComponent` written in the middle of a method, keeps the method on one thread; a hint (PCS0901) says so, and
  how to keep the threads.

Refused, each with what to write instead (PCS0504):

- **A name worked out while the game runs** (`SendMessage(methodName)`): write the name, or the call itself.
- **A method of that name in a plain `MonoBehaviour`**: the match can't call plain C#. Give it another name, or send
  the message from plain C#.
- **Two methods of that name in one script**, a `static` one, a coroutine (start it with `StartCoroutine`), or one that
  takes more than one value, or a `ref` or `out`: call the one you mean.
- **A value of another type than the method takes** (`SendMessage("SetSpeed", 5)` to `SetSpeed(float speed)`): write it
  as that type, `5f`.
- **One of Unity's own messages** (`SendMessage("Update")`): put what it does in a method with a name of its own.
- **`other?.SendMessage(...)`**: write the test, `if (other != null) other.SendMessage(...);`.

### To what is under the object, or above it

`BroadcastMessage("Heal", 5)` sends it to the object and every object under it, and `SendMessageUpwards("Heal", 5)`
to the object and each one above it, its parent, its parent's parent and so on. The same rules hold, and each script
that hears it is called on each of those objects that has it, as these lines would do:

```csharp unity fragment
foreach (var health in GetComponentsInChildren<Health>()) health.Heal(5);   // BroadcastMessage
foreach (var shield in GetComponentsInChildren<Shield>()) shield.Heal(5);
foreach (var health in GetComponentsInParent<Health>()) health.Heal(5);     // SendMessageUpwards
```

- **The order**: script by script, in the order of their files, and each script's objects in Unity's order (down: the
  object, then each child and what is under it, in the Hierarchy's order; up: the object, then each one above). Unity
  goes object by object instead, calling each object's scripts before the next object's. With `Health` and `Shield`
  on one tree, Unity calls the root's Health, then a child's Health and Shield, and so on; the match calls every
  Health, then every Shield. It matters only where two scripts that hear it change the same thing; there, write the
  loops yourself in the order you want.
- **An object that is off** is left out, as `GetComponentsInChildren` and `GetComponentsInParent` leave it out (and,
  going down, what is under it), and as Unity leaves it out. (`SendMessage` to the object alone still reaches it,
  above.)
- **Refused** as `SendMessage` is, with the loop to write in place of the `TryGetComponent`.
:::
