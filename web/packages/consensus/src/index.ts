// A studio's own servers' side of Consensus: a match made for the players a studio names, the matches purrnet.dev keeps of
// a project, and what each one came to, which purrnet.dev or this machine finds out by running it again. Nothing a
// player's machine said is asked.
import { readFile } from "node:fs/promises";
import { join } from "node:path";
import { Replay } from "./replay.js";
import { readResult } from "./result.js";

export { Replay, type Replayed, type ReplayMatch } from "./replay.js";
export { PlayableBuild, PlayedMatch, type Control, type Controls, type Fields, type NewPlay, type PlayedRecording, type PlayOptions, type Recorded, type Value } from "./play.js";
export { readResult } from "./result.js";
export { readWebhook } from "./webhook.js";

/**
 * A match as purrnet.dev keeps it. The fields from `endedAt` on are null while it's being played, and all it has of being
 * played is null before that.
 */
export interface ConsensusMatch {
    /** purrnet.dev's ID of the match. */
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
    /** Why there are no more ticks: `stopped` is a relay that shut down or crashed. It's about the room: a match can be finished and `lost`. */
    ending: "farewell" | "lost" | "limit" | "stopped" | null;
    /** The simulation's ID. Null before a match you made for any build is played. */
    build: string | null;
    /** How many players it has room for. */
    seats: number | null;
    /** The number its randomness starts from. */
    seed: number | null;
    /** When its first tick ran, like `2026-12-31T20:15:00.000Z`. */
    startedAt: string | null;
    /** When its last tick ran. */
    endedAt: string | null;
    /** How many ticks were played. */
    ticks: number | null;
    /** Ticks a second. */
    tickRate: number | null;
    /** What purrnet.dev keeps of the players' inputs: how many parts, how big, and their hash. */
    inputs: { format: number; parts: number; bytes: number; sha256: string } | null;
    /** Whether purrnet.dev has the replay file its build sent. */
    replayFile: boolean;
    /** What purrnet.dev's check came to, or null when nobody asked for one. */
    check: HostedCheck | null;
}

/** What a match came to when it was run again. */
export interface Check {
    /**
     * - `finished`: the game finished the match, so its result is final.
     * - `unfinished`: its inputs end before the game finished it. The result is how it stood.
     * - `changed`: the players changed the game's code on the way, and another build has the rest.
     * - `unknown-build`: there is no replay file of its build. With `checkHere` that is a build you didn't release.
     * - `failed`: it isn't a match of its build, or it took too long or too much memory. `reason` says which.
     */
    status: "finished" | "unfinished" | "changed" | "unknown-build" | "failed";
    /**
     * The game's result, each player in it by the ID you made the match with, or by the number of their `PlayerID` in a
     * room anyone could join. Null for a game that marks none.
     */
    result: unknown;
    /** How many ticks ran. */
    ticks: number;
    /** Why, for `failed`. */
    reason: string | null;
}

/** A check of purrnet.dev's. It's `waiting` until a machine there ran it, and has no `ticks`, `checkedAt` or `seconds` before. */
export interface HostedCheck extends Omit<Check, "status" | "ticks"> {
    /** What the match came to, or `waiting`. */
    status: "waiting" | Check["status"];
    /** How many ticks ran. */
    ticks: number | null;
    /** When the check was asked for. */
    askedAt: string;
    /** When it was done. */
    checkedAt: string | null;
    /** How long it kept a processor busy. */
    seconds: number | null;
}

/** What purrnet.dev's checks of the project took this month (UTC). */
export interface CheckUsage {
    /** Like `2026-12`. */
    month: string;
    /** How many matches were checked. */
    checks: number;
    /** How many seconds they kept a processor busy. */
    seconds: number;
    /** The most seconds the project has a month, or null for no limit. */
    limit: number | null;
    /** How many of its matches wait for their check. */
    waiting: number;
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

/** A match you made, with the passes its players join with. */
export interface MadeMatch extends ConsensusMatch {
    /**
     * Each player's pass by their ID. It's the code their game joins with, and whoever has it is that player: send it to
     * them alone, over your own login.
     */
    passes: Record<string, string>;
}

/** The address of yours that purrnet.dev tells of each match once it's over, and once it's checked. */
export interface Webhook {
    /** The address purrnet.dev sends to. */
    url: string;
    /** For `readWebhook`. It starts with `whsec_`, and stays the same when the address changes. */
    secret: string;
    /** How many messages the address hasn't taken yet. */
    waiting: number;
    /** When the address last took a message, or null for never. */
    lastDeliveredAt: string | null;
    /** The last message it didn't take: when, and why. Null for none. */
    lastFailure: { at: string; reason: string } | null;
}

/** What `new ConsensusServer()` takes. */
export interface ConsensusServerOptions {
    /** The project's secret key (`sk_`), from its API keys page. On your own servers only. */
    secretKey: string;
    /**
     * For `checkHere` alone: the replay files of the builds you released. A folder with each as `<simulation ID>.prw`, or
     * a function that gives one's bytes and null for a build that isn't yours.
     */
    replays?: string | ((build: string) => Uint8Array | null | Promise<Uint8Array | null>);
    /** For `checkHere` alone: the most seconds one match may run. 300 when left out. */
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
    /** Whether the same request may work later. */
    get again(): boolean {
        return this.status === 0 || this.status === 429 || this.status >= 500;
    }
}

const notYet = ({ id, status }: ConsensusMatch): string => `Match ${id} ${status === "playing" ? "is still being played"
    : status === "lost" ? "was played, and its inputs couldn't be kept" : "hasn't been played"}.`;

const idOf = (match: ConsensusMatch | string): string => encodeURIComponent(typeof match === "string" ? match : match.id);

const ID = /^[0-9a-f]{32}$/, BUILD = /^[0-9a-f]{64}$/;
/** Compiled replay files kept ready. A game has few builds out at a time. */
const REPLAYS = 8;
/** Parts of a match's inputs read at once. */
const READS = 6;

/**
 * Consensus from your own servers: makes matches for your players, reads the project's matches, and finds out what each
 * one came to.
 */
export class ConsensusServer {
    private readonly site: string;
    private readonly replays = new Map<string, Promise<Replay | null>>();

    constructor(private readonly options: ConsensusServerOptions) {
        if (!options.secretKey?.startsWith("sk_"))
            throw new Error("secretKey is the project's secret key, which starts with sk_. Never put it in the game.");
        const site = options.site ?? "https://purrnet.dev";
        let end = site.length;
        while (site[end - 1] === "/") end--;
        this.site = site.slice(0, end);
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
     * Has purrnet.dev tell your server at `url` of each match once it's over, so it needn't keep asking for the list, and
     * again once a check you asked for is done. A project has one address. `readWebhook` reads what comes to it.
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

    /** Stops telling your address of matches. */
    async removeWebhook(): Promise<void> {
        await this.ask("DELETE", "webhook");
    }

    /**
     * Asks purrnet.dev to run a match that ended again, and doesn't wait for it. The match's `check` says what it came to
     * once it's done, and your webhook is told. Asking twice is one check, and one that `failed` is tried again.
     */
    async askCheck(match: ConsensusMatch | string): Promise<ConsensusMatch> {
        return await (await this.ask("POST", `matches/${idOf(match)}/check`)).json() as ConsensusMatch;
    }

    /**
     * Has purrnet.dev run a match that ended again, and waits for what it came to, for `seconds` at most. Mostly that's a
     * few seconds. It throws a `ConsensusError` when purrnet.dev refuses, doesn't answer or takes longer.
     */
    async check(match: ConsensusMatch | string, seconds = 600): Promise<Check> {
        const until = Date.now() + seconds * 1000;
        let asked = await this.askCheck(match);
        for (let wait = 500; ; wait = Math.min(wait * 1.5, 5000)) {
            const { status, result, ticks, reason } = asked.check ?? { status: "waiting" as const, result: null, ticks: null, reason: null };
            if (status !== "waiting") return { status, result, ticks: ticks ?? 0, reason };
            if (Date.now() + wait > until) throw new ConsensusError(`Match ${asked.id} still waits for its check. Ask again later.`, 0);
            await new Promise(done => setTimeout(done, wait));
            asked = await (await this.ask("GET", `matches/${asked.id}`)).json() as ConsensusMatch;
        }
    }

    /** What the project's checks took this month. */
    async usage(): Promise<CheckUsage> {
        return await (await this.ask("GET", "usage")).json() as CheckUsage;
    }

    /** The inputs the relay signed for a match that ended. */
    async inputs(match: ConsensusMatch): Promise<Uint8Array> {
        if (!match.inputs) throw new Error(notYet(match));
        const parts: Uint8Array[] = [];
        while (parts.length < match.inputs.parts) {
            const some = Array.from({ length: Math.min(READS, match.inputs.parts - parts.length) }, (_, i) => parts.length + i);
            parts.push(...await Promise.all(some.map(async part =>
                new Uint8Array(await (await this.ask("GET", `matches/${match.id}/inputs?part=${part}`)).arrayBuffer()))));
        }
        return Buffer.concat(parts);
    }

    /** The replay file the match's build sent to purrnet.dev, or null when it has none. */
    async replayFile(match: ConsensusMatch): Promise<Uint8Array | null> {
        if (!match.replayFile) return null;
        return new Uint8Array(await (await this.ask("GET", `matches/${match.id}/replay`)).arrayBuffer());
    }

    /**
     * Runs a match that ended again on this machine, with the replay file you have of its build in `replays`, and says what
     * it came to. Whatever a match holds is a `status`, so a bad one never stops a server that goes through them. It
     * throws when purrnet.dev doesn't answer (`ConsensusError`), or when a replay file of yours can't be read.
     */
    async checkHere(match: ConsensusMatch): Promise<Check> {
        const { inputs, ticks, build, seats, seed, players } = match;
        if (!inputs || ticks === null || build === null || seats === null || seed === null) throw new Error(notYet(match));
        const replay = await this.replay(build);
        if (!replay) return { status: "unknown-build", result: null, ticks: 0, reason: null };
        const ran = await replay.run({ ...match, build, inputs, ticks, seats, seed }, await this.inputs(match), this.options.seconds);
        return { status: ran.outcome, result: ran.result === null ? null : readResult(ran.result, player => players?.[player - 1] ?? player),
            ticks: ran.ticks, reason: ran.reason ?? null };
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
        if (!replays) throw new Error("checkHere needs the replay files of your builds: set replays. check needs none.");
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
