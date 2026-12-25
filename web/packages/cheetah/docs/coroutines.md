<!-- Written by the framework's docs tool from its shared page coroutines.md: edit that page and write it again, not this file. -->

# Waiting in the match's time

Simulated code can wait: a mine that arms itself after a moment, a reload, a door that closes three seconds after it
opened. A wait runs in the match's time, the same on every machine. It is rolled back and replayed with the match,
and what the code changes after it is checked every tick like the rest. A wait in seconds counts whole ticks, at least one,
so a loop with a wait of 0 seconds in it goes round once a tick. It holds while the match is paused and slows with it
([The match clock](time-scale.md)).

```ts
import { Events, Match, on, Simulated } from "@purrnet/cheetah";

export class TimedMine extends Simulated {
    armed = false;

    @on(Events.Spawned) async armAndDetonate() {
        await Match.wait(0.4);
        this.armed = true;
        await Match.wait(0.4);
        this.destroy();
    }
}
```

An `async` method waits with `await`: an `@on(...)` handler, or a method your simulated code calls.

- `await Match.wait(seconds)` waits in the match's time;
- `await Match.nextTick()` waits one tick;
- `await this.method()` runs an `async` method of the class and goes on when it ends, with what it gives back.

An `async` method called without `await` runs on by itself while the caller goes on. A `@simulate` or `@command`
method can't be `async`: have it call one that is. A generator method (`*method()`) is refused, and so is an `async`
method called on another entity: send that entity an event and wait in its `async @on(...)` method.

## Who runs code that waits

Every player's machine runs it, with the rest of the match. A player who joins in the middle goes on from where it is:
a countdown they walk into ends for them on the same tick as for everyone.

If you [hide something](visibility.md), code that waits follows the rule of
[commands](commands.md#who-runs-a-command): it runs on each machine whose player can see its object and the parts of
it that the code uses. A player who sees the object only later goes on with it from then.

A value kept in a local variable over a wait goes only to players who may have it. Where it was read from something a
player can't see, their machine doesn't run the rest, and receives what that changes on the objects they can see. To
keep something of another object over a wait, keep the object and read its field after the wait.
