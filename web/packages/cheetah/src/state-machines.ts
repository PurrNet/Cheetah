// State machines for simulated TypeScript (packages/statemachines).

import type { i32 } from "./math.js";
import { simulatedOnly } from "./simulated-only.js";

/** A state's methods, each an arrow that calls a method of the class (`g => g.chase()`); any may be left out. */
export interface StateMethods<T> {
    readonly enter?: (agent: T) => void;
    readonly simulate?: (agent: T) => void;
    readonly exit?: (agent: T) => void;
}

/**
 * A state machine over an enum field of a `Simulated` class, declared as a `static readonly` field:
 *
 *     static readonly machine = StateMachine.of<Guard, Mode>(g => g.mode)
 *         .state(Mode.Patrol, { simulate: g => g.patrol() })
 *         .state(Mode.Chase, { enter: g => g.shout(), simulate: g => g.chase(), exit: g => g.calm() });
 *
 * Set the field to change state: the change is entered at the next `run` (the old state's exit, the new one's enter,
 * then its simulate).
 */
export class StateMachine<T, S> {
    private constructor() {}

    static of<T, S>(_state: (agent: T) => S): StateMachine<T, S> { return new StateMachine<T, S>(); }

    state(_value: S, _methods: StateMethods<T> = {}): StateMachine<T, S> { return this; }

    run(_agent: T): void { throw simulatedOnly("StateMachine.run"); }
    restart(_agent: T): void { throw simulatedOnly("StateMachine.restart"); }
    ticksIn(_agent: T): i32 { throw simulatedOnly("StateMachine.ticksIn"); }
}
