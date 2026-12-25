// A studio's own servers' side of Consensus: the matches purrnet.dev keeps of a project, and what each one came to, which
// this machine finds out by running it again. Nothing a player's machine said is asked.
import { readFile } from "node:fs/promises";
import { join } from "node:path";
import { Replay, type Replayed } from "./replay.js";
import { readResult } from "./result.js";

export { Replay, type Replayed, type ReplayMatch } from "./replay.js";
export { readResult } from "./result.js";

/** A match as purrnet.dev keeps it. The fields from `endedAt` on are null while it's being played. */
export interface ConsensusMatch {
    id: string;
    /** The room's name or code, as `Session.join` takes it. */
    room: string;
    status: "playing" | "ended";
    /** Why there are no more ticks. It's about the room: a match can be finished and `lost`. */
    ending: "farewell" | "lost" | "limit" | "stopped" | null;
    /** The simulation's ID. */
    build: string;
    seats: number;
    seed: number;
    startedAt: string;
    endedAt: string | null;
    ticks: number | null;
    tickRate: number | null;
    inputs: { format: number; parts: number; bytes: number; sha256: string } | null;
    /** Whether purrnet.dev has the replay file its build sent. */
    replayFile: boolean;
}

export interface CheckedMatch {
    match: ConsensusMatch;
    /**
     * What `Replayed` says, or `unknown-build` for a match of a build you have no replay file of: not one you released,
     * so it counts for nothing.
     */
    outcome: Replayed["outcome"] | "unknown-build";
    /** How many ticks the match ran for. */
    ticks: number;
    /** The game's result, each player in it the number their `PlayerID` has. Null for a game that marks none. */
    result: unknown;
    /** Why, for `failed`. */
    reason?: string;
}

export interface ConsensusServerOptions {
    /** The project's secret key (`sk_`), from its API keys page. On your own servers only. */
    secretKey: string;
    /**
     * The replay files of the builds you released: a folder with each as `<simulation ID>.prw`, or a function that gives
     * one's bytes and null for a build that isn't yours.
     */
    replays: string | ((build: string) => Uint8Array | null | Promise<Uint8Array | null>);
    /** The most seconds one match may take to run again. 300 when left out. */
    seconds?: number;
    /** purrnet.dev, unless a test has its own. */
    site?: string;
}

/** purrnet.dev refused or couldn't be reached. `again` says whether the same request may work later. */
export class ConsensusError extends Error {
    constructor(message: string, /** The answer's status, or 0 for none. */ readonly status: number) {
        super(message);
        this.name = "ConsensusError";
    }
    get again(): boolean {
        return this.status === 0 || this.status === 429 || this.status >= 500;
    }
}

const ID = /^[0-9a-f]{32}$/, BUILD = /^[0-9a-f]{64}$/;
/** Compiled replay files kept ready. A game has few builds out at a time. */
const REPLAYS = 8;

export class ConsensusServer {
    private readonly site: string;
    private readonly replays = new Map<string, Promise<Replay | null>>();

    constructor(private readonly options: ConsensusServerOptions) {
        if (!options.secretKey?.startsWith("sk_"))
            throw new Error("secretKey is the project's secret key, which starts with sk_. Never put it in the game.");
        this.site = (options.site ?? "https://purrnet.dev").replace(/\/+$/, "");
    }

    /**
     * The finished matches after `after`, oldest first. Store `next` and ask with it the next time: it's the same while
     * nothing is new. `more` says another page is ready now.
     */
    async list({ after, limit }: { after?: string | null; limit?: number } = {}): Promise<{ matches: ConsensusMatch[]; next: string | null; more: boolean }> {
        const query = new URLSearchParams();
        if (after) query.set("after", after);
        if (limit !== undefined) query.set("limit", String(limit));
        return await (await this.get(`?${query}`)).json() as { matches: ConsensusMatch[]; next: string | null; more: boolean };
    }

    /** Every match a room's name has had, the newest first. One being played is with them. */
    async ofRoom(room: string): Promise<ConsensusMatch[]> {
        const { matches } = await (await this.get(`?room=${encodeURIComponent(room)}`)).json() as { matches: ConsensusMatch[] };
        return matches;
    }

    /** One match, or null when the project has none of that ID. */
    async match(id: string): Promise<ConsensusMatch | null> {
        if (!ID.test(id)) return null;
        try {
            return await (await this.get(`/${id}`)).json() as ConsensusMatch;
        } catch (error) {
            if (error instanceof ConsensusError && error.status === 404) return null;
            throw error;
        }
    }

    /** The inputs the relay signed for a match that ended. */
    async inputs(match: ConsensusMatch): Promise<Uint8Array> {
        if (!match.inputs) throw new Error(`Match ${match.id} is still being played.`);
        const parts: Uint8Array[] = [];
        for (let part = 0; part < match.inputs.parts; part++)
            parts.push(new Uint8Array(await (await this.get(`/${match.id}/inputs?part=${part}`)).arrayBuffer()));
        return Buffer.concat(parts);
    }

    /** The replay file the match's build sent to purrnet.dev, or null when it has none. */
    async replayFile(match: ConsensusMatch): Promise<Uint8Array | null> {
        if (!match.replayFile) return null;
        return new Uint8Array(await (await this.get(`/${match.id}/replay`)).arrayBuffer());
    }

    /**
     * Runs a match that ended again on this machine and says what it came to. Whatever a match holds is an `outcome`, so
     * a bad one never stops a server that goes through them. It throws when purrnet.dev doesn't answer
     * (`ConsensusError`), or when a replay file of yours can't be read.
     */
    async check(match: ConsensusMatch): Promise<CheckedMatch> {
        const { inputs, ticks, build } = match;
        if (!inputs || ticks === null) throw new Error(`Match ${match.id} is still being played.`);
        const replay = await this.replay(build);
        if (!replay) return { match, outcome: "unknown-build", ticks: 0, result: null };
        const { result, ...replayed } = await replay.run({ ...match, inputs, ticks }, await this.inputs(match), this.options.seconds);
        return { match, ...replayed, result: result === null ? null : readResult(result, player => player) };
    }

    private replay(build: string): Promise<Replay | null> {
        const kept = this.replays.get(build);
        if (kept) return kept;
        const loading = this.load(build);
        this.replays.set(build, loading);
        // A build without one may get its file while this server runs, and one that couldn't be read may be mended
        const forget = () => { this.replays.delete(build); };
        loading.then(replay => { if (!replay) forget(); }, forget);
        if (this.replays.size > REPLAYS) this.replays.delete(this.replays.keys().next().value!);
        return loading;
    }

    private async load(build: string): Promise<Replay | null> {
        if (!BUILD.test(build)) return null; // Its name is about to be a file's
        const { replays } = this.options;
        const file = typeof replays === "function" ? await replays(build)
            : await readFile(join(replays, `${build}.prw`)).catch((error: NodeJS.ErrnoException) => {
                if (error.code === "ENOENT") return null;
                throw error;
            });
        return file && Replay.load(file);
    }

    private async get(path: string): Promise<Response> {
        let answer: Response;
        try {
            answer = await fetch(`${this.site}/api/consensus/matches${path}`, {
                headers: { authorization: `Bearer ${this.options.secretKey}` }, signal: AbortSignal.timeout(60_000),
            });
        } catch (error) {
            throw new ConsensusError(`${this.site} can't be reached: ${error instanceof Error ? error.message : String(error)}`, 0);
        }
        if (answer.ok) return answer;
        const said = await answer.json().catch(() => null) as { error?: unknown } | null;
        throw new ConsensusError(typeof said?.error === "string" ? said.error : `${this.site} answered ${answer.status}.`, answer.status);
    }
}
