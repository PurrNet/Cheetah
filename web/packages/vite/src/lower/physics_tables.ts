// Written by tools/web_physics.mjs from packages/box3d/box3d.purr and packages/box2d/box2d.purr: change it there.

import { BODY_TYPE, BOOL, CAR_DRIVE, FLOAT, INT, QUAT, VEC2, VEC3, type PType } from "./model.js";
import type { JointSpec, PhysicsCompSpec, PhysicsDim, PhysicsEventField, PhysicsFieldSpec } from "./physics.js";

const VEC3_LIST: PType = { k: "list", of: VEC3 };
const VEC2_LIST: PType = { k: "list", of: VEC2 };
const INT_LIST: PType = { k: "list", of: INT };
const ANY_ENTITY: PType = { k: "entity", of: null };

export const PHYSICS3D_COMPONENTS: Readonly<Record<string, PhysicsCompSpec>> = {
    Body: {
        dim: 3, tsName: "Body", purr: "Body", schemaName: "Box3D.Body", isCollider: false,
        fields: {
            type: { purr: "type", type: BODY_TYPE, target: "self" },
            position: { purr: "position", type: VEC3, target: "self" },
            rotation: { purr: "rotation", type: QUAT, target: "self" },
            velocity: { purr: "velocity", type: VEC3, target: "self" },
            angularVelocity: { purr: "angularVelocity", type: VEC3, target: "self" },
            impulse: { purr: "impulse", type: VEC3, target: "self" },
            angularImpulse: { purr: "angularImpulse", type: VEC3, target: "self" },
            gravityScale: { purr: "gravityScale", type: FLOAT, target: "self" },
            linearDamping: { purr: "linearDamping", type: FLOAT, target: "self" },
            angularDamping: { purr: "angularDamping", type: FLOAT, target: "self" },
            bullet: { purr: "bullet", type: BOOL, target: "self" },
            asleep: { purr: "asleep", type: BOOL, target: "self" },
            rewind: { purr: "rewind", type: BOOL, target: "self" },
            mass: { purr: "mass", type: FLOAT, target: "self" },
            maxAngularVelocity: { purr: "maxAngularVelocity", type: FLOAT, target: "self" },
            layer: { purr: "category", type: INT, target: "filter", asLong: true },
            mask: { purr: "mask", type: INT, target: "filter", asLong: true },
            group: { purr: "group", type: INT, target: "filter" },
            force: { purr: "force", type: VEC3, target: "settings" },
            torque: { purr: "torque", type: VEC3, target: "settings" },
            sleepSpeed: { purr: "sleepSpeed", type: FLOAT, target: "settings" },
            enabled: { purr: "enabled", type: BOOL, target: "settings" },
            sleeping: { purr: "sleeping", type: BOOL, target: "settings" },
            lockPositionX: { purr: "lockPositionX", type: BOOL, target: "settings" },
            lockPositionY: { purr: "lockPositionY", type: BOOL, target: "settings" },
            lockPositionZ: { purr: "lockPositionZ", type: BOOL, target: "settings" },
            lockRotationX: { purr: "lockRotationX", type: BOOL, target: "settings" },
            lockRotationY: { purr: "lockRotationY", type: BOOL, target: "settings" },
            lockRotationZ: { purr: "lockRotationZ", type: BOOL, target: "settings" },
        } satisfies Record<string, PhysicsFieldSpec>,
    },
    BoxCollider: {
        dim: 3, tsName: "BoxCollider", purr: "Box", schemaName: "Box3D.Box", isCollider: true,
        fields: {
            size: { purr: "size", type: VEC3, target: "self" },
            offset: { purr: "offset", type: VEC3, target: "self" },
            rotation: { purr: "rotation", type: QUAT, target: "self" },
            density: { purr: "density", type: FLOAT, target: "self" },
            friction: { purr: "friction", type: FLOAT, target: "self" },
            bounce: { purr: "bounce", type: FLOAT, target: "self" },
            trigger: { purr: "sensor", type: BOOL, target: "self" },
            enabled: { purr: "off", type: BOOL, target: "self", not: true },
        } satisfies Record<string, PhysicsFieldSpec>,
    },
    SphereCollider: {
        dim: 3, tsName: "SphereCollider", purr: "Sphere", schemaName: "Box3D.Sphere", isCollider: true,
        fields: {
            radius: { purr: "radius", type: FLOAT, target: "self" },
            offset: { purr: "offset", type: VEC3, target: "self" },
            density: { purr: "density", type: FLOAT, target: "self" },
            friction: { purr: "friction", type: FLOAT, target: "self" },
            bounce: { purr: "bounce", type: FLOAT, target: "self" },
            trigger: { purr: "sensor", type: BOOL, target: "self" },
            enabled: { purr: "off", type: BOOL, target: "self", not: true },
        } satisfies Record<string, PhysicsFieldSpec>,
    },
    CapsuleCollider: {
        dim: 3, tsName: "CapsuleCollider", purr: "Capsule", schemaName: "Box3D.Capsule", isCollider: true,
        fields: {
            radius: { purr: "radius", type: FLOAT, target: "self" },
            height: { purr: "height", type: FLOAT, target: "self" },
            offset: { purr: "offset", type: VEC3, target: "self" },
            rotation: { purr: "rotation", type: QUAT, target: "self" },
            density: { purr: "density", type: FLOAT, target: "self" },
            friction: { purr: "friction", type: FLOAT, target: "self" },
            bounce: { purr: "bounce", type: FLOAT, target: "self" },
            trigger: { purr: "sensor", type: BOOL, target: "self" },
            enabled: { purr: "off", type: BOOL, target: "self", not: true },
        } satisfies Record<string, PhysicsFieldSpec>,
    },
    HullCollider: {
        dim: 3, tsName: "HullCollider", purr: "HullCollider", schemaName: "Box3D.HullCollider", isCollider: true,
        fields: {
            vertices: { purr: "vertices", type: VEC3_LIST, target: "self" },
            scale: { purr: "scale", type: VEC3, target: "self" },
            offset: { purr: "offset", type: VEC3, target: "self" },
            rotation: { purr: "rotation", type: QUAT, target: "self" },
            density: { purr: "density", type: FLOAT, target: "self" },
            friction: { purr: "friction", type: FLOAT, target: "self" },
            bounce: { purr: "bounce", type: FLOAT, target: "self" },
            trigger: { purr: "sensor", type: BOOL, target: "self" },
            enabled: { purr: "off", type: BOOL, target: "self", not: true },
        } satisfies Record<string, PhysicsFieldSpec>,
    },
    MeshCollider: {
        dim: 3, tsName: "MeshCollider", purr: "MeshCollider", schemaName: "Box3D.MeshCollider", isCollider: true,
        fields: {
            vertices: { purr: "vertices", type: VEC3_LIST, target: "self" },
            indices: { purr: "indices", type: INT_LIST, target: "self" },
            scale: { purr: "scale", type: VEC3, target: "self" },
            offset: { purr: "offset", type: VEC3, target: "self" },
            rotation: { purr: "rotation", type: QUAT, target: "self" },
            friction: { purr: "friction", type: FLOAT, target: "self" },
            bounce: { purr: "bounce", type: FLOAT, target: "self" },
            enabled: { purr: "off", type: BOOL, target: "self", not: true },
        } satisfies Record<string, PhysicsFieldSpec>,
    },
    // Its members are wheels.ts's: several aren't a field of the package's Wheel as it is
    WheelCollider: {
        dim: 3, tsName: "WheelCollider", purr: "Wheel", schemaName: "Box3D.Wheel", isCollider: false,
        fields: {},
    },
    Car: {
        dim: 3, tsName: "Car", purr: "Box3D.Car", schemaName: "Box3D.Car", isCollider: false,
        fields: {
            throttle: { purr: "throttle", type: FLOAT, target: "self" },
            steer: { purr: "steer", type: FLOAT, target: "self" },
            brake: { purr: "brake", type: FLOAT, target: "self" },
            handbrake: { purr: "handbrake", type: BOOL, target: "self" },
            drive: { purr: "drive", type: CAR_DRIVE, target: "self" },
            topSpeed: { purr: "topSpeed", type: FLOAT, target: "self" },
            reverseSpeed: { purr: "reverseSpeed", type: FLOAT, target: "self" },
            acceleration: { purr: "acceleration", type: FLOAT, target: "self" },
            brakeForce: { purr: "brakeForce", type: FLOAT, target: "self" },
            steerAngle: { purr: "steerAngle", type: FLOAT, target: "self" },
            steerAngleAtTopSpeed: { purr: "steerAngleAtTopSpeed", type: FLOAT, target: "self" },
            steerSpeed: { purr: "steerSpeed", type: FLOAT, target: "self" },
            antiRoll: { purr: "antiRoll", type: FLOAT, target: "self" },
            downforce: { purr: "downforce", type: FLOAT, target: "self" },
            speed: { purr: "speed", type: FLOAT, target: "self", read: true },
        } satisfies Record<string, PhysicsFieldSpec>,
    },
    CharacterController: {
        dim: 3, tsName: "CharacterController", purr: "CharacterController", schemaName: "Box3D.CharacterController", isCollider: false,
        fields: {
            radius: { purr: "radius", type: FLOAT, target: "capsule" },
            height: { purr: "height", type: FLOAT, target: "capsule" },
            offset: { purr: "offset", type: VEC3, target: "capsule" },
            slopeLimit: { purr: "slopeLimit", type: FLOAT, target: "self" },
            stepOffset: { purr: "stepOffset", type: FLOAT, target: "self" },
            skinWidth: { purr: "skinWidth", type: FLOAT, target: "self" },
            minMoveDistance: { purr: "minMoveDistance", type: FLOAT, target: "self" },
            velocity: { purr: "velocity", type: VEC3, target: "self", read: true },
            collisionFlags: { purr: "collisionFlags", type: INT, target: "self", read: true },
            enabled: { purr: "enabled", type: BOOL, target: "self" },
            detectCollisions: { purr: "detectCollisions", type: BOOL, target: "self" },
        } satisfies Record<string, PhysicsFieldSpec>,
    },
};

export const PHYSICS3D_EVENTS: Readonly<Record<string, Readonly<Record<string, PhysicsEventField>>>> = {
    Touched: { other: { purr: "other", type: ANY_ENTITY }, part: { purr: "part", type: ANY_ENTITY }, otherPart: { purr: "otherPart", type: ANY_ENTITY }, trigger: { purr: "sensor", type: BOOL } },
    Parted: { other: { purr: "other", type: ANY_ENTITY }, part: { purr: "part", type: ANY_ENTITY }, otherPart: { purr: "otherPart", type: ANY_ENTITY }, trigger: { purr: "sensor", type: BOOL } },
    Hit: { other: { purr: "other", type: ANY_ENTITY }, point: { purr: "point", type: VEC3 }, normal: { purr: "normal", type: VEC3 }, speed: { purr: "speed", type: FLOAT } },
    JointBroke: { joint: { purr: "joint", type: ANY_ENTITY }, other: { purr: "other", type: ANY_ENTITY }, force: { purr: "force", type: VEC3 }, torque: { purr: "torque", type: VEC3 } },
};

export const PHYSICS3D_JOINTS: Readonly<Record<string, JointSpec>> = {
    distanceJoint: { purr: "DistanceJoint", fields: { length: FLOAT, lowerSpringForce: FLOAT, upperSpringForce: FLOAT, hertz: FLOAT, dampingRatio: FLOAT, minLength: FLOAT, maxLength: FLOAT, maxMotorForce: FLOAT, motorSpeed: FLOAT, enableSpring: BOOL, enableLimit: BOOL, enableMotor: BOOL } },
    hingeJoint: { purr: "RevoluteJoint", fields: { targetAngle: FLOAT, hertz: FLOAT, dampingRatio: FLOAT, lowerAngle: FLOAT, upperAngle: FLOAT, maxMotorTorque: FLOAT, motorSpeed: FLOAT, enableSpring: BOOL, enableLimit: BOOL, enableMotor: BOOL } },
    sliderJoint: { purr: "PrismaticJoint", fields: { hertz: FLOAT, dampingRatio: FLOAT, targetTranslation: FLOAT, lowerTranslation: FLOAT, upperTranslation: FLOAT, maxMotorForce: FLOAT, motorSpeed: FLOAT, enableSpring: BOOL, enableLimit: BOOL, enableMotor: BOOL } },
    ballJoint: { purr: "SphericalJoint", fields: { hertz: FLOAT, dampingRatio: FLOAT, targetRotation: QUAT, coneAngle: FLOAT, lowerTwistAngle: FLOAT, upperTwistAngle: FLOAT, maxMotorTorque: FLOAT, motorVelocity: VEC3, enableSpring: BOOL, enableConeLimit: BOOL, enableTwistLimit: BOOL, enableMotor: BOOL } },
    fixedJoint: { purr: "WeldJoint", fields: { linearHertz: FLOAT, angularHertz: FLOAT, linearDampingRatio: FLOAT, angularDampingRatio: FLOAT } },
    wheelJoint: { purr: "WheelJoint", fields: { suspensionHertz: FLOAT, suspensionDampingRatio: FLOAT, lowerSuspensionLimit: FLOAT, upperSuspensionLimit: FLOAT, maxSpinTorque: FLOAT, spinSpeed: FLOAT, steeringHertz: FLOAT, steeringDampingRatio: FLOAT, targetSteeringAngle: FLOAT, maxSteeringTorque: FLOAT, lowerSteeringLimit: FLOAT, upperSteeringLimit: FLOAT, enableSuspensionSpring: BOOL, enableSuspensionLimit: BOOL, enableSpinMotor: BOOL, enableSteering: BOOL, enableSteeringLimit: BOOL } },
    ignoreCollision: { purr: "FilterJoint", fields: {} },
};

export const PHYSICS2D_COMPONENTS: Readonly<Record<string, PhysicsCompSpec>> = {
    Body: {
        dim: 2, tsName: "Body", purr: "Body", schemaName: "Box2D.Body", isCollider: false,
        fields: {
            type: { purr: "type", type: BODY_TYPE, target: "self" },
            position: { purr: "position", type: VEC2, target: "self" },
            angle: { purr: "angle", type: FLOAT, target: "self" },
            velocity: { purr: "velocity", type: VEC2, target: "self" },
            spin: { purr: "spin", type: FLOAT, target: "self" },
            impulse: { purr: "impulse", type: VEC2, target: "self" },
            turn: { purr: "turn", type: FLOAT, target: "self" },
            gravityScale: { purr: "gravityScale", type: FLOAT, target: "self" },
            linearDamping: { purr: "linearDamping", type: FLOAT, target: "self" },
            angularDamping: { purr: "angularDamping", type: FLOAT, target: "self" },
            sleepSpeed: { purr: "sleepSpeed", type: FLOAT, target: "self" },
            fixedRotation: { purr: "fixedRotation", type: BOOL, target: "self" },
            bullet: { purr: "bullet", type: BOOL, target: "self" },
            asleep: { purr: "asleep", type: BOOL, target: "self" },
            rewind: { purr: "rewind", type: BOOL, target: "self" },
            lockPositionX: { purr: "lockPositionX", type: BOOL, target: "self" },
            lockPositionY: { purr: "lockPositionY", type: BOOL, target: "self" },
            paused: { purr: "paused", type: BOOL, target: "self" },
            layer: { purr: "category", type: INT, target: "filter", asLong: true },
            mask: { purr: "mask", type: INT, target: "filter", asLong: true },
            group: { purr: "group", type: INT, target: "filter" },
        } satisfies Record<string, PhysicsFieldSpec>,
    },
    BoxCollider: {
        dim: 2, tsName: "BoxCollider", purr: "Box", schemaName: "Box2D.Box", isCollider: true,
        fields: {
            size: { purr: "size", type: VEC2, target: "self" },
            offset: { purr: "offset", type: VEC2, target: "self" },
            density: { purr: "density", type: FLOAT, target: "self" },
            friction: { purr: "friction", type: FLOAT, target: "self" },
            bounce: { purr: "bounce", type: FLOAT, target: "self" },
            trigger: { purr: "sensor", type: BOOL, target: "self" },
            enabled: { purr: "off", type: BOOL, target: "self", not: true },
        } satisfies Record<string, PhysicsFieldSpec>,
    },
    CircleCollider: {
        dim: 2, tsName: "CircleCollider", purr: "Circle", schemaName: "Box2D.Circle", isCollider: true,
        fields: {
            radius: { purr: "radius", type: FLOAT, target: "self" },
            offset: { purr: "offset", type: VEC2, target: "self" },
            density: { purr: "density", type: FLOAT, target: "self" },
            friction: { purr: "friction", type: FLOAT, target: "self" },
            bounce: { purr: "bounce", type: FLOAT, target: "self" },
            trigger: { purr: "sensor", type: BOOL, target: "self" },
            enabled: { purr: "off", type: BOOL, target: "self", not: true },
        } satisfies Record<string, PhysicsFieldSpec>,
    },
    CapsuleCollider: {
        dim: 2, tsName: "CapsuleCollider", purr: "Capsule", schemaName: "Box2D.Capsule", isCollider: true,
        fields: {
            a: { purr: "a", type: VEC2, target: "self" },
            b: { purr: "b", type: VEC2, target: "self" },
            radius: { purr: "radius", type: FLOAT, target: "self" },
            density: { purr: "density", type: FLOAT, target: "self" },
            friction: { purr: "friction", type: FLOAT, target: "self" },
            bounce: { purr: "bounce", type: FLOAT, target: "self" },
            trigger: { purr: "sensor", type: BOOL, target: "self" },
            enabled: { purr: "off", type: BOOL, target: "self", not: true },
        } satisfies Record<string, PhysicsFieldSpec>,
    },
    PolygonCollider: {
        dim: 2, tsName: "PolygonCollider", purr: "Polygon", schemaName: "Box2D.Polygon", isCollider: true,
        fields: {
            points: { purr: "points", type: VEC2_LIST, target: "self" },
            radius: { purr: "radius", type: FLOAT, target: "self" },
            density: { purr: "density", type: FLOAT, target: "self" },
            friction: { purr: "friction", type: FLOAT, target: "self" },
            bounce: { purr: "bounce", type: FLOAT, target: "self" },
            trigger: { purr: "sensor", type: BOOL, target: "self" },
            enabled: { purr: "off", type: BOOL, target: "self", not: true },
        } satisfies Record<string, PhysicsFieldSpec>,
    },
    SegmentCollider: {
        dim: 2, tsName: "SegmentCollider", purr: "Segment", schemaName: "Box2D.Segment", isCollider: true,
        fields: {
            a: { purr: "a", type: VEC2, target: "self" },
            b: { purr: "b", type: VEC2, target: "self" },
            friction: { purr: "friction", type: FLOAT, target: "self" },
            bounce: { purr: "bounce", type: FLOAT, target: "self" },
            trigger: { purr: "sensor", type: BOOL, target: "self" },
            enabled: { purr: "off", type: BOOL, target: "self", not: true },
        } satisfies Record<string, PhysicsFieldSpec>,
    },
    ChainCollider: {
        dim: 2, tsName: "ChainCollider", purr: "Chain", schemaName: "Box2D.Chain", isCollider: true,
        fields: {
            points: { purr: "points", type: VEC2_LIST, target: "self" },
            friction: { purr: "friction", type: FLOAT, target: "self" },
            bounce: { purr: "bounce", type: FLOAT, target: "self" },
            loop: { purr: "loop", type: BOOL, target: "self" },
            enabled: { purr: "off", type: BOOL, target: "self", not: true },
        } satisfies Record<string, PhysicsFieldSpec>,
    },
    // Its tiles are merged boxes, the first of them on the entity. One the code names is a part of it, whose component is the game's own (TILES)
    TilemapCollider: {
        dim: 2, tsName: "TilemapCollider", purr: "PurrTiles", schemaName: "Box2D.Box", isCollider: true,
        fields: {
            enabled: { purr: "off", type: BOOL, target: "self", not: true },
        } satisfies Record<string, PhysicsFieldSpec>,
    },
};

export const PHYSICS2D_EVENTS: Readonly<Record<string, Readonly<Record<string, PhysicsEventField>>>> = {
    Touched: { other: { purr: "other", type: ANY_ENTITY }, part: { purr: "part", type: ANY_ENTITY }, otherPart: { purr: "otherPart", type: ANY_ENTITY }, trigger: { purr: "sensor", type: BOOL } },
    Parted: { other: { purr: "other", type: ANY_ENTITY }, part: { purr: "part", type: ANY_ENTITY }, otherPart: { purr: "otherPart", type: ANY_ENTITY }, trigger: { purr: "sensor", type: BOOL } },
    Hit: { other: { purr: "other", type: ANY_ENTITY }, part: { purr: "part", type: ANY_ENTITY }, otherPart: { purr: "otherPart", type: ANY_ENTITY }, point: { purr: "point", type: VEC2 }, normal: { purr: "normal", type: VEC2 }, speed: { purr: "speed", type: FLOAT } },
};

export const PHYSICS2D_JOINTS: Readonly<Record<string, JointSpec>> = {
    distanceJoint: { purr: "DistanceJoint", fields: { length: FLOAT, lowerSpringForce: FLOAT, upperSpringForce: FLOAT, hertz: FLOAT, dampingRatio: FLOAT, minLength: FLOAT, maxLength: FLOAT, maxMotorForce: FLOAT, motorSpeed: FLOAT, enableSpring: BOOL, enableLimit: BOOL, enableMotor: BOOL } },
    hingeJoint: { purr: "RevoluteJoint", fields: { targetAngle: FLOAT, hertz: FLOAT, dampingRatio: FLOAT, lowerAngle: FLOAT, upperAngle: FLOAT, maxMotorTorque: FLOAT, motorSpeed: FLOAT, enableSpring: BOOL, enableLimit: BOOL, enableMotor: BOOL } },
    sliderJoint: { purr: "PrismaticJoint", fields: { hertz: FLOAT, dampingRatio: FLOAT, targetTranslation: FLOAT, lowerTranslation: FLOAT, upperTranslation: FLOAT, maxMotorForce: FLOAT, motorSpeed: FLOAT, enableSpring: BOOL, enableLimit: BOOL, enableMotor: BOOL } },
    fixedJoint: { purr: "WeldJoint", fields: { linearHertz: FLOAT, angularHertz: FLOAT, linearDampingRatio: FLOAT, angularDampingRatio: FLOAT } },
    wheelJoint: { purr: "WheelJoint", fields: { hertz: FLOAT, dampingRatio: FLOAT, lowerTranslation: FLOAT, upperTranslation: FLOAT, maxMotorTorque: FLOAT, motorSpeed: FLOAT, enableSpring: BOOL, enableLimit: BOOL, enableMotor: BOOL } },
    motorJoint: { purr: "MotorJoint", fields: { linearVelocity: VEC2, angularVelocity: FLOAT, maxVelocityForce: FLOAT, maxVelocityTorque: FLOAT, linearHertz: FLOAT, linearDampingRatio: FLOAT, maxSpringForce: FLOAT, angularHertz: FLOAT, angularDampingRatio: FLOAT, maxSpringTorque: FLOAT } },
    ignoreCollision: { purr: "FilterJoint", fields: {} },
};

/** What every joint takes. */
export const JOINT_COMMON: Readonly<Record<PhysicsDim, Readonly<Record<string, PType>>>> = {
    3: { anchorA: VEC3, anchorB: VEC3, rotationA: QUAT, rotationB: QUAT, constraintHertz: FLOAT, constraintDampingRatio: FLOAT, enabled: BOOL, collideConnected: BOOL },
    2: { anchorA: VEC2, anchorB: VEC2, angleA: FLOAT, angleB: FLOAT, constraintHertz: FLOAT, constraintDampingRatio: FLOAT, enabled: BOOL, collideConnected: BOOL },
};

/** The world's settings. */
export const PHYSICS_WORLD_SETTINGS: Readonly<Record<PhysicsDim, Readonly<Record<string, PType>>>> = {
    3: { gravity: VEC3, substeps: INT, bounceSpeed: FLOAT, hitSpeed: FLOAT, sleeping: BOOL, maxAngularVelocity: FLOAT },
    2: { gravity: VEC2, substeps: INT, bounceSpeed: FLOAT, hitSpeed: FLOAT, sleeping: BOOL, maxSpin: FLOAT },
};
