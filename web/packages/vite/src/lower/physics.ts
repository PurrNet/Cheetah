// Physics3D (Box3D) and Physics2D (Box2D) component, event, query, joint and tilemap lowering metadata. What each holds
// is written from the packages (physics_tables.ts, tools/web_physics.mjs).

import { PACKAGE, type PType } from "./model.js";
import {
    JOINT_COMMON, PHYSICS2D_COMPONENTS, PHYSICS2D_EVENTS, PHYSICS2D_JOINTS, PHYSICS3D_COMPONENTS, PHYSICS3D_EVENTS, PHYSICS3D_JOINTS,
} from "./physics_tables.js";

export {
    PHYSICS2D_COMPONENTS, PHYSICS2D_EVENTS, PHYSICS2D_JOINTS, PHYSICS3D_COMPONENTS, PHYSICS3D_EVENTS, PHYSICS3D_JOINTS, PHYSICS_WORLD_SETTINGS,
} from "./physics_tables.js";

export type PhysicsDim = 2 | 3;

/** The physics packages' names that the texts below and SUPPORT have. */
const NAMES = /(?<![\w.])(Body|BodySettings|BodyType|Box|Capsule|CharacterController|Circle|CollisionFilter|FiltersAsBody|Part|Physics|PhysicsStages|Polygon|QueryFilter|RayHit|Segment|Sphere)\b/g;

/** A line of a text the lowering has whole, its physics packages' names marked as those it writes are. */
export function markPhysics(line: string): string {
    return line.trimStart().startsWith("//") ? line : line.replace(NAMES, `${PACKAGE}$1`);
}

export { PACKAGE };

export interface PhysicsFieldSpec {
    /** Purr field name on the target component. */
    readonly purr: string;
    /** TypeScript/lowerer PType for this field. */
    readonly type: PType;
    /** Which Purr component holds this field: "self" (the component itself), "filter" (CollisionFilter), "settings" (BodySettings, 3D only), or "capsule" (Box3D.Capsule for CharacterController). */
    readonly target: "self" | "filter" | "settings" | "capsule";
    /** True when Purr stores this field as `long` (CollisionFilter.category / mask). */
    readonly asLong?: boolean;
    /** True when Purr stores the opposite: a collider's `enabled` is its shape's `off`. */
    readonly not?: boolean;
    /** True for what a step leaves and no code sets (`car.speed`). */
    readonly read?: boolean;
}

export interface PhysicsCompSpec {
    readonly dim: PhysicsDim;
    /** TypeScript class name inside Physics3D / Physics2D (e.g. "Body", "BoxCollider"). */
    readonly tsName: string;
    /** Unqualified Purr component name under `using Box3D;` / `using Box2D;` (e.g. "Body", "Box", "PurrTiles"). */
    readonly purr: string;
    /** Qualified schema name for runtime binding (e.g. "Box3D.Body"). */
    readonly schemaName: string;
    /** True for collider shapes (can be attached directly or as `Part`). */
    readonly isCollider: boolean;
    /** Field map: TS property/option name -> Purr field spec. */
    readonly fields: Readonly<Record<string, PhysicsFieldSpec>>;
}

/**
 * A TilemapCollider the code names, and each of the boxes it was merged into: a part of its own, off together. The boxes
 * are written through the World where that changes, so that the shapes of a tick in which none did are as they were.
 */
export const TILES = [
    "/// A TilemapCollider the code names: what its boxes go by",
    "component PurrTiles { bool off; }",
    "",
    "component PurrTile { Entity<PurrTiles> of; }",
    "",
    "[Stage(PhysicsStages.Step, 0)]",
    "system PurrTilesSwitch(PurrTile tile, Box box, mut World world)",
    "{",
    "    bool off = world.TryGet<PurrTiles>(tile.of, out var tiles) && tiles.off;",
    "    if (box.off == off) return;",
    "    world.Edit<Box>(this, its)",
    "    {",
    "        its.off = off;",
    "    }",
    "}",
];

export function physicsComponentSpec(dim: PhysicsDim, tsName: string): PhysicsCompSpec | undefined {
    return (dim === 3 ? PHYSICS3D_COMPONENTS : PHYSICS2D_COMPONENTS)[tsName];
}

export function physicsComponentFromOwn(own: string | undefined): PhysicsCompSpec | undefined {
    if (!own) return undefined;
    if (own.startsWith("Physics3D.")) return PHYSICS3D_COMPONENTS[own.slice("Physics3D.".length)];
    if (own.startsWith("Physics2D.")) return PHYSICS2D_COMPONENTS[own.slice("Physics2D.".length)];
    return undefined;
}

export interface PhysicsEventField {
    readonly purr: string;
    readonly type: PType;
}

export function physicsEventFields(dim: PhysicsDim, name: string): Readonly<Record<string, PhysicsEventField>> | undefined {
    return (dim === 3 ? PHYSICS3D_EVENTS : PHYSICS2D_EVENTS)[name];
}

export interface JointSpec {
    readonly purr: string;
    readonly fields: Readonly<Record<string, PType>>;
}

export function jointCommonFields(dim: PhysicsDim): Readonly<Record<string, PType>> {
    return JOINT_COMMON[dim];
}

export function jointSpec(dim: PhysicsDim, name: string): JointSpec | undefined {
    return (dim === 3 ? PHYSICS3D_JOINTS : PHYSICS2D_JOINTS)[name];
}

/** A package's enum that TypeScript has as a union of words: `"static" | "kinematic" | "dynamic"`. */
export type WordType = Extract<PType, { k: "bodyType" | "carDrive" }>;

const ENUM_WORDS: Readonly<Record<WordType["k"], { readonly said: string; readonly list: string; readonly purr: Readonly<Record<string, string>> }>> = {
    bodyType: {
        said: "BodyType", list: '"static", "kinematic" or "dynamic"',
        purr: { static: `${PACKAGE}BodyType.Static`, kinematic: `${PACKAGE}BodyType.Kinematic`, dynamic: `${PACKAGE}BodyType.Dynamic` },
    },
    carDrive: {
        said: "CarDrive", list: '"rear", "front" or "all"',
        purr: { rear: "Box3D.CarDrive.Rear", front: "Box3D.CarDrive.Front", all: "Box3D.CarDrive.All" },
    },
};

export function isWordType(type: PType | undefined): type is WordType {
    return type?.k === "bodyType" || type?.k === "carDrive";
}

/** The Purr value a word is of `type`: null where it's none of them. */
export function wordPurr(type: WordType, word: string): string | null {
    const { purr } = ENUM_WORDS[type.k];
    return Object.hasOwn(purr, word) ? purr[word]! : null;
}

/** What `type` is called and the words it has, for a message. */
export function wordsOf(type: WordType): { readonly said: string; readonly list: string } {
    return ENUM_WORDS[type.k];
}

export interface MergedTileRect {
    readonly col: number;
    readonly row: number;
    readonly w: number;
    readonly h: number;
}

/**
 * Deterministic greedy maximal rectangle merger for 2D TilemapCollider grids.
 * Scans row-by-row (0..rows-1), col-by-col (0..columns-1), merging contiguous solid cells into maximal
 * axis-aligned rectangles so a multi-tile level compiles into a minimal number of `Box2D.Box` + `Box2D.Part` shapes.
 */
export function mergeTilemapCells(columns: number, rows: number, solid: readonly boolean[]): MergedTileRect[] {
    const visited = new Uint8Array(columns * rows);
    const rects: MergedTileRect[] = [];
    for (let r = 0; r < rows; r++) {
        for (let c = 0; c < columns; c++) {
            const idx = r * columns + c;
            if (!solid[idx] || visited[idx]) continue;
            let w = 1;
            while (c + w < columns && solid[r * columns + (c + w)] && !visited[r * columns + (c + w)]) w++;
            let h = 1;
            outer: while (r + h < rows) {
                for (let dc = 0; dc < w; dc++) {
                    const k = (r + h) * columns + (c + dc);
                    if (!solid[k] || visited[k]) break outer;
                }
                h++;
            }
            for (let dr = 0; dr < h; dr++) {
                for (let dc = 0; dc < w; dc++) {
                    visited[(r + dr) * columns + (c + dc)] = 1;
                }
            }
            rects.push({ col: c, row: r, w, h });
        }
    }
    return rects;
}
