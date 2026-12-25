// Who joins, where the game names an authenticator (purr({ authenticator })): the match asks
// this page for a proof as it joins, and for a check of each proof as it hosts (purr/embed.h, "Who the players are"),
// and the game's class answers both. With none named nothing here runs.

import { described, PurrError } from "./errors.js";
import { Who } from "./embed.g.js";
import type { PageHost } from "./page.js";
import type { Game } from "./types.js";

/** The result of checking a joining player: `AuthenticationResult.accept(account)` or `.deny("why")`. */
export class AuthenticationResult {
    /** True if the player can join. */
    readonly accepted: boolean;
    /** The player's account, or "" if they can't join. */
    readonly account: string;
    /** What the player is told, if they can't join. */
    readonly message: string;

    private constructor(accepted: boolean, account: string, message: string) {
        this.accepted = accepted;
        this.account = account;
        this.message = message;
    }

    /**
     * Lets the player in. `account` must be unique to the player and never change, like a login ID. A player who joins
     * again with the same account gets their place back while the slot is still theirs.
     */
    static accept(account: string): AuthenticationResult {
        if (typeof account !== "string" || !account) {
            throw new PurrError("PWB0017", "AuthenticationResult.accept needs the player's account, like a login ID, " +
                `not ${described(account)}. If the check ` +
                "found no one, return AuthenticationResult.deny(\"why\")");
        }
        return new AuthenticationResult(true, account, "");
    }

    /** Refuses the player and shows them `message`, up to 255 bytes. */
    static deny(message: string): AuthenticationResult {
        return new AuthenticationResult(false, "", String(message ?? ""));
    }
}

/**
 * Checks who can join a match, like with a login token or a password. Export it from the module that
 * `purr({ authenticator: "./src/auth.ts" })` names in vite.config.ts. On each join, `getClientPayload` runs on the
 * joining page, then `validateClientPayload` on the host. The player is in the match only once it accepts. With a
 * dedicated server, the check runs in Node without a page (`import.meta.env.SSR` is true there).
 *
 * `T` is what the joining page sends as JSON, up to 4,096 bytes: text, a number, or an object of those.
 */
export abstract class MatchAuthenticator<T = string> {
    /** Runs on the joining page. Returns proof of who the player is. Throw to cancel the join. The player is told the error's message. */
    abstract getClientPayload(): T | Promise<T>;

    /**
     * Runs on the host, for up to 30 seconds. Checks `payload` and returns who sent it. Don't trust anything in it, not
     * even its type, until you've checked it.
     */
    abstract validateClientPayload(payload: T): AuthenticationResult | Promise<AuthenticationResult>;
}

const named = new WeakMap<Game, () => MatchAuthenticator<unknown>>();

/** @internal What a game's module says of its authenticator, where the build put one there (@purrnet/vite). */
export function nameAuthenticator(game: Game, module: Record<string, unknown>, file: string): void {
    named.set(game, () => authenticatorOf(module, file)); // Made as the game loads: the two modules may import each other
}

/** @internal A build put in a running one's place checks who joins as that one did: one from elsewhere than the project's
 * own game.js, the host's edit built here, names no authenticator. */
export function keepAuthenticator(from: Game, to: Game): void {
    const own = named.get(from);
    if (own && !named.has(to)) named.set(to, own);
}

/** @internal The game's authenticator, made, or null for a game that names none. */
export function namedAuthenticator(game: Game): MatchAuthenticator<unknown> | null {
    return named.get(game)?.() ?? null;
}

/** @internal The class a module exports that checks who joins, made: `file` is the module's, as the settings name it. */
export function authenticatorOf(module: Record<string, unknown>, file: string): MatchAuthenticator<unknown> {
    const found = new Set(Object.values(module).filter((e): e is new () => MatchAuthenticator<unknown> =>
        typeof e === "function" && e.prototype instanceof MatchAuthenticator));
    if (found.size !== 1) {
        throw new PurrError("PWB0017", found.size
            ? `${file}, which purr({ authenticator }) names, exports ${found.size} authenticators ` +
              `(${[...found].map(c => c.name).join(", ")}). Export only one`
            : `${file}, which purr({ authenticator }) names, has no authenticator. Export a class that extends ` +
              "MatchAuthenticator (from @purrnet/cheetah), with getClientPayload() and validateClientPayload(payload)");
    }
    return new ([...found][0]!)();
}

/** @internal Runs a check, whatever the class does: what came of it, or null for one that broke, which the console says. */
export async function validated(authenticator: MatchAuthenticator<unknown>, payload: string): Promise<AuthenticationResult | null> {
    let value: unknown;
    try {
        value = JSON.parse(payload);
    } catch {
        return AuthenticationResult.deny("The server couldn't read this player's login data.");
    }
    try {
        const result = await authenticator.validateClientPayload(value);
        if (result instanceof AuthenticationResult) return result;
        throw new PurrError("PWB0017", `${authenticator.constructor.name}.validateClientPayload must return AuthenticationResult.accept(account) ` +
            `or AuthenticationResult.deny("why"), not ${described(result)}`);
    } catch (error) {
        console.error(error);
        return null;
    }
}

/** @internal A running game's: what the match asks, answered. */
export class Authentication {
    private readonly authenticator: MatchAuthenticator<unknown>;
    private readonly host: PageHost;
    private readonly answers: (() => void)[] = [];
    private proof = 0; // The join a proof is being made for, counted: a later one's answer isn't an earlier one's

    constructor(authenticator: MatchAuthenticator<unknown>, host: PageHost) {
        this.authenticator = authenticator;
        this.host = host;
        if (host.ask("authenticates", Who.Checked) === null) {
            throw new PurrError("PWB0003", "this build of the game can't check who joins. Build it again with this version's purr " +
                "(purr web)");
        }
    }

    /** After the game's frame: what it asks now, and the answers that came. */
    frame(): void {
        if (this.host.ask("proof_wanted")) void this.prove(++this.proof);
        for (let id = this.host.checkNext(); id; id = this.host.checkNext()) {
            void this.check(id, new TextDecoder().decode(this.host.checkProof()?.slice()));
        }
        for (const answer of this.answers.splice(0)) answer();
    }

    private async prove(mine: number): Promise<void> {
        let answer: () => void;
        try {
            const value = await this.authenticator.getClientPayload();
            const text = JSON.stringify(value);
            if (text === undefined) {
                throw new PurrError("PWB0017", `${this.authenticator.constructor.name}.getClientPayload must return proof of who the ` +
                    `player is (text, a number, or an object of those), not ${described(value)}`);
            }
            answer = () => this.host.ask("prove", new TextEncoder().encode(text));
        } catch (error) {
            console.error(error);
            const why = error instanceof Error && error.message ? error.message : String(error);
            answer = () => this.host.ask("prove_failed", why);
        }
        if (mine === this.proof) this.answers.push(answer);
    }

    private async check(id: number, proof: string): Promise<void> {
        const result = await validated(this.authenticator, proof);
        this.answers.push(() => {
            if (result?.accepted) this.host.ask("check_answer", id, new TextEncoder().encode(result.account), 0);
            else this.host.ask("check_answer", id, 0, 0, result ? result.message : 0); // One that broke: in the match's own words
        });
    }
}
