// A match played from code: a new one, or a recorded one whose players are taken over at any tick. It runs in a replay
// file, which has the game's whole simulation and nothing of the machine it's on, and what comes of it is a recording like
// any other. Nothing of Node's here, so a page plays one too.
import { host, readReplayFile, type ReplayParts } from "./file.js";
import type { ReplayMatch } from "./replay.js";
import { readResult } from "./result.js";

/** A value as the game's code has it: a vector as `{ x, y }` (or `[x, y]`, to send one), an enum by its member's name, an entity as `"12/3"`. */
export type Value = null | boolean | number | bigint | string | Value[] | { [field: string]: Value };
/** Values by the names of their fields. */
export type Fields = { [field: string]: Value };

/** A field a player can send. */
export interface Control {
    /** What you call it by: the field's name, or in Unity and Godot what your code reads there, like `jump.performed`. */
    name: string;
    /** @internal The field's own name, where that isn't it. */
    field?: string;
    /** `bool`, `int`, `float`, `float2`, `quaternion`, `string`, `enum`, `flags`, `player`, `entity`, `struct`, `list`, `array`, `camera`... */
    type: string;
    /** The members of an `enum` or of `flags`. */
    values?: string[];
    /** What a `list` or an `array` holds. */
    of?: Omit<Control, "name">;
    /** How many an `array` holds. */
    length?: number;
    /** The fields of a `struct`. */
    fields?: Control[];
    /** Whether it may be left out. */
    optional?: boolean;
}

/** What a player of the game can do. */
export interface Controls {
    /** The seats a match has. */
    players: number;
    /** The game's own ticks a second. */
    tickRate: number;
    /** The input's fields, and the keys, buttons and sticks the match's code reads, like `keyboard.space`. Empty for a game played with commands alone. */
    input: Control[];
    /** The commands a player can send, and what each one takes. */
    commands: { name: string; fields: Control[] }[];
}

/** How a new match starts. */
export interface NewPlay {
    /** Who is in the match from its first tick: that many, from player 1 on, or their numbers. 1 when left out. */
    players?: number | number[];
    /** From 1 to 2147483647. 1 when left out. */
    seed?: number;
    /** The game's own when left out. */
    tickRate?: number | null;
}

/** How a match is played. */
export interface PlayOptions {
    /** Copies of the match kept to `rewind` from. Each takes the memory the match does. 4 when left out. */
    checkpoints?: number;
}

/** A played match as `Replay.run`, `PlayableBuild.resume` and the replay viewer take one. */
export interface PlayedRecording {
    /** What the recording says of the match. */
    match: ReplayMatch;
    /** Every player's inputs, tick by tick. */
    inputs: Uint8Array;
}

/** What a recorded match says of itself. One still being played has nulls in it, and can't be resumed. */
export type Recorded = { [K in keyof ReplayMatch]: ReplayMatch[K] | null };

interface PlayExports {
    memory: WebAssembly.Memory;
    purr_replay_rate(rate: number): void;
    purr_replay_begin(ticks: number, players: number, seed: number, capacity: number, inputs: number, pack: number): number;
    purr_replay_schema(): number;
    purr_replay_state(): number;
    purr_replay_result?(): number;
    purr_play_error(): number;
    purr_play_schema(): number;
    purr_play_begin(seed: number, pack: number): number;
    purr_play_open(): number;
    purr_play_seat(seat: number, does: number): number;
    purr_play_text(size: number): number;
    purr_play_input(seat: number): number;
    purr_play_command(seat: number): number;
    purr_play_tick(): number;
    purr_play_row(): number;
    purr_play_state(): number;
}

const { rawJSON } = JSON as unknown as { rawJSON(text: string): unknown };
const COMPACT = 0x80000000, PAGE = 65536;
const FOLLOW = 0, TAKE = 1, LEAVE = 2;
const hex = (bytes: Uint8Array) => Array.from(bytes, b => b.toString(16).padStart(2, "0")).join("");
const bytesOf = (text: string) => Uint8Array.from(text.match(/../g) ?? [], b => parseInt(b, 16));

/**
 * The one of `names` that `said` means: `Rename`, `Names.Rename` or `Lobby.Names.Rename` is `Lobby.Names_Rename`, as a class's
 * command is called in the match, where no other fits.
 */
function meant(names: readonly string[], said: string, what: string): string {
    if (names.includes(said)) return said;
    const parted = (name: string) => `.${name.replaceAll("_", ".")}`, fits = names.filter(name => parted(name).endsWith(parted(said)));
    if (fits.length === 1) return fits[0]!;
    if (fits.length) throw new Error(`This game has more than one ${what} "${said}": ${fits.join(", ")}. Say which.`);
    throw new Error(`This game has no ${what} "${said}". It has ${names.join(", ") || "none"}.`);
}

/** An instance of the module, which has the whole match in its memory. */
class Guest {
    readonly run: PlayExports;
    constructor(private readonly parts: ReplayParts, memory?: Uint8Array) {
        this.run = new WebAssembly.Instance(parts.module, host).exports as unknown as PlayExports;
        if (!memory) return;
        const more = memory.length - this.run.memory.buffer.byteLength;
        if (more > 0) this.run.memory.grow(more / PAGE);
        new Uint8Array(this.run.memory.buffer).set(memory);
    }
    copy(): Uint8Array {
        return new Uint8Array(this.run.memory.buffer).slice();
    }
    again(memory: Uint8Array): Guest {
        return new Guest(this.parts, memory);
    }
    /** `{u32 size; bytes}` at `at`, copied out. */
    sized(at: number): Uint8Array {
        const size = new DataView(this.run.memory.buffer).getUint32(at >>> 0, true);
        return new Uint8Array(this.run.memory.buffer, (at >>> 0) + 4, size).slice();
    }
    text(at: number): string {
        return new TextDecoder().decode(this.sized(at));
    }
    /** What a call gave, or the reason it gave nothing, thrown. */
    did(at: number): number {
        if (at) return at >>> 0;
        throw new Error(this.text(this.run.purr_play_error()));
    }
    put(at: number, ...parts: Uint8Array[]): void {
        const memory = new Uint8Array(this.run.memory.buffer);
        for (const part of parts) {
            memory.set(part, at);
            at += part.length;
        }
    }
    say(value: unknown): void {
        // A `long` can have more digits than a number keeps
        const text = new TextEncoder().encode(JSON.stringify(value, (_, v: unknown) => typeof v === "bigint" ? rawJSON(String(v)) : v));
        this.put(this.did(this.run.purr_play_text(text.length)), text);
    }
}

/** A build of the game that matches can be played in: its replay file (`.prw`), made by `purr replay`. */
export class PlayableBuild {
    /** What a player can do in it, by the names the game's code has. */
    readonly controls: Controls;

    private constructor(private readonly parts: ReplayParts) {
        const guest = new Guest(parts), { input, ...rest } = JSON.parse(guest.text(guest.run.purr_play_schema())) as Omit<Controls, "input"> & { input: Control[] | null };
        this.controls = { players: rest.players, tickRate: rest.tickRate, input: input ?? [], commands: rest.commands };
    }

    /** Reads a replay file. Throws when it isn't one, or is of a version of Cheetah whose matches can only be watched. */
    static async load(file: Uint8Array): Promise<PlayableBuild> {
        const parts = await readReplayFile(file);
        if (!parts.exports.has("purr_play_open"))
            throw new Error("This replay file's matches can only be watched. Make it again with a newer `purr replay` to play them.");
        return new PlayableBuild(parts);
    }

    /** A new match, before its first tick. Whoever is in it is controlled from the start, and holds nothing. */
    start({ players = 1, seed = 1, tickRate }: NewPlay = {}, options?: PlayOptions): PlayedMatch {
        const seats = this.controls.players;
        if (seats < 2) throw new Error("This game is for one player, and a match has seats for two at least. Raise the game's max players to play it here.");
        if (!Number.isInteger(seed) || seed < 1 || seed > 0x7fffffff) throw new Error("A match's seed is a whole number from 1 to 2147483647.");
        const guest = new Guest(this.parts), { pack } = this.parts;
        guest.run.purr_replay_rate(tickRate ?? 0);
        const at = guest.run.purr_play_begin(seed, pack.length) >>> 0;
        if (!at) throw new Error("There is no memory for this match.");
        const build = hex(new Uint8Array(guest.run.memory.buffer, at, 32));
        guest.put(at + 64, pack);
        guest.did(guest.run.purr_play_open());
        const match = new PlayedMatch(guest, this.controls, { build, seed, tickRate: tickRate ?? null, seats }, options);
        for (const player of typeof players === "number" ? Array.from({ length: players }, (_, i) => i + 1) : players) match.control(player);
        return match;
    }

    /**
     * A recorded match, before its first tick. Its players do what they did, until you `control` one. `match` and its
     * `inputs` are what `ConsensusServer` gives, or a `PlayedMatch`'s `recording()`.
     */
    resume(match: Recorded, inputs: Uint8Array, options?: PlayOptions): PlayedMatch {
        const { build, seats, seed, ticks, tickRate } = match;
        if (build === null || seats === null || seed === null || ticks === null || !match.inputs)
            throw new Error("This match has no recording: it's still being played, or never was.");
        const { format, sha256 } = match.inputs;
        if (format !== 3 && format !== 4) throw new Error(`These inputs are of format ${format}, which this version doesn't read. Update @purrnet/consensus.`);
        const guest = new Guest(this.parts), { pack } = this.parts;
        guest.run.purr_replay_rate(tickRate ?? 0);
        const at = guest.run.purr_replay_begin(ticks, format === 4 ? (seats | COMPACT) >>> 0 : seats, seed, seats, inputs.length, pack.length) >>> 0;
        if (!at) throw new Error("This is no match of this build: it has other seats, or inputs no match can have.");
        guest.put(at, bytesOf(build), bytesOf(sha256), inputs, pack);
        guest.did(guest.run.purr_play_open());
        return new PlayedMatch(guest, this.controls, { build, seed, tickRate, seats }, options);
    }
}

type Told = { seat: number; does: number } | { seat: number; input: Fields } | { seat: number; command: [string, string | null, Fields] };
interface Column { name: string; type: string; offset: number; values?: Record<string, string> }
interface StateType { kind: "singleton" | "input" | "component"; name: string; camera?: boolean; rowSize: number; columns: Column[]; managed: { name: string }[] }
/** The match as its state was last asked for: singletons and inputs under one key each, components by entity. */
type Known = Map<string, Map<string, Fields>>;

/** A match between two ticks. A player is their `PlayerID`'s number, from 1. Each call that can't be done throws why. */
export class PlayedMatch {
    private readonly rows: Uint8Array[] = [];
    /** What was told before each tick, to run it again. */
    private readonly told: Told[][] = [[]];
    private kept: { tick: number; memory: Uint8Array; known: Known }[] = [];
    private every = 300;
    private types: StateType[] | null = null;
    private known: Known = new Map();
    private fresh = false;
    private last = 0n;
    private readonly checkpoints: number;

    /** @internal */
    constructor(private guest: Guest, /** What a player can do in it. */ readonly controls: Controls, private readonly of: Omit<ReplayMatch, "ticks" | "inputs">, options: PlayOptions = {}) {
        this.checkpoints = Math.max(1, options.checkpoints ?? 4);
        this.keep();
    }

    /** How many ticks have run. */
    get tick(): number { return this.rows.length; }
    /** The match's hash after the last tick: the same for the same match on every machine. 0 before the first. */
    get hash(): bigint { return this.last; }
    /** Whether the game finished the match. It has no more ticks then. */
    get finished(): boolean { return this.stands().finished; }
    /** Whether the recording has no more ticks, or there is none. Whoever followed it let go of everything, and is still there. */
    get recordingOver(): boolean { return this.stands().over; }
    /** Who is in the match. */
    get players(): number[] { return this.stands().active; }
    /** Who you control. */
    get controlled(): number[] { return this.stands().taken; }

    /**
     * Takes a player over from the next tick on. They let go of whatever they held, and what they did in the recording from
     * here no longer counts. One who isn't in the match joins it.
     */
    control(player: number): this { return this.tell({ seat: player - 1, does: TAKE }); }
    /** Gives a player back to the recording, which goes on as if they had never been taken. Where they are in the match stays. */
    follow(player: number): this { return this.tell({ seat: player - 1, does: FOLLOW }); }
    /** Has a player you control leave the match, as one who quits. `control` brings them back. */
    leave(player: number): this { return this.tell({ seat: player - 1, does: LEAVE }); }

    /**
     * What a player you control holds from the next tick on, until you say otherwise: `{ move: [1, 0], jump: true }`. Fields
     * you leave out stay as they are.
     */
    input(player: number, fields: Fields): this { return this.tell({ seat: player - 1, input: fields }); }

    /** Sends a command as a player you control, for the next tick: `Rename`, or `Names.Rename` where another class has one too. `target` is the entity it's sent to, for one that has one. */
    command(player: number, name: string, values: Fields = {}, target: string | null = null): this {
        const { commands } = this.controls;
        if (!commands.length) throw new Error("This game has no commands.");
        return this.tell({ seat: player - 1, command: [meant(commands.map(c => c.name), name, "command"), target, values] });
    }

    /** Runs up to `ticks` ticks, and says how many it ran: fewer once the match has finished. */
    run(ticks = 1): number {
        let ran = 0;
        while (ran < ticks && this.next()) {
            ran++;
            if (this.tick % this.every === 0) this.keep();
        }
        return ran;
    }

    /** Goes back to how the match was once `tick` ticks had run. What was done after is undone. */
    rewind(tick: number): this {
        if (!Number.isInteger(tick) || tick < 0 || tick > this.tick) throw new Error(`This match has run ${this.tick} ticks, so it can go back to 0 to ${this.tick}.`);
        if (tick === this.tick && !this.told[tick]!.length) return this;
        this.kept = this.kept.filter(k => k.tick <= tick);
        const { memory, known, tick: from } = this.kept.at(-1)!, again = this.told.slice(from, tick);
        this.guest = this.guest.again(memory);
        this.known = structuredClone(known);
        this.fresh = false;
        this.rows.length = from;
        this.told.length = from;
        this.told.push([]);
        this.last = 0n;
        for (const all of again) {
            for (const told of all) this.tell(told);
            this.next();
        }
        // The hash is the last tick's, which a match put back as it was hasn't run
        if (tick === from && tick) this.last = this.hashes[tick - 1]!;
        this.hashes.length = tick;
        return this;
    }
    private readonly hashes: bigint[] = [];

    /** Another match from here on, as this one is. What's done in either stays in it. */
    fork(options: PlayOptions = { checkpoints: this.checkpoints }): PlayedMatch {
        const copy = new PlayedMatch(this.guest.again(this.guest.copy()), this.controls, this.of, options);
        copy.rows.push(...this.rows);
        copy.hashes.push(...this.hashes);
        copy.told.splice(0, 1, ...this.told.map(all => [...all]));
        copy.known = structuredClone(this.known);
        copy.fresh = this.fresh;
        copy.last = this.last;
        // Its copies are never written to, so both have them
        copy.kept = this.kept.slice(-copy.checkpoints);
        if (copy.kept[0]!.tick !== 0) copy.kept[0] = this.kept[0]!;
        copy.every = this.every;
        return copy;
    }

    /** A singleton of the match's by its name in the game's code. Undefined before the first tick. */
    singleton(name: string): Fields | undefined { return this.state("singleton", name)?.get(""); }
    /** The input a player had in the last tick, undefined for one who isn't in the match, or a game whose code declares none. */
    inputOf(player: number): Fields | undefined {
        this.look();
        const input = this.types?.find(t => t.kind === "input" && !t.camera); // Its own fields, not what the player sees through
        const held = input && this.known.get(`input ${input.name}`)?.get(String(player - 1));
        if (!held) return undefined;
        const names = new Map(this.controls.input.map(c => [c.field, c.name]));
        return Object.fromEntries(Object.entries(held).map(([field, value]) => [names.get(field) ?? field, value]));
    }
    /** Every entity with a component, by its name in the game's code: the entity, like `"12/3"`, to the component's fields. */
    entities(component: string): ReadonlyMap<string, Fields> { return this.state("component", component) ?? new Map(); }

    /** What the match has come to: the game's `[MatchResult]`, final once it's `finished`. Null for a game that marks none. */
    result(name: (player: number) => string | number = player => player): unknown {
        if (!this.tick) return null;
        this.stands();
        const at = this.guest.run.purr_replay_result?.() ?? 0;
        return at ? readResult(this.guest.text(at), name) : null;
    }

    /** The match so far as a recording, which every tool that takes one takes. It's no proof of anything: no relay signed it. */
    recording(): PlayedRecording {
        if (!this.tick) throw new Error("This match has no ticks yet.");
        const size = this.rows.reduce((sum, row) => sum + row.length, 0), inputs = new Uint8Array(size);
        let at = 0;
        for (const row of this.rows) {
            inputs.set(row, at);
            at += row.length;
        }
        return { match: { ...this.of, ticks: this.tick, inputs: { format: 4, bytes: size, sha256: this.stands().sha256 } }, inputs };
    }

    private tell(told: Told): this {
        const { run } = this.guest, { seat } = told;
        if (!Number.isInteger(seat) || seat < 0) throw new Error(`${seat + 1} is no player. The first is 1.`);
        if ("does" in told) this.guest.did(run.purr_play_seat(seat, told.does));
        else {
            this.guest.say("input" in told ? told.input : told.command);
            this.guest.did("input" in told ? run.purr_play_input(seat) : run.purr_play_command(seat));
        }
        this.told[this.tick]!.push(structuredClone(told));
        return this;
    }

    private next(): boolean {
        const { guest } = this, at = guest.did(guest.run.purr_play_tick());
        if (at === 2) return false;
        this.last = new DataView(guest.run.memory.buffer).getBigUint64(at, true);
        this.hashes[this.tick] = this.last;
        this.rows.push(guest.sized(guest.did(guest.run.purr_play_row())));
        this.told[this.tick] = [];
        this.fresh = true;
        return true;
    }

    private keep(): void {
        this.look();
        this.kept.push({ tick: this.tick, memory: this.guest.copy(), known: structuredClone(this.known) });
        if (this.kept.length <= this.checkpoints) return;
        // Every other one goes, and they come half as often from here on: the first stays
        this.every *= 2;
        this.kept = this.kept.filter(k => k.tick % this.every === 0).slice(0, this.checkpoints);
    }

    private stands() {
        const { guest } = this, at = guest.did(guest.run.purr_play_state()), view = new DataView(guest.run.memory.buffer, at, 64);
        const seats = (set: bigint) => Array.from({ length: this.of.seats }, (_, i) => i + 1).filter(p => set >> BigInt(p - 1) & 1n);
        return { finished: view.getUint32(4, true) === 1, over: view.getUint32(8, true) === 1, active: seats(view.getBigUint64(16, true)),
            taken: seats(view.getBigUint64(24, true)), sha256: hex(new Uint8Array(guest.run.memory.buffer, at + 32, 32)) };
    }

    private state(kind: StateType["kind"], name: string): Map<string, Fields> | undefined {
        this.look();
        return this.known.get(`${kind} ${meant(this.types!.filter(t => t.kind === kind).map(t => t.name), name, kind)}`);
    }

    /** What changed in the match since it was last looked at, into `known`. */
    private look(): void {
        const { guest } = this;
        this.types ??= (JSON.parse(guest.text(guest.run.purr_replay_schema())) as { types: StateType[] }).types;
        if (!this.fresh) return;
        this.fresh = false;
        const at = guest.run.purr_replay_state() >>> 0;
        if (!at) throw new Error("The match's state is too large to read.");
        const size = new DataView(guest.run.memory.buffer).getUint32(at, true), view = new DataView(guest.run.memory.buffer.slice(at + 8, at + 8 + size));
        for (let p = 0; p < size;) {
            const type = this.types[view.getUint32(p, true)]!, gone = view.getUint32(p + 8, true), bytes = view.getUint32(p + 12, true);
            const key = type.kind === "singleton" ? "" : type.kind === "input" ? String(view.getUint32(p + 16, true)) : entityAt(view, p + 16)!;
            const name = `${type.kind} ${type.name}`, all = this.known.get(name) ?? new Map<string, Fields>();
            this.known.set(name, all);
            if (gone) all.delete(key);
            else all.set(key, fieldsOf(type, view, p + 32));
            p += 32 + ((bytes + 7) & ~7);
        }
    }
}

function entityAt(view: DataView, at: number): string | null {
    const birth = view.getBigUint64(at, true), lineage = view.getBigUint64(at + 8, true);
    return birth || lineage ? `${birth}/${lineage}` : null;
}

const plain = (n: bigint): number | bigint => n >= -9007199254740991n && n <= 9007199254740991n ? Number(n) : n;
const columns: Record<string, (view: DataView, at: number) => Value> = {
    bool: (v, at) => v.getUint8(at) !== 0, u8: (v, at) => v.getUint8(at), i32: (v, at) => v.getInt32(at, true), u32: (v, at) => v.getUint32(at, true),
    i64: (v, at) => plain(v.getBigInt64(at, true)), f32: (v, at) => v.getFloat32(at, true), f64: (v, at) => v.getFloat64(at, true),
    player: (v, at) => v.getUint32(at, true) || null, entity: entityAt,
};

/** A row's columns, `move.x` into `{ move: { x } }`, and its tagged values after them. */
function fieldsOf(type: StateType, view: DataView, at: number): Fields {
    const out: Fields = {};
    const put = (name: string, value: Value) => {
        const path = name.split("."), last = path.pop()!;
        let into = out;
        for (const part of path) into = (into[part] ??= {}) as Fields;
        into[last] = value;
    };
    for (const c of type.columns) {
        const value = columns[c.type]!(view, at + c.offset);
        put(c.name, c.values?.[String(value)] ?? value);
    }
    let from = at + type.rowSize;
    for (const { name } of type.managed) {
        put(name, new Tagged(view, from + 4).value());
        from += 4 + view.getUint32(from, true);
    }
    return out;
}

/** What isn't a plain column (text, lists, maps), as a recording's format has it. */
class Tagged {
    constructor(private readonly view: DataView, private at: number) {}
    private count(): bigint {
        let n = 0n;
        for (let shift = 0n; ; shift += 7n) {
            const b = this.view.getUint8(this.at++);
            n |= BigInt(b & 127) << shift;
            if (b < 128) return n;
        }
    }
    value(): Value {
        const tag = this.view.getUint8(this.at++);
        switch (tag) {
            case 1: return false;
            case 2: return true;
            case 3: { const n = this.count(); return plain(n >> 1n ^ -(n & 1n)); }
            case 5: return this.view.getFloat32((this.at += 4) - 4, true);
            case 6: return this.view.getFloat64((this.at += 8) - 8, true);
            case 7: {
                const size = Number(this.count());
                return new TextDecoder().decode(new Uint8Array(this.view.buffer, this.view.byteOffset + (this.at += size) - size, size));
            }
            case 8: return Array.from({ length: Number(this.count()) }, () => this.value());
            case 11: return Object.fromEntries(Array.from({ length: Number(this.count()) }, () => [String(this.value()), this.value()]));
            default: return null;
        }
    }
}
