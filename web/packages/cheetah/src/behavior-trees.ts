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
    /** Tries the children in order until one succeeds or is running. Fails if they all do. */
    static selector<T>(..._children: readonly BehaviorNode<T>[]): BehaviorTree<T> { return new BehaviorTree<T>(); }
    /** Runs the children in order until one fails or is running. Succeeds if they all do. */
    static sequence<T>(..._children: readonly BehaviorNode<T>[]): BehaviorTree<T> { return new BehaviorTree<T>(); }
    /** Turns the child's success into failure, and its failure into success. */
    static inverter<T>(_child: BehaviorNode<T>): BehaviorTree<T> { return new BehaviorTree<T>(); }
    /** Succeeds whether the child succeeds or fails. */
    static succeeder<T>(_child: BehaviorNode<T>): BehaviorTree<T> { return new BehaviorTree<T>(); }
    /**
     * Runs the child this many times, at most once a tick, and fails the first time the child does. 0 repeats forever.
     */
    static repeat<T>(_times: i32, _child: BehaviorNode<T>): BehaviorTree<T> { return new BehaviorTree<T>(); }
    /** Runs the child. Once it finishes, fails without running it again for this many ticks. */
    static cooldown<T>(_ticks: i32, _child: BehaviorNode<T>): BehaviorTree<T> { return new BehaviorTree<T>(); }
    /** Is running for this many ticks, then succeeds. */
    static wait<T>(_ticks: i32): BehaviorTree<T> { return new BehaviorTree<T>(); }
    /** A step of the tree, like `g => g.patrol()`. */
    static leaf<T>(_fn: (agent: T) => BehaviorStatus): BehaviorTree<T> { return new BehaviorTree<T>(); }

    /** Runs the tree for this tick, from where the entity is in it. Only in simulated code. */
    run(_agent: T): BehaviorStatus { throw simulatedOnly("BehaviorTree.run"); }
    /**
     * Starts the tree from the top for this entity, for example to interrupt a running step. Only in simulated code.
     */
    reset(_agent: T): void { throw simulatedOnly("BehaviorTree.reset"); }
}
