// The porter as a program, which `purr port` runs with the project's own @purrnet/vite (bin/purr-port.mjs).
//
//   purr-port [--project <folder>] [--write] [--json] <script or folder>...
//       Says what would change in the scripts named and in those of the folders named, and writes it with --write: each only where it is
//       still as it was read. --json says the same as data.
//   purr-port --apply <a file --json wrote> [--json]
//       Writes what that run showed, each script only where it is still as it was then.
//
// It ends with 0 where there is nothing to do, 1 where it failed or a script changed meanwhile, 2 for a mistake in the command, 3
// where it ported everything, and 4 where something is left.

import { createHash } from "node:crypto";
import { existsSync, readdirSync, readFileSync, statSync, writeFileSync } from "node:fs";
import { dirname, isAbsolute, join, resolve } from "node:path";
import { port, PortError } from "./index.js";
import { codeOf, json, say } from "./said.js";

const USAGE = "usage: purr port [--write] [--json] <script or folder>...\n       purr port --apply <file purr port --json wrote> [--json]";
const SCRIPT = /(?<!\.d)\.(?:ts|tsx|mts|cts)$/i;

class Refused extends Error {
    constructor(readonly code: number, message: string) {
        super(message);
    }
}

export function main(args: readonly string[]): number {
    try {
        return run(args);
    } catch (e) {
        if (!(e instanceof Refused || e instanceof PortError)) throw e;
        process.stderr.write(`purr: ${e.message}\n`);
        return e instanceof Refused ? e.code : 1;
    }
}

function run(args: readonly string[]): number {
    const paths: string[] = [], flags = new Set<string>(), named: Record<string, string | undefined> = {};
    for (let i = 0; i < args.length; i++) {
        const arg = args[i]!;
        if (arg === "--write" || arg === "--json") flags.add(arg);
        else if ((arg === "--apply" || arg === "--project") && i + 1 < args.length) named[arg] = args[++i];
        else if (arg === "--help" || arg === "-h") {
            process.stdout.write(`${USAGE}\n`);
            return 0;
        } else if (arg.startsWith("-")) throw new Refused(2, `port doesn't take '${arg}'\n${USAGE}`);
        else paths.push(arg);
    }
    const shown = named["--apply"];
    if (shown !== undefined) {
        if (paths.length || flags.has("--write")) throw new Refused(2, `port --apply takes only the file a --json run wrote\n${USAGE}`);
        return apply(shown, flags.has("--json"));
    }
    if (!paths.length) throw new Refused(2, `port needs the scripts or folders to make simulated\n${USAGE}`);
    const chosen = new Map<string, "named" | "found">();
    for (const path of paths) {
        const full = resolve(path).replace(/\\/g, "/");
        if (!existsSync(full)) throw new Refused(1, `no file or folder ${path}`);
        if (!statSync(full).isDirectory()) {
            if (!SCRIPT.test(full)) throw new Refused(1, `${path} isn't a TypeScript file. Name .ts files or folders.`);
            chosen.set(full, "named");
            continue;
        }
        const found = scriptsIn(full);
        if (!found.length) throw new Refused(1, `${path} has no TypeScript files`);
        for (const file of found) if (!chosen.has(file)) chosen.set(file, "found");
    }
    const first = [...chosen.keys()][0]!, root = named["--project"] !== undefined ? resolve(named["--project"]) : above(dirname(first));
    if (!root || !existsSync(join(root, "tsconfig.json"))) throw new Refused(1, `${paths[0]} isn't in a project, as no folder above it has a tsconfig.json`);
    const ported = port(root, chosen), write = flags.has("--write");
    const written: string[] = [], notWritten: string[] = [];
    if (write) for (const file of ported.files) (put(join(root, file.path), now => now.equals(Buffer.from(file.before)), Buffer.from(file.after)) ? written : notWritten).push(file.path);
    const code = notWritten.length ? 1 : codeOf(ported);
    if (flags.has("--json")) {
        process.stdout.write(json(ported, { code, ...write ? { written, notWritten } : {} }));
        return code;
    }
    process.stdout.write(say(ported) + (written.length ? `\nWritten: ${written.join(", ")}\n` : "") + notWritten.map(path => `\nNot written: ${path} changed on disk after it was read, so it wasn't written. Port it again.\n`).join("")
        + (!write && ported.files.length ? "\nNothing was written. Run it again with `--write` to write these changes.\n" : ""));
    return code;
}

/** Writes `to` where what is on the disk is as it was. */
function put(path: string, isAsItWas: (now: Buffer) => boolean, to: Buffer): boolean {
    try {
        if (!isAsItWas(readFileSync(path))) return false;
        writeFileSync(path, to);
        return true;
    } catch {
        return false;
    }
}

function apply(shown: string, isJson: boolean): number {
    let said: { readonly project?: unknown; readonly files?: unknown };
    try {
        said = JSON.parse(readFileSync(shown, "utf8"));
    } catch (e) {
        throw new Refused(1, `can't read ${shown} as \`purr port --json\` output: ${(e as Error).message}`);
    }
    if (typeof said?.project !== "string" || !Array.isArray(said.files)) throw new Refused(1, `${shown} isn't \`purr port --json\` output: it has no project and files`);
    const written: string[] = [], notWritten: string[] = [];
    for (const { path, before, after } of said.files as { path: string; before: string; after?: string }[]) {
        if (after === undefined) continue;
        const full = isAbsolute(path) ? path : join(said.project, path), isAsItWas = (now: Buffer) => createHash("sha256").update(now).digest("hex") === before;
        (put(full, isAsItWas, Buffer.from(after, "base64")) ? written : notWritten).push(path);
    }
    const code = notWritten.length ? 1 : 0;
    process.stdout.write(isJson ? `${JSON.stringify({ code, written, notWritten }, null, 2)}\n`
        : (written.length ? `Written: ${written.join(", ")}\n` : notWritten.length ? "" : "Nothing to write. The port changed no file.\n")
            + notWritten.map(path => `Not written: ${path} changed on disk after it was shown, so it wasn't written. Port it again.\n`).join(""));
    return code;
}

/** Every script in `folder` and under it, but for packages' and what a build wrote. */
function scriptsIn(folder: string): string[] {
    return readdirSync(folder, { withFileTypes: true }).sort((a, b) => a.name < b.name ? -1 : 1).flatMap(entry => {
        const path = `${folder}/${entry.name}`;
        if (entry.isDirectory()) return entry.name === "node_modules" || entry.name === "dist" || entry.name.startsWith(".") ? [] : scriptsIn(path);
        return SCRIPT.test(entry.name) ? [path] : [];
    });
}

function above(folder: string): string | null {
    for (let at = folder; ; at = dirname(at)) {
        if (existsSync(join(at, "tsconfig.json"))) return at;
        if (dirname(at) === at) return null;
    }
}
