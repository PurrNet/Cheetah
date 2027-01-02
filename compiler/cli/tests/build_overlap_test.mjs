// Controlled process barriers prove overlap without speed/timing assertions.
import { spawn } from "node:child_process";
import { cpSync, existsSync, mkdirSync, mkdtempSync, opendirSync, readFileSync, readdirSync, rmSync, statSync, watch, writeFileSync } from "node:fs";
import { createServer } from "node:http";
import { delimiter, dirname, join, resolve } from "node:path";
import assert from "node:assert/strict";

const [purr, compiler, work, schemaLibrary, sampleSchema] = process.argv.slice(2).map(path => resolve(path));
mkdirSync(work, { recursive: true });
const root = mkdtempSync(join(work, "case-"));
const installation = join(root, "installation"), bin = join(installation, "bin");
const tools = join(root, "tools", "bin");
mkdirSync(bin, { recursive: true });
mkdirSync(tools, { recursive: true });
const suffix = process.platform === "win32" ? ".exe" : "";
const embedLibrary = process.platform === "win32" ? "purr_embed.dll" : process.platform === "darwin" ? "libpurr_embed.dylib" : "libpurr_embed.so";
cpSync(purr, join(bin, `purr${suffix}`));
cpSync(compiler, join(tools, `clang${suffix}`));
for (const original of new Set([dirname(purr), dirname(compiler)])) {
    for (const name of readdirSync(original).filter(name => name.endsWith(".dll"))) {
        cpSync(join(original, name), join(bin, name));
        cpSync(join(original, name), join(tools, name));
    }
}
function put(path, text) { mkdirSync(dirname(path), { recursive: true }); writeFileSync(path, text); }
put(join(installation, "include", "purr", "run.h"), "// fixture\n");
put(join(installation, "include", "purr", "embed.h"), "// fixture\n");
put(join(installation, "mingw", "libclang_rt.builtins-x86_64.a"), "fixture");
put(join(installation, "lib", "native", "libpurr_platform.a"), "!<arch>\n");
const env = { ...process.env, PURR_HIDDEN: "1",
    LLVM_ROOT: dirname(tools), PATH: `${tools}${delimiter}${bin}${delimiter}${process.env.PATH}` };

function run(args, extra = {}) {
    const child = spawn(join(bin, `purr${suffix}`), args, { env: { ...env, ...extra }, windowsHide: true });
    let said = "";
    child.stdout.on("data", data => said += data);
    child.stderr.on("data", data => said += data);
    // Limits for a run or a file that never comes, each ended by what it waits for: on a loaded machine a build
    // here has taken 30 s, and the file a serial build writes as it reaches the engine came after 6 s
    const timer = setTimeout(() => child.kill(), 120000);
    return new Promise((accept, reject) => {
        child.on("error", reject);
        child.on("close", code => { clearTimeout(timer); accept({ code, said }); });
    });
}
function waitFile(path) {
    if (existsSync(path)) return Promise.resolve();
    return new Promise((accept, reject) => {
        let finished = false;
        const watcher = watch(dirname(path), () => { if (existsSync(path)) done(); });
        const poll = setInterval(() => { if (existsSync(path)) done(); }, 100); // ...should the watcher miss it
        const timer = setTimeout(() => done(new Error(`waiting for ${path}`)), 60000);
        function done(error) {
            if (finished) return;
            finished = true;
            clearTimeout(timer);
            clearInterval(poll);
            watcher.close();
            error ? reject(error) : accept();
        }
        if (existsSync(path)) done();
    });
}

let active;
const server = createServer(async (_request, response) => {
    try {
        active.requested = true;
        if (active.onRequest) {
            await active.onRequest();
        } else {
            const engine = join(active.events, active.early);
            if (active.jobs > 1) await waitFile(engine);
            else assert(!existsSync(engine), "one worker leaves generation serial");
        }
        response.end("asset contents");
    } catch (error) {
        active.error = error;
        response.writeHead(500).end("barrier failed");
    }
});
try {
    const version = await run(["--version"]);
    assert.equal(version.code, 0, version.said);
    put(join(installation, "VERSION"), /^purr (\S+)/m.exec(version.said)[1]);
    await new Promise(accept => server.listen(0, "127.0.0.1", accept));
    const source = `asset string rules = "http://127.0.0.1:${server.address().port}/rules";\nscene Main { }\n`
        + "singleton State { int value; }\nsystem Tick(mut State state) { state.value = rules.length; }\n";
    put(join(installation, "src", "engine", "engine.c"), "// independent engine source\n");
    for (const name of ["serial", "overlap", "host", "generation-failure", "compile-failure", "package-failure", "engine-order", "engine-order-reversed"]) {
        const game = join(root, name), events = join(root, `${name}-events`), gate = join(events, "release");
        mkdirSync(events);
        put(join(game, "game.purr"), source + (name === "generation-failure" ? "system Broken() { Missing(); }\n" : ""));
        if (name === "package-failure") put(join(game, "purr.packages"), "./missing\n");
        const orderCase = name.startsWith("engine-order");
        let firstEngine = "engine.c", earlyEngine = "engine.c";
        if (orderCase) {
            const folder = join(installation, "src", "engine");
            if (name === "engine-order-reversed") {
                rmSync(join(folder, "engine.c"));
                rmSync(join(folder, "zlast.c"));
                put(join(folder, "zlast.c"), "// created first\n");
                put(join(folder, "engine.c"), "// created second\n");
            } else put(join(folder, "zlast.c"), "// another engine source\n");
            // folder_find uses raw directory order. readdirSync sorts names;
            // opendirSync preserves the same enumeration as the compiler.
            const directory = opendirSync(folder), ordered = [];
            try {
                for (let entry; (entry = directory.readSync());) {
                    if (entry.isFile() && entry.name.endsWith(".c")) ordered.push(entry.name);
                }
            } finally { directory.closeSync(); }
            assert.equal(ordered.length, 2);
            [firstEngine, earlyEngine] = ordered;
            put(join(folder, earlyEngine), "// large source\n".repeat(500));
        }
        active = { events, jobs: name === "serial" ? 1 : 2, requested: false,
            early: earlyEngine };
        const compiling = run([name === "host" ? "run" : "build", game], {
            PURR_JOBS: String(active.jobs), PURR_TEST_BUILD_EVENTS: events, PURR_TEST_BUILD_GATE: gate,
            PURR_TEST_BUILD_FAIL: name === "compile-failure" || orderCase ? "engine.c zlast.c game.c" : "",
            PURR_TEST_BUILD_GATE_SOURCE: active.early,
            // Only the inert GUI fixture runs here; it loads no generated code,
            // opens no window/device, and immediately exits. Real games stay hidden.
            PURR_HIDDEN: name === "host" ? "0" : "1",
        });
        try {
            if (!["generation-failure", "package-failure"].includes(name)) {
                await waitFile(join(events, name === "host" ? "host.c" : active.jobs > 1 ? "game.c" : "engine.c"));
                put(gate, "go");
            }
        } catch (error) {
            put(gate, "unblock fixture on test failure");
            const result = await compiling;
            throw new Error(`${name}: ${error.message}\n${result.said}`);
        }
        const result = await compiling;
        assert(!active.error, active.error?.stack);
        if (name === "generation-failure") {
            assert.equal(result.code, 1, result.said);
            assert.match(result.said, /Missing/);
            assert(!existsSync(join(game, ".purr", "native-debug", "engine", "stamp")));
            const pid = Number(readFileSync(join(events, "engine.c"), "utf8"));
            assert.throws(() => process.kill(pid, 0), "failed generation must reap its speculative compiler");
            assert(!existsSync(join(events, "game.c")), "no C from failed generation may start");
            put(join(game, "game.purr"), source);
            put(gate, "repair");
            const repaired = await run(["build", game], { PURR_JOBS: "2", PURR_TEST_BUILD_EVENTS: events, PURR_TEST_BUILD_GATE: gate });
            assert.equal(repaired.code, 0, repaired.said);
            assert(existsSync(join(game, ".purr", "native-debug", "engine", "stamp")), "repair completes engine stamp");
        } else if (name === "compile-failure" || orderCase) {
            assert.equal(result.code, 1, result.said);
            assert(result.said.includes(`fixture compile error: ${firstEngine}`), result.said);
            assert(!result.said.includes("fixture compile error: game.c"), "diagnostics retain source order");
            if (orderCase) assert(!result.said.includes(`fixture compile error: ${earlyEngine}`), "earlier unstarted engines still have their turn");
            assert(!existsSync(join(game, ".purr", "native-debug", "engine", "stamp")));
        } else if (name === "package-failure") {
            assert.equal(result.code, 1, result.said);
            assert.equal(readdirSync(events).length, 0, "resolve packages before starting compilers");
        } else {
            assert.equal(result.code, 0, result.said);
            const engineCache = name === "host" && !["win32", "darwin"].includes(process.platform) ? "engine-pic" : "engine";
            const engine = join(game, ".purr", "native-debug", engineCache, "engine.c.o");
            const before = statSync(engine, { bigint: true }).mtimeNs;
            const again = await run([name === "host" ? "run" : "build", game], {
                PURR_JOBS: String(active.jobs), PURR_TEST_BUILD_EVENTS: events, PURR_TEST_BUILD_GATE: gate,
                PURR_HIDDEN: name === "host" ? "0" : "1",
            });
            assert.equal(again.code, 0, again.said);
            assert.equal(statSync(engine, { bigint: true }).mtimeNs, before, "reuse completed engine objects");
            assert(!again.said.includes("purr: compiled ["), `unchanged rerun compiles nothing:\n${again.said}`);
        }
        if (name !== "package-failure") assert(active.requested, `${name}: asset barrier wasn't exercised`);
        console.log(`  ${name} passed`);
    }

    // Controlled regression cases for overlapped Unity builds (engine + embed_host + independent package C),
    // continuous background pumping, canonical diagnostic ordering, failed-generation cleanup, and --server safety.
    const engineFolder = join(installation, "src", "engine");
    rmSync(engineFolder, { recursive: true, force: true });
    put(join(engineFolder, "engine.c"), "// engine source\n".repeat(400));
    put(join(engineFolder, "extra.c"), "// extra engine source\n".repeat(100));

    function makePkgGame(dir, extraPurr = "") {
        put(join(dir, "purr.packages"), "./pkg\n");
        put(join(dir, "pkg", "purr.packages"), "package Pkg\n");
        put(join(dir, "pkg", "pkg.purr"), "namespace Pkg; int Value() { return 1; }\ncomponent Counted { int n; }\nsystem Count(mut Counted c) { c.n += 1; }\n");
        put(join(dir, "pkg", "wrap.c"), "#include \"heavy.inl\"\nint pkg_wrap(void) { return 1; }\n");
        put(join(dir, "pkg", "heavy.inl"), "// heavy implementation\n".repeat(300));
        put(join(dir, "pkg", "pkg.c"), "int pkg_small(void) { return 2; }\n");
        put(join(dir, "game.purr"), source + extraPurr);
    }

    // 1. unity-overlap: PURR_JOBS=2 (1 pump worker) proves continuous background pumping across
    // engine + embed_host + package C while generation is blocked on the HTTP barrier.
    {
        const game = join(root, "unity-overlap"), out = join(root, "unity-overlap-out");
        const events = join(root, "unity-overlap-events"), gate = join(events, "release");
        mkdirSync(events);
        makePkgGame(game);
        active = {
            events, jobs: 2, requested: false,
            onRequest: async () => {
                // With 1 background pump worker and 5 independent files (engine.c, extra.c, wrap.c, embed_host.c, pkg.c),
                // pkg.c (smallest) can only start after the pump reaps and refills earlier files during generation.
                await waitFile(join(events, "engine.c"));
                await waitFile(join(events, "extra.c"));
                await waitFile(join(events, "wrap.c"));
                await waitFile(join(events, "embed_host.c"));
                await waitFile(join(events, "pkg.c"));
            },
        };
        const compiling = run(["unity", game, "-o", out], {
            PURR_JOBS: "2", PURR_TEST_BUILD_EVENTS: events, PURR_TEST_BUILD_GATE: gate,
            PURR_TEST_BUILD_GATE_SOURCE: "pkg.c",
            PURR_TEST_BUILD_LIBRARY: schemaLibrary, PURR_TEST_UNITY_SCHEMA: sampleSchema,
        });
        try {
            await waitFile(join(events, "game.c"));
            put(gate, "go");
        } catch (error) {
            put(gate, "unblock");
            const result = await compiling;
            throw new Error(`unity-overlap: ${error.message}\n${result.said}`);
        }
        const result = await compiling;
        assert(!active.error, active.error?.stack);
        assert(active.requested, "unity-overlap: asset barrier wasn't exercised");
        assert.equal(result.code, 0, result.said);
        const embedPath = join(out, embedLibrary);
        assert(existsSync(embedPath), "unity-overlap: purr_embed was linked");
        assert(existsSync(join(out, "purr_embed.stamp")), "unity-overlap: purr_embed.stamp was written");
        const embedMtime = statSync(embedPath, { bigint: true }).mtimeNs;
        for (const f of readdirSync(events)) rmSync(join(events, f), { force: true });
        // URL assets always re-check their source on rerun, so release the HTTP barrier immediately;
        // every compiled object (engine, embed_host, package C, generated C) and purr_embed must be reused.
        active = { events, jobs: 2, requested: false, onRequest: async () => {} };
        const again = await run(["unity", game, "-o", out], {
            PURR_JOBS: "2", PURR_TEST_BUILD_EVENTS: events,
            PURR_TEST_BUILD_LIBRARY: schemaLibrary, PURR_TEST_UNITY_SCHEMA: sampleSchema,
        });
        assert.equal(again.code, 0, again.said);
        assert.equal(readdirSync(events).length, 0, "unity-overlap: cached rerun compiles nothing");
        assert.equal(statSync(embedPath, { bigint: true }).mtimeNs, embedMtime, "unity-overlap: cached rerun keeps purr_embed");
        // A host link failure must still be collected after the game link, and
        // must never leave a successful host stamp behind.
        rmSync(join(out, "purr_embed.stamp"));
        rmSync(embedPath);
        const failed = await run(["unity", game, "-o", out], {
            PURR_JOBS: "2", PURR_TEST_BUILD_EVENTS: events, PURR_TEST_FAIL_EMBED_LINK: "1",
            PURR_TEST_BUILD_LIBRARY: schemaLibrary, PURR_TEST_UNITY_SCHEMA: sampleSchema,
        });
        assert.equal(failed.code, 1, failed.said);
        assert.match(failed.said, /fixture host link failed/);
        assert(!existsSync(join(out, "purr_embed.stamp")));
        assert(!existsSync(embedPath));
        console.log("  unity-overlap passed");
    }

    // 2. unity-serial: PURR_JOBS=1 starts zero compilers during generation. A package's code is in files of its own, which
    // an edit of the game's doesn't compile again: sharing one with a script, box3d.purr was compiled at each edit of it.
    {
        const game = join(root, "unity-serial"), out = join(root, "unity-serial-out");
        const events = join(root, "unity-serial-events");
        mkdirSync(events);
        const own = by => `component Own { int n; }\nsystem Mine(mut Own o) { o.n += ${by}; }\n`;
        makePkgGame(game, own(1));
        active = {
            events, jobs: 1, requested: false,
            onRequest: async () => {
                assert.deepEqual(readdirSync(events), [], "PURR_JOBS=1 leaves Unity generation strictly serial");
            },
        };
        const serial = { PURR_JOBS: "1", PURR_TEST_BUILD_EVENTS: events, PURR_TEST_BUILD_REQUIRE_VARIABLES: "1",
            PURR_TEST_BUILD_LIBRARY: schemaLibrary, PURR_TEST_UNITY_SCHEMA: sampleSchema };
        const result = await run(["unity", game, "-o", out], serial);
        assert(!active.error, active.error?.stack);
        assert(active.requested, "unity-serial: asset barrier wasn't exercised");
        assert.equal(result.code, 0, result.said); // (14: a file whose debug info isn't what it should have)
        for (const name of [/_plumbing_code\d+\.c$/, /_plumbing\.c$/]) {
            assert(readdirSync(events).some(file => name.test(file)), `unity-serial: a ${name} was compiled`);
        }
        assert(existsSync(join(out, embedLibrary)), "unity-serial: purr_embed was linked");
        const of = name => readdirSync(events).filter(file => /^game.*\.c$/.test(file) && new RegExp(`^[^;\\n]*${name}\\([^;{]*\\)\\s*\\{`, "m")
            .test(readFileSync(join(out, "gen", file), "utf8").replace(/^#line .*\r?\n/gm, "")));
        const counts = of("purr_system_Pkg_Count"), mine = of("purr_system_Mine");
        assert(counts.length === 1 && /^game_plumbing_package\d+\.c$/.test(counts[0]), `unity-serial: a package's code: ${counts}`);
        assert(mine.length === 1 && /^game_plumbing_code\d+\.c$/.test(mine[0]), `unity-serial: the game's own: ${mine}`);
        for (const file of readdirSync(events)) rmSync(join(events, file));
        active.onRequest = async () => {};
        put(join(game, "game.purr"), source + own(2));
        const edited = await run(["unity", game, "-o", out], serial);
        assert.equal(edited.code, 0, edited.said);
        const again = readdirSync(events);
        assert(again.includes(mine[0]) && !again.includes(counts[0]), `unity-serial: an edit of the game's code compiles ${again}`);
        console.log("  unity-serial passed");
    }

    // 3. unity-generation-failure: failed generation reaps speculative compilers, leaves no engine stamp or purr_embed, and repairs cleanly.
    {
        const game = join(root, "unity-gen-fail"), out = join(root, "unity-gen-fail-out");
        const events = join(root, "unity-gen-fail-events"), gate = join(events, "release");
        mkdirSync(events);
        makePkgGame(game, "system Broken() { Missing(); }\n");
        active = {
            events, jobs: 3, requested: false,
            onRequest: async () => {
                await waitFile(join(events, "engine.c"));
            },
        };
        const result = await run(["unity", game, "-o", out], {
            PURR_JOBS: "3", PURR_TEST_BUILD_EVENTS: events, PURR_TEST_BUILD_GATE: gate,
            PURR_TEST_BUILD_GATE_SOURCE: "engine.c",
            PURR_TEST_BUILD_LIBRARY: schemaLibrary, PURR_TEST_UNITY_SCHEMA: sampleSchema,
        });
        assert(!active.error, active.error?.stack);
        assert(active.requested, "unity-generation-failure: asset barrier wasn't exercised");
        assert.equal(result.code, 1, result.said);
        assert.match(result.said, /Missing/);
        const pid = Number(readFileSync(join(events, "engine.c"), "utf8"));
        assert.throws(() => process.kill(pid, 0), "unity-generation-failure: speculative compiler must be reaped");
        const engineCache = ["win32", "darwin"].includes(process.platform) ? "engine" : "engine-pic"; // A library's, on Linux
        assert(!existsSync(join(game, ".purr", "native-debug", engineCache, "stamp")), "no engine stamp on failed generation");
        assert(!existsSync(join(out, embedLibrary)), "no purr_embed written on failed generation");
        assert(!existsSync(join(out, "purr_embed.stamp")), "no purr_embed.stamp written on failed generation");
        assert(!existsSync(join(events, "game.c")), "no generated C compiled on failed generation");
        put(join(game, "game.purr"), source);
        put(gate, "repair");
        const repaired = await run(["unity", game, "-o", out], {
            PURR_JOBS: "3", PURR_TEST_BUILD_EVENTS: events, PURR_TEST_BUILD_GATE: gate,
            PURR_TEST_BUILD_LIBRARY: schemaLibrary, PURR_TEST_UNITY_SCHEMA: sampleSchema,
        });
        assert.equal(repaired.code, 0, repaired.said);
        assert(existsSync(join(game, ".purr", "native-debug", engineCache, "stamp")), "repair completes engine stamp");
        assert(existsSync(join(out, embedLibrary)), "repair links purr_embed");
        console.log("  unity-generation-failure passed");
    }

    // 4. package-compile-order: package C failing early during generation must not jump ahead of generated C diagnostics.
    {
        const game = join(root, "pkg-order"), events = join(root, "pkg-order-events");
        mkdirSync(events);
        makePkgGame(game);
        active = {
            events, jobs: 3, requested: false,
            onRequest: async () => {
                // Wait for pkg.c to start (and fail) while generation is still blocked.
                await waitFile(join(events, "pkg.c"));
            },
        };
        const result = await run(["build", game], {
            PURR_JOBS: "3", PURR_TEST_BUILD_EVENTS: events,
            PURR_TEST_BUILD_FAIL: "game.c pkg.c",
        });
        assert(!active.error, active.error?.stack);
        assert(active.requested, "package-compile-order: asset barrier wasn't exercised");
        assert.equal(result.code, 1, result.said);
        assert(result.said.includes("fixture compile error: game.c"), `expected game.c error first:\n${result.said}`);
        assert(!result.said.includes("fixture compile error: pkg.c"), `package C error must not precede game.c:\n${result.said}`);
        console.log("  package-compile-order passed");
    }

    // 5. server-no-early-package-c: --server package C depends on generated game.h and must NOT start during generation.
    {
        const game = join(root, "server-pkg"), events = join(root, "server-pkg-events");
        mkdirSync(events);
        makePkgGame(game);
        active = {
            events, jobs: 3, requested: false,
            onRequest: async () => {
                await waitFile(join(events, "engine.c"));
                await waitFile(join(events, "extra.c"));
                assert(!existsSync(join(events, "pkg.c")), "--server must not start package C before game.h is generated");
                assert(!existsSync(join(events, "wrap.c")), "--server must not start package C before game.h is generated");
            },
        };
        const result = await run(["build", "--server", game], {
            PURR_JOBS: "3", PURR_TEST_BUILD_EVENTS: events,
        });
        assert(!active.error, active.error?.stack);
        assert(active.requested, "server-no-early-package-c: asset barrier wasn't exercised");
        assert.equal(result.code, 0, result.said);
        assert(existsSync(join(events, "pkg.c")), "--server compiles package C after generation");
        console.log("  server-no-early-package-c passed");
    }
} finally {
    server.closeAllConnections();
    await new Promise(accept => server.close(accept));
    rmSync(root, { recursive: true, force: true });
}
