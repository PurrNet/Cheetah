// Deterministic AI behavior trees for simulated TypeScript (packages/behaviortrees).

import type { i32 } from "./math.js";
import { simulatedOnly } from "./simulated-only.js";

/** Result of a behavior tree leaf or tree tick. */
export const BehaviorStatus = {
    Running: 0,
    Success: 1,
    Failure: 2,
} as const;
export type BehaviorStatus = (typeof BehaviorStatus)[keyof typeof BehaviorStatus];

/** A compile-time behavior tree node: a composite/decorator or a leaf arrow (`g => g.attack()`). */
export type BehaviorNode<T> = BehaviorTree<T> | ((agent: T) => BehaviorStatus);

/** A deterministic behavior tree declared as a `static readonly` field on a `Simulated` class. */
export class BehaviorTree<T> {
    static selector<T>(..._children: readonly BehaviorNode<T>[]): BehaviorTree<T> { return new BehaviorTree<T>(); }
    static sequence<T>(..._children: readonly BehaviorNode<T>[]): BehaviorTree<T> { return new BehaviorTree<T>(); }
    static inverter<T>(_child: BehaviorNode<T>): BehaviorTree<T> { return new BehaviorTree<T>(); }
    static succeeder<T>(_child: BehaviorNode<T>): BehaviorTree<T> { return new BehaviorTree<T>(); }
    static repeat<T>(_times: i32, _child: BehaviorNode<T>): BehaviorTree<T> { return new BehaviorTree<T>(); }
    static cooldown<T>(_ticks: i32, _child: BehaviorNode<T>): BehaviorTree<T> { return new BehaviorTree<T>(); }
    static wait<T>(_ticks: i32): BehaviorTree<T> { return new BehaviorTree<T>(); }
    static leaf<T>(_fn: (agent: T) => BehaviorStatus): BehaviorTree<T> { return new BehaviorTree<T>(); }

    run(_agent: T): BehaviorStatus { throw simulatedOnly("BehaviorTree.run"); }
    reset(_agent: T): void { throw simulatedOnly("BehaviorTree.reset"); }
}
