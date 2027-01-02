// Faithful in-memory mock of the page program's WASM exports (`compiler/cli/build.c` + `platform/src/embed.c`)
// for Node unit tests (`view_want.mjs`) and the repeatable `C11_frame_perf` benchmark (`bench.mjs`).
// Implements view packet v6, `purr_page_view_want` (64-bit word bitset + local/prefab layout), `purr_page_view_again`,
// and `gameHash` layout-change invalidation identically to `platform/src/embed.c`, and the work exports
// (`purr_page_work` and the rest, `workers.mjs`): a test finishes, refuses or drops each work itself.

import { pageHost } from '../../cmake/page_host.mjs';

const MAGIC = 0x56444954; // "TIDV"
const VERSION = 6;
const HEADER = 48;
const ROW = 32;
const SECTION_HEADER = 24;
const EVENT_HEADER = 40;
const NONE = 0xffffffff;

const INPUT_OFFSET = 64;
const INPUT_SIZE = 212 + 16 * 32 + 24;
const STATUS_OFFSET = 1024;
const STATUS_SIZE = 408;
const REFUSED_OFFSET = 2048;
const SCHEMA_OFFSET = 4096;
const SCRATCH_OFFSET = 65536;
const SCRATCH_LIMIT = 65536;
/** Where what the page passes in is when it's over SCRATCH_LIMIT (a worker's inputs): to 64 MiB, as purr_page_buffer gives. */
const BIG_SCRATCH_OFFSET = 16 << 20;
const BIG_SCRATCH_LIMIT = 64 << 20;
const PACKET_OFFSET = 131072;
/** Where a work's result is while the page reads it: past anything a test's frame packet reaches. */
const WORK_OFFSET = 8 << 20;
/** purr_embed_work_state (purr/embed.h). */
export const WORK = { UNKNOWN: 0, PENDING: 1, RESULT: 2, REFUSED: 3 };

const encoder = new TextEncoder();

/** Installs a minimal `window` stub on `globalThis` if running in Node (needed by `PageDevices`). */
export function ensureMockWindow() {
    if (typeof globalThis.window !== 'undefined') return () => {};
    const prev = globalThis.window;
    globalThis.window = {
        innerWidth: 1280,
        innerHeight: 720,
        document: { pointerLockElement: null },
        addEventListener() {},
        removeEventListener() {},
        dispatchEvent() { return true; },
    };
    return () => {
        if (prev === undefined) delete globalThis.window;
        else globalThis.window = prev;
    };
}

/** A `PurrPage` whose program has these exports, each frame of it `frame`'s: purr.js's own `Purr.host` over them. */
export function pageOver(exports, frame) {
    return { start: async () => {}, frame, exports: () => exports, memory: () => exports.memory, host: pageHost(exports, { frame }) };
}

/**
 * In-memory mock of `PurrPage` backed by a real `WebAssembly.Memory`.
 * `writeScene(writer)` is called on every `frame()` and `purr_page_view_again()` so the exact same world is
 * serialized through the active `wanted` bitset filter.
 */
export class MockEmbed {
    /**
     * Whether its packets say which of their parts are the last one's, by their stamps, as the program's do.
     * A benchmark of the page's own part leaves it out: it takes a copy of each.
     */
    static stamps = false;
    /** Each part of the last packet, by its type (the entities by -1), and its stamp. */
    parts = new Map();
    #stamp = 0;
    /** @type {WebAssembly.Memory} */
    wasmMemory;
    /** @type {import('../packages/cheetah/dist/simulation.js').Schema} */
    schema;
    /** @type {bigint} */
    gameHash;
    /** @type {number} */
    tick = 0;

    // Mirror of platform/src/embed.c's wanted_* state
    wantedWords = new BigUint64Array(0);
    wantedTypes = 0;
    wantedHash = 0n;
    lastLocalWords = new BigUint64Array(0);
    lastWantBytes = 0;

    // Instrumentation counters
    wantCalls = 0;
    againCalls = 0;
    frameCalls = 0;
    lastPacketSize = 0;
    lastSectionsWritten = [];
    allowAgain = true;
    exposeViewWant = true;
    exposeViewAgain = true;
    exposeWork = true;
    /** What the page last said of whether anything on it waits for confirmation: 1, 0, or null for nothing yet. */
    hearsVerified = null;

    // The work the page started (platform/src/embed.c's works): each its number, worker, priority and a copy of its
    // inputs, till the page ends it. A number's high half is `workHigh`, so a test sees both halves kept.
    /** @type {Map<bigint, { number: bigint, worker: number, priority: number, inputs: Uint8Array, state: number, result: Uint8Array | null }>} */
    works = new Map();
    workHigh = 0;
    workCalls = 0;
    workNextCalls = 0;
    workResultCalls = 0;
    workEndCalls = 0;
    workPriorityCalls = 0;
    workAgainCalls = 0;
    refusedWhy = '';
    #workLast = 0;
    #workDone = [];
    #workAsked = 0n;
    #workResultSize = 0;
    #workRead = null;

    #viewSize = 0;
    #schemaSize = 0;
    #hasFrame = false;
    #writeScene;

    constructor({ schema, gameHash = 0x123456789abcdef0n, memoryPages = 256, writeScene }) {
        this.wasmMemory = new WebAssembly.Memory({ initial: memoryPages, maximum: 2048 });
        this.schema = shaped(schema);
        this.gameHash = gameHash;
        this.#writeScene = writeScene;
        this.#writeSchema();
    }

    /** Updates schema + gameHash to simulate a hot-reload / layout change. */
    setLayout(schema, gameHash) {
        this.schema = shaped(schema);
        this.gameHash = gameHash;
        this.#writeSchema();
    }

    #writeSchema() {
        const encoded = encoder.encode(JSON.stringify(this.schema));
        this.#ensureCapacity(SCHEMA_OFFSET + encoded.length);
        new Uint8Array(this.wasmMemory.buffer, SCHEMA_OFFSET, encoded.length).set(encoded);
        this.#schemaSize = encoded.length;
    }

    #ensureCapacity(neededBytes) {
        const current = this.wasmMemory.buffer.byteLength;
        if (neededBytes <= current) return;
        const deltaPages = Math.ceil((neededBytes - current) / 65536);
        this.wasmMemory.grow(deltaPages);
    }

    /** The work the page started and hasn't ended, oldest first. */
    get pendingWork() {
        return [...this.works.values()].filter(w => w.state === WORK.PENDING);
    }

    /**
     * A work is done: `writeResult(writer)` writes its result's packet (one singleton section, the worker's result
     * type's), found by the page at its next frame.
     */
    finishWork(number, writeResult) {
        const work = this.works.get(BigInt(number));
        const writer = new PacketWriter(this, false, { at: WORK_OFFSET, all: true });
        writeResult(writer);
        const { size } = writer.finish();
        work.result = new Uint8Array(this.wasmMemory.buffer, WORK_OFFSET, size).slice();
        new Uint8Array(this.wasmMemory.buffer, WORK_OFFSET, size).fill(0xcd);
        this.#stopWork(work, WORK.RESULT);
    }

    /** The program didn't take it, and says `why` once asked what became of it. */
    refuseWork(number, why = "its values aren't what the running game's worker takes. Build the game again.") {
        const work = this.works.get(BigInt(number));
        work.why = why;
        this.#stopWork(work, WORK.REFUSED);
    }

    #stopWork(work, state) {
        work.state = state;
        this.#workDone.push(work.number);
    }

    /** Whether schema type `typeIndex` is included in the current packet (matching `embed.c:packet_wanted`). */
    isWanted(typeIndex) {
        const whole = this.schema.types.findIndex(type => type.local === typeIndex); // A local part comes with its component
        if (whole >= 0) typeIndex = whole;
        const filtered = this.wantedTypes > 0 && this.gameHash === this.wantedHash;
        if (!filtered || typeIndex >= this.wantedTypes) return true;
        const word = this.wantedWords[typeIndex >>> 6] ?? 0n;
        return ((word >> BigInt(typeIndex & 63)) & 1n) !== 0n;
    }

    /** The stamp of a part whose bytes are these: the last one's where they're the same, else another. */
    stampOf(part, bytes) {
        const last = this.parts.get(part);
        if (last && last.bytes.length === bytes.length && last.bytes.every((byte, i) => byte === bytes[i])) return last.stamp;
        this.parts.set(part, { bytes: bytes.slice(), stamp: ++this.#stamp });
        return this.#stamp;
    }

    /** Whether a value of the type has handles of the packet's own, which mean nothing in another. */
    hasHandles(type) {
        return this.schema.types[type].fields.some(f => ['text', 'list', 'map', 'grid'].includes(f.kind)
            || (f.kind === 'struct' && this.hasHandles(f.ref)));
    }

    #serialize(again) {
        const writer = new PacketWriter(this, again);
        this.#writeScene(writer);
        const { size, sectionsWritten } = writer.finish();
        this.#viewSize = size;
        this.lastPacketSize = size;
        this.lastSectionsWritten = sectionsWritten;
    }

    /** Returns a `PurrPage` compatible with `Simulation.create`. */
    page() {
        const self = this;
        const exportsObj = {
            memory: this.wasmMemory,
            purr_page_ready: () => 1,
            purr_page_input: () => INPUT_OFFSET,
            purr_page_frame_info: () => {},
            purr_page_status: () => {
                const view = new DataView(self.wasmMemory.buffer, STATUS_OFFSET, STATUS_SIZE);
                view.setUint32(0, 2, true); // connected
                view.setUint32(8, 1, true); // player 1
                new Uint8Array(self.wasmMemory.buffer, STATUS_OFFSET + 56, 1)[0] = 1; // server
                return STATUS_OFFSET;
            },
            purr_page_view: () => (self.#viewSize > 0 ? PACKET_OFFSET : 0),
            purr_page_view_size: () => self.#viewSize,
            purr_page_schema: () => SCHEMA_OFFSET,
            purr_page_schema_size: () => self.#schemaSize,
            purr_page_buffer: (size) => {
                if (size > BIG_SCRATCH_LIMIT) return 0;
                if (size <= SCRATCH_LIMIT) return SCRATCH_OFFSET;
                self.#ensureCapacity(BIG_SCRATCH_OFFSET + size);
                return BIG_SCRATCH_OFFSET;
            },
            purr_page_command: () => 1,
            purr_page_hears_verified: (hears) => { self.hearsVerified = hears; },
            purr_page_session_next: () => 0, // Nothing came of the session
        };
        if (this.exposeViewWant) {
            exportsObj.purr_page_view_want = (bitsPtr, types, prefabs) => {
                self.wantCalls++;
                if (!bitsPtr || !types) {
                    self.wantedTypes = 0;
                    self.wantedWords = new BigUint64Array(0);
                    self.lastLocalWords = new BigUint64Array(0);
                    self.lastWantBytes = 0;
                    return;
                }
                const words = (types + 63) >>> 6;
                const view = new DataView(self.wasmMemory.buffer, bitsPtr, words * 16 + ((prefabs + 63) >>> 6) * 8);
                const next = new BigUint64Array(words);
                const local = new BigUint64Array(words);
                for (let w = 0; w < words; w++) {
                    next[w] = view.getBigUint64(w * 8, true);
                    local[w] = view.getBigUint64((words + w) * 8, true);
                }
                self.wantedWords = next;
                self.lastLocalWords = local;
                self.wantedTypes = types;
                self.wantedHash = self.gameHash;
                self.lastWantBytes = words * 16;
            };
        }
        exportsObj.purr_page_refused = () => {
            const text = encoder.encode(`${self.refusedWhy}\0`);
            new Uint8Array(self.wasmMemory.buffer, REFUSED_OFFSET, text.length).set(text);
            return REFUSED_OFFSET;
        };
        if (this.exposeWork) {
            const numbered = (low, high) => BigInt(low >>> 0) | BigInt(high >>> 0) << 32n;
            exportsObj.purr_page_work = (worker, priority, value, size) => {
                self.workCalls++;
                if (worker >= (self.schema.workers?.length ?? 0) || (!value && size)) return Number(self.#workAsked = 0n);
                const number = self.#workAsked = BigInt(++self.#workLast) | BigInt(self.workHigh) << 32n;
                // Copied, as purr_embed_work copies them: the page's buffer is its own again as this returns
                const inputs = new Uint8Array(self.wasmMemory.buffer, value, size).slice();
                self.works.set(number, { number, worker, priority, inputs, state: WORK.PENDING, result: null });
                return Number(number & 0xffffffffn);
            };
            // purr_embed_work_again: the worker of a name and shape a build before this one's had, whatever its place here
            exportsObj.purr_page_work_again = (name, shapeLow, shapeHigh, priority, value, size) => {
                const text = new Uint8Array(self.wasmMemory.buffer);
                const worker = new TextDecoder().decode(text.slice(name, text.indexOf(0, name)));
                const place = self.schema.workers.findIndex(w => w.name === worker);
                const shape = (BigInt(shapeHigh >>> 0) << 32n | BigInt(shapeLow >>> 0)).toString(16).toUpperCase().padStart(16, '0');
                const low = exportsObj.purr_page_work(place < 0 ? 0 : place, priority, value, size);
                const number = self.#workAsked;
                self.workAgainCalls++;
                if (place < 0) self.refuseWork(number, 'the game was built again while it ran, and the new build has no such worker.');
                else if (self.schema.workers[place].shape !== shape) {
                    self.refuseWork(number, "the game was built again while it ran, and the new build's worker takes or returns other values. Start it again.");
                }
                return low;
            };
            exportsObj.purr_page_work_next = () => {
                self.workNextCalls++;
                self.#workAsked = self.#workDone.shift() ?? 0n;
                return Number(self.#workAsked & 0xffffffffn);
            };
            exportsObj.purr_page_work_high = () => Number(self.#workAsked >> 32n);
            exportsObj.purr_page_work_result = (low, high) => {
                self.workResultCalls++;
                const work = self.works.get(numbered(low, high));
                self.#workResultSize = 0;
                if (!work) return WORK.UNKNOWN;
                self.refusedWhy = work.state === WORK.REFUSED ? work.why : '';
                if (work.state === WORK.RESULT) {
                    self.#ensureCapacity(WORK_OFFSET + work.result.length);
                    new Uint8Array(self.wasmMemory.buffer, WORK_OFFSET, work.result.length).set(work.result);
                    self.#workResultSize = work.result.length;
                    self.#workRead = work;
                }
                return work.state;
            };
            exportsObj.purr_page_work_result_bytes = () => (self.#workResultSize ? WORK_OFFSET : 0);
            exportsObj.purr_page_work_result_size = () => self.#workResultSize;
            exportsObj.purr_page_work_end = (low, high) => {
                self.workEndCalls++;
                const work = self.works.get(numbered(low, high));
                if (!work) return;
                self.works.delete(work.number);
                // Gone, as purr_embed_work_end takes it out: purr_page_work_next never gives its number after this
                self.#workDone = self.#workDone.filter(number => number !== work.number);
                // Its result is freed: bytes read after this aren't the result's
                if (self.#workRead === work) {
                    new Uint8Array(self.wasmMemory.buffer, WORK_OFFSET, work.result.length).fill(0xcd);
                    self.#workRead = null;
                }
            };
            // purr_embed_work_priority: work that hasn't stopped takes it, and any other is left as it is
            exportsObj.purr_page_work_priority = (low, high, priority) => {
                self.workPriorityCalls++;
                const work = self.works.get(numbered(low, high));
                if (work?.state === WORK.PENDING) work.priority = priority;
            };
        }
        if (this.exposeViewAgain) {
            exportsObj.purr_page_view_again = () => {
                self.againCalls++;
                if (!self.#hasFrame || !self.allowAgain) return 0;
                self.#serialize(true);
                return 1;
            };
        }
        return pageOver(exportsObj, () => {
            self.frameCalls++;
            self.tick++;
            self.#hasFrame = true;
            self.#serialize(false);
        });
    }

    ensurePacketCapacity(bytes, at = PACKET_OFFSET) {
        this.#ensureCapacity(at + bytes);
    }
}

/** Writes a view packet v6 directly into `MockEmbed`'s WASM linear memory, honoring `embed.isWanted(type)`. */
export class PacketWriter {
    #embed;
    #count = 0;
    #sectionCount = 0;
    #sectionsWritten = [];
    #strings = [];
    #pos = HEADER;
    #view;
    #at;
    #all;
    again;

    /** `at`: where in the program's memory it's written (the frame's packet's place). `all`: with no type left out. */
    constructor(embed, again, { at = PACKET_OFFSET, all = false } = {}) {
        this.#embed = embed;
        this.#at = at;
        this.#all = all;
        this.again = again;
        embed.ensurePacketCapacity(65536, at);
        this.#view = new DataView(embed.wasmMemory.buffer, at);
    }

    get #stamps() { return MockEmbed.stamps && this.#at === PACKET_OFFSET; }
    #bytes(from, to) { return new Uint8Array(this.#embed.wasmMemory.buffer, this.#at + from, to - from); }

    #reserve(extra) {
        const needed = this.#pos + extra + 64;
        if (this.#at + needed > this.#embed.wasmMemory.buffer.byteLength) {
            this.#embed.ensurePacketCapacity(needed, this.#at);
            this.#view = new DataView(this.#embed.wasmMemory.buffer, this.#at);
        }
    }

    /** Adds raw bytes (a list's elements, a map's entries) and returns their 1-based handle for `STRINGS`. */
    internBytes(bytes) {
        this.#strings.push(bytes);
        return this.#strings.length;
    }

    /** Adds an interned string and returns its 1-based handle for `STRINGS`. */
    internString(text) {
        const bytes = encoder.encode(text);
        this.#strings.push(bytes);
        return this.#strings.length;
    }

    /**
     * Writes `count` entity rows (call once before any section), each `id`'s (its row + 1), whose identity is
     * [1, 0, id, 0]: like entities a game makes in one tick, they differ in their lineage alone.
     */
    writeEntities(count, fillRow) {
        this.#count = count;
        this.#reserve(count * ROW);
        const view = this.#view;
        for (let row = 0; row < count; row++) {
            const at = HEADER + row * ROW;
            let id = row + 1;
            let flags = 0;
            let parent = NONE;
            if (fillRow) {
                const info = fillRow(row);
                if (info) {
                    id = info.id ?? id;
                    flags = info.flags ?? 0;
                    parent = info.parent ?? NONE;
                }
            }
            view.setUint32(at, 1, true);
            view.setUint32(at + 4, 0, true);
            view.setUint32(at + 8, id, true);
            view.setUint32(at + 12, 0, true);
            view.setUint32(at + 16, flags, true);
            view.setUint32(at + 20, 0, true);
            view.setUint32(at + 24, parent, true);
            view.setUint32(at + 28, 0, true);
        }
        this.#pos = HEADER + count * ROW;
    }

    /** Writes a Component section (kind 1; 3 for `local`, a component's own local fields) if `typeIndex` is wanted by `purr_page_view_want`. */
    writeComponent(typeIndex, stride, rows, writeValue, { local = false } = {}) {
        if (!this.#embed.isWanted(typeIndex)) return false;
        this.#pos = (this.#pos + 7) & ~7;
        const n = rows.length;
        const body = this.#pos + SECTION_HEADER;
        const values = (body + n * 4 + 7) & ~7;
        const bytes = (values - body) + n * stride;
        this.#reserve(SECTION_HEADER + bytes + 8);
        const view = this.#view;
        view.setUint32(this.#pos, local ? 3 : 1, true); // Component or ComponentLocal
        view.setUint32(this.#pos + 4, typeIndex, true);
        view.setUint32(this.#pos + 8, n, true);
        view.setUint32(this.#pos + 12, stride, true);
        view.setUint32(this.#pos + 16, bytes, true);
        view.setUint32(this.#pos + 20, 0, true);
        for (let i = 0; i < n; i++) {
            const row = rows[i];
            view.setUint32(body + i * 4, row, true);
            writeValue(view, values + i * stride, row, i);
        }
        this.#pos = body + bytes;
        if (this.#stamps && !this.#embed.hasHandles(typeIndex)) {
            view.setUint32(body - 4, this.#embed.stampOf(typeIndex, this.#bytes(body - SECTION_HEADER, body + bytes)), true);
        }
        this.#sectionCount++;
        this.#sectionsWritten.push(typeIndex);
        return true;
    }

    /** Fast path for dense component present on all `count` rows `[0..count-1]`. */
    writeDenseComponent(typeIndex, stride, count, writeAll) {
        if (!this.#embed.isWanted(typeIndex)) return false;
        this.#pos = (this.#pos + 7) & ~7;
        const body = this.#pos + SECTION_HEADER;
        const values = (body + count * 4 + 7) & ~7;
        const bytes = (values - body) + count * stride;
        this.#reserve(SECTION_HEADER + bytes + 8);
        const view = this.#view;
        view.setUint32(this.#pos, 1, true); // Component
        view.setUint32(this.#pos + 4, typeIndex, true);
        view.setUint32(this.#pos + 8, count, true);
        view.setUint32(this.#pos + 12, stride, true);
        view.setUint32(this.#pos + 16, bytes, true);
        view.setUint32(this.#pos + 20, 0, true);
        for (let i = 0; i < count; i++) view.setUint32(body + i * 4, i, true);
        writeAll(view, values, count, stride);
        this.#pos = body + bytes;
        this.#sectionCount++;
        this.#sectionsWritten.push(typeIndex);
        return true;
    }

    /** Writes a Singleton section (kind 2) if `typeIndex` is wanted. */
    writeSingleton(typeIndex, stride, writeValue) {
        if (!this.#all && !this.#embed.isWanted(typeIndex)) return false;
        this.#pos = (this.#pos + 7) & ~7;
        const body = this.#pos + SECTION_HEADER;
        this.#reserve(SECTION_HEADER + stride + 8);
        const view = this.#view;
        view.setUint32(this.#pos, 2, true); // Singleton
        view.setUint32(this.#pos + 4, typeIndex, true);
        view.setUint32(this.#pos + 8, 1, true);
        view.setUint32(this.#pos + 12, stride, true);
        view.setUint32(this.#pos + 16, stride, true);
        view.setUint32(this.#pos + 20, 0, true);
        writeValue(view, body);
        this.#pos = body + stride;
        this.#sectionCount++;
        this.#sectionsWritten.push(typeIndex);
        return true;
    }

    /** Writes an Events section (kind 6) containing only events whose typeIndex is wanted. */
    writeEvents(events) {
        const kept = events.filter(e => this.#embed.isWanted(e.type));
        if (!kept.length) return false;
        this.#pos = (this.#pos + 7) & ~7;
        let total = 0;
        const sizes = kept.map(e => {
            const rec = (EVENT_HEADER + e.size + 7) & ~7;
            total += rec;
            return rec;
        });
        const body = this.#pos + SECTION_HEADER;
        this.#reserve(SECTION_HEADER + total + 8);
        const view = this.#view;
        view.setUint32(this.#pos, 6, true); // Events
        view.setUint32(this.#pos + 4, 0, true);
        view.setUint32(this.#pos + 8, kept.length, true);
        view.setUint32(this.#pos + 12, 0, true);
        view.setUint32(this.#pos + 16, total, true);
        view.setUint32(this.#pos + 20, 0, true);
        let at = body;
        for (let i = 0; i < kept.length; i++) {
            const e = kept[i];
            const rec = sizes[i];
            view.setUint32(at, rec, true);
            view.setUint32(at + 4, e.type, true);
            view.setUint32(at + 8, (e.predicted ? 1 : 0) | (e.verified ? 2 : 0), true);
            view.setUint32(at + 12, this.#embed.tick, true);
            const t = e.target ?? [0, 0, 0, 0];
            view.setUint32(at + 16, t[0], true);
            view.setUint32(at + 20, t[1], true);
            view.setUint32(at + 24, t[2], true);
            view.setUint32(at + 28, t[3], true);
            view.setUint32(at + 32, 0, true);
            view.setUint32(at + 36, 0, true);
            if (e.write) e.write(view, at + EVENT_HEADER);
            at += rec;
        }
        this.#pos = body + total;
        this.#sectionCount++;
        return true;
    }

    finish() {
        if (this.#strings.length) {
            this.#pos = (this.#pos + 7) & ~7;
            let rawBytes = 0;
            const offsets = this.#strings.map(b => {
                const off = rawBytes;
                rawBytes += (b.length + 7) & ~7;
                return off;
            });
            const body = this.#pos + SECTION_HEADER;
            const tableBytes = this.#strings.length * 8;
            const bytes = tableBytes + rawBytes;
            this.#reserve(SECTION_HEADER + bytes + 8);
            const view = this.#view;
            view.setUint32(this.#pos, 5, true); // Strings
            view.setUint32(this.#pos + 4, 0, true);
            view.setUint32(this.#pos + 8, this.#strings.length, true);
            view.setUint32(this.#pos + 12, 0, true);
            view.setUint32(this.#pos + 16, bytes, true);
            view.setUint32(this.#pos + 20, 0, true);
            for (let i = 0; i < this.#strings.length; i++) {
                view.setUint32(body + i * 8, offsets[i], true);
                view.setUint32(body + i * 8 + 4, this.#strings[i].length, true);
            }
            const raw = new Uint8Array(this.#embed.wasmMemory.buffer, this.#at + body + tableBytes, rawBytes);
            for (let i = 0; i < this.#strings.length; i++) raw.set(this.#strings[i], offsets[i]);
            this.#pos = body + bytes;
            this.#sectionCount++;
        }
        const view = this.#view;
        view.setUint32(0, MAGIC, true);
        view.setUint32(4, VERSION, true);
        view.setBigUint64(8, this.#embed.gameHash, true);
        view.setUint32(16, 0, true);
        view.setUint32(20, 1, true); // inMatch
        view.setUint32(24, this.#embed.tick, true);
        view.setUint32(28, this.#embed.tick, true);
        view.setFloat32(32, 1.0, true);
        view.setUint32(36, this.#count, true);
        view.setUint32(40, this.#sectionCount, true);
        view.setUint32(44, this.#stamps ? this.#embed.stampOf(-1, this.#bytes(HEADER, HEADER + this.#count * ROW)) : 0, true);
        return { size: this.#pos, sectionsWritten: this.#sectionsWritten };
    }
}

/**
 * What a field of a test's schema holds, for its `is`: `is: map(text, list(int))`. A number, a vector, a text, an entity,
 * an enum and a struct are known by the field's own `kind`, `dim` and `ref`, and need none.
 */
const lanes = (kind, dim, bytes) => ({ type: dim > 1 ? `${kind}${dim}` : kind, kind, dim, size: dim * bytes });
export const byte = { type: 'byte', kind: 'byte', dim: 1, size: 1 };
export const int = lanes('int', 1, 4), float = lanes('float', 1, 4), float3 = lanes('float', 3, 4);
export const text = { type: 'string', kind: 'text', dim: 0, size: 8 };
export const char = { type: 'char', kind: 'char', dim: 0, size: 4 };
export const color = { type: 'Color', kind: 'color', dim: 0, size: 16 };
export const rect = { type: 'Rect', kind: 'rect', dim: 0, size: 16 };
export const matrix = dim => ({ type: `float${dim}x${dim}`, kind: 'matrix', dim, size: dim * dim * 4 });
export const list = item => ({ type: `List<${item.type}>`, kind: 'list', dim: 0, size: 8, item });
export const map = (item, value) => ({ type: `Map<${item.type}, ${value.type}>`, kind: 'map', dim: 0, size: 32, item, value });
export const set = item => ({ type: `Set<${item.type}>`, kind: 'set', dim: 0, size: 32, item });
export const array = (item, count) => ({ type: `${item.type}[${count}]`, kind: 'array', dim: 0, size: item.size * count, count, item });
export const grid = item => ({ type: `Grid2<${item.type}>`, kind: 'grid', dim: 0, size: 32, item });
/** A struct, an enum or a `T?` of the schema's, by its name: `struct('Aimed')`. */
export const struct = type => ({ type, kind: 'struct', dim: 0 });
export const member = type => ({ type, kind: 'enum', dim: 0 });
export const optional = (type, item) => ({ type, kind: 'optional', dim: 0, item });
/** A struct the test's schema has no type for, where only its size counts: what a list of the engine's own holds. */
export const sized = (type, size) => ({ type, kind: 'other', dim: 0, size });

const quaternion = { type: 'quaternion', kind: 'quaternion', dim: 0, size: 16 };
const entity = { type: 'Entity', kind: 'entity', dim: 0, size: 16 };
// First in every schema and in this order, so a type two schemas share has one place for each
const COMMON = [{ type: 'bool', kind: 'bool', dim: 0, size: 1 }, byte, { type: 'long', kind: 'long', dim: 1, size: 8 }, text, entity, quaternion,
    ...['int', 'float', 'double'].flatMap(kind => [1, 2, 3, 4].map(dim => lanes(kind, dim, kind === 'double' ? 8 : 4)))];

/** `schema` with its table of shapes, as the program writes one (purr_schema_json), and each field's place in it. */
export function shaped(schema) {
    if (schema.shapes) return schema;
    const { types, enums = [] } = schema, shapes = [];
    const put = of => {
        const named = of.kind === 'struct' || of.kind === 'optional' ? types : of.kind === 'enum' ? enums : null;
        const ref = named ? named.findIndex(t => t.name === of.type) : -1;
        const had = shapes.findIndex(s => s.type === of.type && s.kind === of.kind);
        if (had >= 0) return had;
        const item = of.item ? put(of.item) : -1, value = of.value ? put(of.value) : -1;
        return shapes.push({ type: of.type, kind: of.kind, dim: of.dim, size: of.size ?? named[ref].size, count: of.count ?? 0, ref, item, value }) - 1;
    };
    COMMON.forEach(put);
    const of = f => {
        if (f.is) return f.is;
        if (f.ref >= 0) return f.kind === 'list' ? list(struct(types[f.ref].name)) : struct(types[f.ref].name);
        if (f.kind === 'enum') return member(f.type);
        const known = f.type === 'quaternion' ? quaternion : COMMON.find(s => s.kind === f.kind && (s.dim <= 1 ? 1 : s.dim) === f.dim);
        if (!known) throw new Error(`Say what ${f.name} (${f.type}) of the test's schema holds: is: list(int)`);
        return known;
    };
    for (const type of types) for (const f of type.fields) f.shape = put(of(f));
    schema.shapes = shapes;
    return schema;
}

/** Standard Transform schema type matching `web/packages/three/src/index.ts`. */
export const TRANSFORM_TYPE = {
    name: 'Transform',
    kind: 'component',
    size: 40,
    fields: [
        { name: 'localPosition', type: 'float3', kind: 'float', dim: 3, ref: -1, offset: 0, size: 12, element: 0 },
        { name: 'localRotation', type: 'quaternion', kind: 'float', dim: 4, ref: -1, offset: 12, size: 16, element: 0 },
        { name: 'localScale', type: 'float3', kind: 'float', dim: 3, ref: -1, offset: 28, size: 12, element: 0 },
    ],
};
