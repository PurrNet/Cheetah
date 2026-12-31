// What's in the way on the match's ground (`packages/navigation`, `Navigation.Obstacle`), by the names and with the defaults of
// Unity's NavMeshObstacle. Attach one to an entity with `defineEntity({ obstacle: new PurrNavMeshObstacle({ ... }), ... })` and
// ask for it in a simulated method (`@simulate block(obstacle: PurrNavMeshObstacle)`), or give any entity one with
// `Navigation.setObstacle`.

import { PHYSICS_COMPONENT, type PhysicsComponent } from "./authoring.js";
import type { f32 } from "./math.js";
import { Vec3 } from "./math.js";

/** What a `PurrNavMeshObstacle` is like, by the names of Unity's. */
export enum NavMeshObstacleShape {
    /** A box of a `size`. */
    Box = 0,
    /** Round, of a `radius` and a `height`. */
    Capsule = 1,
}

/** What `new PurrNavMeshObstacle()` takes. */
export interface PurrNavMeshObstacleOptions {
    /** A box or a round one. You needn't say which: with a `radius` it's round, and else a box. */
    readonly shape?: NavMeshObstacleShape;
    /** Its middle, in the entity's own space (default `Vec3.zero`). */
    readonly center?: Vec3;
    /** How large the box is, in meters (default `1` each way). */
    readonly size?: Vec3;
    /** How far a round one reaches from its middle, in meters (default `0.5`). */
    readonly radius?: f32;
    /** How high it is, in meters (default `1`). */
    readonly height?: f32;
    /** Whether it cuts a hole in the ground, which every path goes around (default `false`: agents only go around it as they come near). */
    readonly carving?: boolean;
    /** Whether it cuts its hole once it stands still, and none while it moves (default `true`). */
    readonly carveOnlyStationary?: boolean;
    /** It has moved once it's this far from where it stood or was cut, in meters (default `0.1`). */
    readonly carvingMoveThreshold?: f32;
    /** It stands still once it hasn't moved for this many seconds (default `0.5`). */
    readonly carvingTimeToStationary?: f32;
    /** Whether it's in the way (default `true`). */
    readonly enabled?: boolean;
}

/** Something in the way on the match's ground, which agents go around: a crate, or a door, with `carving` on, whose hole every path goes around. */
export class PurrNavMeshObstacle implements PhysicsComponent<PurrNavMeshObstacleOptions> {
    readonly [PHYSICS_COMPONENT] = "Navigation.Obstacle";
    declare readonly __override?: PurrNavMeshObstacleOptions;
    /** A box or a round one. Set, it stays as large as it was. */
    shape: NavMeshObstacleShape;
    /** Its middle, in the entity's own space: it moves, turns and is sized with that. */
    center: Vec3;
    /** How large it is, in meters: a round one is twice its `radius` wide. */
    size: Vec3;
    /** How far a round one reaches from its middle, in meters: half the width of a box. */
    radius: f32;
    /** How high it is, in meters. */
    height: f32;
    /** Whether it cuts a hole in the ground, which every path goes around. */
    carving: boolean;
    /** Whether it cuts its hole once it stands still, and none while it moves. */
    carveOnlyStationary: boolean;
    /** It has moved once it's this far from where it stood or was cut, in meters. */
    carvingMoveThreshold: f32;
    /** It stands still once it hasn't moved for this many seconds. */
    carvingTimeToStationary: f32;
    /** Whether it's in the way. */
    enabled: boolean;

    /** How fast it moves and where to, which the match works out from where its entity goes. */
    readonly velocity: Vec3 = Vec3.zero;

    constructor(options: PurrNavMeshObstacleOptions = {}) {
        const { size, radius, height } = options;
        this.shape = options.shape ?? (size === undefined && radius !== undefined ? NavMeshObstacleShape.Capsule : NavMeshObstacleShape.Box);
        this.center = options.center ?? Vec3.zero;
        this.size = size ?? new Vec3((radius ?? 0.5) * 2, height ?? 1, (radius ?? 0.5) * 2);
        this.radius = radius ?? this.size.x / 2;
        this.height = height ?? this.size.y;
        this.carving = options.carving ?? false;
        this.carveOnlyStationary = options.carveOnlyStationary ?? true;
        this.carvingMoveThreshold = options.carvingMoveThreshold ?? 0.1;
        this.carvingTimeToStationary = options.carvingTimeToStationary ?? 0.5;
        this.enabled = options.enabled ?? true;
    }
}
