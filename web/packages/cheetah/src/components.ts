// What the page reads of an entity's physics components (`crate.body`, `car.frontLeft`, a static @view's parameter): the
// members physics3d.ts and physics2d.ts give them, from the match's rows, which name some of them otherwise or keep them
// in another of the entity's components.

import { boundEntities, entityOfObject, type SimulatedHost } from "./authoring.js";
import { PurrError } from "./errors.js";
import { Quat, Vec3 } from "./math.js";
import { AGENT, agentView } from "./page-agent.js";
import { ANIMATED, animatorView } from "./page-animator.js";
import { LINK, linkView } from "./page-link.js";
import { OBSTACLE, obstacleView } from "./page-obstacle.js";
import { Physics2D } from "./physics2d.js";
import { Physics3D } from "./physics3d.js";

type Row = Readonly<Record<string, unknown>>;

/** Members of a component that another of the entity's components keeps, and what they are where the entity has none. */
interface Beside {
    readonly component: string;
    /** Each member's name there, and its value without one. */
    readonly members: Readonly<Record<string, readonly [string, unknown]>>;
}

const FILTER = { layer: ["category", 1], mask: ["mask", -1], group: ["group", 0] } as const;
const SETTINGS = {
    force: ["force", Vec3.zero], torque: ["torque", Vec3.zero], sleepSpeed: ["sleepSpeed", 0.05], enabled: ["enabled", true],
    sleeping: ["sleeping", true], lockPositionX: ["lockPositionX", false], lockPositionY: ["lockPositionY", false],
    lockPositionZ: ["lockPositionZ", false], lockRotationX: ["lockRotationX", false], lockRotationY: ["lockRotationY", false],
    lockRotationZ: ["lockRotationZ", false],
} as const;

const BESIDE: Readonly<Record<string, readonly Beside[]>> = {
    "Box3D.Body": [{ component: "Box3D.CollisionFilter", members: FILTER }, { component: "Box3D.BodySettings", members: SETTINGS }],
    "Box2D.Body": [{ component: "Box2D.CollisionFilter", members: FILTER }],
    "Box3D.CharacterController": [{
        component: "Box3D.Capsule", members: { radius: ["radius", 0.5], height: ["height", 2], offset: ["offset", Vec3.zero] },
    }],
    PurrTiles: [{ component: "Tiles.Tilemap", members: {} }],
};

/** The components the page's view of `componentName` is read of. */
export function componentsRead(componentName: string): string[] {
    return [componentName, ...(BESIDE[componentName] ?? []).map(b => b.component)];
}

/** Each row's view, which is the row's for the frame it was read in. */
const views = new WeakMap<Row, Row>();

/** An entity's physics component as the page reads it, frozen: the match's of the last frame. */
export function componentView(host: SimulatedHost, entity: object, componentName: string): object | undefined {
    if (componentName === ANIMATED) return animatorView(host, entity);
    if (componentName === AGENT) return agentView(host, entity);
    if (componentName === OBSTACLE) return obstacleView(host, entity);
    if (componentName === LINK) return linkView(host, entity);
    const row = host.valuesByName(entity, componentName);
    if (!row) return componentName.endsWith("D.Body") ? Object.freeze({}) : undefined;
    const besides = BESIDE[componentName];
    if (!besides && !("off" in row) && componentName !== "Box3D.Car") return row;
    let view = views.get(row);
    if (view) return view;
    const out: Record<string, unknown> = { ...row };
    if (typeof out.type === "string") out.type = out.type.toLowerCase(); // BodyType
    if (typeof out.drive === "string") out.drive = out.drive.toLowerCase(); // CarDrive
    if ("sensor" in row) out.trigger = row.sensor;
    if ("off" in row) out.enabled = !row.off; // A collider's
    if (componentName === "Box3D.Body") out.maxAngularVelocity ??= -1; // A row has it only where the match's code says one
    if ("collisionFlags" in row) out.isGrounded = (Number(row.collisionFlags) & 4) !== 0;
    for (const { component, members } of besides ?? []) {
        const beside = host.valuesByName(entity, component);
        for (const [name, [there, without]] of Object.entries(members)) {
            const value = beside ? beside[there] : without;
            out[name] = typeof value === "bigint" ? Number(value) : value;
        }
    }
    views.set(row, view = Object.freeze(out));
    return view;
}

/**
 * A collider that is an entity of its own, which `car` keeps in `kept` (a wheel, a second collider of a kind), as the
 * page reads it: a wheel the same object for as long as it's there, another a frozen view as componentView's.
 */
export function partView(host: SimulatedHost, car: object, kept: string, componentName: string): object | undefined {
    host.valuesByName(car, componentName); // Asked for, so the frame has the parts' rows, and which entity `kept` names
    const part = host.valuesByName(car, kept)?.of as object | null | undefined;
    if (!part) return undefined;
    if (componentName === TILES) return tilesView(host, car, part, kept);
    if (componentName !== WHEEL) return componentView(host, part, componentName);
    let wheel = wheels.get(part);
    if (!wheel) {
        wheel = Object.create(PAGE_WHEEL, { [PLACE]: { value: { host, car, part, kept } } }) as PageWheel;
        wheels.set(part, wheel);
    }
    return wheel;
}

/** What defineEntity has at the collider that `owner` keeps in `kept`. */
function defined(host: SimulatedHost, owner: object, kept: string): object | undefined {
    for (const { def, info } of boundEntities) {
        const slot = info.slots.find(s => s.part === kept);
        if (slot && host.matchesGame(info.game) && host.valuesByName(owner, info.component.name)) return def.components[slot.key];
    }
    return undefined;
}

// ------------------------------------------------------------------------------------------------------------- tiles

const TILES = "PurrTiles", TILEMAP = "Tiles.Tilemap", CHUNK = 16;

interface PageTiles extends Physics2D.TilemapCollider {
    readonly [MAP]: { readonly host: SimulatedHost; readonly part: object; seen: unknown; readonly changed: Map<number, readonly number[]> };
}

const MAP: unique symbol = Symbol("purr.tiles");
const tilemaps = new WeakMap<object, PageTiles>();
const chunkOf = (col: number, row: number) => Math.floor(row / CHUNK) * 0x100000 + Math.floor(col / CHUNK);

/** A TilemapCollider as the page has it: the same object for as long as it's there, its grid defineEntity's and its tiles the last frame's. */
function tilesView(host: SimulatedHost, owner: object, part: object, kept: string): PageTiles | undefined {
    const row = host.valuesByName(part, TILES);
    if (!row) return undefined;
    let tiles = tilemaps.get(part);
    if (!tiles) {
        const its = defined(host, owner, kept);
        if (!its) return undefined;
        tiles = Object.create(its, {
            [MAP]: { value: { host, part, seen: undefined, changed: new Map<number, readonly number[]>() } },
            enabled: { enumerable: true, get: () => { const now = host.valuesByName(part, TILES); return now && !now.off; } },
            isSolid: { value: isSolidNow },
        }) as PageTiles;
        tilemaps.set(part, tiles);
    }
    return tiles;
}

/** A cell of the chunks the match changed, or as defineEntity has it. */
function isSolidNow(this: PageTiles, col: number, row: number): boolean {
    const its = this[MAP], { host, part, changed } = its;
    if (!(col >= 0 && row >= 0 && col < this.columns && row < this.rows)) return false;
    col = Math.floor(col), row = Math.floor(row);
    const hash = host.componentField(part, TILEMAP, "hash"); // What's in all of them
    if (hash !== its.seen) {
        its.seen = hash;
        changed.clear();
        const chunks = (host.componentField(part, TILEMAP, "chunks") ?? []) as readonly { readonly at: { readonly x: number; readonly y: number } }[];
        const cells = (host.componentField(part, TILEMAP, "cells") ?? []) as readonly number[];
        chunks.forEach(({ at }, i) => changed.set(at.y * 0x100000 + at.x, cells.slice(i * CHUNK * CHUNK, (i + 1) * CHUNK * CHUNK)));
    }
    const chunk = changed.get(chunkOf(col, row));
    return chunk ? chunk[(row % CHUNK) * CHUNK + col % CHUNK] !== 0 : !!this.solid[row * this.columns + col];
}

// ------------------------------------------------------------------------------------------------------------ wheels

const WHEEL = "Box3D.Wheel";
const PLACE: unique symbol = Symbol("purr.wheel");

interface PageWheel {
    readonly [PLACE]: { readonly host: SimulatedHost; readonly car: object; readonly part: object; readonly kept: string };
}

const wheels = new WeakMap<object, PageWheel>();

/** Each member of a wheel, read of its row (lower/wheels.ts has the match's side of the same). */
const WHEEL_READS: Readonly<Record<string, (row: Row) => unknown>> = {
    center: row => row.center,
    rotation: row => row.rotation,
    radius: row => row.radius,
    mass: row => row.mass,
    wheelDampingRate: row => row.dampingRate,
    suspensionDistance: row => row.suspensionDistance,
    suspensionSpring: row => Object.freeze({ spring: row.spring, damper: row.damper, targetPosition: row.targetPosition }),
    forceAppPointDistance: row => row.forceAppPointDistance,
    forwardFriction: row => row.forwardFriction,
    sidewaysFriction: row => row.sidewaysFriction,
    suspensionExpansionLimited: row => row.expansionLimited,
    motorTorque: row => row.motorTorque,
    brakeTorque: row => row.brakeTorque,
    steerAngle: row => row.steerAngle,
    enabled: row => row.enabled,
    layer: row => Number(row.category),
    mask: row => Number(row.mask),
    sprungMass: row => row.sprungMass,
    rotationSpeed: row => Number(row.spin) * (180 / Math.PI),
    rpm: row => Number(row.spin) * 9.549296,
    isGrounded: row => row.grounded,
};

/** A wheel of a car's as the page has it: a Physics3D.WheelCollider whose members are the last frame's. */
const PAGE_WHEEL: object = Object.create(Physics3D.WheelCollider.prototype as object, {
    ...Object.fromEntries(Object.entries(WHEEL_READS).map(([name, read]) => [name, {
        enumerable: true,
        get(this: PageWheel) {
            const { host, part } = this[PLACE];
            const row = host.valuesByName(part, WHEEL);
            return row && read(row);
        },
        set(this: PageWheel) {
            const { kept } = this[PLACE];
            throw new PurrError("PWB0015", `The page can't set ${kept.slice(kept.indexOf("_") + 1)}.${name}: the wheel is the match's. ` +
                "Change it in a @simulate or @command method that asks for the wheel.");
        },
    }])),
    mesh: {
        enumerable: true,
        get(this: PageWheel): string | undefined {
            const { host, car, kept } = this[PLACE];
            return (defined(host, car, kept) as Physics3D.WheelCollider | undefined)?.mesh;
        },
    },
    groundHit: {
        value(this: PageWheel): Physics3D.WheelHit | null {
            const { host, part } = this[PLACE];
            host.valuesByName(part, "Box3D.Part"); // Asked for, so the frame has what a wheel stands on where that is a part
            const row = host.valuesByName(part, WHEEL);
            const on = row?.grounded ? row.ground as Physics3D.WheelHit["part"] : null;
            if (!row || !on) return null;
            const normal = row.normal as Vec3, forwardDir = row.forward as Vec3;
            const body = host.valuesByName(entityOfObject(on) ?? on, "Box3D.Part")?.of as Physics3D.WheelHit["entity"];
            return Object.freeze({
                entity: body ?? on, part: on, point: row.point as Vec3, normal, forwardDir, sidewaysDir: normal.cross(forwardDir),
                force: row.force as number, forwardSlip: row.forwardSlip as number, sidewaysSlip: row.sidewaysSlip as number,
            });
        },
    },
    worldPose: {
        value(this: PageWheel): Physics3D.WheelPose {
            const { host, car, part } = this[PLACE];
            const row = host.valuesByName(part, WHEEL), position = host.positionOf(car), rotation = host.rotationOf(car);
            if (!row || !position || !rotation) return { position: Vec3.zero, rotation: Quat.identity };
            const at = (row.center as Vec3).add((row.rotation as Quat).rotate(Vec3.up).scale(wheelRise(row)));
            const steer = Number(row.steerAngle) * (Math.PI / 360), roll = (row.turned as { angle: number }).angle / 2;
            const turn = new Quat(0, Math.sin(steer), 0, Math.cos(steer)).mul(new Quat(Math.sin(roll), 0, 0, Math.cos(roll)));
            return {
                position: position.add(rotation.rotate(at)),
                rotation: rotation.mul(row.rotation as Quat).mul(turn),
            };
        },
    },
});

/** How far over its center a wheel is on its suspension: below 0, all but where it is pressed to the top of its travel. */
function wheelRise(row: Row): number {
    const rests = Math.min(Math.max(Number(row.targetPosition), 0), 1);
    return Number(row.compression) - Number(row.suspensionDistance) * (1 - rests);
}
