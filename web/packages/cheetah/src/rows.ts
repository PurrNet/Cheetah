import { PurrError } from "./errors.js";
import type { FramePacket } from "./packet.js";
import { numericField, type SchemaShape, type SchemaType } from "./values.js";

type Numbers = Float32Array | Float64Array | Int8Array | Int16Array | Int32Array | Uint8Array | Uint16Array | Uint32Array;
type Name<V> = unknown extends V ? string : keyof V & string;
const littleEndian = new Uint8Array(new Uint16Array([1]).buffer)[0] === 1;

function packPositions(dst: Float32Array, src: Float32Array, stride: number, count: number) {
    for (let i = 0, at = 0; i < count; ++i, at += stride) {
        dst[3 * i] = src[at]!;
        dst[3 * i + 1] = src[at + 1]!;
        dst[3 * i + 2] = src[at + 2]!;
    }
}

/** A batch of blended values. No entity array, models or per-row records. */
export class ComponentRows<V> {
    private readonly frame: number;
    /** @internal */
    constructor(private readonly packet: FramePacket, private readonly type: number, private readonly layout: SchemaType,
                private readonly shapes: readonly SchemaShape[], private readonly refresh: () => void) {
        this.frame = packet.frame;
    }

    private section() {
        this.refresh();
        if (this.packet.frame !== this.frame)
            throw new PurrError("PWB0012", "These rows belong to an earlier frame. Call sim.findAll again.");
        // Asking for another type may have rewritten this frame in a different place.
        const section = this.packet.sectionByType[this.type];
        if (section && (section.stride < this.layout.size || !this.packet.view ||
            section.values + section.count * section.stride > this.packet.view.byteLength))
            throw new PurrError("PWB0007", "The component rows do not match the game. Rebuild and reload the page.");
        return section;
    }

    /** How many rows there are. */
    get count(): number { return this.section()?.count ?? 0; }

    /** Pack one scalar or vector per row into the start of destination. Returns the row count. */
    copyTo(destination: Numbers, name: Name<V>): number {
        const section = this.section();
        const { offset, width, scalar } = numericField(this.layout, this.shapes, name);
        if (!section) return 0;
        const { count, stride, values } = section;
        if (destination.length < count * width)
            throw new RangeError(`Pass room for ${count * width} numbers to copy ${count} rows of ${name}.`);
        const view = this.packet.view!;
        const start = view.byteOffset + values + offset;
        if (littleEndian && scalar.typed === Float32Array && destination instanceof Float32Array && ((start | stride) & 3) === 0) {
            if (stride === width * 4) {
                destination.set(new Float32Array(view.buffer, start, count * width));
                return count;
            }
            if (width === 3 && count > 0) {
                const step = stride / 4;
                packPositions(destination, new Float32Array(view.buffer, start, (count - 1) * step + 3), step, count);
                return count;
            }
        }
        let out = 0;
        for (let i = 0, at = values + offset; i < count; i++, at += stride)
            for (let k = 0; k < width; k++)
                destination[out++] = scalar.get(view, at + k * scalar.size) as number;
        return count;
    }

    /** Resolve fields once per batch. A field reader takes a row and an optional zero-based vector axis.
     * The readers never expose writable WASM memory and expire when the callback returns. */
    read(visit: (rows: { count: number; field(name: Name<V>): (row: number, axis?: number) => number }) => void): void {
        const section = this.section();
        const count = section?.count ?? 0;
        const packet = this.packet, type = this.type, view = packet.view;
        let live = true;
        try {
            visit({ count, field: name => {
                const { offset, width, scalar } = numericField(this.layout, this.shapes, name);
                return (row, axis = 0) => {
                    if (!live || packet.view !== view || packet.sectionByType[type] !== section)
                        throw new PurrError("PWB0012", "Read these fields inside read(), before requesting another packet.");
                    if (!Number.isInteger(row) || row < 0 || row >= count || !Number.isInteger(axis) || axis < 0 || axis >= width)
                        throw new RangeError(`Choose a row in [0, ${count}) and an axis in [0, ${width}) for ${name}.`);
                    return scalar.get(view!, section!.values + row * section!.stride + offset + axis * scalar.size) as number;
                };
            } });
        } finally { live = false; }
    }
}
