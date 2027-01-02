// Dedicated server workflow tests:
// tests buildDedicatedServer lowering & error reporting (PTSxxxx), serverArgs / serverEnv,
// purr-server CLI help & usage errors, and (when --purr <path> is given) real `purr build --server --embedded-clients`
// plus spawning the built headless server binary.
//
//   node web/tests/dedicated_server.mjs [--purr <path-to-purr>]

import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { noLinux, runOnLinux } from "../../tools/on_linux.mjs";

const web = resolve(fileURLToPath(new URL("..", import.meta.url)));
const cli = join(web, "packages", "vite", "bin", "purr-server.mjs");
const { buildDedicatedServer, serverArgs, serverEnv, spawnDedicatedServer } =
    await import(new URL("../packages/vite/dist/server.js", import.meta.url).href);

const args = process.argv.slice(2);
const option = name => {
    const i = args.indexOf(name);
    return i >= 0 ? args[i + 1] : undefined;
};
let purr = option("--purr");
if (purr && !existsSync(purr) && existsSync(`${purr}.exe`)) purr += ".exe";
if (purr) purr = resolve(purr);

process.env.PURR_HIDDEN = "1";
process.env.PURR_EXTERNAL_DIRS = "";

const tmp = mkdtempSync(join(tmpdir(), "purr-web-server-"));
mkdirSync(join(web, "tests", ".out"), { recursive: true });
const inputs = mkdtempSync(join(web, "tests", ".out", "server-"));

// expected.purr is a golden output. Keep it outside the game root used for library discovery.
function fixture(name, folder = name) {
    const source = join(web, "tests", "lower", name);
    const project = join(inputs, folder);
    if (!existsSync(project)) {
        cpSync(join(source, "src"), join(project, "src"), { recursive: true });
        cpSync(join(source, "tsconfig.json"), join(project, "tsconfig.json"));
    }
    return project;
}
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

try {
    await test("buildDedicatedServer dry-run lowers character3d", async () => {
        const project = fixture("character3d");
        const outDir = join(tmp, "dry-character3d");
        const built = await buildDedicatedServer({
            root: project,
            outDir,
            title: "character3d",
            dryRun: true,
        });
        assert.equal(built.outDir, outDir);
        assert.equal(built.purrFile, join(outDir, "source", "game.purr"));
        assert.ok(existsSync(built.purrFile), "game.purr written");
        const expected = readFileSync(join(web, "tests", "lower", "character3d", "expected.purr"), "utf8").replace(/\r\n/g, "\n");
        assert.equal(readFileSync(built.purrFile, "utf8"), expected);
        assert.ok(!existsSync(join(outDir, "source", "purr.packages")), "purr adds the packages the match names itself");
        const expectedSuffix = process.platform === "win32" ? "character3d-server.exe" : "character3d-server";
        assert.ok(built.executable.endsWith(expectedSuffix), `unexpected executable path: ${built.executable}`);
    });

    await test("buildDedicatedServer dry-run lowers arena and clears stale purr.packages", async () => {
        const project = fixture("arena");
        const outDir = join(tmp, "dry-arena");
        const stalePkg = join(outDir, "source", "purr.packages");
        mkdirSync(join(outDir, "source"), { recursive: true });
        writeFileSync(stalePkg, "box3d\n");

        const built = await buildDedicatedServer({
            root: project,
            outDir,
            title: "@my-org/Arena Game!",
            tickRate: 30,
            maxPlayers: 8,
            dryRun: true,
        });
        assert.ok(existsSync(built.purrFile));
        const purrText = readFileSync(built.purrFile, "utf8");
        assert.match(purrText, /tickRate = 30;/);
        assert.match(purrText, /maxPlayers = 8;/);
        assert.ok(!existsSync(stalePkg), "an older version's purr.packages is removed");
        const expectedSuffix = process.platform === "win32" ? "Arena-Game-server.exe" : "Arena-Game-server";
        assert.ok(built.executable.endsWith(expectedSuffix), `unexpected executable path: ${built.executable}`);
    });

    await test("server reads the production Vite settings and honors explicit overrides including false and zero", async () => {
        const project = fixture("arena", "configured");
        writeFileSync(join(project, "vite.config.mjs"), `
            import purr from "@purrnet/vite";
            export default ({ command, mode }) => ({
                plugins: [command === "build" && mode === "production" && Promise.resolve([purr({
                    title: "Lantern Trade", pixels: true, tickRate: 30, maxPlayers: 4, timeout: 12, lateJoinLimit: 60, maxRewind: 0.5, predictionRange: 40, earlyInputs: false, hostMigration: true, propagateOwnership: false,
                    authenticator: "./auth.mjs"
                })])]
            });
        `);
        writeFileSync(join(project, "auth.mjs"), "");
        const options = { root: project, outDir: join(tmp, "configured"), dryRun: true };
        const built = await buildDedicatedServer(options);
        assert.equal(built.authenticator, join(project, "auth.mjs"));
        assert.match(built.executable, /Lantern-Trade-server/);
        const text = readFileSync(built.purrFile, "utf8");
        assert.match(text, /title = "Lantern Trade";/);
        assert.match(text, /yDown = true;\s+meter = 100;/);
        assert.doesNotMatch(text, /rightHanded/);
        assert.match(text, /tickRate = 30;/);
        assert.match(text, /maxPlayers = 4;/);
        assert.match(text, /timeout = 12;/);
        assert.match(text, /lateJoinLimit = 60;/);
        await assert.rejects(buildDedicatedServer({ ...options, timeout: 1 }), /timeout must be a whole number of seconds from 2 to 3600/);
        assert.match(text, /maxRewind = 0\.5;/);
        assert.match(text, /predictionRange = 40;/);
        assert.match(text, /earlyInputs = false;/);
        assert.match(text, /hostMigration = true;/);
        assert.match(text, /propagateOwnership = false;/);
        const changed = await buildDedicatedServer({ ...options, authenticator: false, pixels: false, maxRewind: 0, hostMigration: false, propagateOwnership: true, earlyInputs: true });
        assert.equal(changed.authenticator, "");
        const updated = readFileSync(changed.purrFile, "utf8");
        assert.match(updated, /tickRate = 30;/);
        assert.match(updated, /rightHanded = true;/);
        assert.doesNotMatch(updated, /yDown =|meter =|maxRewind =|prediction =|hostMigration =|propagateOwnership =|earlyInputs =/);
        await assert.rejects(buildDedicatedServer({ ...options, prediction: "owned" }), /predictionRange needs prediction: "rollback"/);
        await assert.rejects(buildDedicatedServer({ ...options, earlyInputs: "yes" }), /earlyInputs must be true or false/);
        await assert.rejects(buildDedicatedServer({ ...options, pixels: 100 }), /pixels must be true or false/);
        await assert.rejects(buildDedicatedServer({ root: project, outDir: join(tmp, "early"), dryRun: true, predictionRange: undefined, prediction: "delay", earlyInputs: true }), /needs prediction: "rollback"/);
        await assert.rejects(buildDedicatedServer({ ...options, prediction: "Owned" }), /prediction must be "rollback", "delay" or "owned"/);
        for (const range of [0, -1, NaN, 1e-60, 1e60, "40"]) {
            await assert.rejects(buildDedicatedServer({ ...options, predictionRange: range }), /predictionRange must be a number above 0/);
        }
        const plain = { root: fixture("arena", "predicts"), outDir: join(tmp, "predicts"), dryRun: true };
        for (const [prediction, said] of [["delay", /prediction = Prediction\.Delay;/], ["owned", /prediction = Prediction\.Owned;/]]) {
            assert.match(readFileSync((await buildDedicatedServer({ ...plain, prediction })).purrFile, "utf8"), said);
        }
    });

    await test("buildDedicatedServer surfaces PTSxxxx errors cleanly on tests/lower/refused", async () => {
        const project = fixture("refused");
        const outDir = join(tmp, "refused");
        await assert.rejects(
            () => buildDedicatedServer({ root: project, outDir, dryRun: true }),
            err => {
                assert.ok(err instanceof Error);
                assert.match(err.message, /PTS\d{4}/);
                assert.match(err.message, /src\/refused\.ts:\d+:\d+: error PTS\d{4}:/);
                return true;
            },
        );
    });

    await test("buildDedicatedServer refuses empty project and missing tsconfig.json cleanly", async () => {
        const noConfig = join(tmp, "no-tsconfig");
        mkdirSync(noConfig, { recursive: true });
        await assert.rejects(
            () => buildDedicatedServer({ root: noConfig, dryRun: true }),
            /PTS0010/,
        );

        const emptyProj = join(tmp, "empty-project");
        mkdirSync(join(emptyProj, "src"), { recursive: true });
        writeFileSync(join(emptyProj, "tsconfig.json"), JSON.stringify({
            compilerOptions: { target: "ES2022", module: "ESNext", noEmit: true },
            include: ["src"],
        }));
        writeFileSync(join(emptyProj, "src", "index.ts"), "export const x = 1;\n");
        await assert.rejects(
            () => buildDedicatedServer({ root: emptyProj, dryRun: true }),
            /no simulated classes/,
        );
    });

    await test("a server is for the system asked, and one purr doesn't build here is refused", async () => {
        const project = fixture("arena");
        const linux = await buildDedicatedServer({ root: project, outDir: join(tmp, "dry-linux"), title: "arena", system: "linux", dryRun: true });
        assert.ok(linux.executable.endsWith("arena-server"), `a Linux program's name has no .exe: ${linux.executable}`);
        await assert.rejects(() => buildDedicatedServer({ root: project, system: "beos", dryRun: true }), /system must be "windows", "linux", "macos"/);
        const other = process.platform === "win32" ? "macos" : "windows";
        await assert.rejects(() => buildDedicatedServer({ root: project, system: other, dryRun: true }),
            new RegExp(`a ${other} server can only be built on ${other}\\. Build it there, or choose one that \\w+ can build: .*"linux"`));
    });

    await test("serverArgs and serverEnv map options to purr_serve CLI flags and env vars", () => {
        assert.deepEqual(serverArgs({ executable: "/bin/game-server" }), ["--anonymous"]);
        assert.deepEqual(
            serverArgs({
                executable: "/bin/game-server",
                port: 8888,
                maxPlayers: 32,
                maxMatches: 16,
                udpOnly: true,
                frames: 120,
                recordMatches: "recordings",
                relay: "https://relay.example.com",
                projectKey: "pk_test_123",
            }),
            [
                "--anonymous",
                "--port", "8888",
                "--max-connections", "32",
                "--max-matches", "16",
                "--udp-only",
                "--frames", "120",
                "--record-matches", "recordings",
            ],
        );
        assert.deepEqual(
            serverArgs({ executable: "/bin/game-server", anonymous: false, port: 7777 }),
            ["--port", "7777"],
        );
        assert.throws(() => serverArgs({ executable: "/bin/s", port: 0 }), /port/);
        assert.throws(() => serverArgs({ executable: "/bin/s", port: 70000 }), /port/);
        assert.throws(() => serverArgs({ executable: "/bin/s", maxPlayers: 0 }), /maxPlayers/);
        assert.throws(() => serverArgs({ executable: "/bin/s", maxMatches: 5000 }), /maxMatches/);
        assert.throws(() => serverArgs({ executable: "/bin/s", frames: -1 }), /frames/);

        const env = serverEnv({
            executable: "/bin/game-server",
            relay: "https://relay.example.com",
            projectKey: "pk_test_123",
            env: { CUSTOM_FLAG: "yes" },
        });
        assert.equal(env.PURR_HIDDEN, "1");
        assert.equal(env.PURR_RELAY, "https://relay.example.com");
        assert.equal(env.PURR_PROJECT_KEY, "pk_test_123");
        assert.equal(env.CUSTOM_FLAG, "yes");
    });

    await test("purr-relay help exits before reading PORT or starting a listener", () => {
        const relay = join(web, "packages", "vite", "bin", "purr-relay.mjs");
        const help = spawnSync(process.execPath, [relay, "--help"], {
            encoding: "utf8", env: { ...process.env, PORT: "invalid" }, timeout: 10000,
        });
        assert.equal(help.status, 0, help.stderr);
        assert.match(help.stdout, /Usage: purr-relay/);
        assert.match(help.stdout, /purr-server run --relay/);
        assert.match(help.stdout, /PURR_RELAY/);
    });

    const frameHelp = /--frames <n>.*server loop updates.*idle\s+Match ticks advance independently.*PURR_HIDDEN=1/;
    await test("purr-server CLI prints help and rejects unknown commands/options cleanly", () => {
        const help = spawnSync(process.execPath, [cli, "--help"], { encoding: "utf8" });
        assert.equal(help.status, 0);
        assert.match(help.stdout, /purr-server build/);
        assert.match(help.stdout, /purr-server run/);
        assert.match(help.stdout, /--port/);
        assert.match(help.stdout, /--relay/);
        assert.match(help.stdout, /--out server-build/);
        assert.match(help.stdout, /cleared by vite build/);
        assert.match(help.stdout, frameHelp);
        assert.match(help.stdout, /--no-anonymous/);
        const anonymous = spawnSync(process.execPath, [cli, "run", "--anonymous"], { encoding: "utf8", timeout: 10000 });
        assert.equal(anonymous.status, 2);
        assert.match(anonymous.stderr, /built executable.*Omit it from purr-server run.*authenticator/);

        const badCmd = spawnSync(process.execPath, [cli, "bogus"], { encoding: "utf8" });
        assert.equal(badCmd.status, 2);
        assert.match(badCmd.stderr, /unknown command/);

        const badFlag = spawnSync(process.execPath, [cli, "build", "--port", "7777"], { encoding: "utf8" });
        assert.equal(badFlag.status, 2);
        assert.match(badFlag.stderr, /unknown option/);
    });

    if (purr) {
        assert.ok(existsSync(purr), `--purr does not exist: ${purr}`);
        await test("visibility conflicts name the migration setting in the Vite config", async () => {
            const root = fixture("navigation-visibility", "migration-conflict");
            writeFileSync(join(root, "vite.config.mjs"), `import game from "@purrnet/vite";
export default { plugins: [game({
    hostMigration: true,
})] };
`);
            const options = { root, purr, outDir: join(tmp, "migration-conflict") };
            await assert.rejects(buildDedicatedServer(options), /vite\.config\.mjs:3:5: error: hostMigration/);
            await assert.rejects(buildDedicatedServer({ ...options, hostMigration: true }), error =>
                !error.message.includes("vite.config.mjs:3") && error.message.includes("hostMigration doesn't work"));
            writeFileSync(join(root, "vite.config.mjs"), `import game from "@purrnet/vite";
const opts = { hostMigration: true };
export default { plugins: [game({ hostMigration: false, ...opts })] };
`);
            await assert.rejects(buildDedicatedServer(options), error =>
                !error.message.includes("vite.config.mjs:3") && error.message.includes("hostMigration doesn't work"));
        });

        await test("buildDedicatedServer builds a real native server and spawnDedicatedServer runs it cleanly", async () => {
            const project = fixture("arena");
            const outDir = join(tmp, "real-arena");
            const built = await buildDedicatedServer({
                root: project,
                outDir,
                title: "arena",
                purr,
            });
            assert.ok(existsSync(built.executable), `server binary missing: ${built.executable}`);
            assert.ok(existsSync(`${built.executable}.simulation`), "server .simulation identity file missing");
            const help = spawnSync(built.executable, ["--help"], { encoding: "utf8", timeout: 10000 });
            assert.equal(help.status, 0, help.stderr);
            assert.match(help.stdout, frameHelp);

            const port = 20000 + (process.pid % 20000);
            const child = spawnDedicatedServer({
                executable: built.executable,
                port,
                udpOnly: true,
                frames: 5,
            });
            let stderr = "";
            child.stderr?.on("data", chunk => { stderr += chunk; });
            const code = await new Promise((done, fail) => {
                child.on("error", fail);
                child.on("close", status => done(status));
            });
            assert.equal(code, 0, `server exited with ${code}:\n${stderr}`);
            assert.match(stderr, new RegExp(`dedicated server listening on port ${port}`));
        });

        await test("a Linux server is built on this system, and runs on Linux", () => {
            const project = fixture("arena");
            const outDir = join(tmp, "linux-arena");
            const built = spawnSync(process.execPath,
                [cli, "build", "--linux", "--root", project, "--out", outDir, "--title", "arena", "--purr", purr], { encoding: "utf8" });
            assert.equal(built.status, 0, `purr-server build --linux failed:\n${built.stdout}\n${built.stderr}`);
            const server = join(outDir, "arena-server");
            assert.equal(readFileSync(server).toString("latin1", 0, 4), "\x7fELF");
            const why = noLinux();
            if (why) return console.log(`  built, and not run: ${why}`);
            const ran = runOnLinux(server, ["--anonymous", "--udp-only", "--port", "27844", "--frames", "5"]);
            assert.equal(ran.status, 0, `the Linux server exited ${ran.status}:\n${ran.stdout}\n${ran.stderr}`);
            assert.match(ran.stderr, /dedicated server listening on port 27844/);
        });

        await test("purr-server CLI build and run succeed end-to-end", () => {
            const project = fixture("arena", "cli");
            writeFileSync(join(project, "vite.config.mjs"), `
                import purr from "@purrnet/vite";
                export default { plugins: [purr({ title: "Lantern Trade", tickRate: 30, maxPlayers: 4 })] };
            `);
            const outDir = join(tmp, "cli-arena");
            const built = spawnSync(
                process.execPath,
                [cli, "build", "--root", project, "--out", outDir, "--purr", purr],
                { encoding: "utf8" },
            );
            assert.equal(built.status, 0, `purr-server build failed:\n${built.stdout}\n${built.stderr}`);
            assert.match(built.stdout, /Built .*Lantern-Trade-server/);
            const source = join(outDir, "source", "game.purr");
            assert.match(readFileSync(source, "utf8"), /tickRate = 30;\s+maxPlayers = 4;/);

            const port = 21000 + (process.pid % 20000);
            const ran = spawnSync(
                process.execPath,
                [cli, "run", "--root", project, "--out", outDir, "--title", "cli-arena", "--purr", purr,
                    "--tick-rate", "45", "--max-players", "8",
                    "--port", String(port), "--udp-only", "--frames", "5"],
                { encoding: "utf8" },
            );
            assert.equal(ran.status, 0, `purr-server run failed:\n${ran.stdout}\n${ran.stderr}`);
            assert.match(readFileSync(source, "utf8"), /title = "cli-arena";\s+tickRate = 45;\s+maxPlayers = 8;/);
            assert.match(ran.stderr, new RegExp(`dedicated server listening on port ${port}`));
        });
    } else {
        console.log("note - pass --purr <path-to-purr> to also test native server compilation and execution");
    }
} finally {
    rmSync(inputs, { recursive: true, force: true });
    rmSync(tmp, { recursive: true, force: true });
}

if (process.exitCode) {
    console.log("dedicated server tests failed");
} else {
    console.log(`passed (${passed} tests)`);
}
