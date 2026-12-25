// purr port against a project as Unity's compile leaves it, with no Unity. The
// project (tests/port/project) is copied to the work folder and given what an editor's compile would have left: its
// build graph (Library/Bee/<name>.dag.json) with one compile of Assembly-CSharp, whose action runs this machine's .NET
// with its SDK's Roslyn (as Unity's runs its own), and whose response file lists the scripts, the stand-ins
// purr_csharp_build makes for UnityEngine, Unity.Mathematics and the API, and the package's analyzer, in a package
// folder made here that holds the porter built from its sources (compiler/csharp/PortTool) where dev.purrnet.cheetah
// ships it. Unity 7's compile leaves project data instead (Library/MSBuild), which other copies are given. Then:
//   - with no flag nothing is written (the file's bytes are compared) and the diff, what was done and what is left are said;
//   - --json says the same as JSON, each file's bytes after it and a digest of them before;
//   - --apply writes nothing to a file changed since --json read it, and says so; and writes the shown bytes otherwise;
//   - --write writes (the bytes are tests/port/ported's), and the same port again has nothing to do;
//   - the exit codes: 0 nothing to do, 1 failed, 3 ported clean, 4 ported with something left;
//   - a script Unity's compile hasn't listed, and a project Unity never compiled, are refused, each with what to do;
//   - Unity 7's project data ports the same, and in a project with both systems' files the newer compile is read, by
//     purr as by the porter: never a player's, and never an older one because the newest can't be read.
//
//   node port_test.mjs <purr> <dotnet> <compiler/csharp> <purr_csharp_build's folder> <work folder>

import { spawnSync } from "node:child_process";
import { appendFileSync, cpSync, existsSync, mkdirSync, readdirSync, readFileSync, rmSync, symlinkSync, truncateSync, unlinkSync, utimesSync, writeFileSync } from "node:fs";
import { basename, dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const here = dirname(fileURLToPath(import.meta.url));
const [purr, dotnet, csharp, stubs, workArg] = process.argv.slice(2);
if (!workArg) {
    console.error("usage: node port_test.mjs <purr> <dotnet> <compiler/csharp> <purr_csharp_build's folder> <work folder>");
    process.exit(2);
}
const work = resolve(workArg);
const fixture = join(here, "port");
let failures = 0;

function fail(message) {
    console.error(`purr port test: ${message}`);
    failures++;
}

function stop(message) {
    console.error(`purr port test: ${message}`);
    process.exit(1);
}

const slash = (path) => path.replaceAll("\\", "/");

// An editor's Data folder whose .NET SDK is this machine's, by a link the last run's work folder is rid of first
const editorData = join(work, "editor", "Data");
const editorSdk = join(editorData, "DotNetSdk");
if (existsSync(editorSdk)) unlinkSync(editorSdk);

// The porter where the package ships it, built from its sources
rmSync(work, { recursive: true, force: true });
mkdirSync(work, { recursive: true });
const pkg = join(work, "package");
const built = spawnSync(dotnet, ["build", join(csharp, "PortTool"), "-c", "Release", "-o", join(pkg, "Editor", "Porter~"), "--nologo", "-v", "q"], { encoding: "utf8" });
if (built.status !== 0) stop(`the porter didn't build:\n${built.stdout}${built.stderr}`);
mkdirSync(join(pkg, "Runtime", "Api", "Analyzer"), { recursive: true });
writeFileSync(join(pkg, "Runtime", "Api", "Analyzer", "PurrNet.Cheetah.CSharp.Analyzer.dll"), ""); // Named by the compile alone

// This machine's .NET: its SDK's Roslyn, as Unity's compile has its own, and its reference assemblies
const sdks = spawnSync(dotnet, ["--list-sdks"], { encoding: "utf8" }).stdout.trim().split(/\r?\n/).filter(Boolean);
const sdk = sdks.length ? sdks[sdks.length - 1].match(/^(\S+) \[(.+)\]$/) : null;
const roslyn = sdk ? join(sdk[2], sdk[1], "Roslyn", "bincore") : null;
if (!roslyn || !existsSync(join(roslyn, "csc.dll"))) stop(`no .NET SDK of ${dotnet} has Roslyn's csc.dll (sdk/<version>/Roslyn/bincore): ${sdks.join("; ")}`);
const packs = join(dirname(sdk[2]), "packs", "Microsoft.NETCore.App.Ref");
const versions = existsSync(packs) ? readdirSync(packs).sort((a, b) => a.localeCompare(b, undefined, { numeric: true })) : [];
const refs = versions.length ? join(packs, versions[versions.length - 1], "ref") : null;
const tfm = refs && existsSync(refs) ? readdirSync(refs)[0] : null;
if (!tfm) stop(`${packs} has no reference assemblies of .NET's`);
const references = readdirSync(join(refs, tfm)).filter((f) => f.endsWith(".dll")).map((f) => join(refs, tfm, f));
for (const stub of ["UnityEngine.CoreModule.dll", "Unity.Mathematics.dll", "PurrNet.Cheetah.Api.dll", "PurrNet.Runtime.dll"]) {
    if (!existsSync(join(stubs, stub))) stop(`${stubs} has no ${stub}: purr_csharp_build makes it`);
    references.push(join(stubs, stub));
}
mkdirSync(editorData, { recursive: true });
symlinkSync(dirname(sdk[2]), editorSdk, "junction");
const analyzer = join(pkg, "Runtime", "Api", "Analyzer", "PurrNet.Cheetah.CSharp.Analyzer.dll");

// A project no Unity has compiled
function project(name) {
    const root = join(work, name);
    cpSync(join(fixture, "project"), root, { recursive: true });
    return root;
}

// What an editor's compile leaves in Library/Bee: `scripts` its Assembly-CSharp. The record's path.
function beeCompile(root, scripts) {
    const artifacts = "Library/Bee/artifacts/1900b0aE.dag";
    mkdirSync(join(root, artifacts), { recursive: true });
    const response = [
        "-target:library",
        `-out:"${artifacts}/Assembly-CSharp.dll"`,
        "-define:UNITY_6000_0_85",
        "-define:UNITY_EDITOR_WIN",
        ...references.slice(0, -1).map((r) => `-r:"${slash(r)}"`),
        `-analyzer:"${slash(analyzer)}"`,
        ...scripts.map((s) => `"${s}"`),
        "-langversion:preview",
        "/deterministic",
        "/nowarn:0169",
        "/utf8output",
    ];
    writeFileSync(join(root, artifacts, "Assembly-CSharp.rsp"), response.join("\r\n") + "\r\n");
    // Unity's action names a second response file (empty in 6000.0), which csc reads after the first: the API's
    // reference is there, so a port that read only the first would meet C#'s errors, and the editor's symbol, by its
    // short name
    writeFileSync(join(root, artifacts, "Assembly-CSharp.rsp2"), `-r:"${slash(references.at(-1))}"\r\n-d:UNITY_EDITOR\r\n`);
    // ...and a compile of an assembly without the package, first, which purr passes over
    writeFileSync(join(root, artifacts, "Unity.Other.rsp"), `-target:library\r\n-out:"${artifacts}/Unity.Other.dll"\r\n-define:UNITY_EDITOR\r\n`);
    const action = (rsp, rsp2) => `"${slash(dotnet)}" exec "${slash(join(roslyn, "csc.dll"))}" /nostdlib /noconfig /shared "@${artifacts}/${rsp}"` +
        (rsp2 ? ` "@${artifacts}/${rsp2}"` : "");
    const graph = join(root, "Library", "Bee", "1900b0aE.dag.json");
    writeFileSync(graph, JSON.stringify({
        Nodes: [
            { Annotation: `Csc ${artifacts}/Unity.Other.dll (+2 others)`, Action: action("Unity.Other.rsp"), Env: [] },
            { Annotation: `Csc ${artifacts}/Assembly-CSharp.dll (+2 others)`, Action: action("Assembly-CSharp.rsp", "Assembly-CSharp.rsp2"), Env: [] },
        ],
    }));
    return graph;
}

const older = 1_700_000_000, newer = older + 60; // Seconds

// A script of an assembly Unity 7 lists with no references, as it does where one it needs didn't compile
const stopped = "Assets/Stopped/Stopped.cs";

// What an editor's compile leaves in Library/MSBuild (Unity 7), beside a player's build in Library/Bee. The record's path.
function msbuildCompile(root, scripts) {
    const msbuild = join(root, "Library", "MSBuild");
    const write = (path, text) => {
        mkdirSync(dirname(path), { recursive: true });
        writeFileSync(path, text);
    };
    write(join(msbuild, "unitylocation.txt"), slash(editorData));
    // The API's reference is in the assembly's own csc.rsp, beside the record. A removed assembly's stays there.
    write(join(msbuild, "ResponseFiles", "Assembly-CSharp.rsp"), `-langversion:preview\r\n-r:Api="${slash(references.at(-1))}"`);
    write(join(msbuild, "ResponseFiles", "Removed.rsp"), "-langversion:preview");
    // Three of the references are the project's own assemblies: one built here, whose output was woven after csc was
    // given its reference assembly; one taken from the machine's cache since it was last built here; and one never
    // built here, whose output the record names all the same
    const [builtHere, cachedSince, neverBuilt, ...others] = references.slice(0, -1).reverse();
    const output = (name) => join(root, "Library", "ScriptAssemblies", `${name}.dll`);
    const named = (name) => join(msbuild, "bin", name, "Release", `${name}.dll`);
    const reference = (name) => join(msbuild, "obj", name, "Release", "ref", `${name}.dll`);
    const garbage = "not what csc was given";
    for (const path of [output("BuiltHere"), named("BuiltHere"), named("CachedSince"), reference("CachedSince")]) write(path, garbage);
    for (const path of [output("BuiltHere"), named("BuiltHere"), named("CachedSince")]) writtenAt(path, older);
    mkdirSync(dirname(reference("BuiltHere")), { recursive: true });
    cpSync(builtHere, reference("BuiltHere"));
    cpSync(cachedSince, output("CachedSince"));
    cpSync(neverBuilt, output("NeverBuilt"));
    const own = ["BuiltHere", "CachedSince", "NeverBuilt"];
    const assembly = (name, more) => ({
        name, outputPath: output(name), langVersion: "latest", allowUnsafeBlocks: false,
        sourceFiles: [], defines: ["UNITY_7000_0_0", "UNITY_EDITOR"], referencePaths: [], analyzerPaths: [], ...more,
    });
    const record = join(msbuild, "ProjectData", "EditorRelease.json");
    write(record, JSON.stringify({
        projects: [
            ...own.map((name) => assembly(name)),
            assembly("Stopped", { sourceFiles: [join(root, stopped)] }),
            assembly("Assembly-CSharp", { sourceFiles: scripts, referencePaths: [...others, ...own.map(named)], analyzerPaths: [analyzer] }),
        ],
    }));
    write(join(msbuild, "ProjectData", "PlayerRelease.json"), JSON.stringify({ projects: [assembly("Assembly-CSharp", { defines: ["UNITY_7000_0_0"], analyzerPaths: [analyzer] })] }));
    const playersResponse = "Library/Bee/artifacts/Player4c1d.dag/Assembly-CSharp.rsp";
    write(join(root, playersResponse), `-define:UNITY_7000_0_0\r\n-analyzer:"${slash(analyzer)}"\r\n`);
    write(join(root, "Library", "Bee", "Player4c1d.dag.json"), JSON.stringify({
        Nodes: [{ Annotation: "Csc Library/Bee/artifacts/Player4c1d.dag/Assembly-CSharp.dll", Action: `"no/dotnet" exec "csc.dll" "@${playersResponse}"` }],
    }));
    return record;
}

function writtenAt(path, seconds) {
    utimesSync(path, seconds, seconds);
}

function port(root, args) {
    const ran = spawnSync(purr, ["port", ...args], { cwd: root, encoding: "utf8", env: { ...process.env, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "" } });
    return { code: ran.status, out: ran.stdout ?? "", err: ran.stderr ?? "", said: `${ran.stdout ?? ""}${ran.stderr ?? ""}` };
}

function expect(what, ran, code, ...texts) {
    if (ran.code !== code) fail(`${what}: expected exit ${code}, got ${ran.code}:\n${ran.said}`);
    for (const text of texts) {
        if (!ran.said.includes(text)) fail(`${what}: expected "${text}" in:\n${ran.said}`);
    }
}

const scripts = ["Assets/Game/Mover.cs", "Assets/Game/Tally.cs", "Assets/Shop/Shop.cs"];
const root = project("project");
beeCompile(root, scripts);
const mover = join(root, "Assets", "Game", "Mover.cs");
const original = readFileSync(mover);
const ported = readFileSync(join(fixture, "ported", "Mover.cs"));
const same = (path, bytes) => Buffer.compare(readFileSync(path), bytes) === 0;

// No flag: shown, nothing written
let ran = port(root, ["Assets/Game/Mover.cs"]);
expect("purr port Mover.cs", ran, 3, "Assets/Game/Mover.cs: ported", "+public class Mover : SimulatedIdentity", "+    [Simulate]", "+    void OnTick()",
    "Done:", "Nothing was written");
if (!same(mover, original)) fail("purr port with no flag changed Mover.cs");

// --json, of a folder: the plain class left alone and said why
ran = port(root, ["--json", "Assets/Game"]);
expect("purr port --json Assets/Game", ran, 3);
let shown = null;
try {
    shown = JSON.parse(ran.out);
} catch (error) {
    fail(`purr port --json printed what isn't JSON (${error.message}):\n${ran.said}`);
}
if (shown) {
    const files = Object.fromEntries(shown.files.map((f) => [f.path, f]));
    if (shown.project !== slash(root)) fail(`--json's project is ${shown.project}, not ${slash(root)}`);
    if (shown.code !== 3) fail(`--json's code is ${shown.code}, not 3`);
    if (!files["Assets/Game/Mover.cs"]?.after || Buffer.compare(Buffer.from(files["Assets/Game/Mover.cs"].after, "base64"), ported) !== 0)
        fail(`--json's Mover.cs after isn't tests/port/ported/Mover.cs:\n${ran.out}`);
    if (!files["Assets/Game/Tally.cs"]?.leftAlone) fail(`--json leaves Tally.cs, a plain class, alone and says why:\n${ran.out}`);
    if (files["Assets/Shop/Shop.cs"]) fail("--json of Assets/Game said Assets/Shop/Shop.cs");
    if (!same(mover, original)) fail("purr port --json changed Mover.cs");
    writeFileSync(join(work, "shown.json"), ran.out);
}

// --apply: not over an edit made since it was shown...
appendFileSync(mover, "// An edit made after the port was shown\n");
const edited = readFileSync(mover);
ran = port(root, ["--apply", "../shown.json"]);
expect("purr port --apply over an edit", ran, 1, "Not written: Assets/Game/Mover.cs changed on disk after it was shown");
if (!same(mover, edited)) fail("purr port --apply wrote over an edit made after the port was shown");
// ...and what was shown, where it is as it was
writeFileSync(mover, original);
ran = port(root, ["--apply", "../shown.json"]);
expect("purr port --apply", ran, 0, "Written: Assets/Game/Mover.cs");
if (!same(mover, ported)) fail("purr port --apply didn't write what --json showed");

// --write, and then nothing to do
writeFileSync(mover, original);
ran = port(root, ["--write", "Assets/Game/Mover.cs"]);
expect("purr port --write Mover.cs", ran, 3, "Written: Assets/Game/Mover.cs");
if (!same(mover, ported)) fail(`purr port --write didn't write tests/port/ported/Mover.cs:\n${readFileSync(mover, "utf8")}`);
ran = port(root, ["Assets/Game/Mover.cs"]);
expect("purr port of a ported script", ran, 0, "Nothing to do");

// Something left for the developer
const shop = join(root, "Assets", "Shop", "Shop.cs");
const shopBefore = readFileSync(shop);
ran = port(root, ["--write", "Assets/Shop/Shop.cs"]);
expect("purr port --write Shop.cs", ran, 4, "Left for you", "PCS0506", "Written: Assets/Shop/Shop.cs");
if (same(shop, shopBefore)) fail("purr port --write left Shop.cs as it was");

// Refused, each with what to do
ran = port(root, ["Assets/Game/Missing.cs"]);
expect("purr port of no file", ran, 1, "no file or folder Assets/Game/Missing.cs");
writeFileSync(join(root, "Assets", "Game", "Added.cs"), "using UnityEngine;\n\npublic class Added : MonoBehaviour\n{\n    void Update()\n    {\n    }\n}\n");
ran = port(root, ["Assets/Game/Added.cs"]);
expect("purr port of a script Unity hasn't compiled", ran, 1, "Assets/Game/Added.cs isn't in any assembly Unity compiled", "Let Unity compile");
ran = port(root, ["Assets/Game"]);
expect("purr port of a folder with a script Unity hasn't compiled", ran, 0, "Assets/Game/Added.cs: left alone: Unity hasn't compiled it into an editor assembly", "fix any compile errors");
// The porter without purr before it, as the editor's window runs it
function runPorter(root, path) {
    const ran = spawnSync(dotnet, ["exec", join(pkg, "Editor", "Porter~", "purr-port.dll"), "--project", root, join(root, path)], { encoding: "utf8" });
    return { code: ran.status, said: `${ran.stdout}${ran.stderr}` };
}
const bare = project("bare");
ran = port(bare, ["Assets/Game/Mover.cs"]);
expect("purr port in a project Unity never compiled", ran, 1, "pen the project in Unity once");
expect("the porter in a project Unity never compiled", runPorter(bare, "Assets/Game/Mover.cs"), 1, "no editor build", "Open the project in Unity once");
ran = port(work, ["shown.json"]);
expect("purr port outside a project", ran, 1, "isn't in a Unity project");

// Unity 7's project data alone
const seven = project("seven");
const aliased = "Assets/Aliased/Aliased.cs"; // Names a type by the extern alias its csc.rsp gives
mkdirSync(dirname(join(seven, aliased)));
writeFileSync(join(seven, aliased), "extern alias Api;\nusing UnityEngine;\n\npublic class Aliased : MonoBehaviour\n{\n    public int turns;\n\n" +
    "    void Update()\n    {\n        turns += 1;\n    }\n\n    public static bool Same(Api::PurrNet.PlayerID a, Api::PurrNet.PlayerID b) => a.Equals(b);\n}\n");
msbuildCompile(seven, [...scripts, aliased]);
ran = port(seven, [aliased]);
expect("purr port of a script with an extern alias", ran, 3, `${aliased}: ported`);
ran = port(seven, ["--write", "Assets/Game"]);
expect("purr port --write in Unity 7's project", ran, 3, "Written: Assets/Game/Mover.cs");
if (!same(join(seven, "Assets", "Game", "Mover.cs"), ported)) fail("purr port --write in Unity 7's project didn't write tests/port/ported/Mover.cs");

mkdirSync(dirname(join(seven, stopped)));
writeFileSync(join(seven, stopped), "public class Stopped : UnityEngine.MonoBehaviour { }\n");
ran = port(seven, [stopped]);
expect("purr port of an assembly Unity 7 didn't get to", ran, 1, `${stopped} isn't in any assembly Unity compiled`, "fix any compile errors");

// An editor whose .NET isn't in its Data folder: the one its script updater is given
writeFileSync(join(seven, "Library", "MSBuild", "unitylocation.txt"), slash(join(work, "elsewhere")));
mkdirSync(join(seven, "Library", "MSBuild", "ScriptUpdater"));
writeFileSync(join(seven, "Library", "MSBuild", "ScriptUpdater", "unity.scriptupdater.json"), JSON.stringify({ dotnetPath: slash(join(editorSdk, basename(dotnet))) }));
ran = port(seven, ["Assets/Game/Mover.cs"]);
expect("purr port with the script updater's .NET", ran, 0, "Nothing to do");

// Both systems' files, as a project moved to another Unity has: Shop.cs is in the later compile alone
const moved = project("moved");
for (const [first, second] of [[beeCompile, msbuildCompile], [msbuildCompile, beeCompile]]) {
    rmSync(join(moved, "Library"), { recursive: true, force: true });
    writtenAt(first(moved, scripts.slice(0, 2)), older);
    writtenAt(second(moved, scripts), newer);
    ran = port(moved, ["Assets/Shop/Shop.cs"]);
    expect(`purr port where ${second.name} is newer than ${first.name}`, ran, 4, "Assets/Shop/Shop.cs: ported");
}

// The newest file half written, as while Unity compiles: refused, with an older one there that could be read
const half = beeCompile(moved, scripts);
truncateSync(half, 100);
writtenAt(half, newer + 60);
ran = port(moved, ["Assets/Shop/Shop.cs"]);
expect("purr port of a half-written record", ran, 1, "1900b0aE.dag.json", "Try again");
expect("the porter of a half-written record", runPorter(moved, "Assets/Shop/Shop.cs"), 1, "Library/Bee/1900b0aE.dag.json", "Try again");
unlinkSync(editorSdk);

if (failures) {
    console.error(`purr port test: ${failures} check${failures === 1 ? "" : "s"} failed`);
    process.exit(1);
}
console.log("purr port test: shown, applied, written and refused as expected");
