// Independent games and managers, one loopback-only PurrLay process.
import assert from "node:assert/strict";
import { spawn } from "node:child_process";
import { randomBytes } from "node:crypto";
import { once } from "node:events";
import { cpSync, existsSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { createConnection, createServer } from "node:net";
import { join, resolve } from "node:path";
import { createInterface } from "node:readline";
import { pathToFileURL } from "node:url";
import { impairedLink } from "../../platform/tests/consensus/local_link.mjs";
import { verifier } from "./consensus/verify.mjs";
import { provision } from "./consensus/hosted.mjs";
import { playerBuild } from "./consensus/player-build.mjs";
import { routes } from "./consensus/routes.mjs";
import { faults } from "./consensus/faults.mjs";
import { observe } from "./consensus/observe.mjs";
import { arguments_, copyProject, explain, fail, launch, named, results, say, tools, withPurrNet } from "./batch.mjs";

named("Unity consensus");
const usage = "node unity/tests/consensus.mjs --site <website> --serve [--players 2..8] [--ticks 1..216000], or --site <website> --editor <Unity> --purr <purr> --purrnet <package> --work <folder> [--sprint|--solo|--early-finish [--prefix]|--late-join|--snapshot [--ticks 1200..216000]|--game [--ticks 3000..216000]] [--verify] [--require-ready] [--routed [--replay-off|--player-replay [--ci] [--bench [--container]]]] [--only build|play]";
const options = arguments_(["--editor", "--purr", "--purrnet", "--work", "--site", "--limit", "--only", "--players", "--ticks"],
    ["--clean", "--serve", "--sprint", "--early-finish", "--prefix", "--late-join", "--solo", "--snapshot", "--game", "--verify", "--require-ready", "--routed", "--replay-off", "--player-replay", "--ci", "--bench", "--container"], {}, usage);
const sprint = !!options.sprint;
if (sprint && (options["early-finish"] || options.verify || options.prefix)) fail(usage);
const early = !!options["early-finish"] || sprint;
const prefix = !!options.prefix;
if (prefix && !early) fail("--prefix requires --early-finish.");
const late = !!options["late-join"];
const solo = !!options.solo;
const game = !!options.game;
const snapshot = !!options.snapshot || game;
if (options["require-ready"] && !snapshot) fail("--require-ready requires --snapshot or --game.");
if (options.routed && !snapshot) fail("--routed requires --snapshot or --game.");
const optOut = !!options["replay-off"];
const withPlayer = !!options["player-replay"];
if (options.ci && !withPlayer) fail("--ci requires --player-replay.");
if (options.bench && !withPlayer) fail(usage);
if (withPlayer && (process.platform !== "win32" || !options.routed || optOut))
    fail("--player-replay requires a replay-enabled --routed trial on Windows.");
if (optOut && (!options.routed || options.verify)) fail("--replay-off requires --routed without --verify.");
const extended = snapshot || prefix || early && options.verify || options.players !== undefined || options.ticks !== undefined;
if (!options.site || [early, late, solo, options.snapshot, game].filter(Boolean).length > 1 || options.serve && (early || solo || snapshot || options.verify) ||
    !options.serve && (options.players !== undefined || options.ticks !== undefined && !snapshot)) fail(usage);
const players = Number(options.players ?? (snapshot ? 4 : 2));
// Exceed ClientWebSocket's 30-second keepalive interval in the default trial.
const ticks = Number(options.ticks ?? (game ? 3000 : snapshot ? 2520 : extended && !early ? 108000 : 600));
if (options.container && (!options.bench || !game || ticks !== 3000 || options.only === "build"))
    fail("--container requires --game --bench and the 3000-tick race.");
if (!Number.isInteger(players) || players < 2 || players > 8 ||
    !Number.isInteger(ticks) || ticks < (game ? 3000 : snapshot ? 1200 : 1) || ticks > 216000) fail(usage);
options.limit ??= String(240 + Math.ceil(ticks / 60));
const relay = resolve(options.site, "relay/PurrLay/bin/Release/net8.0/PurrLay.dll");
// Older PurrLay builds ignore unknown flags and start ordinary listeners.
if (process.env.FLY_APP_NAME || !existsSync(relay) || !readFileSync(relay).includes(Buffer.from("--consensus-local", "utf16le")))
    fail("Use a local development machine and build relay/PurrLay with local consensus support in Release first.");
if (options.serve) {
    try { await room(); } catch (error) { fail(error.message); }
    process.exit(0);
}
const { editor, purr, limit } = tools(options, usage);
if (!options.purrnet || options.only && !["build", "play"].includes(options.only)) fail(usage);
const unsupported = sprint && /^1\.(26\.|27\.0-beta\.[1-6]$)/.test(
    JSON.parse(readFileSync(join(options.purrnet, "package.json"), "utf8")).version);
const roles = snapshot ? ["creator", "joiner", "third", "fourth"] : solo || unsupported ? ["creator"] : ["creator", "joiner"];
const projects = roles.map(role => {
    const source = join(import.meta.dirname, sprint ? "consensus/sprint" : "consensus/project");
    const { copy, work } = copyProject(editor, options.work + "-" + role, options.clean, source, purr, role);
    if (sprint) {
        const folder = join(import.meta.dirname, "../dev.purrnet.cheetah");
        const manifest = JSON.parse(readFileSync(join(folder, "package.json"), "utf8"));
        const sample = manifest.samples.find(s => s.displayName === "Consensus Sprint");
        assert.ok(sample, "Consensus Sprint must be importable from Package Manager");
        cpSync(join(folder, sample.path), join(copy, "Assets/Samples", manifest.displayName, manifest.version, sample.displayName),
            { recursive: true });
    }
    withPurrNet(editor, copy, options.purrnet);
    return { copy, work, role };
});

function run({ copy, work, role }, step, args, env = {}) {
    return launch(editor, ["-projectPath", copy, ...args], {
        log: join(work, step + ".log"), limit, what: role + " " + step, env: { PURR_COMMAND: purr, ...env },
    });
}

async function play(project, port, signals = "", key = "", registration = {}) {
    const file = join(project.work, "play-results.xml");
    rmSync(file, { force: true });
    const result = await run(project, "play", ["-runTests", "-testPlatform", "PlayMode", "-testResults", file], {
        PURR_CONSENSUS_PORT: String(port), PURR_CONSENSUS_ROLE: project.role,
        PURR_CONSENSUS_CASE: game ? "game" : snapshot ? "snapshot" : solo ? "solo" : late ? "recovery" : early ? "finish" : "admission",
        PURR_CONSENSUS_TICKS: String(ticks), PURR_CONSENSUS_ID: String(roles.indexOf(project.role) + 1),
        PURR_CONSENSUS_SIGNALS: signals,
        PURR_CONSENSUS_TEST_PROJECT: key,
        ...registration,
    });
    const tests = results(file);
    if (result.code !== 0 || !tests || !tests.total || tests.total !== tests.passed)
        throw new Error(project.role + " failed. " + (tests?.failures.join("\n") ?? "") + "\n" + explain(result));
    say(project.role + " passed " + tests.passed + " tests");
}

// Either interrupt the joiner during play or hold the creator's admission
// until shutdown. Never inspect credentials, inputs or WebSocket framing.
async function interruptible(port, signals) {
    const sockets = new Set();
    let connections = 0, cut = false, admitted;
    const proxy = createServer(client => {
        connections++;
        const relay = createConnection({ port, host: "127.0.0.1" });
        if (!late && connections === 1) {
            // After the HTTP upgrade the client's next send is its hello.
            // Pause the response before the relay can answer that hello.
            relay.once("data", () => client.once("data", () => relay.pause()));
            admitted = () => {
                assert.ok(relay.isPaused());
                // Only the close can follow while we withhold admission.
                client.once("data", () => { cut = true; relay.resume(); });
                writeFileSync(join(signals, "admitted"), "");
            };
        }
        for (const [a, b] of [[client, relay], [relay, client]]) {
            sockets.add(a);
            a.setNoDelay();
            a.on("error", () => a.destroy());
            a.on("close", () => { sockets.delete(a); b.destroy(); });
            a.pipe(b);
        }
    });
    proxy.listen(0, "127.0.0.1");
    await once(proxy, "listening");
    const timer = late && setInterval(() => {
        if (cut || !existsSync(join(signals, "drop"))) return;
        cut = true;
        for (const socket of sockets) socket.destroy();
    }, 10);
    return {
        port: proxy.address().port,
        admitted() { admitted(); },
        check() {
            assert.ok(cut, "The connection was never interrupted");
            assert.equal(connections, 2, "Only StartClient should reconnect");
        },
        stop() {
            clearInterval(timer);
            for (const socket of sockets) socket.destroy();
            proxy.close();
        },
    };
}

async function room() {
    const seed = 1;
    const routeSecret = options.routed ? randomBytes(32).toString("hex") : undefined;
    const settings = { ticks, players, extended, seed, routed: options.routed, prefix, bench: options.bench };
    if (options.container) {
        const { startContainer } = await import(pathToFileURL(resolve(options.site, "scripts/consensus-container.mjs")));
        assert.equal(typeof startContainer, "function", "The local website needs its container test launcher.");
        settings.startContainer = startContainer;
    }
    const latePlayer = withPlayer ? () => playerBuild({ ...options, work: options.work + "-p" }, usage) : null;
    const hosted = options.routed ? await provision(options.site, projects[0], settings, optOut, latePlayer) : null;
    const worker = !hosted && (options.verify || prefix) ? verifier(projects[0], settings) : null;
    const plan = hosted ?? worker;
    if (worker && extended) {
        try {
            await faults(relay, worker);
            say("Unsealed interruption produced no result. Disputed and unanimous false reports replayed identically after relay exit.");
        } catch (error) {
            worker.dispose();
            throw error;
        }
    }
    let route;
    const host = spawn("dotnet", [relay, "--consensus-local"], {
        windowsHide: true, stdio: ["pipe", "pipe", "inherit"], timeout: 125000 + Math.ceil(ticks * 1000 / 60),
        env: { ...process.env, RELAY_LISTEN_LOOPBACK: "true", RELAY_WS_SEND_QUEUE_BYTES: String(4 * 1024 * 1024) },
    });
    host.stdin.on("error", () => {}); // The close and output checks report relay startup failures.
    const ended = once(host, "close");
    const lines = createInterface({ input: host.stdout })[Symbol.asyncIterator]();
    async function read(type) {
        for (;;) {
            const { value, done } = await lines.next();
            if (done) throw new Error("Local PurrLay stopped before " + type);
            const row = JSON.parse(value);
            if (route?.notice(row)) continue;
            assert.equal(row.type, type);
            return row;
        }
    }
    const games = [], links = [];
    let signals, proxy, cutTimer, observer;
    try {
        host.stdin.write(JSON.stringify({ named: true, players, rooms: 1, seed, routeSecret, build: plan?.build ?? "",
            notifySealed: early && !prefix, verifiedFinish: prefix,
            ticks: extended ? ticks : undefined, summaryOnly: extended && !plan?.archive, archive: plan?.archive }) + "\n");
        const ready = await read("ready");
        if (hosted?.archive && ready.scopedArchive !== 1)
            throw new Error("Rebuild local PurrLay with project-scoped archive support.");
        if (plan?.archive && ready.sealedArchive !== 1)
            throw new Error("Rebuild the local PurrLay relay with sealed archive support.");
        if (prefix && ready.finishArchive !== 1)
            throw new Error("Rebuild the local PurrLay relay with signed early finish support.");
        const { port, recovery, players: seats, ticks: duration, snapshotBytes } = ready;
        if (routeSecret) route = await routes(options.site, ready, routeSecret, hosted.build);
        if (extended && (recovery !== 3 || seats !== players || duration !== ticks))
            throw new Error("Rebuild the local PurrLay relay with snapshot support for this room size and duration.");
        if (game && snapshotBytes !== 8388608)
            throw new Error("Rebuild the local website relay with paged snapshot support for the game trial.");
        if (options.serve) {
            say("Set Master Server under Advanced to http://127.0.0.1:" + port + "/ on each transport.");
            say("Use StartHost() to create the room, then StartClient() to join from other instances.");
            say("The clock starts with the creator. Room capacity " + players + ", limit " + ticks + " ticks at 60 Hz.");
            const input = createInterface({ input: process.stdin });
            try {
                const watch = async () => {
                    for await (const line of lines) {
                        const event = JSON.parse(line);
                        if (event.type === "created") say("Room created: " + event.room);
                    }
                };
                say("Press Enter to stop the service.");
                await Promise.race([watch(), once(input, "line"), ended]);
            } finally { input.close(); }
            return;
        }
        let creatorPort = port;
        if (!solo) {
            // Launch the editors before creation. Only the game controls
            // when guests connect. The relay never waits for them.
            signals = mkdtempSync(join(projects[0].work, "signals-"));
            if (!early && !snapshot) proxy = await interruptible(port, signals);
            if (prefix) observer = await observe(options.site, port, ticks);
            if (game) {
                for (let i = 1; i < projects.length; i++) links.push(await impairedLink(port, 2980 + i, "game"));
                // Player 2 schedules a real connection loss while the creator
                // is offline. No proxy reads game commands or session tokens.
                cutTimer = setInterval(() => {
                    if (existsSync(join(signals, "drop-3")) && links[1].cut()) clearInterval(cutTimer);
                }, 10);
            }
            const ports = projects.map((_, i) => links[i - 1]?.port ?? port);
            const peers = route ? await route.open(ports) : ports;
            creatorPort = observer?.port ?? peers[0];
            for (const [i, guest] of projects.slice(1).entries())
                games.push(play(guest, late ? proxy.port : peers[i + 1], signals, route?.project));
        }
        const creator = play(projects[0], late ? port : proxy?.port ?? creatorPort, signals, route?.project, route?.env);
        games.push(creator);
        const created = await Promise.race([read("created"), ...games.map(g => g.then(() => { throw new Error("No room created"); }))]);
        assert.equal(created.room, sprint ? "sprint" : "two-editors");
        // Keep processing lifecycle and usage notices while players join,
        // disconnect and rejoin. The registry must be current at admission.
        const pending = route && read("result");
        pending?.catch(() => {}); // Awaited below after the last socket closes.
        await route?.created();
        hosted?.started();
        if (!late) proxy?.admitted();
        // A full archive seals on the relay clock. Only the private prefix
        // trial may ask the relay to seal the exact game-derived boundary.
        if (early && !prefix) await Promise.all([...games, read("sealed")]);
        else await Promise.all(games);
        const traffic = await Promise.all(links.map(link => link.close()));
        host.stdin.end((prefix ? worker.finishCommand(observer.rows) : "finish") + "\n");
        const result = await (pending ?? read("result"));
        await read("stopped");
        assert.equal((await ended)[0], 0);
        const completed = await hosted?.complete();
        assert.equal(result.build, created.build);
        if (options["require-ready"]) {
            assert.equal(result.readyJoins, game ? 5 : 4,
                "Expected every late join and rejoin to submit opening inputs. Rebuild the relay, embed and adapter.");
            say("Confirmed " + result.readyJoins + " ready joins including reconnects.");
        }
        if (extended) {
            assert.equal(result.players, players);
            assert.equal(result.ticks, prefix ? 180 : ticks);
        }
        const masks = Buffer.from(result.reporters, "base64");
        assert.equal(masks.length, prefix ? 180 : ticks);
        const verifierForChecks = completed?.worker ?? worker;
        if (verifierForChecks) {
            const verified = verifierForChecks.verify(result, masks,
                { game, early, snapshot, late, solo, observed: observer?.rows }, completed?.replayed);
            if (completed) {
                assert.equal(verified.hash.padStart(16, "0"), completed.outcome.hash);
                assert.equal(verified.applied, completed.outcome.applied);
                say("Started without a trusted build. Verified after relay exit and late build preparation.");
                await faults(relay, verifierForChecks);
            }
            say("Independent replay " + JSON.stringify(verified));
        }
        if (optOut) {
            assert.equal(result.record, null);
            assert.equal(result.hashes, null);
            say("Replay off. No archive, decision stream or verified result.");
        }
        if (route) say("Project usage " + JSON.stringify(await route.check(result, game ? 5 : 4)));
        assert.equal(result.dispute, null);
        proxy?.check();
        if (sprint) {
            assert.ok(masks.includes(3), "Both clients must report the same race");
            say("Both players saw the same winner after leaving and reclaiming a lane.");
            return;
        }
        if (solo) {
            assert.ok(masks.every(m => m === 1), "The creator must report all 600 ticks alone");
            say("The creator played all 600 ticks without a second player.");
            return;
        }
        if (late || snapshot) {
            const phases = [];
            for (let t = 0; t < masks.length; ++t)
                if (!t || masks[t] !== masks[t - 1]) phases.push({ tick: t, mask: masks[t] });
            if (game) {
                assert.deepEqual(phases.map(p => p.mask), [1, 3, 7, 6, 2, 6, 14, 15]);
                assert.ok(phases[2].tick >= 750 && phases[5].tick >= 1170 &&
                    phases[6].tick >= ticks - 900 && phases[7].tick >= ticks - 450);
                assert.deepEqual(traffic.map(t => t.game.connections), [1, 2, 1]);
                assert.deepEqual(traffic.map(t => t.game.cuts), [0, 1, 0]);
                assert.ok(traffic.every(t => t.stalls > 0 && t.minDelayMs < t.maxDelayMs));
                assert.ok(traffic[1].game.bulkStalls === 2 && traffic[2].game.bulkStalls === 1,
                    "Expected a transfer stall on each late guest connection");
                assert.ok(result.maxSnapshotBytes > 262144 && result.snapshotPages >= 8 && result.restores === 4 &&
                    result.replayed < 2400 && result.snapshotDeclines === 0,
                    "Expected four multi-page restores. Rebuild purr and the game for this trial. " +
                    JSON.stringify({ size: result.maxSnapshotBytes, pages: result.snapshotPages,
                        restores: result.restores, replayed: result.replayed, declines: result.snapshotDeclines }));
                say("Race agreed through tick " + ticks + ". Roster changes at " + phases.map(p => p.tick).join(", ") +
                    ". Largest snapshot " + result.maxSnapshotBytes + " bytes, " + result.snapshotPages +
                    " pages for " + result.restores + " restores, " + result.replayed + " replayed ticks. " +
                    traffic.reduce((n, t) => n + t.stalls, 0) + " stalls and one forced disconnect.");
                return;
            }
            if (snapshot) {
                assert.deepEqual(phases.map(p => p.mask), [1, 3, 7, 6, 14, 15]);
                assert.ok(phases[2].tick >= 450 && phases[4].tick >= ticks - 360);
                assert.ok(result.snapshots >= 2 && result.restores === 3 && result.replayed < 1200,
                    "Expected the third and fourth clients and returning creator to use recent snapshots");
                say("Agreed through tick " + ticks + ". Fourth player joined at " + phases[4].tick +
                    ". " + result.restores + " snapshot restores, " + result.replayed + " historical ticks across all admissions.");
                return;
            }
            assert.deepEqual(phases.map(p => p.mask), [1, 3, 2, 3, 1, 3],
                "Expected a late admission, a voluntary exit and a dropped connection with no gaps or duplicate history reports");
            assert.ok(phases[1].tick >= 150 && phases[3].tick >= 365 && phases[5].tick >= 490);
            say("Matching reports through tick 600. First join and two returns at ticks " +
                [phases[1], phases[3], phases[5]].map(p => p.tick).join(", ") + ".");
            return;
        }
        const first = masks.indexOf(1);
        const both = masks.indexOf(3);
        // The admission test deliberately stops the creator mid-handshake.
        // Ticks closed before it reclaims its seat have no reporter.
        assert.ok(first >= 0 && (!early || first === 0) && both >= 12 && both > first &&
            masks.subarray(0, first).every(m => m === 0) && masks.subarray(first, both).every(m => m === 1),
            "The creator must play alone before the joiner sends a live report");
        if (early) {
            assert.ok(both < 180 && masks.subarray(both, 180).every(m => m === 3) && masks.subarray(180).every(m => m === 0),
                "The two players must agree after admission through the final game tick only");
            say("Both players finished on tick 180 and presented the verified effect once.");
            return;
        }
        const left = masks.indexOf(2);
        assert.ok(left >= 100 && both < left && masks.subarray(both, left).every(m => m === 3) && masks.subarray(left).every(m => m === 2),
            "Expected both clients to agree until the creator leaves, then the remaining client through tick 600");
        say("Creator alone for " + (both - first) + " ticks. Both clients agreed for " + (left - both) +
            " ticks. The remaining client reported through tick 600.");
    } finally {
        route?.close();
        plan?.dispose();
        clearInterval(cutTimer);
        if (signals) writeFileSync(join(signals, "abort"), "");
        proxy?.stop();
        observer?.stop();
        if (host.exitCode === null) host.kill();
        await Promise.allSettled([...games, ended, ...links.map(link => link.close())]);
        if (signals) rmSync(signals, { recursive: true, force: true });
    }
}

try {
    if (options.only !== "play") {
        const built = await Promise.all(projects.map(p => run(p, "build", ["-quit", "-executeMethod", "PurrNet.Cheetah.Editor.PurrBuild.Batch"])));
        for (const result of built) if (result.code !== 0) throw new Error(explain(result));
    }
    if (options.only !== "build") {
        if (unsupported) await play(projects[0], 0, "", "", { PURR_CONSENSUS_CASE: "unsupported" });
        else await room();
    }
} catch (error) { fail(error.stack); }
