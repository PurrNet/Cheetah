// Runs the tests of the Unity package's adapter to PurrNet's transports (Runtime/Transports) in a Unity editor: a
// project is made in a work folder from the identities project (unity/Identities), what unity/tests/transports/project
// adds to it, and a copy of PurrNet's package; its game is built with purr; one editor runs the checks that need one
// machine; and two editors, a host and a client on a copy of the project each, play one match over PurrNet's UDP
// Transport on the loopback address, once as the network is and once with packets dropped and held. Every editor
// is started with -batchmode -nographics and ended when its time is up.
//
//   node unity/tests/transports.mjs --editor <Unity executable> --purr <purr command> --purrnet <PurrNet's package>
//       --work <folder> [--limit <seconds a launch may take, 1200>] [--clean]
//       [--only build|one|two|scenes|manager|manager-scenes|manager-identities|manager-migrate|lossy|paced|reliable|shown|menu|cost|live|live-manager|live-refused|virtual|virtual-live|cost8|relay|scene|migrate|auth|auth-manager|auth-server|auth-server-linux|auth-players|player|players|player-joins|player-hosts[,<another>...]]
//       [--backend mono|il2cpp|coreclr] [--relay <master server>] [--relay-key <key>] [--page]
//
//   --purrnet  the folder that has PurrNet's package.json (dev.purrnet.purrnet; in its repository, Assets/PurrNet).
//              It is read and never written: the project gets a copy, in its own Packages folder
//   --clean    starts from no Library (a first import) and takes PurrNet's folder anew
//   --only     the steps to run, with commas between them (the others' results are the last run's): the build, the one-editor checks, the
//              match of two editors, which scenes a machine that joins keeps and loads (JoinScenesTests.cs), the
//              two editors' match with packets dropped and held, the same at thirty frames a second,
//              the same on a carrier of the tests' own that has one reliable channel (TCP on the loopback address),
//              a match in which the client predicts lines shown once ahead of a host that changes and stops them
//              (ShownLinesTests.cs),
//              the match made with the buttons of the package's sample (Samples~/HostAndJoin), what a frame costs
//              with one client, the game changed in the host's editor while they play the match (live: the other
//              editor is sent it and builds it, and both matches take it in, LiveMatchTests.cs), the same with a
//              simulated C# edit on a NetworkManager, where the client is asked first (live-manager) and says no
//              (live-refused), the match and the live change again with a client that is a virtual player of
//              Multiplayer Play Mode's (virtual, virtual-live: the host's own project, opened as Unity opens one),
//              and (cost8, which only --only runs: eight
//              more editors, each on a copy of the project) with eight. `scene`, which only --only runs too, has an editor make the sample's scene
//              anew (PlainCallsTests.cs, HostAndJoinScene) and writes it into the package, to be checked in: run
//              it on the oldest editor the package says it works in, as a newer one's scene may not open there.
//              And the match in a built player, which only --only runs as well: `player` has the editor build the
//              project's Windows player with --backend's scripting backend (Assets/PlayerBuild/MatchPlayerBuild.cs;
//              the editor needs that backend's module), `players` has two of that player play the match, a host
//              and a client (Assets/Player/MatchPlayer.cs), `player-joins` an editor host it and the player join,
//              `player-hosts` the player host it and an editor join. A player is run with -batchmode -nographics
//              and ended when its time is up, as an editor is; while it runs, the sockets its process has are
//              asked of Windows, and one on any address but the loopback one fails the step.
//              `migrate`, which only --only runs, alone or with build: a match of three editors that changes hands
//              (MigrateTests.cs), once with a host that leaves and once with one whose transport stops under the
//              match. Its game is another, the same with `hostMigration = true` in its settings, so the step
//              builds that one first, and the first run of any other step after it builds the usual one again
//              `auth`, `auth-manager` and `auth-server`, which only --only runs, alone or with build: who joins is
//              checked by a class of the game's (AuthTests.cs), by the editor that hosts, by PurrNet's server, and
//              by a dedicated server built from the project, with the class in a program beside it. The game's
//              settings name the class for these steps alone, which is no part of what purr builds.
//              `auth-server-linux` is the same with the server built for Linux, and run there: in a container of
//              the oldest Linux there is support for, where Docker runs them.
//              `auth-players` builds --backend's player of it, its unused code stripped, and two of that player play
//              the match, the one that hosts asking the class of the other
//   --page     with the `auth` steps: the game has no `[assembly: Settings]`, and its settings, the class with them, are
//              the page's (Project Settings > PurrNet Cheetah > Match). Give it a work folder of its own, or build with it
//   --backend  mono (when not given), il2cpp or coreclr: which player the player steps build and run
//   --relay    with --only relay, and never otherwise: the two-editor match through PurrNet's relay (Purr
//              Transport), by the master server named, or "default" for the one PurrNet ships with;
//              --relay-key is the project's key where the relay asks for one. It reaches a service outside this
//              machine and its sockets are on every interface, so it is run by hand, and no test
//              registered in CTest does. It has never been run.
//
// But for that step, nothing listens anywhere but on 127.0.0.1, on ports found free as each run starts, and nothing
// reaches PurrNet's relay or any other service: PurrNet's telemetry is off three ways (batch mode, CI=true,
// PURRNET_NO_TELEMETRY).
// Unity itself resolves the packages PurrNet's package.json names, from its registry or its cache on this machine.
// Nothing is written in the repository but the .meta files Unity makes for package files that have none yet, and
// by --only scene the sample's scene.
//
// Ends with 0 when everything passed, and says what failed otherwise. A licence Unity asks for in batch mode is said
// as that, and nothing is retried.

import { spawn, spawnSync } from "node:child_process";
import { createHash } from "node:crypto";
import { cpSync, existsSync, lstatSync, mkdirSync, readdirSync, readFileSync, rmdirSync, rmSync, statSync, symlinkSync, unlinkSync, writeFileSync } from "node:fs";
import { dirname, join, relative, resolve, sep } from "node:path";
import { noLinux, serveOnLinux } from "../../tools/on_linux.mjs";
import { fileURLToPath } from "node:url";

import { freePort, killTrees } from "../../tools/test_program.mjs";
import { buildSystemFailed, buildSystemFailedMeans, cutShort, freshLog, gone, named, settled, staying, storeHeld, storeHeldMeans } from "./batch.mjs";

named("unity transports"); // How the lines batch.mjs says for this script begin, as its own do

const here = dirname(fileURLToPath(import.meta.url));
const repository = dirname(dirname(here));
const identities = join(repository, "unity", "Identities");
const added = join(here, "transports", "project");
const packageFolder = join(repository, "unity", "dev.purrnet.cheetah");
const sample = join(packageFolder, "Samples~", "HostAndJoin");

const live = new Set(); // The editors running now, which none outlives this
const cut = new Set(); // ...and those ended because the match's other side had failed
const grace = 20; // Seconds a match's other editors get once one of them failed

const ending = new Map(); // The editors ended before they ended themselves (batch.mjs, cutShort), and when each is over
function end(child, what) {
    const over = cutShort(what, child);
    ending.set(child, over);
    return over;
}

function fail(message) {
    killTrees(...live);
    console.error(`unity transports: ${message}`);
    process.exit(1);
}

process.on("SIGINT", () => fail("interrupted"));
process.on("SIGTERM", () => fail("ended"));

const options = { limit: "1200" };
for (let i = 2; i < process.argv.length; i++) {
    const arg = process.argv[i];
    if (arg === "--clean" || arg === "--page") options[arg.slice(2)] = true;
    else if (["--editor", "--purr", "--purrnet", "--work", "--limit", "--only", "--backend", "--relay", "--relay-key"].includes(arg) && i + 1 < process.argv.length) options[arg.slice(2)] = process.argv[++i];
    else fail(`unknown argument ${arg}: see the top of unity/tests/transports.mjs`);
}
for (const needed of ["editor", "purr", "purrnet", "work"]) {
    if (!options[needed]) fail(`--${needed} is missing: node unity/tests/transports.mjs --editor <Unity executable> --purr <purr command> --purrnet <PurrNet's package> --work <folder>`);
}
const editor = resolve(options.editor);
let purr = resolve(options.purr);
if (!existsSync(purr) && existsSync(purr + ".exe")) purr += ".exe";
if (!existsSync(editor)) fail(`there is no Unity editor at ${editor}`);
if (!existsSync(purr)) fail(`there is no purr command at ${purr}: build and install one (compiler/cli/CMakeLists.txt, PURR_TEST_INSTALLATION)`);
const limit = Number(options.limit);
if (!(limit > 0)) fail(`--limit ${options.limit} isn't a number of seconds`);
const steps = ["build", "one", "two", "scenes", "manager", "manager-scenes", "manager-identities", "manager-migrate", "lossy", "paced", "reliable", "shown", "menu", "cost", "live", "live-manager", "live-refused", "virtual", "virtual-live", "cost8", "relay", "scene", "migrate", "auth", "auth-manager", "auth-server", "auth-server-linux", "auth-players", "player", "players", "player-joins", "player-hosts"];
const only = options.only ? options.only.split(",") : null;
for (const step of only ?? []) {
    if (!steps.includes(step)) fail(`--only ${step} isn't one of ${steps.join(", ")}`);
}
// A step with no --only runs unless it is one only --only runs; `asked` is for those
const asked = (step) => only !== null && only.includes(step);
const run = (step) => !only || only.includes(step);
if (asked("scene") && only.length > 1) fail("--only scene runs alone: it writes the sample's scene into the package and ends");
// The match that changes hands is of another game than every other step's (the same, with hostMigration = true)
const migrates = asked("migrate") || asked("manager-migrate");
if (migrates && only.some((step) => step !== "migrate" && step !== "manager-migrate" && step !== "build")) fail("--only migrate / manager-migrate runs alone or with build: its game's settings say hostMigration = true, which no other step's game does, so it is built for this step and the usual one again for the next");
// A game that checks who joins: its settings name the tests' own authenticator, which no other step's do
const authenticates = ["auth", "auth-manager", "auth-server", "auth-server-linux", "auth-players"].some(asked);
if (authenticates && only.some((step) => !step.startsWith("auth") && step !== "build")) fail("--only auth / auth-manager / auth-server / auth-players runs alone or with build: its game's settings name an authenticator, which would turn every other step's players away");
if (options.page && !authenticates) fail("--page goes with the auth steps: no other step's game has a setting it would show");
if (asked("auth-server-linux") && noLinux()) fail(`--only auth-server-linux runs a Linux server, and ${noLinux()}: start Docker Desktop, or run it on Linux`);
// The relay's match reaches a service outside this machine, which every other step keeps from: it runs only by
// --only relay with --relay, and nothing registered in CTest gives either
if (asked("relay") && !options.relay) fail("--only relay needs --relay <the master server's address, or default for PurrNet's own> (and --relay-key <the project's key> where the relay asks for one): it reaches a service outside this machine, so it is run by hand");
if (options.relay && !(only && only.length === 1 && only[0] === "relay")) fail("--relay is for --only relay alone: no other step reaches outside this machine");
const backend = options.backend ?? "mono";
if (!["mono", "il2cpp", "coreclr"].includes(backend)) fail(`--backend ${backend} isn't mono, il2cpp or coreclr`);
// The editor has what builds that player, or the step says which module to add (as players.mjs does)
if (only && only.some((step) => step.startsWith("player") || step === "auth-players")) {
    if (process.platform !== "win32") fail("the player steps build and run a Windows player, and this isn't Windows");
    const variation = join(dirname(editor), "Data", "PlaybackEngines", "windowsstandalonesupport", "Variations", `win64_player_nondevelopment_${backend}`);
    const module = backend === "il2cpp" ? "Windows Build Support (IL2CPP)" : backend === "coreclr" ? "Windows Build Support (CoreCLR), which Unity 7000 has and Unity 6000 has not" : "Windows Build Support (Mono), which Unity 6000 has and Unity 7000 has not";
    if (!existsSync(variation)) fail(`this editor can't build a Windows ${backend} player: add the module "${module}" to it in Unity Hub (${variation} isn't there)`);
}

// PurrNet's package, as the folder has it
const purrnet = resolve(options.purrnet);
const purrnetManifest = join(purrnet, "package.json");
if (!existsSync(purrnetManifest)) fail(`${purrnet} has no package.json: --purrnet names the folder of PurrNet's package (in its repository, Assets/PurrNet)`);
const purrnetPackage = JSON.parse(readFileSync(purrnetManifest, "utf8"));
if (purrnetPackage.name !== "dev.purrnet.purrnet") fail(`${purrnetManifest} is the package ${purrnetPackage.name}, not dev.purrnet.purrnet`);

function editorVersion() {
    const match = editor.replaceAll("\\", "/").match(/\/(\d+\.\d+\.\d+[abfp]\d+)\//);
    if (match) return match[1];
    fail(`can't tell the version of the editor at ${editor}: its path has no folder named for one (6000.0.85f2)`);
}
const version = editorVersion();

// The packages the editor comes with
const builtInFolder = editor.replaceAll("\\", "/").endsWith("/Contents/MacOS/Unity")
    ? join(dirname(dirname(editor)), "Resources", "PackageManager", "BuiltInPackages")
    : join(dirname(editor), "Data", "Resources", "PackageManager", "BuiltInPackages");

function builtIn(name, otherwise) {
    const manifest = join(builtInFolder, name, "package.json");
    return existsSync(manifest) ? JSON.parse(readFileSync(manifest, "utf8")).version : otherwise;
}

const work = join(resolve(options.work), version);
const host = join(work, "host");
const client = join(work, "client");
const third = join(work, "third"); // The third editor's, of the match that changes hands
const virtual = join(host, "Library", "VP", "mppm0000cafe"); // A virtual player's, where Multiplayer Play Mode makes them
mkdirSync(work, { recursive: true });

// Every file under `folder`, with its size and when it was written: what says the folder changed
function fingerprint(folder) {
    const hash = createHash("sha1");
    const walk = (at) => {
        for (const entry of readdirSync(at, { withFileTypes: true }).sort((a, b) => (a.name < b.name ? -1 : 1))) {
            const path = join(at, entry.name);
            if (entry.isDirectory()) walk(path);
            else {
                const stat = statSync(path);
                hash.update(`${relative(folder, path)}\n${stat.size}\n${Math.round(stat.mtimeMs)}\n`);
            }
        }
    };
    walk(folder);
    return hash.digest("hex");
}

// The host's project: the identities project's game and scene (not its tests), with a match for more than one
// player, what this folder adds, and PurrNet's package as a copy in the project's own Packages folder. A copy and
// not the folder by its path, as Unity writes into a package's folder; and not PurrNet's git URL, which would be a
// request to another machine at every first import and would test what is published rather than what is here.
// `changesHands`: the game's settings say hostMigration = true too, for the `migrate` step.
function compose(changesHands) {
    if (options.clean) {
        rmSync(host, { recursive: true, force: true });
        rmSync(client, { recursive: true, force: true });
        rmSync(third, { recursive: true, force: true });
    }
    for (const folder of ["Assets", "ProjectSettings"]) rmSync(join(host, folder), { recursive: true, force: true });
    mkdirSync(join(host, "Packages"), { recursive: true });
    cpSync(join(identities, "Assets"), join(host, "Assets"), {
        recursive: true,
        filter: (from) => !relative(join(identities, "Assets"), from).split(sep)[0].startsWith("Tests"),
    });
    cpSync(join(identities, "ProjectSettings"), join(host, "ProjectSettings"), { recursive: true });
    // A second scene in Build Settings, after the Arena the game starts in: PurrNet loads a scene by its place there
    // (the manager-scenes step loads Stops beside the Arena). Then the Loft, which the scenes step's guest loads by name
    const settings = join(host, "ProjectSettings", "EditorBuildSettings.asset");
    const listed = readFileSync(settings, "utf8");
    const arena = /(  - enabled: 1\r?\n    path: Assets\/Scenes\/Arena\.unity\r?\n    guid: [0-9a-f]+\r?\n)/;
    if (!arena.test(listed)) fail(`${join(identities, "ProjectSettings", "EditorBuildSettings.asset")} no longer lists Assets/Scenes/Arena.unity as it did: the manager-scenes step adds Stops after it`);
    const more = ["Stops", "Loft"].map((name) => {
        const guid = /^guid: ([0-9a-f]+)/m.exec(readFileSync(join(identities, "Assets", "Scenes", `${name}.unity.meta`), "utf8"))[1];
        return `  - enabled: 1\n    path: Assets/Scenes/${name}.unity\n    guid: ${guid}\n`;
    });
    writeFileSync(settings, listed.replace(arena, `$1${more.join("")}`));
    writeFileSync(join(host, "ProjectSettings", "ProjectVersion.txt"), `m_EditorVersion: ${version}\n`);
    // PurrNet's own settings, all at what PurrNet starts them at. Where a project has no such file PurrNet's code
    // post-processor writes one, for every assembly it is run on at once, and on Unity 7000.0.0a22 those runs fail
    // each other ("The process cannot access the file ... PurrNetSettings.asset") and the project doesn't compile:
    // with the file there it is only read
    writeFileSync(join(host, "ProjectSettings", "PurrNetSettings.asset"), "{}\n");
    const game =join(host, "Assets", "Game", "Game.cs");
    const text = readFileSync(game, "utf8");
    if (!/maxPlayers\s*=\s*\d+/.test(text)) fail(`${join(identities, "Assets", "Game", "Game.cs")} no longer says maxPlayers in its Settings: the match of two editors needs it to be more than 1`);
    if (options.page) {
        const without = text.replace(/^\[assembly: Settings\(.*\)\]\r?\n/m, "");
        if (without.includes("assembly: Settings")) fail(`${join(identities, "Assets", "Game", "Game.cs")} no longer has its [assembly: Settings(...)] on a line of its own: --page takes it out`);
        writeFileSync(game, without);
        // As Unity writes the page (PurrMatchSettings), which the navigation project has checked in
        const page = readFileSync(join(repository, "unity", "Navigation", "ProjectSettings", "PurrCheetahMatch.asset"), "utf8");
        const door = page.replace(/^  maxPlayers: .*$/m, "  maxPlayers: 16").replace(/^  maxRewind: .*$/m, "  maxRewind: 0").replace(/^  authenticator:.*$/m, "  authenticator: Identities.DoorAuth");
        if (!door.includes("  maxPlayers: 16") || !door.includes("  authenticator: Identities.DoorAuth")) fail("unity/Navigation's ProjectSettings/PurrCheetahMatch.asset no longer has the settings --page writes");
        writeFileSync(join(host, "ProjectSettings", "PurrCheetahMatch.asset"), door);
    } else {
        writeFileSync(game, text.replace(/maxPlayers\s*=\s*\d+/, (changesHands ? "maxPlayers = 16, hostMigration = true" : "maxPlayers = 16") + (authenticates ? ", authenticator = typeof(Identities.DoorAuth)" : "")));
    }
    cpSync(join(added, "Assets"), join(host, "Assets"), { recursive: true });
    // The walk over every public member of the API, which PlainCallsTests.cs makes here and purr-cs over both engines' C#
    cpSync(join(repository, "compiler", "csharp", "Cli", "PlainMembers.cs"), join(host, "Assets", "Transports", "PlainMembers.cs"));
    // The package's sample, as importing it in the Package Manager's window gives it to a project: a copy under
    // Assets, its files' .meta with it (the scene names its script by the script's)
    cpSync(sample, join(host, "Assets", "Samples", "HostAndJoin"), { recursive: true });

    const copy = join(host, "Packages", "dev.purrnet.purrnet");
    const stamp = join(work, "purrnet.stamp");
    const now = fingerprint(purrnet);
    if (!existsSync(join(copy, "package.json")) || !existsSync(stamp) || readFileSync(stamp, "utf8") !== now) {
        rmSync(copy, { recursive: true, force: true });
        cpSync(purrnet, copy, { recursive: true, preserveTimestamps: true });
        // Two defines the copy is compiled with, its code as it is: no telemetry, and LiteNetLib's own packet loss
        // and latency, which it compiles in for DEBUG or this (PurrNet's Network Simulation sets them)
        writeFileSync(join(copy, "Runtime", "csc.rsp"), "-define:PURRNET_NO_TELEMETRY\n");
        writeFileSync(join(copy, "Essentials", "Externals", "LiteNetLib", "csc.rsp"), "-define:SIMULATE_NETWORK\n");
        writeFileSync(stamp, now);
    }

    const dependencies = {
        "dev.purrnet.cheetah": "file:" + packageFolder.replaceAll("\\", "/"),
        "com.unity.test-framework": builtIn("com.unity.test-framework", "1.4.6"),
        "com.unity.mathematics": builtIn("com.unity.mathematics", "1.3.2"),
    };
    // PurrNet's code uses Unity's modules freely (physics, animation, web requests, UI): all the editor has, but
    // the one that reports what a player does to Unity, which nothing here uses and a player of this project is
    // built without
    for (const entry of readdirSync(builtInFolder, { withFileTypes: true })) {
        if (entry.isDirectory() && entry.name.startsWith("com.unity.modules.") && entry.name !== "com.unity.modules.unityanalytics") dependencies[entry.name] = "1.0.0";
    }
    const ugui = builtIn("com.unity.ugui", null);
    if (ugui) dependencies["com.unity.ugui"] = ugui;
    writeFileSync(join(host, "Packages", "manifest.json"), JSON.stringify({ dependencies }, null, 2) + "\n");
}

// A launch is over when what the ended editor left running for a moment has gone too (Unity's data store, and an
// import worker that was still starting, either of which the next editor on the project would start into and end at
// once): batch.mjs's `settled`, which says why. And an editor
// whose data store never came up, whose tests are over and which stays is ended, its run what it said: batch.mjs's
// `staying`, which says why too.
// One editor on `project`, in batch mode with no graphics, ended when its time is up. Gives its exit code, or "time".
function launch(name, project, args, env = {}) {
    // (or a file beside it, where a process that outlived an earlier launch still has that one open: freshLog)
    const log = freshLog(join(work, `${name}.log`));
    const all = ["-batchmode", "-nographics", "-projectPath", project, "-logFile", log, ...(project === virtual ? virtualArguments : []), ...args];
    console.log(`unity transports: ${name} (Unity ${version}, at most ${limit} s): ${log}`);
    const started = Date.now();
    return new Promise((done) => {
        const child = spawn(editor, all, {
            stdio: "ignore",
            windowsHide: true,
            env: { ...process.env, PURR_COMMAND: purr, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "", CI: "true", ...env },
        });
        live.add(child);
        const stayed = staying(child, log, `${name}'s editor`);
        let timed = false;
        const timer = setTimeout(async () => {
            timed = true;
            stayed();
            await end(child, `${name}'s editor`);
            live.delete(child);
            done({ code: "time", log, seconds: limit });
        }, limit * 1000);
        child.on("exit", (ownCode) => {
            if (timed) return; // Ended at its limit: the timer says so, once what it had started has gone
            clearTimeout(timer);
            live.delete(child);
            const ended = Date.now();
            const code = stayed() ?? ownCode;
            const result = { code: cut.has(child) ? "cut" : code, log, seconds: Math.round((ended - started) / 1000) };
            // One that was cut is over when what it had started has gone too
            Promise.all([settled(`${name}'s editor`, child.pid, ended), ending.get(child)]).then(() => done(result));
        });
        child.on("error", (error) => {
            clearTimeout(timer);
            stayed();
            live.delete(child);
            fail(`can't start ${editor}: ${error.message}`);
        });
    });
}

function tail(log, lines = 40) {
    if (!existsSync(log)) return "(no log was written)";
    return readFileSync(log, "utf8").split(/\r?\n/).slice(-lines).join("\n");
}

// What a launch that didn't go well says: a licence asked for, compile errors, purr's errors, or the log's end
function explain(result) {
    const text = existsSync(result.log) ? readFileSync(result.log, "utf8") : "";
    if (/No valid Unity Editor license found|Unity has not been activated|com\.unity\.editor\.headless.*was not found/i.test(text)) {
        return "Unity asked for a licence in batch mode, which nobody is there to give: activate this editor in Unity Hub, then run the tests again";
    }
    if (text.includes(storeHeld)) return storeHeldMeans;
    const lines = text.split(/\r?\n/);
    const errors = lines.filter((line) => /error CS\d+|error PCS\d+|: error:|^purr: .*error|Scripts have compiler errors/.test(line));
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
function results(file) {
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

// The lines of an editor's log that begin with `start`, each once (Unity writes a line and its stack)
function said_in(log, start) {
    if (!existsSync(log)) return [];
    return [...new Set(readFileSync(log, "utf8").split(/\r?\n/).filter((l) => l.startsWith(start)))];
}

function measured(log) {
    return said_in(log, "[measured] ");
}

// The PlayMode tests of one category in one editor: what they said, or why there is nothing to say
function tests(name, project, category, env) {
    const file = join(work, `${name}-results.xml`);
    rmSync(file, { force: true });
    return launch(name, project, ["-runTests", "-testPlatform", "PlayMode", "-testCategory", category, "-testResults", file], env)
        .then((result) => ({ result, said: results(file), name }));
}

function judge(ran, what) {
    const problems = [];
    for (const { result, said, name } of ran) {
        if (result.code === "cut") problems.push(`${name} was ended ${grace} seconds after the match's other side had failed (${result.log})`);
        else if (result.code === "time") problems.push(`${name} was ended after ${limit} seconds.\n${explain(result)}`);
        else if (!said) problems.push(`${name} wrote no results (Unity ended with ${result.code}).\n${explain(result)}`);
        else {
            console.log(`unity transports: ${name} on Unity ${version}: ${said.passed} of ${said.total} passed, ${said.failed} failed, ${said.skipped} skipped (${result.seconds} s)`);
            for (const skip of said.skips) console.log(`  skipped: ${skip}`);
            for (const line of measured(result.log)) console.log("  " + line);
            if (said.failed > 0 || said.total === 0 || said.passed !== said.total - said.skipped || said.passed === 0) {
                // What a test said of its failing is the news; the editor's log has the rest
                problems.push(`${said.total === 0 ? `no test of ${name} ran` : `${said.failed} test(s) of ${name} failed`} on Unity ${version} (${result.log}):\n${said.failures.join("\n")}`);
            }
        }
    }
    if (problems.length) {
        // An editor that stood still for a second or more said so (FrameWatch.cs): a match one side fell out of the
        // time of is explained by that, and by nothing else here
        for (const { result, name } of ran) {
            const stood = said_in(result.log, "[stall] ");
            if (stood.length) problems.push(`${name}'s editor stood still:\n${stood.join("\n")}`);
        }
        fail(`${what}:\n\n${problems.join("\n\n")}`);
    }
    return ran.reduce((sum, r) => sum + r.said.passed, 0);
}

// The client's project is the host's, copied with what Unity made of it (its imports, the game's build): two
// editors can't have one project open. After a build, all of it; before a run of tests alone, what the tests are
// compiled from, the client's own Library kept.
function copyForClient(everything, to = client) {
    if (!everything && !existsSync(join(to, "Library"))) fail(`the client's project isn't made yet: run without --only once (${to})`);
    const folders = everything ? [""] : ["Assets", "ProjectSettings", "Packages"];
    for (const folder of folders) {
        rmSync(join(to, folder), { recursive: true, force: true });
        cpSync(join(host, folder), join(to, folder), {
            recursive: true,
            preserveTimestamps: true,
            filter: (from) => {
                const [first, second] = relative(host, from).split(sep);
                if (first === "Library" && second === "VP") return false; // The virtual players', which are links into the host
                return first !== "Temp" && first !== "Logs";
            },
        });
    }
}

// A virtual player's project, as Multiplayer Play Mode makes one: the main project's Assets and ProjectSettings by
// links, folders of its own for the rest, and no Library but what its editor writes. Its editor is started with the
// package's own arguments (VirtualProjectProcessRepository.Launch), less the window's and the messages' to the main
// editor: it reads the main project's Library and never compiles a script or imports an asset.
const virtualArguments = ["--virtual-project-clone", "-forgetProjectPath", "-library-redirect", "../..", "-readonly", "-DisableDirectoryMonitor", "-noUpm", "-upmRestorePackages", "-vpId=mppm0000cafe"];
function removeVirtual() {
    // The links themselves go, and never what they lead to
    for (const linked of ["Assets", "ProjectSettings"]) {
        const at = join(virtual, linked);
        if (!lstatSync(at, { throwIfNoEntry: false })) continue;
        if (!lstatSync(at).isSymbolicLink()) fail(`${at} isn't a link to the host's ${linked}: delete ${virtual} by hand`);
        if (process.platform === "win32") rmdirSync(at);
        else unlinkSync(at);
    }
    rmSync(virtual, { recursive: true, force: true });
}

function makeVirtual() {
    removeVirtual();
    for (const own of ["Packages", "Temp"]) mkdirSync(join(virtual, own), { recursive: true });
    for (const linked of ["Assets", "ProjectSettings"]) symlinkSync(join(host, linked), join(virtual, linked), "junction");
}

// What a side of a match is told: its role, the port, the file it writes and the one its other side does
function matchEnv(port, settings, count, role, out, peer) {
    return {
        PURR_MATCH_ROLE: role,
        PURR_MATCH_PORT: String(port),
        PURR_MATCH_OUT: out,
        PURR_MATCH_PEER: peer,
        PURR_MATCH_LOSS: String(settings.loss ?? 0),
        PURR_MATCH_DELAY: settings.delay ?? "",
        PURR_MATCH_FRAMES: String(settings.frames ?? 0),
        PURR_MATCH_CARRIER: settings.carrier ?? "udp",
        PURR_MATCH_RELAY: settings.carrier === "relay" ? options.relay : "",
        PURR_MATCH_KEY: settings.carrier === "relay" ? (options["relay-key"] ?? "") : "",
        PURR_MATCH_CLIENTS: String(count),
    };
}

// The built player (--backend's), and one run of it as a side of a match (Assets/Player/MatchPlayer.cs): started
// as an editor is, with no window and nothing to draw on, and ended with what it started when its time is up.
// While it runs, Windows is asked every second which sockets its process has: a match here is on the loopback
// address, and a player is the one program of these tests that was never read line by line (Unity's own code is in
// it), so what it opens is looked at and not assumed.
const playerFolder = join(work, `player-${backend}`);
const playerProgram = join(playerFolder, "Identities.exe");
const playerLimit = 300;

// The sockets a process has, as "udp <address> <port>" and "tcp <address> <port> to <address> <port>", or null where
// Windows didn't say. (netstat, which answers at once; PowerShell's Get-NetUDPEndpoint, asked first, takes longer to
// start than a player with no graphics may take to play its match.)
function socketsOf(pid) {
    if (process.platform !== "win32") return [];
    const asked = spawnSync("netstat", ["-ano"], { encoding: "utf8", windowsHide: true, timeout: 15000 });
    if (asked.error || asked.status !== 0) return null;
    // "127.0.0.1:7777" and "[::1]:7777" as "127.0.0.1 7777" and "::1 7777"
    const endpoint = (text) => {
        const colon = text.lastIndexOf(":");
        return `${text.slice(0, colon).replace(/^\[|\]$/g, "").replace(/%.*$/, "")} ${text.slice(colon + 1)}`;
    };
    const found = [];
    for (const line of (asked.stdout ?? "").split(/\r?\n/)) {
        // Proto, local address, foreign address, a state for TCP, and the process's number last
        const words = line.trim().split(/\s+/);
        if (words.length < 4 || words[words.length - 1] !== String(pid)) continue;
        if (words[0] === "UDP") found.push(`udp ${endpoint(words[1])}`);
        else if (words[0] === "TCP") found.push(`tcp ${endpoint(words[1])} to ${endpoint(words[2])}`);
    }
    return found;
}

function play(name, role, env) {
    // (or a file beside it, where a process that outlived an earlier launch still has that one open: freshLog)
    const log = freshLog(join(work, `${name}.log`));
    // The player says when its sockets are open (a line "sockets" in its file) and stays as it is until this file
    // is there, which is written once Windows was asked after that line: so the sockets it plays its match with
    // are looked at, however short the match (Assets/Player/MatchPlayer.cs, Looked)
    const seen = join(work, `${name}.seen`);
    rmSync(seen, { force: true });
    console.log(`unity transports: ${name} (the ${backend} player built by Unity ${version}, at most ${playerLimit} s): ${log}`);
    const started = Date.now();
    return new Promise((done) => {
        const child = spawn(playerProgram, ["-batchmode", "-nographics", "-logFile", log, "-purr-match", role], {
            stdio: "ignore",
            windowsHide: true,
            env: { ...process.env, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "", CI: "true", ...env, PURR_MATCH_SEEN: seen },
        });
        live.add(child);
        const sockets = new Set();
        const looked = { open: false, unanswered: 0 };
        const looking = setInterval(() => {
            const open = !looked.open && existsSync(env.PURR_MATCH_OUT) && readFileSync(env.PURR_MATCH_OUT, "utf8").split(/\r?\n/).includes("sockets");
            const now = socketsOf(child.pid);
            if (now === null) {
                looked.unanswered++;
                return;
            }
            for (const socket of now) sockets.add(socket);
            if (open) {
                looked.open = true;
                writeFileSync(seen, "seen\n");
            }
        }, 1000);
        const over = (code) => {
            clearTimeout(timer);
            clearInterval(looking);
            live.delete(child);
            done({ result: { code: cut.has(child) ? "cut" : code, log, seconds: Math.round((Date.now() - started) / 1000) }, name, out: env.PURR_MATCH_OUT, sockets: [...sockets], looked, player: true });
        };
        const timer = setTimeout(() => {
            killTrees(child);
            over("time");
        }, playerLimit * 1000);
        child.on("exit", (code) => over(code));
        child.on("error", (error) => {
            clearTimeout(timer);
            clearInterval(looking);
            live.delete(child);
            fail(`can't start ${playerProgram}: ${error.message}`);
        });
    });
}

// What a player's run came to: why it didn't play the match through, or null. A socket anywhere but on the loopback
// address is one, whatever the match did.
function playerProblem(ran) {
    const { result, name, out, sockets, looked } = ran;
    const lines = existsSync(out) ? readFileSync(out, "utf8").split(/\r?\n/) : [];
    const failed = lines.find((line) => line.startsWith("failed: "));
    const elsewhere = sockets.filter((socket) => !/^(udp|tcp) (127\.0\.0\.1|::1) /.test(socket));
    if (elsewhere.length) return `${name} had sockets that aren't on the loopback address, which no test here may: ${elsewhere.join("; ")}`;
    if (result.code === "cut") return `${name} was ended ${grace} seconds after the match's other side had failed (${result.log})`;
    if (result.code === "time") return `${name} was ended after ${playerLimit} seconds${failed ? `: ${failed.slice(8)}` : ""}.\n${tail(result.log, 60)}`;
    if (failed) return `${name} didn't play the match through: ${failed.slice(8)} (${result.log})`;
    if (result.code !== 0) return `${name} ended with ${result.code}${lines.length ? "" : " and wrote nothing of its match"}.\n${explain(result)}`;
    if (!lines.includes("done")) return `${name} ended with 0 and didn't write its match whole (${out})`;
    if (process.platform === "win32" && (!looked.open || sockets.length === 0)) {
        return `${name} played its match and ${looked.open ? "Windows named no socket of its process while it said they were open" : "its sockets were never looked at while it said they were open"}`
            + `${looked.unanswered ? ` (netstat -ano gave no answer ${looked.unanswered} times)` : ""}: the step holds that every socket of a player is on 127.0.0.1 and can't say so`;
    }
    return null;
}

// One side's failing leaves the other waiting for what it will never write: the others are ended soon after
function watchedSide(running, failedIn) {
    return running.then((one) => {
        if (one.result.code !== "cut" && failedIn(one)) {
            setTimeout(() => {
                for (const child of live) {
                    cut.add(child);
                    end(child, "an editor whose match's other side had failed");
                }
            }, grace * 1000).unref();
        }
        return one;
    });
}

const editorFailed = (one) => !one.said || one.said.failed > 0 || one.said.passed === 0;
const playerFailed = (one) => playerProblem(one) !== null;

// A match with a built player in it: two players, or a player and an editor (on the host's project, whichever side
// the editor is: no other editor has it open). The host says how many of the client's verified ticks hashed as its
// own (`same <count> from <tick> to <tick>`): a player that hosts writes it in its file, an editor that hosts holds
// it in its test.
async function playerMatch(name, hostIs, clientIs) {
    if (!existsSync(playerProgram)) fail(`there is no ${backend} player at ${playerProgram}: build it first (--only player --backend ${backend})`);
    const port = await freePort();
    const hostFile = join(work, `${name}-host.txt`);
    const clientFile = join(work, `${name}-client.txt`);
    for (const file of [hostFile, clientFile]) rmSync(file, { force: true });
    const side = (role, is, out, peer) => {
        const env = matchEnv(port, {}, 1, role, out, peer);
        return is === "player" ? watchedSide(play(`${name}-${role}`, role, env), playerFailed)
            : watchedSide(tests(`${name}-${role}`, host, role === "host" ? "MatchHost" : "MatchClient", env), editorFailed);
    };
    const ran = await Promise.all([side("host", hostIs, hostFile, clientFile), side("client", clientIs, clientFile, hostFile)]);
    const what = `the match of ${hostIs === "player" ? `a ${backend} player` : "an editor"} hosting and ${clientIs === "player" ? `a ${backend} player` : "an editor"} joining (${name}, port ${port} on 127.0.0.1)`;
    const problems = ran.filter((one) => one.player).map(playerProblem).filter((problem) => problem !== null);
    if (problems.length) {
        for (const one of ran.filter((other) => !other.player)) {
            if (one.said) problems.push(...one.said.failures);
            else problems.push(`${one.name} wrote no results (Unity ended with ${one.result.code}).\n${explain(one.result)}`);
        }
        fail(`${what}:\n\n${problems.join("\n\n")}`);
    }
    let passed = judge(ran.filter((one) => !one.player), what);
    for (const one of ran.filter((other) => other.player)) {
        const lines = readFileSync(one.out, "utf8").split(/\r?\n/);
        const same = lines.map((line) => line.match(/^same (\d+) from (\d+) to (\d+)$/)).find((found) => found);
        if (one.name.endsWith("-host")) {
            const checked = lines.find((line) => line === "asked" || line.startsWith("asked "));
            if (checked !== (authenticates ? "asked open open" : "asked")) fail(`${what}: the player that hosted ${authenticates ? "should check the host and guest once each" : "should ask no one who joined"}, and said "${checked}" (${one.out})`);
            if (!same || Number(same[1]) < 20) fail(`${what}: the player that hosted didn't say that 20 or more of the client's verified ticks hashed as its own (${same ? same[0] : "no such line"}, ${one.out})`);
            console.log(`unity transports: ${one.name}: the ${backend} player hosted the match, and ${same[1]} of the client's verified ticks (${same[2]} to ${same[3]}) hashed as its own (${one.result.seconds} s; its sockets: ${one.sockets.join("; ") || "none seen"})`);
        } else {
            console.log(`unity transports: ${one.name}: the ${backend} player joined the match and played it through (${one.result.seconds} s; its sockets: ${one.sockets.join("; ") || "none seen"})`);
        }
        for (const line of lines.filter((said) => said.startsWith("counted "))) console.log(`  ${one.name} ${line}`);
        passed++;
    }
    return passed;
}

// One match between editors: the host's test and each client's, each in its editor on its project, started together
async function match(name, settings) {
    const port = await freePort();
    const count = settings.clients ?? 1;
    // More clients than one: a project each, copied from the host's as it is first needed
    const projects = [settings.project ?? client];
    for (let i = 1; i < count; i++) {
        const project = join(work, `client${i + 1}`);
        copyForClient(!existsSync(join(project, "Library")), project);
        projects.push(project);
    }
    const hostFile = join(work, `${name}-host.txt`);
    const clientFiles = projects.map((_, i) => join(work, `${name}-client${i === 0 ? "" : i + 1}.txt`));
    for (const file of [hostFile, ...clientFiles]) rmSync(file, { force: true });
    const env = (role, out, peer) => matchEnv(port, settings, count, role, out, peer);
    // An editor whose test failed leaves the others waiting for what it will never write: they're ended soon after
    const watched = (running) => watchedSide(running, editorFailed);
    // The host starts with no virtual player's folder: with one there, Unity 7000.0.0a23 compiles no script in the main
    // editor, of a project with nothing but uGUI too
    if (settings.project === virtual) removeVirtual();
    const hosting = watched(tests(`${name}-host`, host, settings.category?.host ?? "MatchHost", env("host", hostFile, clientFiles[0])));
    // ...and, as Unity does it, the main editor runs already as it makes the player's and opens it
    if (settings.project === virtual) {
        let over = false;
        hosting.finally(() => { over = true; }).catch(() => {});
        while (!over && !(existsSync(hostFile) && /^room /m.test(readFileSync(hostFile, "utf8")))) await new Promise((next) => setTimeout(next, 200));
        makeVirtual();
    }
    const ran = await Promise.all([
        hosting,
        ...projects.map((project, i) => watched(tests(`${name}-client${i === 0 ? "" : i + 1}`, project, settings.category?.client ?? "MatchClient", env("client", clientFiles[i], hostFile)))),
    ]);
    return judge(ran, `the match of ${count + 1} editors (${name}, ${settings.carrier === "relay" ? `through the relay at ${options.relay}` : `port ${port} on 127.0.0.1`})`);
}

// The match of three editors that changes hands (MigrateTests.cs): the host, the first player to join, whom the
// host's Match Transport names (the heir), and one more, each in its editor on its project, started together. Each
// is told the two others' files; `goes` is how the host goes (leaves, or stops: its transport stopped under the
// match, with no goodbye).
async function migration(name, goes, categories = { host: "MigrateHost", heir: "MigrateHeir", other: "MigrateOther" }) {
    const port = await freePort();
    const files = { host: join(work, `${name}-host.txt`), heir: join(work, `${name}-heir.txt`), other: join(work, `${name}-other.txt`) };
    for (const file of Object.values(files)) rmSync(file, { force: true });
    const env = (role, peer, other) => ({ ...matchEnv(port, {}, 2, role, files[role], files[peer]), PURR_MATCH_THIRD: files[other], PURR_MATCH_GOES: goes });
    const watched = (running) => watchedSide(running, editorFailed);
    const ran = await Promise.all([
        watched(tests(`${name}-host`, host, categories.host, env("host", "heir", "other"))),
        watched(tests(`${name}-heir`, client, categories.heir, env("heir", "host", "other"))),
        watched(tests(`${name}-other`, third, categories.other, env("other", "host", "heir"))),
    ]);
    return judge(ran, `the match of three editors whose host ${goes === "stops" ? "stops with no goodbye" : "leaves"} (${name}, port ${port} on 127.0.0.1)`);
}

// A dedicated server built from the project, which asks the program its build put beside it, and an editor that joins
// (`onLinux`: built for Linux and run there, in a container elsewhere, with Linux' own .NET beside it)
async function serverMatch(onLinux) {
    const folder = join(work, onLinux ? "server-linux" : "server");
    const program = join(folder, "my server" + (process.platform === "win32" && !onLinux ? ".exe" : ""));
    gone(folder);
    const build = (name, env) => launch(name, host, ["-quit", "-executeMethod", "PurrNet.Cheetah.Editor.PurrServerBuild.Batch", "-purr-server-out", program, "-purr-server-debug", ...(onLinux ? ["-purr-server-linux"] : [])], env);
    if (!onLinux) {
        // One that needs a key the machine hasn't, and the server's may have: the build warns
        const key = "the door's key isn't here", shut = await build("server-shut", { DOOR_SHUT: key });
        const log = readFileSync(shut.log, "utf8");
        if (shut.code !== 0 || !log.includes("DoorAuth doesn't start here, beside the server") || !log.includes(key) || !existsSync(join(folder, "my server.authenticator"))) {
            fail(`building the dedicated server with an authenticator that can't start here should end with 0 and warn of it, and ended with ${shut.code}.\n${explain(shut)}`);
        }
    }
    const built = await build(onLinux ? "server-linux-build" : "server-build");
    if (built.code !== 0 || !existsSync(program) || !existsSync(join(folder, "my server.authenticator"))) {
        fail(`building the dedicated server with the game's authenticator ended with ${built.code} (${existsSync(program) ? "no authenticator beside it" : "no server"}).\n${explain(built)}`);
    }
    const port = await freePort();
    let said = "";
    const args = ["--udp-only", "--frames", String(limit * 1000)]; // A server's frame is a millisecond
    const server = onLinux ? serveOnLinux(program, port, args) : spawn(program, ["--port", String(port), ...args], { stdio: ["ignore", "pipe", "pipe"], windowsHide: true, env: { ...process.env, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "" } });
    for (const stream of [server.stdout, server.stderr]) stream.on("data", (chunk) => { said += chunk; });
    live.add(server);
    try {
        const joined = await tests(onLinux ? "auth-server-linux" : "auth-server", client, "AuthServerClient", { PURR_MATCH_SERVER: "127.0.0.1/0", PURR_MATCH_PORT: String(port) });
        if (joined.said?.failed !== 0) console.error(`the server said:\n${said}`);
        return judge([joined], `the dedicated server${onLinux ? " on Linux" : ""} that asks the game's authenticator (port ${port} on 127.0.0.1)`);
    } finally {
        live.delete(server);
        server.stop?.();
        server.kill();
    }
}

let passed = 0;

// Which game the work folder's projects were last built with: the one whose matches change hands where this file is
// there, and it says "built" once that build ended well. A `migrate` step builds that game unless the last build
// was of it; every other step plays the usual game, and the first run of one after a `migrate` builds it anew.
const changedHands = join(work, "migrating.stamp");
const building = run("build") || (migrates ? !(existsSync(changedHands) && readFileSync(changedHands, "utf8") === "built") : existsSync(changedHands));

compose(migrates);
if (asked("scene")) {
    // The sample's scene, made by an editor from what PlainCallsTests.cs says it has, and written beside the
    // sample's script in the package with the .meta Unity gave it: what is checked in, and what every other step loads
    const scene = join(host, "Assets", "Samples", "HostAndJoin", "HostAndJoin.unity");
    for (const file of [scene, scene + ".meta"]) rmSync(file, { force: true });
    const made = await launch("scene", host, ["-quit", "-executeMethod", "MatchTransportTests.HostAndJoinScene.Make"]);
    if (made.code !== 0 || !existsSync(scene) || !existsSync(scene + ".meta")) {
        fail(`making the sample's scene ${made.code === "time" ? `was ended after ${limit} seconds` : `ended with ${made.code}${made.code === 0 ? " and wrote no scene" : ""}`}.\n${explain(made)}`);
    }
    for (const file of ["HostAndJoin.unity", "HostAndJoin.unity.meta"]) cpSync(join(dirname(scene), file), join(sample, file));
    console.log(`unity transports: Unity ${version} made ${join(sample, "HostAndJoin.unity")} (${made.seconds} s)`);
    process.exit(0);
}
if (building) {
    // The game is built first, by an editor of its own: it imports the project (PurrNet's package with it), compiles
    // its C#, has purr build the game from that, and ends
    if (migrates) writeFileSync(changedHands, "building");
    const built = await launch("build", host, ["-quit", "-executeMethod", "PurrNet.Cheetah.Editor.PurrBuild.Batch"]);
    if (built.code !== 0) fail(`building the game ${built.code === "time" ? `was ended after ${limit} seconds` : `ended with ${built.code}`}.\n${explain(built)}`);
    if (migrates) writeFileSync(changedHands, "built");
    else rmSync(changedHands, { force: true });
    console.log(`unity transports: the game${migrates ? ", with hostMigration = true," : ""} is built on Unity ${version} with PurrNet ${purrnetPackage.version} (${built.seconds} s)`);
}
if (run("one")) passed += judge([await tests("one", host, "OneEditor", {})], "the one-editor checks");
// The client's project, for the steps that have a second editor
const twoEditors = ["two", "scenes", "manager", "manager-scenes", "manager-identities", "manager-migrate", "lossy", "paced", "reliable", "shown", "menu", "cost", "live", "live-manager", "live-refused", "cost8", "relay", "migrate", "auth", "auth-manager", "auth-server", "auth-server-linux"];
if (building) copyForClient(true);
else if (only.some((step) => twoEditors.includes(step))) copyForClient(false);
if (run("two")) passed += await match("two", {});
// Which scenes a machine that joins has: the ones already open, where the match has them (JoinScenesTests.cs)
if (run("scenes")) passed += await match("scenes", { category: { host: "JoinScenesHost", client: "JoinScenesClient" } });
// The match on PurrNet's own connection: a NetworkManager in each editor, a host and a client (ManagerTests.cs)
if (run("manager")) passed += await match("manager", { category: { host: "ManagerHost", client: "ManagerClient" } });
// ...and its scenes: a project that starts in a menu, whose server loads the game's scene with PurrNet's scene module,
// then a second beside it, and unloads that
if (run("manager-scenes")) passed += await match("manager-scenes", { category: { host: "ManagerScenesHost", client: "ManagerScenesClient" } });
// ...and PurrNet's own components on its simulated objects: spawned by hand on both, under one id, RPCs both ways
if (run("manager-identities")) passed += await match("manager-identities", { category: { host: "ManagerIdentitiesHost", client: "ManagerIdentitiesClient" } });
if (run("lossy")) passed += await match("lossy", { loss: 10, delay: "30-60" });
if (run("paced")) passed += await match("paced", { frames: 30 });
// The same match on a carrier that has one reliable channel and nothing else, the tests' own (TcpCarrier.cs)
if (run("reliable")) passed += await match("reliable", { carrier: "tcp" });
// Shown lines on two machines (ShownLinesTests.cs): each end holds what it sends and what arrives 120 ms, so the
// client runs ticks the host has said nothing of yet, and plays their lines shown once as it predicts them
if (run("shown")) passed += await match("shown", { delay: "120-120", category: { host: "ShownHost", client: "ShownClient" } });
// A match made with the buttons of the package's sample, whose handlers are plain C# (PlainCallsTests.cs)
if (run("menu")) passed += await match("menu", { category: { host: "MenuHost", client: "MenuClient" } });
if (run("cost")) passed += await match("cost", { category: { host: "CostHost", client: "CostClient" } });
// LiveMatchTests.cs: the host alone edits, and the client's editor takes it
if (run("live")) passed += await match("live", { category: { host: "LiveHost", client: "LiveClient" } });
if (run("live-manager")) passed += await match("live-manager", { category: { host: "SharedHost", client: "SharedClient" } });
if (run("live-refused")) passed += await match("live-refused", { category: { host: "RefusedHost", client: "RefusedClient" } });
// The client a virtual player, which plays the build the host's editor made: the match, then the host's edits, which
// it takes without asking and without a build of its own
for (const [step, category] of [["virtual", undefined], ["virtual-live", { host: "LiveHost", client: "LiveClient" }]]) {
    if (!run(step)) continue;
    passed += await match(step, { project: virtual, category });
    // Its Library is the host's by -library-redirect: a compile there is a compile over the host's
    if (/Requested script compilation/.test(readFileSync(join(work, `${step}-client.log`), "utf8"))) fail(`the virtual player compiled scripts, over the host's Library (${join(work, `${step}-client.log`)})`);
    const made = join(virtual, "Library", "Purr");
    const built = existsSync(made) ? readdirSync(made).filter((name) => name !== "loaded" && !name.startsWith("play-")) : [];
    if (built.length) fail(`the virtual player built a game of its own in ${made}: ${built.join(", ")}`);
    // ...and what it left in the host's Library is no harm to the host's next compile. On Unity 7000 the player's
    // folder goes first, with which Unity itself compiles nothing
    if (/^7000\./.test(version)) removeVirtual();
    const script = join(host, "Assets", "Transports", "FrameWatch.cs");
    const text = readFileSync(script, "utf8");
    writeFileSync(script, `${text}\n// Compiled again after ${step}\n`);
    const again = await launch(`${step}-compile`, host, ["-quit"]);
    writeFileSync(script, text);
    if (again.code !== 0) fail(`the host's editor can't compile its scripts after the virtual player (it ended with ${again.code}).\n${explain(again)}`);
}
// The same match through PurrNet's relay (Purr Transport): only when asked for, with --relay
if (asked("relay")) passed += await match("relay", { carrier: "relay" });
// Eight clients are eight more editors and a project each: only when asked for
if (asked("cost8")) passed += await match("cost8", { category: { host: "CostHost", client: "CostClient" }, clients: 8 });
// The match that changes hands, of three editors: only when asked for, as its game is another. A host that leaves,
// then one that stops with no goodbye
if (migrates) {
    copyForClient(building || !existsSync(join(third, "Library")), third);
    if (asked("migrate")) {
        passed += await migration("migrate-leaves", "leaves");
        passed += await migration("migrate-stops", "stops");
    }
    if (asked("manager-migrate")) {
        passed += await migration("manager-migrate-stops", "stops", { host: "ManagerMigrationHost", heir: "ManagerMigrationHeir", other: "ManagerMigrationOther" });
    }
}
if (asked("auth")) passed += await match("auth", { category: { host: "AuthHost", client: "AuthClient" } });
if (asked("auth-manager")) passed += await match("auth-manager", { category: { host: "AuthPurrNetHost", client: "AuthPurrNetClient" } });
if (asked("auth-server")) passed += await serverMatch(false);
if (asked("auth-server-linux")) passed += await serverMatch(true);
// The match in a built player: only when asked for, as the build is minutes and its backend's module an editor may lack
if (asked("player") || asked("auth-players")) {
    gone(playerFolder);
    mkdirSync(playerFolder, { recursive: true });
    const built = await launch(`player-${backend}`, host, ["-quit", "-executeMethod", "MatchTransportTests.Editor.MatchPlayerBuild.Build", "-purr-player", playerProgram, "-purr-backend", backend]);
    const said = said_in(built.log, "[MatchPlayerBuild] ");
    if (built.code !== 0 || !existsSync(playerProgram)) {
        fail(`building the ${backend} player ${built.code === "time" ? `was ended after ${limit} seconds` : `ended with ${built.code}${built.code === 0 ? " and wrote no player" : ""}`}.\n${said.join("\n")}\n${explain(built)}`);
    }
    // Built to send Unity nothing, or not a player these tests run
    if (!said.some((line) => line.includes("Succeeded") && line.endsWith("hardware statistics off"))) {
        fail(`the ${backend} player's build didn't say that it succeeded with hardware statistics off (${said.join("; ") || "it said nothing"}): the player isn't run (${built.log})`);
    }
    const placed = join(playerFolder, "Identities_Data", "StreamingAssets", "Purr");
    for (const file of ["game.dll", "purr_embed.dll"]) {
        if (!existsSync(join(placed, file))) fail(`the ${backend} player has no ${file} in ${placed}: the package didn't put the game in the player`);
    }
    if (backend === "mono") {
        const managed = join(playerFolder, "Identities_Data", "Managed");
        for (const name of readdirSync(managed).filter(n => n.startsWith("PurrNet.Cheetah.") && n.endsWith(".dll"))) {
            const assembly = readFileSync(join(managed, name));
            for (const symbol of ["PurrMatchEdits", "EditsNext"])
                if (assembly.includes(symbol)) fail(`editor-only shared Play code ${symbol} reached ${name}`);
        }
    }
    console.log(`unity transports: the ${backend} player is built on Unity ${version} with PurrNet ${purrnetPackage.version} (${built.seconds} s): ${playerProgram}`);
}
if (asked("auth-players")) passed += await playerMatch("auth-players", "player", "player");
if (asked("players")) passed += await playerMatch("players", "player", "player");
if (asked("player-joins")) passed += await playerMatch("player-joins", "editor", "player");
if (asked("player-hosts")) passed += await playerMatch("player-hosts", "player", "editor");
console.log(`unity transports: ${passed} test${passed === 1 ? "" : "s"} passed on Unity ${version} with PurrNet ${purrnetPackage.version}`);

// No editor is left behind: each launch ended by itself or was ended with its children. One that outlived its launch
// would hold its project's Library.
for (const project of [host, client, third, virtual]) {
    const lock = join(project, "Temp", "UnityLockfile");
    if (!existsSync(lock)) continue;
    try {
        rmSync(lock);
    } catch {
        fail(`an editor still holds ${project} after the tests ended: end it (its Temp/UnityLockfile is in use)`);
    }
}
