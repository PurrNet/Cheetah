// Which purr builds the game: the one given to this one build (purr-server --purr), then the one the environment names
// (PURR_COMMAND, then PURR: a run's, so before what the project's files say), then the one the plugin's options name,
// then this package's own (the one its purr.json names, fetched once a machine and version into the folder every engine's
// package keeps its own in), then, only where the package names none (a checkout's), the
// `purr` on PATH.

import { spawn } from "node:child_process";
import { existsSync, readFileSync, statSync } from "node:fs";
import { homedir } from "node:os";
import { delimiter, isAbsolute, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { fetchPurr, type Job } from "./fetch.js";
import { rules, says } from "./fetch-words.js";

/** Where the archives are, in place of the release's `source` (a mirror, a test's server). */
const SOURCE_VARIABLE = "PURR_RELEASES";
/** The folder fetched purrs are kept in, in place of the user's own. */
const FOLDER_VARIABLE = "PURR_TOOLCHAINS";

interface Release {
    /** The release file's path, said where it can't be read. */
    readonly file: string;
    readonly version: string;
    /** The first wait before asking again and the silence that ends an ask, in milliseconds (a test's are shorter). */
    readonly waitMs: number;
    readonly silenceMs: number;
}

let release: Release | null = null;
/** Each folder's fetch while it goes on: a build that asks meanwhile waits for the same one. */
const fetching = new Map<string, Promise<void>>();
/** What was found of each named purr as it was: "", or why it isn't this package's. */
const others = new Map<string, Promise<string>>();

/**
 * Which release file and version the package's own purr is read from: its own purr.json and package.json's version
 * unless a test names others (`file` null goes back to the package's own).
 */
export function useRelease(file: string | null, version?: string, waitMs: number = rules.waitsMs[0], silenceMs: number = rules.silenceMs): void {
    release = file === null ? null : { file: resolve(file), version: version ?? packageVersion(), waitMs, silenceMs };
}

/**
 * The purr to run, or a refusal that says how to get one. Waits for the package's own while it's fetched.
 * `setting` is vite.config's, and `given` this one build's.
 */
export async function findPurr(setting: string | undefined, root: string, given?: string): Promise<string> {
    const variable = given ? undefined : ["PURR_COMMAND", "PURR"].find(name => process.env[name]);
    const named = given || (variable ? process.env[variable] : setting);
    if (named) {
        const path = isAbsolute(named) ? named : resolve(root, named);
        const source = given ? "--purr, or buildDedicatedServer({ purr })," : variable ? `The environment variable ${variable}` : "purr({ purr }) in vite.config";
        if (!existsSync(path)) {
            throw new Error(`purr: ${says.absent(source, path)}`);
        }
        const other = await notOurs(path, source);
        if (other) throw new Error(`purr: ${other}`);
        return path;
    }
    const job = ownPurr();
    if (job) {
        if (!existsSync(job.command)) {
            let going = fetching.get(job.folder);
            if (!going) {
                going = fetchPurr(job).finally(() => fetching.delete(job.folder));
                fetching.set(job.folder, going);
            }
            await going;
        }
        return job.command;
    }
    for (const folder of (process.env.PATH ?? "").split(delimiter)) {
        for (const name of process.platform === "win32" ? ["purr.exe", "purr.cmd"] : ["purr"]) {
            if (folder && existsSync(join(folder, name))) return join(folder, name);
        }
    }
    throw new Error("purr: can't find purr to build the game. Install it from https://purrnet.dev, or set its path with " +
        "purr({ purr: \"<path to bin/purr>\" }) in vite.config or the PURR_COMMAND environment variable.");
}

// Why a purr that `source` names isn't of this package's version, which `purr --for` says; "" where it is one, and for any in
// a checkout, whose package names no purr
async function notOurs(path: string, source: string): Promise<string> {
    const { version } = ownRelease();
    try {
        if (!readRelease()) return "";
    } catch {
        // Its purr.json can't be read, which is why another is named: that one is still held to the version
    }
    const stamp = `${path}|${source}|${version}|${statSync(path).mtimeMs}`;
    let known = others.get(stamp);
    if (!known) {
        known = new Promise(done => {
            // A .cmd is run by the shell, as Windows has it. One that can't be started is the build's to say
            const shell = /\.(cmd|bat)$/i.test(path);
            const asked = spawn(shell ? `"${path}"` : path, ["--for", version], { shell, windowsHide: true, stdio: ["ignore", "pipe", "ignore"] });
            let said = "";
            asked.stdout.on("data", (data: Buffer) => (said += data));
            asked.on("error", () => done(""));
            asked.on("close", code => {
                const has = /^purr \d\S*/.exec(said); // One from before --for says nothing there
                done(code === 0 ? "" : says.other(source, path, has ? ` (${has[0]})` : "", version));
            });
        });
        others.set(stamp, known);
    }
    return known;
}

function ownRelease(): Release {
    return release ?? {
        file: fileURLToPath(new URL("../purr.json", import.meta.url)), version: packageVersion(),
        waitMs: rules.waitsMs[0], silenceMs: rules.silenceMs,
    };
}

/** Older installations print this before listing the commands they know. Keep game errors on their usual path. */
export function webCommandError(command: string, output: string): string | null {
    if (!/^purr: unknown command ['"]web['"]\s*$/m.test(output)) return null;
    return `The selected purr ("${command}") doesn't support the web command. ` +
        "Set PURR_COMMAND to the absolute path of a matching Cheetah installation's bin/purr (bin/purr.exe on Windows), " +
        "or update purr({ purr }) in vite.config if set.\n" + output.trim();
}

/** What the package's purr.json names: null for no purr (a checkout's); a refusal where it can't be read. */
function readRelease(): { source: string; archives: Record<string, unknown>[] } | null {
    const { file } = ownRelease();
    if (!existsSync(file)) return null;
    let read: { source?: unknown; archives?: unknown };
    try {
        read = JSON.parse(readFileSync(file, "utf8"));
        if (!read || typeof read !== "object" || (read.archives !== undefined && !Array.isArray(read.archives))) throw 0;
    } catch {
        throw new Error(`purr: ${says.unread()}`);
    }
    const archives = (read.archives ?? []) as Record<string, unknown>[];
    return archives.length === 0 ? null : { source: String(read.source ?? ""), archives };
}

/** The package's own purr, from its purr.json: null where it names none; a refusal where it can't be had. */
function ownPurr(): Job | null {
    const read = readRelease();
    if (!read) return null;
    const { version, waitMs, silenceMs } = ownRelease();
    const { archives } = read;
    const host = hostName();
    const of = (name: string) => archives.find(a => a && typeof a === "object" && a.host === name);
    // An x64 purr runs on Windows on Arm
    const archive = of(host) ?? (host === "windows-arm64" ? of("windows-x64") : undefined);
    if (!archive) {
        throw new Error(`purr: ${says.missing(version, host)}`);
    }
    const sha256 = String(archive.sha256 ?? "").trim().toLowerCase();
    const name = String(archive.name ?? "");
    const bytes = Number(archive.bytes ?? 0);
    if (!/^[0-9a-f]{64}$/.test(sha256) || !(Number.isSafeInteger(bytes) && bytes > 0) || !name || /[\\/]/.test(name)) {
        throw new Error(`purr: ${says.invalid(host)}`);
    }
    const source = process.env[SOURCE_VARIABLE] || read.source;
    const url = source.includes("{name}")
        ? source.replaceAll("{version}", version).replaceAll("{name}", name)
        : `${source.replace(/\/+$/, "")}/v${version}/${name}`;
    const folder = join(resolve(process.env[FOLDER_VARIABLE] || join(localData(), "PurrNet", "Cheetah", "purr")),
        `${version}-${sha256.slice(0, 12)}`);
    const executable = process.platform === "win32" ? "purr.exe" : "purr";
    return {
        version, url, folder, bytes, sha256, executable, waitMs, silenceMs,
        command: join(folder, "bin", executable),
        // The machine's, not a project's: what another program had of it is gone on from (lock.ts)
        part: `${folder}.part`,
        unpacking: `${folder}.unpacking`,
        lock: `${folder}.lock`,
    };
}

export function packageVersion(): string {
    const read = JSON.parse(readFileSync(fileURLToPath(new URL("../package.json", import.meta.url)), "utf8"));
    return String(read.version);
}

function hostName(): string {
    const cpu = process.arch === "arm64" ? "arm64" : "x64";
    const system = process.platform === "win32" ? "windows" : process.platform === "darwin" ? "macos" : "linux";
    return `${system}-${cpu}`;
}

// The user's local application data, as .NET's LocalApplicationData names it, so every engine's purr is one folder
function localData(): string {
    if (process.platform === "win32") return process.env.LOCALAPPDATA || join(homedir(), "AppData", "Local");
    if (process.platform !== "darwin" && process.env.XDG_DATA_HOME) return process.env.XDG_DATA_HOME;
    return join(homedir(), ".local", "share");
}
