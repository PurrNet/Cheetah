// Runs one match in a thread of its own, which its owner ends when it takes too long. The replay file has the match's
// simulation alone: it's given no function of this machine's, so what it can do is count.
import { parentPort, workerData } from "node:worker_threads";

export interface ReplayJob {
    module: WebAssembly.Module;
    /** The match's own assets, which the build reads. Empty for a game with none. */
    pack: Uint8Array;
    build: Uint8Array;
    sha256: Uint8Array;
    inputs: Uint8Array;
    seats: number;
    seed: number;
    ticks: number;
    tickRate: number;
    /** The rows of protocol 4 rather than 3's. */
    compact: boolean;
}

export type ReplayAnswer = { end: "whole" | "finished" | "changed"; ticks: number; result: string | null } | { end: "refused" };

interface ReplayExports {
    memory: WebAssembly.Memory;
    purr_replay_rate?(rate: number): void;
    purr_replay_begin(ticks: number, players: number, seed: number, capacity: number, inputs: number, pack: number): number;
    purr_replay_verify(): number;
    purr_replay_next(): number;
    purr_replay_result?(): number;
}

const COMPACT = 0x80000000;
/** Players write text a result can hold. */
const RESULT_BYTES = 1 << 20;

// libc's own names for what it would print or exit with. Reaching one ends the replay
const host = { wasi_snapshot_preview1: new Proxy({}, { get: () => () => { throw new Error("The replay stopped itself."); } }) };

function begin(job: ReplayJob): ReplayExports | null {
    const file = new WebAssembly.Instance(job.module, host).exports as unknown as ReplayExports;
    // A room runs at its own rate. A build from before that has no such export
    file.purr_replay_rate?.(job.tickRate);
    const at = file.purr_replay_begin(job.ticks, job.compact ? (job.seats | COMPACT) >>> 0 : job.seats, job.seed, job.seats,
        job.inputs.length, job.pack.length) >>> 0;
    if (!at) return null;
    const memory = new Uint8Array(file.memory.buffer);
    let to = at;
    for (const part of [job.build, job.sha256, job.inputs, job.pack]) {
        memory.set(part, to);
        to += part.length;
    }
    return file;
}

function resultOf(file: ReplayExports): string | null {
    const at = file.purr_replay_result ? file.purr_replay_result() >>> 0 : 0;
    if (!at) return null; // The game marks none
    const size = new DataView(file.memory.buffer).getUint32(at, true);
    if (size > RESULT_BYTES) throw new Error("The match's result is larger than 1 MiB.");
    return new TextDecoder().decode(new Uint8Array(file.memory.buffer, at + 4, size));
}

export function run(job: ReplayJob): ReplayAnswer {
    const file = begin(job);
    if (!file) return { end: "refused" };
    const at = file.purr_replay_verify() >>> 0;
    if (at) {
        const [ticks, finished] = new Uint32Array(file.memory.buffer, at, 2);
        return { end: finished ? "finished" : "whole", ticks: ticks!, result: resultOf(file) };
    }
    // Not this build's to the end: either its players changed the code on the way, or these are no inputs of its matches.
    // One tick after another says which
    const again = begin(job);
    if (!again) return { end: "refused" };
    let ticks = 0, end: number;
    while ((end = again.purr_replay_next() >>> 0) > 3) ticks++;
    return end === 3 ? { end: "changed", ticks, result: null } : { end: "refused" };
}

parentPort?.postMessage(run(workerData as ReplayJob));
