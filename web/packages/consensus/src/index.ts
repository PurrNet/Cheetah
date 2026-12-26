// A studio's own servers' side of Consensus: a match made for the players a studio names, the matches purrnet.dev keeps of
// a project, and what each one came to, which this machine finds out by running it again. Nothing a player's machine said
// is asked.
import { readFile } from "node:fs/promises";
import { join } from "node:path";
import { Replay, type Replayed } from "./replay.js";
import { readResult } from "./result.js";

export { Replay, type Replayed, type ReplayMatch } from "./replay.js";
export { readResult } from "./result.js";
export { readWebhook } from "./webhook.js";

/**
 * A match as purrnet.dev keeps it. The fields from `endedAt` on are null while it's being played, and all it has of being
 * played is null before that.
 */
export interface ConsensusMatch {
    id: string;
    /** Your name for a match you made. Null for a room anyone could join. */
    name: string | null;
    /** The players you made it for, the first being player 1. Null for a room anyone could join. */
    players: string[] | null;
    /** The room's name or code, as `Session.join` takes it. */
    room: string;
    /**
     * One you made is `waiting` until somebody comes, `expired` when nobody did, and `lost` when it was played and its
     * inputs couldn't be kept.
     */
    status: "waiting" | "playing" | "ended" | "expired" | "lost";
    /** Why there are no more ticks. It's about the room: a match can be finished and `lost`. */
    ending: "farewell" | "lost" | "limit" | "stopped" | null;
    /** The simulation's ID. Null before a match you made for any build is played. */
    build: string | null;
    seats: number | null;
    seed: number | null;
    startedAt: string | null;
    endedAt: string | null;
    ticks: number | null;
    tickRate: number | null;
    inputs: { format: number; parts: number; bytes: number; sha256: string } | null;
    /** Whether purrnet.dev has the replay file its build sent. */
    replayFile: boolean;
}

/** A match to make for players your matchmaker put together. */
export interface NewMatch {
    /** Your own name for it, 1 to 128 characters. Each match needs another. */
    name: string;
    /** 1 to 64 of your player IDs, in the order of their `PlayerID`. IDs that say nothing on their own, never an email. */
    players: string[];
    /** Where its room opens, like `france`. The region nearest the player who comes first when left out. */
    region?: string;
    /** The only simulation ID it can be played with. */
    build?: string;
    /** How many seconds the passes can open its room for, 60 to 604800. An hour when left out. */
    expiresIn?: number;
}

export interface MadeMatch extends ConsensusMatch {
    /**
     * Each player's pass by their ID. It's the code their game joins with, and whoever has it is that player: send it to
     * them alone, over your own login.
     */
    passes: Record<string, string>;
}

/** The address of yours that purrnet.dev tells of each match once it's over. */
export interface Webhook {
    url: string;
    /** For `readWebhook`. It starts with `whsec_`, and stays the same when the address changes. */
    secret: string;
    /** How many matches the address hasn't taken yet. */
    waiting: number;
    lastDeliveredAt: string | null;
    lastFailure: { at: string; reason: string } | null;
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
    /**
     * The game's result, each player in it by the ID you made the match with, or by the number of their `PlayerID` in a
     * room anyone could join. Null for a game that marks none.
     */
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

const notYet = ({ id, status }: ConsensusMatch): string => `Match ${id} ${status === "playing" ? "is still being played"
    : status === "lost" ? "was played, and its inputs couldn't be kept" : "hasn't been played"}.`;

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
     * Makes a match for the players you name, with a pass for each. The same name and players again give the same match
     * and passes, so after a `ConsensusError` whose `again` is true just make it again.
     */
    async create(match: NewMatch): Promise<MadeMatch> {
        return await (await this.ask("POST", "matches", match)).json() as MadeMatch;
    }

    /** The match you made with that name, or null. */
    async named(name: string): Promise<ConsensusMatch | null> {
        const { matches } = await (await this.ask("GET", `matches?name=${encodeURIComponent(name)}`)).json() as { matches: ConsensusMatch[] };
        return matches[0] ?? null;
    }

    /**
     * The finished matches after `after`, oldest first. Store `next` and ask with it the next time: it's the same while
     * nothing is new. `more` says another page is ready now.
     */
    async list({ after, limit }: { after?: string | null; limit?: number } = {}): Promise<{ matches: ConsensusMatch[]; next: string | null; more: boolean }> {
        const query = new URLSearchParams();
        if (after) query.set("after", after);
        if (limit !== undefined) query.set("limit", String(limit));
        return await (await this.ask("GET", `matches?${query}`)).json() as { matches: ConsensusMatch[]; next: string | null; more: boolean };
    }

    /** Every match a room's name has had, the newest first. One being played is with them. */
    async ofRoom(room: string): Promise<ConsensusMatch[]> {
        const { matches } = await (await this.ask("GET", `matches?room=${encodeURIComponent(room)}`)).json() as { matches: ConsensusMatch[] };
        return matches;
    }

    /** One match, or null when the project has none of that ID. */
    async match(id: string): Promise<ConsensusMatch | null> {
        if (!ID.test(id)) return null;
        try {
            return await (await this.ask("GET", `matches/${id}`)).json() as ConsensusMatch;
        } catch (error) {
            if (error instanceof ConsensusError && error.status === 404) return null;
            throw error;
        }
    }

    /**
     * Has purrnet.dev tell your server at `url` of each match once it's over, so it needn't keep asking for the list. A
     * project has one address. `readWebhook` reads what comes to it.
     */
    async setWebhook(url: string): Promise<Webhook> {
        return await (await this.ask("PUT", "webhook", { url })).json() as Webhook;
    }

    /** The address and its secret, or null when none is set. */
    async webhook(): Promise<Webhook | null> {
        try {
            return await (await this.ask("GET", "webhook")).json() as Webhook;
        } catch (error) {
            if (error instanceof ConsensusError && error.status === 404) return null;
            throw error;
        }
    }

    async removeWebhook(): Promise<void> {
        await this.ask("DELETE", "webhook");
    }

    /** The inputs the relay signed for a match that ended. */
    async inputs(match: ConsensusMatch): Promise<Uint8Array> {
        if (!match.inputs) throw new Error(notYet(match));
        const parts: Uint8Array[] = [];
        for (let part = 0; part < match.inputs.parts; part++)
            parts.push(new Uint8Array(await (await this.ask("GET", `matches/${match.id}/inputs?part=${part}`)).arrayBuffer()));
        return Buffer.concat(parts);
    }

    /** The replay file the match's build sent to purrnet.dev, or null when it has none. */
    async replayFile(match: ConsensusMatch): Promise<Uint8Array | null> {
        if (!match.replayFile) return null;
        return new Uint8Array(await (await this.ask("GET", `matches/${match.id}/replay`)).arrayBuffer());
    }

    /**
     * Runs a match that ended again on this machine and says what it came to. Whatever a match holds is an `outcome`, so
     * a bad one never stops a server that goes through them. It throws when purrnet.dev doesn't answer
     * (`ConsensusError`), or when a replay file of yours can't be read.
     */
    async check(match: ConsensusMatch): Promise<CheckedMatch> {
        const { inputs, ticks, build, seats, seed, players } = match;
        if (!inputs || ticks === null || build === null || seats === null || seed === null) throw new Error(notYet(match));
        const replay = await this.replay(build);
        if (!replay) return { match, outcome: "unknown-build", ticks: 0, result: null };
        const { result, ...replayed } = await replay.run({ ...match, build, inputs, ticks, seats, seed }, await this.inputs(match), this.options.seconds);
        return { match, ...replayed, result: result === null ? null : readResult(result, player => players?.[player - 1] ?? player) };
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

    private async ask(method: string, path: string, body?: object): Promise<Response> {
        let answer: Response;
        try {
            answer = await fetch(`${this.site}/api/consensus/${path}`, {
                method, ...(body && { body: JSON.stringify(body) }),
                headers: { authorization: `Bearer ${this.options.secretKey}`, ...(body && { "content-type": "application/json" }) },
                signal: AbortSignal.timeout(60_000),
            });
        } catch (error) {
            throw new ConsensusError(`${this.site} can't be reached: ${error instanceof Error ? error.message : String(error)}`, 0);
        }
        if (answer.ok) return answer;
        const said = await answer.json().catch(() => null) as { error?: unknown } | null;
        throw new ConsensusError(typeof said?.error === "string" ? said.error : `${this.site} answered ${answer.status}.`, answer.status);
    }
}
