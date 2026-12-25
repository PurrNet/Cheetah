// The frame's view packet (engine/include/purr/embed_game.h says its bytes): the entities, then a section a type,
// read where the program wrote it, in its memory, until the next frame. Its values are blended between ticks already.

import { PurrError } from "./errors.js";
import type { SimulatedHost } from "./authoring.js";
import {
    HEARD_VERIFIED, PACKET_ENTITY as ROW, PACKET_ENTITY_LOCAL as LOCAL, PACKET_ENTITY_OWNED_BY_ME as MINE, PACKET_EVENT as EVENT_HEADER,
    PACKET_HEADER as HEADER, PACKET_IN_MATCH as IN_MATCH, PACKET_MAGIC as MAGIC, PACKET_NONE as NONE, PACKET_SECTION as SECTION_HEADER,
    PACKET_VERSION as VERSION, SectionKind,
} from "./embed.g.js";
import { Quat, Vec3 } from "./math.js";
import { u32 } from "./page.js";
import type { Entity } from "./types.js";

/** An entity row's words: birth (0, 1), lineage (2, 3), flags, prefab, parent, and one that's 0. */
const ROW_WORDS = ROW / 4;
const FLAGS = 4, PARENT = 6;
/**
 * Where the header and a component's section have a stamp: the program's number
 * for the entity rows and for the section, the same as in a packet read before only where the bytes are. 0 says nothing.
 */
const ENTITIES_STAMP = 44, SECTION_STAMP = 20;

/** One of the match's entities, as the packets show it: the same object for as long as it lives. */
export class PacketEntity implements Entity {
    /** Its row in this frame's packet. */
    row = 0;
    isOwner = false;
    /** Whether it's in the last packet read. */
    alive = true;
    /** Its parent this frame, or null for a root. */
    parent: PacketEntity | null = null;
    /** @internal The bound class, or a bundle's several, it was found to be of (`Simulation.classify`). */
    classes: Function | Function[] | undefined = undefined;
    /** @internal Cached default Simulated object for this entity, valid while `pageGen` matches `Simulation.classGen`. */
    pageGen = 0;
    /** @internal */
    pageObj: unknown = undefined;
    /** @internal A binding's: what it shows the entity with (@purrnet/three's model). */
    shown: unknown = undefined;

    readonly #host: SimulatedHost | undefined;
    get localPosition(): Vec3 { return this.#host?.localPositionOf(this) ?? Vec3.zero; }
    get localRotation(): Quat { return this.#host?.localRotationOf(this) ?? Quat.identity; }
    get localScale(): Vec3 { return this.#host?.localScaleOf(this) ?? Vec3.one; }
    setParent(): never { throw new PurrError("PWB0015", "setParent only works in simulated code. Send a @command from the page instead."); }

    constructor(
        readonly local: boolean,
        /** Its identity's words: birth low and high, lineage low and high, as the program says them. */
        readonly words: readonly [number, number, number, number],
        host?: SimulatedHost,
    ) { this.#host = host; }
}

/** Entities by the four words of their identity. A look makes nothing. */
class Identities {
    /**
     * By their lineage, a hash of what made each, so it nearly always says which entity it is. Its birth is the tick's,
     * the same for everything made in one.
     */
    private readonly byLineage = new Map<number, PacketEntity | PacketEntity[]>();

    add(entity: PacketEntity): void {
        const key = keyOf(entity.words[2]);
        const there = this.byLineage.get(key);
        if (there === undefined) this.byLineage.set(key, entity);
        else if (Array.isArray(there)) there.push(entity);
        else this.byLineage.set(key, [there, entity]);
    }

    remove(entity: PacketEntity): void {
        const key = keyOf(entity.words[2]);
        const there = this.byLineage.get(key);
        if (there === entity) {
            this.byLineage.delete(key);
        } else if (Array.isArray(there)) {
            const i = there.indexOf(entity);
            if (i >= 0) there.splice(i, 1);
            if (there.length === 1) this.byLineage.set(key, there[0]!);
        }
    }

    /** The first added of this identity. */
    get(b0: number, b1: number, l0: number, l1: number): PacketEntity | undefined {
        const there = this.byLineage.get(keyOf(l0));
        if (there === undefined) return undefined;
        if (!Array.isArray(there)) return isOf(there, b0, b1, l0, l1) ? there : undefined;
        for (let i = 0; i < there.length; i++) if (isOf(there[i]!, b0, b1, l0, l1)) return there[i];
        return undefined;
    }

    get size(): number { return this.byLineage.size; }
    clear(): void { this.byLineage.clear(); }
}

/** A lineage's low word as a number the browser holds without making an object for it, which takes 30 bits. */
const keyOf = (l0: number): number => l0 & 0x3fffffff;

function isOf(entity: PacketEntity, b0: number, b1: number, l0: number, l1: number): boolean {
    const w = entity.words;
    return w[2] === l0 && w[3] === l1 && w[0] === b0 && w[1] === b1;
}

const littleEndian = new Uint8Array(new Uint16Array([1]).buffer)[0] === 1;

/** `count` u32s of the packet from `at`, in place where this machine reads them so, and else a copy. */
function wordsAt(view: DataView, at: number, count: number): Uint32Array {
    const start = view.byteOffset + at;
    if (littleEndian && (start & 3) === 0) return new Uint32Array(view.buffer, start, count);
    const words = new Uint32Array(count);
    for (let i = 0; i < count; i++) words[i] = view.getUint32(at + i * 4, true);
    return words;
}

/** The first of `count` words that differ, or `count`. */
function firstOther(a: Uint32Array, b: Uint32Array, count: number): number {
    let i = 0;
    while (i < count && a[i] === b[i]) i++;
    return i;
}

/** `array` with room for `count`, what it holds kept. */
function roomFor(array: Uint32Array<ArrayBuffer>, count: number): Uint32Array<ArrayBuffer> {
    if (array.length >= count) return array;
    const larger = new Uint32Array(Math.max(count, array.length * 2));
    larger.set(array);
    return larger;
}

/** Which entities have a type, kept from frame to frame: most frames have the same ones in the same places. */
export interface TypeRows {
    /** The entity rows that have it, in its values' order: the first `count`. */
    rows: Uint32Array<ArrayBuffer>;
    count: number;
    /** Which of its values each entity row has (-1: none). */
    index: Int32Array;
    /** Another number whenever `rows` changed. */
    version: number;
    /** The stamp of the section they were read from. */
    stamp: number;
}

/** A section's place in the packet: its rows (entity row numbers) and values. */
export interface Section {
    readonly kind: SectionKind;
    readonly type: number;
    readonly count: number;
    readonly stride: number;
    /** Where its row numbers are (Component, ComponentLocal): `count` u32s. */
    readonly rows: number;
    /** Where its values are: `count` values `stride` bytes apart. */
    readonly values: number;
    /** A component's stamp, which says whether it's the bytes of one read before; 0 for none. */
    readonly stamp: number;
    /** @internal Another number than any before unless its values are the ones read before, down to the entities they name. */
    version: number;
    /** @internal Its rows as `rowsOf` keeps them, worked out when first asked. */
    known: TypeRows | null;
    /** @internal Dense per-entry cache (`0..count-1`) of decoded page component records for this frame. */
    cached: (Record<string, unknown> | undefined)[] | null;
}

/** An event the packet holds (EVENTS): heard on this machine since the last packet, in the order it was heard. */
export class HeardEvent {
    /** The entity it was sent to, once one of the page's methods asked: null for the world. */
    private entity: PacketEntity | null | undefined = undefined;

    constructor(
        /** The schema's type. */
        readonly type: number,
        /** Once the server confirmed its tick, and not as predicted. */
        readonly verified: boolean,
        /** Where its record is, a byte offset of the packet's view: the identity of who it was sent to and its value are in it. */
        private at: number,
    ) {}

    /** @internal The packet was written again, and the record of this same event is at `at` now. */
    moved(at: number): void { this.at = at; }

    /** Where its value is (a byte offset of the packet's view). */
    get value(): number { return this.at + EVENT_HEADER; }

    /** The entity it was sent to, as heardEntity finds it, or null for one sent to the world. */
    target(packet: FramePacket): PacketEntity | null {
        if (this.entity === undefined) {
            const view = packet.view!, w = this.at + 16;
            this.entity = packet.heardEntity(view.getUint32(w, true), view.getUint32(w + 4, true), view.getUint32(w + 8, true),
                                             view.getUint32(w + 12, true));
        }
        return this.entity;
    }
}


/** What a packet's header says. */
export interface PacketHeader {
    readonly gameHash: bigint;
    readonly inMatch: boolean;
    readonly tick: number;
    readonly alpha: number;
}

/**
 * The frame's packet, read in place. `parse` is called once a frame with where the program put it; the entities keep
 * their objects from frame to frame.
 */
export class FramePacket {
    constructor(private readonly host?: SimulatedHost) {}
    frame = 0;
    /** The last `Section.version` given. */
    private versions = 0;
    /** Each component's stamp and version, and the arrangement they were with, as its section was last read. */
    private readonly lastRead: ({ stamp: number; version: number; arrangement: number } | undefined)[] = [];
    view: DataView | null = null;
    /** What is here is the last build's, until a packet of the one in its place is read (hold). */
    held = false;
    header: PacketHeader | null = null;
    /** This frame's entities, in row order. */
    entities: PacketEntity[] = [];
    /** This frame's sections by their schema type, a component's own and its local fields' apart. */
    readonly sections = new Map<number, Section>();
    /** @internal Fast array mirror of `sections` indexed by schema type number. */
    sectionByType: (Section | undefined)[] = [];
    readonly localSections = new Map<number, Section>();
    /** Where this frame's STRINGS are (a byte offset of `view`): its entry count, then entries, then bytes; -1 for none. */
    strings = -1;
    /** @internal Cached STRINGS section layout for zero-allocation reads (`strings < 0` means none). */
    stringsCount = 0;
    /** @internal */
    stringsEntries = 0;
    /** @internal */
    stringsData = 0;
    /** The events this machine heard since the last packet, in order. */
    readonly heard: HeardEvent[] = [];
    /** Every entity of the last packet by its identity: the match's, and this machine's own, a namespace apart. */
    private readonly match = new Identities();
    private readonly own = new Identities();
    /** The stamp of `rows`. */
    private entitiesStamp = 0;
    /** The last packet's entity rows, ROW_WORDS words each. The program's memory itself is written again each frame. */
    private rows = new Uint32Array(0);
    /** The entities the last packet had from the first row that differs, while this one's are read. */
    private readonly before: (PacketEntity | undefined)[] = [];
    /**
     * Another number whenever `entities` isn't what it was: one came or went, moved to another row, or has another
     * owner or parent. A binding that worked something out from them needn't again until this changes.
     */
    arrangement = 0;
    /** Each type's rows, by its number: a component's own and its local fields' apart. */
    private readonly typeRows: (TypeRows | undefined)[] = [];
    private readonly localTypeRows: (TypeRows | undefined)[] = [];
    /** The entities the last parse found gone. */
    gone: PacketEntity[] = [];
    /** The entities the last parse found that no packet before had. */
    readonly fresh: PacketEntity[] = [];

    /**
     * The program this is of is going, and another build takes its place. With the same `layout` what the last frame
     * showed stays here to be read, and its entities stay the same objects; of another, nothing does.
     */
    hold(layout: boolean): void {
        this.gone.length = 0;
        this.fresh.length = 0;
        this.heard.length = 0;
        this.held = layout && this.view !== null;
        this.forget(); // The next program's stamps are its own
        if (this.held) {
            const { buffer, byteOffset, byteLength } = this.view!;
            this.view = new DataView(new Uint8Array(buffer, byteOffset, byteLength).slice().buffer);
            return;
        }
        this.view = null;
        this.sections.clear();
        this.sectionByType.length = 0;
        this.localSections.clear();
        this.strings = -1;
        this.stringsCount = 0;
        this.stringsEntries = 0;
        this.stringsData = 0;
    }

    /** What was read of the packets before says nothing of what is read from now on: another program's, or schema's. */
    forget(): void {
        this.entitiesStamp = 0;
        this.lastRead.length = 0;
        for (const kept of [...this.typeRows, ...this.localTypeRows]) if (kept) kept.stamp = 0;
        for (const section of this.sections.values()) {
            section.version = ++this.versions;
            section.cached = null;
        }
    }

    /** Whether a packet is of a match, and not of a machine in none yet. */
    static inMatch(bytes: Uint8Array | null): boolean {
        return bytes !== null && (u32(bytes, 20) & IN_MATCH) !== 0;
    }

    /** Reads a packet, which stays where it is until the next frame. What's wrong with one that isn't one. */
    parse(bytes: Uint8Array | null): string | null {
        this.frame++;
        this.held = false;
        this.gone.length = 0;
        this.fresh.length = 0;
        this.sections.clear();
        this.sectionByType.length = 0;
        this.localSections.clear();
        this.strings = -1;
        this.stringsCount = 0;
        this.stringsEntries = 0;
        this.stringsData = 0;
        this.heard.length = 0;
        if (this.past.size) this.past.clear();
        if (!bytes || bytes.length < HEADER) {
            this.view = null;
            this.header = null;
            this.entitiesStamp = 0;
            if (this.entities.length) {
                this.arrangement++;
                for (const entity of this.entities) this.retire(entity);
                this.entities.length = 0;
            }
            return null; // No packet yet (before the first frame): nothing to show
        }
        const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.length);
        if (view.getUint32(0, true) !== MAGIC || view.getUint32(4, true) !== VERSION) {
            return `game.js and the game program are from different builds (view packet version ${view.getUint32(4, true)}, ` +
                `expected ${VERSION}). Build the game again with the purr this package came with.`;
        }
        this.view = view;
        this.header = {
            gameHash: view.getBigUint64(8, true),
            inMatch: (view.getUint32(20, true) & IN_MATCH) !== 0,
            tick: view.getUint32(24, true),
            alpha: view.getFloat32(32, true),
        };
        const count = view.getUint32(36, true);
        const sectionCount = view.getUint32(40, true);
        const stamp = view.getUint32(ENTITIES_STAMP, true);
        if (!stamp || stamp !== this.entitiesStamp) this.readEntities(view, count);
        this.entitiesStamp = stamp;
        this.readSections(view, HEADER + count * ROW, sectionCount, bytes.length);
        return null;
    }

    /**
     * Re-reads the same frame's packet after `purr_page_view_again`: entities stay in the same rows, so `fresh`,
     * `gone`, `past` and `frame` stay intact while sections, strings and event offsets refresh from the rewritten
     * buffer. Falls back to a full `parse` if the entity count or game layout changed.
     */
    reread(bytes: Uint8Array | null): string | null {
        if (!bytes || bytes.length < HEADER || !this.view) return this.parse(bytes);
        const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.length);
        if (view.getUint32(0, true) !== MAGIC || view.getUint32(4, true) !== VERSION) {
            return `game.js and the game program are from different builds (view packet version ${view.getUint32(4, true)}, ` +
                `expected ${VERSION}). Build the game again with the purr this package came with.`;
        }
        const count = view.getUint32(36, true);
        const sectionCount = view.getUint32(40, true);
        const gameHash = view.getBigUint64(8, true);
        if (count !== this.entities.length || (this.header && this.header.gameHash !== gameHash)) {
            return this.parse(bytes);
        }
        this.view = view;
        this.header = {
            gameHash,
            inMatch: (view.getUint32(20, true) & IN_MATCH) !== 0,
            tick: view.getUint32(24, true),
            alpha: view.getFloat32(32, true),
        };
        this.sections.clear();
        this.sectionByType.length = 0;
        this.localSections.clear();
        this.strings = -1;
        this.stringsCount = 0;
        this.stringsEntries = 0;
        this.stringsData = 0;
        this.readSections(view, HEADER + count * ROW, sectionCount, bytes.length);
        return null;
    }

    private readSections(view: DataView, start: number, sectionCount: number, size: number): void {
        let heard = 0;
        // The sections, each from an 8-byte boundary
        let place = start;
        for (let s = 0; s < sectionCount && place + SECTION_HEADER <= size; s++) {
            place = (place + 7) & ~7;
            const kind = view.getUint32(place, true) as SectionKind;
            const type = view.getUint32(place + 4, true);
            const n = view.getUint32(place + 8, true);
            const stride = view.getUint32(place + 12, true);
            const bytes = view.getUint32(place + 16, true);
            const body = place + SECTION_HEADER;
            if (kind === SectionKind.Component || kind === SectionKind.ComponentLocal) {
                const values = (body + n * 4 + 7) & ~7;
                const stamp = view.getUint32(place + SECTION_STAMP, true);
                const version = kind === SectionKind.Component ? this.versionOf(type, stamp) : ++this.versions;
                const section: Section = { kind, type, count: n, stride, rows: body, values, stamp, version, known: null, cached: null };
                if (kind === SectionKind.Component) {
                    this.sections.set(type, section);
                    this.sectionByType[type] = section;
                } else {
                    this.localSections.set(type, section);
                }
            } else if (kind === SectionKind.Singleton || kind === SectionKind.SingletonLocal) {
                const section: Section = { kind, type, count: 1, stride, rows: 0, values: body, stamp: 0, version: ++this.versions,
                    known: null, cached: null };
                if (kind === SectionKind.Singleton) {
                    this.sections.set(type, section);
                    this.sectionByType[type] = section;
                } else {
                    this.localSections.set(type, section);
                }
            } else if (kind === SectionKind.Strings) {
                this.strings = place; // Its count is the section's
                this.stringsCount = n;
                this.stringsEntries = body;
                this.stringsData = body + n * 8;
            } else if (kind === SectionKind.Events) {
                heard = this.readHeard(view, body, n, bytes);
            }
            place = body + bytes;
        }
        this.heard.length = heard;
    }

    /** The `Section.version` of `type`'s, with `stamp`: the last one's where its bytes are, and the entities they may name. */
    private versionOf(type: number, stamp: number): number {
        const last = this.lastRead[type] ??= { stamp: 0, version: 0, arrangement: 0 };
        if (!stamp || stamp !== last.stamp || last.arrangement !== this.arrangement) last.version = ++this.versions;
        last.stamp = stamp;
        last.arrangement = this.arrangement;
        return last.version;
    }

    /**
     * EVENTS' records, each a 40-byte header and its value; a record that isn't whole ends them. Returns how many. A
     * packet written again holds the same ones, which stay the same objects: a method that hears one may be what asked.
     */
    private readHeard(view: DataView, body: number, count: number, bytes: number): number {
        let at = 0, i = 0;
        for (; i < count && at + EVENT_HEADER <= bytes; i++) {
            const record = view.getUint32(body + at, true);
            if (record < EVENT_HEADER || (record & 7) !== 0 || at + record > bytes) break;
            const p = body + at;
            if (i < this.heard.length) this.heard[i]!.moved(p);
            else this.heard.push(new HeardEvent(view.getUint32(p + 4, true), (view.getUint32(p + 8, true) & HEARD_VERIFIED) !== 0, p));
            at += record;
        }
        return i;
    }

    /**
     * The entity rows. A frame with the last one's rows ends at the comparison. In any other, the entities before the
     * first row that differs stay as they are, and the rest are found where the last packet had them, `shift` rows
     * further on: an entity that went moves every row after its own, and the one after it, looked up by its identity,
     * says how far. So a packet costs a look for each place where rows came or went, however many moved.
     */
    private readEntities(view: DataView, count: number): void {
        const rows = wordsAt(view, HEADER, count * ROW_WORDS);
        const entities = this.entities, last = this.rows;
        const priorCount = entities.length, both = Math.min(count, priorCount);
        const first = Math.floor(firstOther(rows, last, both * ROW_WORDS) / ROW_WORDS);
        if (first === count && count === priorCount) return;
        this.arrangement++;
        const before = this.before, moved = priorCount - first;
        for (let i = 0; i < moved; i++) before[i] = entities[first + i];
        entities.length = count;
        let shift = 0;
        for (let row = first; row < count; row++) {
            const w = row * ROW_WORDS;
            const b0 = rows[w]!, b1 = rows[w + 1]!, l0 = rows[w + 2]!, l1 = rows[w + 3]!;
            const flags = rows[w + FLAGS]!;
            const local = (flags & LOCAL) !== 0;
            const prior = row + shift, p = prior * ROW_WORDS;
            let entity: PacketEntity | undefined;
            if (prior >= first && prior < priorCount && last[p] === b0 && last[p + 1] === b1 && last[p + 2] === l0
                && last[p + 3] === l1 && ((last[p + FLAGS]! ^ flags) & LOCAL) === 0) {
                entity = before[prior - first]!;
            } else {
                entity = (local ? this.own : this.match).get(b0, b1, l0, l1);
                if (entity) {
                    shift = entity.row - row;
                } else {
                    entity = this.meet(new PacketEntity(local, [b0, b1, l0, l1], this.host));
                    shift--; // The row after it is where this one's would have been
                }
            }
            entity.row = row;
            entity.isOwner = (flags & MINE) !== 0;
            entity.parent = null;
            entities[row] = entity;
        }
        for (let i = 0; i < moved; i++) {
            const entity = before[i]!;
            if (entity.alive && entities[entity.row] !== entity) this.retire(entity);
            before[i] = undefined; // Not by its length, which would have the browser make its room again
        }
        this.rows = roomFor(last, count * ROW_WORDS);
        this.rows.set(rows.subarray(first * ROW_WORDS), first * ROW_WORDS);
        this.linkParents(); // A row before the first that differs may have a parent after it, so once all are in place
    }

    private linkParents(): void {
        const { rows, entities } = this, count = entities.length;
        for (let row = 0; row < count; row++) {
            const parent = rows[row * ROW_WORDS + PARENT]!;
            if (parent !== NONE) entities[row]!.parent = parent < count ? entities[parent]! : null;
        }
    }

    /**
     * @internal Each of `turned`, entities of this frame, is another one than the last packet's at its identity: those there
     * were are gone, and one that no packet had is at the row of each.
     */
    renew(turned: Iterable<PacketEntity>): void {
        for (const was of turned) {
            const { row, isOwner, local, words } = was;
            this.retire(was);
            const entity = this.meet(new PacketEntity(local, words, this.host));
            entity.row = row;
            entity.isOwner = isOwner;
            this.entities[row] = entity;
        }
        this.arrangement++;
        this.linkParents();
        for (const section of [...this.sections.values(), ...this.localSections.values()]) { // Values may name them
            section.version = ++this.versions;
            section.cached = null;
        }
    }

    /** An entity no packet before had. */
    private meet(entity: PacketEntity): PacketEntity {
        (entity.local ? this.own : this.match).add(entity);
        this.fresh.push(entity);
        return entity;
    }

    /** One no longer in the packet: gone, said in `gone` until the next parse. */
    private retire(entity: PacketEntity): void {
        entity.alive = false;
        entity.parent = null;
        (entity.local ? this.own : this.match).remove(entity);
        this.gone.push(entity);
    }

    /** The match's entity of this identity, when it's in this frame's packet; null for none (all zeros) or one gone. */
    entityOf(b0: number, b1: number, l0: number, l1: number): PacketEntity | null {
        if (!b0 && !b1 && !l0 && !l1) return null;
        return this.match.get(b0, b1, l0, l1) ?? null;
    }

    /** ...this machine's own entity of that identity (a `LocalEntity`). */
    localEntityOf(b0: number, b1: number, l0: number, l1: number): PacketEntity | null {
        return this.own.get(b0, b1, l0, l1) ?? null;
    }

    /**
     * The match's entity an event of this frame names: in the packet, gone in this frame, or (made and gone between two
     * frames) one the page never saw, gone already. null for none (all zeros).
     */
    heardEntity(b0: number, b1: number, l0: number, l1: number): PacketEntity | null {
        if (!b0 && !b1 && !l0 && !l1) return null;
        const live = this.match.get(b0, b1, l0, l1);
        if (live) return live;
        const past = this.past;
        if (!past.size) for (const entity of this.gone) if (!entity.local) past.add(entity);
        let entity = past.get(b0, b1, l0, l1);
        if (!entity) {
            entity = new PacketEntity(false, [b0, b1, l0, l1], this.host);
            entity.alive = false;
            past.add(entity);
        }
        return entity;
    }

    /**
     * The match's entities gone in this frame, once an event names one that isn't in the packet, and those its events
     * named that no packet had: one object each, for this frame.
     */
    private readonly past = new Identities();

    /** STRINGS' entry `handle` (its place + 1, as a field holds it): where its bytes are and how many; null for none. */
    entry(handle: number): { at: number; length: number } | null {
        const view = this.view;
        if (!handle || !view || this.strings < 0) return null;
        const count = view.getUint32(this.strings + 8, true);
        if (handle > count) return null;
        const entries = this.strings + SECTION_HEADER;
        const offset = view.getUint32(entries + (handle - 1) * 8, true);
        const length = view.getUint32(entries + (handle - 1) * 8 + 4, true);
        return { at: entries + count * 8 + offset, length };
    }

    /** @internal The entities that have `type` this frame, by their rows. */
    rowsOf(type: number, local = false): TypeRows {
        const all = local ? this.localTypeRows : this.typeRows;
        const kept = all[type] ??= { rows: new Uint32Array(0), count: 0, index: new Int32Array(0), version: 0, stamp: 0 };
        const section = this.view ? (local ? this.localSections.get(type) : this.sectionByType[type]) : undefined;
        if (section?.known) return kept;
        const count = section?.count ?? 0;
        const entities = this.entities.length;
        if (section?.stamp && section.stamp === kept.stamp && kept.index.length >= entities) {
            section.known = kept;
            return kept;
        }
        const rows = count ? wordsAt(this.view!, section!.rows, count) : null;
        if (count !== kept.count || (rows && firstOther(rows, kept.rows, count) !== count) || kept.index.length < entities) {
            kept.version++;
            kept.count = count;
            if (kept.index.length < entities) kept.index = new Int32Array(Math.max(entities, kept.index.length * 2));
            const index = kept.index.fill(-1);
            if (rows) {
                kept.rows = roomFor(kept.rows, count);
                kept.rows.set(rows);
                for (let i = 0; i < count; i++) if (rows[i]! < entities) index[rows[i]!] = i;
            }
        }
        kept.stamp = section?.stamp ?? 0;
        if (section) section.known = kept;
        return kept;
    }

    /** @internal Dense index (`0..section.count-1`) of `entity` in `section`, or `-1` if absent. */
    entryIndexOf(section: Section, entity: PacketEntity): number {
        const known = section.known ?? this.rowsOf(section.type, section.kind === SectionKind.ComponentLocal);
        return known.index[entity.row] ?? -1;
    }

    /** Where `entity`'s value of `type` is in this frame's packet (a byte offset of `view`), or -1 if it has none. */
    valueOf(type: number, entity: PacketEntity, local = false): number {
        const section = local ? this.localSections.get(type) : this.sectionByType[type];
        if (!section || !this.view || !entity.alive) return -1;
        const i = this.entryIndexOf(section, entity);
        return i < 0 ? -1 : section.values + i * section.stride;
    }

    /** The entities that have `type` this frame, in the packet's order. */
    entitiesWith(type: number, into: PacketEntity[]): PacketEntity[] {
        const { rows, count } = this.rowsOf(type);
        const entities = this.entities;
        let n = 0;
        for (let i = 0; i < count; i++) {
            const entity = entities[rows[i]!];
            if (entity) into[n++] = entity;
        }
        into.length = n;
        return into;
    }
}
