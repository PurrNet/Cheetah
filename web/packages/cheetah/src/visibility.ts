// Direct state hiding (`Visibility`, `Audience`, `VisibilityGroup`) in simulated TypeScript.
// Lowers directly to Purr's built-in Visibility / Audience / VisibilityGroup types.

import type { EntityTarget, PlayerID, SimulatedClass } from "./authoring.js";
import { simulatedOnly } from "./simulated-only.js";

/** A set of players who receive something. */
export class Audience {
    /** Every player in the match. */
    static readonly all: Audience = new Audience();
    /** No players. */
    static readonly none: Audience = new Audience();

    /** An audience containing only `player`. */
    static only(_player: PlayerID): Audience {
        throw simulatedOnly("Audience.only");
    }

    /** An audience containing every player in `players`. */
    static from(_players: readonly PlayerID[]): Audience {
        throw simulatedOnly("Audience.from");
    }

    /** Adds `player` to this writable audience. */
    add(_player: PlayerID): void {
        throw simulatedOnly("Audience.add");
    }

    /** Removes `player` from this writable audience. */
    remove(_player: PlayerID): void {
        throw simulatedOnly("Audience.remove");
    }

    /** Whether this audience includes `player`. */
    contains(_player: PlayerID): boolean {
        throw simulatedOnly("Audience.contains");
    }
}

/** A group of players that entities can share, made with `Visibility.createGroup`. */
export class VisibilityGroup {
    /** No group. Use it as a field's starting value. */
    static readonly none: VisibilityGroup = new VisibilityGroup();
    private constructor() {}
}

/** Controls which players receive entities and components. The server never sends hidden state. */
export namespace Visibility {
    /** Makes a group with these players. */
    export function createGroup(_audience: Audience): VisibilityGroup {
        throw simulatedOnly("Visibility.createGroup");
    }

    /** Changes who is in a group, for everything that uses it. */
    export function set(_group: VisibilityGroup, _audience: Audience): void {
        throw simulatedOnly("Visibility.set");
    }

    /** Destroys a group. Anything still using it stays hidden. */
    export function destroyGroup(_group: VisibilityGroup): void {
        throw simulatedOnly("Visibility.destroyGroup");
    }

    /** Sets an entity's group. Only its players receive the entity. */
    export function setGroup(_target: EntityTarget, _group: VisibilityGroup): void {
        throw simulatedOnly("Visibility.setGroup");
    }

    /** Sends one component of `target` only to these players. */
    export function setComponent(_target: EntityTarget, _component: SimulatedClass, _audienceOrGroup: Audience | VisibilityGroup): void {
        throw simulatedOnly("Visibility.setComponent");
    }

    /** Removes a component's own setting, so it follows the entity again. */
    export function resetComponent(_target: EntityTarget, _component: SimulatedClass): void {
        throw simulatedOnly("Visibility.resetComponent");
    }
}
