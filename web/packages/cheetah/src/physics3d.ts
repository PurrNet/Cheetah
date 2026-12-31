// 3D physics (Box3D) surface for simulated TypeScript (packages/box3d/box3d.purr).
// Bodies and colliders are composed onto entities with `defineEntity({ ... })`, accessed in simulated methods as
// sibling parameters (`@simulate hop(body: Physics3D.Body)`), queried via `Physics3D.raycast/cast/overlap/inside`,
// and linked via `Physics3D.*Joint(...)`.

import {
    PHYSICS_COMPONENT,
    type EntityHandle,
    type EntityTarget,
    type PhysicsComponent,
    type Simulated,
} from "./authoring.js";
import { PurrError } from "./errors.js";
import { Quat, Vec3, type f32, type i32 } from "./math.js";
import { simulatedOnly } from "./simulated-only.js";

/** How a physics body moves in the simulation. */
export type BodyType = "static" | "kinematic" | "dynamic";

/** 3D deterministic physics (Box3D). */
export namespace Physics3D {
    /** World gravity in meters/second² (default `(0, -10, 0)`). Read or write in simulated code. */
    export let gravity: Vec3 = new Vec3(0, -10, 0);
    /** Solver substeps per tick (default `4`). Read or write in simulated code. */
    export let substeps: i32 = 4;
    /** Minimum closing speed (m/s) that emits `Physics3D.Hit` (default `1`). Read or write in simulated code. */
    export let hitSpeed: f32 = 1;
    /** Minimum closing speed (m/s) for restitution bounce (default `1`). Read or write in simulated code. */
    export let bounceSpeed: f32 = 1;
    /** Whether resting bodies fall asleep (default `true`). Read or write in simulated code. */
    export let sleeping = true;
    /**
     * The fastest a body with no `maxAngularVelocity` of its own spins, in radians/second. Below 0 for no limit (default
     * `-1`). Read or write in simulated code.
     */
    export let maxAngularVelocity: f32 = -1;

    /** What `new Physics3D.Body()` takes. */
    export interface BodyOptions {
        /**
         * `"dynamic"` is moved by physics, `"kinematic"` only by code, and `"static"` never moves (default
         * `"dynamic"`).
         */
        readonly type?: BodyType;
        /** Where it is in the world (default `Vec3.zero`). */
        readonly position?: Vec3;
        /** How it is turned in the world (default `Quat.identity`). */
        readonly rotation?: Quat;
        /** How fast it moves, in meters/second (default `Vec3.zero`). */
        readonly velocity?: Vec3;
        /** How fast it turns around each axis, in radians/second (default `Vec3.zero`). */
        readonly angularVelocity?: Vec3;
        /** How much of the gravity pulls it (default `1`): 0 is none, 2 is twice as much. */
        readonly gravityScale?: f32;
        /** How quickly it slows down by itself (default `0`): 0 is not at all. */
        readonly linearDamping?: f32;
        /** How quickly its turning slows down by itself (default `0`): 0 is not at all. */
        readonly angularDamping?: f32;
        /** Keeps something small and fast from passing through a thin body between two ticks (default `false`). */
        readonly bullet?: boolean;
        /** Whether it is at rest, and left out of the physics until something wakes it (default `false`). */
        readonly asleep?: boolean;
        /**
         * Keeps where it was, so a query with `rewind` can hit it where a player saw it (default `false`). Needs
         * `purr({ maxRewind })`.
         */
        readonly rewind?: boolean;
        /** Its mass in kilograms (default `0`): 0 is what its colliders' sizes and densities make it. */
        readonly mass?: f32;
        /** The fastest it spins, in radians/second. Below 0 for `Physics3D.maxAngularVelocity` (default `-1`). */
        readonly maxAngularVelocity?: f32;
        /** The layers it's on, as bits (default `1`). */
        readonly layer?: i32;
        /** The layers it collides with, as bits (default `-1`): `-1` is all of them. */
        readonly mask?: i32;
        /**
         * Bodies of the same group above 0 always collide, and those of the same group below 0 never do, whatever their
         * layers (default `0`). 0 is no group.
         */
        readonly group?: i32;
        /** It falls asleep once it's slower than this for a while, in meters/second (default `0.05`). */
        readonly sleepSpeed?: f32;
        /** Off, it is out of the physics (default `true`): nothing collides with it and nothing moves it. */
        readonly enabled?: boolean;
        /** Whether it may fall asleep at rest (default `true`). */
        readonly sleeping?: boolean;
        /** Whether it never moves along x (default `false`). */
        readonly lockPositionX?: boolean;
        /** Whether it never moves along y (default `false`). */
        readonly lockPositionY?: boolean;
        /** Whether it never moves along z (default `false`). */
        readonly lockPositionZ?: boolean;
        /** Whether it never turns around x (default `false`). */
        readonly lockRotationX?: boolean;
        /** Whether it never turns around y (default `false`). */
        readonly lockRotationY?: boolean;
        /** Whether it never turns around z (default `false`). */
        readonly lockRotationZ?: boolean;
    }

    /** A 3D rigid body (`Box3D.Body`). */
    export class Body implements PhysicsComponent<BodyOptions> {
        readonly [PHYSICS_COMPONENT] = "Box3D.Body";
        declare readonly __override?: BodyOptions;
        /** `"dynamic"` is moved by physics, `"kinematic"` only by code, and `"static"` never moves. */
        type: BodyType;
        /** Where it is in the world. */
        position: Vec3;
        /** How it is turned in the world. */
        rotation: Quat;
        /** How fast it moves, in meters/second. */
        velocity: Vec3;
        /** How fast it turns around each axis, in radians/second. */
        angularVelocity: Vec3;
        /** A push given once, in the next step, in newton seconds. Add to it. */
        impulse: Vec3;
        /** A push that turns it, given once, in the next step. Add to it. */
        angularImpulse: Vec3;
        /** How much of the gravity pulls it: 0 is none, 2 is twice as much. */
        gravityScale: f32;
        /** How quickly it slows down by itself: 0 is not at all. */
        linearDamping: f32;
        /** How quickly its turning slows down by itself: 0 is not at all. */
        angularDamping: f32;
        /** Keeps something small and fast from passing through a thin body between two ticks. */
        bullet: boolean;
        /** Whether it is at rest, and left out of the physics until something wakes it. */
        asleep: boolean;
        /**
         * Keeps where it was, so a query with `rewind` can hit it where a player saw it. Needs `purr({ maxRewind })`.
         */
        rewind: boolean;
        /** Its mass in kilograms. 0 is what its colliders' sizes and densities make it. */
        mass: f32;
        /** The fastest it spins, in radians/second. Below 0 for `Physics3D.maxAngularVelocity` (default `-1`). */
        maxAngularVelocity: f32;
        /** The layers it's on, as bits. */
        layer: i32;
        /** The layers it collides with, as bits. `-1` is all of them. */
        mask: i32;
        /**
         * Bodies of the same group above 0 always collide, and those of the same group below 0 never do, whatever their
         * layers. 0 is no group.
         */
        group: i32;
        /** A push over the next step, in newtons. Set it each tick it pushes. */
        force: Vec3;
        /** A push that turns it over the next step, in newton meters. Set it each tick it pushes. */
        torque: Vec3;
        /** It falls asleep once it's slower than this for a while, in meters/second. */
        sleepSpeed: f32;
        /** Off, it is out of the physics: nothing collides with it and nothing moves it. */
        enabled: boolean;
        /** Whether it may fall asleep at rest. */
        sleeping: boolean;
        /** Whether it never moves along x. */
        lockPositionX: boolean;
        /** Whether it never moves along y. */
        lockPositionY: boolean;
        /** Whether it never moves along z. */
        lockPositionZ: boolean;
        /** Whether it never turns around x. */
        lockRotationX: boolean;
        /** Whether it never turns around y. */
        lockRotationY: boolean;
        /** Whether it never turns around z. */
        lockRotationZ: boolean;

        constructor(options: BodyOptions = {}) {
            this.type = options.type ?? "dynamic";
            this.position = options.position ?? Vec3.zero;
            this.rotation = options.rotation ?? Quat.identity;
            this.velocity = options.velocity ?? Vec3.zero;
            this.angularVelocity = options.angularVelocity ?? Vec3.zero;
            this.impulse = Vec3.zero;
            this.angularImpulse = Vec3.zero;
            this.gravityScale = options.gravityScale ?? 1;
            this.linearDamping = options.linearDamping ?? 0;
            this.angularDamping = options.angularDamping ?? 0;
            this.bullet = options.bullet ?? false;
            this.asleep = options.asleep ?? false;
            this.rewind = options.rewind ?? false;
            this.mass = options.mass ?? 0;
            this.maxAngularVelocity = options.maxAngularVelocity ?? -1;
            this.layer = options.layer ?? 1;
            this.mask = options.mask ?? -1;
            this.group = options.group ?? 0;
            this.force = Vec3.zero;
            this.torque = Vec3.zero;
            this.sleepSpeed = options.sleepSpeed ?? 0.05;
            this.enabled = options.enabled ?? true;
            this.sleeping = options.sleeping ?? true;
            this.lockPositionX = options.lockPositionX ?? false;
            this.lockPositionY = options.lockPositionY ?? false;
            this.lockPositionZ = options.lockPositionZ ?? false;
            this.lockRotationX = options.lockRotationX ?? false;
            this.lockRotationY = options.lockRotationY ?? false;
            this.lockRotationZ = options.lockRotationZ ?? false;
        }
    }

    /** What `new Physics3D.BoxCollider()` takes. */
    export interface BoxColliderOptions {
        /** Full width, height, and depth in meters (not half-extents). */
        readonly size?: Vec3;
        /** Its center, from the entity's position (default `Vec3.zero`). */
        readonly offset?: Vec3;
        /** How it is turned on the entity (default `Quat.identity`). */
        readonly rotation?: Quat;
        /** How heavy it is for its size, in kilograms per cubic meter (default `1000`). Water is 1000. */
        readonly density?: f32;
        /** How much it holds what slides on it (default `0.6`): 0 is ice. */
        readonly friction?: f32;
        /** How much it bounces (default `0`): 0 is not at all, 1 is as high as it fell from. */
        readonly bounce?: f32;
        /** Bodies pass through it, and `Touched` and `Parted` say which are in it (default `false`). */
        readonly trigger?: boolean;
        /** False: nothing collides with it, no query finds it and it adds nothing to its body's weight (default `true`). */
        readonly enabled?: boolean;
    }

    /** A 3D box collider (`Box3D.Box`). */
    export class BoxCollider implements PhysicsComponent<BoxColliderOptions> {
        readonly [PHYSICS_COMPONENT] = "Box3D.Box";
        declare readonly __override?: BoxColliderOptions;
        /** Full width, height, and depth in meters (not half-extents). */
        size: Vec3;
        /** Its center, from the entity's position. */
        offset: Vec3;
        /** How it is turned on the entity. */
        rotation: Quat;
        /** How heavy it is for its size, in kilograms per cubic meter. Water is 1000. */
        density: f32;
        /** How much it holds what slides on it: 0 is ice. */
        friction: f32;
        /** How much it bounces: 0 is not at all, 1 is as high as it fell from. */
        bounce: f32;
        /** Bodies pass through it, and `Touched` and `Parted` say which are in it. */
        trigger: boolean;
        /** False: nothing collides with it, no query finds it and it adds nothing to its body's weight. */
        enabled: boolean;

        constructor(options: BoxColliderOptions = {}) {
            this.size = options.size ?? Vec3.one;
            this.offset = options.offset ?? Vec3.zero;
            this.rotation = options.rotation ?? Quat.identity;
            this.density = options.density ?? 1000;
            this.friction = options.friction ?? 0.6;
            this.bounce = options.bounce ?? 0;
            this.trigger = options.trigger ?? false;
            this.enabled = options.enabled ?? true;
        }
    }

    /** What `new Physics3D.SphereCollider()` takes. */
    export interface SphereColliderOptions {
        /** Radius in meters (default `0.5`). */
        readonly radius?: f32;
        /** Its center, from the entity's position (default `Vec3.zero`). */
        readonly offset?: Vec3;
        /** How heavy it is for its size, in kilograms per cubic meter (default `1000`). Water is 1000. */
        readonly density?: f32;
        /** How much it holds what slides on it (default `0.6`): 0 is ice. */
        readonly friction?: f32;
        /** How much it bounces (default `0`): 0 is not at all, 1 is as high as it fell from. */
        readonly bounce?: f32;
        /** Bodies pass through it, and `Touched` and `Parted` say which are in it (default `false`). */
        readonly trigger?: boolean;
        /** False: nothing collides with it, no query finds it and it adds nothing to its body's weight (default `true`). */
        readonly enabled?: boolean;
    }

    /** A 3D sphere collider (`Box3D.Sphere`). */
    export class SphereCollider implements PhysicsComponent<SphereColliderOptions> {
        readonly [PHYSICS_COMPONENT] = "Box3D.Sphere";
        declare readonly __override?: SphereColliderOptions;
        /** Radius in meters. */
        radius: f32;
        /** Its center, from the entity's position. */
        offset: Vec3;
        /** How heavy it is for its size, in kilograms per cubic meter. Water is 1000. */
        density: f32;
        /** How much it holds what slides on it: 0 is ice. */
        friction: f32;
        /** How much it bounces: 0 is not at all, 1 is as high as it fell from. */
        bounce: f32;
        /** Bodies pass through it, and `Touched` and `Parted` say which are in it. */
        trigger: boolean;
        /** False: nothing collides with it, no query finds it and it adds nothing to its body's weight. */
        enabled: boolean;

        constructor(options: SphereColliderOptions = {}) {
            this.radius = options.radius ?? 0.5;
            this.offset = options.offset ?? Vec3.zero;
            this.density = options.density ?? 1000;
            this.friction = options.friction ?? 0.6;
            this.bounce = options.bounce ?? 0;
            this.trigger = options.trigger ?? false;
            this.enabled = options.enabled ?? true;
        }
    }

    /** What `new Physics3D.CapsuleCollider()` takes. */
    export interface CapsuleColliderOptions {
        /** Radius in meters (default `0.5`). */
        readonly radius?: f32;
        /** Total height in meters, round ends included (default `2`). */
        readonly height?: f32;
        /** Its center, from the entity's position (default `Vec3.zero`). */
        readonly offset?: Vec3;
        /** How it is turned on the entity (default `Quat.identity`). */
        readonly rotation?: Quat;
        /** How heavy it is for its size, in kilograms per cubic meter (default `1000`). Water is 1000. */
        readonly density?: f32;
        /** How much it holds what slides on it (default `0.6`): 0 is ice. */
        readonly friction?: f32;
        /** How much it bounces (default `0`): 0 is not at all, 1 is as high as it fell from. */
        readonly bounce?: f32;
        /** Bodies pass through it, and `Touched` and `Parted` say which are in it (default `false`). */
        readonly trigger?: boolean;
        /** False: nothing collides with it, no query finds it and it adds nothing to its body's weight (default `true`). */
        readonly enabled?: boolean;
    }

    /** A 3D capsule collider (`Box3D.Capsule`), standing along local Y. */
    export class CapsuleCollider implements PhysicsComponent<CapsuleColliderOptions> {
        readonly [PHYSICS_COMPONENT] = "Box3D.Capsule";
        declare readonly __override?: CapsuleColliderOptions;
        /** Radius in meters. */
        radius: f32;
        /** Total height in meters, round ends included. */
        height: f32;
        /** Its center, from the entity's position. */
        offset: Vec3;
        /** How it is turned on the entity. */
        rotation: Quat;
        /** How heavy it is for its size, in kilograms per cubic meter. Water is 1000. */
        density: f32;
        /** How much it holds what slides on it: 0 is ice. */
        friction: f32;
        /** How much it bounces: 0 is not at all, 1 is as high as it fell from. */
        bounce: f32;
        /** Bodies pass through it, and `Touched` and `Parted` say which are in it. */
        trigger: boolean;
        /** False: nothing collides with it, no query finds it and it adds nothing to its body's weight. */
        enabled: boolean;

        constructor(options: CapsuleColliderOptions = {}) {
            this.radius = options.radius ?? 0.5;
            this.height = options.height ?? 2;
            this.offset = options.offset ?? Vec3.zero;
            this.rotation = options.rotation ?? Quat.identity;
            this.density = options.density ?? 1000;
            this.friction = options.friction ?? 0.6;
            this.bounce = options.bounce ?? 0;
            this.trigger = options.trigger ?? false;
            this.enabled = options.enabled ?? true;
        }
    }

    /** What `new Physics3D.HullCollider()` takes. */
    export interface HullColliderOptions {
        /** The points it is wrapped around, like shrink wrap. */
        readonly vertices?: readonly Vec3[];
        /** Its size (default `Vec3.one`): what its points are multiplied by. */
        readonly scale?: Vec3;
        /** Where its points start from, from the entity's position (default `Vec3.zero`). */
        readonly offset?: Vec3;
        /** How it is turned on the entity (default `Quat.identity`). */
        readonly rotation?: Quat;
        /** How heavy it is for its size, in kilograms per cubic meter (default `1000`). Water is 1000. */
        readonly density?: f32;
        /** How much it holds what slides on it (default `0.6`): 0 is ice. */
        readonly friction?: f32;
        /** How much it bounces (default `0`): 0 is not at all, 1 is as high as it fell from. */
        readonly bounce?: f32;
        /** Bodies pass through it, and `Touched` and `Parted` say which are in it (default `false`). */
        readonly trigger?: boolean;
        /** False: nothing collides with it, no query finds it and it adds nothing to its body's weight (default `true`). */
        readonly enabled?: boolean;
    }

    /** A 3D convex hull collider (`Box3D.HullCollider`). */
    export class HullCollider implements PhysicsComponent<HullColliderOptions> {
        readonly [PHYSICS_COMPONENT] = "Box3D.HullCollider";
        declare readonly __override?: HullColliderOptions;
        /** The points it is wrapped around, like shrink wrap. */
        vertices: Vec3[];
        /** Its size: what its points are multiplied by. */
        scale: Vec3;
        /** Where its points start from, from the entity's position. */
        offset: Vec3;
        /** How it is turned on the entity. */
        rotation: Quat;
        /** How heavy it is for its size, in kilograms per cubic meter. Water is 1000. */
        density: f32;
        /** How much it holds what slides on it: 0 is ice. */
        friction: f32;
        /** How much it bounces: 0 is not at all, 1 is as high as it fell from. */
        bounce: f32;
        /** Bodies pass through it, and `Touched` and `Parted` say which are in it. */
        trigger: boolean;
        /** False: nothing collides with it, no query finds it and it adds nothing to its body's weight. */
        enabled: boolean;

        constructor(options: HullColliderOptions = {}) {
            this.vertices = [...(options.vertices ?? [])];
            this.scale = options.scale ?? Vec3.one;
            this.offset = options.offset ?? Vec3.zero;
            this.rotation = options.rotation ?? Quat.identity;
            this.density = options.density ?? 1000;
            this.friction = options.friction ?? 0.6;
            this.bounce = options.bounce ?? 0;
            this.trigger = options.trigger ?? false;
            this.enabled = options.enabled ?? true;
        }
    }

    /** What `new Physics3D.MeshCollider()` takes. */
    export interface MeshColliderOptions {
        /** The points of the mesh. */
        readonly vertices?: readonly Vec3[];
        /** The triangles, as three indices into `vertices` each. */
        readonly indices?: readonly i32[];
        /** Its size (default `Vec3.one`): what its points are multiplied by. */
        readonly scale?: Vec3;
        /** Where its points start from, from the entity's position (default `Vec3.zero`). */
        readonly offset?: Vec3;
        /** How it is turned on the entity (default `Quat.identity`). */
        readonly rotation?: Quat;
        /** How much it holds what slides on it (default `0.6`): 0 is ice. */
        readonly friction?: f32;
        /** How much it bounces (default `0`): 0 is not at all, 1 is as high as it fell from. */
        readonly bounce?: f32;
        /** False: nothing collides with it, no query finds it and it adds nothing to its body's weight (default `true`). */
        readonly enabled?: boolean;
    }

    /** A 3D static triangle mesh collider (`Box3D.MeshCollider`). */
    export class MeshCollider implements PhysicsComponent<MeshColliderOptions> {
        readonly [PHYSICS_COMPONENT] = "Box3D.MeshCollider";
        declare readonly __override?: MeshColliderOptions;
        /** The points of the mesh. */
        vertices: Vec3[];
        /** The triangles, as three indices into `vertices` each. */
        indices: i32[];
        /** Its size: what its points are multiplied by. */
        scale: Vec3;
        /** Where its points start from, from the entity's position. */
        offset: Vec3;
        /** How it is turned on the entity. */
        rotation: Quat;
        /** How much it holds what slides on it: 0 is ice. */
        friction: f32;
        /** How much it bounces: 0 is not at all, 1 is as high as it fell from. */
        bounce: f32;
        /** False: nothing collides with it, no query finds it and it adds nothing to its body's weight. */
        enabled: boolean;

        constructor(options: MeshColliderOptions = {}) {
            this.vertices = [...(options.vertices ?? [])];
            this.indices = [...(options.indices ?? [])];
            this.scale = options.scale ?? Vec3.one;
            this.offset = options.offset ?? Vec3.zero;
            this.rotation = options.rotation ?? Quat.identity;
            this.friction = options.friction ?? 0.6;
            this.bounce = options.bounce ?? 0;
            this.enabled = options.enabled ?? true;
        }
    }

    /** What `new Physics3D.CharacterController()` takes. */
    export interface CharacterControllerOptions {
        /** Capsule radius in meters (default `0.5`). */
        readonly radius?: f32;
        /** Total capsule height in meters (default `2`). */
        readonly height?: f32;
        /** Capsule offset relative to the entity's position (default `Vec3.zero`). */
        readonly offset?: Vec3;
        /** Maximum walkable slope angle in degrees (default `45`). */
        readonly slopeLimit?: f32;
        /** Maximum step height climbed automatically in meters (default `0.3`). */
        readonly stepOffset?: f32;
        /** Distance kept from surfaces in meters (default `0.08`). */
        readonly skinWidth?: f32;
        /** Motions shorter than this, in meters, are ignored (default `0.001`). */
        readonly minMoveDistance?: f32;
        /** When off, `move` and `simpleMove` do nothing and nothing collides with it (default `true`). */
        readonly enabled?: boolean;
        /** When off, other bodies pass through it, but its own moves still collide (default `true`). */
        readonly detectCollisions?: boolean;
    }

    /** A 3D kinematic character controller (`Box3D.CharacterController` + kinematic `Box3D.Body` + `Box3D.Capsule`). */
    export class CharacterController implements PhysicsComponent<CharacterControllerOptions> {
        readonly [PHYSICS_COMPONENT] = "Box3D.CharacterController";
        declare readonly __override?: CharacterControllerOptions;
        /** Radius in meters. */
        radius: f32;
        /** Total height in meters, round ends included. */
        height: f32;
        /** Its capsule's center, from the entity's position. */
        offset: Vec3;
        /** Maximum walkable slope angle in degrees. */
        slopeLimit: f32;
        /** Maximum step height climbed automatically in meters. */
        stepOffset: f32;
        /** Distance kept from surfaces in meters. */
        skinWidth: f32;
        /** Motions shorter than this, in meters, are ignored. */
        minMoveDistance: f32;
        /** How fast the last `move` or `simpleMove` moved it, in meters/second. */
        readonly velocity: Vec3;
        /** What the last move touched, as bits: 1 at its sides, 2 above, 4 below. */
        readonly collisionFlags: i32;
        /** When off, `move` and `simpleMove` do nothing and nothing collides with it. */
        enabled: boolean;
        /** When off, other bodies pass through it, but its own moves still collide. */
        detectCollisions: boolean;

        constructor(options: CharacterControllerOptions = {}) {
            this.radius = options.radius ?? 0.5;
            this.height = options.height ?? 2;
            this.offset = options.offset ?? Vec3.zero;
            this.slopeLimit = options.slopeLimit ?? 45;
            this.stepOffset = options.stepOffset ?? 0.3;
            this.skinWidth = options.skinWidth ?? 0.08;
            this.minMoveDistance = options.minMoveDistance ?? 0.001;
            this.velocity = Vec3.zero;
            this.collisionFlags = 0;
            this.enabled = options.enabled ?? true;
            this.detectCollisions = options.detectCollisions ?? true;
        }

        /** True when the last `move` or `simpleMove` touched ground below. */
        get isGrounded(): boolean {
            return (this.collisionFlags & 4) !== 0;
        }

        /** Moves by `motion` meters this tick, sliding and climbing steps. Returns collision flags: 1 sides, 2 above, 4 below. Only in simulated code. */
        move(_motion: Vec3): i32 {
            throw simulatedOnly("Physics3D.CharacterController.move(...)");
        }

        /** Moves horizontally at `speed` (m/s) with gravity; in the air at the speed it was last given on the ground. Returns whether it's on the ground. Only in simulated code. */
        simpleMove(_speed: Vec3): boolean {
            throw simulatedOnly("Physics3D.CharacterController.simpleMove(...)");
        }
    }

    /**
     * How a tire grips along one direction, by how fast it slides (Unity's WheelFrictionCurve): from zero up to
     * `extremumValue` at `extremumSlip`, then down to `asymptoteValue` at `asymptoteSlip` and beyond.
     */
    export interface WheelFrictionCurve {
        /** Slide at the curve's top, in meters/second for a wheel that slides. */
        extremumSlip: f32;
        /** Grip at the curve's top. */
        extremumValue: f32;
        /** Slide from which on the grip stays the same. */
        asymptoteSlip: f32;
        /** Grip of a wheel that slides that much or more. */
        asymptoteValue: f32;
        /** How much of the curve's grip the tire has: `0` slides freely (ice), `2` holds twice as hard. */
        stiffness: f32;
    }

    /** A wheel's suspension spring (Unity's JointSpring). */
    export interface WheelSpring {
        /** Force per meter of compression, in newtons/meter. */
        spring: f32;
        /** Force per meter/second of compression, in newton seconds/meter. */
        damper: f32;
        /** Where the wheel rests along `suspensionDistance`: `0` at its bottom, `1` at its top. */
        targetPosition: f32;
    }

    /** Where a wheel is in the world, for something placed by hand: `wheel.worldPose()`. */
    export interface WheelPose {
        /** Its middle in the world. */
        position: Vec3;
        /** How it is turned in the world, its steering and its roll included. */
        rotation: Quat;
    }

    /** What a wheel stands on, as the last step left it: `wheel.groundHit()`. */
    export interface WheelHit {
        /** The object it stands on. */
        readonly entity: Simulated | null;
        /** Where the object has several colliders, the one it stands on. */
        readonly part: Simulated | null;
        /** Where it stands, in the world. */
        readonly point: Vec3;
        /** The way the ground faces there. */
        readonly normal: Vec3;
        /** The way the wheel rolls, along the ground. */
        readonly forwardDir: Vec3;
        /** The way out of the wheel's side, along the ground. */
        readonly sidewaysDir: Vec3;
        /** How hard the wheel is pressed on the ground, in newtons. */
        readonly force: f32;
        /** How it slides along `forwardDir`: a wheel that spins or locks. */
        readonly forwardSlip: f32;
        /** How it slides along `sidewaysDir`: a car that drifts. */
        readonly sidewaysSlip: f32;
    }

    /** What `new Physics3D.WheelCollider()` takes. */
    export interface WheelColliderOptions {
        /** Top of the suspension from the entity's position, where the wheel is at its highest (default `Vec3.zero`). */
        readonly center?: Vec3;
        /** Turns the wheel and its suspension on the car (default `Quat.identity`): forward is +Z, up is +Y. */
        readonly rotation?: Quat;
        /** Radius in meters (default `0.5`). */
        readonly radius?: f32;
        /**
         * The child of the entity's model that this wheel moves, by its name: it rides the suspension, steers and spins
         * on this machine, blended between ticks. Needs `models()` of `@purrnet/three`.
         */
        readonly mesh?: string;
        /** Mass in kilograms (default `20`): how hard the wheel is to spin. The car weighs what its Body weighs. */
        readonly mass?: f32;
        /** How fast a wheel left alone stops spinning (default `0.25`). */
        readonly wheelDampingRate?: f32;
        /** How far the wheel travels down from `center`, in meters (default `0.3`). */
        readonly suspensionDistance?: f32;
        /** The suspension's spring (default `{ spring: 35000, damper: 4500, targetPosition: 0.5 }`); what's left out keeps its default. */
        readonly suspensionSpring?: Partial<WheelSpring>;
        /** Height over the wheel's bottom at which the tire's forces push the car, in meters (default `0`). */
        readonly forceAppPointDistance?: f32;
        /** Grip along the wheel's roll (default `{ extremumSlip: 0.4, extremumValue: 1, asymptoteSlip: 0.8, asymptoteValue: 0.5, stiffness: 1 }`). */
        readonly forwardFriction?: Partial<WheelFrictionCurve>;
        /** Grip to the wheel's side (default `{ extremumSlip: 0.2, extremumValue: 1, asymptoteSlip: 0.5, asymptoteValue: 0.75, stiffness: 1 }`). */
        readonly sidewaysFriction?: Partial<WheelFrictionCurve>;
        /** The suspension never pushes the wheel down faster than its spring can (default `false`). */
        readonly suspensionExpansionLimited?: boolean;
        /** Torque that drives the wheel, in newton meters (default `0`). */
        readonly motorTorque?: f32;
        /** Torque that brakes the wheel, in newton meters (default `0`). */
        readonly brakeTorque?: f32;
        /** Steering in degrees about the wheel's up (default `0`). Positive turns it to +x, the left of a car that faces +z. */
        readonly steerAngle?: f32;
        /** When off, the wheel holds nothing up and pushes nothing (default `true`). */
        readonly enabled?: boolean;
        /** The wheel's layer bits (default: the Body's `layer`). */
        readonly layer?: i32;
        /** Layer bits the wheel stands on (default: the Body's `mask`). */
        readonly mask?: i32;
        /** Mass the suspension holds up, in kilograms (default: the wheel's share of the Body's). */
        readonly sprungMass?: f32;
        /** How fast it spins, in degrees/second (default `0`). */
        readonly rotationSpeed?: f32;
    }

    /**
     * A wheel of a car (Unity's WheelCollider): a suspension and a tire, on the Body of the entity it is part of. Name each
     * one in `defineEntity`, and ask for it by that name: `@simulate drive(frontLeft: Physics3D.WheelCollider)`.
     */
    export class WheelCollider implements PhysicsComponent<Omit<WheelColliderOptions, "mesh">> {
        readonly [PHYSICS_COMPONENT] = "Box3D.Wheel";
        declare readonly __override?: Omit<WheelColliderOptions, "mesh">;
        /** Top of the suspension from the entity's position, where the wheel is at its highest. */
        center: Vec3;
        /** Turns the wheel and its suspension on the car: forward is +Z, up is +Y. */
        rotation: Quat;
        /** Radius in meters. */
        radius: f32;
        /** The child of the model it moves. The page's: simulated code can't use it. */
        readonly mesh: string | undefined;
        /** Mass in kilograms: how hard the wheel is to spin. The car weighs what its Body weighs. */
        mass: f32;
        /** How fast a wheel left alone stops spinning. */
        wheelDampingRate: f32;
        /** How far the wheel travels down from `center`, in meters. */
        suspensionDistance: f32;
        /** The suspension's spring. */
        suspensionSpring: WheelSpring;
        /** Height over the wheel's bottom at which the tire's forces push the car, in meters. */
        forceAppPointDistance: f32;
        /** Grip along the wheel's roll. */
        forwardFriction: WheelFrictionCurve;
        /** Grip to the wheel's side. */
        sidewaysFriction: WheelFrictionCurve;
        /** The suspension never pushes the wheel down faster than its spring can. */
        suspensionExpansionLimited: boolean;
        /** Torque that drives the wheel, in newton meters. Stays until it's set again. */
        motorTorque: f32;
        /** Torque that brakes the wheel, in newton meters. Stays until it's set again. */
        brakeTorque: f32;
        /** Steering in degrees about the wheel's up. Positive turns it to +x, the left of a car that faces +z. */
        steerAngle: f32;
        /** When off, the wheel holds nothing up and pushes nothing. */
        enabled: boolean;
        /** The wheel's layer bits. */
        layer: i32;
        /** Layer bits the wheel stands on. */
        mask: i32;
        /** Mass the suspension holds up, in kilograms: the wheel's share of the Body's, or what it was set to. */
        sprungMass: f32;
        /** How fast it spins, in degrees/second. */
        rotationSpeed: f32;
        /** Turns a minute, as the last step left them. Set `rotationSpeed` to change it. */
        readonly rpm: f32;
        /** Whether it stood on something in the last step. */
        readonly isGrounded: boolean;

        constructor(options: WheelColliderOptions = {}) {
            this.center = options.center ?? Vec3.zero;
            this.rotation = options.rotation ?? Quat.identity;
            this.radius = options.radius ?? 0.5;
            this.mesh = options.mesh;
            this.mass = options.mass ?? 20;
            this.wheelDampingRate = options.wheelDampingRate ?? 0.25;
            this.suspensionDistance = options.suspensionDistance ?? 0.3;
            this.suspensionSpring = { spring: 35000, damper: 4500, targetPosition: 0.5, ...options.suspensionSpring };
            this.forceAppPointDistance = options.forceAppPointDistance ?? 0;
            this.forwardFriction = {
                extremumSlip: 0.4, extremumValue: 1, asymptoteSlip: 0.8, asymptoteValue: 0.5, stiffness: 1, ...options.forwardFriction,
            };
            this.sidewaysFriction = {
                extremumSlip: 0.2, extremumValue: 1, asymptoteSlip: 0.5, asymptoteValue: 0.75, stiffness: 1, ...options.sidewaysFriction,
            };
            this.suspensionExpansionLimited = options.suspensionExpansionLimited ?? false;
            this.motorTorque = options.motorTorque ?? 0;
            this.brakeTorque = options.brakeTorque ?? 0;
            this.steerAngle = options.steerAngle ?? 0;
            this.enabled = options.enabled ?? true;
            this.layer = options.layer ?? 1;
            this.mask = options.mask ?? -1;
            this.sprungMass = options.sprungMass ?? 0;
            this.rotationSpeed = options.rotationSpeed ?? 0;
            this.rpm = this.rotationSpeed / 6;
            this.isGrounded = false;
        }

        /** What the wheel stands on, as the last step left it: null in the air. */
        groundHit(): WheelHit | null {
            throw this.unbound("groundHit()");
        }

        /** Where the wheel is now, steered and spun, for something placed by hand. `mesh` needs no code. */
        worldPose(): WheelPose {
            throw this.unbound("worldPose()");
        }

        /** Steps the car's wheels `below` times a tick under `speed` meters/second, and `above` times over it. Only in simulated code. */
        configureVehicleSubsteps(_speed: f32, _below: i32, _above: i32): void {
            throw simulatedOnly("Physics3D.WheelCollider.configureVehicleSubsteps(...)");
        }

        /** Gives the wheel its share of the Body's mass again, after `sprungMass` was set. Only in simulated code. */
        resetSprungMasses(): void {
            throw simulatedOnly("Physics3D.WheelCollider.resetSprungMasses()");
        }

        /** On the page, only a car's wheel (`car.frontLeft`, a view's parameter) is somewhere: this one is a definition. */
        private unbound(what: string): PurrError {
            return new PurrError("PWB0015", `This wheel is defineEntity's description of one, which is nowhere, so ${what} has no answer. ` +
                "Ask a car's own: car.frontLeft." + what);
        }
    }

    /** Which of a car's wheels its engine turns. */
    export type CarDrive = "rear" | "front" | "all";

    /** What `new Physics3D.Car()` takes. */
    export interface CarOptions {
        /** Throttle from the start: 1 forward, -1 backward (default `0`). */
        readonly throttle?: f32;
        /** Steering from the start, -1 to 1 (default `0`). */
        readonly steer?: f32;
        /** Brake from the start, 0 to 1 (default `0`). */
        readonly brake?: f32;
        /** Handbrake from the start (default `false`). */
        readonly handbrake?: boolean;
        /** Which wheels the engine turns (default `"rear"`). */
        readonly drive?: CarDrive;
        /** Top speed in meters/second (default `40`, which is 144 km/h). */
        readonly topSpeed?: f32;
        /** Top speed backward, in meters/second (default `10`). */
        readonly reverseSpeed?: f32;
        /** How much speed it gains each second, in meters/second (default `6`). The tires still have to hold. */
        readonly acceleration?: f32;
        /** How much speed full brakes take each second, in meters/second (default `9`). */
        readonly brakeForce?: f32;
        /** How far the front wheels turn standing still, in degrees (default `35`). */
        readonly steerAngle?: f32;
        /** How far the front wheels turn at top speed, in degrees (default `8`). */
        readonly steerAngleAtTopSpeed?: f32;
        /** How quickly they turn there, in degrees/second (default `120`). */
        readonly steerSpeed?: f32;
        /** How much the car resists leaning in a turn (default `0.5`). `0` leaves it to the springs. */
        readonly antiRoll?: f32;
        /** What presses the car on the road at top speed (default `0.3`). `1` is its own weight again. */
        readonly downforce?: f32;
    }

    /**
     * Drives a car by its pedals: it sets the motor, the brake and the angle of every `WheelCollider` of its entity, each
     * tick. Put one beside the Body and the wheels in `defineEntity`, and ask for it: `@simulate drive(car: Physics3D.Car)`.
     */
    export class Car implements PhysicsComponent<CarOptions> {
        readonly [PHYSICS_COMPONENT] = "Box3D.Car";
        declare readonly __override?: CarOptions;
        /** 1 forward, -1 backward. Against the way the car goes it brakes first. Stays until it's set again. */
        throttle: f32;
        /** 1 turns the front wheels all the way to +x, the left of a car that faces +z, and -1 to its right: a wheel's `steerAngle` the same. */
        steer: f32;
        /** 0 to 1. */
        brake: f32;
        /** Locks the rear wheels, so the tail slides out. */
        handbrake: boolean;
        /** Which wheels the motor turns. */
        drive: CarDrive;
        /** Top speed forward, in meters/second. */
        topSpeed: f32;
        /** Top speed backward, in meters/second. */
        reverseSpeed: f32;
        /** How much speed it gains each second, in meters/second. The tires still have to hold. */
        acceleration: f32;
        /** How much speed full brakes take each second, in meters/second. */
        brakeForce: f32;
        /** How far the front wheels turn standing still, in degrees. */
        steerAngle: f32;
        /** How far the front wheels turn at top speed, in degrees. */
        steerAngleAtTopSpeed: f32;
        /** How quickly they turn there, in degrees/second. */
        steerSpeed: f32;
        /** How much the car resists leaning in a turn. `0` leaves it to the springs. */
        antiRoll: f32;
        /** What presses the car on the road at top speed. `1` is its own weight again. */
        downforce: f32;
        /** How fast it goes forward, in meters/second, as the last step left it. Below 0 is backward. */
        readonly speed: f32;

        constructor(options: CarOptions = {}) {
            this.throttle = options.throttle ?? 0;
            this.steer = options.steer ?? 0;
            this.brake = options.brake ?? 0;
            this.handbrake = options.handbrake ?? false;
            this.drive = options.drive ?? "rear";
            this.topSpeed = options.topSpeed ?? 40;
            this.reverseSpeed = options.reverseSpeed ?? 10;
            this.acceleration = options.acceleration ?? 6;
            this.brakeForce = options.brakeForce ?? 9;
            this.steerAngle = options.steerAngle ?? 35;
            this.steerAngleAtTopSpeed = options.steerAngleAtTopSpeed ?? 8;
            this.steerSpeed = options.steerSpeed ?? 120;
            this.antiRoll = options.antiRoll ?? 0.5;
            this.downforce = options.downforce ?? 0.3;
            this.speed = 0;
        }
    }

    /** Shapes supported by 3D `cast`, `castAll` and `overlap` queries. */
    export type CastShape = BoxCollider | SphereCollider | CapsuleCollider;

    /** Two 3D bodies started touching (or entered a trigger). Heard with `@on(Physics3D.Touched)`. */
    export class Touched {
        /** The other entity, or `null` if it is gone. */
        declare readonly other: Simulated | null;
        /** Which of this entity's colliders touched, where it has several. */
        declare readonly part: Simulated | null;
        /** Which of the other's colliders touched, where it has several. */
        declare readonly otherPart: Simulated | null;
        /** Whether one of the two is a trigger. */
        declare readonly trigger: boolean;
    }

    /** Two 3D bodies stopped touching (or left a trigger). Heard with `@on(Physics3D.Parted)`. */
    export class Parted {
        /** The other entity, or `null` if it is gone. */
        declare readonly other: Simulated | null;
        /** Which of this entity's colliders touched, where it has several. */
        declare readonly part: Simulated | null;
        /** Which of the other's colliders touched, where it has several. */
        declare readonly otherPart: Simulated | null;
        /** Whether one of the two is a trigger. */
        declare readonly trigger: boolean;
    }

    /** Two 3D bodies collided faster than `Physics3D.hitSpeed`. Heard with `@on(Physics3D.Hit)`. */
    export class Hit {
        /** The other entity, or `null` if it is gone. */
        declare readonly other: Simulated | null;
        /** Where they met, in the world. */
        declare readonly point: Vec3;
        /** The way this entity was pushed: from the other towards it. */
        declare readonly normal: Vec3;
        /** How fast they came together, in meters/second. */
        declare readonly speed: f32;
    }

    /** A breakable 3D joint broke, told to both bodies it held. Heard with `@on(Physics3D.JointBroke)`. */
    export class JointBroke {
        /** The joint that broke. */
        declare readonly joint: Simulated | null;
        /** The entity it was joined to. */
        declare readonly other: Simulated | null;
        /** The force it broke at, in newtons. */
        declare readonly force: Vec3;
        /** The torque it broke at, in newton meters. */
        declare readonly torque: Vec3;
    }

    /** Result of a 3D raycast or shape cast (`Box3D.RayHit`). */
    export interface RayHit {
        /** The entity that was hit. */
        readonly entity: Simulated | null;
        /** Which of its colliders was hit, where it has several. */
        readonly part: Simulated | null;
        /** Where it was hit, in the world. */
        readonly point: Vec3;
        /** The way the surface faces there. */
        readonly normal: Vec3;
        /** How far along the way it was hit: 0 is at the start, 1 at the end. */
        readonly fraction: f32;
    }

    /** What a raycast may hit. */
    export interface QueryOptions {
        /** An entity to pass through, like the one that shoots. */
        readonly ignore?: EntityTarget | null;
        /** Also hit triggers (default `false`). */
        readonly includeSensors?: boolean;
        /** The layers the query is on, which a body's `mask` must have one of (default `-1`: a body's `mask` isn't asked). */
        readonly category?: i32;
        /** Body `layer` bits this query can hit (default `-1`, all layers). */
        readonly mask?: i32;
        /** Test against where colliders were on the owning player's screen. Needs `purr({ maxRewind })`. */
        readonly rewind?: boolean;
    }

    /** What a shape that is cast may hit, and how it is turned. */
    export interface CastOptions extends QueryOptions {
        /** How the shape is turned. */
        readonly rotation?: Quat;
        /** Also hit what the shape overlaps where it starts (default `true`). */
        readonly includeStart?: boolean;
    }

    /** Where a body is swept from, and what it may hit. */
    export interface SweepOptions {
        /** Where the body starts: where it is, if left out. */
        readonly from?: Vec3;
        /** How the body is turned: as it is, if left out. */
        readonly rotation?: Quat;
        /** Also hit triggers (default `false`). */
        readonly includeSensors?: boolean;
        /** Also hit what the body overlaps or touches where it starts, with a `fraction` of 0 and no normal. */
        readonly includeStart?: boolean;
        /** With `category` or `mask`, every shape uses this filter in place of its own layers. */
        readonly category?: i32;
        /** Body `layer` bits this sweep can hit. */
        readonly mask?: i32;
    }

    /** How the shape is turned, and what it may find. */
    export interface OverlapOptions {
        /** How the shape is turned. */
        readonly rotation?: Quat;
        /** Also hit triggers (default `false`). */
        readonly includeSensors?: boolean;
        /** The layers the query is on, which a body's `mask` must have one of (default `-1`: a body's `mask` isn't asked). */
        readonly category?: i32;
        /** Body `layer` bits this query can hit (default `-1`, all layers). */
        readonly mask?: i32;
        /** Test against where colliders were on the owning player's screen. Needs `purr({ maxRewind })`. */
        readonly rewind?: boolean;
    }

    /** Casts a 3D ray from `from` to `to`, returning the first hit or `null`. Only in simulated code. */
    export function raycast(_from: Vec3, _to: Vec3, _options?: QueryOptions): RayHit | null {
        throw simulatedOnly("Physics3D.raycast(...)");
    }

    /** Casts a 3D ray from `from` to `to`, returning all hits nearest-first. Only in simulated code. */
    export function raycastAll(_from: Vec3, _to: Vec3, _options?: QueryOptions): RayHit[] {
        throw simulatedOnly("Physics3D.raycastAll(...)");
    }

    /** Sweeps a 3D shape from `from` to `to`, returning the first hit or `null`. Only in simulated code. */
    export function cast(_shape: CastShape, _from: Vec3, _to: Vec3, _options?: CastOptions): RayHit | null {
        throw simulatedOnly("Physics3D.cast(...)");
    }

    /** Sweeps a 3D shape from `from` to `to`, returning all hits nearest-first. Only in simulated code. */
    export function castAll(_shape: CastShape, _from: Vec3, _to: Vec3, _options?: CastOptions): RayHit[] {
        throw simulatedOnly("Physics3D.castAll(...)");
    }

    /**
     * What a body would hit if it moved along `way`, without moving it: the first hit or `null`. Every collider of the body
     * is swept and hits what it collides with. What the body overlaps or touches at the start is skipped. Only in simulated code.
     */
    export function sweep(_body: EntityTarget, _way: Vec3, _options?: SweepOptions): RayHit | null {
        throw simulatedOnly("Physics3D.sweep(...)");
    }

    /** What a body would hit if it moved along `way`, without moving it: all hits, nearest-first, one for each of the body's colliders that hits. Only in simulated code. */
    export function sweepAll(_body: EntityTarget, _way: Vec3, _options?: SweepOptions): RayHit[] {
        throw simulatedOnly("Physics3D.sweepAll(...)");
    }

    /** Returns every entity whose body overlaps `shape` at `at`. Only in simulated code. */
    export function overlap(_shape: CastShape, _at: Vec3, _options?: OverlapOptions): Simulated[] {
        throw simulatedOnly("Physics3D.overlap(...)");
    }

    /** Returns every entity currently inside `sensor`'s sensor shapes. Only in simulated code. */
    export function inside(_sensor: EntityTarget): Simulated[] {
        throw simulatedOnly("Physics3D.inside(...)");
    }

    /** What every joint takes. */
    export interface JointOptions {
        /** Where the joint holds `a`, in that body's own space (default `Vec3.zero`). */
        readonly anchorA?: Vec3;
        /** Where the joint holds `b`, in that body's own space (default `Vec3.zero`). */
        readonly anchorB?: Vec3;
        /**
         * How the joint is turned on `a` (default `Quat.identity`): a hinge turns around its z, and a slider slides
         * along its x.
         */
        readonly rotationA?: Quat;
        /**
         * How the joint is turned on `b` (default `Quat.identity`): a hinge turns around its z, and a slider slides
         * along its x.
         */
        readonly rotationB?: Quat;
        /** How stiffly the joint holds, in hertz (default `60`). Rarely needs a change. */
        readonly constraintHertz?: f32;
        /** How quickly the joint settles after a pull (default `2`). Rarely needs a change. */
        readonly constraintDampingRatio?: f32;
        /** Off, the joint holds nothing (default `true`). */
        readonly enabled?: boolean;
        /** Whether the two bodies collide with each other (default `false`). */
        readonly collideConnected?: boolean;
        /** Force in N that breaks the joint and fires `@on(Physics3D.JointBroke)`. 0 means unbreakable. */
        readonly breakForce?: f32;
        /** Torque in N·m that breaks the joint and fires `@on(Physics3D.JointBroke)`. 0 means unbreakable. */
        readonly breakTorque?: f32;
    }

    /** What `distanceJoint` takes. */
    export interface DistanceJointOptions extends JointOptions {
        /** How far apart the two anchors are kept, in meters (default `1`). */
        readonly length?: f32;
        /**
         * The most the spring pulls the bodies together with, in newtons, as a number below 0. No limit if left out.
         */
        readonly lowerSpringForce?: f32;
        /** The most the spring pushes the bodies apart with, in newtons. No limit if left out. */
        readonly upperSpringForce?: f32;
        /** How stiff the spring is, in hertz (default `0`). Turns the spring on unless `enableSpring` is `false`. */
        readonly hertz?: f32;
        /** How quickly the spring stops swinging (default `0`): 0 is never, 1 is without swinging back. */
        readonly dampingRatio?: f32;
        /** The nearest the anchors may come, in meters, with `enableLimit` (default `0`). */
        readonly minLength?: f32;
        /** The farthest the anchors may go, in meters, with `enableLimit`. No limit if left out. */
        readonly maxLength?: f32;
        /** The most the motor pushes with, in newtons (default `0`). */
        readonly maxMotorForce?: f32;
        /** How fast the motor moves the anchors apart, in meters/second (default `0`). */
        readonly motorSpeed?: f32;
        /** Turns the spring on. Default: `true` when `hertz` is set. */
        readonly enableSpring?: boolean;
        /** Turns the limits on (default `false`). */
        readonly enableLimit?: boolean;
        /** Turns the motor on (default `false`). */
        readonly enableMotor?: boolean;
    }

    /** What `hingeJoint` takes. */
    export interface HingeJointOptions extends JointOptions {
        /** The angle the spring turns to, in radians (default `0`). */
        readonly targetAngle?: f32;
        /** How stiff the spring is, in hertz (default `0`). Turns the spring on unless `enableSpring` is `false`. */
        readonly hertz?: f32;
        /** How quickly the spring stops swinging (default `0`): 0 is never, 1 is without swinging back. */
        readonly dampingRatio?: f32;
        /** The lowest angle, in radians, with `enableLimit` (default `0`). */
        readonly lowerAngle?: f32;
        /** The highest angle, in radians, with `enableLimit` (default `0`). */
        readonly upperAngle?: f32;
        /** The most the motor turns with, in newton meters (default `0`). */
        readonly maxMotorTorque?: f32;
        /** How fast the motor turns `b`, in radians/second (default `0`). */
        readonly motorSpeed?: f32;
        /** Turns the spring on. Default: `true` when `hertz` is set. */
        readonly enableSpring?: boolean;
        /** Turns the limits on (default `false`). */
        readonly enableLimit?: boolean;
        /** Turns the motor on (default `false`). */
        readonly enableMotor?: boolean;
    }

    /** What `sliderJoint` takes. */
    export interface SliderJointOptions extends JointOptions {
        /** How stiff the spring is, in hertz (default `0`). Turns the spring on unless `enableSpring` is `false`. */
        readonly hertz?: f32;
        /** How quickly the spring stops swinging (default `0`): 0 is never, 1 is without swinging back. */
        readonly dampingRatio?: f32;
        /** Where along its way the spring moves `b` to, in meters (default `0`). */
        readonly targetTranslation?: f32;
        /** The farthest back `b` may slide, in meters, with `enableLimit` (default `0`). */
        readonly lowerTranslation?: f32;
        /** The farthest on `b` may slide, in meters, with `enableLimit` (default `0`). */
        readonly upperTranslation?: f32;
        /** The most the motor pushes with, in newtons (default `0`). */
        readonly maxMotorForce?: f32;
        /** How fast the motor slides `b` along, in meters/second (default `0`). */
        readonly motorSpeed?: f32;
        /** Turns the spring on. Default: `true` when `hertz` is set. */
        readonly enableSpring?: boolean;
        /** Turns the limits on (default `false`). */
        readonly enableLimit?: boolean;
        /** Turns the motor on (default `false`). */
        readonly enableMotor?: boolean;
    }

    /** What `ballJoint` takes. */
    export interface BallJointOptions extends JointOptions {
        /** How stiff the spring is, in hertz (default `0`). Turns the spring on unless `enableSpring` is `false`. */
        readonly hertz?: f32;
        /** How quickly the spring stops swinging (default `0`): 0 is never, 1 is without swinging back. */
        readonly dampingRatio?: f32;
        /** The rotation the spring turns `b` to, seen from `a` (default `Quat.identity`). */
        readonly targetRotation?: Quat;
        /** How far `b` may lean away from the joint's z, in radians, with `enableConeLimit` (default `0`). */
        readonly coneAngle?: f32;
        /**
         * How far `b` may twist around the joint's z one way, in radians and below 0, with `enableTwistLimit` (default
         * `0`).
         */
        readonly lowerTwistAngle?: f32;
        /**
         * How far `b` may twist around the joint's z the other way, in radians, with `enableTwistLimit` (default `0`).
         */
        readonly upperTwistAngle?: f32;
        /** The most the motor turns with, in newton meters (default `0`). */
        readonly maxMotorTorque?: f32;
        /**
         * How fast the motor turns `b` against `a` around each axis of the world, in radians/second (default
         * `Vec3.zero`).
         */
        readonly motorVelocity?: Vec3;
        /** Turns the spring on. Default: `true` when `hertz` is set. */
        readonly enableSpring?: boolean;
        /** Turns the limit on leaning on (default `false`). */
        readonly enableConeLimit?: boolean;
        /** Turns the limits on twisting on (default `false`). */
        readonly enableTwistLimit?: boolean;
        /** Turns the motor on (default `false`). */
        readonly enableMotor?: boolean;
    }

    /** What `fixedJoint` takes. */
    export interface FixedJointOptions extends JointOptions {
        /** How stiffly it holds the two in place, in hertz (default `0`): 0 is as stiffly as it can. */
        readonly linearHertz?: f32;
        /** How stiffly it keeps the two from turning, in hertz (default `0`): 0 is as stiffly as it can. */
        readonly angularHertz?: f32;
        /** How quickly it settles after a push (default `0`): 1 is without swinging back. */
        readonly linearDampingRatio?: f32;
        /** How quickly it settles after a turn (default `0`): 1 is without swinging back. */
        readonly angularDampingRatio?: f32;
    }

    /** What `wheelJoint` takes. */
    export interface WheelJointOptions extends JointOptions {
        /** How stiff the suspension is, in hertz (default `1`). */
        readonly suspensionHertz?: f32;
        /** How quickly the suspension stops swinging (default `0.7`): 0 is never, 1 is without swinging back. */
        readonly suspensionDampingRatio?: f32;
        /** The lowest the wheel may go, in meters, with `enableSuspensionLimit` (default `0`). */
        readonly lowerSuspensionLimit?: f32;
        /** The highest the wheel may go, in meters, with `enableSuspensionLimit` (default `0`). */
        readonly upperSuspensionLimit?: f32;
        /** The most the motor turns the wheel with, in newton meters (default `0`). */
        readonly maxSpinTorque?: f32;
        /** How fast the motor turns the wheel, in radians/second (default `0`). */
        readonly spinSpeed?: f32;
        /** How stiffly the wheel is held to its steering angle, in hertz (default `1`). */
        readonly steeringHertz?: f32;
        /** How quickly the steering stops swinging (default `0.7`): 0 is never, 1 is without swinging back. */
        readonly steeringDampingRatio?: f32;
        /** The angle the wheel is steered to, in radians, with `enableSteering` (default `0`). */
        readonly targetSteeringAngle?: f32;
        /** The most the steering turns the wheel with, in newton meters (default `0`). */
        readonly maxSteeringTorque?: f32;
        /** The lowest steering angle, in radians, with `enableSteeringLimit` (default `0`). */
        readonly lowerSteeringLimit?: f32;
        /** The highest steering angle, in radians, with `enableSteeringLimit` (default `0`). */
        readonly upperSteeringLimit?: f32;
        /** Turns the suspension on (default `true`). */
        readonly enableSuspensionSpring?: boolean;
        /** Turns the limits of the suspension on (default `false`). */
        readonly enableSuspensionLimit?: boolean;
        /** Turns the motor on (default `false`). */
        readonly enableSpinMotor?: boolean;
        /** Lets the wheel steer (default `false`). Otherwise it always points forward. */
        readonly enableSteering?: boolean;
        /** Turns the limits of the steering on (default `false`). */
        readonly enableSteeringLimit?: boolean;
    }

    /** What `ignoreCollision` takes. */
    export interface IgnoreCollisionOptions extends JointOptions {}

    /** Spawns a 3D distance joint between bodies `a` and `b`. Only in simulated code. */
    export function distanceJoint(_a: EntityTarget, _b: EntityTarget, _options?: DistanceJointOptions): EntityHandle {
        throw simulatedOnly("Physics3D.distanceJoint(...)");
    }

    /** Spawns a 3D hinge joint between bodies `a` and `b`. Only in simulated code. */
    export function hingeJoint(_a: EntityTarget, _b: EntityTarget, _options?: HingeJointOptions): EntityHandle {
        throw simulatedOnly("Physics3D.hingeJoint(...)");
    }

    /** Spawns a 3D slider joint between bodies `a` and `b`. Only in simulated code. */
    export function sliderJoint(_a: EntityTarget, _b: EntityTarget, _options?: SliderJointOptions): EntityHandle {
        throw simulatedOnly("Physics3D.sliderJoint(...)");
    }

    /** Spawns a 3D ball-and-socket joint between bodies `a` and `b`. Only in simulated code. */
    export function ballJoint(_a: EntityTarget, _b: EntityTarget, _options?: BallJointOptions): EntityHandle {
        throw simulatedOnly("Physics3D.ballJoint(...)");
    }

    /** Spawns a 3D fixed joint between bodies `a` and `b`. Only in simulated code. */
    export function fixedJoint(_a: EntityTarget, _b: EntityTarget, _options?: FixedJointOptions): EntityHandle {
        throw simulatedOnly("Physics3D.fixedJoint(...)");
    }

    /** Spawns a 3D wheel joint between bodies `a` and `b`. Only in simulated code. */
    export function wheelJoint(_a: EntityTarget, _b: EntityTarget, _options?: WheelJointOptions): EntityHandle {
        throw simulatedOnly("Physics3D.wheelJoint(...)");
    }

    /** Disables collision between bodies `a` and `b`. Only in simulated code. */
    export function ignoreCollision(_a: EntityTarget, _b: EntityTarget, _options?: IgnoreCollisionOptions): EntityHandle {
        throw simulatedOnly("Physics3D.ignoreCollision(...)");
    }
}
