// 2D physics (Box2D) surface for simulated TypeScript (packages/box2d/box2d.purr).
// Mirrors Physics3D identically for 2D worlds.

import {
    PHYSICS_COMPONENT,
    type EntityHandle,
    type EntityTarget,
    type PhysicsComponent,
    type Simulated,
} from "./authoring.js";
import { Vec2, type f32, type i32 } from "./math.js";
import type { BodyType } from "./physics3d.js";
import { simulatedOnly } from "./simulated-only.js";

/** 2D deterministic physics (Box2D). */
export namespace Physics2D {
    /** World gravity in meters/second² (default `(0, -10)`). Read or write in simulated code. */
    export let gravity: Vec2 = new Vec2(0, -10);
    /** Solver substeps per tick (default `4`). Read or write in simulated code. */
    export let substeps: i32 = 4;
    /** Minimum closing speed (m/s) that emits `Physics2D.Hit` (default `1`). Read or write in simulated code. */
    export let hitSpeed: f32 = 1;
    /** Minimum closing speed (m/s) for restitution bounce (default `1`). Read or write in simulated code. */
    export let bounceSpeed: f32 = 1;
    /** Whether resting bodies fall asleep (default `true`). Read or write in simulated code. */
    export let sleeping = true;
    /** The fastest any body spins, in radians/second. Below 0 for no limit (default `-1`). Read or write in simulated code. */
    export let maxSpin: f32 = -1;

    export interface BodyOptions {
        readonly type?: BodyType;
        readonly position?: Vec2;
        readonly angle?: f32;
        readonly velocity?: Vec2;
        readonly spin?: f32;
        readonly gravityScale?: f32;
        readonly linearDamping?: f32;
        readonly angularDamping?: f32;
        readonly sleepSpeed?: f32;
        readonly fixedRotation?: boolean;
        readonly bullet?: boolean;
        readonly asleep?: boolean;
        readonly rewind?: boolean;
        readonly lockPositionX?: boolean;
        readonly lockPositionY?: boolean;
        readonly paused?: boolean;
        /** Collision layer bitmask this body belongs to (default `1`). */
        readonly layer?: i32;
        /** Layers this body collides with and can be found by queries from (default `-1`, all). `0` also hides it from raycasts and overlaps. */
        readonly mask?: i32;
        readonly group?: i32;
    }

    /** A 2D rigid body (`Box2D.Body`). */
    export class Body implements PhysicsComponent<BodyOptions> {
        readonly [PHYSICS_COMPONENT] = "Box2D.Body";
        declare readonly __override?: BodyOptions;
        type: BodyType;
        position: Vec2;
        angle: f32;
        velocity: Vec2;
        spin: f32;
        impulse: Vec2;
        turn: f32;
        gravityScale: f32;
        linearDamping: f32;
        angularDamping: f32;
        sleepSpeed: f32;
        fixedRotation: boolean;
        bullet: boolean;
        asleep: boolean;
        rewind: boolean;
        lockPositionX: boolean;
        lockPositionY: boolean;
        paused: boolean;
        layer: i32;
        mask: i32;
        group: i32;

        constructor(options: BodyOptions = {}) {
            this.type = options.type ?? "dynamic";
            this.position = options.position ?? Vec2.zero;
            this.angle = options.angle ?? 0;
            this.velocity = options.velocity ?? Vec2.zero;
            this.spin = options.spin ?? 0;
            this.impulse = Vec2.zero;
            this.turn = 0;
            this.gravityScale = options.gravityScale ?? 1;
            this.linearDamping = options.linearDamping ?? 0;
            this.angularDamping = options.angularDamping ?? 0;
            this.sleepSpeed = options.sleepSpeed ?? 0.05;
            this.fixedRotation = options.fixedRotation ?? false;
            this.bullet = options.bullet ?? false;
            this.asleep = options.asleep ?? false;
            this.rewind = options.rewind ?? false;
            this.lockPositionX = options.lockPositionX ?? false;
            this.lockPositionY = options.lockPositionY ?? false;
            this.paused = options.paused ?? false;
            this.layer = options.layer ?? 1;
            this.mask = options.mask ?? -1;
            this.group = options.group ?? 0;
        }
    }

    export interface BoxColliderOptions {
        /** Full width and height in meters (not half-extents). */
        readonly size?: Vec2;
        readonly offset?: Vec2;
        readonly density?: f32;
        readonly friction?: f32;
        readonly bounce?: f32;
        readonly trigger?: boolean;
        /** False: nothing collides with it, no query finds it and it adds nothing to its body's weight (default `true`). */
        readonly enabled?: boolean;
    }

    /** A 2D box collider (`Box2D.Box`). */
    export class BoxCollider implements PhysicsComponent<BoxColliderOptions> {
        readonly [PHYSICS_COMPONENT] = "Box2D.Box";
        declare readonly __override?: BoxColliderOptions;
        size: Vec2;
        offset: Vec2;
        density: f32;
        friction: f32;
        bounce: f32;
        trigger: boolean;
        enabled: boolean;

        constructor(options: BoxColliderOptions = {}) {
            this.size = options.size ?? Vec2.one;
            this.offset = options.offset ?? Vec2.zero;
            this.density = options.density ?? 1;
            this.friction = options.friction ?? 0.6;
            this.bounce = options.bounce ?? 0;
            this.trigger = options.trigger ?? false;
            this.enabled = options.enabled ?? true;
        }
    }

    export interface CircleColliderOptions {
        readonly radius?: f32;
        readonly offset?: Vec2;
        readonly density?: f32;
        readonly friction?: f32;
        readonly bounce?: f32;
        readonly trigger?: boolean;
        /** False: nothing collides with it, no query finds it and it adds nothing to its body's weight (default `true`). */
        readonly enabled?: boolean;
    }

    /** A 2D circle collider (`Box2D.Circle`). */
    export class CircleCollider implements PhysicsComponent<CircleColliderOptions> {
        readonly [PHYSICS_COMPONENT] = "Box2D.Circle";
        declare readonly __override?: CircleColliderOptions;
        radius: f32;
        offset: Vec2;
        density: f32;
        friction: f32;
        bounce: f32;
        trigger: boolean;
        enabled: boolean;

        constructor(options: CircleColliderOptions = {}) {
            this.radius = options.radius ?? 0.5;
            this.offset = options.offset ?? Vec2.zero;
            this.density = options.density ?? 1;
            this.friction = options.friction ?? 0.6;
            this.bounce = options.bounce ?? 0;
            this.trigger = options.trigger ?? false;
            this.enabled = options.enabled ?? true;
        }
    }

    export interface CapsuleColliderOptions {
        readonly a?: Vec2;
        readonly b?: Vec2;
        readonly radius?: f32;
        readonly density?: f32;
        readonly friction?: f32;
        readonly bounce?: f32;
        readonly trigger?: boolean;
        /** False: nothing collides with it, no query finds it and it adds nothing to its body's weight (default `true`). */
        readonly enabled?: boolean;
    }

    /** A 2D capsule collider (`Box2D.Capsule`). */
    export class CapsuleCollider implements PhysicsComponent<CapsuleColliderOptions> {
        readonly [PHYSICS_COMPONENT] = "Box2D.Capsule";
        declare readonly __override?: CapsuleColliderOptions;
        a: Vec2;
        b: Vec2;
        radius: f32;
        density: f32;
        friction: f32;
        bounce: f32;
        trigger: boolean;
        enabled: boolean;

        constructor(options: CapsuleColliderOptions = {}) {
            this.a = options.a ?? new Vec2(0, -0.5);
            this.b = options.b ?? new Vec2(0, 0.5);
            this.radius = options.radius ?? 0.5;
            this.density = options.density ?? 1;
            this.friction = options.friction ?? 0.6;
            this.bounce = options.bounce ?? 0;
            this.trigger = options.trigger ?? false;
            this.enabled = options.enabled ?? true;
        }
    }

    export interface PolygonColliderOptions {
        readonly points?: readonly Vec2[];
        readonly radius?: f32;
        readonly density?: f32;
        readonly friction?: f32;
        readonly bounce?: f32;
        readonly trigger?: boolean;
        /** False: nothing collides with it, no query finds it and it adds nothing to its body's weight (default `true`). */
        readonly enabled?: boolean;
    }

    /** A 2D convex polygon collider (`Box2D.Polygon`, up to 8 vertices). */
    export class PolygonCollider implements PhysicsComponent<PolygonColliderOptions> {
        readonly [PHYSICS_COMPONENT] = "Box2D.Polygon";
        declare readonly __override?: PolygonColliderOptions;
        points: Vec2[];
        radius: f32;
        density: f32;
        friction: f32;
        bounce: f32;
        trigger: boolean;
        enabled: boolean;

        constructor(options: PolygonColliderOptions = {}) {
            this.points = [...(options.points ?? [])];
            this.radius = options.radius ?? 0;
            this.density = options.density ?? 1;
            this.friction = options.friction ?? 0.6;
            this.bounce = options.bounce ?? 0;
            this.trigger = options.trigger ?? false;
            this.enabled = options.enabled ?? true;
        }
    }

    export interface SegmentColliderOptions {
        readonly a?: Vec2;
        readonly b?: Vec2;
        readonly friction?: f32;
        readonly bounce?: f32;
        readonly trigger?: boolean;
        /** False: nothing collides with it, no query finds it and it adds nothing to its body's weight (default `true`). */
        readonly enabled?: boolean;
    }

    /** A 2D line segment collider (`Box2D.Segment`). */
    export class SegmentCollider implements PhysicsComponent<SegmentColliderOptions> {
        readonly [PHYSICS_COMPONENT] = "Box2D.Segment";
        declare readonly __override?: SegmentColliderOptions;
        a: Vec2;
        b: Vec2;
        friction: f32;
        bounce: f32;
        trigger: boolean;
        enabled: boolean;

        constructor(options: SegmentColliderOptions = {}) {
            this.a = options.a ?? new Vec2(-0.5, 0);
            this.b = options.b ?? new Vec2(0.5, 0);
            this.friction = options.friction ?? 0.6;
            this.bounce = options.bounce ?? 0;
            this.trigger = options.trigger ?? false;
            this.enabled = options.enabled ?? true;
        }
    }

    export interface ChainColliderOptions {
        readonly points?: readonly Vec2[];
        readonly friction?: f32;
        readonly bounce?: f32;
        readonly loop?: boolean;
        /** False: nothing collides with it, no query finds it and it adds nothing to its body's weight (default `true`). */
        readonly enabled?: boolean;
    }

    /** A 2D one-sided chain collider (`Box2D.Chain`). */
    export class ChainCollider implements PhysicsComponent<ChainColliderOptions> {
        readonly [PHYSICS_COMPONENT] = "Box2D.Chain";
        declare readonly __override?: ChainColliderOptions;
        points: Vec2[];
        friction: f32;
        bounce: f32;
        loop: boolean;
        enabled: boolean;

        constructor(options: ChainColliderOptions = {}) {
            this.points = [...(options.points ?? [])];
            this.friction = options.friction ?? 0.6;
            this.bounce = options.bounce ?? 0;
            this.loop = options.loop ?? false;
            this.enabled = options.enabled ?? true;
        }
    }

    export interface TilemapColliderOptions {
        readonly columns: i32;
        readonly rows: i32;
        readonly tileSize: Vec2;
        /** Left out where the match's own code builds every tile, with `setSolid`. */
        readonly solid?: readonly (boolean | number)[];
        readonly offset?: Vec2;
        readonly friction?: f32;
        readonly bounce?: f32;
        readonly trigger?: boolean;
        readonly enabled?: boolean;
    }

    /**
     * A grid of solid tiles, merged at build time: a body slides over them with no seam to catch on. Cell `(col, row)` is at index
     * `row * columns + col`, with its lowest corner at `offset + (col, row) * tileSize`. `setSolid` changes one as the match
     * runs, and `enabled` turns them all off and on.
     */
    export class TilemapCollider implements PhysicsComponent<Pick<TilemapColliderOptions, "enabled">> {
        readonly [PHYSICS_COMPONENT] = "Box2D.Tilemap";
        declare readonly __override?: Pick<TilemapColliderOptions, "enabled">;
        readonly columns: i32;
        readonly rows: i32;
        readonly tileSize: Vec2;
        /** Its tiles as `defineEntity` has them. `isSolid` says what's there now. */
        readonly solid: readonly (boolean | number)[];
        readonly offset: Vec2;
        readonly friction: f32;
        readonly bounce: f32;
        readonly trigger: boolean;
        /** Off, nothing of the match meets the tiles, and no query finds them. */
        enabled: boolean;

        constructor(options: TilemapColliderOptions) {
            this.columns = options.columns;
            this.rows = options.rows;
            this.tileSize = options.tileSize;
            this.solid = [...options.solid ?? []];
            this.offset = options.offset ?? Vec2.zero;
            this.friction = options.friction ?? 0.6;
            this.bounce = options.bounce ?? 0;
            this.trigger = options.trigger ?? false;
            this.enabled = options.enabled ?? true;
        }

        /** Whether the tile at a cell is solid now: in simulated code, a `@view` or the page. False outside the grid. */
        isSolid(col: i32, row: i32): boolean {
            return col >= 0 && row >= 0 && col < this.columns && row < this.rows && !!this.solid[row * this.columns + col];
        }

        /** Makes the tile at a cell solid, or takes it away, for every player: in simulated code. What's outside the grid stays empty. */
        setSolid(_col: i32, _row: i32, _solid: boolean): void {
            throw simulatedOnly("tiles.setSolid(...)");
        }
    }

    /** Shapes supported by 2D `cast` and `castAll` queries. */
    export type CastShape = BoxCollider | CircleCollider | CapsuleCollider | PolygonCollider | SegmentCollider;
    /** Shapes supported by 2D `overlap` queries. */
    export type OverlapShape = BoxCollider | CircleCollider | CapsuleCollider | PolygonCollider;

    /** Two 2D bodies started touching (or entered a trigger). Heard with `@on(Physics2D.Touched)`. */
    export class Touched {
        declare readonly other: Simulated | null;
        declare readonly part: Simulated | null;
        declare readonly otherPart: Simulated | null;
        declare readonly trigger: boolean;
    }

    /** Two 2D bodies stopped touching (or left a trigger). Heard with `@on(Physics2D.Parted)`. */
    export class Parted {
        declare readonly other: Simulated | null;
        declare readonly part: Simulated | null;
        declare readonly otherPart: Simulated | null;
        declare readonly trigger: boolean;
    }

    /** Two 2D bodies collided faster than `Physics2D.hitSpeed`. Heard with `@on(Physics2D.Hit)`. */
    export class Hit {
        declare readonly other: Simulated | null;
        declare readonly part: Simulated | null;
        declare readonly otherPart: Simulated | null;
        declare readonly point: Vec2;
        declare readonly normal: Vec2;
        declare readonly speed: f32;
    }

    /** Result of a 2D raycast or shape cast (`Box2D.RayHit`). */
    export interface RayHit {
        readonly entity: Simulated | null;
        readonly part: Simulated | null;
        readonly point: Vec2;
        readonly normal: Vec2;
        readonly fraction: f32;
    }

    export interface QueryOptions {
        readonly ignore?: EntityTarget | null;
        readonly includeSensors?: boolean;
        /** The layers the query is on, which a body's `mask` must have one of (default `-1`: a body's `mask` isn't asked). */
        readonly category?: i32;
        /** Body `layer` bits this query can hit (default `-1`, all layers). */
        readonly mask?: i32;
        /** Test against where colliders were on the owning player's screen. Needs `purr({ maxRewind })`. */
        readonly rewind?: boolean;
    }

    export interface CastOptions extends QueryOptions {
        readonly angle?: f32;
        /**
         * Grows a box's, a polygon's or a segment's outline by this much where the hit's `point` is told (default `0`; Unity
         * has `0.01`). With one, a shape cast from where a body is also goes along what the body rests on without meeting it,
         * and one that starts in a collider has the way out as its `normal`.
         */
        readonly skin?: f32;
    }

    export interface SweepOptions {
        /** Where the body starts: where it is, if left out. */
        readonly from?: Vec2;
        /** ...and how it's turned there. */
        readonly angle?: f32;
        readonly includeSensors?: boolean;
        /** Also hit what the body overlaps or touches where it starts, with a `fraction` of 0 and no normal. */
        readonly includeStart?: boolean;
        /** With `category` or `mask`, every shape uses this filter in place of its own layers. */
        readonly category?: i32;
        readonly mask?: i32;
    }

    export interface OverlapOptions {
        readonly angle?: f32;
        readonly includeSensors?: boolean;
        /** The layers the query is on, which a body's `mask` must have one of (default `-1`: a body's `mask` isn't asked). */
        readonly category?: i32;
        /** Body `layer` bits this query can hit (default `-1`, all layers). */
        readonly mask?: i32;
        /** Test against where colliders were on the owning player's screen. Needs `purr({ maxRewind })`. */
        readonly rewind?: boolean;
    }

    export interface OverlapPointOptions {
        readonly includeSensors?: boolean;
        readonly category?: i32;
        readonly mask?: i32;
        /** Test against where colliders were on the owning player's screen. Needs `purr({ maxRewind })`. */
        readonly rewind?: boolean;
    }

    /** Casts a 2D ray from `from` to `to`, returning the first hit or `null`. Only in simulated code. */
    export function raycast(_from: Vec2, _to: Vec2, _options?: QueryOptions): RayHit | null {
        throw simulatedOnly("Physics2D.raycast(...)");
    }

    /** Casts a 2D ray from `from` to `to`, returning all hits nearest-first. Only in simulated code. */
    export function raycastAll(_from: Vec2, _to: Vec2, _options?: QueryOptions): RayHit[] {
        throw simulatedOnly("Physics2D.raycastAll(...)");
    }

    /** Sweeps a 2D shape from `from` to `to`, returning the first hit or `null`. Only in simulated code. */
    export function cast(_shape: CastShape, _from: Vec2, _to: Vec2, _options?: CastOptions): RayHit | null {
        throw simulatedOnly("Physics2D.cast(...)");
    }

    /** Sweeps a 2D shape from `from` to `to`, returning all hits nearest-first. Only in simulated code. */
    export function castAll(_shape: CastShape, _from: Vec2, _to: Vec2, _options?: CastOptions): RayHit[] {
        throw simulatedOnly("Physics2D.castAll(...)");
    }

    /**
     * What a body would hit if it moved along `way`, without moving it: the first hit or `null`. Every collider of the body
     * is swept and hits what it collides with. What the body overlaps or touches at the start is skipped. Only in simulated code.
     */
    export function sweep(_body: EntityTarget, _way: Vec2, _options?: SweepOptions): RayHit | null {
        throw simulatedOnly("Physics2D.sweep(...)");
    }

    /** ...and all hits, nearest-first: one for each of the body's colliders that hits. Only in simulated code. */
    export function sweepAll(_body: EntityTarget, _way: Vec2, _options?: SweepOptions): RayHit[] {
        throw simulatedOnly("Physics2D.sweepAll(...)");
    }

    /** Returns every entity whose body overlaps `shape` at `at`. Only in simulated code. */
    export function overlap(_shape: OverlapShape, _at: Vec2, _options?: OverlapOptions): Simulated[] {
        throw simulatedOnly("Physics2D.overlap(...)");
    }

    /** Returns every entity whose body contains the point `at`. Only in simulated code. */
    export function overlapPoint(_at: Vec2, _options?: OverlapPointOptions): Simulated[] {
        throw simulatedOnly("Physics2D.overlapPoint(...)");
    }

    /** Returns every entity currently inside `sensor`'s sensor shapes. Only in simulated code. */
    export function inside(_sensor: EntityTarget): Simulated[] {
        throw simulatedOnly("Physics2D.inside(...)");
    }

    export interface JointOptions {
        readonly anchorA?: Vec2;
        readonly anchorB?: Vec2;
        readonly angleA?: f32;
        readonly angleB?: f32;
        readonly constraintHertz?: f32;
        readonly constraintDampingRatio?: f32;
        readonly enabled?: boolean;
        readonly collideConnected?: boolean;
    }

    export interface DistanceJointOptions extends JointOptions {
        readonly length?: f32;
        readonly lowerSpringForce?: f32;
        readonly upperSpringForce?: f32;
        /** Spring stiffness in Hz. Turns the spring on unless `enableSpring` is `false`. */
        readonly hertz?: f32;
        /** Spring damping ratio (`0` = undamped, `1` = critically damped). */
        readonly dampingRatio?: f32;
        readonly minLength?: f32;
        readonly maxLength?: f32;
        readonly maxMotorForce?: f32;
        readonly motorSpeed?: f32;
        /** Turns the spring on. Default: `true` when `hertz` is set. */
        readonly enableSpring?: boolean;
        readonly enableLimit?: boolean;
        readonly enableMotor?: boolean;
    }

    export interface HingeJointOptions extends JointOptions {
        readonly targetAngle?: f32;
        readonly hertz?: f32;
        readonly dampingRatio?: f32;
        readonly lowerAngle?: f32;
        readonly upperAngle?: f32;
        readonly maxMotorTorque?: f32;
        readonly motorSpeed?: f32;
        readonly enableSpring?: boolean;
        readonly enableLimit?: boolean;
        readonly enableMotor?: boolean;
    }

    export interface SliderJointOptions extends JointOptions {
        readonly hertz?: f32;
        readonly dampingRatio?: f32;
        readonly targetTranslation?: f32;
        readonly lowerTranslation?: f32;
        readonly upperTranslation?: f32;
        readonly maxMotorForce?: f32;
        readonly motorSpeed?: f32;
        readonly enableSpring?: boolean;
        readonly enableLimit?: boolean;
        readonly enableMotor?: boolean;
    }

    export interface FixedJointOptions extends JointOptions {
        readonly linearHertz?: f32;
        readonly angularHertz?: f32;
        readonly linearDampingRatio?: f32;
        readonly angularDampingRatio?: f32;
    }

    export interface WheelJointOptions extends JointOptions {
        readonly hertz?: f32;
        readonly dampingRatio?: f32;
        readonly lowerTranslation?: f32;
        readonly upperTranslation?: f32;
        readonly maxMotorTorque?: f32;
        readonly motorSpeed?: f32;
        readonly enableSpring?: boolean;
        readonly enableLimit?: boolean;
        readonly enableMotor?: boolean;
    }

    export interface MotorJointOptions extends JointOptions {
        readonly linearVelocity?: Vec2;
        readonly angularVelocity?: f32;
        readonly maxVelocityForce?: f32;
        readonly maxVelocityTorque?: f32;
        readonly linearHertz?: f32;
        readonly linearDampingRatio?: f32;
        readonly maxSpringForce?: f32;
        readonly angularHertz?: f32;
        readonly angularDampingRatio?: f32;
        readonly maxSpringTorque?: f32;
    }

    export interface IgnoreCollisionOptions extends JointOptions {}

    /** Spawns a 2D distance joint between bodies `a` and `b`. Only in simulated code. */
    export function distanceJoint(_a: EntityTarget, _b: EntityTarget, _options?: DistanceJointOptions): EntityHandle {
        throw simulatedOnly("Physics2D.distanceJoint(...)");
    }

    /** Spawns a 2D hinge joint between bodies `a` and `b`. Only in simulated code. */
    export function hingeJoint(_a: EntityTarget, _b: EntityTarget, _options?: HingeJointOptions): EntityHandle {
        throw simulatedOnly("Physics2D.hingeJoint(...)");
    }

    /** Spawns a 2D slider joint between bodies `a` and `b`. Only in simulated code. */
    export function sliderJoint(_a: EntityTarget, _b: EntityTarget, _options?: SliderJointOptions): EntityHandle {
        throw simulatedOnly("Physics2D.sliderJoint(...)");
    }

    /** Spawns a 2D fixed joint between bodies `a` and `b`. Only in simulated code. */
    export function fixedJoint(_a: EntityTarget, _b: EntityTarget, _options?: FixedJointOptions): EntityHandle {
        throw simulatedOnly("Physics2D.fixedJoint(...)");
    }

    /** Spawns a 2D wheel joint between bodies `a` and `b`. Only in simulated code. */
    export function wheelJoint(_a: EntityTarget, _b: EntityTarget, _options?: WheelJointOptions): EntityHandle {
        throw simulatedOnly("Physics2D.wheelJoint(...)");
    }

    /** Spawns a 2D motor joint between bodies `a` and `b`. Only in simulated code. */
    export function motorJoint(_a: EntityTarget, _b: EntityTarget, _options?: MotorJointOptions): EntityHandle {
        throw simulatedOnly("Physics2D.motorJoint(...)");
    }

    /** Disables collision between bodies `a` and `b`. Only in simulated code. */
    export function ignoreCollision(_a: EntityTarget, _b: EntityTarget, _options?: IgnoreCollisionOptions): EntityHandle {
        throw simulatedOnly("Physics2D.ignoreCollision(...)");
    }
}
