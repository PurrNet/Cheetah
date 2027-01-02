<!-- Written by the framework's docs tool from its shared page events.md: edit that page and write it again, not this file. -->

# Events

An event is something that happens in the match: a hit, a round that ends. Simulated code sends it, to one entity or
to the whole match, with the values it carries. Its handlers hear it in the match, on every machine, at the end of the
tick it was sent in.

```ts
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

Something sends it to the entity it happens to:

```ts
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

- **An event** carries what a field holds: numbers, bools, enums, vectors, text, a reference to an entity.
- **Sent to an entity**, it is heard by the handlers of that entity's scripts. One that is destroyed no longer hears what is
  sent to it after that: when an entity tells itself of its end, send the event first and destroy it on the next line.
- **Heard at the end of the tick**, after every per-tick method ran, on every machine alike. What a handler changes is
  the match's, rolled back and checked as any field.

Declare an event class before the classes whose `@on(...)` names it. A handler takes the event, or nothing where it
reads none of it (`@on(Events.Spawned) placed()`).

## To the whole match

An event sent to the whole match reaches every script that has a handler for it.

```ts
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

An event sent to the whole match is heard by `static` `@on(...)` methods, once.

## Built-in events

The match sends its own events: an entity made and destroyed, shown and hidden on this machine, a player joining and
leaving, bodies touching.

| Event | When |
|---|---|
| `Events.Started` | The match began, before any player joined. A `static` method |
| `Events.EarlySpawned` | The entity is made, before its first tick |
| `Events.Spawned` | Then, once every `EarlySpawned` of what was made with it has run |
| `Events.Destroyed` | The entity is destroyed |
| `Events.Shown`, `Events.Hidden` | This machine starts showing it (made, or there as it joined) / stops without its destruction (a rollback took it back). `@local` only |
| `Events.PlayerJoined`, `Events.PlayerLeft` | A player (`e.player`) joined or left. A join says whether they [were here before](#a-player-who-comes-back): `e.rejoined`. A `static` method |
| `Physics3D.Touched`, `Physics3D.Parted`, `Physics3D.Hit`; `Physics2D.Touched`, `Physics2D.Parted`, `Physics2D.Hit` | Bodies start touching, stop, meet fast (see [Physics](physics.md)) |

**A plain script**, such as a menu's, isn't simulated, so none of these reach it. `Session` tells it who joined and left:
[Show who is in the match](network.md#show-who-is-in-the-match).

### A player who comes back

A player who left, or whose connection was lost, joins again when they come back. `e.rejoined` says so:

- **True**: this player was in this match before. After a [checkpoint](saved.md#who-comes-back-to-a-saved-match) is loaded,
  it's true for every player number the saved match had seen.
- **False**: someone new, also where a full match gave them the number of a player who left long ago. Start over what
  you keep for each player, such as a score.
- **False** as a scene opens and its objects hear the players already in the match: nobody left.

Whether they still have a body is another question, since your game may have removed it as they left. Look for it:

```ts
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

A player is known by the run of the game they joined with. One who closes the game and starts it again comes back as
someone new, unless your game [checks who joins](who-joins.md): the same account is the same player.

## On this machine

The same event can start an effect on this machine: a method marked `@on(T) @local` hears it as this machine predicted the tick,
and a method marked `@on(T) @local @verified` once the server confirmed it. A field that changes has handlers of its own. Both are in
[What only this machine shows](views.md), with its "Reacting when a field changes".

| Handler | Runs | For |
|---|---|---|
| In the match | On every machine, in the match | Rules: health, score, spawning |
| method marked `@on(T) @local` | On this machine, at once | Effects that should feel instant |
| method marked `@on(T) @local @verified` | On this machine, once the server confirmed it | What must never be wrong: a "you won" screen, an achievement |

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

The page hears the match's events through the class's `@on(T) @local` methods, which run on the page. Any other code of the
page, a HUD or a sound player, hears them with `sim.on`, as predicted or once confirmed:

```ts
sim.on(Hit, (hit, target) => flash(target, hit.damage));                   // each one, with what it was sent to
sim.on(RoundOver, round => showBanner(round.number), { verified: true });  // once confirmed
```

It returns a function that stops it.
