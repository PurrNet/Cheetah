// What someone new to the package does, step by step, with nothing of the repository's helping: a new Unity project (the Input
// System alone, as Unity 6 makes one), the package added from git by its one URL with PurrNet optional, the first game of
// Documentation~/getting-started.md made from its own text and played. Then another, with the arena shooter of Documentation~/shooter.md and the tests of Documentation~/testing.md.
// Every line of C# in the three is compiled and played as a reader copies it. Then, where asked, two machines play it through PurrNet's shared test relay by a room's code.
//
//   node unity/tests/guide.mjs --editor <Unity executable> --purr <purr command> --work <folder>
//       [--only install,existing,readme,server,shooter,shove] [--purrnet <git URL; standalone when omitted>] [--online] [--limit <seconds a launch may take, 900>]
//   node unity/tests/guide.mjs --editor <Unity executable> --cheetah-tag <vX.Y.Z> --work <new folder> --only install [--purrnet <git URL>]
//
//   --only     what to do: the install in an empty project (install) and in one whose scripts came first (existing), and the games to make: the first game ("readme", from getting-started.md), the guide's, and Shove, which no page has: a whole game of physics, a bot,
//              timed rounds, commands and buttons (guide/Shove), written from the pages alone.
//              "server" builds the first game's native dedicated server and plays on it via direct UDP.
//   --online   also the two machines: it needs the internet, and both connect to the relay
//
// The package is committed to a git repository of the run's own, as a release pushes it, so it's in the project as an
// installed one is: in Unity's cache, where nothing may be written. Ends with 0 when everything passed.

import { spawnSync } from "node:child_process";
import { cpSync, existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";
import { arguments_, builtIn, bundled, editorVersion, explain, fail, launch, named, nothingLeft, repository, results, say, tools } from "./batch.mjs";
import { freePort, start } from "../../tools/test_program.mjs";

named("unity guide");
const here = dirname(fileURLToPath(import.meta.url));
const usage = "node unity/tests/guide.mjs --editor <Unity executable> (--purr <purr command> | --cheetah-tag <vX.Y.Z> --only install) --work <folder>";
const options = arguments_(["--editor", "--purr", "--cheetah-tag", "--work", "--purrnet", "--limit", "--only"], ["--online"], { limit: "900", only: "install,existing,readme,server,shooter,shove" }, usage);
const tag = options["cheetah-tag"];
if (tag !== undefined && (!/^v\d+\.\d+\.\d+$/.test(tag) || options.purr || options.online || options.only !== "install")) fail(usage);
const { editor, purr, limit } = tools(options, usage, !!tag);
const version = editorVersion(editor);
const games = options.only.split(",");
const work = join(resolve(options.work), version, "guide");
const documents = join(repository, "unity", "dev.purrnet.cheetah", "Documentation~");
if (tag && existsSync(work)) fail("Use a new --work directory for a public installation with empty caches.");
mkdirSync(work, { recursive: true });

// The package as a release has it: a repository with the package at its top
const released = join(work, "package");
function git(...args) {
    const ran = spawnSync("git", ["-c", "user.name=guide", "-c", "user.email=guide@localhost", "-c", "core.autocrlf=false", "-c", "commit.gpgsign=false", ...args], { cwd: released, encoding: "utf8" });
    if (ran.status !== 0) fail(`git ${args.join(" ")} failed: ${(ran.stderr || ran.error?.message || "").trim()}`);
    return ran.stdout.trim();
}
function localPackage() {
    rmSync(released, { recursive: true, force: true });
    cpSync(join(repository, "unity", "dev.purrnet.cheetah"), released, { recursive: true });
    git("init", "-q", "-b", "main");
    git("add", "-A");
    git("commit", "-q", "-m", "The package");
    return `${pathToFileURL(released).href.replace("file:", "git+file:")}#${git("rev-parse", "HEAD")}`;
}
const cheetah = tag ? "https://github.com/PurrNet/Cheetah-Unity.git#" + tag : localPackage();

// Each block of C# in a page is a file by its first class's name, as the reader names it
const page = (name) => readFileSync(join(documents, name), "utf8").replaceAll("\r\n", "\n");
function scripts(text, folder) {
    mkdirSync(folder, { recursive: true });
    const names = [];
    for (const [, words, code] of text.matchAll(/```csharp([^\n]*)\n(.*?)```/gs)) {
        if (/\bfragment\b/.test(words)) continue; // Lines out of a file, which tools/docs.mjs doesn't compile either
        const name = /^public (?:partial )?class (\w+)/m.exec(code)?.[1];
        if (!name) continue; // Lines of one, shown again
        writeFileSync(join(folder, `${name}.cs`), code);
        names.push(name);
    }
    return names;
}
const modules = ["ai", "animation", "assetbundle", "audio", "director", "imageconversion", "imgui", "jsonserialize", "particlesystem",
    "physics", "physics2d", "screencapture", "terrain", "terrainphysics", "tilemap", "ui", "uielements", "unitywebrequest", "video"];
function project(name, from) {
    const folder = join(work, name);
    rmSync(folder, { recursive: true, force: true });
    for (const made of ["Packages", "ProjectSettings"]) mkdirSync(join(folder, made), { recursive: true });
    cpSync(join(here, "guide", from, "Assets"), join(folder, "Assets"), { recursive: true });
    writeFileSync(join(folder, "ProjectSettings", "ProjectVersion.txt"), `m_EditorVersion: ${version}\n`);
    writeFileSync(join(folder, "ProjectSettings", "ProjectSettings.asset"), "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!129 &1\nPlayerSettings:\n  companyName: DefaultCompany\n  productName: Guide\n  activeInputHandler: 1\n");
    writeFileSync(join(folder, "Packages", "manifest.json"), `${JSON.stringify({
        dependencies: {
            ...(options.purrnet ? { "dev.purrnet.purrnet": options.purrnet } : {}),
            "dev.purrnet.cheetah": cheetah,
            "com.unity.inputsystem": builtIn(editor, "com.unity.inputsystem", bundled(editor, "com.unity.inputsystem", "1.14.2")),
            "com.unity.test-framework": builtIn(editor, "com.unity.test-framework", "1.4.6"),
            "com.unity.ugui": builtIn(editor, "com.unity.ugui", "2.0.0"),
            ...Object.fromEntries(modules.map((module) => [`com.unity.modules.${module}`, "1.0.0"])),
        },
    }, null, 2)}\n`);
    if (from === "Readme") {
        // The first game is getting-started.md's, written from docs/pages; the README points to it and keeps the install
        const made = scripts(page("getting-started.md"), join(folder, "Assets"));
        cpSync(join(released, "Samples~", "HostAndJoin"), join(folder, "Assets", "Samples", "PurrNet Cheetah", "0.0.0", "Host and Join"), { recursive: true });
        say(`${name}: a new project with getting-started.md's ${made.join(", ")}`);
        return folder;
    }
    if (from === "Install") return folder;
    if (from === "Shove") {
        say(`${name}: a new project with Shove`);
        return folder;
    }
    const game = scripts(page("shooter.md"), join(folder, "Assets", "Game"));
    const tests = scripts(page("testing.md"), join(folder, "Assets", "Tests"));
    for (const [, file, json] of page("testing.md").matchAll(/^`(Assets\/[^`]+\.asmdef)`:\n\n```json\n(.*?)```/gms)) writeFileSync(join(folder, file), json);
    say(`${name}: a new project with the guide's ${[...game, ...tests].join(", ")}`);
    return folder;
}
async function editorOn(folder, what, args, env = {}) {
    return launch(editor, ["-projectPath", folder, ...args], { log: join(work, `${what}.log`), limit, env: { PURR_COMMAND: purr, GUIDE_PURRNET: options.purrnet ? "1" : "0", ...env }, what: `${what} (Unity ${version})` });
}
async function made(folder, what) {
    const ran = await editorOn(folder, what, ["-quit", "-executeMethod", "MakeGuide.Make"]);
    if (ran.code !== 0) fail(`opening the project and making the guide's scene ${ran.code === "time" ? `was ended after ${limit} seconds` : `ended with ${ran.code}`}.\n${explain(ran)}`);
    say(`the packages are in, the scripts compile and the scene is made (${Math.round(ran.seconds)} s)`);
}
async function play(folder, what, filter, env) {
    const file = join(work, `${what}-results.xml`);
    rmSync(file, { force: true });
    const ran = await editorOn(folder, what, ["-runTests", "-testPlatform", "PlayMode", "-testFilter", filter, "-testResults", file], env);
    if (!existsSync(file)) fail(`${what} ${ran.code === "time" ? `was ended after ${limit} seconds` : `ended with ${ran.code}`} and wrote no results.\n${explain(ran)}`);
    return { ran, found: results(file) };
}
function passed(what, { ran, found }, expected) {
    if (ran.code !== 0 || found.failed || found.passed !== expected) fail(`${what}: ${found.passed} of ${expected} passed.\n${(found.failures ?? []).map((one) => typeof one === "string" ? one : `${one.name}: ${one.message}`).join("\n")}\n${explain(ran)}`);
    say(`${what}: ${found.passed} of ${expected} passed (${Math.round(ran.seconds)} s)`);
}

async function online(first, tests) {
    const second = `${first}-friend`;
    rmSync(second, { recursive: true, force: true });
    cpSync(first, second, { recursive: true });
    const room = join(work, "room.txt");
    for (const left of [room, `${room}.won`]) rmSync(left, { force: true });
    const [host, friend] = await Promise.all([play(first, "online-host", `${tests}.Host`, { GUIDE_ROOM: room }), play(second, "online-friend", `${tests}.Friend`, { GUIDE_ROOM: room })]);
    if (friend.ran.code !== 0) say(`the friend's machine failed too: ${join(work, "online-friend.log")}`);
    passed("the friend, who joined by the room's code", friend, 1);
    passed("the host", host, 1);
    nothingLeft(second);
}
function checkPackages(folder) {
    const manifest = JSON.parse(readFileSync(join(folder, "Packages/manifest.json"), "utf8")).dependencies;
    const locked = JSON.parse(readFileSync(join(folder, "Packages/packages-lock.json"), "utf8")).dependencies;
    const installed = locked["dev.purrnet.purrnet"];
    if (manifest["dev.purrnet.purrnet"] !== options.purrnet || installed?.version !== options.purrnet)
        fail("Cheetah changed the project's PurrNet dependency.");
    if (options.purrnet && (installed.source !== "git" || !/^[a-f0-9]{40}$/.test(installed.hash)))
        fail("Expected the project's existing Git dependency and resolved PurrNet commit.");
    return locked;
}
if (games.includes("install")) {
    const empty = project("empty", "Install");
    const ran = await editorOn(empty, "install", [], { GUIDE_INSTALL: "1", ...(tag && {
        UPM_CACHE_ROOT: join(work, "upm"), PURR_TOOLCHAINS: join(work, "toolchains"), PURR_RELEASES: "", PURR_COMMAND: "",
    }) });
    const wrong = readFileSync(ran.log, "utf8").split(/\r?\n/).filter((line) => /\berror (CS|PCS)\d+|^Purr.*(needs|couldn't)/.test(line));
    if (ran.code !== 0 || wrong.length) fail(`Cheetah added by its one URL to an empty project ${ran.code === "time" ? `was ended after ${limit} seconds` : `ended with ${ran.code}`}.\n${[...new Set(wrong)].slice(0, 8).join("\n")}\n${explain(ran)}`);
    const locked = checkPackages(empty);
    if (tag) {
        const pkg = locked["dev.purrnet.cheetah"];
        if (pkg?.source !== "git" || pkg.version !== cheetah || !/^[a-f0-9]{40}$/.test(pkg.hash))
            fail("Expected the public Cheetah tag and resolved Git commit in packages-lock.json.");
        say(`Cheetah ${tag} at ${pkg.hash}`);
    }
    say((options.purrnet ? "The project kept its existing PurrNet" : "Cheetah's one URL made an empty project ready") +
        ` (${Math.round(ran.seconds)} s)`);
    nothingLeft(empty);
}
// Existing scripts must compile on first open, in either Assembly-CSharp or a game assembly.
if (games.includes("existing")) {
    const mover = /```csharp\n(using PurrNet\.Cheetah;\nusing UnityEngine;\n\npublic class Mover .*?)```/s.exec(page("getting-started.md"))[1];
    const asmdef = /^`Assets\/Game\/Game\.asmdef`:\n\n```json\n(.*?)```/ms.exec(page("testing.md"))[1];
    for (const [name, folder, said] of [["existing", "", "in Assets"], ["existing-asmdef", "Game", "in an .asmdef of its own"]]) {
        const existing = project(name, "Install");
        mkdirSync(join(existing, "Assets", folder), { recursive: true });
        writeFileSync(join(existing, "Assets", folder, "Mover.cs"), mover);
        if (folder) writeFileSync(join(existing, "Assets", folder, "Game.asmdef"), asmdef);
        const ran = await editorOn(existing, name, [], { GUIDE_INSTALL: "1" });
        // Unity's first compile says CS8652 of the generic attributes, and ends by compiling again with the csc.rsp it was
        // given. Its code says whether that one went through
        const wrong = readFileSync(ran.log, "utf8").split(/\r?\n/).filter((line) => /\berror (CS|PCS)\d+|\bwarning PCS\d+/.test(line) && !line.includes("error CS8652"));
        if (ran.code !== 0 || wrong.length) fail(`the project's first opening (${said}) ${ran.code === "time" ? `was ended after ${limit} seconds` : `ended with ${ran.code}`}.\n${[...new Set(wrong)].slice(0, 8).join("\n")}\n${explain(ran)}`);
        checkPackages(existing);
        say(`scripts present on first open, ${said}, compiled in ${Math.round(ran.seconds)} s`);
        nothingLeft(existing);
    }
}
async function dedicated(folder) {
    const server = join(work, process.platform === "win32" ? "guide-server.exe" : "guide-server");
    const built = await editorOn(folder, "server-build", ["-quit", "-executeMethod", "PurrNet.Cheetah.Editor.PurrServerBuild.Batch",
        "-purr-server-out", server, "-purr-server-debug"]);
    if (built.code !== 0 || !existsSync(server)) fail(`Dedicated server build failed.\n${explain(built)}`);
    checkPackages(folder);
    const port = String(await freePort());
    const host = start(server, ["--anonymous", "--udp-only", "--port", port, "--frames", String(limit * 1000)], { what: "the dedicated server", seconds: limit + 30, cwd: work });
    try {
        await host.says(`dedicated server listening on port ${port}`);
        const result = await play(folder, "server-play", "ReadmeTests", { GUIDE_SERVER_PORT: port });
        if (host.over) fail(`Dedicated server didn't stay up.\n${host.out}`);
        passed("the first game on its native server", result, 1);
    } finally {
        await host.stop();
    }
}
if (games.includes("readme") || games.includes("server")) {
    const readme = project("readme", "Readme");
    await made(readme, "readme-open");
    if (games.includes("readme")) passed("getting-started.md's first game", await play(readme, "readme-play", "ReadmeTests"), 1);
    if (games.includes("server")) await dedicated(readme);
    nothingLeft(readme);
}
if (games.includes("shooter")) {
    const first = project("first", "Shooter");
    await made(first, "open");
    passed("the guide's own tests", await play(first, "play", "ArenaTests"), 3);
    if (options.online) await online(first, "OnlineTests");
    nothingLeft(first);
}
if (games.includes("shove")) {
    const shove = project("shove", "Shove");
    await made(shove, "shove-open");
    passed("Shove, alone", await play(shove, "shove-play", "ShoveTests.ARoundIsPlayedAloneTwice;ShoveTests.WalkingOffThePlatformBringsThePlayerBack"), 2);
    if (options.online) await online(shove, "ShoveTests");
    nothingLeft(shove);
}
say(`every game asked for works on Unity ${version}`);
