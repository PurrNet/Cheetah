<!-- Written by the framework's docs tool from its shared page state-machines.md: edit that page and write it again, not this file. -->

# State machines

A state machine runs different code depending on what an object is doing: a guard patrols, chases, attacks. The state
is an ordinary field of an enum type: set it to change state, and read it anywhere, in a view too. A table, declared
once as a static field of the class, names each state's methods: what runs as the state is entered, every tick while
it is in it, and as it is left. The state and which state was entered last are part of the match: rolled back and
replayed with it, and checked every tick.

```ts
import { local, onChanged, Simulated, StateMachine, simulate } from "@purrnet/cheetah";
import { alarm } from "./ui.js";

export enum Mode { Patrol, Chase, Attack }

export class Guard extends Simulated {
    mode: Mode = Mode.Patrol;
    seesPlayer = false;
    speed = 0;

    static readonly machine = StateMachine.of<Guard, Mode>(g => g.mode)
        .state(Mode.Patrol, { simulate: g => g.patrol() })
        .state(Mode.Chase, { enter: g => g.startChase(), simulate: g => g.chase(), exit: g => g.stopChase() })
        .state(Mode.Attack, { simulate: g => g.attack() });

    @simulate
    think(): void {
        Guard.machine.run(this);
    }

    patrol(): void {
        if (this.seesPlayer) this.mode = Mode.Chase;
    }

    startChase(): void {
        this.speed = 6;
    }

    chase(): void {
        this.speed += 0.1;
        if (Guard.machine.ticksIn(this) >= 60) this.mode = Mode.Attack;
    }

    stopChase(): void {
        this.speed = 0;
    }

    attack(): void {
        if (!this.seesPlayer) this.mode = Mode.Patrol;
    }

    @onChanged("mode") @local
    showMode(was: Mode, now: Mode) {
        if (now === Mode.Chase) alarm.play();
    }
}
```

## When a state changes

A state set is entered at the machine's next run, not at once: there the old state's exit runs, then the new state's
enter, then its tick, all in that run. A state set inside an enter or a tick is entered at the run after, so one tick
never goes round in a loop. The first run enters the state the field holds. Setting the state the object is already
in does nothing; to enter it again (run its exit and enter once more), restart it:

```ts
Guard.machine.restart(this);
```

The machine also says how many ticks the object has been in its state: 0 in the tick it was entered.

| Call | What it does |
|---|---|
| `StateMachine.of<T, S>(g => g.field)` | The machine of the class's enum field that holds the state |
| `.state(value, { enter, simulate, exit })` | A state's methods, each `g => g.method()`, a method of the class with no parameters; any may be left out |
| `Guard.machine.run(this)` | Enters a state set since the last run, then runs the state's `simulate` |
| `Guard.machine.restart(this)` | Enters the state again at the next run, though it hasn't changed |
| `Guard.machine.ticksIn(this)` | Ticks since the state was entered |

Declare the machine as a `static readonly` field of the class, in one expression. A class may have several machines,
each over its own field. To change another entity's state, set its field. The machine, its field and its states'
methods belong to one class, and a class under it doesn't override a state's method.

## Showing the state

The state is a field, so what only this machine shows reads it as any other ([views](views.md)). To play something
as the state changes, hear the field change on this machine, as the guard's alarm does: the handler is told the state
it was in and the one it's in now, once for each change, though the tick is replayed. Make it verified to hear only
the changes the server has confirmed ([reacting when a field changes](views.md#reacting-when-a-field-changes)).
Running and restarting the machine, and the ticks in a state, are the match's: a view that wants the ticks reads a
field the simulation copies them to.
