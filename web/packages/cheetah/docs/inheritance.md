<!-- Written by the framework's docs tool from its shared page inheritance.md: edit that page and write it again, not this file. -->

# Simulated classes under other classes

A class that extends `Simulated` can derive from another simulated class, abstract ones included. Override its methods, call the
base's body, find every object of the base and test which class one is, as you would anywhere else.

Here the base, `Pickup`, is abstract. It has a method each class under it gives a body, and a tick method a class may
override. A coin gives its own points; a jump boost gives one point, and overrides the tick: it calls the base's body
first, then bobs.

```ts
import { Match, Quat, simulate, Simulated, Vec3, type i32 } from "@purrnet/cheetah";

export abstract class Pickup extends Simulated {
    abstract points(): i32;

    @simulate spin() {
        this.rotation = this.rotation.mul(Quat.axisAngle(Vec3.up, Match.deltaTime));
    }
}
```

The coin, in a file of its own:

```ts
import { type i32 } from "@purrnet/cheetah";
import { Pickup } from "./pickup.js";

export class Coin extends Pickup {
    bonusPoints: i32 = 5;

    points(): i32 { return this.bonusPoints; }
}
```

The jump boost, in a file of its own:

```ts
import { Match, Vec3, type i32 } from "@purrnet/cheetah";
import { Pickup } from "./pickup.js";

export class JumpBoost extends Pickup {
    duration = 5;

    points(): i32 { return 1; }

    override spin() {                                  // no mark: a @simulate, as Pickup's
        super.spin();                                  // Pickup's turn, then a bob of its own
        this.position = this.position.add(Vec3.up.scale(Math.sin(Match.time * 3) * 0.01));
    }
}
```

A collector finds every pickup near it, whichever class it is:

```ts
import { simulate, Simulated, type i32 } from "@purrnet/cheetah";
import { JumpBoost } from "./jump_boost.js";
import { Pickup } from "./pickup.js";

export class Collector extends Simulated {
    score: i32 = 0;
    boosted = 0;

    @simulate collect() {
        for (const pickup of Pickup.findAll()) {       // every Coin and every JumpBoost
            if (pickup.position.distance(this.position) > 1) continue;
            this.score += pickup.points();             // the Coin's or the JumpBoost's
            if (pickup instanceof JumpBoost) this.boosted = pickup.duration;
            pickup.destroy();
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

An override of a `@simulate` or `@on(...)` method takes no mark: it is the kind of method it replaces, in the same
order. `Pickup.spawn({...})` of an abstract class is refused; spawn a class under it, and give each field to
`spawn` whichever class declares it (`Coin.spawn({ bonusPoints: 7 })`).

A class can start a field of the class above at another value. It stays one field, set again once the constructor above has
run:

```ts
import { Coin } from "./coin.js";

export class BigCoin extends Coin {
    bonusPoints = 50;                                   // an i32, as in Coin
}
```

`declare next: Coin | null;` gives a field of the class above a narrower type, and leaves its value.

## Refused

- **`this instanceof Coin`** in a method a class under overrides (PTS0002): override the method instead.
- **`spawn` of an abstract class** (PTS0002); **`instanceof` of a class the reference can never be** (PTS0002).
- **An override marked as another kind** (PTS0004): leave its mark out.
- **A `@command` overridden** (PTS0004): a command is one for every class. Call a method in it that each class
  overrides.
- **A field of a class above, declared again** as `static`, with a decorator or with another type (PTS0008).
- **An event or an input class under another** (PTS0008).
