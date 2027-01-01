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

```ts
import { Events, on, Simulated, Vec3, type i32 } from "@purrnet/cheetah";
import { Player } from "./player.js";

export class Arena extends Simulated {
    static joined: i32 = 0;

    @on(Events.PlayerJoined) static join(e: Events.PlayerJoined) {
        for (const body of Player.findAll())
            if (body.owner === e.player) return;         // they still have theirs

        Player.spawn({                                   // its fields, its place and its owner
            number: Arena.joined,
            position: new Vec3(Arena.joined * 4, 1, 0),
            owner: e.player,
        });
        Arena.joined += 1;
    }
}
```

`spawn` takes the class's fields, `position`, `rotation`, `owner` and `parent`. Where the class has a
[constructor](scripts.md#constructors), it runs first with nothing given to it, and then the fields you name are set. One
that needs a value is made with `new Player(3)`. For the rest of its run, the code that
spawned an entity can use it as any other: its fields, its methods, its place and its body
(`puck.body.velocity = new Vec3(3, 0, 0)`). All of that is part of the spawn. Its own `@on(Events.EarlySpawned)` runs at the
end of the tick, after those lines.

### A class with a body

Name the class in a `defineEntity`, and `new` and `spawn` create that entity, with its body and its colliders:

```ts
import { defineEntity, Match, Physics3D, simulate, Simulated, Vec3, type f32 } from "@purrnet/cheetah";

export class Bullet extends Simulated {
    constructor(at: Vec3 = Vec3.zero, public speed: f32 = 20) {
        super();
        this.position = at;
    }

    @simulate fly(body: Physics3D.Body) { body.velocity = new Vec3(this.speed, 0, 0); }
}

export const BulletEntity = defineEntity({
    bullet: Bullet,
    body: new Physics3D.Body({ gravityScale: 0 }),
    ball: new Physics3D.SphereCollider({ radius: 0.2 }),
});

export class Gun extends Simulated {
    @simulate shoot() {
        if (Match.tick % 30 === 0) new Bullet(this.position, 30);
    }
}
```

`Bullet.spawn({ position: at, speed: 30 })` and `BulletEntity.spawn({ position: at, bullet: { speed: 30 } })` create the same
entity. What the constructor sets, its position too, replaces what the `defineEntity` gives, and a field you name in `spawn`
is set last.

- **If two or more entities have the class**, spawn the one you mean, like `BulletEntity.spawn({ ... })`: `new Bullet()` is an
  error there (PTS0002).
- **A class that extends `Bullet`** has no body until a `defineEntity` names it too.
- **If the entity has other classes**, their constructors run first, with their default values. A value with no default is an
  error (PTS0002).

## Removing it when they leave

In the player's own script, every player object hears that a player left; the one they owned destroys itself:

```ts
import { Events, on, Simulated, type i32 } from "@purrnet/cheetah";

export class Player extends Simulated {
    number: i32 = 0;

    @on(Events.PlayerLeft) static leave(e: Events.PlayerLeft) {
        for (const player of Player.findAll()) {
            if (player.owner === e.player) player.destroy();
        }
    }
}
```

`this.destroy()` destroys it at the end of the tick, on every machine. Another object is destroyed the same way through a
reference to it, as an entity you hold is. This machine's code (a HUD, a `@view` method) doesn't destroy what the
match has: it sends a [command](commands.md) that does. For an explosion or a sound as it goes, hear its destroyed
event in a method marked `@on(T) @local` ([Events](events.md)).

What this machine's code destroys all the same is made again in the next frame, as the match still has it: the last one
is gone with what your code had put on it.

So is a model the page destroyed (`destroy()` or `dispose()`): your function makes another. A mesh given to
`sim.instances` can't be, since the page made it.

`other.destroy()` destroys another object.

## Owners

Every simulated object can have an owner, one of the match's players. Input read in an object's tick is its owner's
(see [Input](input.md)); an object with no owner reads the host's. Its owner is also who may send its owner-only
commands ([Commands](commands.md)).

A player is the same player on every machine: the one a join or a leave names, an object's owner, a command's sender.
The match's code keeps one in a field and compares two; it doesn't count with one or make one, since what the network
calls a player is this machine's. This machine's code may read a player's number, to show "Player 2" or pick a color.
Whether this machine's player owns an object, `isOwner`, is this machine's answer: read it in a `@view` method and
plain code, and compare the owner with a player in the match's code.

```ts
import { Events, noPlayer, on, Simulated, type PlayerID } from "@purrnet/cheetah";

export class Round extends Simulated {
    static seeker: PlayerID = noPlayer;                  // the player who seeks
    static hasSeeker = false;

    @on(Events.PlayerJoined) static join(e: Events.PlayerJoined) {
        if (Round.hasSeeker) return;
        Round.seeker = e.player;
        Round.hasSeeker = true;
    }
}
```

- `owner` is the `PlayerID` who owns it, `noPlayer` for nobody. `giveOwnership(player)` and `removeOwnership()`
  change it during the match, in the match's code.
- `isOwner` tells you whether this machine's player owns the object. You can read it on the page,
  including in an instance `@local` event handler with or without `@verified`. In the simulation,
  compare `this.owner` with the command sender to check who may act.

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

To give each child its own owner instead, set `purr({ propagateOwnership: false })` in `vite.config.ts`
([A game's settings](settings.md)).

### A player's own object

To get the object that stands for a player, look through its class for the one whose `owner` is that player:

```ts
import { Simulated, type i32 } from "@purrnet/cheetah";

export class Player extends Simulated {
    coins: i32 = 100;
}
```

The shop then takes the buyer's coins:

```ts
import { command, Simulated, type i32, type Sender } from "@purrnet/cheetah";
import { Player } from "./player.js";

export class Shop extends Simulated {
    sold: i32 = 0;

    @command buy(price: i32, sender?: Sender) {
        for (const buyer of Player.findAll()) {
            if (buyer.owner !== sender) continue;
            if (buyer.coins >= price) {
                buyer.coins -= price;
                this.sold += 1;
            }
            return;
        }
    }
}
```

A player takes or hands back an object by sending a command: see [Commands](commands.md).

## Finding objects, and other objects' fields

`T.findAll()` gives every object of a class. A field of a simulated class's type names another object: read its
fields and call its methods through it, and test it first, as it may name nothing.

```ts
import { simulate, Simulated, type i32 } from "@purrnet/cheetah";

export class Target extends Simulated {
    hp: i32 = 10;

    hurt(amount: i32) { this.hp -= amount; }
}

export class Turret extends Simulated {
    reach = 8;

    @simulate shoot() {
        let target: Target | null = null;
        let best = this.reach;
        for (const t of Target.findAll()) {
            const away = t.position.distance(this.position);
            if (away >= best) continue;
            best = away;
            target = t;
        }
        if (target !== null) target.hurt(1);             // another object's method
    }
}
```

This machine's code finds them too, to show them:

`sim.entities(Target)` on the page: the same object each frame while it lives.

A field of a simulated class's type (`target: Target | null = null`) names another object. Once that is gone,
`this.target === null` is true in simulated code, and the page reads `null`.

A reference to an object that is gone, or that was never set, names nothing. A read through it gives zeros, a change
through it does nothing and the match goes on. While you develop, the line logs an error once that names the reference.
Test it first, and it says nothing:

```ts
if (!this.target?.alive) return;
this.target.hurt(1);
```

## Changing the parent

An object can be put under another, and taken out again. The parent changes at the end of the tick. Where the code has
just made one of the two, that code finds the one under the other at once.

```ts
import { Events, on, Simulated, Vec3, type i32 } from "@purrnet/cheetah";

export class Seat extends Simulated {
    riders: i32 = 0;
}

export class Rider extends Simulated {
    seat: Seat | null = null;

    @on(Events.Spawned) mount() {
        if (this.seat === null) return;
        this.setParent(this.seat, false);                // false: keep its place under the new parent
        this.localPosition = Vec3.up;
    }
}
```

Without `false`, it keeps its place in the world instead; set its place under the parent only with `false`, as the
other is worked out when the tick ends. Taking it out again is the same call with no parent (`null`).

`this.parent` reads it, and `spawn({ parent, localPosition })` makes an object under another. A physics body can't be
a parent or a child (PTS0012), and writing `localPosition` after `setParent(p)` in the same block is refused (PTS0011):
write `setParent(p, false)`.

## Teleporting

An object glides between ticks on screen. After moving one far away, call `this.snap()`, and it appears there instead of
sliding across the level:

```ts
import { simulate, Simulated, Vec3 } from "@purrnet/cheetah";

export class Crate extends Simulated {
    home = Vec3.zero;

    @simulate fall() {
        if (this.position.y > -10) return;
        this.position = this.home;
        this.snap();
    }
}
```

Call it in the same tick as the move: a respawn, a portal, wrapping round the screen's edge. Another object is snapped
through a reference to it.

`other.snap()`.
