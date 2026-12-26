// Installing the released package, end to end: new Unity projects add
// PurrNet and then dev.purrnet.cheetah from git, at a release's tag, as someone pastes the two URLs of the package's
// README into the Package Manager, and nothing else is set up. The package fetches its purr through purrnet.dev, the
// game is built and Play plays, on a machine that has no purr: the folder fetched purrs are kept in is the run's own,
// and empty as it starts.
//
//   node unity/tests/install.mjs --editor <Unity executable> --work <folder>
//       [--from <tag, the release before the newest>] [--to <tag, the newest release>]
//       [--repository <git URL, the package's own repository>] [--archives <folder>]
//       [--purrnet <git URL, PurrNet's release, as the README has it>]
//       [--limit <seconds a launch may take, 900>] [--only fresh,second,update,together,downgrade,race,compiler]
//
//   --archives  a folder holding v<version>/purr-<system>.zip, served from this machine in place of purrnet.dev
//               (where the website can't be reached); what is asked of it is counted
//   --repository  what a project adds the package from: the git URL as it is pasted, with a ?path= where the
//               package is in a folder of the repository
//   --only      the steps to run, by commas; each needs the ones before it in the list but race, which stands alone,
//               and compiler, which needs race
//
// The steps, each on projects made new from unity/Install (one script, a scene made by editor code, a PlayMode test):
//   fresh      project A adds the package at --from: its purr is fetched, the game built, Play plays
//   second     project B adds the same version: nothing is fetched (no source can be reached), and it plays
//   update     A's manifest names --to: the newer purr is fetched beside the older, the game is built again, plays
//   together   A (newer) and B (older) are open at once, with no source: each builds with its own purr, B plays
//   downgrade  A goes back to --from, with no source: the purr it had is used, and it plays
//   race       on a second empty machine, projects C and D add --to and are opened at once: one purr, both build
//   compiler   C's game is compiled 40 times by the editor's own C# compiler, with the package's analyzer as the
//              editor compiled it: the compiler never ends by itself (an analyzer that asks the compiler's own
//              compilation ends it now and then, and Unity then says the scripts have errors)
// Every launch is an editor with -batchmode -nographics, ended when its time is up (batch.mjs). Ends with 0 when
// every step asked passed.

import { spawnSync } from "node:child_process";
import { cpSync, existsSync, mkdirSync, readdirSync, readFileSync, rmSync, statSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { arguments_, builtIn, editorVersion, explain, fail, launch, named, nothingLeft, repository as checkout, results, say } from "./batch.mjs";
import { csharpCompiler, msbuildCommand, msbuildRecords } from "./compiler.mjs";
import { folder as served, serve } from "../../tools/test_program.mjs";

named("unity install");
const usage = "node unity/tests/install.mjs --editor <Unity executable> --work <folder>";
const all = ["fresh", "second", "update", "together", "downgrade", "race", "compiler"];
const options = arguments_(["--editor", "--work", "--from", "--to", "--repository", "--purrnet", "--archives", "--limit", "--only"], [], { limit: "900" }, "see the top of unity/tests/install.mjs");
for (const needed of ["editor", "work"]) if (!options[needed]) fail(`--${needed} is missing: ${usage}`);
const editor = resolve(options.editor);
if (!existsSync(editor)) fail(`there is no Unity editor at ${editor}`);
const limit = Number(options.limit);
if (!(limit > 0)) fail(`--limit ${options.limit} isn't a number of seconds`);
const steps = options.only ? options.only.split(",") : all;
for (const step of steps) if (!all.includes(step)) fail(`--only ${step} isn't one of ${all.join(", ")}`);
const unity = editorVersion(editor);
const work = join(resolve(options.work), unity, "install");
const fixture = join(checkout, "unity", "Install");
const packageName = "dev.purrnet.cheetah";

function git(...args) {
    const ran = spawnSync("git", args, { cwd: checkout, encoding: "utf8" });
    if (ran.status !== 0) fail(`git ${args.join(" ")} failed: ${(ran.stderr || ran.error?.message || "").trim()}`);
    return ran.stdout.trim();
}

// The repository a project adds the package from (a release pushes the package there), and its
// releases: the tags v<version> it has now
const repository = options.repository ?? "https://github.com/PurrNet/Cheetah-Unity.git";
// Use the same PurrNet dependency for both releases, including older ones that require it.
const purrnet = options.purrnet ?? "https://github.com/PurrNet/PurrNet.git?path=/Assets/PurrNet#release";
function numbers(tag) {
    return tag.slice(1).split("-")[0].split(".").map(Number);
}
function released() {
    const tags = git("ls-remote", "--tags", "--refs", repository.split("?")[0], "v*").split(/\r?\n/)
        .map((line) => line.split("refs/tags/")[1]).filter((tag) => tag && /^v\d+\.\d+\.\d+(-[0-9A-Za-z.-]+)?$/.test(tag));
    return tags.sort((a, b) => {
        const [x, y] = [numbers(a), numbers(b)];
        return x[0] - y[0] || x[1] - y[1] || x[2] - y[2] || (a < b ? -1 : 1);
    });
}
let { from, to } = options;
if (!from || !to) {
    const tags = released();
    to ??= tags[tags.length - 1];
    from ??= tags.filter((tag) => tag !== to).pop();
    if (!from || !to) fail(`${repository} has ${tags.length ? `one release (${tags[0]})` : "no release"}, and an update needs two: release another, or name --from and --to`);
}
if (from === to) fail(`--from and --to are both ${from}: an update is from one release to another`);

// The archive a release has for this system, as the package's editor code names it (PurrToolchain.Host)
const system = process.platform === "win32" ? "windows-x64" : process.platform === "darwin" ? "macos-arm64" : "linux-x64";

// --archives: this machine in purrnet.dev's place, counting what is asked of it
let mirror = null;
const asked = [];
if (options.archives) {
    const folder = resolve(options.archives);
    if (!existsSync(folder)) fail(`there is no folder ${folder} (--archives)`);
    const files = served(folder), site = await serve((request, response, url) => {
        asked.push(request.url);
        files(request, response, url);
    });
    site.server.unref();
    mirror = site.url;
}
// An address nothing answers at: a launch given it shows that it needed no fetch
const nowhere = "http://127.0.0.1:1";

// A machine: where its fetched purrs are kept. Unity's own package cache is the run's too, and kept between runs.
function machine(name) {
    const toolchains = join(work, name, "toolchains");
    rmSync(toolchains, { recursive: true, force: true });
    mkdirSync(toolchains, { recursive: true });
    return { name, toolchains };
}
const packageCache = join(work, "unity-package-cache");
mkdirSync(packageCache, { recursive: true });

// A project made new from unity/Install, with Unity's own modules as a new project has them, the test framework, and
// the package from git at `tag`
const modules = ["ai", "animation", "assetbundle", "audio", "director", "imageconversion", "imgui", "jsonserialize", "particlesystem",
    "physics", "physics2d", "screencapture", "terrain", "terrainphysics", "tilemap", "ui", "uielements", "unitywebrequest", "video"];
// ...and UI Toolkit's Label, Button and TextField, a module of their own from Unity 7000.0.0b2 on, which PurrNet needs
if (builtIn(editor, "com.unity.modules.uielementscontrols", null)) modules.push("uielementscontrols");
function manifest(project, tag) {
    writeFileSync(join(project.folder, "Packages", "manifest.json"), JSON.stringify({
        dependencies: {
            "dev.purrnet.purrnet": purrnet,
            [packageName]: `${repository}#${tag}`,
            "com.unity.test-framework": builtIn(editor, "com.unity.test-framework", "1.4.6"),
            ...Object.fromEntries(modules.map((module) => [`com.unity.modules.${module}`, "1.0.0"])),
        },
    }, null, 2) + "\n");
    project.tag = tag;
}
function project(name, tag, on) {
    const folder = join(work, name);
    rmSync(folder, { recursive: true, force: true });
    mkdirSync(join(folder, "Packages"), { recursive: true });
    mkdirSync(join(folder, "ProjectSettings"), { recursive: true });
    cpSync(join(fixture, "Assets"), join(folder, "Assets"), { recursive: true });
    writeFileSync(join(folder, "ProjectSettings", "ProjectVersion.txt"), `m_EditorVersion: ${unity}\n`);
    const made = { name, folder, machine: on, launches: 0 };
    manifest(made, tag);
    return made;
}

// One editor on a project. `source`: where its package may fetch from (the website as the package names it, or
// --archives' server), or `nowhere`.
const logs = new Map(); // A project's name: the logs of its launches since the step began
async function editorOn(project, what, args, source = mirror) {
    const log = join(work, `${project.name}-${++project.launches}-${what}.log`);
    const env = { PURR_COMMAND: "", PURR_TOOLCHAINS: project.machine.toolchains, UPM_CACHE_ROOT: packageCache, PURR_RELEASES: source ?? "" };
    const result = await launch(editor, ["-projectPath", project.folder, ...args], { log, limit, env, what: `${project.name}: ${what} (Unity ${unity})` });
    logs.set(project.name, [...(logs.get(project.name) ?? []), result.log]);
    return result;
}
function ended(result, project, what) {
    if (result.code !== 0) fail(`${project.name} (${project.tag}): ${what} ${result.code === "time" ? `was ended after ${limit} seconds` : `ended with ${result.code}`}.\n${explain(result)}`);
}
// The editor opened and the scene made, as someone does once the package is added
async function open(project, source) {
    ended(await editorOn(project, "open", ["-quit", "-executeMethod", "FirstScene.Make"], source), project, "opening it and making its scene");
}
async function build(project, source) {
    ended(await editorOn(project, "build", ["-quit", "-executeMethod", "PurrNet.Cheetah.Editor.PurrBuild.Batch"], source), project, "building the game");
}
async function play(project, source) {
    const file = join(work, `${project.name}-play-results.xml`);
    rmSync(file, { force: true });
    const result = await editorOn(project, "play", ["-runTests", "-testPlatform", "PlayMode", "-testResults", file], source);
    const said = results(file);
    if (result.code === "time") fail(`${project.name} (${project.tag}): Play was ended after ${limit} seconds.\n${explain(result)}`);
    if (!said) fail(`${project.name} (${project.tag}): Play wrote no results (Unity ended with ${result.code}).\n${explain(result)}`);
    if (said.total === 0 || said.passed !== said.total) fail(`${project.name} (${project.tag}): Play ${said.total === 0 ? "ran no test" : "failed"}:\n${said.failures.join("\n")}\n\n${explain(result)}`);
}

// What a step's launches must have left
function version(tag) {
    return tag.slice(1);
}
// The package as Unity installed it in a project: its version, and the purr folder it names for this system
function installed(project) {
    const cache = join(project.folder, "Library", "PackageCache");
    const folder = existsSync(cache) ? readdirSync(cache).find((entry) => entry === packageName || entry.startsWith(packageName + "@")) : null;
    if (!folder) fail(`${project.name}: Unity installed no ${packageName} (Library/PackageCache has ${existsSync(cache) ? readdirSync(cache).join(", ") : "nothing"})`);
    const at = join(cache, folder);
    const has = JSON.parse(readFileSync(join(at, "package.json"), "utf8")).version;
    if (has !== version(project.tag)) fail(`${project.name}: the package Unity installed from ${project.tag} says it is ${has}`);
    const releaseFile = join(at, "Release~", "purr.json");
    if (!existsSync(releaseFile)) fail(`${project.name}: the package Unity installed has no Release~/purr.json, which names the purr it fetches`);
    const archive = JSON.parse(readFileSync(releaseFile, "utf8")).archives.find((one) => one.host === system);
    if (!archive) fail(`${project.name}: ${project.tag} names no purr for ${system}`);
    return { purr: `${has}-${archive.sha256.slice(0, 12)}` };
}
function expect(what, held) {
    if (!held) fail(what);
}
// The machine's purrs: exactly the folders named, each whole, and nothing half done beside them. The package says
// nothing in the Console of a fetch, so the folders show it: a machine starts with none, and one that was there at an
// earlier step is still the folder made then (fetched again, it would be a new one). A fetch's lock is a file beside its
// folder, which stays except on Windows (PurrToolchain.Hold).
const made = new Map(); // A purr's folder: when it was made
function purrs(on, ...folders) {
    const wanted = [...new Set(folders)].sort();
    const locks = process.platform === "win32" ? [] : wanted.map((folder) => `${folder}.lock`);
    const there = readdirSync(on.toolchains).filter((entry) => !locks.includes(entry)).sort();
    expect(`${on.name} has ${there.join(", ") || "no purr"} in ${on.toolchains}, and should have exactly ${wanted.join(", ")}`, there.join("|") === wanted.join("|"));
    for (const folder of wanted) {
        const command = join(on.toolchains, folder, "bin", process.platform === "win32" ? "purr.exe" : "purr");
        const ran = spawnSync(command, ["--version"], { encoding: "utf8", env: { ...process.env, PURR_HIDDEN: "1" } });
        const says = (ran.stdout ?? "").split(/\r?\n/)[0];
        expect(`${command} says '${says}', and its folder is purr ${folder.split("-")[0]}'s`, says.split(" ")[1] === folder.split("-")[0]);
        const at = statSync(join(on.toolchains, folder)).birthtimeMs;
        expect(`${on.name}'s ${folder} was fetched again, and the machine had it`, (made.get(`${on.name}/${folder}`) ?? at) === at);
        made.set(`${on.name}/${folder}`, at);
    }
}
function builtBy(project) {
    const file = join(project.folder, "Library", "Purr", "made-by");
    const by = existsSync(file) ? readFileSync(file, "utf8") : "";
    expect(`${project.name}'s game was built by purr '${by}', and its package is ${project.tag}`, by.startsWith(version(project.tag) + " "));
    expect(`${project.name} has no Packages/${packageName}.generated, the C# purr writes of the game`, existsSync(join(project.folder, "Packages", `${packageName}.generated`)));
}
// What the Console showed (Assets/Editor/ConsoleRecord.cs) and the logs: nothing someone would stop at
function quiet(project) {
    const record = join(project.folder, "install-console.txt");
    const lines = existsSync(record) ? readFileSync(record, "utf8").split("\n").filter(Boolean) : [];
    rmSync(record, { force: true });
    const errors = lines.filter((line) => !line.startsWith("Warning\t"));
    expect(`${project.name}'s Console had ${errors.length} error(s):\n  ${errors.join("\n  ")}`, errors.length === 0);
    for (const line of new Set(lines)) console.log(`  ${project.name}'s Console: ${line.replace("\t", ": ")}`);
    for (const log of logs.get(project.name) ?? []) {
        const text = readFileSync(log, "utf8");
        const bad = text.split(/\r?\n/).filter((line) => /has no meta file|error CS\d+|is in an immutable folder/.test(line));
        expect(`${project.name}: ${log} has what a project with the package added shouldn't see:\n  ${[...new Set(bad)].slice(0, 12).join("\n  ")}`, bad.length === 0);
    }
}
function begin(step) {
    logs.clear();
    asked.length = 0;
    say(`${step}`);
    return Date.now();
}
function passed(step, since, what) {
    say(`${step} passed (${Math.round((Date.now() - since) / 1000)} s): ${what}`);
}

say(`${from} to ${to}, from ${repository}, on Unity ${unity}; purr for ${system} ${mirror ? `from ${resolve(options.archives)}` : "through the address the package names"}`);
const first = machine("machine-1");
let a = null, b = null, old = null, recent = null;

if (steps.includes("fresh")) {
    const since = begin(`fresh: a new project adds ${from}`);
    a = project("A", from, first);
    await open(a);
    old = installed(a).purr;
    await build(a);
    await play(a);
    if (mirror) expect(`the archive's server was asked ${JSON.stringify(asked)}`, asked.length >= 1 && asked.every((url) => url === `/${from}/purr-${system}.zip`));
    purrs(first, old);
    builtBy(a);
    quiet(a);
    passed("fresh", since, `the package fetched purr ${version(from)} into ${old}, built the game and Play walked the Walker`);
}

if (steps.includes("second")) {
    expect("second needs fresh before it (--only fresh,second)", a !== null);
    const since = begin(`second: another new project adds ${from}, and no purr can be fetched`);
    b = project("B", from, first);
    await open(b, nowhere);
    await build(b, nowhere);
    await play(b, nowhere);
    purrs(first, old);
    builtBy(b);
    quiet(b);
    passed("second", since, `it used the machine's ${old} and asked for nothing`);
}

if (steps.includes("update")) {
    expect("update needs fresh before it (--only fresh,update)", a !== null);
    const since = begin(`update: A's manifest goes from ${from} to ${to}`);
    manifest(a, to);
    await build(a);
    recent = installed(a).purr;
    await play(a);
    purrs(first, old, recent);
    builtBy(a);
    quiet(a);
    passed("update", since, `purr ${version(to)} was fetched beside ${version(from)}, the game built again with it, and it plays`);
}

if (steps.includes("together")) {
    expect("together needs fresh, second and update before it", a !== null && b !== null && recent !== null);
    const since = begin(`together: A on ${to} and B on ${from} are open at once, and no purr can be fetched`);
    // B's script changes, so its build has something to build while A's editor is open beside it
    const walker = join(b.folder, "Assets", "Walker.cs");
    writeFileSync(walker, readFileSync(walker, "utf8").replace("speed = 2", "speed = 3"));
    await Promise.all([build(a, nowhere), build(b, nowhere)]);
    await play(b, nowhere);
    purrs(first, old, recent);
    builtBy(a);
    builtBy(b);
    quiet(a);
    quiet(b);
    passed("together", since, `each built with its own purr (${recent} and ${old}), and B plays`);
}

if (steps.includes("downgrade")) {
    expect("downgrade needs fresh and update before it", a !== null && recent !== null);
    const since = begin(`downgrade: A's manifest goes back from ${to} to ${from}, and no purr can be fetched`);
    manifest(a, from);
    await build(a, nowhere);
    await play(a, nowhere);
    purrs(first, old, recent);
    builtBy(a);
    quiet(a);
    passed("downgrade", since, `the game is built with ${old} again, and it plays`);
}

let c = null;
if (steps.includes("race")) {
    const since = begin(`race: on a machine with no purr, two new projects add ${to} and are opened at once`);
    const second = machine("machine-2");
    const d = project("D", to, second);
    c = project("C", to, second);
    await Promise.all([open(c), open(d)]);
    await Promise.all([build(c), build(d)]);
    await play(c);
    const purr = installed(c).purr;
    purrs(second, purr);
    builtBy(c);
    builtBy(d);
    quiet(c);
    quiet(d);
    nothingLeft(c.folder);
    nothingLeft(d.folder);
    passed("race", since, `the machine has one ${purr}, both games are built with it, and C plays`);
}

if (steps.includes("compiler")) {
    expect("compiler needs race before it (--only race,compiler)", c !== null);
    const since = begin(`compiler: C's game is compiled again and again by the editor's own C# compiler, with ${to}'s analyzer`);
    // The command the editor compiled each assembly with, kept by its build system: those of the assemblies the
    // analyzer wrote Purr of (the game's code), which name the analyzer in the package as Unity installed it
    const artifacts = join(c.folder, "Library", "Bee", "artifacts");
    const commands = [];
    for (const folder of existsSync(artifacts) ? readdirSync(artifacts).filter((entry) => entry.endsWith(".dag")) : []) {
        for (const file of readdirSync(join(artifacts, folder))) {
            if (!file.endsWith(".rsp") || file.endsWith(".mvfrm.rsp")) continue;
            const assembly = file.slice(0, -".rsp".length);
            if (!existsSync(join(c.folder, "Library", "Purr", "csharp", `${assembly}.purr`))) continue;
            if (!readFileSync(join(artifacts, folder, file), "utf8").includes("PurrNet.Cheetah.CSharp.Analyzer.dll")) continue;
            commands.push({ assembly, file: `Library/Bee/artifacts/${folder}/${file}` });
        }
    }
    // Unity 7 keeps what the command is made of (compiler.mjs)
    for (const { name, assemblies } of msbuildRecords(c.folder)) {
        const out = join(work, "compiled", name);
        for (const assembly of assemblies) {
            if (!existsSync(join(c.folder, "Library", "Purr", "csharp", `${assembly.name}.purr`))) continue;
            if (!assembly.analyzerPaths.some((path) => path.endsWith("PurrNet.Cheetah.CSharp.Analyzer.dll"))) continue;
            mkdirSync(out, { recursive: true });
            const file = join(out, `${assembly.name}.rsp`);
            writeFileSync(file, msbuildCommand(c.folder, assembly, join(out, assembly.name)));
            commands.push({ assembly: assembly.name, file });
        }
    }
    expect(`C has no kept compiler command of an assembly with game code under ${artifacts} or Library/MSBuild`, commands.length > 0);
    const { dotnet, csc } = csharpCompiler(editor);
    const times = 40;
    for (const command of commands) {
        const ended = [];
        for (let i = 0; i < times; i++) {
            const ran = spawnSync(dotnet, ["exec", csc, "-nostdlib", "-noconfig", "-nologo", `@${command.file}`], { cwd: c.folder, encoding: "utf8", windowsHide: true });
            const lines = `${ran.stdout}${ran.stderr}`.split(/\r?\n/).filter((line) => line.trim());
            if (ran.status !== 0) ended.push(`${ran.status}: ${lines.find((line) => /\berror\b/.test(line)) ?? lines[0] ?? ""}`);
        }
        expect(`${command.assembly} was compiled ${times} times with ${to}'s analyzer, and the compiler ended badly ${ended.length} times:\n  ${[...new Set(ended)].join("\n  ")}`, ended.length === 0);
    }
    passed("compiler", since, `${commands.map((command) => command.assembly).join(", ")}, ${times} times each, and the compiler never ended by itself`);
}

if (a) nothingLeft(a.folder);
if (b) nothingLeft(b.folder);
say(`${steps.join(", ")}: passed, ${from} to ${to} on Unity ${unity}`);
process.exit(0);
