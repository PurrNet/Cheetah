// What the scripts that run Unity in batch mode share (run.mjs: the package's tests in an editor; players.mjs: a
// player built by an editor, and run): the identities project copied to a work folder, an editor or a player started
// with -batchmode -nographics and ended when its time is up, and what a launch that went badly says.

import { spawn } from "node:child_process";
import { createHash } from "node:crypto";
import { cpSync, existsSync, mkdirSync, readdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { basename, dirname, extname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { endTree, kill, killTrees, processes } from "../../tools/test_program.mjs";
import { unityDiagnostic } from "./unity-diagnostic.mjs";
import { isNewer, writeNewer } from "./newer.mjs";
import { isOlder, writeOlder } from "./older.mjs";
import { bringPurrNet } from "../demo.mjs";

const here = dirname(fileURLToPath(import.meta.url));
export const repository = dirname(dirname(here));
// The project that is copied and the package Unity is given: the checkout's own folders, or copies of them that
// PURR_UNITY_PROJECT and PURR_UNITY_PACKAGE name. Unity reads a package where it is, all through a run, and several
// runs in a row copy the project each: runs that go on while the checkout is edited are given copies made as they
// began.
const project = process.env.PURR_UNITY_PROJECT ? resolve(process.env.PURR_UNITY_PROJECT) : join(repository, "unity", "Identities");
export const packageFolder = process.env.PURR_UNITY_PACKAGE ? resolve(process.env.PURR_UNITY_PACKAGE) : join(repository, "unity", "dev.purrnet.cheetah");

let said = "unity tests";

// How this script's lines begin
export function named(name) {
    said = name;
}

export function fail(message) {
    console.error(`${said}: ${message}`);
    process.exit(1);
}

export function say(message) {
    console.log(`${said}: ${message}`);
}

// The command's arguments: `--name value` for each of `valued`, `--name` alone for each of `flags`
export function arguments_(valued, flags, defaults, usage) {
    const options = { ...defaults };
    for (let i = 2; i < process.argv.length; i++) {
        const arg = process.argv[i];
        if (flags.includes(arg)) options[arg.slice(2)] = true;
        else if (valued.includes(arg) && i + 1 < process.argv.length) options[arg.slice(2)] = process.argv[++i];
        else fail(`unknown argument ${arg}: ${usage}`);
    }
    return options;
}

// The editor and the purr command a run names, each checked to be there
export function tools(options, usage, fetchPurr = false) {
    for (const needed of fetchPurr ? ["editor", "work"] : ["editor", "purr", "work"]) {
        if (!options[needed]) fail(`--${needed} is missing: ${usage}`);
    }
    const editor = resolve(options.editor);
    if (!existsSync(editor)) fail(`there is no Unity editor at ${editor}`);
    const limit = Number(options.limit);
    if (!(limit > 0)) fail(`--limit ${options.limit} isn't a number of seconds`);
    if (fetchPurr) return { editor, limit };
    let purr = resolve(options.purr);
    if (!existsSync(purr) && existsSync(purr + ".exe")) purr += ".exe";
    if (!existsSync(purr)) fail(`there is no purr command at ${purr}: build and install one (compiler/cli/CMakeLists.txt, PURR_TEST_INSTALLATION)`);
    return { editor, purr, limit };
}

// The editor's version, which the project says it's of so Unity doesn't ask to upgrade it: the folder Unity Hub
// installs an editor in is named for it (<version>/Editor/Unity.exe; on macOS <version>/Unity.app/Contents/MacOS/Unity)
export function editorVersion(editor) {
    const match = editor.replaceAll("\\", "/").match(/\/(\d+\.\d+\.\d+[abfp]\d+)\//);
    if (match) return match[1];
    fail(`can't tell the version of the editor at ${editor}: its path has no folder named for one (6000.0.85f2)`);
}

// The editor's own files (Data on Windows and Linux, the app's Contents on macOS)
export function editorData(editor) {
    return editor.replaceAll("\\", "/").endsWith("/Contents/MacOS/Unity") ? dirname(dirname(editor)) : join(dirname(editor), "Data");
}

/** Ends the run where the editor can't build for `what`: `folder` of its PlaybackEngines isn't there, and Unity Hub's `module` puts it there. */
export function needsModule(editor, folder, module, what) {
    const at = join(editorData(editor), "PlaybackEngines", folder);
    if (!existsSync(at)) fail(`this editor can't build ${what}: add the module "${module}" to it in Unity Hub (${at} isn't there)`);
}

// The version of a package the editor comes with, or `otherwise` for one it gets from the registry
export function builtIn(editor, name, otherwise) {
    const data = editor.replaceAll("\\", "/").endsWith("/Contents/MacOS/Unity")
        ? join(dirname(dirname(editor)), "Resources")
        : join(dirname(editor), "Data", "Resources");
    const manifest = join(data, "PackageManager", "BuiltInPackages", name, "package.json");
    return existsSync(manifest) ? JSON.parse(readFileSync(manifest, "utf8")).version : otherwise;
}

// The version of a package the editor brings as a tarball (e.g. Input System or IDE packages), or `otherwise`
export function bundled(editor, name, otherwise) {
    const folder = join(editorData(editor), "Resources", "PackageManager", "Editor");
    const tarball = existsSync(folder) ? readdirSync(folder).find((f) => f.startsWith(name + "-") && /^\d/.test(f.slice(name.length + 1)) && f.endsWith(".tgz")) : null;
    return tarball ? tarball.slice(name.length + 1, -".tgz".length) : otherwise;
}

// The folders of the packages in a project's Packages folder, but PurrNet's (withPurrNet) and what purr writes
function ownPackages(folder) {
    const packages = join(folder, "Packages");
    if (!existsSync(packages)) return [];
    return readdirSync(packages, { withFileTypes: true }).filter((e) => e.isDirectory() && !e.name.startsWith("dev.purrnet.")).map((e) => join(packages, e.name));
}

// The identities project as the repository has it, in <work>/<the editor's version>/Identities, or the project `from`
// names in a folder of its own name beside it (run.mjs --project): what an earlier run left of Assets goes, its Library
// stays for the next import (`clean`: it goes too, for a first import). The package is the project's by its folder,
// those in its own Packages folder are copied, the test framework and Mathematics as the editor has them, the modules of Unity's own the project's manifest
// lists (the physics project's, com.unity.modules.physics) as it lists them, and the IDE packages it lists (the
// porter's project's, com.unity.ide.rider and com.unity.ide.visualstudio), the Input System and AI Navigation as the
// editor brings them. `purr`, the command
// the run builds with: the C# an earlier run's purr wrote of the game goes where it was another (generatedBy).
export function copyProject(editor, workFolder, clean, from, purr, role = "") {
    const version = editorVersion(editor);
    const work = join(resolve(workFolder), version);
    const source = from ? resolve(from) : project;
    // Unity also writes TestResults.xml under its default product name,
    // derived from the project directory. Concurrent editors need distinct names.
    if (role && !/^[a-zA-Z0-9_-]+$/.test(role)) fail("Use a simple role name for the test project");
    const copy = join(work, (from ? basename(source) : "Identities") + (role ? "-" + role : ""));
    mkdirSync(work, { recursive: true });
    if (clean) rmSync(copy, { recursive: true, force: true });
    if (purr) generatedBy(copy, purr);
    for (const folder of ["Assets", "ProjectSettings"]) rmSync(join(copy, folder), { recursive: true, force: true });
    mkdirSync(join(copy, "Packages"), { recursive: true });
    cpSync(join(source, "Assets"), join(copy, "Assets"), { recursive: true });
    cpSync(join(source, "ProjectSettings"), join(copy, "ProjectSettings"), { recursive: true });
    for (const old of ownPackages(copy)) rmSync(old, { recursive: true });
    for (const own of ownPackages(source)) cpSync(own, join(copy, "Packages", basename(own)), { recursive: true });
    if (isOlder(version)) writeOlder(copy);
    if (isNewer(version)) writeNewer(copy);
    const listed = join(source, "Packages", "manifest.json");
    const modules = {};
    if (existsSync(listed)) {
        for (const [name, version] of Object.entries(JSON.parse(readFileSync(listed, "utf8")).dependencies ?? {})) {
            if (name.startsWith("com.unity.modules.")) modules[name] = version;
            else if (name.startsWith("com.unity.ide.")) modules[name] = bundled(editor, name, version);
            else if (name === "com.unity.inputsystem" || name === "com.unity.ai.navigation") modules[name] = builtIn(editor, name, bundled(editor, name, version));
        }
    }
    writeFileSync(join(copy, "ProjectSettings", "ProjectVersion.txt"), `m_EditorVersion: ${version}\n`);
    const controls = "com.unity.modules.uielementscontrols";
    writeFileSync(join(copy, "Packages", "manifest.json"), JSON.stringify({
        dependencies: {
            "dev.purrnet.cheetah": "file:" + packageFolder.replaceAll("\\", "/"),
            "com.unity.test-framework": builtIn(editor, "com.unity.test-framework", "1.4.6"),
            "com.unity.mathematics": builtIn(editor, "com.unity.mathematics", "1.3.2"),
            // What the game's shown lines reach (Assets/Game/Shown.cs): Unity's own Image, Animator, AudioSource and
            // ParticleSystem
            "com.unity.ugui": builtIn(editor, "com.unity.ugui", "2.0.0"),
            "com.unity.modules.animation": "1.0.0",
            "com.unity.modules.audio": "1.0.0",
            "com.unity.modules.particlesystem": "1.0.0",
            "com.unity.modules.imgui": "1.0.0",
            "com.unity.modules.jsonserialize": "1.0.0",
            // UI Toolkit's Label, TextField and ScrollView, a module of their own from Unity 7000.0.0b2 on
            ...(builtIn(editor, controls, null) ? { [controls]: "1.0.0" } : {}),
            ...modules,
        },
    }, null, 2) + "\n");
    // What an earlier runner left for an editor whose compiler refused the API's language version: a copy of the package
    rmSync(join(work, "package"), { recursive: true, force: true });
    return { version, work, copy };
}

// Fixtures that exercise the optional PurrNet integration use its PlayerID and transports. `purrnet`
// is the folder with PurrNet's package.json (in its repository, Assets/PurrNet), read and never written: a copy goes
// into the project's own Packages folder (bringPurrNet), its telemetry compiled out. With it, every module of Unity's
// the editor has but the one that reports what a player does, since PurrNet's code uses them freely (physics,
// animation, web requests, UI) and its package.json names none; and PurrNet's settings at what PurrNet starts them
// at, which its post-processor otherwise writes from every assembly's run at once.
// Returns PurrNet's package.json.
export function withPurrNet(editor, copy, purrnet) {
    if (!purrnet) fail("--purrnet is missing: the folder with PurrNet's package.json (dev.purrnet.purrnet; in its repository, Assets/PurrNet), required for this integration test");
    const { meta } = bringPurrNet(resolve(purrnet), join(copy, "Packages"));
    addPurrNetModules(editor, copy);
    const settings = join(copy, "ProjectSettings", "PurrNetSettings.asset");
    if (!existsSync(settings)) writeFileSync(settings, "{}\n");
    return meta;
}

export function addPurrNetModules(editor, copy) {
    const listed = join(copy, "Packages", "manifest.json");
    const manifest = JSON.parse(readFileSync(listed, "utf8"));
    const data = editor.replaceAll("\\", "/").endsWith("/Contents/MacOS/Unity") ? join(dirname(dirname(editor)), "Resources") : join(dirname(editor), "Data", "Resources");
    for (const entry of readdirSync(join(data, "PackageManager", "BuiltInPackages"), { withFileTypes: true })) {
        if (entry.isDirectory() && entry.name.startsWith("com.unity.modules.") && entry.name !== "com.unity.modules.unityanalytics") manifest.dependencies[entry.name] ??= "1.0.0";
    }
    writeFileSync(listed, JSON.stringify(manifest, null, 2) + "\n");
}

// The C# purr writes of the game's types into a copy (Packages/dev.purrnet.cheetah.generated) is made again where
// another purr builds this run than wrote it: an older purr's C# can name what the package no longer has, and Unity
// then compiles nothing, in batch mode ends at once, and runs no editor code of the package that would write it again.
// The copy's generated-by.txt names the purr that writes it, by its executable's
// SHA-256. The folder is purr's own in a copy these scripts made, and goes whole: the run's first launch compiles the
// project without it, as a first run does, and purr writes it again as it builds the game.
export function generatedBy(copy, purr) {
    const record = join(copy, "generated-by.txt");
    const now = createHash("sha256").update(readFileSync(purr)).digest("hex") + "\n";
    const generated = join(copy, "Packages", "dev.purrnet.cheetah.generated");
    const was = existsSync(record) ? readFileSync(record, "utf8") : null;
    if (existsSync(generated) && was !== now) {
        rmSync(generated, { recursive: true, force: true });
        // ...and how its components are saved, which purr reads again only for another version of itself
        rmSync(join(copy, "Library", "Purr", "package", "components.json"), { force: true });
        say(`the copy's ${join("Packages", "dev.purrnet.cheetah.generated")} was written by ${was ? "another purr" : "a purr no record names"}: it goes, and ${purr} writes it again as it builds the game`);
    }
    if (was !== now) {
        mkdirSync(copy, { recursive: true });
        writeFileSync(record, now);
    }
}

// What an editor that has ended may leave running for a moment. Unity 6000.6 and 7000 keep a project's data store
// in a process of its own (Unity.DataStore.exe, and a UnityAutoQuitter.exe that watches it), ask it to stop as the
// editor ends and don't wait long for it ("Unity Data Store service shutdown timeout" in the editor's log). An
// editor started on the same project while it is still there ends at once: "Failed to initialise UDS client in the
// Editor: the data store's shared state, created by another Unity process for this project, is unusable." These
// scripts start one editor after another on one project, so a launch is over when the data store is gone too, and
// it and its watcher are ended where it outstays `linger` seconds. Only the children of the program that ended are
// looked at, and only those made before it ended: no other editor's. The watcher alone is not waited for: Unity
// 6000.0.85f2, which has no data store, has one too, it outlives its editor by 3 to 7 seconds, and the next editor
// starts beside it as it always did.
//
// An editor's asset import worker is waited for as the data store is. It is a Unity.exe the editor starts (a first
// import does), a client of the same data store with the same shared state, and one that was still starting when
// its editor ended holds that state after the store itself has gone: the next editor then ends with 'Failed to
// create named semaphore "/udsMem..." Error: Already exists' and "Failed to initialise UDS client in the Editor"
// (6000.6.3f1, once, the editor after the one that built the game, on a machine busy with other work).
const store = "unity.datastore.exe";
const worker = "unity.exe";
const held = new Map([[store, "its data store"], [worker, "its import worker"]]);
const lingerers = new Set([store, worker, "unityautoquitter.exe"]);
const linger = 30;

const leftBy = async (pid, ended) => (await processes()).filter((one) => one.parent === pid && one.made <= ended && lingerers.has(one.name.toLowerCase()));

// Resolves once the program `pid`, which ended at `ended` (Date.now()), has left no data store and no import worker
// running
export async function settled(what, pid, ended) {
    const seen = new Set();
    for (;;) {
        const left = await leftBy(pid, ended);
        const holding = left.filter((one) => held.has(one.name.toLowerCase()));
        if (!holding.length) break;
        for (const one of holding) seen.add(held.get(one.name.toLowerCase()));
        if (Date.now() - ended > linger * 1000) {
            for (const one of left) kill(one.pid);
            say(`${what} left ${left.map((one) => one.name).join(" and ")} running ${linger} seconds after it ended: ended`);
            return;
        }
        await new Promise((again) => setTimeout(again, 300));
    }
    // Said only where one was seen left (asking takes seconds itself on a busy machine), and was there long enough
    // for the next editor to have met it
    const waited = (Date.now() - ended) / 1000;
    if (seen.size && waited >= 2) say(`${what} had ended ${waited.toFixed(1)} s before ${[...seen].join(" and ")} had`);
}

// An editor ended before it ended itself (at its limit, or once its match's other side had failed), and what it had
// started, over when all of it has gone. An editor that was ended while it compiled left Unity's build tools running
// (bee_backend.exe, the cmd.exe it started, Unity.ILPP.Trigger.exe: seen once, by the session that built live
// reload), which held the launch's log and the project's Library/Bee. The editor started next on that project
// then fails its first compile by no fault of the project's ("Unable to rename state file
// 'Library/Bee/TundraBuildState.state'": buildSystemFailed, below), which is the likely cause of the times that
// was seen. No other editor's processes are touched: none is under this one's.
export async function cutShort(what, child) {
    const left = await endTree(child, { seconds: linger });
    if (left.length) say(`${what} was ended, and ${left.map((one) => one.name).join(", ")} that it had started ${left.length === 1 ? "is" : "are"} still there ${linger} seconds later: the next editor on this project may find its files held`);
}

// An editor whose tests are over and which stays. Unity 6000.6 and 7000 start a project's data store as the editor
// starts, and where it hasn't come up in time go on without it ("Unity Data Store initialise timeout, continuing as
// client processing", on a busy machine). Such an editor ran its tests, wrote their results, said "Test run
// completed. Exiting with code 0", and then never ended: its log stops before the lines of the data store's
// shutdown, and it was there 20 minutes later (6000.6.3f1, once, the client of a match). So an editor whose log says
// all three of those (the store never came up, the run is over with a code, the store's shutdown isn't done) is
// ended `wedge` seconds after it said the run was over, and its launch gives the code it said. Nothing else is
// excused: an editor that stays for another reason is ended at its limit and fails, as before.
const wedge = 60;

function wedged(log) {
    let text;
    try {
        text = readFileSync(log, "utf8");
    } catch {
        return null;
    }
    if (!text.includes("Unity Data Store initialise timeout")) return null;
    const over = [...text.matchAll(/^Test run completed\. Exiting with code (\d+)/gm)].pop();
    if (!over) return null;
    if (/Unity Data Store service was successfully shut down|Shut down UDS service system complete/.test(text.slice(over.index))) return null;
    return Number(over[1]);
}

// Watches a started editor for that, every few seconds. Gives what to call once the editor has ended: the code its
// log said where it was ended for staying, null where it ended by itself or for anything else.
export function staying(child, log, what) {
    let since = 0, code = null;
    const timer = setInterval(() => {
        if (code !== null) return;
        const said = wedged(log);
        if (said === null) since = 0;
        else if (!since) since = Date.now();
        else if (Date.now() - since >= wedge * 1000) {
            code = said;
            say(`${what} said its tests were over (code ${said}) and was still there ${wedge} seconds later, its data store never having come up as it started (Unity's own "Unity Data Store initialise timeout"): ended, and its run is what it said`);
            killTrees(child);
        }
    }, 5000);
    return () => {
        clearInterval(timer);
        return code;
    };
}

// The file a launch's log is written to: `log` with what an earlier launch wrote there gone, or a file beside it
// under another name where that one can't be removed, because a process still has it open (Windows' EPERM or EBUSY;
// nowhere else does an open file stay). The first editor started on a machine starts Unity.Licensing.Client.exe,
// which is handed that editor's -logFile as it starts and keeps it open for as long as any editor of the version
// line runs, in this checkout or in another: the editor that started it has long ended, and the next launch of
// that name ended on its rmSync before Unity had started (seen 2026-12-05, 6000.0.85f2, the client serving another
// checkout's editor meanwhile). What an editor ended in its compile leaves holds its log the same way (cutShort,
// above). So build.log is then build.2.log, or the first of build.3.log to build.9.log that can be removed. Who
// launches says which file is written and reads that one: `launch` below gives it as its result's `log`. The
// names not used are removed where they can be, so a folder holds one log of a launch and no older one beside it.
// Any other reason a file can't be removed is thrown as it was.
const logNames = 9;

export function freshLog(log) {
    const dot = extname(log);
    let used = null;
    for (let n = 1; n <= logNames; n++) {
        const file = n === 1 ? log : `${log.slice(0, log.length - dot.length)}.${n}${dot}`;
        try {
            rmSync(file, { force: true });
            used ??= file;
        } catch (error) {
            if (error.code !== "EPERM" && error.code !== "EBUSY") throw error;
        }
    }
    if (used === null) {
        fail(`${log} can't be removed, nor any of the ${logNames - 1} names beside it (${basename(log, dot)}.2${dot} to .${logNames}${dot}): a process has each open. ` +
            "End the Unity processes left on this machine that no editor uses (Unity.Licensing.Client.exe keeps the log of the editor that started it; an editor ended in its compile leaves bee_backend.exe), or give the run another work folder");
    }
    return used;
}

// A folder a player ran in a moment ago: Windows keeps it held until the player's last process (its crash handler)
// is gone, so its removal is tried again for `ms`. What still holds it then is thrown. Node's own maxRetries doesn't
// try again on Windows' EPERM (24.14.1).
export function gone(folder, ms = 10000) {
    const until = Date.now() + ms;
    for (;;) {
        try {
            rmSync(folder, { recursive: true, force: true });
            return;
        } catch (error) {
            if (!["EPERM", "EBUSY", "ENOTEMPTY"].includes(error.code) || Date.now() >= until) throw error;
        }
        Atomics.wait(new Int32Array(new SharedArrayBuffer(4)), 0, 0, 250);
    }
}

// One program of Unity's (an editor, or a player it built), in batch mode with no graphics, ended with what it
// started when its time is up. Gives its exit code, or "time", and the log it wrote (freshLog: `log`, or a file
// beside it where a process still holds that one).
export function launch(program, args, { log: asked, limit, env = {}, what }) {
    const log = freshLog(asked);
    const all = ["-batchmode", "-nographics", "-logFile", log, ...args];
    say(`${what} (at most ${limit} s): ${log}${log === asked ? "" : ` (${basename(asked)} is held open by a process that outlived the launch that wrote it)`}`);
    const started = Date.now();
    return new Promise((done) => {
        const child = spawn(program, all, {
            stdio: "ignore",
            windowsHide: true,
            env: { ...process.env, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "", ...env },
        });
        const stayed = staying(child, log, what);
        let timed = false;
        const timer = setTimeout(async () => {
            timed = true;
            stayed();
            await cutShort(what, child);
            done({ code: "time", log, seconds: limit });
        }, limit * 1000);
        child.on("exit", (ownCode) => {
            if (timed) return; // Ended at its limit: the timer says so, once what it started has gone
            clearTimeout(timer);
            const ended = Date.now();
            const code = stayed() ?? ownCode;
            const result = { code, log, seconds: Math.round((ended - started) / 100) / 10 };
            // A built player keeps no data store: only an editor is asked after
            if (/^unity(\.exe)?$/i.test(basename(program))) settled(what, child.pid, ended).then(() => done(result));
            else done(result);
        });
        child.on("error", (error) => {
            clearTimeout(timer);
            stayed();
            fail(`can't start ${program}: ${error.message}`);
        });
    });
}

export function tail(log, lines = 60) {
    if (!existsSync(log)) return "(no log was written)";
    return readFileSync(log, "utf8").split(/\r?\n/).slice(-lines).join("\n");
}

// What an editor's log says when it ended as it started on the shared state another Unity process of the project
// still held (`settled`, above, waits for the ones these scripts know of), and what that means to who reads a failure
export const storeHeld = "Failed to initialise UDS client in the Editor";
export const storeHeldMeans =
    `Unity's editor ended as it started ("${storeHeld}"): another Unity process on this project still held its data store's shared state. ` +
    "None of the project's code had run. If no other editor has the project open, it was a process the editor before it left (its data store, or an import worker): run the test again";

// ...and when Unity's build system failed by itself as the editor compiled (seen once, 6000.6.3f1, the first compile
// of a project just copied, on a busy machine: "bee_backend: error: Unable to rename state file
// 'Library/Bee/TundraBuildState.state' => 'Library/Bee/TundraBuildState.state.map'", then "Internal build system
// error. Read the full binlog without getting a BuildFinishedMessage." and "Scripts have compiler errors.", with
// no error of a script's). Said before the log's own lines, which follow it.
export const buildSystemFailed = "Internal build system error";
export const buildSystemFailedMeans =
    `Unity's build system failed by itself as the editor compiled ("${buildSystemFailed}"): no script of the project has an error where the log names none below. Run the test again`;

// What a launch that didn't go well says: a licence asked for, compile errors, purr's errors, or the log's end
export function explain(result) {
    const text = existsSync(result.log) ? readFileSync(result.log, "utf8") : "";
    if (/No valid Unity Editor license found|Unity has not been activated|com\.unity\.editor\.headless.*was not found/i.test(text)) {
        return "Unity asked for a licence in batch mode, which nobody is there to give: activate this editor in Unity Hub, then run the tests again";
    }
    if (text.includes(storeHeld)) return storeHeldMeans;
    const lines = text.split(/\r?\n/);
    const errors = lines.filter(unityDiagnostic);
    const unique = [...new Set(errors)].slice(0, 30);
    const first = text.includes(buildSystemFailed) ? buildSystemFailedMeans + ".\n" : "";
    return first + (unique.length ? unique.join("\n") + "\n\n" : "") + `the end of ${result.log}:\n${tail(result.log)}`;
}

function attribute(tag, name) {
    const match = tag.match(new RegExp(`\\b${name}="([^"]*)"`));
    return match ? match[1] : "";
}

function unescape(text) {
    return text.replaceAll("&lt;", "<").replaceAll("&gt;", ">").replaceAll("&quot;", '"').replaceAll("&apos;", "'").replaceAll("&amp;", "&");
}

// A test run's results (NUnit 3 XML, as Unity's test framework writes it): how many ran, and each one that failed
export function results(file) {
    if (!existsSync(file)) return null;
    const xml = readFileSync(file, "utf8");
    const run = xml.match(/<test-run\b[^>]*>/);
    if (!run) return null;
    const failed = [], skipped = [];
    for (const test of xml.matchAll(/<test-case\b[^>]*>[\s\S]*?<\/test-case>|<test-case\b[^>]*\/>/g)) {
        const open = test[0].match(/<test-case\b[^>]*>/)[0];
        const result = attribute(open, "result");
        if (result !== "Failed" && result !== "Skipped") continue;
        const message = test[0].match(/<message><!\[CDATA\[([\s\S]*?)\]\]><\/message>/);
        (result === "Failed" ? failed : skipped).push(`${unescape(attribute(open, "fullname"))}: ${message ? message[1].trim() : "(no message)"}`);
    }
    return {
        total: Number(attribute(run[0], "total")), passed: Number(attribute(run[0], "passed")),
        failed: Number(attribute(run[0], "failed")), skipped: Number(attribute(run[0], "skipped")), failures: failed, skips: skipped,
    };
}

// No editor is left behind: each launch ended by itself or was ended with its children. One that outlived its launch
// would hold the work folder's Library.
export function nothingLeft(copy) {
    const lock = join(copy, "Temp", "UnityLockfile");
    if (!existsSync(lock)) return;
    try {
        rmSync(lock);
    } catch {
        fail(`an editor still holds ${copy} after the tests ended: end it (its Temp/UnityLockfile is in use)`);
    }
}
