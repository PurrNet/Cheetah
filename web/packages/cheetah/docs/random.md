<!-- Written by the framework's docs tool from its shared page random.md: edit that page and write it again, not this file. -->

# Random numbers

In simulated code, the engine's own random calls give the match's numbers: every machine rolls the same ones, and a
rollback replays the same values. The server seeds each match as it starts, so separate matches can roll differently.

A guest can replay the same rolls. To keep a deal private, keep both the deal and its source off
the guest. See [predicting without a secret](visibility.md#predicting-without-a-secret).

The world hash covers the match's state. If the game never uses the match seed (no match rolls, seed reads or
generator fields in match state), the seed is left out of that state. Two solo runs with the same build, starting
state and inputs can then have identical hashes at the same tick. To try the random calls, record the rolls
themselves. A single roll can repeat even with different seeds.

```ts
import { simulate, Simulated, Vec3, type i32 } from "@purrnet/cheetah";

export class Wanderer extends Simulated {
    arenaHalfSize = 8;
    target = Vec3.zero;
    kind: i32 = 0;
    bonus = false;

    @simulate pick() {
        const h = this.arenaHalfSize;
        this.target = new Vec3((Math.random() * 2 - 1) * h, 0, (Math.random() * 2 - 1) * h);
        this.kind = Math.floor(Math.random() * 3);   // 0, 1 or 2
        this.bonus = Math.random() < 0.05;
    }
}
```

`Math.random()` rolls the match's numbers, from 0 up to 1.

## What only this machine shows

In this machine's code, a `@view` method, a method marked `@on(T) @local` or a View, the same calls are the engine's own: each
machine rolls its own numbers. Use them for what only shows, such as a particle's jitter or which of three hit
sounds plays.
