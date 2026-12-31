<!-- Written by the framework's docs tool from its shared page modules.md: edit that page and write it again, not this file. -->

# Logic that several scripts share

Write a piece of logic once, with the values it keeps, and use it in any script: a cooldown, a combo counter, a burn
that ticks down. It needs nothing special. It's a small type with fields and methods, held in a field of each script
that uses it.

Here it's a plain class.

```ts
import { Match, type f32 } from "@purrnet/cheetah";

export class Cooldown {
    length: f32 = 1;
    left: f32 = 0;

    constructor(length: f32) { this.length = length; }

    tick(): void {
        if (this.left > 0) this.left -= Match.deltaTime;
    }

    use(): boolean {
        if (this.left > 0) return false;
        this.left = this.length;
        return true;
    }
}
```

A turret reloads with one:

```ts
import { simulate, Simulated, type i32 } from "@purrnet/cheetah";
import { Cooldown } from "./cooldown.js";

export class Turret extends Simulated {
    reload = new Cooldown(0.4);
    shots: i32 = 0;

    @simulate fire() {
        this.reload.tick();
        if (this.reload.use()) this.shots++;
    }
}
```

A beacon has two:

```ts
import { simulate, Simulated, type i32 } from "@purrnet/cheetah";
import { Cooldown } from "./cooldown.js";

export class Beacon extends Simulated {
    blink = new Cooldown(1);
    alarm = new Cooldown(10);
    lit = false;
    alarms: i32 = 0;

    @simulate pulse() {
        this.blink.tick();
        this.alarm.tick();
        if (this.blink.use()) this.lit = !this.lit;
        if (this.alarm.use()) this.alarms++;
    }
}
```

- **Its fields are the match's**, as the script's own are: predicted, rolled back and the same on every machine.
- **Nothing in it runs by itself.** Your `@simulate` method calls it, so the order is the one you read there. A cooldown whose
  step you never call never ends.
- **Each field is one of its own.** `blink` and `alarm` count apart, and so do two beacons.

## One that uses others, and its object

One can hold another, and one can be handed the object it's on. Take the object as the base type, and any script can
use it. This one makes whatever has it hop:

```ts
import { Simulated, Vec3, type i32 } from "@purrnet/cheetah";
import { Cooldown } from "./cooldown.js";

export class Hop {
    rest = new Cooldown(2);
    height = 0.5;
    hops: i32 = 0;

    tick(owner: Simulated): void {
        this.rest.tick();
        if (!this.rest.use()) return;
        this.hops++;
        owner.position = owner.position.add(new Vec3(0, this.height, 0));
    }
}
```

A frog has one, and hands itself over:

```ts
import { simulate, Simulated } from "@purrnet/cheetah";
import { Hop } from "./hop.js";

export class Frog extends Simulated {
    hop = new Hop();

    @simulate move() { this.hop.tick(this); }
}
```

It can keep the object too, in a field of the same base type, and test which class it is.

`if (owner instanceof Frog)` lets the lines in it read and change `owner.hop`.

**Moving the object through the parameter has a cost.** The game can't tell which object that is, so the method runs on
one thread. That's fine for a few objects. For thousands, give back how far to move, and let the script move itself.

## Many of them

Several go in an array, as any value does:

```ts
import { simulate, Simulated, type i32 } from "@purrnet/cheetah";
import { Cooldown } from "./cooldown.js";

export class Caster extends Simulated {
    spells = [new Cooldown(1), new Cooldown(5)];
    casts: i32 = 0;

    @simulate step() {
        for (const spell of this.spells) {
            spell.tick();
            if (spell.use()) this.casts++;
        }
    }
}
```

## Which way to share

| What you share | Write |
|---|---|
| Values and the code that changes them, in scripts with nothing else in common | A type like the ones on this page |
| A calculation that keeps nothing | A static function, called from anywhere |
| Fields and methods every script of a kind has | [A base class](inheritance.md) |
| Behavior that runs by itself on objects of many kinds | A script of its own on the object ([Code over many objects](scripts.md#code-over-many-objects)) |

A calculation can also be a function of a module, or a method of a constant object. The page and the match call the same one:

```ts
import { Simulated, simulate, view, type i32 } from "@purrnet/cheetah";

export const wrap = (angle: number) => angle > Math.PI ? angle - Math.PI * 2 : angle;

export function hurt(tank: Tank, by: i32) {
    tank.hp = Math.max(0, tank.hp - by);
}

export class Tank extends Simulated {
    hp: i32 = 100;
    angle = 0;

    @simulate turn() {
        this.angle = wrap(this.angle + 0.1);
        if (this.position.y < 0) hurt(this, 1);
    }

    @view draw() { document.title = `${wrap(this.angle + 1)}`; }
}
```

- One that changes the match, like `hurt`, is for simulated code. One that uses the page, like `document`, is for the page.
- A value that changes can't be a `let` of the module: make it a static field of a `Simulated` class.

## Refused

- **A generic class or function, or a function handed to a method** (PTS0001): write it for the type it holds, and give
  back what happened, as `use()` does.
