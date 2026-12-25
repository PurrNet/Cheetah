// End-to-end verification test for Unity dedicated server builds & runtime integration:
//   node unity/tests/dedicated_server.mjs [--purr <path-to-purr>]
//
// 1. Verifies PurrServerBuild.cs + .cs.meta integrity, unique GUID, quiet Console contract,
//    and PurrRunner/PurrCSharpRuntime dedicated-connect integration.
// 2. Creates a minimal Unity-layout project (Assets/, ProjectSettings/, Library/Purr/csharp/),
//    runs BOTH `purr unity Assets --assets Assets [--release]` (Unity client embed)
//    AND `purr build Assets --assets Assets --server --embedded-clients [--release] -o <server>`
//    (the exact command `PurrServerBuild.BuildArguments` produces).
// 3. Asserts zero errors/warnings, both `<server>` and `<server>.simulation` exist, the server's
//    64-hex simulation identity matches the Unity client embed's compiled simulation identity
//    (for both debug/Editor Play and release/Built Players, while debug != release), and spawns
//    the built server headless under PURR_HIDDEN=1 verifying `dedicated server listening on port <port>`.
// 4. Builds the release server for Linux too (--linux, as the window's and -purr-server-linux's do), from any system,
//    and checks that it is the same simulation and, on Linux or where Docker runs Linux, that it starts there.

import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { existsSync, mkdirSync, mkdtempSync, readdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { noLinux, runOnLinux } from "../../tools/on_linux.mjs";

const repo = resolve(fileURLToPath(new URL("../..", import.meta.url)));
const exeSuffix = process.platform === "win32" ? ".exe" : "";
const libSuffix = process.platform === "win32" ? ".dll" : process.platform === "darwin" ? ".dylib" : ".so";

const argv = process.argv.slice(2);
const option = (name) => {
    const i = argv.indexOf(name);
    return i >= 0 ? argv[i + 1] : undefined;
};

function findPurr() {
    let explicit = option("--purr") || process.env.PURR_COMMAND;
    if (explicit) {
        if (!existsSync(explicit) && exeSuffix && existsSync(explicit + exeSuffix)) explicit += exeSuffix;
        return resolve(explicit);
    }
    const candidates = [
        join(repo, "build", "purr-install", "bin", `purr${exeSuffix}`),
        join(repo, "build", "release", "bin", `purr${exeSuffix}`),
        join(repo, "build", "sanitize", "bin", `purr${exeSuffix}`),
    ];
    for (const c of candidates) {
        if (existsSync(c)) return c;
    }
    return null;
}

const purr = findPurr();
process.env.PURR_HIDDEN = "1";
process.env.PURR_EXTERNAL_DIRS = "";

const env = {
    ...process.env,
    PURR_HIDDEN: "1",
    PURR_EXTERNAL_DIRS: "",
};

const tmp = mkdtempSync(join(tmpdir(), "purr-unity-server-"));
let passed = 0;

async function test(name, fn) {
    try {
        await fn();
        passed++;
        console.log(`ok - ${name}`);
    } catch (e) {
        console.log(`FAILED - ${name}\n${e instanceof Error ? (e.stack ?? e.message) : String(e)}`);
        process.exitCode = 1;
    }
}

function run(cmd, args, cwd, timeout = 240000) {
    const res = spawnSync(cmd, args, {
        cwd,
        env,
        encoding: "utf8",
        timeout,
        windowsHide: true,
    });
    if (res.error) throw res.error;
    return res;
}

function assertCleanPurrOutput(label, res) {
    const combined = `${res.stdout || ""}\n${res.stderr || ""}`;
    assert.equal(res.status, 0, `${label} failed with exit ${res.status}:\n${combined}`);
    assert.doesNotMatch(combined, /: error\b/i, `${label} emitted errors:\n${combined}`);
    assert.doesNotMatch(combined, /: warning\b/i, `${label} emitted warnings:\n${combined}`);
}

// Finds the compiled Unity game shared library (game-N.dll/.so/.dylib) and checks that the exact 64-hex
// simulation identity (`purr_game_identity_text` from game_identity.c) is embedded inside it.
function findGameLibrary(embedDir) {
    const files = readdirSync(embedDir).filter((f) => f.startsWith("game-") && f.endsWith(libSuffix));
    assert.ok(files.length > 0, `no game-*${libSuffix} built in ${embedDir}; found: ${readdirSync(embedDir).join(", ")}`);
    files.sort();
    return join(embedDir, files[files.length - 1]);
}

function makeUnityFixture(root) {
    mkdirSync(join(root, "Assets", "Scenes"), { recursive: true });
    mkdirSync(join(root, "ProjectSettings"), { recursive: true });
    mkdirSync(join(root, "Library", "Purr", "csharp"), { recursive: true });

    const sceneGuid = "11111111111111111111111111111111";

    writeFileSync(join(root, "ProjectSettings", "ProjectVersion.txt"), "m_EditorVersion: 6000.0.0f1\n");
    writeFileSync(
        join(root, "ProjectSettings", "EditorBuildSettings.asset"),
        [
            "%YAML 1.1",
            "%TAG !u! tag:unity3d.com,2011:",
            "--- !u!1045 &1",
            "EditorBuildSettings:",
            "  m_ObjectHideFlags: 0",
            "  serializedVersion: 2",
            "  m_Scenes:",
            "  - enabled: 1",
            "    path: Assets/Scenes/Main.unity",
            `    guid: ${sceneGuid}`,
            "  m_configObjects: {}",
            "  m_UseUCBPForAssetBundles: 0",
            "",
        ].join("\n"),
    );

    writeFileSync(
        join(root, "Assets", "Scenes", "Main.unity"),
        [
            "%YAML 1.1",
            "%TAG !u! tag:unity3d.com,2011:",
            "--- !u!1 &1000",
            "GameObject:",
            "  m_ObjectHideFlags: 0",
            "  m_CorrespondingSourceObject: {fileID: 0}",
            "  m_PrefabInstance: {fileID: 0}",
            "  m_PrefabAsset: {fileID: 0}",
            "  serializedVersion: 6",
            "  m_Component:",
            "  - component: {fileID: 1001}",
            "  m_Layer: 0",
            "  m_Name: Root",
            "  m_TagString: Untagged",
            "  m_Icon: {fileID: 0}",
            "  m_NavMeshLayer: 0",
            "  m_StaticEditorFlags: 0",
            "  m_IsActive: 1",
            "--- !u!4 &1001",
            "Transform:",
            "  m_ObjectHideFlags: 0",
            "  m_CorrespondingSourceObject: {fileID: 0}",
            "  m_PrefabInstance: {fileID: 0}",
            "  m_PrefabAsset: {fileID: 0}",
            "  m_GameObject: {fileID: 1000}",
            "  serializedVersion: 2",
            "  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}",
            "  m_LocalPosition: {x: 0, y: 0, z: 0}",
            "  m_LocalScale: {x: 1, y: 1, z: 1}",
            "  m_ConstrainProportionsScale: 0",
            "  m_Children: []",
            "  m_Father: {fileID: 0}",
            "  m_LocalEulerAnglesHint: {x: 0, y: 0, z: 0}",
            "",
        ].join("\n"),
    );
    writeFileSync(
        join(root, "Assets", "Scenes", "Main.unity.meta"),
        `fileFormatVersion: 2\nguid: ${sceneGuid}\nDefaultImporter:\n  userData: \n`,
    );

    // Lowered C# simulation in Library/Purr/csharp/ (matches what Unity's PurrCSharp analyzer writes),
    // including a DEBUG-guarded field so debug (Editor Play) and release (Built Players) have distinct IDs.
    writeFileSync(
        join(root, "Library", "Purr", "csharp", "Assembly-CSharp.purr"),
        [
            "singleton MatchBoard",
            "{",
            "    int joined;",
            "    int ticks;",
            "#if DEBUG",
            "    int debugTicks;",
            "#endif",
            "}",
            "",
            "event(PlayerJoined joined) OnPlayerJoined(mut MatchBoard board)",
            "{",
            "    board.joined += 1;",
            "}",
            "",
            "system Advance(mut MatchBoard board)",
            "{",
            "    board.ticks += 1;",
            "#if DEBUG",
            "    board.debugTicks += 1;",
            "#endif",
            "}",
            "",
        ].join("\n"),
    );
    writeFileSync(
        join(root, "Library", "Purr", "csharp", "Assembly-CSharp.identities.json"),
        JSON.stringify({ version: 1, assembly: "Assembly-CSharp", identities: [] }, null, 2) + "\n",
    );
}

try {
    await test("Unity package Editor/PurrServerBuild.cs, .meta and Runtime connect hooks are intact", () => {
        const pkg = join(repo, "unity", "dev.purrnet.cheetah");
        const editorDir = join(pkg, "Editor");
        const serverCs = readFileSync(join(editorDir, "PurrServerBuild.cs"), "utf8");
        const serverMeta = readFileSync(join(editorDir, "PurrServerBuild.cs.meta"), "utf8");

        const guidMatch = serverMeta.match(/^guid:\s*([0-9a-f]{32})\s*$/m);
        assert.ok(guidMatch, "PurrServerBuild.cs.meta has a valid 32-hex GUID");
        const myGuid = guidMatch[1];

        // Ensure GUID does not collide with any other .meta file in Editor/
        for (const entry of readdirSync(editorDir)) {
            if (!entry.endsWith(".meta") || entry === "PurrServerBuild.cs.meta") continue;
            const other = readFileSync(join(editorDir, entry), "utf8");
            assert.ok(!other.includes(myGuid), `GUID ${myGuid} collides with Editor/${entry}`);
        }

        assert.match(serverCs, /"Tools\/PurrNet Cheetah\/Build Dedicated Server\.\.\."/);
        assert.match(serverCs, /public static string BuildArguments\(/);
        assert.match(serverCs, /public static bool Build\(/);
        assert.match(serverCs, /public static void Batch\(/);
        assert.doesNotMatch(serverCs, /\bDebug\.Log\s*\(/, "PurrServerBuild must not emit Debug.Log info spam");

        const runnerCs = readFileSync(join(pkg, "Runtime", "PurrRunner.cs"), "utf8");
        assert.match(runnerCs, /HasConnectArgument\(/);
        assert.match(runnerCs, /FormatConnectArgument\(/);
        assert.match(runnerCs, /waitingNow && kind == PurrRequest\.Connect/);

        const runtimeCs = readFileSync(join(pkg, "Runtime", "CSharp", "PurrCSharpRuntime.cs"), "utf8");
        assert.match(runtimeCs, /runner\.waiting && kind == \(int\)PurrRequest\.Connect/);
    });

    assert.ok(purr && existsSync(purr), `purr executable not found (pass --purr <path>; checked build/purr-install, build/release, build/sanitize)`);

    const project = join(tmp, "UnityProject");
    makeUnityFixture(project);

    const outDir = join(tmp, "out");
    mkdirSync(outDir, { recursive: true });

    let debugServerId = null;
    let releaseServerId = null;
    const debugServerExe = join(outDir, `TestGame-debug-server${exeSuffix}`);
    const releaseServerExe = join(outDir, `TestGame-release-server${exeSuffix}`);

    await test("debug pair: purr unity + purr build --server --embedded-clients share one simulation identity", () => {
        const embedDir = join(project, "Library", "Purr");
        const unityRes = run(purr, ["unity", "Assets", "--assets", "Assets", "-o", embedDir], project);
        assertCleanPurrOutput("purr unity (debug)", unityRes);

        // Exact CLI arguments produced by PurrServerBuild.BuildArguments(debugServerExe, release: false)
        const serverRes = run(
            purr,
            ["build", "Assets", "--assets", "Assets", "--server", "--embedded-clients", "-o", debugServerExe],
            project,
        );
        assertCleanPurrOutput("purr build --server --embedded-clients (debug)", serverRes);

        assert.ok(existsSync(debugServerExe), `debug server executable missing at ${debugServerExe}`);
        const simFile = `${debugServerExe}.simulation`;
        assert.ok(existsSync(simFile), `debug server .simulation missing at ${simFile}`);
        debugServerId = readFileSync(simFile, "utf8").trim();
        assert.match(debugServerId, /^[0-9a-f]{64}$/, `expected 64-hex simulation ID, got: ${debugServerId}`);

        // Verify the Unity client embed library embeds the exact same simulation identity bytes
        const gameLib = findGameLibrary(embedDir);
        const gameBytes = readFileSync(gameLib);
        assert.ok(
            gameBytes.includes(Buffer.from(debugServerId, "ascii")),
            `debug Unity client library (${gameLib}) does not contain debug server simulation ID ${debugServerId}`,
        );
    });

    await test("release pair: purr unity --release + purr build --server --embedded-clients --release share one simulation identity", () => {
        const embedDir = join(project, "Library", "PurrPlayer");
        const unityRes = run(purr, ["unity", "Assets", "--assets", "Assets", "-o", embedDir, "--release"], project);
        assertCleanPurrOutput("purr unity --release", unityRes);

        // Exact CLI arguments produced by PurrServerBuild.BuildArguments(releaseServerExe, release: true)
        const serverRes = run(
            purr,
            ["build", "Assets", "--assets", "Assets", "--server", "--embedded-clients", "--release", "-o", releaseServerExe],
            project,
        );
        assertCleanPurrOutput("purr build --server --embedded-clients --release", serverRes);

        assert.ok(existsSync(releaseServerExe), `release server executable missing at ${releaseServerExe}`);
        const simFile = `${releaseServerExe}.simulation`;
        assert.ok(existsSync(simFile), `release server .simulation missing at ${simFile}`);
        releaseServerId = readFileSync(simFile, "utf8").trim();
        assert.match(releaseServerId, /^[0-9a-f]{64}$/, `expected 64-hex simulation ID, got: ${releaseServerId}`);

        const gameLib = findGameLibrary(embedDir);
        const gameBytes = readFileSync(gameLib);
        assert.ok(
            gameBytes.includes(Buffer.from(releaseServerId, "ascii")),
            `release Unity client library (${gameLib}) does not contain release server simulation ID ${releaseServerId}`,
        );

        assert.notEqual(
            debugServerId,
            releaseServerId,
            "debug (DEBUG defined) and release (--release) server builds must have distinct simulation IDs",
        );
    });

    await test("built Unity dedicated servers run headless under PURR_HIDDEN=1 and listen on UDP", () => {
        const debugPort = 27841;
        const debugRun = run(debugServerExe, ["--udp-only", "--anonymous", "--port", String(debugPort), "--frames", "10"], outDir, 30000);
        assert.equal(debugRun.status, 0, `debug server exited ${debugRun.status}:\n${debugRun.stdout}\n${debugRun.stderr}`);
        assert.match(
            debugRun.stderr || "",
            new RegExp(`dedicated server listening on port ${debugPort}`),
            `debug server stderr missing listening banner:\n${debugRun.stderr}`,
        );

        const releasePort = 27842;
        const releaseRun = run(releaseServerExe, ["--udp-only", "--anonymous", "--port", String(releasePort), "--frames", "10"], outDir, 30000);
        assert.equal(releaseRun.status, 0, `release server exited ${releaseRun.status}:\n${releaseRun.stdout}\n${releaseRun.stderr}`);
        assert.match(
            releaseRun.stderr || "",
            new RegExp(`dedicated server listening on port ${releasePort}`),
            `release server stderr missing listening banner:\n${releaseRun.stderr}`,
        );
    });

    await test("the Linux server built here is the same simulation, and runs on Linux", () => {
        const linuxServer = join(outDir, "linux", "TestGame-server");
        const built = run(
            purr,
            ["build", "Assets", "--assets", "Assets", "--server", "--embedded-clients", "--release", "--linux", "-o", linuxServer],
            project,
        );
        assertCleanPurrOutput("purr build --server --embedded-clients --release --linux", built);
        assert.equal(readFileSync(linuxServer).toString("latin1", 0, 4), "\x7fELF", "the server is a Linux program");
        assert.equal(readFileSync(`${linuxServer}.simulation`, "utf8").trim(), releaseServerId, "players of every system join a Linux server: one simulation");
        const why = noLinux();
        if (why) {
            console.log(`  the Linux server was built and not run: ${why}`);
            return;
        }
        const ran = runOnLinux(linuxServer, ["--udp-only", "--anonymous", "--port", "27843", "--frames", "10"]);
        assert.equal(ran.status, 0, `the Linux server exited ${ran.status}:\n${ran.stdout}\n${ran.stderr}`);
        assert.match(ran.stderr || "", /dedicated server listening on port 27843/);
    });
} finally {
    rmSync(tmp, { recursive: true, force: true });
}

if (!process.exitCode) {
    console.log(`unity dedicated server: ${passed} checks passed`);
}
