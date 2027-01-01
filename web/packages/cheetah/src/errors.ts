// What the packages refuse, each with a code a page can test (`error.code`) and a message that says what to do: a
// person or an agent reading it fixes the page with it, without reading these sources.

/** What went wrong, as a code to test: `if (error.code === "PWB0004")`. */
export type PurrErrorCode =
    | "PWB0001" // Not in a browser
    | "PWB0002" // A second simulation on the page
    | "PWB0003" // Simulation.load given something other than a game module's `game`
    | "PWB0004" // purr.js, the program or its pack couldn't be downloaded
    | "PWB0005" // The program stopped (it failed, or ended)
    | "PWB0006" // A component or singleton the running program doesn't have
    | "PWB0007" // The module and the program are of two builds
    | "PWB0008" // A component of another game's module
    | "PWB0009" // The simulation was closed
    | "PWB0010" // Options that can't go together, or of the wrong kind
    | "PWB0011" // A binding's model or its options are wrong
    | "PWB0012" // Something that isn't one of this simulation's entities, where one was asked for
    | "PWB0013" // A command's, a worker's or an input's values, or a command's target, are wrong
    | "PWB0014" // The match didn't take a command or a Session call: the message has its own words for why
    | "PWB0015" // The page did what simulated code does (made, changed or destroyed one of the match's entities, or changed a constant that the match reads)
    | "PWB0016" // A simulated or input class the build bound no game to
    | "PWB0017" // The game's authenticator isn't one, or answered what it can't
    | "PWB0018" // A worker couldn't be started (no game is running, or the running game hasn't it)
    | "PWB0020" // A synchronous native method is missing or incompatible
    | "PWB0019" // A worker's work ended with no result (its game was built again, or the simulation closed)
    | "PWB0076"; // A value the page isn't given was read (a grid)

/** A line in the game's source. */
export interface SourceAt {
    /** The source file. */
    readonly file: string;
    /** The line in it, from 1. */
    readonly line: number;
    /** 0 when unknown. */
    readonly column: number;
}

/** Details of why the game stopped (PWB0005). */
export interface PurrFailure {
    /** The line that failed. Missing in a --distribution build, or when the failure wasn't in the game's code. */
    readonly at?: SourceAt;
    /** The game's calls at the failure, innermost first. The first is `at`. */
    readonly trace?: readonly SourceAt[];
    /** Why it stopped, like "assertion failed at ..." or "memory access out of bounds". */
    readonly reason?: string;
    /** The last lines the game printed before it failed, oldest first. */
    readonly output?: readonly string[];
}

/** What the packages throw. `code` says what went wrong, and `message` what to do about it. */
export class PurrError extends Error implements PurrFailure {
    /** Stable code identifying the failure. */
    readonly code: PurrErrorCode;
    /** The line that failed. Missing in a --distribution build, or when the failure wasn't in the game's code. */
    readonly at?: SourceAt;
    /** The game's calls at the failure, innermost first. The first is `at`. */
    readonly trace?: readonly SourceAt[];
    /** Why the game stopped, like "assertion failed at ..." or "memory access out of bounds". */
    readonly reason?: string;
    /** The last lines the game printed before it failed, oldest first. */
    readonly output?: readonly string[];

    constructor(code: PurrErrorCode, message: string, options?: { cause?: unknown } & PurrFailure) {
        super(`${code}: ${message}`, options?.cause === undefined ? undefined : { cause: options.cause });
        this.name = "PurrError";
        this.code = code;
        if (options?.at) this.at = options.at;
        if (options?.trace) this.trace = options.trace;
        if (options?.reason !== undefined) this.reason = options.reason;
        if (options?.output) this.output = options.output;
    }
}

/** For a renderer that draws in 3D: throws for a match that counts in pixels (`purr({ pixels: true })`), which is a 2D renderer's. */
export function inMeters(game: { readonly pixels?: number } | undefined, renderer: string): void {
    if (game?.pixels) {
        throw new PurrError("PWB0011", `The match counts in pixels, which ${renderer} can't show. Remove \`pixels\` from purr() in your Vite config.`);
    }
}

/** A value as a message names it: its kind and, for a short one, itself. */
export function described(value: unknown): string {
    if (value === null) return "null";
    if (value === undefined) return "undefined";
    if (typeof value === "string") return value.length > 40 ? "a string" : JSON.stringify(value);
    if (typeof value === "function") return `a function${value.name ? ` (${value.name})` : ""}`;
    if (typeof value === "object") {
        const name = (value as { constructor?: { name?: string } }).constructor?.name;
        return name && name !== "Object" ? `${/^[AEIOU]/.test(name) ? "an" : "a"} ${name}` : "an object";
    }
    return String(value);
}
