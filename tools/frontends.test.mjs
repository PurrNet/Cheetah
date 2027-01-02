import test from "node:test";
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { existsSync, mkdtempSync, mkdirSync, readdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { learn, share } from "../.github/ctest-shard.mjs";
import { checkSettingDefaults, loadFrontends, scaffoldFrontend, validateRegistry } from "./frontends.mjs";
import { checkConformance, checkCTestResults, compareReports, formatReportSummary, parseConformanceLines, planConformanceRuns } from "./conformance.mjs";
import { compareTrajectory } from "../tests/conformance/c05/run_c05.mjs";
import { editorProgram, run } from "../unreal/tests/program.mjs";

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), "..");

function makeTempTree() {
    const dir = mkdtempSync(join(tmpdir(), "purr-frontends-test-"));
    const write = (rel, content) => {
        const full = join(dir, rel);
        mkdirSync(dirname(full), { recursive: true });
        writeFileSync(full, typeof content === "string" ? content : JSON.stringify(content, null, 2) + "\n");
    };

    const { catalog } = loadFrontends(ROOT);
    write("VERSION", "0.0.0\n");
    write("frontends/catalog.json", catalog);

    const makeDoneFeatures = (testRef) => {
        const out = {};
        for (const f of catalog.features) {
            out[f.id] = { status: "done", tests: [testRef] };
        }
        return out;
    };
    const makeDoneConformance = (testRef) => {
        const out = {};
        for (const c of catalog.conformance) {
            out[c.id] = { status: "done", tests: [testRef] };
        }
        return out;
    };

    write("alpha/package.json", { name: "alpha", version: "0.0.0", dependencies: { "@purrnet/core": "0.0.0" } });
    write("alpha/purr.json", { source: "https://purrnet.dev/install/simulation/v{version}/{name}", archives: [] });
    write("alpha/plugin.cfg", '[plugin]\nname="Alpha"\nversion="0.0.0"\n');
    write(
        "alpha/purr.gdextension",
        '[libraries]\nwindows.x86_64 = "res://addons/purr/bin/purr_godot.windows.x86_64.dll"\nlinux.x86_64 = "res://addons/purr/bin/purr_godot.linux.x86_64.so"\n'
    );
    write("alpha/Alpha.uplugin", { FileVersion: 3, Version: 1, VersionName: "0.0.0" });
    write("alpha/alpha.h", "header");
    write("alpha/test.mjs", "console.log('ok');\n");

    const registry = {
        schemaVersion: 1,
        frontends: [
            {
                id: "alpha",
                name: "Alpha",
                language: "AlphaLang",
                root: "alpha",
                diagnosticPrefixes: ["PAL"],
                versionFiles: [
                    { path: "alpha/package.json", format: "json-version", label: "alpha pkg" },
                    { path: "alpha/package.json", format: "json-dep", dependency: "@purrnet/core", label: "alpha dep" },
                    { path: "alpha/plugin.cfg", format: "ini-version", label: "alpha ini" },
                    { path: "alpha/Alpha.uplugin", format: "json-version", key: "VersionName", label: "alpha plugin" }
                ],
                purrJson: "alpha/purr.json",
                nativeLibraries: {
                    gdextension: "alpha/purr.gdextension",
                    binDir: "alpha/bin",
                    files: { "purr_alpha.dll": "alpha/Native/Win64/purr_alpha.dll" },
                    copies: { "alpha/alpha.h": "alpha/Native/Include/alpha.h" }
                },
                features: makeDoneFeatures("alpha/test.mjs"),
                conformance: makeDoneConformance("alpha/test.mjs")
            }
        ]
    };
    write("frontends/registry.json", registry);
    return { dir, write, cleanup: () => rmSync(dir, { recursive: true, force: true }) };
}

test("repository registry and conformance metadata pass validation", () => {
    const res = validateRegistry(ROOT);
    assert.deepEqual(res.errors, []);
    const conf = checkConformance(ROOT);
    assert.deepEqual(conf.errors, []);
});

test("validateRegistry catches missing proofs, version drift, Tier 0 gate, and prefix collisions", () => {
    const { dir, write, cleanup } = makeTempTree();
    try {
        assert.deepEqual(validateRegistry(dir).errors, []);

        // 1. Version mismatch
        write("alpha/package.json", { name: "alpha", version: "0.1.0", dependencies: { "@purrnet/core": "0.0.0" } });
        let res = validateRegistry(dir);
        assert.ok(res.errors.some((e) => e.includes("VERSION says 0.0.0") && e.includes("0.1.0")));
        write("alpha/package.json", { name: "alpha", version: "0.0.0", dependencies: { "@purrnet/core": "0.0.0" } });

        // 2. Tier 0 gate, missing test proof, missing reason on n/a, missing catalog feature
        const regPath = join(dir, "frontends/registry.json");
        const reg = JSON.parse(readFileSync(regPath, "utf8"));
        reg.frontends[0].features["surface-spec"] = { status: "proposed", reason: "Being drafted." };
        reg.frontends[0].features["embed-bridge"] = { status: "done", tests: [] };
        reg.frontends[0].features["scene-authoring"] = { status: "n/a" };
        delete reg.frontends[0].features["demos"];
        reg.frontends.push({
            ...structuredClone(reg.frontends[0]),
            id: "beta",
            name: "Beta",
            diagnosticPrefixes: ["PAL"]
        });
        write("frontends/registry.json", reg);

        res = validateRegistry(dir);
        assert.ok(res.errors.some((e) => e.includes("while Tier 0 'surface-spec' is 'proposed'")));
        assert.ok(res.errors.some((e) => e.includes("'embed-bridge' is 'done' without any tests")));
        assert.ok(res.errors.some((e) => e.includes("'scene-authoring' is 'n/a' and must explain why")));
        assert.ok(res.errors.some((e) => e.includes("missing feature entry 'demos'")));
        assert.ok(res.errors.some((e) => e.includes("diagnostic prefix 'PAL' collides")));
    } finally {
        cleanup();
    }
});

test("a setting has the same default in every engine", () => {
    assert.deepEqual(checkSettingDefaults(ROOT), []);
    const { dir, write, cleanup } = makeTempTree();
    try {
        const files = ["compiler/src/builtins.c", "compiler/unreal/command.c", "godot/addons/purr/build/purr_lower.gd", "unreal/Purr/Source/Purr/Public/PurrSettings.h",
            "unity/dev.purrnet.cheetah/Runtime/PurrRunner.Timeout.cs", "unity/dev.purrnet.cheetah/Runtime/PurrRunner.LateJoin.cs", "unity/dev.purrnet.cheetah/Editor/PurrMatchSettings.cs", "godot/addons/purr/runtime/purr_runner.gd",
            "web/packages/cheetah/src/simulation.ts"];
        for (const file of files) write(file, readFileSync(join(ROOT, file), "utf8"));
        assert.deepEqual(checkSettingDefaults(dir), []);
        write(files[2], readFileSync(join(ROOT, files[2]), "utf8").replace(/DEFAULT_MAX_PLAYERS := \d+/, "DEFAULT_MAX_PLAYERS := 4"));
        write(files[3], "int32 Players = 16;\n");
        const errors = checkSettingDefaults(dir);
        assert.ok(errors.some((e) => e.startsWith(files[2]) && e.includes("'maxPlayers' is 4 unless set, and 16")));
        assert.ok(errors.some((e) => e.startsWith(files[3]) && e.includes("no default found for 'maxPlayers'")));
    } finally {
        cleanup();
    }
});

test("scaffoldFrontend generates a valid Tier 0 frontend that passes --check", () => {
    const { dir, cleanup } = makeTempTree();
    try {
        const out = scaffoldFrontend(dir, {
            id: "unreal",
            name: "Unreal",
            language: "C++",
            prefix: "PUE"
        });
        assert.equal(out.entry.id, "unreal");
        assert.equal(out.entry.features["surface-spec"].status, "proposed");
        assert.equal(out.entry.features["embed-bridge"].status, "todo");
        const res = validateRegistry(dir);
        assert.deepEqual(res.errors, []);
    } finally {
        cleanup();
    }
});

test("conformance parser and hash comparator catch mismatches and failures", () => {
    const stdout = [
        "some build line",
        'PURR_CONFORMANCE {"scenario":"C05_determinism_math","frontend":"unity","pass":true,"ticks":120,"worldHash":"0xDEADBEEF"}',
        'PURR_CONFORMANCE {"scenario":"C05_determinism_math","frontend":"godot","pass":true,"ticks":120,"worldHash":"0xdeadbeef"}',
        "PURR_CONFORMANCE not-json-ignored"
    ].join("\n");

    const parsed = parseConformanceLines(stdout);
    assert.equal(parsed.length, 2);
    const okRes = compareReports(parsed);
    assert.equal(okRes.ok, true);
    assert.equal(okRes.comparisons.length, 1);
    assert.equal(okRes.comparisons[0].match, true);

    const mismatch = compareReports([
        ...parsed,
        { scenario: "C05_determinism_math", frontend: "web", pass: true, ticks: 120, worldHash: "0xCAFEBABE" }
    ]);
    assert.equal(mismatch.ok, false);
    assert.ok(mismatch.failures.some((f) => f.includes("worldHash mismatch")));

    const failed = compareReports([{ scenario: "C01_lifecycle", frontend: "web", pass: false, reason: "destroy leaked" }]);
    assert.equal(failed.ok, false);
    assert.ok(failed.failures.some((f) => f.includes("pass=false")));

    const summary = formatReportSummary(
        [
            { scenario: "C01_lifecycle", frontend: "unity", pass: true },
            { scenario: "C01_lifecycle", frontend: "godot", pass: true },
            { scenario: "C06_refusals_sourcemap", frontend: "web", pass: false }
        ],
        compareReports([]),
        loadFrontends(ROOT).catalog
    );
    assert.match(summary, /C01_lifecycle\s+PASS\s+PASS\s+-/);
    assert.match(summary, /C06_refusals_sourcemap\s+-\s+-\s+FAIL/);
});

test("comparison requires distinct participants at the same tick and rejects empty or malformed evidence", () => {
    const r = { scenario: "C05_determinism_math", frontend: "unity", pass: true, ticks: 120, worldHash: "0xaa" };
    for (const bad of [[], [r], [r, r], [r, { ...r, frontend: "web", ticks: 119 }],
        [r, { ...r, frontend: "web", pass: "true" }], [r, { ...r, frontend: "web", worldHash: "??" }]]) {
        assert.equal(compareReports(bad).ok, false);
    }
    const errors = [];
    parseConformanceLines("1: PURR_CONFORMANCE {broken\nPURR_CONFORMANCE {}", errors);
    assert.equal(errors.length, 2);
    assert.equal(compareTrajectory("web", ["a", "b", "c"], ["a", "b", "c"]), null);
    assert.match(compareTrajectory("web", ["a", "b", "c"], ["a", "d", "c"]), /tick 2/);
});

test("runs reject skipped suites and fail closed when CTest matches a subset", () => {
    const args = [join(ROOT, "tools/conformance.mjs"), "--run", "--frontend", "godot", "--scenario", "C01_lifecycle"];
    const run = spawnSync(process.execPath, args, { encoding: "utf8" });
    assert.equal(run.status, 1);
    assert.match(run.stderr, /no tests executed/);
    assert.equal(spawnSync(process.execPath, [...args, "--dry-run"]).status, 0);
    const passed = "1/1 Test #5: purr_godot_demo ....   Passed    0.23 sec";
    assert.deepEqual(checkCTestResults(passed, ["purr_godot_demo"]), []);
    assert.ok(checkCTestResults(passed, ["purr_godot_lower"]).length);
    assert.ok(checkCTestResults("No tests were found!!!").length);
    assert.ok(checkCTestResults(passed + "\n2/2 Test #6: purr_godot_lower ... ***Skipped 0.01 sec").length);
});

test("tools/release.mjs stamps all registry versionFiles, purr.json, and nativeLibraries atomically", () => {
    const { dir, cleanup } = makeTempTree();
    const dist = mkdtempSync(join(tmpdir(), "purr-release-dist-"));
    try {
        // Missing archives -> must fail and leave VERSION untouched
        let run = spawnSync(process.execPath, [join(ROOT, "tools/release.mjs"), "0.4.0", dist, "--root", dir], {
            encoding: "utf8"
        });
        assert.notEqual(run.status, 0);
        assert.equal(readFileSync(join(dir, "VERSION"), "utf8").trim(), "0.0.0");

        // Provide all 3 archives, but omit one native library -> must still fail atomically
        for (const host of ["windows-x64", "macos-arm64", "linux-x64"]) {
            writeFileSync(join(dist, `purr-${host}.zip`), `zip-${host}`);
        }
        writeFileSync(join(dist, "purr_godot.windows.x86_64.dll"), "win-dll");
        run = spawnSync(process.execPath, [join(ROOT, "tools/release.mjs"), "0.4.0", dist, "--root", dir], {
            encoding: "utf8"
        });
        assert.notEqual(run.status, 0);
        assert.equal(readFileSync(join(dir, "VERSION"), "utf8").trim(), "0.0.0");

        // Provide remaining native library -> must stamp everything cleanly
        writeFileSync(join(dist, "purr_godot.linux.x86_64.so"), "linux-so");
        run = spawnSync(process.execPath, [join(ROOT, "tools/release.mjs"), "0.4.0", dist, "--root", dir], { encoding: "utf8" });
        assert.match(run.stderr, /purr_alpha\.dll is missing/);
        assert.equal(readFileSync(join(dir, "VERSION"), "utf8").trim(), "0.0.0");
        writeFileSync(join(dist, "purr_alpha.dll"), "alpha-dll");
        run = spawnSync(process.execPath, [join(ROOT, "tools/release.mjs"), "0.4.0", dist, "--root", dir], {
            encoding: "utf8"
        });
        assert.equal(run.status, 0, run.stderr);
        assert.equal(readFileSync(join(dir, "VERSION"), "utf8").trim(), "0.4.0");
        const pkg = JSON.parse(readFileSync(join(dir, "alpha/package.json"), "utf8"));
        assert.equal(pkg.version, "0.4.0");
        assert.equal(pkg.dependencies["@purrnet/core"], "0.4.0");
        assert.match(readFileSync(join(dir, "alpha/plugin.cfg"), "utf8"), /version="0\.4\.0"/);
        assert.deepEqual(JSON.parse(readFileSync(join(dir, "alpha/Alpha.uplugin"), "utf8")), { FileVersion: 3, Version: 1, VersionName: "0.4.0" });
        assert.equal(readFileSync(join(dir, "alpha/Native/Win64/purr_alpha.dll"), "utf8"), "alpha-dll");
        assert.equal(readFileSync(join(dir, "alpha/Native/Include/alpha.h"), "utf8"), "header");
        const pj = JSON.parse(readFileSync(join(dir, "alpha/purr.json"), "utf8"));
        assert.equal(pj.archives.length, 3);
        assert.equal(readFileSync(join(dir, "alpha/bin/purr_godot.linux.x86_64.so"), "utf8"), "linux-so");

        // After stamping, validateRegistry still passes (every versionFile matches VERSION 0.4.0!)
        assert.deepEqual(validateRegistry(dir).errors, []);
    } finally {
        cleanup();
        rmSync(dist, { recursive: true, force: true });
    }
});

test("purr.gdextension names the libraries of Android and iOS lib*, as Godot's exports for them take", () => {
    const listed = [...readFileSync(join(ROOT, "godot/addons/purr/purr.gdextension"), "utf8").matchAll(/^(android|ios)[\w.]*\s*=\s*"([^"]+)"/gm)];
    assert.deepEqual([...new Set(listed.map(([, system]) => system))].sort(), ["android", "ios"]);
    for (const [line, , path] of listed) assert.match(path, /\/lib[^/]+$/, line);
});

// A zip of empty files with these names, as cmake -E tar writes one: each file's local header, then the central
// directory and its end record (which is all tools/release.mjs reads)
function zipOf(names) {
    const locals = [], centrals = [];
    let at = 0;
    for (const name of names) {
        const n = Buffer.from(name, "utf8");
        const local = Buffer.alloc(30 + n.length);
        local.writeUInt32LE(0x04034b50, 0);
        local.writeUInt16LE(20, 4);
        local.writeUInt16LE(n.length, 26);
        n.copy(local, 30);
        const central = Buffer.alloc(46 + n.length);
        central.writeUInt32LE(0x02014b50, 0);
        central.writeUInt16LE(20, 4);
        central.writeUInt16LE(20, 6);
        central.writeUInt16LE(n.length, 28);
        central.writeUInt32LE(at, 42);
        n.copy(central, 46);
        locals.push(local);
        centrals.push(central);
        at += local.length;
    }
    const directory = Buffer.concat(centrals);
    const end = Buffer.alloc(22);
    end.writeUInt32LE(0x06054b50, 0);
    end.writeUInt16LE(names.length, 8);
    end.writeUInt16LE(names.length, 10);
    end.writeUInt32LE(directory.length, 12);
    end.writeUInt32LE(at, 16);
    return Buffer.concat([...locals, directory, end]);
}

test("tools/release.mjs refuses an archive without a built frontend's toolchainFiles (Godot C#'s purr-cs)", () => {
    const { dir, cleanup } = makeTempTree();
    const dist = mkdtempSync(join(tmpdir(), "purr-release-dist-"));
    try {
        const registryPath = join(dir, "frontends/registry.json");
        const registry = JSON.parse(readFileSync(registryPath, "utf8"));
        registry.frontends[0].toolchainFiles = ["bin/purr-cs.dll"];
        writeFileSync(registryPath, JSON.stringify(registry, null, 2) + "\n");
        for (const name of ["purr_godot.windows.x86_64.dll", "purr_godot.linux.x86_64.so", "purr_alpha.dll"]) writeFileSync(join(dist, name), "lib");
        const hosts = ["windows-x64", "macos-arm64", "linux-x64"];
        const release = () => spawnSync(process.execPath, [join(ROOT, "tools/release.mjs"), "0.4.0", dist, "--root", dir], { encoding: "utf8" });
        // v0.16.0's archives: purr and purrls only
        for (const host of hosts) writeFileSync(join(dist, `purr-${host}.zip`), zipOf(["VERSION", "bin/purr.exe", "bin/purrls.exe"]));
        let run = release();
        assert.notEqual(run.status, 0);
        assert.match(run.stderr, /purr-windows-x64\.zip has no bin\/purr-cs\.dll, which Alpha builds with: package it again with cmake\/package\.cmake/);
        assert.equal(readFileSync(join(dir, "VERSION"), "utf8").trim(), "0.0.0");
        // One system's archive still without it
        for (const host of hosts) writeFileSync(join(dist, `purr-${host}.zip`), zipOf(["VERSION", "bin/purr", "bin/purr-cs.dll"]));
        writeFileSync(join(dist, "purr-linux-x64.zip"), zipOf(["VERSION", "bin/purr"]));
        run = release();
        assert.match(run.stderr, /purr-linux-x64\.zip has no bin\/purr-cs\.dll/);
        writeFileSync(join(dist, "purr-linux-x64.zip"), "not a zip");
        assert.match(release().stderr, /purr-linux-x64\.zip isn't a zip archive/);
        writeFileSync(join(dist, "purr-linux-x64.zip"), zipOf(["VERSION", "bin/purr", "bin/purr-cs.dll"]));
        run = release();
        assert.equal(run.status, 0, run.stderr);
        assert.equal(readFileSync(join(dir, "VERSION"), "utf8").trim(), "0.4.0");
    } finally {
        cleanup();
        rmSync(dist, { recursive: true, force: true });
    }
});

test("the registry's Godot C# needs purr-cs in every archive, which the packaging builds", () => {
    const { registry } = loadFrontends(ROOT);
    const godotCsharp = registry.frontends.find((fe) => fe.id === "godot-csharp");
    assert.deepEqual(godotCsharp.toolchainFiles, ["bin/purr-cs.dll", "bin/purr-cs-any/purr-cs.dll"]);
    assert.match(readFileSync(join(ROOT, "cmake/package.cmake"), "utf8"), /compiler\/csharp\/Cli\/purr-cs\.csproj/);
});

test("tools/release.mjs --notes keeps a release's notes under GitHub's limit", () => {
    const dir = mkdtempSync(join(tmpdir(), "purr-release-notes-"));
    try {
        const hash = "0123456789abcdef0123456789abcdef01234567";
        const change = (i, text) => `* change ${i} ${text} ([${hash.slice(0, 7)}](https://github.com/PurrNet/Cheetah/commit/${hash}))`;
        const write = (count, text) => {
            const notes = "# notes\n\n" + Array.from({ length: count }, (_, i) => change(i, text)).join("\n");
            const run = spawnSync(process.execPath, [join(ROOT, "tools/release.mjs"), "--notes", join(dir, "notes.md")],
                { input: JSON.stringify(notes), encoding: "utf8" });
            assert.equal(run.status, 0, run.stderr);
            const written = readFileSync(join(dir, "notes.md"), "utf8");
            assert.ok(Buffer.byteLength(written) < 125000);
            return { notes, written };
        };
        const few = write(3, "é `$(x)`");
        assert.equal(few.written, few.notes + "\n");
        const many = write(1200, "x".repeat(60)).written;
        assert.ok(many.includes("change 1199 ") && many.includes(" (0123456)") && !many.includes("/commit/"));
        const more = write(1200, "x".repeat(80)).written;
        assert.ok(more.includes("change 1199 ") && !more.includes("0123456"));
        const most = write(1200, "é".repeat(200)).written;
        assert.ok(most.startsWith("# notes\n\n* change 0 ") && /\n\* and more: .*\n$/.test(most));
    } finally {
        rmSync(dir, { recursive: true, force: true });
    }
});

test("tools/release.mjs --targets and .github/validate-plan.mjs read from registry.json", () => {
    const targetsRun = spawnSync(process.execPath, [join(ROOT, "tools/release.mjs"), "--targets", "--json"], {
        encoding: "utf8"
    });
    assert.equal(targetsRun.status, 0, targetsRun.stderr);
    const targets = JSON.parse(targetsRun.stdout);
    assert.deepEqual(targets.map((t) => t.id), ["unity", "godot", "web", "unreal"]);
    assert.equal(targets[0].repo, "PurrNet/Cheetah-Unity");
    assert.equal(targets[1].repo, "PurrNet/Cheetah-Godot");
    assert.equal(targets[2].repo, "PurrNet/Cheetah-Web");
    assert.equal(targets[3].repo, "PurrNet/Cheetah-Unreal");
    assert.equal(targets[3].secret, "UNREAL_REPOSITORY_KEY");
    const workflow = readFileSync(join(ROOT, ".github/workflows/release.yml"), "utf8");
    for (const { secret } of targets) {
        const binding = secret + ": ${{ secrets." + secret + " }}";
        assert.equal(workflow.split(binding).length - 1, 2, `${secret} is available for the dry run and publish`);
    }

    const planRun = spawnSync(process.execPath, [join(ROOT, ".github/validate-plan.mjs")], {
        cwd: ROOT,
        env: { ...process.env, SYSTEMS: "windows+linux", SUITES: "native web mingw tsan godot unreal unity web-packages", SHARDS: "3", EDITORS: "" },
        encoding: "utf8"
    });
    assert.equal(planRun.status, 0, planRun.stderr);
    assert.match(planRun.stdout, /^godot=yes$/m);
    assert.match(planRun.stdout, /^unreal=yes$/m);
    assert.match(planRun.stdout, /^unreal_editor=no$/m);
    assert.match(planRun.stdout, /^unreal_linux=no$/m);
    assert.match(planRun.stdout, /^web_packages=yes$/m);
    const plan = Object.fromEntries(planRun.stdout.trim().split(/\r?\n/).map((line) => [line.slice(0, line.indexOf("=")), line.slice(line.indexOf("=") + 1)]));
    const machines = JSON.parse(plan.frontends).include;
    assert.deepEqual(machines.map((m) => m.part + (m.part === "godot" ? ` ${m.godot} ` : "") + (m.shard ?? "")), ["conformance", "godot 4.7.2 1", "godot 4.7.2 2", "godot 4.7.2 3",
        "godot 4.5.2 1", "godot 4.5.2 2", "godot 4.8 1", "godot 4.8 2", "unreal1", "unreal2", "unreal3"]);
    // The oldest Godot that Validate runs is the one the addon says it needs
    const oldest = readFileSync(join(ROOT, "godot/addons/purr/purr.gdextension"), "utf8").match(/compatibility_minimum = "([\d.]+)"/)[1];
    assert.ok(machines.some((m) => m.godot?.startsWith(`${oldest}.`)), `Validate has no machine with Godot ${oldest}`);
    assert.deepEqual(JSON.parse(plan.unity).include.filter((m) => m.project === "Identities" && m.editor === plan.editor).map((m) => m.part), ["1/2", "2/2"]);

    // game-ci has images of Unity's releases alone: a beta runs in a release's
    const unity = JSON.parse(planRun.stdout.match(/^unity=(.*)$/m)[1]).include;
    assert.ok(unity.some((u) => u.editor.startsWith("7000.")), "Unity 7 is one of the editors");
    for (const u of unity) {
        assert.match(u.image, /^\d+\.\d+\.\d+f\d+$/);
        if (/f\d+$/.test(u.editor)) assert.equal(u.image, u.editor);
    }

    const winOnly = spawnSync(process.execPath, [join(ROOT, ".github/validate-plan.mjs")], {
        cwd: ROOT,
        env: { ...process.env, SYSTEMS: "windows", SUITES: "unreal web-packages", SHARDS: "1", EDITORS: "" },
        encoding: "utf8"
    });
    assert.equal(winOnly.status, 0, winOnly.stderr);
    assert.match(winOnly.stdout, /^web_packages=no$/m);
    assert.match(winOnly.stdout, /^godot=no$/m);
    assert.match(winOnly.stdout, /^unreal=yes$/m);

    const editor = spawnSync(process.execPath, [join(ROOT, ".github/validate-plan.mjs")], {
        cwd: ROOT,
        env: { ...process.env, SYSTEMS: "linux", SUITES: "unreal unreal-editor", SHARDS: "1", EDITORS: "" },
        encoding: "utf8"
    });
    assert.equal(editor.status, 0, editor.stderr);
    assert.match(editor.stdout, /^unreal=no$/m);
    assert.match(editor.stdout, /^unreal_editor=yes$/m);
});

test("Validate's machines share a suite's tests: each test once, the long ones apart", () => {
    const tests = [["a", 100], ["b", 90], ["c", 10], ["d", 5], ["e", 0.5], ["new", 0.5]].map(([name, cost]) => ({ name, cost }));
    const shares = [1, 2, 3].map((shard) => share(tests, shard, 3));
    assert.deepEqual(shares.flat().sort(), tests.map((t) => t.name).sort());
    assert.deepEqual(shares.map((s) => s[0]), ["a", "b", "c"]);
    assert.deepEqual([1, 2, 3].map((shard) => share([...tests].reverse(), shard, 3)), shares);
    assert.deepEqual(share(tests.slice(0, 1), 2, 3), []);
    // A program's tests go together; one that most tests name keeps none together
    const programs = { a: ["x"], b: ["y"], c: ["y", "z"], d: ["z"] };
    const together = [1, 2, 3].map((shard) => share(tests.map((t) => ({ ...t, programs: programs[t.name] })), shard, 3));
    assert.deepEqual(together.flat().sort(), tests.map((t) => t.name).sort());
    assert.equal(together.filter((names) => ["b", "c", "d"].some((name) => names.includes(name))).length, 1);
    const many = Array.from({ length: 12 }, (_, i) => ({ name: "t" + i, cost: 1, programs: ["purrc"] }));
    assert.deepEqual([1, 2, 3].map((shard) => share(many, shard, 3).length), [4, 4, 4]);
    assert.deepEqual(learn("12Z  2/12 Test  #4: slow ......   Passed   12.61 sec\n12Z  3/12 Test #5: off ...***Skipped   0.20 sec\n"), { slow: 13 });
});

test("Linux Unreal trials are explicit and a full run includes the smoke tests on one machine", () => {
    const modes = [["unreal-linux-smoke", "smoke"], ["unreal-linux", "editor"], ["unreal-linux-smoke unreal-linux", "editor"]];
    for (const [suites, mode] of modes) {
        const plan = spawnSync(process.execPath, [join(ROOT, ".github/validate-plan.mjs")], {
            cwd: ROOT, encoding: "utf8", env: { ...process.env, SUITES: suites, SYSTEMS: "windows+linux", EDITORS: "" }
        });
        assert.equal(plan.status, 0, plan.stderr);
        const values = Object.fromEntries(plan.stdout.trim().split(/\r?\n/).map(line => line.split("=")));
        assert.equal(values.unreal_linux, mode);
        for (const key of ["suites", "unreal_editor", "unreal", "godot", "web_packages"]) assert.equal(values[key], "no");
    }
    assert.equal(editorProgram("Engine", "Linux"), join("Engine", "Binaries", "Linux", "UnrealEditor"));
    assert.equal(editorProgram("Engine", "Win64"), join("Engine", "Binaries", "Win64", "UnrealEditor-Cmd.exe"));
});

test("release repositories install the plugin alone and the optional Arenas carry that same plugin", () => {
    const into = mkdtempSync(join(tmpdir(), "purr-lay-"));
    try {
        const lay = (id, sample = false) => {
            const dir = join(into, sample ? id + "-arena" : id);
            const run = spawnSync(process.execPath, [join(ROOT, "tools/release.mjs"), sample ? "--lay-sample" : "--lay", id, dir], { encoding: "utf8" });
            assert.equal(run.status, 0, run.stderr);
            return dir;
        };
        const workflow = readFileSync(join(ROOT, ".github/workflows/release.yml"), "utf8");
        for (const id of ["godot", "unreal"]) {
            const repo = lay(id), sample = lay(id, true);
            const readme = readFileSync(join(repo, "README.md"), "utf8");
            assert.ok(readme.startsWith(`# PurrNet Cheetah for ${id === "godot" ? "Godot" : "Unreal"}`));
            const zip = `purr-${id}-arena.zip`;
            assert.ok(readme.includes(`/download/${zip}`) && workflow.includes(`dist/${zip}`));
            for (const [, link] of readme.matchAll(/\]\(([^)#:]+)(?:#[^)]*)?\)/g))
                assert.ok(existsSync(join(repo, link)), `the README's ${link} is there`);
            const godot = id === "godot";
            const plugin = godot ? "addons/purr" : ".", installed = godot ? "addons/purr" : "Plugins/Purr";
            for (const file of ["purr.json", godot ? "plugin.cfg" : "Purr.uplugin"])
                assert.deepEqual(readFileSync(join(repo, plugin, file)), readFileSync(join(sample, installed, file)));
            for (const file of godot ? ["project.godot", "arena.tscn"] : ["PurrArena.uproject", "Content/Arena.umap", "Source/PurrArena/Hero.cpp"]) {
                assert.ok(!existsSync(join(repo, file)), `${file} isn't part of the plugin`);
                assert.ok(existsSync(join(sample, file)), `${file} is in the sample`);
            }
        }
        // The Cheetah panel's link to a PurrNet project is addons/purrnet's: without it a game can't be linked
        for (const dir of ["godot", "godot-arena"]) {
            assert.deepEqual(readdirSync(join(into, dir, "addons")).sort(), ["purr", "purrnet"]);
            assert.ok(existsSync(join(into, dir, "addons/purrnet/purrnet_link_row.gd")), `${dir} can link a project`);
        }
        assert.deepEqual(readdirSync(join(into, "godot")).sort(), [".gitattributes", "LICENSE", "README.md", "addons"]);
        const unreal = join(into, "unreal");
        assert.ok(!existsSync(join(unreal, "Plugins")));
        assert.deepEqual(readdirSync(join(into, "unreal-arena/Plugins")), ["Purr"]);
        assert.match(readFileSync(join(unreal, ".gitignore"), "utf8"), /^Intermediate\/$/m);
        assert.ok(existsSync(join(lay("unity"), "package.json")));
        assert.ok(!existsSync(join(into, "unity/.gitignore")));
        const web = lay("web");
        for (const file of ["README.md", ".github/workflows/publish.yml", "packages/cheetah/package.json"])
            assert.ok(existsSync(join(web, file)), file);
        assert.throws(() => lay("nothing"), /released frontend/);
        assert.throws(() => lay("unity", true), /no separate sample/);
    } finally {
        rmSync(into, { recursive: true, force: true });
    }
});

test("planConformanceRuns deduplicates shared C05 and web umbrella scripts and skips unconfigured Unity runs", () => {
    const { registry } = loadFrontends(ROOT);
    const plan = planConformanceRuns(ROOT, registry, {
        ctestPreset: "release",
        purr: join(ROOT, "build/purr-install/bin/purr"),
        purrc: join(ROOT, "build/release/bin/purrc"),
        dotnet: true,
    });
    const c05Runs = plan.filter((p) => p.label.includes("tests/conformance/c05/run_c05.mjs"));
    assert.equal(c05Runs.length, 1, "C05 cross-frontend runner should execute once across all frontends");
    assert.ok(c05Runs[0].args.includes("--compare"));
    assert.ok(c05Runs[0].args.includes("--purr"));
    assert.ok(c05Runs[0].args.includes("--purrc"));
    assert.ok(c05Runs[0].args.includes("--dotnet"));

    const webRuns = plan.filter((p) => p.label.startsWith("web ") && p.kind === "node");
    assert.ok(webRuns.some((p) => p.label.includes("web/tests/run.mjs")));
    assert.ok(!webRuns.some((p) => p.label.includes("web/tests/arena.mjs")), "web sub-scripts covered by web/tests/run.mjs must not run twice");

    const unityRun = plan.find((p) => p.label === "unity unity/tests/run.mjs");
    assert.equal(unityRun?.kind, "skipped", "unity/tests/run.mjs must skip cleanly without --unity-editor/--purrnet/--work");
    const unityInstall = plan.find((p) => p.label === "unity unity/tests/install.mjs");
    assert.equal(unityInstall?.kind, "skipped", "unity/tests/install.mjs must skip cleanly without --unity-editor/--work");

    // Targeted scenario filter for web should run specific script instead of umbrella web/tests/run.mjs
    const webC01 = planConformanceRuns(ROOT, registry, {
        frontend: "web",
        scenario: "C01_lifecycle",
        purr: join(ROOT, "build/purr-install/bin/purr"),
    });
    assert.ok(webC01.some((p) => p.label.includes("web/tests/typescript.mjs")));
    assert.ok(!webC01.some((p) => p.label.includes("web/tests/run.mjs")));

    const unity = planConformanceRuns(ROOT, registry, {
        frontend: "unity", ctestPreset: "sanitize", unityEditor: "editor", purr: "purr", purrnet: "package", work: "work",
    });
    for (const project of ["unity/Physics", "unity/Physics2D"]) {
        assert.ok(unity.some(p => p.args?.includes("--project") && p.args.includes(join(ROOT, project))));
    }
    for (const test of ["demo", "transports"]) {
        assert.ok(unity.some(p => p.args?.includes(join(ROOT, "unity/tests/" + test + ".mjs"))));
    }
    assert.ok(unity.every(p => p.kind !== "skipped"));
});

test("a program of Unreal's is run again where its build tool lost its race, and not once it has said its checks", async () => {
    const folder = mkdtempSync(join(tmpdir(), "purr-unreal-run-")), log = join(folder, "run.log"), times = join(folder, "times.txt");
    const runs = async (says) => {
        writeFileSync(times, "");
        const code = await run("a program", process.execPath, ["-e", `fs.appendFileSync(process.argv[1], "x"); console.log(process.argv[2]); process.exit(1)`, times, says], log, 60);
        assert.equal(code, 1);
        return readFileSync(times, "utf8").length;
    };
    try {
        assert.equal(await runs("error: something else"), 1);
        assert.equal(await runs("at Log.BackupLogFile(FileReference)"), 10);
        // Two editors start at once: the build tool each asks loses the race, and they go on to their checks
        assert.equal(await runs("at Log.BackupLogFile(FileReference)\nPURR_TEST PASSED"), 1);
    } finally {
        rmSync(folder, { recursive: true, force: true });
    }
});
