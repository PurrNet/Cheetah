// @purrnet/vite: a PurrNet Cheetah game in a Vite project, written in TypeScript. The
// project's simulated classes (those that extend Simulated or Input) are lowered to Purr and built by purr web into a
// folder the page imports (`import { game } from "./game/game.js"`): as the dev server starts, again each time the
// TypeScript changes, and before `vite build` bundles the page. In the page's bundle each simulated class keeps what's
// the page's (its views, its @local fields) and is bound to the game's module, so the page reads its entities.
// Errors are Vite's overlay's and the terminal's, at the TypeScript's file and line; a build that worked says nothing.
//
//   // vite.config.ts
//   import purr from "@purrnet/vite";
//   export default { plugins: [purr()] };

import { existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import type { ServerResponse } from "node:http";
import { basename, dirname, isAbsolute, join, posix, relative, resolve, sep } from "node:path";
import MagicString from "magic-string";
import type { HtmlTagDescriptor, IndexHtmlTransformContext, Logger, Plugin, ResolvedConfig, ViteDevServer, WebSocketClient } from "vite";
import { authenticatorFile, namedInPage } from "./authenticator.js";
import { BuildCache, outputFiles, toolKey } from "./cache.js";
import { PUBLISHER, register, SignIn } from "./consensus.js";
import { Edits } from "./edits.js";
import { bindPacket, Frontend, originAt, writeAssets, writePurr, type Binding, type Lowered } from "./lower/index.js";
import { optionText } from "./lower/loads.js";
import { boundPackage, packagesAhead } from "./packaged.js";
import { pathKey, PurrFailed, type Read, reads, runPurr, saidAt, shown, type Said } from "./output.js";
import { PROFILED, PROFILER, PROFILER_PAGE, PROFILER_PLACES, profilerPage, profilerPlaces } from "./profiler.js";
import { SCHEDULE, schedulePage, scheduleRefused, threadHints } from "./schedule.js";
import { isRange, LATE_JOINERS, PREDICTIONS, settingOrigins, simulationSettings } from "./settings.js";
import { prepareShared, sharedFile, type Shared } from "./shared.js";
import { Telemetry } from "./telemetry.js";
import { findPurr, webCommandError } from "./toolchain.js";

export {
    buildDedicatedServer,
    serverArgs,
    serverEnv,
    spawnDedicatedServer,
    type BuildServerOptions,
    type BuiltServer,
    type RunServerOptions,
} from "./server.js";

/** What the `purr(...)` plugin takes in vite.config. */
export interface PurrOptions {
    /** Folder for the generated module the page imports, relative to the project root. Default: "src/game". */
    readonly out?: string;
    /**
     * Build mode: "debug" (the dev server's default), "release" (optimized, keeps names) or "distribution" (`vite build`'s
     * default, optimized and smallest).
     */
    readonly mode?: "debug" | "release" | "distribution";
    /** Path to purr, to use one other than the version this package downloads. */
    readonly purr?: string;
    /** The game's name. Default: the name in package.json. */
    readonly title?: string;
    /**
     * The match counts in the page's pixels, y down, as Phaser and PixiJS do: a sprite's place on the page is its place in
     * the match, and a meter is 100 pixels to `Physics2D`. For 2D games. Default: false, which is in meters, y up.
     */
    readonly pixels?: boolean;
    /** Match ticks per second. Default: 60. */
    readonly tickRate?: number;
    /** Most players in a match. Default: 16. */
    readonly maxPlayers?: number;
    /** Seconds a silent player stays in the match before they're dropped, and that players wait for a silent host. Default: 5. */
    readonly timeout?: number;
    /**
     * How a player who joins a Consensus match under way gets its state. `"checked"`: their page plays every tick since
     * the start itself, so a cheater can't give them a false one, and takes a player's copy only if that would take longer
     * than `lateJoinLimit`. `"always-checked"` never takes a copy, however long the join takes. `"never-checked"` takes one
     * right away, for the fastest joins. `Simulation.load({ lateJoiners })` overrides it. Default: `"checked"`.
     */
    readonly lateJoiners?: "checked" | "always-checked" | "never-checked";
    /** With `lateJoiners: "checked"`, how many seconds playing the match from its start may take, from 1 to 3600. Default: 20. */
    readonly lateJoinLimit?: number;
    /** Seconds of collider history for lag compensation. `0` turns it off. */
    readonly maxRewind?: number;
    /**
     * How clients keep up. `"rollback"` guesses other players' inputs and runs ticks again when a guess was wrong,
     * `"delay"` never guesses and delays input until it reaches the host in time, and `"owned"` predicts what this
     * player owns (and its children) and shows everything else from the host's confirmed ticks. Default: `"rollback"`.
     */
    readonly prediction?: "rollback" | "delay" | "owned";
    /**
     * With `prediction: "rollback"`, how far from this player's entities a client predicts, in world units. Entities
     * farther away show their last confirmed state. Default: everything is predicted.
     */
    readonly predictionRange?: number;
    /**
     * With `prediction: "rollback"`, players hear each other's inputs a little before the tick they're for, as they reach
     * the host or the relay. Clients then guess less and other players look more up to date. `false` turns it off, for a
     * game where a changed client that sees an input a moment early would be unfair. Default: true.
     */
    readonly earlyInputs?: boolean;
    /** Move the match to another player when the host leaves. Needs PurrLay or a relay, and can't be used with hidden state. */
    readonly hostMigration?: boolean;
    /** Give an entity's owner to its children too, and take it from them with it. `false` leaves each child's its own. Default: true. */
    readonly propagateOwnership?: boolean;
    /**
     * The module that checks who joins, like "./src/auth.ts". It exports a class that extends `MatchAuthenticator`.
     * Without it, anyone can join. Dedicated servers built with purr-server use the same one.
     */
    readonly authenticator?: string;
    /**
     * Sends PurrNet anonymous usage data, such as Cheetah's version and how many players a match has. Never names, room
     * codes or anything a player types. The built game sends it too. Default: true.
     */
    readonly telemetry?: boolean;
}

const MODES = ["debug", "release", "distribution"] as const;
const OPTIONS = ["out", "mode", "purr", "title", "pixels", "tickRate", "maxPlayers", "timeout", "lateJoiners", "lateJoinLimit", "maxRewind", "prediction", "predictionRange", "earlyInputs", "hostMigration", "propagateOwnership", "authenticator", "telemetry"];

// The dev server's page hears its game's program fail (@purrnet/cheetah's `purr:failure` event, PWB0005) and says
// so to the server, which puts it in the terminal and that page's overlay (a build's error is in every page's); and
// receives `purr:reload` custom HMR events to live-migrate the running simulation via in-memory checkpoints without a full browser refresh.
const FAILURES = "/@purrnet/vite/failures.js";
const FAILURES_CLIENT = `addEventListener("purr:failure", event => {
    const error = event.detail;
    import.meta.hot?.send("purr:failure", { message: String(error?.message ?? error), at: error?.at ?? null });
});
if (import.meta.hot) {
    const clear = () => document.querySelectorAll("vite-error-overlay").forEach(el => el.remove());
    import.meta.hot.on("purr:clear", clear);
    import.meta.hot.on("purr:reload", async data => {
        clear();
        const event = new CustomEvent("purr:reload", { detail: data, cancelable: true });
        dispatchEvent(event);
        if (event.defaultPrevented) return;
        try {
            const sep = data.module.includes("?") ? "&" : "?";
            const next = await import(/* @vite-ignore */ \`\${data.module}\${sep}t=\${data.revision}\`);
            if (next?.game) {
                const { Simulation } = await import("@purrnet/cheetah");
                if (await Simulation.hotReload(next.game)) return;
            }
        } catch (error) {
            console.error("purr: live reload failed, reloading page:", error);
        }
        location.reload();
    });
}
`;

// ...and shares edits with every page of a match (edits.ts, edits-page.js)
const EDITS = "/@purrnet/vite/edits.js";

/** Those of the scripts Vite serves to a page of the dev server that are files, by their addresses. */
const PAGE_SCRIPTS = new Map([[EDITS, "edits-page.js"], [PROFILED, "profiled.js"], [PROFILER_PAGE, "profiler-page.js"]]);

/** What publish-game.mjs leaves beside `dist`: it holds the token that manages the game's link, and `vite --host` serves the folder. */
const PUBLISHED_GAME = ".purrnet-web-game-*.json";

/** Vite's own `server.fs.deny`, which a list of a plugin's replaces. */
const VITE_DENIES = [".env", ".env.*", "*.{crt,pem,key,p12,pfx,cer,der}", ".npmrc", ".yarnrc.yml", "**/.git/**"];

/** The Vite plugin: builds the project's simulated classes into the game as you save, and for `vite build`. */
export default function purr(options: PurrOptions = {}): Plugin {
    check(options);
    const telemetry = new Telemetry(options.telemetry !== false);
    let config: ResolvedConfig;
    const modeFor = (command: "build" | "serve") => options.mode ?? (command === "build" ? "distribution" : "debug");
    let out = "";
    /** Where the page's @purrnet/cheetah is, once asked for: the package's file, or what the dev server bundled of it. */
    let library: string | undefined;
    /** Where the Purr the TypeScript was lowered to is written, for purr web: node_modules/.purr/game. */
    let generated = "";
    /** What game.js ends with, where the game names an authenticator. */
    let authenticator = "";
    let frontend: Frontend;
    let shared: Shared | undefined;
    let sharedDirty = true;
    let externalPackages = new Set<string>();
    let packageReads: readonly Read[] = [];
    let logger: Logger;
    let server: ViteDevServer | null = null;
    /** The last build's error for the overlay, sent again to a page that connects (a reload) while it stands. */
    let failure: Said | null = null;
    let building: Promise<{ ok: boolean; rebuilt: boolean }> | null = null;
    let again = false;
    let timer: ReturnType<typeof setTimeout> | null = null;
    /** The last lowering: the bundle binds each file's classes by it, and the program's failures are said by its map. */
    let lowered: Lowered | null = null;
    let bindings = new Map<string, readonly Binding[]>();
    let texts = new Map<string, string>();
    /** A class under one the last lowering found (`extends Pickup`), in a file that names none of the framework's. */
    let extendsKnown: RegExp | null = null;
    /** A file not lowered yet that may hold a simulated class or a defined entity: lowered again first. */
    const maySimulate = (code: string) =>
        /\b(extends\s+(Simulated|Input|MatchEvent|MatchPacket)|defineEntity)\b|@command\b/.test(code) || !!extendsKnown?.test(code);
    /** The Purr purr web last built without an error: the same Purr isn't built again. */
    let builtPurr: string | null = null;
    /** The last build's thread hints, as they were said (threadHints). */
    let hinted = new Map<string, string>();
    let assetSources = new Set<string>();
    let started = false;
    let reloadRevision = 0;
    /** The dev server's, in a debug build: the others are for players, and have no share of it. */
    let edits: Edits | null = null;
    /** The last build, on disk: a process that starts on a project that didn't change since takes it (cache.ts). */
    let cache: BuildCache;
    /** What purr web last built, by toolKey and the Purr, and the files it left in `out`, as the cache keeps it. */
    let builtOnDisk: { key: string; files: readonly string[] } | null = null;
    /** A link for signing in to PurrNet, while one waits. */
    const signIn = new SignIn();
    /** The game `vite build` last registered (builtPurr). */
    let registeredBuild: string | null = null;
    /** `vite build`'s game, built as its config was resolved, for its buildStart. */
    let prebuilt: { ok: boolean; rebuilt: boolean } | null = null;

    async function build(): Promise<{ ok: boolean; rebuilt: boolean }> {
        if (building) {
            again = true; // A change while it builds: built once more when it's done
            return building;
        }
        building = (async () => {
            let ok = false;
            let rebuilt = false;
            do {
                again = false;
                const step = await buildOnce();
                ok = step.ok;
                rebuilt = rebuilt || step.rebuilt;
            } while (again);
            return { ok, rebuilt };
        })();
        try {
            return await building;
        } finally {
            building = null;
        }
    }

    // Vite already watches the project. Follow local and transitive sibling packages too,
    // releasing old watches when the manifest stops referencing them.
    function watchPackages(packages: readonly Read[]): void {
        packageReads = packages;
        if (!server) return;
        const next = new Set(packages.map(read => read.file).filter(file => !inside(file, config.root)));
        for (const dir of externalPackages) if (!next.has(dir)) server.watcher.unwatch(dir);
        for (const dir of next) if (!externalPackages.has(dir)) server.watcher.add(dir);
        externalPackages = next;
    }

    async function buildOnce(): Promise<{ ok: boolean; rebuilt: boolean }> {
        try {
            if (sharedDirty || !shared) {
                sharedDirty = false;
                shared = await prepareShared(config.root, generated, out, () => findPurr(options.purr, config.root), shared, watchPackages);
            }
        } catch (e) {
            shared = undefined;
            fail(e instanceof PurrFailed ? e.messages : [{ kind: "error", text: (e as Error).message }]);
            return { ok: false, rebuilt: false };
        }
        const mode = modeFor(config.command);
        // The first build of this process: the last one's lowering, if nothing it read changed (cache.ts)
        // What purr web writes in `out` (game.d.ts, which the page's files import) is the build's, not what it read
        const read = (files: readonly string[]) => files.filter(file => !inside(resolve(file), out));
        const cacheKey0 = BuildCache.key([settings(), mode], shared.key, read(frontend.rootNames(shared)));
        const kept = lowered === null ? cache.load(cacheKey0) : null, before = lowered?.files;
        lowered = kept ? kept.lowered : frontend.lower(settings(), shared);
        if (kept) builtOnDisk = kept.built;
        const inputs = kept ? kept.inputs : BuildCache.inputs(read(frontend.inputs(lowered)));
        bindings = new Map([...lowered.files].map(([file, list]) => [pathKey(file), list]));
        for (const file of server && before ? new Set([...before.keys(), ...lowered.files.keys()]) : []) {
            // Vite keeps the module of a file that didn't change, and another file's edit may have changed what it's bound to, or what of it is locked
            if (JSON.stringify(before!.get(file)) === JSON.stringify(lowered.files.get(file))) continue;
            for (const mod of server!.moduleGraph.getModulesByFile(file.replace(/\\/g, "/")) ?? []) server!.moduleGraph.invalidateModule(mod);
        }
        texts = new Map([...lowered.texts].map(([file, text]) => [pathKey(file), text]));
        const names = [...lowered.files.values()].flat().filter(b => b.name && (b.kind === "simulated" || b.kind === "packet")).map(b => b.name);
        extendsKnown = names.length ? new RegExp(`\\bextends\\s+(${names.join("|")})\\b`) : null;
        if (lowered.problems.length) {
            fail(lowered.problems.map(p => saidAt(config.root, "error", p.file, p.line, p.column, p.message, p.code)));
            return { ok: false, rebuilt: false };
        }
        if (lowered.empty && !shared.file) {
            fail([{ kind: "error", text: "the project has no simulated classes. Add one, like export class Player extends Simulated { ... }, " +
                "in a file that tsconfig.json includes, or write the game in .purr files." }]);
            return { ok: false, rebuilt: false };
        }
        writePurr(generated, lowered, settingOrigins(config.configFile));
        assetSources = new Set(lowered.assetSources.map(pathKey));
        if (assetSources.size) server?.watcher.add([...lowered.assetSources]);
        // A clip-only edit changes the pack without changing the Purr text used by either reuse check.
        if (writeAssets(generated, lowered)) {
            builtPurr = null;
            builtOnDisk = null;
        }
        // purr adds the built-in packages the match names; an older version of this plugin listed them here
        rmSync(join(generated, "purr.packages"), { force: true });
        // node_modules is ignored where a project is made by npm create purr, and this is so where it isn't
        const ignore = join(generated, ".gitignore");
        if (!existsSync(ignore)) writeFileSync(ignore, "# Written by @purrnet/vite: the game the TypeScript was lowered to\n*\n");
        const cacheKey = `${shared.key}\0${lowered.purr}`;
        if (builtPurr === cacheKey && existsSync(join(out, "game.js"))) {
            // This page's own code changed, and the game is as it was built: so it is for the next process too
            if (!kept && builtOnDisk) cache.save(cacheKey0, inputs, lowered, builtOnDisk);
            built();
            return { ok: true, rebuilt: false };
        }
        let command: string;
        try {
            command = await findPurr(options.purr, config.root); // Waits for the package's own while it's fetched
        } catch (e) {
            // No purr, or the package's own wasn't fetched: said as a build's error, and the next build asks again
            fail([{ kind: "error", text: e instanceof Error ? e.message : String(e) }]);
            return { ok: false, rebuilt: false };
        }
        const args = ["web", generated, "-o", out, ...shared.packageArgs];
        if (mode === "debug") args.push("--dev");
        else args.push(`--${mode}`);
        // What the last process built: the same Purr by the same purr, and `out` as it left it
        const diskKey = toolKey(command, args) + "\0" + cacheKey;
        if (builtOnDisk?.key === diskKey && JSON.stringify(outputFiles(out)) === JSON.stringify(builtOnDisk.files)) {
            builtPurr = cacheKey;
            if (!kept) cache.save(cacheKey0, inputs, lowered, builtOnDisk);
            built();
            edits?.built({ command, source: generated, out, packageArgs: shared.packageArgs });
            return { ok: true, rebuilt: false };
        }
        const { code, messages, other } = await runPurr(command, args, config.root);
        if (code !== 0) {
            const unsupported = webCommandError(command, other);
            fail(unsupported ? [{ kind: "error", text: unsupported }] : messages);
            return { ok: false, rebuilt: false };
        }
        for (const m of messages) logger.warn(prefixed(m.text), { timestamp: true });
        builtPurr = cacheKey;
        // A build that warned is built again, so its warnings are said again
        builtOnDisk = messages.length ? null : { key: diskKey, files: outputFiles(out) };
        cache.save(cacheKey0, inputs, lowered, builtOnDisk);
        ignoreOutput();
        built();
        edits?.built({ command, source: generated, out, packageArgs: shared.packageArgs });
        if (started && server) notifyReload();
        return { ok: true, rebuilt: true };
    }

    // The game in `out` is the project's as it is: what was wrong is taken down, and its hints are said, not again those
    // of the build before
    function built(): void {
        clearFailure();
        const hints = threadHints(out, config.root);
        for (const [what, text] of hints) if (!hinted.has(what)) logger.warn(prefixed(text), { timestamp: true });
        hinted = hints;
    }

    /** The game's schedule as JSON, or why it has none: of the TypeScript as it was last lowered, which a build of the same Purr isn't. */
    async function scheduled(): Promise<{ readonly json: string } | { readonly why: string }> {
        const { ok } = await build();
        if (!ok) return { why: failure?.text ?? "the game didn't build" };
        const command = await findPurr(options.purr, config.root);
        const { code, stdout, messages } = await runPurr(command, ["schedule", generated, "--json", ...shared!.packageArgs], config.root);
        return code === 0 ? { json: stdout } : { why: messages.map(m => m.text).join("\n") };
    }

    /** Whether `url` is `page`, one of the dev server's own, whose answer is of the type and never kept. */
    function asks(url: string | undefined, page: string, res: ServerResponse, type = "text/html; charset=utf-8"): boolean {
        if (!url?.split("?")[0]!.endsWith(page)) return false;
        res.setHeader("Content-Type", type);
        res.setHeader("Cache-Control", "no-store");
        return true;
    }

    /** Registers the build a page's Consensus room waits for. "" or why it couldn't be, which the page's game says. */
    async function registerPlayed(project: string, build: string, players: number): Promise<string> {
        // A page of another machine (`vite --host`) asks too: only for what this dev server built
        if (!edits?.knows(build)) return "This dev server didn't build what the page runs. Reload the page and open the room again.";
        try {
            const { word, why } = await register(await findPurr(options.purr, config.root),
                [build, "--players", String(players), "--project", project, "--platform", "web"], config.root);
            if (word !== "sign-in") return why;
            const link = await signIn.open(problem => {
                if (problem) logger.error(prefixed(problem), { timestamp: true });
                else logger.info(prefixed("signed in to PurrNet. Open the room again."), { timestamp: true });
            });
            return `Sign in to PurrNet as a member of this project, then open the room again: ${link}`;
        } catch (error) {
            return (error as Error).message;
        }
    }

    /** What `vite build` made, registered with the project whose Consensus rooms its pages open. */
    async function registerBuilt(): Promise<void> {
        const projects = new Set<string>();
        const unregistered = (why: string) => logger.warn(prefixed(`this build isn't registered for Consensus, so Session.open() will be refused in it. ${why}`),
            { timestamp: true });
        for (const load of lowered?.loads ?? []) {
            const hosting = load.hosting === undefined ? "consensus" : optionText(load.hosting, config.env);
            if (hosting === "player-hosted" || hosting === "single-player" || hosting === "dedicated-server") continue; // None opens its rooms
            const project = load.projectKey === undefined ? "" : optionText(load.projectKey, config.env);
            if (project) projects.add(project);
            if (project === "" && lowered?.opensRooms) {
                logger.warn(prefixed(`${shown(load.file, config.root)}:${load.line}:${load.column}: this build has no PurrNet project. Its rooms ` +
                    "work on a temporary link (https://purrnet.dev/publish-game.mjs). Before you put it on any other site, create a free project on purrnet.dev and " +
                    "give Simulation.load its public key as projectKey, or use hosting: \"player-hosted\"."), { timestamp: true });
            }
            if (project === null) unregistered(`${shown(load.file, config.root)}:${load.line}:${load.column}: Simulation.load's projectKey is only known ` +
                "once the page runs. Write it as text, or as a variable like import.meta.env.VITE_PURRNET_PROJECT.");
        }
        if (!projects.size || registeredBuild === builtPurr) return;
        registeredBuild = builtPurr;
        // purr says which build it made, and sends the file purrnet.dev plays its matches again with where it wants it
        const publisher = !!process.env[PUBLISHER];
        const game = ["--platform", "web", "--replay", generated, ...(shared?.packageArgs ?? []), ...(modeFor("build") === "debug" ? ["--dev"] : [])];
        for (const project of projects) {
            const { word, why } = await register(await findPurr(options.purr, config.root), [out, "--project", project, ...game], config.root, publisher);
            if (word) registeredBuild = null; // The next build of a `--watch` asks again
            if (word === "replay") logger.warn(prefixed(why), { timestamp: true });
            else if (word === "sign-in") {
                unregistered("Nobody is signed in to PurrNet on this machine. Start the dev server and call Session.open() in the page once, " +
                    `which gives a link to sign in, then build again. On a build machine, set ${PUBLISHER} to the project's publisher token.`);
            } else if (word) unregistered(why);
        }
    }

    /** The page (every one, when none is said) takes the project's newest build. */
    function notifyReload(client?: WebSocketClient): void {
        if (!server) return;
        const gameJs = join(out, "game.js");
        const rel = relative(config.root, gameJs).split(sep).join("/");
        const moduleUrl = rel.startsWith("/") ? rel : `/${rel}`;
        let typesHash = "";
        try {
            const match = readFileSync(gameJs, "utf8").match(/typesHash:\s*"([0-9a-f]+)"/i);
            if (match?.[1]) typesHash = match[1];
        } catch {
            // Ignore unreadable file; client will still import moduleUrl
        }
        const mods = server.moduleGraph.getModulesByFile(gameJs.replace(/\\/g, "/"));
        if (mods) for (const mod of mods) server.moduleGraph.invalidateModule(mod);
        (client ?? server.ws).send({
            type: "custom",
            event: "purr:reload",
            data: { module: moduleUrl, typesHash, revision: ++reloadRevision },
        });
    }

    function settings() {
        return simulationSettings(config.root, options);
    }

    function fail(messages: readonly Said[]): false {
        for (const m of messages) (m.kind === "error" ? logger.error : logger.warn)(prefixed(m.text), { timestamp: true });
        failure = messages.find(m => m.kind === "error") ?? messages[0] ?? null;
        if (failure) showError(failure);
        return false;
    }

    function clearFailure(): void {
        // Fixing a broken library can restore the exact previous game. No module changes
        // in that case, so there is no HMR update to take the previous overlay down.
        if (failure && server) server.ws.send({ type: "custom", event: "purr:clear", data: {} });
        failure = null;
    }

    // In every page's overlay, or in one's
    function showError(error: Said, page: Pick<WebSocketClient, "send"> | undefined = server?.ws): void {
        const id = error.file;
        page?.send({
            type: "error",
            err: {
                message: error.text,
                stack: "",
                plugin: "@purrnet/vite",
                ...(id ? { id, loc: { file: id, line: error.line ?? 1, column: error.column ?? 1 } } : {}),
                ...(id && error.line ? { frame: codeFrame(id, error.line) } : {}),
            },
        });
    }

    // What's written into the module's folder is purr's, and git's to leave alone
    function ignoreOutput(): void {
        const ignore = join(out, ".gitignore");
        if (!existsSync(ignore)) {
            writeFileSync(ignore, "# Written by @purrnet/vite (purr web): built again as the dev server starts and by vite build\n*\n");
        }
    }

    function schedule(): void {
        if (timer) clearTimeout(timer);
        timer = setTimeout(() => {
            timer = null;
            void build();
        }, 50); // An editor's save that writes several files is one build
    }

    /** Where the module `id` imports the built game's from. */
    function gameFrom(id: string): string {
        const module = relative(dirname(id.split("?")[0]!), join(out, "game.js")).split(sep).join("/");
        return module.startsWith(".") ? module : `./${module}`;
    }

    /** A file of the project's TypeScript as the page runs it, or null for one it runs as it is. */
    async function transformed(code: string, id: string): Promise<{ code: string; map: ReturnType<MagicString["generateMap"]> } | null> {
        const key = pathKey(id);
        // A file saved since the last lowering (or a new one with a simulated class) is lowered again first, so
        // its classes are where its code has them
        const known = texts.get(key);
        if (known === undefined ? maySimulate(code) : known !== code) await build();
        const classes = bindings.get(key);
        if (!classes?.length) return boundPackage(code, id, config.root); // One tsconfig.json leaves out
        if (texts.get(key) !== code) {
            throw new Error(prefixed(`${shown(id.split("?")[0]!, config.root)} changed during the build. Save it again.`));
        }
        return bound(code, id, classes);
    }

    /**
     * A file's code as the bundle has it: the match's parts left out, each method with Views made into a method of the
     * page's for each lambda (handed what it reads of the match as `__purrV`), and each class bound to the game.
     */
    function bound(code: string, id: string, classes: readonly Binding[]): { code: string; map: ReturnType<MagicString["generateMap"]> } {
        const s = new MagicString(code);
        for (const { start, end, text } of classes.flatMap(c => c.renamed ?? [])) s.overwrite(start, end, text);
        for (const { start, end } of classes.flatMap(c => c.blank)) if (end > start) s.remove(start, end);
        for (const c of classes) {
            const byMethod = new Map<number, Binding["shown"][number][]>();
            for (const shown of c.shown) {
                const list = byMethod.get(shown.in.start) ?? [];
                list.push(shown);
                byMethod.set(shown.in.start, list);
            }
            for (const list of byMethod.values()) {
                list.sort((a, b) => a.arrow.start - b.arrow.start);
                let at = list[0]!.in.start;
                list.forEach((shown, i) => {
                    const head = `${shown.isStatic ? "static " : ""}${shown.method}(__purrV) { return (`;
                    s.overwrite(at, shown.arrow.start, i === 0 ? head : `)(); } ${head}`);
                    for (const read of shown.reads) s.overwrite(read.start, read.end, read.text);
                    at = shown.arrow.end;
                });
                s.overwrite(at, list[0]!.in.end, ")(); }");
            }
        }
        const lines = [
            "",
            `import { bindWorkers as __purrBindWorkers, workerHost as __purrWorkerHost, bindNative as __purrNative, bindEntity as __purrBindEntity, bindEvent as __purrBindEvent, bindPlain as __purrBindPlain, bindInput as __purrBindInput, bindSimulated as __purrBind, lockConstant as __purrLock } from "@purrnet/cheetah/binding";`,
            ...classes.every(c => ["plain", "packet", "constant"].includes(c.kind)) ? [] : [`import * as __purrGame from ${JSON.stringify(gameFrom(id))};`],
        ];
        for (const file of new Set(classes.flatMap(c => c.plain ?? []))) {
            const from = relative(dirname(id.split("?")[0]!), file).split(sep).join("/");
            lines.push(`import ${JSON.stringify(from.startsWith(".") ? from : `./${from}`)};`);
        }
        bindPacket(s, classes.flatMap(c => c.packet ?? []), line => lines.push(line));
        const debug = modeFor(config.command) === "debug";
        if (debug && classes.some(c => c.locals?.length))
            s.prepend('import { bindLocal as __purrLocal, trackLocal as __purrTrack } from "@purrnet/cheetah/binding";\n');
        for (const c of classes) {
            for (const { start, end, body, name, args, isStatic } of c.locals ?? []) {
                if (!debug) { s.remove(start, end); continue; }
                const key = JSON.stringify(c.name + "." + name);
                const page = c.kind === "console";
                const track = page && !isStatic ? `#purrLocal${start} = __purrTrack(this, ${key});` : "";
                s.overwrite(start, body, `static { __purrLocal(this, ${key}, ${JSON.stringify(args)}, ${isStatic}, ${page}); } ${track}`);
            }
            if (c.kind === "plain") {
                lines.push(`__purrBindPlain(${c.name}, ${JSON.stringify(c.name)}${c.family ? `, ${JSON.stringify(c.family)}` : ""});`);
                continue;
            }
            if (c.kind === "event") {
                lines.push(`__purrBindEvent(${c.name}, { name: ${JSON.stringify(c.name)}, game: __purrGame.game, ` +
                    `fields: ${JSON.stringify(c.fields)} });`);
                continue;
            }
            if (c.kind === "input") {
                lines.push(`__purrBindInput(${c.name}, { name: ${JSON.stringify(c.name)}, game: __purrGame.game, ` +
                    `fields: ${JSON.stringify(c.fields)} });`);
                continue;
            }
            if (c.kind === "entity") {
                const slots = (c.slots ?? []).map(s => s.kind === "simulated"
                    ? `{ key: ${JSON.stringify(s.key)}, kind: "simulated", simulated: ${c.name}.components[${JSON.stringify(s.key)}] }`
                    : `{ key: ${JSON.stringify(s.key)}, kind: "component", componentName: ${JSON.stringify(s.componentName)}` +
                      `${s.part !== undefined ? `, part: ${JSON.stringify(s.part)}` : ""} }`);
                const views = (c.entityViews ?? []).map(v => {
                    const slot = (c.slots ?? []).find(s => s.kind === "simulated" && s.simulated === v.simulated);
                    return `{ simulated: ${c.name}.components[${JSON.stringify(slot?.key ?? "")}], names: ${JSON.stringify(v.names)} }`;
                });
                lines.push(`__purrBindEntity(${c.name}, { name: ${JSON.stringify(c.name)}, game: __purrGame.game, ` +
                    `component: __purrGame[${JSON.stringify(c.name)}], slots: [${slots.join(", ")}], views: [${views.join(", ")}] });`);
                continue;
            }
            if (c.lock) {
                const { start, end, of, parts } = c.lock, rest = `, ${JSON.stringify(parts)}, ${JSON.stringify(of)})`;
                if (start === undefined) s.appendLeft(end, `\n__purrLock(${of}${rest};`);
                else s.appendRight(start, "/* @__PURE__ */ __purrLock(").appendLeft(end, rest); // (One that only the match reads is no part of the page)
            }
            if (c.kind !== "simulated") continue;
            if (c.natives?.length) {
                s.appendLeft(c.end, `\nawait __purrNative(${c.name}, __purrGame.game, ${JSON.stringify(c.natives)});\n`);
            }
            if (c.nativeOnly) {
                if (c.workers.length) s.appendLeft(c.end, `\n__purrBindWorkers(${c.name}, { name: ${JSON.stringify(c.name)}, game: __purrGame.game, workers: ${JSON.stringify(c.workers)} }, __purrWorkerHost(__purrGame.game));\n`);
                continue;
            }
            const commands = c.commands.filter(m => !m.dev || modeFor(config.command) === "debug").map(m =>
                `${JSON.stringify(m.name)}: { command: __purrGame[${JSON.stringify(m.purr)}], values: ${JSON.stringify(m.values)} }`);
            const shown = [...c.shown.map(v => ({ event: v.event, method: v.method, isStatic: v.isStatic, verified: v.verified })), ...c.called];
            lines.push(`__purrBind(${c.name}, { name: ${JSON.stringify(c.name)}, game: __purrGame.game, ` +
                `component: __purrGame[${JSON.stringify(c.name)}], ` +
                `statics: ${Object.keys(c.staticFields).length ? `__purrGame[${JSON.stringify(`${c.name}Statics`)}]` : "null"}, ` +
                `fields: ${JSON.stringify(c.fields)}, staticFields: ${JSON.stringify(c.staticFields)}, ` +
                `commands: { ${commands.join(", ")} }, views: ${JSON.stringify(c.views)}, staticViews: ${JSON.stringify(c.staticViews)}, ` +
                `heard: ${JSON.stringify(c.heard)}, shown: ${JSON.stringify(shown)}` +
                `${c.waits.length ? `, waits: ${JSON.stringify(c.waits)}` : ""}` +
                `${c.hidden ? `, hidden: ${JSON.stringify(c.hidden)}` : ""}` +
                `${c.workers.length ? `, workerHost: __purrWorkerHost(__purrGame.game), workers: ${JSON.stringify(c.workers)}` : ""} });`);
        }
        s.append(lines.join("\n") + "\n");
        return { code: s.toString(), map: s.generateMap({ hires: true, source: id.split("?")[0]!, includeContent: true }) };
    }

    /**
     * Has a built page that starts with the game name the game's files itself. Only the page's scripts do otherwise: purr.js was
     * asked for once they had come and run, and the program, the largest, once purr.js had. A page that imports the game
     * later (`await import("./game.js")` after a menu) asks for them then.
     */
    function gameAhead({ path, chunk, bundle }: IndexHtmlTransformContext): HtmlTagDescriptor[] {
        // A project that turned Vite's own preloads off, or says itself where each file is, has its page as it wrote it
        if (!chunk || !bundle || config.build.modulePreload === false || config.experimental.renderBuiltUrl) return [];
        const game = join(out, "game.js"), seen = new Set<string>();
        const starts = (name: string): boolean => {
            if (seen.has(name)) return false;
            seen.add(name);
            const part = bundle[name];
            return part?.type === "chunk" && (Object.keys(part.modules).some(id => pathKey(id.split("?")[0]!) === pathKey(game)) || part.imports.some(starts));
        };
        if (!starts(chunk.fileName)) return [];
        const own = new Set([...readFileSync(game, "utf8").matchAll(/new URL\("\.\/([^"]+)", import\.meta\.url\)/g)].map(file => file[1]!));
        const tags: HtmlTagDescriptor[] = [];
        for (const file of Object.values(bundle)) {
            if (file.type !== "asset" || !file.names.some(name => own.has(basename(name)))) continue;
            const href = config.base === "" || config.base === "./" ? posix.relative(posix.dirname(path), `/${file.fileName}`) : config.base + file.fileName;
            // As purr.js and the page ask for them: asked for otherwise, they'd be downloaded twice
            const how = file.fileName.endsWith(".js") ? { as: "script" } : { as: "fetch", crossorigin: true };
            tags.push({ tag: "link", attrs: { rel: "preload", ...how, href }, injectTo: "head" });
        }
        return tags;
    }

    return {
        name: "@purrnet/vite",
        enforce: "pre",
        api: { options }, // purr-server reads the same simulation settings and authenticator.

        config(user, env) {
            const output = resolve(user.root ?? process.cwd(), options.out ?? "src/game");
            const deny = [...(user.server?.fs?.deny ? [] : VITE_DENIES), PUBLISHED_GAME]; // Vite adds these to the project's own
            return {
                define: { __PURR_CONSOLE__: modeFor(env.command) === "debug", __PURR_TELEMETRY__: telemetry.page(env.command) },
                // What purr writes is the plugin's to tell the page of, once (notifyReload). Vite watching it would put the
                // same build in a second time, and load the page again for the last build's program, gone from the folder.
                server: { fs: { deny }, ...(user.server?.watch === null ? {} : { watch: { ignored: [(path: string) => inside(resolve(path), output)] } }) },
                // The import is injected after Vite's initial scan. Discovering it later reloads the page mid-fetch.
                // The package with it: of a linked one (a workspace's) Vite bundles only what is named here, and the page would
                // have the classes bound in one copy and read in another.
                optimizeDeps: {
                    include: ["@purrnet/cheetah", "@purrnet/cheetah/binding"],
                    ...packagesAhead(resolve(user.root ?? process.cwd()), "rolldownVersion" in (this?.meta ?? {})),
                },
                // Three.js alone is ~610 kB minified and Phaser ~1500 kB, so Vite's 500 kB warned on every game's page:
                // one with ~500 kB beside Phaser is still warned of
                ...(user.build?.chunkSizeWarningLimit === undefined ? { build: { chunkSizeWarningLimit: 2048 } } : {}),
            };
        },

        async configResolved(resolved) {
            config = resolved;
            logger = resolved.logger;
            out = resolve(resolved.root, options.out ?? "src/game");
            generated = resolve(resolved.root, "node_modules", ".purr", "game");
            if (inside(out, resolve(resolved.root, "node_modules"))) {
                throw new Error(prefixed(`purr({ out }) can't be in node_modules, and ${shown(out, resolved.root)} is. Use a folder like "src/game".`));
            }
            if (options.authenticator !== undefined) {
                authenticator = namedInPage(authenticatorFile(options.authenticator, resolved.root, "purr({ authenticator })"), resolved.root);
            }
            frontend = new Frontend(resolved.root);
            cache = new BuildCache(generated, modeFor(resolved.command));
            // `vite build` builds the game before the bundle starts, as `purr web` and then `vite build` would: the
            // bundler's timings measured the game's compile as its slowest plugin's (PLUGIN_TIMINGS), a warning with
            // nothing to do. buildStart finds it built.
            mkdirSync(out, { recursive: true });
            if (resolved.command === "build") prebuilt = await build();
        },

        async buildStart() {
            // Once: a `vite build --watch` builds again each time
            const { ok } = prebuilt ?? await build();
            prebuilt = null;
            started = true;
            // `vite build` stops on it; the dev server serves on, its overlay saying what's wrong
            if (!ok && config.command === "build") throw new Error(prefixed(`The game didn't build. ${failure?.text ?? ""}`));
        },

        async writeBundle() {
            if (config.command === "build" && !config.build.ssr) await registerBuilt();
        },

        async transform(code, id) {
            if (id.startsWith("\0")) return null;
            if (pathKey(id) === pathKey(join(out, "game.js"))) {
                if (building) await building;
                const { families = {}, unset = {} } = lowered ?? {};
                const structs = Object.keys(families).length || Object.keys(unset).length ? 'import { bindStructs as __purrBindStructs } from "@purrnet/cheetah/binding";\n' +
                    `__purrBindStructs(game, ${JSON.stringify(families)}, ${JSON.stringify(unset)});\n` : "";
                const added = `${structs}${shared?.page() ?? ""}${authenticator}`;
                return added ? `${code}\n${added}` : null;
            }
            if (/[\\/]node_modules[\\/]/.test(id) || !/\.(m|c)?[jt]sx?(\?|$)/.test(id)) return boundPackage(code, id, config.root);
            if (building) await building;
            const own = /\.(m|c)?tsx?(\?|$)/.test(id) || bindings.has(pathKey(id)) ? await transformed(code, id) : boundPackage(code, id, config.root);
            // A module that names what the .purr files have runs after the one that gives the page them: imports go first
            if (!shared?.named(code) || /[?&](raw|url)\b/.test(id)) return own;
            // That one runs after Cheetah's own, which may only say such a name in a comment
            library ??= (await this.resolve("@purrnet/cheetah/binding", join(out, "game.js")))?.id ?? "";
            if (library && inside(id.split("?")[0]!, dirname(library))) return own;
            return { map: null, ...own, code: `${own?.code ?? code}\nimport ${JSON.stringify(gameFrom(id))};\n` };
        },

        async handleHotUpdate(ctx) {
            if (inside(ctx.file, out)) return [];
            if (inside(ctx.file, resolve(config.root, "node_modules"))) return;
            const key = pathKey(ctx.file);
            if (!assetSources.has(key) && !/\.(m|c)?tsx?$/.test(ctx.file)) return;
            const isSimulated = assetSources.has(key) || bindings.get(key)?.some(b => b.kind !== "constant") || maySimulate(await ctx.read());
            if (!isSimulated) return;
            if (timer) {
                clearTimeout(timer);
                timer = null;
            }
            const { ok, rebuilt } = await build();
            if (!ok || rebuilt) return [];
            if (assetSources.has(key)) return ctx.modules;
            // Only what this machine shows changed (a @view). A framework's fast refresh (React's) would take the module
            // into the running page, with its classes a second time beside those the match has its objects of
            if (ctx.modules.length) ctx.server.ws.send({ type: "full-reload", path: "*" });
            return [];
        },

        configureServer(dev) {
            server = dev;
            sayStarted(telemetry, dev.config.logger);
            if (modeFor("serve") === "debug") {
                edits = new Edits(dirname(generated), text => logger.warn(prefixed(text), { timestamp: true }));
                edits.serve(dev, notifyReload);
            }
            // Threaded WebAssembly (SharedArrayBuffer) requires cross-origin isolation on the dev server.
            dev.middlewares.use((_req, res, next) => {
                if (!res.getHeader("Cross-Origin-Opener-Policy")) res.setHeader("Cross-Origin-Opener-Policy", "same-origin");
                if (!res.getHeader("Cross-Origin-Embedder-Policy")) res.setHeader("Cross-Origin-Embedder-Policy", "require-corp");
                next();
            });
            dev.middlewares.use((req, res, next) => {
                if (asks(req.url, SCHEDULE, res)) {
                    scheduled().then(made => res.end("json" in made ? schedulePage(made.json, config.root) : scheduleRefused(made.why)), next);
                } else if (asks(req.url, PROFILER, res)) res.end(profilerPage(modeFor("serve")));
                else if (asks(req.url, PROFILER_PLACES, res, "application/json")) {
                    scheduled().then(made => res.end("json" in made ? profilerPlaces(made.json, config.root) : "null"), next);
                } else next();
            });
            // Where the match's time goes, which the pages that play it say, over this connection to each of them
            for (const said of ["purr:profile", "purr:profile-clear"]) dev.ws.on(said, (data: unknown) => dev.ws.send(said, data));
            const changed = (file: string) => {
                // The project's TypeScript and its tsconfig, not the module purr writes nor what's installed
                if (inside(file, out) || inside(file, resolve(config.root, "node_modules"))) return;
                if (pathKey(file) === pathKey(sharedFile(config.root))) {
                    // Ignore our own writes, but restore declarations deleted while Vite is running.
                    if (!shared?.file && !failure) return;
                    if (shared && existsSync(file) && readFileSync(file, "utf8") === shared.text) return;
                    sharedDirty = true;
                    schedule();
                    return;
                }
                if (file.endsWith(".purr") || /[\\/]purr\.packages$/.test(file) || packageReads.some(read => reads(read, file))) {
                    sharedDirty = true;
                    schedule();
                    return;
                }
                if (assetSources.has(pathKey(file)) || /\.(m|c)?tsx?$/.test(file) || /[\\/]tsconfig[^\\/]*\.json$/.test(file)) schedule();
            };
            dev.watcher.on("change", changed);
            dev.watcher.on("add", changed);
            dev.watcher.on("unlink", changed);
            dev.httpServer?.once("close", () => {
                if (timer) clearTimeout(timer);
                signIn.close();
                externalPackages.clear();
                dev.watcher.off("change", changed);
                dev.watcher.off("add", changed);
                dev.watcher.off("unlink", changed);
            });
            dev.ws.on("connection", () => {
                if (failure) setTimeout(() => failure && showError(failure), 100);
            });
            dev.ws.on("purr:consensus", async (asked: { projectKey?: unknown; build?: unknown; players?: unknown }, client) => {
                const build = String(asked?.build ?? "");
                client.send("purr:consensus", { build, why: await registerPlayed(String(asked?.projectKey ?? ""), build, Number(asked?.players)) });
            });
            dev.ws.on("purr:failure", (data: { message?: unknown; at?: { file?: unknown; line?: unknown } | null }, client) => {
                const text = String(data?.message ?? "");
                const file = typeof data?.at?.file === "string" ? data.at.file : undefined;
                const line = typeof data?.at?.line === "number" ? data.at.line : undefined;
                // A line of the Purr the TypeScript became: said at the TypeScript's
                const origin = lowered && file && line && pathKey(file) === pathKey(join(generated, "game.purr"))
                    ? originAt(lowered.map, line) : null;
                const at = origin ? `\n    in the TypeScript: ${shown(origin.file, config.root)}:${origin.line}` : "";
                logger.error(prefixed(text + at), { timestamp: true });
                showError(origin ? { kind: "error", text: text + at, file: origin.file, line: origin.line, column: origin.column }
                    : { kind: "error", text, ...(file && line ? { file, line } : {}) }, client);
            });
        },

        async closeBundle() {
            await edits?.close(); // The dev server ends, or starts again on another config
        },

        configurePreviewServer(preview) {
            preview.middlewares.use((_req, res, next) => {
                if (!res.getHeader("Cross-Origin-Opener-Policy")) res.setHeader("Cross-Origin-Opener-Policy", "same-origin");
                if (!res.getHeader("Cross-Origin-Embedder-Policy")) res.setHeader("Cross-Origin-Embedder-Policy", "require-corp");
                next();
            });
        },

        transformIndexHtml(_html, page) {
            if (config.command !== "serve") return gameAhead(page);
            return [
                // Known before any module of the page's: an invite's `?join=` opens its room as the game's program starts
                { tag: "script", children: "globalThis.PURR_DEV_SERVER = true;", injectTo: "head-prepend" as const },
                { tag: "script", attrs: { type: "module", src: FAILURES }, injectTo: "head" },
                // Before the page's own, whose simulation it hears load
                ...(edits ? [EDITS, PROFILED].map(src => ({ tag: "script", attrs: { type: "module", src }, injectTo: "head-prepend" as const })) : []),
            ];
        },

        resolveId(id) {
            return id === FAILURES || PAGE_SCRIPTS.has(id) ? `\0${id}` : null;
        },

        load(id) {
            const script = id.startsWith("\0") ? PAGE_SCRIPTS.get(id.slice(1)) : undefined;
            if (script) return readFileSync(new URL(`../src/${script}`, import.meta.url), "utf8");
            return id === `\0${FAILURES}` ? FAILURES_CLIENT : null;
        },
    };
}

// Once a process: a change of the Vite config starts its server again
let saidStarted = false;
function sayStarted(telemetry: Telemetry, logger: Logger | undefined): void {
    if (saidStarted) return;
    saidStarted = true;
    void telemetry.started(text => logger?.info(text));
}

function check(options: PurrOptions): void {
    if (!options || typeof options !== "object") {
        throw new Error(prefixed(`purr() needs an options object, like purr({ title: "My game" }), not ${String(options)}`));
    }
    for (const key of Object.keys(options)) {
        if (key === "game") {
            throw new Error(prefixed("purr() has no option \"game\". Remove it. The game is found through tsconfig.json."));
        }
        if (!OPTIONS.includes(key)) throw new Error(prefixed(`purr() has no option "${key}". Use ${OPTIONS.join(", ")}.`));
    }
    if (options.mode !== undefined && !MODES.includes(options.mode)) {
        throw new Error(prefixed(`purr({ mode }) must be "debug", "release" or "distribution", not ${JSON.stringify(options.mode)}`));
    }
    if (options.authenticator !== undefined && (typeof options.authenticator !== "string" || !options.authenticator.trim())) {
        throw new Error(prefixed(`purr({ authenticator }) must be the module that checks who joins, like "./src/auth.ts", not ${JSON.stringify(options.authenticator)}`));
    }
    for (const key of ["tickRate", "maxPlayers"] as const) {
        const value = options[key];
        if (value !== undefined && (!Number.isInteger(value) || value < 1)) {
            throw new Error(prefixed(`purr({ ${key} }) must be a whole number of at least 1, not ${JSON.stringify(value)}`));
        }
    }
    if (options.timeout !== undefined && (!Number.isInteger(options.timeout) || options.timeout < 2 || options.timeout > 3600)) {
        throw new Error(prefixed(`purr({ timeout }) must be a whole number of seconds from 2 to 3600, not ${JSON.stringify(options.timeout)}`));
    }
    if (options.lateJoiners !== undefined && !LATE_JOINERS.includes(options.lateJoiners)) {
        throw new Error(prefixed(`purr({ lateJoiners }) must be "checked", "always-checked" or "never-checked", not ${JSON.stringify(options.lateJoiners)}`));
    }
    if (options.lateJoinLimit !== undefined && (!Number.isInteger(options.lateJoinLimit) || options.lateJoinLimit < 1 || options.lateJoinLimit > 3600)) {
        throw new Error(prefixed(`purr({ lateJoinLimit }) must be a whole number of seconds from 1 to 3600, not ${JSON.stringify(options.lateJoinLimit)}. For no limit, use lateJoiners: "always-checked".`));
    }
    if (options.maxRewind !== undefined && (typeof options.maxRewind !== "number" || !Number.isFinite(options.maxRewind) || options.maxRewind < 0)) {
        throw new Error(prefixed(`purr({ maxRewind }) must be a number of seconds of at least 0, not ${JSON.stringify(options.maxRewind)}`));
    }
    if (options.prediction !== undefined && !PREDICTIONS.includes(options.prediction)) {
        throw new Error(prefixed(`purr({ prediction }) must be "rollback", "delay" or "owned", not ${JSON.stringify(options.prediction)}`));
    }
    if (options.predictionRange !== undefined && !isRange(options.predictionRange)) {
        throw new Error(prefixed(`purr({ predictionRange }) must be a number above 0, in world units, not ${JSON.stringify(options.predictionRange)}`));
    }
    if (options.earlyInputs !== undefined && typeof options.earlyInputs !== "boolean") {
        throw new Error(prefixed(`purr({ earlyInputs }) must be true or false, not ${JSON.stringify(options.earlyInputs)}`));
    }
    if (options.hostMigration !== undefined && typeof options.hostMigration !== "boolean") {
        throw new Error(prefixed(`purr({ hostMigration }) must be true or false, not ${JSON.stringify(options.hostMigration)}`));
    }
    if (options.propagateOwnership !== undefined && typeof options.propagateOwnership !== "boolean") {
        throw new Error(prefixed(`purr({ propagateOwnership }) must be true or false, not ${JSON.stringify(options.propagateOwnership)}`));
    }
    if (options.pixels !== undefined && typeof options.pixels !== "boolean") {
        throw new Error(prefixed(`purr({ pixels }) must be true or false, not ${JSON.stringify(options.pixels)}`));
    }
    if (options.telemetry !== undefined && typeof options.telemetry !== "boolean") {
        throw new Error(prefixed(`purr({ telemetry }) must be true or false, not ${JSON.stringify(options.telemetry)}`));
    }
    if (options.title !== undefined && (typeof options.title !== "string" || !options.title.trim())) {
        throw new Error(prefixed(`purr({ title }) must be a non-empty string, not ${JSON.stringify(options.title)}`));
    }
}

function prefixed(text: string): string {
    return text.startsWith("purr: ") ? text : `purr: ${text}`;
}

function inside(path: string, folder: string): boolean {
    const r = relative(folder, path);
    return r === "" || (r !== ".." && !r.startsWith(`..${sep}`) && !isAbsolute(r));
}

/** The lines around a file's line, as the overlay shows them under its message: "" where the file can't be read. */
function codeFrame(file: string, line: number): string {
    let lines: string[];
    try {
        lines = readFileSync(file, "utf8").split(/\r?\n/);
    } catch {
        return "";
    }
    const first = Math.max(1, line - 2), last = Math.min(lines.length, line + 2);
    const width = String(last).length;
    const shown: string[] = [];
    for (let n = first; n <= last; n++) shown.push(`${n === line ? ">" : " "} ${String(n).padStart(width)} | ${lines[n - 1]}`);
    return shown.join("\n");
}
