<!-- Written by the framework's docs tool from its shared page saved.md: edit that page and write it again, not this file. -->

# What this machine saved

What a machine saved (a best score, a volume, the last name typed) is that machine's: each player's machine has its
own, and the match is the same on every machine, so the match can't read it. Keep such a value in a `@local` field,
which is this machine's: the match doesn't keep it, send it or check it. Read and write it in this machine's code,
which reads the match's values too.

```ts
import { local, Simulated, view, type i32 } from "@purrnet/cheetah";
import type { Object3D } from "three";

export class GameManager extends Simulated {
    score: i32 = 0;
    @local highScore = -1;                              // this machine's; -1 until read

    @view keepBest(model: Object3D) {                   // the page's, every frame
        if (this.highScore < 0) this.highScore = Number(localStorage.getItem("highScore") ?? 0);
        if (this.score > this.highScore) {
            this.highScore = this.score;
            localStorage.setItem("highScore", String(this.highScore));
        }
    }
}
```

- This machine's code reads the match's values (the score) and writes this machine's fields. A line that only shows,
  such as a label reading "Best: " and the best score, may read the field too.
- The match's own code never reads or writes it: comparing the score with the best score there would make each machine
  decide differently, and is refused at that line with where to write it. Put that test in this machine's code, as
  above; or, to compare as the match sends an event, in a method marked `@on(T) @local`, which hears it on this machine and carries
  what it needs on the event.
- Where every machine should have the value (a choice the player saved that changes the game), send it as a command
  from this machine's code: the server takes it into the match, and every machine has it from then on
  ([Commands](commands.md)).

`localStorage` holds what this page saved. A `@view` method and an `@on(T) @local` method are the page's. Simulated
code that reads or writes a `@local` field is refused (`PTS0002`): use it in a `@view` method.

## Who comes back to a saved match

A loaded [checkpoint](testing.md#save-and-restore-the-match) starts a session with the player who saved it, and nobody
hears `PlayerLeft` for the others. As each one joins it, the match hears them join with `e.rejoined` true, since their
player number was in the saved match ([A player who comes back](events.md#a-player-who-comes-back)).

**Only the player who saved it is known to be the same person.** The others get their numbers in the order they join, so a
friend may come back as the player somebody else was, with what that player had. Where that matters, keep what a
person owns by their [account](who-joins.md#when-a-player-number-is-reused), in storage you trust.
