// Endless worlds & player-scoped chunk streaming for simulated TypeScript (packages/chunks).

import type { EntityTarget, PlayerID } from "./authoring.js";
import type { f32, i32 } from "./math.js";
import { Vec3 } from "./math.js";
import type { Audience, VisibilityGroup } from "./visibility.js";
import { simulatedOnly } from "./simulated-only.js";

/** Three integer coordinates (e.g. a chunk index or chunk viewer radius). */
export class Int3 {
    static readonly zero = new Int3(0, 0, 0);
    readonly x: i32;
    readonly y: i32;
    readonly z: i32;

    constructor(x: i32 = 0, y: i32 = 0, z: i32 = 0) {
        this.x = x | 0;
        this.y = y | 0;
        this.z = z | 0;
        Object.freeze(this);
    }
}

/** A loaded chunk passed to `@on(Chunks.Loading)` and `@on(Chunks.Unloading)` handlers. */
export class Chunk {
    readonly at: Int3 = Int3.zero;
    readonly dimension: i32 = 0;
    readonly group!: VisibilityGroup;
    readonly audience!: Audience;
    readonly seen: i32 = 0;
    readonly unloading: boolean = false;
    readonly center: Vec3 = Vec3.zero;
    readonly key: string = "";
}

export namespace Chunks {
    /** Sent to a chunk entity the tick it is created: fill it. */
    export class Loading extends Chunk {}
    /** Sent to a chunk entity once nobody has been near it for `Chunks.linger` ticks: save it. */
    export class Unloading extends Chunk {}

    /** Side length of each chunk in metres (runtime-mutable match setting; default 16). */
    export let size: f32 = 16;
    /** Ticks a chunk lingers with no viewers before unloading (runtime-mutable; default 60). */
    export let linger: i32 = 60;

    /** The chunk coordinates containing `position` for chunk size `chunkSize`. */
    export function chunkAt(_position: Vec3, _chunkSize: f32): Int3 {
        throw simulatedOnly("Chunks.chunkAt");
    }

    /** Marks `target` as a chunk viewer for `player` with chunk `radius` (and optional `dimension`). */
    export function setViewer(_target: EntityTarget, _player: PlayerID, _radius?: Int3, _dimension?: i32): void {
        throw simulatedOnly("Chunks.setViewer");
    }

    /** Removes the chunk viewer from `target`. */
    export function removeViewer(_target: EntityTarget): void {
        throw simulatedOnly("Chunks.removeViewer");
    }

    /** Scopes `target`'s network visibility to `chunk`'s audience. */
    export function attach(_target: EntityTarget, _chunk: Chunk): void {
        throw simulatedOnly("Chunks.attach");
    }
}
