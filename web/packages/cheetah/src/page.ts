// The running game as the page reaches it: `Purr.host`, which purr.js makes over the program's memory
// (platform/web/purr.js, programHost). Bytes go in copied, and come out as a view of the program's memory that holds
// until the next call: what's kept longer is copied (`slice`).

import type { PurrFailure } from "./errors.js";

/** @internal The calls `ask` and `keep` take, by their names in purr/embed.h. One of the values may be text or bytes. */
export interface PageCalls {
    // Those of plain values (tools/embed_api.mjs)
    // <embed_api calls>
    player_camera: [x: number, y: number, z: number, pitch: number, yaw: number, roll: number, fieldOfView: number, aspect: number, nearClip: number, farClip: number, halfHeight: number, orthographic: number];
    view_again: [];
    hears_verified: [hears: number];
    view_pass: [pass: number];
    player_at: [place: number];
    travel_keep: [seconds: number];
    pause: [paused: number];
    step: [];
    show: [tick: number];
    continue: [];
    replay_end: [];
    background: [on: number];
    desync_check: [on: number];
    correction_smoothing: [scale: number];
    network_supply: [supplied: number, datagram: number];
    tick_rate: [rate: number];
    timeout: [seconds: number];
    late_join: [how: number];
    network_says_lost: [says: number];
    network_reliable: [serial: number, reliable: number];
    network_takes_codes: [takes: number];
    network_peer: [serial: number, peer: number, connected: number];
    network_self: [number: number];
    authenticates: [who: number];
    proof_wanted: [];
    // </embed_api>
    input_again: [input: Uint8Array];
    request: [kind: number, text: string | 0, number: number];
    replay: [recording: Uint8Array];
    checkpoint_load: [checkpoint: Uint8Array];
    prove: [proof: Uint8Array];
    /** 0 for a method that broke, which the page's console has: the match says so in its own words. */
    prove_failed: [why: string | 0];
    /** An account, or a message and no account, or neither for a check that broke. */
    check_answer: [player: number, account: Uint8Array, message: 0] | [player: number, account: 0, size: 0, message: string | 0];
    // A development build alone has these
    profile: [on: number];
    profile_clear: [];
    // ...and a dev server's these
    carried: [match: Uint8Array];
    edits_take: [line: string];
    consensus_registers: [on: number];
    consensus_registered: [why: string];
}

/** @internal The game's workers (purr/embed.h, Long work): a match's, or those of a queue with no match. */
export interface PageWork {
    /** The most bytes a call takes. */
    readonly most: number;
    schema(): Uint8Array | null;
    /** The work's number, 0 for work the game didn't take. */
    start(worker: number, priority: number, value: Uint8Array | null): number;
    /** ...of what was pending in the program this one took the place of: its worker's name, and the schema's `shape` of it there. */
    again(worker: string, shape: string, priority: number, value: Uint8Array | null): number;
    /** Why the last of these that gave 0 did nothing, as UTF-8 (purr_embed_refused). */
    refused(): Uint8Array;
    /** The next work that stopped being pending, each once: 0 for none. */
    next(): number;
    /** A WorkState, and the packet of a result, there until the work is ended. */
    result(work: number): { readonly state: number; readonly bytes: Uint8Array | null };
    end(work: number): void;
    priority(work: number, priority: number): void;
}

/** @internal One value of a compiled method's (purr/native.h). */
export interface NativeSlot {
    data: Uint8Array | null;
    count: number;
    readonly stride: number;
    readonly shape: number;
}

/** @internal */
export interface PageHost {
    ready(): boolean;
    /** Why the program stopped, where that is a fault. */
    failure(): (PurrFailure & { readonly message: string }) | null;
    /** Whether the running program has the call. */
    has(name: keyof PageCalls | "console"): boolean;
    /** What the call gives: 0 for none and for one refused, null where the program isn't there or hasn't it. */
    ask<K extends keyof PageCalls>(name: K, ...values: PageCalls[K]): number | null;
    /** Why the last call that gave 0 did nothing, in words with what to do, as UTF-8 (purr_embed_refused). */
    refused(): Uint8Array;
    /** The next thing that became of this page's session (purr_embed_session_event): null for no more. */
    sessionNext(): Uint8Array | null;
    /** A type of packet's number, by its name and what its fields hold: 0 for one refused (purr_embed_packet_type). */
    packetType(name: string, shape: string): number;
    /** The types this machine hears from now on, a uint32_t each: 0 for refused (purr_embed_hear_packets). */
    hearPackets(types: Uint8Array): number;
    /** Sends to `players`, a uint32_t each, or to everyone else with null: 0 for one that can't go (purr_embed_send_packet). */
    sendPacket(type: number, players: Uint8Array | null, value: Uint8Array): number;
    /** The next that came: its sender and its type, a uint32_t each, then its value. null for no more. */
    packetNext(): Uint8Array | null;
    /** Runs a frame of `input` (purr_embed_input): false once the program stopped for a fault. */
    frame(seconds: number, width: number, height: number, input: Uint8Array): boolean;
    status(): Uint8Array | null;
    travel(): Uint8Array | null;
    view(): Uint8Array | null;
    /** What the packet carries: a bit for each of the schema's `types`, or all with no `bits`. */
    viewWant(types: number, bits: Uint8Array | null): boolean;
    command(type: number, birthLow: number, birthHigh: number, lineageLow: number, lineageHigh: number, value: Uint8Array): number;
    localValue(type: number, birthLow: number, birthHigh: number, lineageLow: number, lineageHigh: number, value: Uint8Array): number;
    console(line: string, mode: number): Uint8Array | null;
    /** Where the time of the last `seconds` went, or of all since `profile_clear` for 0 (purr_embed_profile_window). */
    profileWindow(seconds: number): Uint8Array | null;
    recording(): Uint8Array | null;
    inspect(): Uint8Array | null;
    checkpointSave(): Uint8Array | null;
    /** What the last one saved or loaded came to (purr_embed_checkpoint). */
    checkpoint(): Uint8Array | null;
    checkNext(): number;
    checkProof(): Uint8Array | null;
    /** The input set last, as this program has it, for the next one's `input_again`. */
    inputKept(): Uint8Array | null;
    carry(): Uint8Array | null;
    /** The next line for the dev server's `purr edits`, as UTF-8. */
    editsNext(): Uint8Array | null;
    /** A build its project doesn't know yet, and the players its rooms take. */
    unregistered(): { readonly build: Uint8Array; readonly players: number } | null;
    readonly work: PageWork;
    readonly workers: PageWork & { create(): number; frame(): void; destroy(): void };
    /** 1 when it ran, 0 for a method the program hasn't, -1 for values that aren't its, -2 for too many bytes, -3 for a program that stopped. */
    native(id: number, slots: readonly NativeSlot[]): number;
}

/** @internal The `uint32_t` at `at` of bytes of the program's. */
export function u32(bytes: Uint8Array, at: number): number {
    return (bytes[at]! | bytes[at + 1]! << 8 | bytes[at + 2]! << 16 | bytes[at + 3]! << 24) >>> 0;
}

/** @internal The `float` at `at` of bytes of the program's. */
export function f32(bytes: Uint8Array, at: number): number {
    return new DataView(bytes.buffer, bytes.byteOffset).getFloat32(at, true);
}

/** @internal Text the program gave as UTF-8. Copied first: a decoder doesn't read memory threads share. */
export function utf8(bytes: Uint8Array): string {
    return new TextDecoder().decode(bytes.slice());
}

/** @internal UTF-8 up to its 0, in a field of so many bytes. Copied first: a decoder doesn't read memory threads share. */
export function textAt(bytes: Uint8Array, at: number, most: number): string {
    const field = bytes.slice(at, at + most), end = field.indexOf(0);
    return new TextDecoder().decode(end < 0 ? field : field.subarray(0, end));
}
