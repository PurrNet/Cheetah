// The arena demo (unity/Demo), made ready to open and play: unity/Demo/README.md.
//
//   node unity/demo.mjs setup [--purrnet <folder>]
//       builds purr from this checkout (the mingw-release tree, installed into build/demo-purr), points the project
//       at it (UserSettings/PurrCheetah.asset), and copies PurrNet's package into the project from the folder that
//       has its package.json (in PurrNet's repository, Assets/PurrNet). The folder is read, never written, and
//       remembered for the next setup (UserSettings/purrnet-folder.txt).
//   node unity/demo.mjs player [--editor <Unity.exe>]
//       builds the player, unity/Demo/Builds/Arena/Arena.exe, in a batch editor on a copy of the project (the
//       editor may have the project open meanwhile). The open editor's own menu does the same: Arena > Build the
//       Player. It plays a match with the editor's Play, either one hosting, or with another of it.
//
// Windows only: the purr the editor runs is the MinGW build's, and the player is a Windows player. Nothing here
// reaches outside this machine but what a first build always does (CMake fetches llvm-mingw once; Unity resolves
// PurrNet's dependencies from its registry), and PurrNet's copy is compiled with its telemetry left out.

import { spawnSync } from "node:child_process";
import { cpSync, existsSync, mkdirSync, readFileSync, readdirSync, rmSync, statSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";

const here = dirname(fileURLToPath(import.meta.url));
export const repository = dirname(here);
export const project = join(here, "Demo");
export const editorVersion = "6000.0.85f2";
const stagedPurr = join(repository, "build", "demo-purr", "bin", process.platform === "win32" ? "purr.exe" : "purr");
const remembered = join(project, "UserSettings", "purrnet-folder.txt");

function fail(message) {
    console.error(`demo: ${message}`);
    process.exit(1);
}

function run(command, args, what) {
    console.log(`demo: ${what}`);
    const ran = spawnSync(command, args, { cwd: repository, stdio: "inherit", shell: false });
    if (ran.error) fail(`${what}: can't start ${command} (${ran.error.message}). ${command === "cmake" ? "Install CMake 3.25 or newer, Ninja and LLVM's clang, and have them on PATH" : ""}`);
    if (ran.status !== 0) fail(`${what} ended with ${ran.status}: what it said is above`);
}

// PurrNet's package as the folder has it, checked to be it: its package.json, dev.purrnet.purrnet, 1.26 or newer
export function purrnetPackage(folder) {
    const manifest = join(folder, "package.json");
    if (!existsSync(manifest)) fail(`${folder} has no package.json: name the folder of PurrNet's package (in PurrNet's repository, Assets/PurrNet)`);
    const meta = JSON.parse(readFileSync(manifest, "utf8"));
    if (meta.name !== "dev.purrnet.purrnet") fail(`${manifest} is the package ${meta.name}, not PurrNet's (dev.purrnet.purrnet)`);
    const [major, minor] = String(meta.version).split(".").map(Number);
    if (!(major > 1 || (major === 1 && minor >= 26))) fail(`${folder} has PurrNet ${meta.version}, and the demo needs 1.26 or newer (its UDP Transport's adapter)`);
    return meta;
}

// Every file under `folder` with its size and when it was written: what says the folder changed since the last copy
function fingerprint(folder) {
    const lines = [];
    const walk = (at) => {
        for (const entry of readdirSync(at, { withFileTypes: true }).sort((a, b) => (a.name < b.name ? -1 : 1))) {
            const path = join(at, entry.name);
            if (entry.isDirectory()) walk(path);
            else {
                const stat = statSync(path);
                lines.push(`${path.slice(folder.length)} ${stat.size} ${Math.round(stat.mtimeMs)}`);
            }
        }
    };
    walk(folder);
    return lines.join("\n");
}

// Copies PurrNet's package into a project's Packages folder (an embedded package: Unity takes it with no line in the
// manifest), unless the copy there is of the folder as it is now. The copy's runtime is compiled with
// PURRNET_NO_TELEMETRY, PurrNet's own define that leaves its telemetry out.
export function bringPurrNet(from, packages) {
    const meta = purrnetPackage(from);
    const copy = join(packages, "dev.purrnet.purrnet");
    const stamp = join(packages, ".purrnet-copied");
    const now = `${resolve(from)}\n${fingerprint(from)}`;
    if (existsSync(join(copy, "package.json")) && existsSync(stamp) && readFileSync(stamp, "utf8") === now) return { meta, copied: false };
    rmSync(copy, { recursive: true, force: true });
    cpSync(from, copy, { recursive: true, preserveTimestamps: true });
    writeFileSync(join(copy, "Runtime", "csc.rsp"), "-define:PURRNET_NO_TELEMETRY\n");
    writeFileSync(stamp, now);
    return { meta, copied: true };
}

// Project Settings > PurrNet Cheetah's purr command, in the file the package keeps it in (PurrSettings.cs): the
// file is written where there is none, and where there is one only its command changes
function pointAt(purr) {
    const file = join(project, "UserSettings", "PurrCheetah.asset");
    const command = purr.replaceAll("\\", "/");
    mkdirSync(dirname(file), { recursive: true });
    if (existsSync(file)) {
        const text = readFileSync(file, "utf8");
        if (/^  command: .*$/m.test(text)) {
            writeFileSync(file, text.replace(/^  command: .*$/m, `  command: ${command}`));
            return;
        }
    }
    const guid = readFileSync(join(here, "dev.purrnet.cheetah", "Editor", "PurrSettings.cs.meta"), "utf8").match(/guid: ([0-9a-f]{32})/)[1];
    writeFileSync(file, [
        "%YAML 1.1",
        "%TAG !u! tag:unity3d.com,2011:",
        "--- !u!114 &1",
        "MonoBehaviour:",
        "  m_ObjectHideFlags: 61",
        "  m_CorrespondingSourceObject: {fileID: 0}",
        "  m_PrefabInstance: {fileID: 0}",
        "  m_PrefabAsset: {fileID: 0}",
        "  m_GameObject: {fileID: 0}",
        "  m_Enabled: 1",
        "  m_EditorHideFlags: 0",
        `  m_Script: {fileID: 11500000, guid: ${guid}, type: 3}`,
        "  m_Name: ",
        "  m_EditorClassIdentifier: ",
        `  command: ${command}`,
        "  buildWhileEditing: 1",
        "  buildWhilePlaying: 1",
        "  holdScriptsWhilePlaying: 1",
        "  lowerWhilePlaying: 1",
        "  resumePlay: 0",
        "  hintInInspector: 1",
        "  hintInHierarchy: 1",
        "",
    ].join("\n"));
}

// Builds purr as Unity runs it on Windows: the MinGW tree's
// command, language server and platform layer, installed into build/demo-purr
export function stagePurr() {
    if (process.platform !== "win32") fail("the demo's setup builds the Windows purr, and this isn't Windows");
    const tree = join(repository, "build", "mingw-release");
    if (!existsSync(join(tree, "CMakeCache.txt"))) run("cmake", ["--preset", "mingw-release"], "configuring purr's MinGW build (build/mingw-release)");
    run("cmake", ["--build", tree, "--target", "purr_cli", "purrls", "purr_platform"], "building purr (the first build takes some minutes)");
    run("cmake", ["--install", tree, "--prefix", join(repository, "build", "demo-purr"), "--component", "purr"], "installing purr into build/demo-purr");
    if (!existsSync(stagedPurr)) fail(`the installation has no ${stagedPurr}`);
    return stagedPurr;
}

function option(name) {
    const at = process.argv.indexOf(name);
    if (at < 0) return null;
    if (at + 1 >= process.argv.length) fail(`${name} needs a value`);
    return process.argv[at + 1];
}

function setup() {
    let from = option("--purrnet");
    if (!from && existsSync(remembered)) from = readFileSync(remembered, "utf8").trim();
    if (!from) fail("name PurrNet's package the first time: node unity/demo.mjs setup --purrnet <the folder with its package.json; in PurrNet's repository, Assets/PurrNet>");
    from = resolve(from);
    purrnetPackage(from); // Checked before anything is built
    const purr = stagePurr();
    pointAt(purr);
    const { meta, copied } = bringPurrNet(from, join(project, "Packages"));
    mkdirSync(dirname(remembered), { recursive: true });
    writeFileSync(remembered, from + "\n");
    console.log(`demo: purr is ${purr}, and Project Settings > PurrNet Cheetah names it`);
    console.log(`demo: PurrNet ${meta.version} ${copied ? "is copied into" : "was already in"} unity/Demo/Packages/dev.purrnet.purrnet, from ${from}`);
    console.log("");
    console.log(`1. Open unity/Demo in Unity ${editorVersion} (Unity Hub > Add > Add project from disk) and press Play.`);
    console.log("2. To play together, build the player: Arena > Build the Player, or node unity/demo.mjs player.");
    console.log("3. Press Host on the panel in the editor's Play, start unity/Demo/Builds/Arena/Arena.exe and press Join. WASD or the arrows move, Space fires.");
}

function findEditor() {
    const named = option("--editor") ?? process.env.PURR_UNITY_EDITOR;
    const editor = named ? resolve(named) : join("C:\\Program Files\\Unity\\Hub\\Editor", editorVersion, "Editor", "Unity.exe");
    if (!existsSync(editor)) fail(`there is no Unity editor at ${editor}: give its Unity.exe with --editor (Unity ${editorVersion})`);
    return editor;
}

async function player() {
    if (!existsSync(join(project, "Packages", "dev.purrnet.purrnet", "package.json"))) fail("PurrNet's package isn't in the project yet: run node unity/demo.mjs setup --purrnet <folder> first");
    if (!existsSync(stagedPurr)) fail("purr isn't built yet: run node unity/demo.mjs setup first");
    const editor = findEditor();
    const { copyProject, explain, launch, named } = await import("./tests/batch.mjs");
    named("demo");
    // A copy of the project, which an editor that has the project open doesn't hold: its Library stays for the next build
    const { copy, work } = copyProject(editor, join(repository, "build", "demo-player"), false, project, stagedPurr);
    // Burst's compiler, which the player's build runs, opens no file whose path is past Windows' 259 characters, and
    // its own are deep in the copy's Library: a checkout far from the drive's root fails there, saying only that a
    // file it has can't be loaded
    const deepest = join(copy, "Library", "PackageCache", "com.unity.burst@2f3d916873ea", ".Runtime", "System.Runtime.CompilerServices.Unsafe.dll");
    if (deepest.length > 259) fail(`this checkout is too deep for the player's build: Unity's Burst compiler opens files as deep as ${deepest} (${deepest.length} characters), and nothing past Windows' 259. Clone the repository nearer the drive's root (C:\\src\\Cheetah, say) and run setup and player there.`);
    bringPurrNet(readFileSync(remembered, "utf8").trim(), join(copy, "Packages"));
    const output = join(project, "Builds", "Arena", "Arena.exe");
    const env = { PURR_COMMAND: stagedPurr };
    const built = await launch(editor, ["-projectPath", copy, "-quit", "-executeMethod", "PurrNet.Cheetah.Editor.PurrBuild.Batch"],
        { log: join(work, "game.log"), limit: 1800, env, what: "building the game in a copy of the project (the first import takes some minutes)" });
    if (built.code !== 0) fail(`building the game ${built.code === "time" ? "took more than 30 minutes" : `ended with ${built.code}`}.\n${explain(built)}`);
    const made = await launch(editor, ["-projectPath", copy, "-quit", "-executeMethod", "Demo.Editor.DemoPlayer.Batch", "-demo-player", output],
        { log: join(work, "player.log"), limit: 1800, env, what: "building the player" });
    if (made.code !== 0 || !existsSync(output)) fail(`the player's build ${made.code === "time" ? "took more than 30 minutes" : `ended with ${made.code}`}.\n${explain(made)}`);
    console.log(`demo: the player is ${output}: press Host in the editor's Play, start it and press Join (127.0.0.1:5000). Either side can host.`);
}

if (import.meta.url === pathToFileURL(process.argv[1]).href) {
    const what = process.argv[2];
    if (what === "setup") setup();
    else if (what === "player") await player();
    else fail("node unity/demo.mjs setup [--purrnet <folder>] | player [--editor <Unity.exe>]: see the top of unity/demo.mjs");
}
