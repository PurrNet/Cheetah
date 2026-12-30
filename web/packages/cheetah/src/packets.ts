// Packets one player's page sends others' beside the match (Session.sendPacket, Session.onPacket). A class's name and its
// fields make its type, so two add-ons' never meet, and neither do two versions of one. @purrnet/vite reads both from the
// TypeScript (lower/packets.ts) and hands them to bindPacket. The bytes that come are another player's, so nothing in them
// is believed: a packet is read whole or dropped.

import { boundClasses, entityOfObject, type PlayerID } from "./authoring.js";
import { Int3 } from "./chunks.js";
import { described, PurrError } from "./errors.js";
import { Quat, Vec2, Vec3 } from "./math.js";
import { PacketEntity } from "./packet.js";
import { u32, utf8, type PageHost } from "./page.js";

/**
 * A packet that goes from one player's page to others' outside the match, as soon as it can and with no promise that it
 * arrives: voice, a cursor, a ping on a map. Extend it and add fields. Each needs a type or a value to start with, and a
 * `#` field isn't sent. All of it together is 512 bytes at most.
 *
 *     export class VoiceFrame extends MatchPacket {
 *         sequence: i32 = 0;
 *         data = new Uint8Array();
 *     }
 *
 * Send one with `Session.sendPacket(frame)` and hear it with `Session.onPacket(VoiceFrame, (sender, frame) => { ... })`.
 */
export abstract class MatchPacket {
    /** @internal TypeScript takes only a class that extends this one for a packet. */
    protected declare readonly __packet: true;
}

/** A class of packet, as `Session.onPacket` takes it. */
export type PacketClass<T extends MatchPacket = MatchPacket> = new (...args: never[]) => T;

/** @internal What a field holds: @purrnet/vite's PacketShape. */
export type PacketShape = string | readonly [string, ...(PacketShape | number)[]] | { readonly [field: string]: PacketShape };

/** @internal The entity of the match with these words as the page has it, null for one that isn't there. `type`: as its object of that class, null where it has none. */
export type EntityAt = (b0: number, b1: number, l0: number, l1: number, type?: Function) => unknown;

const MOST_TYPES = 32; // PURR_PACKET_TYPES
const SAID_MS = 5000; // As the program says its own (packet_refused): code that sends each frame would fill the console
const DEEPEST = 16;
const NOT_FINITE = "is NaN or infinite";

/** Why a value can't be sent, after its place in the packet. */
class Unsent {
    at = "";
    constructor(readonly why: string) {}
}

class Out {
    private bytes = new Uint8Array(1024);
    private view = new DataView(this.bytes.buffer);
    private size = 0;
    private depth = 0;

    start(): void {
        this.size = this.depth = 0;
    }

    /** What was written, there until the next one is. */
    whole(): Uint8Array {
        return this.bytes.subarray(0, this.size);
    }

    /** Room for `size` bytes more: where they begin. */
    private room(size: number): number {
        const at = this.size;
        if (at + size > this.bytes.length) {
            const more = new Uint8Array(Math.max(this.bytes.length * 2, at + size));
            more.set(this.whole());
            this.bytes = more;
            this.view = new DataView(more.buffer);
        }
        this.size += size;
        return at;
    }

    byte(value: number): void {
        const at = this.room(1); // (before `bytes`, which it may change)
        this.bytes[at] = value;
    }

    /** A number from 0 to 2^32 - 1 in few bytes: 7 bits in each, the last without its top bit. */
    count(value: number): void {
        for (value >>>= 0; value > 0x7f; value >>>= 7) this.byte(value & 0x7f | 0x80);
        this.byte(value);
    }

    word(value: number): void {
        const at = this.room(4);
        this.view.setUint32(at, value, true);
    }

    f32(value: number): void {
        const at = this.room(4);
        this.view.setFloat32(at, finite(value), true);
    }

    f64(value: number): void {
        const at = this.room(8);
        this.view.setFloat64(at, finite(value), true);
    }

    i64(value: bigint): void {
        const at = this.room(8);
        this.view.setBigInt64(at, value, true);
    }

    raw(bytes: Uint8Array): void {
        const at = this.room(bytes.length);
        this.bytes.set(bytes, at);
    }

    text(value: string): void {
        const bytes = new TextEncoder().encode(value);
        this.count(bytes.length);
        this.raw(bytes);
    }

    /** Another level into a list or an object: one that holds itself has no end. */
    deeper(write: () => void): void {
        if (++this.depth > DEEPEST) throw new Unsent(`is nested more than ${DEEPEST} levels deep`);
        write();
        this.depth--;
    }
}

function finite(value: number): number {
    if (typeof value !== "number") throw unlike("a number", value);
    if (!Number.isFinite(value)) throw new Unsent(NOT_FINITE);
    return value;
}

const unlike = (takes: string, given: unknown) => new Unsent(`takes ${takes}, not ${described(given)}`);

/** Reads what came. Past its end, or at a value no page writes, the packet isn't `whole`, and every read gives a zero. */
class In {
    private view!: DataView;
    private at = 0;
    private broken = false;
    depth = 0;

    constructor(private readonly bytes: Uint8Array, readonly entityAt: EntityAt) {
        this.view = new DataView(bytes.buffer, bytes.byteOffset, bytes.length);
    }

    /** All of it was read, and nothing in it was wrong. */
    whole(): boolean {
        return !this.broken && this.at === this.bytes.length;
    }

    wrong(): void {
        this.broken = true;
    }

    /** Whether so many bytes are left, and where they begin. */
    private take(size: number): number {
        const { at } = this;
        if (this.broken || size > this.bytes.length - at) {
            this.broken = true;
            return -1;
        }
        this.at += size;
        return at;
    }

    byte(): number {
        const at = this.take(1);
        return at < 0 ? 0 : this.bytes[at]!;
    }

    count(): number {
        let value = 0;
        for (let shift = 0; shift < 35; shift += 7) {
            const byte = this.byte();
            value += (byte & 0x7f) * 2 ** shift;
            if (byte < 0x80) {
                if (value > 0xffffffff) break;
                return value;
            }
        }
        this.broken = true;
        return 0;
    }

    /** How many there are of what takes a byte each at least: no list is made longer than what came could fill. */
    many(): number {
        const count = this.count();
        if (count > this.bytes.length - this.at) this.broken = true;
        return this.broken ? 0 : count;
    }

    word(): number {
        const at = this.take(4);
        return at < 0 ? 0 : this.view.getUint32(at, true);
    }

    f32(): number {
        const at = this.take(4);
        return at < 0 ? 0 : this.finite(this.view.getFloat32(at, true));
    }

    f64(): number {
        const at = this.take(8);
        return at < 0 ? 0 : this.finite(this.view.getFloat64(at, true));
    }

    finite(value: number): number {
        if (Number.isFinite(value)) return value;
        this.broken = true;
        return 0;
    }

    i64(): bigint {
        const at = this.take(8);
        return at < 0 ? 0n : this.view.getBigInt64(at, true);
    }

    /** A copy of its own, which the page may keep or give away. */
    raw(size: number): Uint8Array<ArrayBuffer> {
        const at = this.take(size);
        return at < 0 ? new Uint8Array() : new Uint8Array(this.bytes.subarray(at, at + size));
    }

    text(): string {
        const bytes = this.raw(this.count());
        try {
            return new TextDecoder("utf-8", { fatal: true, ignoreBOM: true }).decode(bytes);
        } catch {
            this.broken = true;
            return "";
        }
    }

    deeper<T>(read: () => T, none: T): T {
        if (++this.depth > DEEPEST) this.broken = true;
        const value = this.broken ? none : read();
        this.depth--;
        return value;
    }
}

/** What writes and reads one kind of value. */
interface Codec {
    write(out: Out, value: unknown): void;
    read(from: In): unknown;
}

const codec = <T>(write: (out: Out, value: T) => void, read: (from: In) => T): Codec => ({ write: write as Codec["write"], read });

/** Writes a value that is at `place` in another, for why it wasn't sent to say. */
function writeAt(it: Codec, out: Out, value: unknown, place: string): void {
    try {
        it.write(out, value);
    } catch (error) {
        if (error instanceof Unsent) error.at = place + error.at;
        throw error;
    }
}

function whole(value: unknown, takes = "a whole number from -2147483648 to 2147483647"): number {
    if (typeof value !== "number" || (value | 0) !== value) throw typeof value === "number" ? new Unsent(`is ${value}, and it takes ${takes}`) : unlike(takes, value);
    return value;
}

/** Few bytes for a number near 0, below it as well. */
const I32 = codec<number>((out, value) => out.count(whole(value) << 1 ^ value >> 31), from => {
    const value = from.count();
    return value >>> 1 ^ -(value & 1);
});

const TEXT = codec<string>((out, value) => {
    if (typeof value !== "string") throw unlike("a string", value);
    out.text(value);
}, from => from.text());

const F32 = codec<number>((out, value) => {
    // (one past what a float holds would come as infinite)
    if (typeof value === "number" && Number.isFinite(value) && !Number.isFinite(Math.fround(value))) throw new Unsent(`is ${value}, which is too large for an f32`);
    out.f32(value);
}, from => from.f32());

const vector = (name: string, lanes: string, read: Codec["read"]): Codec => ({ write(out, value) {
    if (!value || typeof value !== "object") throw unlike(name, value);
    for (const lane of lanes) writeAt(name === "an Int3" ? I32 : F32, out, (value as Record<string, unknown>)[lane], `.${lane}`);
}, read });

const VEC2 = vector("a Vec2", "xy", from => new Vec2(from.f32(), from.f32()));
const VEC3 = vector("a Vec3", "xyz", from => new Vec3(from.f32(), from.f32(), from.f32()));
const QUAT = vector("a Quat", "xyzw", from => new Quat(from.f32(), from.f32(), from.f32(), from.f32()));
const INT3 = vector("an Int3", "xyz", from => new Int3(I32.read(from) as number, I32.read(from) as number, I32.read(from) as number));

type Numbers = Uint8Array | Int8Array | Uint16Array | Int16Array | Uint32Array | Int32Array | BigUint64Array | BigInt64Array | Float32Array | Float64Array | Uint8ClampedArray;
interface NumbersClass { new (buffer: ArrayBuffer): Numbers; readonly BYTES_PER_ELEMENT: number; readonly name: string }

function numbers(type: NumbersClass): Codec {
    const each = type.BYTES_PER_ELEMENT, floats = type.name.startsWith("Float");
    return codec<Numbers>((out, value) => {
        if (!(value instanceof (type as unknown as Function))) throw unlike(`a ${type.name}`, value);
        if (floats && !(value as Float32Array).every(Number.isFinite)) throw new Unsent("has a number that is NaN or infinite");
        out.count(value.length);
        out.raw(new Uint8Array(value.buffer, value.byteOffset, value.byteLength));
    }, from => {
        const array = new type(from.raw(from.count() * each).buffer);
        if (floats && !(array as Float32Array).every(Number.isFinite)) from.wrong();
        return array;
    });
}

const BYTES = codec<ArrayBuffer>((out, value) => {
    if (!(value instanceof ArrayBuffer)) throw unlike("an ArrayBuffer", value);
    out.count(value.byteLength);
    out.raw(new Uint8Array(value));
}, from => from.raw(from.count()).buffer);

/** One of the match's, null for none and for one that isn't on this machine: gone, or hidden from it. */
function entity(type?: string): Codec {
    return codec<unknown>((out, value) => {
        const given = value == null ? null : entityOfObject(value) ?? value;
        if (given !== null && !(given instanceof PacketEntity)) throw unlike(`${type ? `${/^[AEIOU]/.test(type) ? "an" : "a"} ${type}` : "an entity"} of the match`, value);
        if (given?.local) throw new Unsent("is an entity only this machine has, which no other could find");
        out.byte(given ? 1 : 0);
        if (given) for (const word of given.words) out.word(word);
    }, from => {
        const has = from.byte();
        if (has > 1) from.wrong();
        if (has !== 1) return null;
        return from.entityAt(from.word(), from.word(), from.word(), from.word(), boundClasses.find(c => c.info.name === type)?.type) ?? null;
    });
}

const PLAYER = codec<number>((out, value) => {
    if (!Number.isInteger(value) || value < 0 || value > 0xffffffff) throw unlike("a player's number", value);
    out.count(value);
}, from => from.count());

const PLAIN: Readonly<Record<string, Codec>> = {
    bool: codec<boolean>((out, value) => {
        if (typeof value !== "boolean") throw unlike("true or false", value);
        out.byte(value ? 1 : 0);
    }, from => {
        const byte = from.byte();
        if (byte > 1) from.wrong();
        return byte === 1;
    }),
    i32: I32,
    f32: F32,
    f64: codec<number>((out, value) => out.f64(value), from => from.f64()),
    i64: codec<bigint>((out, value) => {
        if (typeof value !== "bigint") throw unlike("a bigint", value);
        if (BigInt.asIntN(64, value) !== value) throw new Unsent(`is ${value}, and it takes a bigint of 64 bits`);
        out.i64(value);
    }, from => from.i64()),
    text: TEXT,
    player: PLAYER,
    entity: entity(),
    vec2: VEC2,
    vec3: VEC3,
    quat: QUAT,
    int3: INT3,
    ArrayBuffer: BYTES,
    Date: codec<Date>((out, value) => {
        if (!(value instanceof Date)) throw unlike("a Date", value);
        out.f64(value.getTime());
    }, from => new Date(from.f64())),
    ...Object.fromEntries([Uint8Array, Int8Array, Uint16Array, Int16Array, Uint32Array, Int32Array, BigUint64Array, BigInt64Array,
        Float32Array, Float64Array, Uint8ClampedArray].map(type => [type.name, numbers(type as unknown as NumbersClass)])),
};

function many(out: Out, items: ArrayLike<unknown> | Iterable<unknown>, count: number, write: (item: unknown, i: number) => void): void {
    out.count(count);
    out.deeper(() => {
        let i = 0;
        for (const item of items as Iterable<unknown>) write(item, i++);
    });
}

/** Each of so many, for as long as they're there. */
function each(from: In, read: () => void): void {
    from.deeper(() => {
        for (let left = from.many(); left > 0; left--) read();
    }, undefined);
}

const list = (item: Codec): Codec => codec<readonly unknown[]>((out, value) => {
    if (!Array.isArray(value)) throw unlike("an array", value);
    many(out, value, value.length, (one, i) => writeAt(item, out, one, `[${i}]`));
}, from => {
    const made: unknown[] = [];
    each(from, () => made.push(item.read(from)));
    return made;
});

const set = (item: Codec): Codec => codec<ReadonlySet<unknown>>((out, value) => {
    if (!(value instanceof Set)) throw unlike("a Set", value);
    many(out, value, value.size, (one, i) => writeAt(item, out, one, `[${i}]`));
}, from => {
    const made = new Set<unknown>();
    each(from, () => made.add(item.read(from)));
    return made;
});

const map = (key: Codec, item: Codec): Codec => codec<ReadonlyMap<unknown, unknown>>((out, value) => {
    if (!(value instanceof Map)) throw unlike("a Map", value);
    many(out, value, value.size, (one, i) => {
        const [k, v] = one as [unknown, unknown];
        writeAt(key, out, k, `[${i}]'s key`);
        writeAt(item, out, v, `[${i}]'s value`);
    });
}, from => {
    const made = new Map<unknown, unknown>();
    each(from, () => {
        const k = key.read(from); // Its key comes first
        made.set(k, item.read(from));
    });
    return made;
});

const record = (item: Codec): Codec => codec<Record<string, unknown>>((out, value) => {
    if (!value || typeof value !== "object") throw unlike("an object", value);
    const entries = Object.entries(value);
    many(out, entries, entries.length, one => {
        const [k, v] = one as [string, unknown];
        out.text(k);
        writeAt(item, out, v, `.${k}`);
    });
}, from => {
    const made: [string, unknown][] = [];
    each(from, () => {
        const k = from.text();
        made.push([k, item.read(from)]);
    });
    return Object.fromEntries(made); // (which makes a name like __proto__ a field as any other)
});

const tuple = (items: readonly Codec[]): Codec => codec<readonly unknown[]>((out, value) => {
    if (!Array.isArray(value) || value.length !== items.length) throw unlike(`an array of ${items.length}`, value);
    items.forEach((item, i) => writeAt(item, out, value[i], `[${i}]`));
}, from => items.map(item => item.read(from)));

const orNone = (none: null | undefined, item: Codec): Codec => codec<unknown>((out, value) => {
    // (an optional field holds null where the page has it so)
    const has = none === undefined ? value !== undefined : value !== null;
    out.byte(has ? 1 : 0);
    if (has) item.write(out, value);
}, from => {
    const has = from.byte();
    if (has > 1) from.wrong();
    return has === 1 ? item.read(from) : none;
});

const oneOf = (names: readonly string[]): Codec => codec<string>((out, value) => {
    const i = names.indexOf(value);
    if (i < 0) throw unlike(`one of ${names.map(name => JSON.stringify(name)).join(", ")}`, value);
    out.count(i);
}, from => {
    const name = names[from.count()];
    if (name === undefined) from.wrong();
    return name ?? names[0]!;
});

/** An object's fields, in the order of their names. `type`: its class, for one that isn't a plain object. */
class Fields implements Codec {
    names: readonly string[] = [];
    codecs: readonly Codec[] = [];

    constructor(readonly type: () => Function | null) {}

    write(out: Out, value: unknown): void {
        const type = this.type();
        if (!value || typeof value !== "object") throw unlike(type ? `${/^[AEIOU]/.test(type.name) ? "an" : "a"} ${type.name}` : "an object", value);
        // One of a class under it: the machine that hears it makes the class the packet names, without what this one adds
        if (type && value instanceof type && value.constructor !== type) throw new Unsent(`is ${described(value)}, and only a ${type.name} itself can be sent there`);
        out.deeper(() => this.names.forEach((name, i) => writeAt(this.codecs[i]!, out, (value as Record<string, unknown>)[name], `.${name}`)));
    }

    read(from: In): unknown {
        const type = this.type() as (new () => Record<string, unknown>) | null;
        // By its constructor, which gives what isn't sent its start; one that needs values has none here
        return this.into(from, !type ? {} : type.length === 0 ? new type() : Object.create(type.prototype as object) as Record<string, unknown>);
    }

    private into(from: In, made: Record<string, unknown>): unknown {
        return from.deeper(() => {
            this.names.forEach((name, i) => {
                const value = this.codecs[i]!.read(from);
                if (value !== undefined || name in made) made[name] = value; // One left out stays so
            });
            return made;
        }, made);
    }
}

// What says its own kind, a byte before it: a field whose type isn't one, or isn't known (a compiled package's)
const ANY: Codec = codec<unknown>((out, value) => {
    const kind = kindOf(value);
    if (kind < 0) {
        throw new Unsent(`is ${described(value)}, whose class a packet can't say here. Send its values, in a field of that class's type or as a plain object`);
    }
    out.byte(kind);
    KINDS[kind]![1]?.write(out, value);
}, from => {
    const kind = KINDS[from.byte()];
    if (!kind) from.wrong();
    return kind?.[1] ? kind[1].read(from) : kind?.[2];
});

/** The kinds of ANY, by their bytes: whether a value is one, and its codec, or the value it is. */
const KINDS: readonly (readonly [(value: unknown) => boolean, Codec | null, unknown?])[] = [
    [value => value === null, null, null],
    [value => value === undefined, null, undefined],
    [value => value === false, null, false],
    [value => value === true, null, true],
    [value => typeof value === "number" && (value | 0) === value && !Object.is(value, -0), I32],
    [value => typeof value === "number" && Math.fround(value) === value, F32],
    [value => typeof value === "number", PLAIN["f64"]!],
    [value => typeof value === "string", TEXT],
    [value => typeof value === "bigint", PLAIN["i64"]!],
    [value => Array.isArray(value), list(ANY)],
    [value => value instanceof Uint8Array, PLAIN["Uint8Array"]!],
    [value => value instanceof PacketEntity || entityOfObject(value) !== undefined, PLAIN["entity"]!],
    [value => value instanceof Vec2, VEC2],
    [value => value instanceof Vec3, VEC3],
    [value => value instanceof Quat, QUAT],
    [value => value instanceof Int3, INT3],
    [value => value instanceof Map, map(ANY, ANY)],
    [value => value instanceof Set, set(ANY)],
    ...[Float32Array, Int16Array, Uint16Array, Int8Array, Uint32Array, Int32Array, Float64Array, BigInt64Array, BigUint64Array, Uint8ClampedArray, ArrayBuffer, Date]
        .map(type => [(value: unknown) => value instanceof type, PLAIN[type.name]!] as const),
    [value => typeof value === "object" && [Object.prototype, null].includes(Object.getPrototypeOf(value) as object | null), record(ANY)],
];

function kindOf(value: unknown): number {
    return KINDS.findIndex(([is]) => is(value));
}

/** What writes and reads a shape. `classes`: those its fields hold, by their numbers. `open`: the objects it is in. */
function codecOf(shape: PacketShape, classes: () => readonly Function[], open: Fields[]): Codec {
    if (typeof shape === "string") return shape === "any" ? ANY : PLAIN[shape]!;
    if (!Array.isArray(shape)) return fieldsOf(shape as { readonly [field: string]: PacketShape }, () => null, classes, open);
    const [word, ...of] = shape as readonly [string, ...(PacketShape | number)[]];
    const item = (i: number) => codecOf(of[i] as PacketShape, classes, open);
    switch (word) {
    case "list": return list(item(0));
    case "set": return set(item(0));
    case "map": return map(item(0), item(1));
    case "record": return record(item(0));
    case "tuple": return tuple(of.map((_, i) => item(i)));
    case "maybe": return orNone(null, item(0));
    case "optional": return orNone(undefined, item(0));
    case "one": return oneOf(of as string[]);
    case "entity": return entity(of[0] as string);
    case "again": return open[of[0] as number]!;
    default: return fieldsOf(of[1] as { readonly [field: string]: PacketShape }, () => classes()[of[0] as number]!, classes, open); // "class"
    }
}

function fieldsOf(shape: { readonly [field: string]: PacketShape }, type: () => Function | null, classes: () => readonly Function[], open: Fields[]): Fields {
    const made = new Fields(type);
    made.names = Object.keys(shape).sort();
    open.push(made);
    made.codecs = made.names.map(name => codecOf(shape[name]!, classes, open));
    open.pop();
    return made;
}

/** One class of packet. */
class Kind {
    readonly hearers = new Set<(sender: PlayerID, packet: MatchPacket) => void>();
    readonly fields: Fields;
    /** The program that gave it `type`, its number there: 0 for one it refused. */
    private numberedBy: PageHost | null = null;
    private type = 0;
    private readonly said = new Map<string, number>();

    constructor(type: Function, readonly name: string, private readonly shape: PacketShape, classes: () => readonly Function[]) {
        this.fields = fieldsOf(shape as { readonly [field: string]: PacketShape }, () => type, classes, []);
    }

    numberIn(host: PageHost): number {
        if (this.numberedBy !== host) {
            this.numberedBy = host;
            this.type = host.packetType(this.name, JSON.stringify(this.shape));
            if (!this.type) console.error(`Purr: ${this.name} can't be sent or heard: ${utf8(host.refused())}`);
        }
        return this.type;
    }

    /** Says why one wasn't sent, each reason once in a while. */
    refused(reason: string, why: string): false {
        const now = performance.now();
        if (now - (this.said.get(reason) ?? -SAID_MS) >= SAID_MS) {
            this.said.set(reason, now);
            console.warn(`Purr: Session.sendPacket: ${why}`);
        }
        return false;
    }
}

const kinds = new WeakMap<Function, Kind>();
const heard = new Set<Kind>();
/** What `heard` was last told of, and the kinds by their numbers there. */
let toldTo: PageHost | null = null;
/** The one that hears some now, as it was told to. */
let hearsOf: PageHost | null = null;
const byNumber = new Map<number, Kind[]>();
const out = new Out();

/** @internal What the build says of a class of packet: its name to other machines, and its fields. `classes`: those they hold. */
export function bindPacket(type: Function, name: string, shape: PacketShape, classes: () => readonly Function[] = () => []): void {
    kinds.set(type, new Kind(type, name, shape, classes));
}

function kindFor(member: string, type: unknown, given = type): Kind {
    const kind = typeof type === "function" ? kinds.get(type) : undefined;
    if (kind) return kind;
    if (typeof type !== "function" || !(type.prototype instanceof MatchPacket)) {
        throw new PurrError("PWB0010", `Session.${member} needs ${member === "onPacket" ? "a class that extends MatchPacket, like Session.onPacket(VoiceFrame, (sender, frame) => { ... })"
            : "an object of a class that extends MatchPacket, like Session.sendPacket(new VoiceFrame())"}, not ${described(given)}`);
    }
    throw new PurrError("PWB0016", `Session.${member}: the build read no fields for ${type.name}. @purrnet/vite does for each class of the page's that extends ` +
        "MatchPacket, or another class that does: it can't be abstract or have type parameters. In an installed package it extends MatchPacket itself, " +
        "imported from @purrnet/cheetah. Restart the dev server if the class is new.");
}

/** @internal Session's `onPacket`. A page may hear before its game loads. */
export function hearPacket<T extends MatchPacket>(type: PacketClass<T>, listener: (sender: PlayerID, packet: T) => void): () => void {
    const kind = kindFor("onPacket", type);
    if (typeof listener !== "function") {
        throw new PurrError("PWB0010", `Session.onPacket needs a function that takes who sent the packet and the packet, not ${described(listener)}`);
    }
    // One listener given twice hears twice, and each stops by itself
    const hearer = (sender: PlayerID, packet: MatchPacket) => listener(sender, packet as T);
    if (!kind.hearers.size && heard.size === MOST_TYPES) {
        throw new PurrError("PWB0010", `Session.onPacket: a page hears ${MOST_TYPES} classes of packet at most. Stop hearing one first, or make several ` +
            "one class with a field that says which it is.");
    }
    kind.hearers.add(hearer);
    if (!heard.has(kind)) {
        heard.add(kind);
        toldTo = null;
    }
    return () => {
        if (!kind.hearers.delete(hearer) || kind.hearers.size) return;
        heard.delete(kind);
        toldTo = null;
    };
}

/** @internal Session's `sendPacket`. `host`: the running program, null for none. `to`: what the page gave after the packet. */
export function sendPacket(host: PageHost | null, packet: MatchPacket, to: readonly unknown[]): boolean {
    const kind = kindFor("sendPacket", (packet as object | null | undefined)?.constructor, packet);
    let players: Uint8Array | null = null;
    if (to.length) {
        const [given] = to;
        // Nothing given by mistake is everyone: a team with nobody in it, or a player that isn't known yet
        if (given == null || typeof given !== "number" && typeof (given as Iterable<unknown>)[Symbol.iterator] !== "function" || typeof given === "string") {
            return kind.refused("players", `${kind.name} was sent to ${described(given)}, which is no player. Give one of Session.players, a list of them, or nothing for everyone else.`);
        }
        const list = typeof given === "number" ? [given] : [...given as Iterable<unknown>];
        const wrong = list.find(player => !Number.isInteger(player) || (player as number) < 1 || (player as number) > 0xffffffff);
        if (wrong !== undefined || list.includes(undefined)) {
            return kind.refused("players", `${described(wrong)} is no player, so ${kind.name} wasn't sent. Give players from Session.players.`);
        }
        const bytes = new DataView(new ArrayBuffer(list.length * 4));
        list.forEach((player, i) => bytes.setUint32(i * 4, player as number, true));
        players = new Uint8Array(bytes.buffer);
    }
    if (!host?.ready()) return kind.refused("no match", `this page is in no match, so ${kind.name} wasn't sent. Send it after Session.onConnected.`);
    const type = kind.numberIn(host);
    if (!type) return false;
    out.start();
    try {
        kind.fields.write(out, packet);
    } catch (error) {
        if (!(error instanceof Unsent)) throw error;
        return kind.refused("value", `${kind.name}${error.at} ${error.why}, so it wasn't sent.`);
    }
    return host.sendPacket(type, players, out.whole()) !== 0; // Why not is said by the program
}

/**
 * @internal Once a frame, after what became of the session was told: hands each packet that came to who hears it. A
 * listener may stop hearing, send, or close the simulation.
 */
export function hearPackets(host: PageHost, entityAt: EntityAt): void {
    if (toldTo !== host) {
        toldTo = host;
        byNumber.clear();
        for (const kind of heard) {
            const type = kind.numberIn(host), same = byNumber.get(type);
            if (same) same.push(kind); // One class twice on the page, as a module loaded again has it: both hear
            else if (type) byNumber.set(type, [kind]);
        }
        // (a program hears none until it's told to, and most pages never tell it)
        if ((byNumber.size || hearsOf === host) && !host.hearPackets(new Uint8Array(new Uint32Array(byNumber.keys()).buffer))) {
            console.error(`Purr: this page hears no packets: ${utf8(host.refused())}`);
        }
        hearsOf = byNumber.size ? host : null;
    }
    if (!byNumber.size) return;
    for (let next = host.packetNext(); next; next = host.packetNext()) {
        const came = next.slice(); // The program's memory may move, and be its next packet's, as a listener sends
        const sender = u32(came, 0) as PlayerID;
        for (const kind of byNumber.get(u32(came, 4)) ?? []) {
            for (const hearer of [...kind.hearers]) {
                const from = new In(came.subarray(8), entityAt); // One of its own for each: what one changes the next doesn't see
                try {
                    const packet = kind.fields.read(from) as MatchPacket;
                    if (from.whole() && kind.hearers.has(hearer)) hearer(sender, packet); // Only a changed page sends one that isn't whole
                } catch (error) {
                    failed(error);
                }
            }
        }
        if (toldTo !== host) return; // What the page hears changed: the rest waits for the next frame, which says so
    }
}

/** A listener's mistake is its own: the page's error handlers have it, and the others hear on. */
function failed(error: unknown): void {
    if (typeof reportError === "function") reportError(error);
    else console.error(error);
}
