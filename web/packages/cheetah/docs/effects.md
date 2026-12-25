<!-- Written by the framework's docs tool from its shared page effects.md: edit that page and write it again, not this file. -->

# Effects

An explosion, a muzzle flash, a hit's sparks: each is something only this machine shows, so you make it in a View
where its cause is (see [What only this machine shows](views.md)). Each machine makes it once, after the tick has run
there, where the match has your object. The match doesn't keep it: it is no entity, and it isn't rolled back, sent
or checked.

```ts
import { simulate, Simulated, View, type i32 } from "@purrnet/cheetah";
import { muzzleFlash } from "./effects.js";

export class Cannon extends Simulated {
    ticks: i32 = 0;

    @simulate fire() {
        this.ticks += 1;
        if (this.ticks % 30 !== 0) return;
        const at = this.position;
        View(() => muzzleFlash(at));
    }
}
```

What a View reads of the match is as it is at the View's line: the object's place is where the match has it, and a
loop's counter is that pass's. A View inside a loop runs once each time the loop passes it.

## Good to know

- This machine's own scripts (a HUD, a camera, a plain script) make what they like, as always: they aren't part of the
  match.
