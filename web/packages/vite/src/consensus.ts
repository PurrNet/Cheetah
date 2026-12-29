// The builds a project's Consensus rooms take: registered with purrnet.dev by the dev
// server, as a page opens a room, and by `vite build`, as it builds. Sent with the account signed in on this machine, or
// on a build machine with the project's publisher token. The page never has either.

import { chmodSync, mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { createServer, type Server } from "node:http";
import type { AddressInfo } from "node:net";
import { homedir } from "node:os";
import { join } from "node:path";
import { runPurr } from "./output.js";

/** A build machine's own credential, from the project's Relay page. */
export const PUBLISHER = "PURR_CONSENSUS_PUBLISHER_TOKEN";
const KEY = /^[0-9a-f]{64}$/;
const SIGN_IN_SECONDS = 600;

/** purrnet.dev, or a test's own. */
function site(): string {
    return (process.env.PURRNET_API || "https://purrnet.dev/api").replace(/\/+$/, "").replace(/\/api$/, "");
}

/** Where the account's key is kept: PurrNet's folder in this user's config folder, outside every project. */
export function accountFile(): string {
    const folder = process.env.PURRNET_CONFIG || join(process.platform === "win32" ? process.env.APPDATA || join(homedir(), "AppData", "Roaming")
        : process.platform === "darwin" ? join(homedir(), "Library", "Application Support")
        : process.env.XDG_CONFIG_HOME || join(homedir(), ".config"), "PurrNet");
    return join(folder, "web-account.json");
}

/** The account's key, "" when signed out. */
export function account(): string {
    try {
        const key: unknown = JSON.parse(readFileSync(accountFile(), "utf8")).apiKey;
        return typeof key === "string" && isKey(key, "pk_") ? key : "";
    } catch {
        return "";
    }
}

function isKey(key: string, prefix: string): boolean {
    return key.startsWith(prefix) && KEY.test(key.slice(prefix.length));
}

function keep(key: string): void {
    const file = accountFile();
    mkdirSync(join(file, ".."), { recursive: true });
    writeFileSync(file, JSON.stringify({ apiKey: key }) + "\n", { mode: 0o600 });
    chmodSync(file, 0o600); // One written before keeps its mode
}

/** What `purr register` answers: a word of its own list and what to do, or "" once the build is registered, and what it warns of. */
export interface Answer {
    readonly word: string;
    readonly why: string;
}

/**
 * Registers a build, `what` naming it and its project as `purr register` takes them, by the purr that built it: every
 * engine's builds are registered by the same code. purr is handed the account's key on its input, where no other program
 * of the machine reads it, or with `publisher` takes the publisher token out of the environment itself.
 */
export async function register(purr: string, what: readonly string[], root: string, publisher = false): Promise<Answer> {
    const { code, messages } = await runPurr(purr, ["register", ...what, ...(publisher ? [] : ["--token-stdin"])], root,
        publisher ? "" : account() + "\n");
    if (code === 0) return { word: "", why: messages.map(m => m.words ?? m.text).join("\n") };
    const said = messages.find(m => m.kind === "error")!;
    return said.code ? { word: said.code, why: SETTINGS[said.code] ?? said.words! } : { word: "purr", why: said.text };
}

/** What to do where a setting of the page's is what's wrong, by purr's word for it. */
const SETTINGS: Readonly<Record<string, string>> = {
    project: "Consensus needs a PurrNet project. Create one on purrnet.dev and give Simulation.load its public key " +
        "(pk_pub_ and 64 letters and digits) as projectKey.",
    players: "Consensus takes 2 to 64 players. Set purr({ maxPlayers }) to a number from 2 to 64 in vite.config and build again, " +
        "or use hosting: \"player-hosted\".",
};

/**
 * Signing in from a dev server, which opens no browser by itself: a link to purrnet.dev, whose page hands the account's
 * key to a listener on this machine once the person signed in there. One link at a time, which lasts ten minutes.
 */
export class SignIn {
    private server: Server | null = null;
    private link: Promise<string> | null = null;

    /** The link to open; `done` hears that it worked, or why the key couldn't be kept. */
    open(done: (problem: string) => void): Promise<string> {
        return this.link ??= this.listen(done);
    }

    close(): void {
        this.server?.close();
        this.server?.closeAllConnections();
        this.server = null;
        this.link = null;
    }

    private listen(done: (problem: string) => void): Promise<string> {
        const page = new URL(site()).origin;
        const server = createServer((request, response) => {
            const key = new URL(request.url ?? "/", "http://localhost").searchParams.get("key")?.trim() ?? "";
            response.setHeader("Access-Control-Allow-Origin", page);
            response.setHeader("Access-Control-Allow-Methods", "GET, OPTIONS");
            response.setHeader("Access-Control-Allow-Private-Network", "true"); // Chrome asks before a public page reaches this machine
            response.setHeader("Vary", "Origin");
            // Another page could sign this machine in to an account of its own
            if (request.headers.origin !== page) return void response.writeHead(403).end();
            if (request.method === "OPTIONS") return void response.writeHead(204).end();
            if (request.method !== "GET" || !isKey(key, "pk_")) return void response.writeHead(400).end("missing key");
            let problem = "";
            try {
                keep(key);
            } catch (error) {
                problem = `Couldn't save the sign-in to ${accountFile()}: ${(error as Error).message}. Check that the folder can be written.`;
            }
            response.writeHead(problem ? 500 : 200, { "Content-Type": "text/plain" }).end(problem ? "not saved" : "ok", () => this.close());
            done(problem);
        });
        this.server = server;
        server.unref();
        setTimeout(() => { if (this.server === server) this.close(); }, SIGN_IN_SECONDS * 1000).unref();
        return new Promise((ready, refuse) => {
            server.once("error", error => {
                this.close();
                refuse(new Error(`Couldn't listen on this machine for the sign-in: ${error.message}. Try again.`));
            });
            server.listen(0, "127.0.0.1", () => ready(`${site()}/auth/unity?port=${(server.address() as AddressInfo).port}`));
        });
    }
}
