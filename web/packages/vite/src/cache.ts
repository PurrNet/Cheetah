// The last build of a project, kept on disk (node_modules/.purr/build-<mode>.json): a `vite build` or a dev server that
// starts on a project whose TypeScript, tsconfig, shared libraries, settings and toolchain didn't change since it
// last built takes the lowering from there and skips purr web, which the module in `out` already has. A new process
// otherwise type-checks the whole program again (Three.js's types with it), ~1.5 s, and runs purr web, ~0.5 s,
// to write what's there already.
//
// What a build read is each file of its TypeScript program (the project's own by their text's hash; what's installed
// in node_modules by size and time, as a package changes only by being installed again), tsconfig's root files, the
// animator assets it sampled, and this package's own code.

import { createHash } from "node:crypto";
import { existsSync, mkdirSync, readFileSync, readdirSync, statSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { replaceFile } from "./files.js";
import type { Lowered } from "./lower/index.js";

const VERSION = 1;

type Inputs = readonly (readonly [string, string])[];

interface Stored {
    readonly version: number;
    /** The settings, shared libraries and root files the lowering had. */
    readonly key: string;
    /** Each file the lowering read, and what it was: a hash of the text, or size and time. */
    readonly inputs: Inputs;
    readonly lowered: StoredLowered;
    /** The purr web it led to: its key, and the files it wrote in `out`. */
    readonly built: { readonly key: string; readonly files: readonly string[] } | null;
}

type StoredLowered = Omit<Lowered, "assets" | "files" | "texts"> & {
    readonly assets: readonly (readonly [string, string])[];
    readonly files: readonly (readonly [string, Lowered["files"] extends ReadonlyMap<string, infer B> ? B : never])[];
    readonly texts: readonly (readonly [string, string])[];
};

/** This package's own code: a new version of it lowers again. */
const own = (() => {
    const dist = dirname(fileURLToPath(import.meta.url));
    const parts: string[] = [];
    for (const folder of [dist, join(dist, "lower")]) {
        if (!existsSync(folder)) continue;
        for (const name of readdirSync(folder).sort()) {
            if (!name.endsWith(".js")) continue;
            const stat = statSync(join(folder, name));
            parts.push(`${name}:${stat.size}:${stat.mtimeMs}`);
        }
    }
    return parts.join(",");
})();

function stamp(file: string): string {
    try {
        if (/[\\/]node_modules[\\/]/.test(file)) {
            const stat = statSync(file);
            return `${stat.size}:${stat.mtimeMs}`;
        }
        return createHash("sha256").update(readFileSync(file)).digest("hex");
    } catch {
        return "gone";
    }
}

export class BuildCache {
    private readonly file: string;

    /** `generated`: node_modules/.purr/game, beside which the cache is kept, one a build mode (the dev server's and
     *  `vite build`'s builds don't take each other's place). */
    constructor(generated: string, mode: string) {
        this.file = join(dirname(generated), `build-${mode}.json`);
    }

    /** What the lowering depends on besides its files: kept with it, and compared. */
    static key(settings: unknown, sharedKey: string, rootNames: readonly string[]): string {
        return createHash("sha256").update(JSON.stringify([own, settings, sharedKey, [...rootNames].sort()])).digest("hex");
    }

    /** The lowering kept for `key`, if no file it read changed since; and the purr web it led to. */
    load(key: string): { lowered: Lowered; built: Stored["built"]; inputs: Inputs } | null {
        let stored: Stored;
        try {
            stored = JSON.parse(readFileSync(this.file, "utf8")) as Stored;
        } catch {
            return null;
        }
        if (stored.version !== VERSION || stored.key !== key) return null;
        for (const [file, was] of stored.inputs) if (stamp(file) !== was) return null;
        const l = stored.lowered;
        return {
            lowered: {
                ...l,
                assets: new Map(l.assets.map(([path, bytes]) => [path, new Uint8Array(Buffer.from(bytes, "base64"))])),
                files: new Map(l.files),
                texts: new Map(l.texts),
            },
            built: stored.built,
            inputs: stored.inputs,
        };
    }

    /** The files a lowering read, as they are now: asked as it ends, not when purr web has, or a file saved in between
     *  is kept as one the lowering read. */
    static inputs(files: readonly string[]): Inputs {
        return [...new Set(files)].map(file => [file, stamp(file)] as const);
    }

    /** Keeps a lowering that had no problem, the files it read, and the purr web it led to. */
    save(key: string, inputs: Inputs, lowered: Lowered, built: Stored["built"]): void {
        const stored: Stored = {
            version: VERSION,
            key,
            inputs,
            lowered: {
                ...lowered,
                assets: [...lowered.assets].map(([path, bytes]) => [path, Buffer.from(bytes).toString("base64")] as const),
                files: [...lowered.files],
                texts: [...lowered.texts],
            },
            built,
        };
        try {
            mkdirSync(dirname(this.file), { recursive: true });
            const partial = `${this.file}.${process.pid}`;
            writeFileSync(partial, JSON.stringify(stored));
            replaceFile(partial, this.file);
        } catch {
            // A cache that can't be written only costs the next build its time
        }
    }
}

/** purr web's output as it was left: each file `game.js` and the build wrote, still in `out`. */
export function outputFiles(out: string): string[] {
    try {
        return readdirSync(out).filter(name => name !== ".gitignore").sort();
    } catch {
        return [];
    }
}

/** A local installation can replace the web library and page scripts without relinking the CLI. */
export function toolKey(command: string, args: readonly string[]): string {
    let stat = "";
    try {
        const s = statSync(command);
        stat = `${s.size}:${s.mtimeMs}`;
        const root = dirname(dirname(command));
        for (const file of ["lib/web/libpurr_platform.a", "web/purr.js", "web/purr.release.js"]) {
            const runtime = statSync(join(root, file), { throwIfNoEntry: false });
            stat += runtime ? `:${runtime.size}:${runtime.mtimeMs}` : ":missing";
        }
    } catch {
        // A command on PATH: its name alone
    }
    return JSON.stringify([command, stat, args]);
}
