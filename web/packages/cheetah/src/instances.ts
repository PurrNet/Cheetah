// Entities of one kind that a renderer draws all at once, with one object (@purrnet/three's `sim.instances`): where each
// is in the match, as a matrix. ModelSimulation (models.ts) says which entities they are.

import type { Simulated } from "./authoring.js";
import type { FramePacket, PacketEntity } from "./packet.js";

/** The one object a binding draws every entity of a kind with (`ModelSimulation.instanced`). */
export interface ModelInstances<Model> {
    /** What goes in the root. The match says where each instance is, so the object itself stays at the root's own place. */
    readonly object: Model;
    /** Each one's place in the root, 16 numbers by columns, in the order `sim.entities` gives them. */
    readonly matrices: Float32Array;
    /** Shows the first `count` of `matrices`, with room made for them and what was there kept. */
    show(count: number): void;
    /** Hears that those from `first` to before `end` were written (none, where some only left), and where all of them are. */
    moved(first: number, end: number, bounds: InstanceBounds): void;
    /** Puts the object back at the root's own place, whatever the page did with it. */
    settle(): void;
    /** Lets go of what it holds: the match closes. */
    dispose(): void;
}

/** The box the instances' places are in, and the most one of them is scaled by. With none drawn, `min` is above `max`. */
export interface InstanceBounds {
    readonly min: Float64Array;
    readonly max: Float64Array;
    scale: number;
}

/** What the match keeps places in, by the running build's types (-1 for one it hasn't), and a reading of any entity's. */
export interface Places {
    readonly transform: number;
    readonly body3d: number;
    readonly body2d: number;
    /** Where `entity` is in its parent: its position, rotation and scale, ten numbers of `into`. */
    read(packet: FramePacket, entity: PacketEntity, floats: Float32Array, into: Float64Array): void;
}

/** A place's numbers, as a Transform has them: a position, a rotation and a scale. */
const PLACE = 10;
/** An instance that isn't drawn: no size. */
const NOTHING = new Float64Array(16);
NOTHING[15] = 1;

/** One kind of entity shown by instances, and what was read of it last. */
export class Instances<Model> {
    /** Those of the kind, in the packet's order. */
    readonly entities: PacketEntity[] = [];
    /** Whether each is drawn. One another model shows is an instance of no size, so that the rest keep their numbers. */
    drawn = new Uint8Array(0);
    /** Their `@view` methods, which are called with no model. */
    readonly views: { readonly of: Simulated; readonly names: readonly string[] }[] = [];
    /** Each one's place as its matrix was last worked out from it, or NaN where it wasn't from its Transform alone. */
    private last = new Float32Array(0);
    /** The square of the most each one's matrix scales by, as it was last written. */
    private sizes = new Float32Array(0);
    /** The versions of what the matrices were last worked out from. */
    private readonly read = { arrangement: -1, rows: -1, transform: -1, body3d: -1, body2d: -1 };
    private readonly bounds: InstanceBounds = { min: new Float64Array(3), max: new Float64Array(3), scale: 0 };
    private readonly place = new Float64Array(PLACE);
    private readonly world = new Float64Array(16);
    private readonly above = new Float64Array(16);

    constructor(readonly model: ModelInstances<Model>) {}

    /** `entities` was filled again: makes room for each, all of them drawn. */
    arrange(): void {
        const count = this.entities.length;
        if (this.drawn.length < count) this.drawn = new Uint8Array(Math.max(count, this.drawn.length * 2));
        this.drawn.fill(1, 0, count);
        if (this.last.length < count * PLACE) {
            const last = new Float32Array(Math.max(count, this.drawn.length) * PLACE).fill(NaN);
            last.set(this.last);
            this.last = last;
            const sizes = new Float32Array(last.length / PLACE);
            sizes.set(this.sizes);
            this.sizes = sizes;
        }
        this.model.show(count);
        this.forget();
    }

    /** What was read before says nothing of the next packet: other entities, or another build's types. */
    forget(): void { this.read.arrangement = -1; }

    /** Works out where the match has each this frame, writing the matrices of those it moved. */
    put(packet: FramePacket, floats: Float32Array, places: Places): void {
        this.model.settle();
        const { sectionByType } = packet, read = this.read;
        const transforms = places.transform >= 0 ? sectionByType[places.transform] : undefined;
        const known = transforms ? packet.rowsOf(places.transform) : undefined;
        const rows = known?.version ?? 0, transform = transforms?.version ?? 0;
        const body3d = places.body3d >= 0 ? sectionByType[places.body3d]?.version ?? 0 : 0;
        const body2d = places.body2d >= 0 ? sectionByType[places.body2d]?.version ?? 0 : 0;
        if (read.arrangement === packet.arrangement && read.rows === rows && read.transform === transform
            && read.body3d === body3d && read.body2d === body2d) return;
        read.arrangement = packet.arrangement;
        read.rows = rows;
        read.transform = transform;
        read.body3d = body3d;
        read.body2d = body2d;

        const { entities, drawn, last, sizes, bounds, model } = this, { matrices } = model, { min, max } = bounds;
        const index = known?.index, start = transforms ? transforms.values >> 2 : 0, stride = transforms ? transforms.stride >> 2 : 0;
        let first = entities.length, end = 0, size = 0; // The largest scale, squared
        let x0 = Infinity, y0 = Infinity, z0 = Infinity, x1 = -Infinity, y1 = -Infinity, z1 = -Infinity;
        // Every one is gone over whenever any of them moved: what most frames do for one that stood is written out plainly.
        for (let i = 0, m = 0, l = 0; i < entities.length; i++, m += 16, l += PLACE) {
            const entity = entities[i]!;
            const at = drawn[i] && index && !entity.parent ? index[entity.row]! : -1;
            let wrote = false;
            if (at >= 0) {
                const p = start + at * stride;
                wrote = last[l] !== floats[p] || last[l + 1] !== floats[p + 1] || last[l + 2] !== floats[p + 2]
                    || last[l + 3] !== floats[p + 3] || last[l + 4] !== floats[p + 4] || last[l + 5] !== floats[p + 5]
                    || last[l + 6] !== floats[p + 6] || last[l + 7] !== floats[p + 7] || last[l + 8] !== floats[p + 8]
                    || last[l + 9] !== floats[p + 9];
                if (wrote) {
                    for (let k = 0; k < PLACE; k++) last[l + k] = floats[p + k]!;
                    compose(last, l, matrices, m);
                    sizes[i] = scaleOf(matrices, m);
                }
            } else {
                last[l] = NaN;
                if (drawn[i]) this.placeUnder(packet, entity, floats, places);
                wrote = write(drawn[i] ? this.world : NOTHING, matrices, m);
                sizes[i] = scaleOf(matrices, m); // Also of one that hasn't changed: a new matrix may be the same already
            }
            if (wrote) {
                if (i < first) first = i;
                end = i + 1;
            }
            if (!drawn[i]) continue;
            const x = matrices[m + 12]!, y = matrices[m + 13]!, z = matrices[m + 14]!, grown = sizes[i]!;
            if (x < x0) x0 = x;
            if (x > x1) x1 = x;
            if (y < y0) y0 = y;
            if (y > y1) y1 = y;
            if (z < z0) z0 = z;
            if (z > z1) z1 = z;
            if (grown > size) size = grown;
        }
        min[0] = x0; min[1] = y0; min[2] = z0;
        max[0] = x1; max[1] = y1; max[2] = z1;
        bounds.scale = Math.sqrt(size);
        model.moved(Math.min(first, end), end, bounds);
    }

    /** `world`: where `entity` is in the root, through every entity it's under. */
    private placeUnder(packet: FramePacket, entity: PacketEntity, floats: Float32Array, places: Places): void {
        places.read(packet, entity, floats, this.place);
        compose(this.place, 0, this.world, 0);
        for (let parent = entity.parent; parent; parent = parent.parent) {
            places.read(packet, parent, floats, this.place);
            compose(this.place, 0, this.above, 0);
            putUnder(this.above, this.world);
        }
    }
}

type Floats = Float32Array | Float64Array;

/** The matrix of the place at `p` of `from`, by columns, to `m` of `into`. */
function compose(from: Floats, p: number, into: Floats, m: number): void {
    const x = from[p + 3]!, y = from[p + 4]!, z = from[p + 5]!, w = from[p + 6]!;
    const sx = from[p + 7]!, sy = from[p + 8]!, sz = from[p + 9]!;
    const x2 = x + x, y2 = y + y, z2 = z + z;
    const xx = x * x2, xy = x * y2, xz = x * z2, yy = y * y2, yz = y * z2, zz = z * z2, wx = w * x2, wy = w * y2, wz = w * z2;
    into[m] = (1 - (yy + zz)) * sx;
    into[m + 1] = (xy + wz) * sx;
    into[m + 2] = (xz - wy) * sx;
    into[m + 3] = 0;
    into[m + 4] = (xy - wz) * sy;
    into[m + 5] = (1 - (xx + zz)) * sy;
    into[m + 6] = (yz + wx) * sy;
    into[m + 7] = 0;
    into[m + 8] = (xz + wy) * sz;
    into[m + 9] = (yz - wx) * sz;
    into[m + 10] = (1 - (xx + yy)) * sz;
    into[m + 11] = 0;
    into[m + 12] = from[p]!;
    into[m + 13] = from[p + 1]!;
    into[m + 14] = from[p + 2]!;
    into[m + 15] = 1;
}

/** `world` as `above` carries it: above times world, neither with a perspective. */
function putUnder(above: Float64Array, world: Float64Array): void {
    for (let c = 0; c < 16; c += 4) {
        const x = world[c]!, y = world[c + 1]!, z = world[c + 2]!, w = c === 12 ? 1 : 0;
        for (let r = 0; r < 3; r++) world[c + r] = above[r]! * x + above[4 + r]! * y + above[8 + r]! * z + above[12 + r]! * w;
    }
}

/** The square of the most a matrix makes anything larger: its longest axis, and over it for one whose axes aren't square to each other. */
function scaleOf(of: Float32Array, m: number): number {
    const ax = of[m]!, ay = of[m + 1]!, az = of[m + 2]!, bx = of[m + 4]!, by = of[m + 5]!, bz = of[m + 6]!;
    const cx = of[m + 8]!, cy = of[m + 9]!, cz = of[m + 10]!;
    const ab = Math.abs(ax * bx + ay * by + az * bz), bc = Math.abs(bx * cx + by * cy + bz * cz), ca = Math.abs(cx * ax + cy * ay + cz * az);
    return Math.max(ax * ax + ay * ay + az * az + ab + ca, bx * bx + by * by + bz * bz + ab + bc, cx * cx + cy * cy + cz * cz + bc + ca);
}

/** Writes a matrix at `m` of `into` unless it's there already. */
function write(matrix: Float64Array, into: Float32Array, m: number): boolean {
    let wrote = false;
    for (let k = 0; k < 16; k++) {
        const value = Math.fround(matrix[k]!);
        if (into[m + k] === value) continue;
        into[m + k] = value;
        wrote = true;
    }
    return wrote;
}
