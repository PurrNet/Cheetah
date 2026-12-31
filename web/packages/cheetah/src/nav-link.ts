// A way on the match's ground that one doesn't walk (`packages/navigation`, `Navigation.Link`): a jump, a ladder, a drop, a dock to a
// ferry, by the names and with the defaults of Unity's NavMeshLink. Attach one to an entity with
// `defineEntity({ link: new PurrNavMeshLink({ ... }), ... })` and ask for it in a simulated method
// (`@simulate check(link: PurrNavMeshLink)`), or give any entity any number of them with `Navigation.setLinks`.

import { PHYSICS_COMPONENT, type EntityHandle, type PhysicsComponent, type Simulated } from "./authoring.js";
import type { f32, i32 } from "./math.js";
import { Vec3 } from "./math.js";

/** What `new PurrNavMeshLink()` takes, and `Navigation.setLinks` for each link. */
export interface PurrNavMeshLinkOptions {
    /** Where it begins, in the entity's own space (default `Vec3.zero`: where the entity is). */
    readonly startPoint?: Vec3;
    /** Where it leads, in the entity's own space (default `Vec3.zero`). */
    readonly endPoint?: Vec3;
    /** Another entity whose place is where it begins, instead of `startPoint` (default `null`). */
    readonly startTransform?: Simulated | EntityHandle | null;
    /** Another entity whose place is where it leads, instead of `endPoint` (default `null`). */
    readonly endTransform?: Simulated | EntityHandle | null;
    /** How wide it is, in meters, across the way it goes (default `0`: a point). */
    readonly width?: f32;
    /** Whether it leads back too (default `true`). */
    readonly bidirectional?: boolean;
    /** Whether anyone may go into it (default `true`). */
    readonly activated?: boolean;
    /** What a meter of it costs. Below 0, what one of its `area` does (default `-1`). */
    readonly costModifier?: f32;
    /** Its area, 0 to 31: those whose `areaMask` has it may take it (default `0`). */
    readonly area?: i32;
    /** Whether it's there (default `true`). */
    readonly enabled?: boolean;
}

/** A way from one place on the match's ground to another: paths lead over it, and agents cross it by themselves. */
export class PurrNavMeshLink implements PhysicsComponent<PurrNavMeshLinkOptions> {
    readonly [PHYSICS_COMPONENT] = "Navigation.Link";
    declare readonly __override?: PurrNavMeshLinkOptions;
    /** Where it begins, in the entity's own space: it moves and turns with that, and isn't sized with it. */
    startPoint: Vec3;
    /** Where it leads, in the entity's own space. */
    endPoint: Vec3;
    /** Another entity whose place is where it begins, instead of `startPoint`. */
    startTransform: Simulated | EntityHandle | null;
    /** Another entity whose place is where it leads, instead of `endPoint`. */
    endTransform: Simulated | EntityHandle | null;
    /** How wide it is, in meters, across the way it goes. */
    width: f32;
    /** Whether it leads back too. */
    bidirectional: boolean;
    /** Whether anyone may go into it. Who's on it goes on. */
    activated: boolean;
    /** What a meter of it costs. Below 0, what one of its `area` does. */
    costModifier: f32;
    /** Its area, 0 to 31: those whose `areaMask` has it may take it. */
    area: i32;
    /** Whether it's there. Who's on it goes on. */
    enabled: boolean;

    /** Whether an agent is on it now. */
    readonly occupied: boolean = false;

    constructor(options: PurrNavMeshLinkOptions = {}) {
        this.startPoint = options.startPoint ?? Vec3.zero;
        this.endPoint = options.endPoint ?? Vec3.zero;
        this.startTransform = options.startTransform ?? null;
        this.endTransform = options.endTransform ?? null;
        this.width = options.width ?? 0;
        this.bidirectional = options.bidirectional ?? true;
        this.activated = options.activated ?? true;
        this.costModifier = options.costModifier ?? -1;
        this.area = options.area ?? 0;
        this.enabled = options.enabled ?? true;
    }
}

/** A link as an agent has it: the one it's on (`agent.currentOffMeshLinkData`), or the next on its way (`agent.nextOffMeshLinkData`). */
export interface OffMeshLinkData {
    /** Whether there is one. */
    readonly valid: boolean;
    /** Whether anyone may go into it. */
    readonly activated: boolean;
    /** The link's end that the agent comes from, in the world. */
    readonly startPos: Vec3;
    /** The link's end that the agent goes to, in the world: put the agent `baseOffset` above it. */
    readonly endPos: Vec3;
    /** The entity whose link it is. */
    readonly owner: Simulated | null;
}

/** @internal What an agent has where there's no link. */
export const NO_LINK: OffMeshLinkData = Object.freeze({ valid: false, activated: false, startPos: Vec3.zero, endPos: Vec3.zero, owner: null });
