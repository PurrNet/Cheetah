// Standalone Windows trial. A hosted run requires a separate explicit
// invocation and the exact installation that just succeeded on loopback.
import assert from "node:assert/strict";
import { spawn } from "node:child_process";
import { createHash, randomBytes } from "node:crypto";
import { once } from "node:events";
import { existsSync, mkdtempSync, readFileSync, readdirSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { createInterface } from "node:readline";
import { arguments_, fail, launch, say } from "../batch.mjs";
import { standaloneBuild, pilotBuild } from "./player-build.mjs";
import { guestLink, syntheticPair } from "./stalls.mjs";
import { leadProbe } from "./lead.mjs";
import { canaryMetrics, canaryMode } from "./canary.mjs";

const usage = "node unity/tests/consensus/standalone.mjs [--reconnect [--integrated | --registered [--publish]]] --site <website> --editor <Unity> (--purr <purr> | --cheetah-tag <vX.Y.Z>) (--purrnet <package> | --purrnet-tag <tag>) --work <folder>" +
    " or [--reconnect [--registered | --canary-lead <fixed|adaptive|margin>]] --player <versioned work directory> (--site <website> | --hosted [--region <id>])" +
    " or --integrated --reconnect --player <versioned work directory> --site <website>" +
    " or (--stalls | --lead <sparse|stress> [--baseline <PurrLay.dll>]) --player <versioned work directory> --site <website>";
const options = arguments_(["--editor", "--purr", "--purrnet", "--work", "--limit", "--site", "--player",
    "--lead", "--baseline", "--canary-lead", "--region", "--cheetah-tag", "--purrnet-tag"],
    ["--hosted", "--clean", "--reconnect", "--stalls", "--registered", "--publish", "--integrated"], { limit: 360 }, usage);
const key = process.env.PURR_TRIAL_KEY;
const publisher = process.env.PURR_TRIAL_PUBLISHER;
delete process.env.PURR_TRIAL_PUBLISHER;
delete process.env.PURR_TRIAL_KEY;
const canary = canaryMode(options);
const registered = !!options.registered;
const region = options.region ?? "france";
if (options["cheetah-tag"] !== undefined || options["purrnet-tag"] !== undefined) {
    // Install only in a fresh local build. Never expose a publisher to packages being fetched.
    const tag = /^v\d+\.\d+\.\d+(?:-[a-zA-Z0-9.]+)?$/;
    if (!tag.test(options["purrnet-tag"]) || options.purrnet || options.player || options.hosted ||
        options.publish || options.clean || !options.work || !options.editor ||
        (options["cheetah-tag"] === undefined ? !options.purr : options.purr || !tag.test(options["cheetah-tag"])))
        fail(usage);
}
if (options.region !== undefined && (!options.hosted ||
    !["france", "brazil", "south-africa", "nj-us", "japan", "australia", "china", "ca-us"].includes(region))) fail(usage);
if (options.integrated && (!options.site || !options.reconnect || options.hosted || registered || options.publish ||
    canary || options.lead || options.stalls || key !== undefined || publisher !== undefined)) fail(usage);
if ((registered && (!options.reconnect || canary || options.lead || options.stalls)) ||
    (options.publish ? !registered || options.player || options.hosted || !options.site ||
        !/^pk_pub_[0-9a-f]{64}$/.test(key) || !/^pcp_[0-9a-f]{64}$/.test(publisher) : publisher !== undefined))
    fail(usage);
if (process.platform !== "win32" || process.env.FLY_APP_NAME || process.env.PURR_HIDDEN !== "1" ||
    (options.baseline !== undefined && (!options.lead || !options.baseline)) ||
    (options.lead !== undefined && (options.stalls || !["stress", "sparse"].includes(options.lead))) ||
    ((options.stalls || options.lead) && (options.hosted || options.reconnect || !options.player)) ||
    process.env.PURR_EXTERNAL_DIRS || (options.hosted ? !options.player || options.site || !/^pk_pub_[0-9a-f]{64}$/.test(key) :
        !options.site || (key && !options.publish))) fail(usage);
const work = options.player ? resolve(options.player) : registered
    ? (await pilotBuild(options, usage, options.publish ? { key, publisher } : null)).work
    : (await standaloneBuild(options, usage)).work;
const trial = existsSync(join(work, "lead-trial")) ? readFileSync(join(work, "lead-trial"), "utf8") : null;
if (trial !== null && !options.lead)
    fail("A lead comparison player may only run on loopback with --lead.");
const marker = join(work, "lead-canary");
if ((existsSync(marker) ? readFileSync(marker, "utf8") : null) !== canary)
    fail("A canary player requires --reconnect and its own --canary-lead fixed, adaptive or margin mode.");
const [build, seats] = readFileSync(join(work, "project-standalone/Library/PurrPlayer/windows/player.simulation"), "utf8").split(/\r?\n/);
assert.match(build, /^[0-9a-f]{64}$/);
assert.equal(seats, "8");
const integrated = join(work, "integrated-trial");
if (existsSync(integrated) !== !!options.integrated || (options.integrated && readFileSync(integrated, "utf8") !== build))
    fail("Use the matching --integrated --reconnect loopback installation.");
const root = join(work, "player");
const reconnect = !!options.reconnect;
const ticks = reconnect ? 1800 : 600;
const proof = join(work, registered ? "loopback-registered.json" : canary ? "loopback-canary-reconnect.json" : reconnect ? "loopback-reconnect.json" : "loopback.json");
const fingerprint = createHash("sha256");
for (const name of readdirSync(root, { recursive: true, withFileTypes: true })
    .filter(f => f.isFile()).map(f => join(f.parentPath, f.name)).sort()) {
    fingerprint.update(name.slice(root.length)).update("\0").update(createHash("sha256").update(readFileSync(name)).digest());
}
const identity = { build, installation: fingerprint.digest("hex"), maxPlayers: registered ? 8 : 2,
    maxTicks: registered ? 216000 : ticks, ...(registered && { finish: ticks }), ...(canary && { mode: canary }) };
const room = "unity-" + randomBytes(8).toString("hex");
const unset = Object.fromEntries(Object.keys(process.env)
    .filter(k => /^(?:PG|POSTGRES|DATABASE|REDIS|SUPABASE|PURR_CONSENSUS_|CONSENSUS_|FLY_|RELAY_|PURR_TRIAL_)|(?:^|_)(?:DB|DATABASE|SECRET|TOKEN|PASSWORD|PRIVATE_KEY)(?:_|$)/i.test(k))
    .map(k => [k, undefined]));
async function play(port, guestPort = port, project = undefined) {
    // Each run needs a fresh rendezvous. An earlier join or rejoin signal
    // must not allow the guest into the following match before the creator.
    const signals = mkdtempSync(join(work, "trial-"));
    say("Starting " + room + " on " + (port ? "loopback" : "the hosted canary in " + region));
    const roles = ["guest", "creator"];
    const results = await Promise.all(roles.map(role => launch(join(root, "Trial.exe"), ["-noaudio", "--script", "standalone"], {
        log: join(signals, role + ".log"), limit: 60, what: role,
        env: { ...unset, PURR_TRIAL_ROLE: role, PURR_TRIAL_DIRECTORY: signals, PURR_TRIAL_ROOM: room,
            PURR_TRIAL_PORT: (role === "guest" ? guestPort : port)?.toString(), PURR_TRIAL_KEY: options.hosted ? key : undefined,
            PURR_TRIAL_EXPECT_UDP: options.hosted && process.env.PURR_TRIAL_EXPECT_UDP === "1" ? "1" : undefined,
            PURR_TRIAL_REGION: options.hosted ? region : undefined,
            PURR_TRIAL_REGISTERED: registered ? "1" : undefined,
            PURR_CONSENSUS_TEST_PROJECT: project,
            PURR_TRIAL_METRICS_FILE: canary ? join(signals, role + "-lead.json") : undefined,
            PURR_TRIAL_RECONNECT: reconnect ? "1" : undefined },
    })));
    for (const [i, result] of results.entries()) {
        const role = roles[i];
        assert.equal(result.code, 0, role + " failed. See " + result.log);
        const [admitted, shared, final, departed, returned, resumed] =
            readFileSync(join(signals, role + ".txt"), "utf8").split(" ").map(Number);
        assert.ok(admitted >= (i ? 1 : reconnect ? 150 : 12) && shared >= Math.max(100, admitted) && shared < ticks);
        if (!i || reconnect) assert.equal(final, ticks);
        if (reconnect) assert.ok(departed >= shared && returned >= departed + 128 && resumed >= returned + 30 && resumed < final);
        say(role + " " + JSON.stringify({ admitted, shared, final, departed, returned, resumed }));
        if (canary) {
            const metrics = JSON.parse(readFileSync(join(signals, role + "-lead.json"), "utf8"));
            say("Unity canary lead " + JSON.stringify({ ...identity, role, ...canaryMetrics(metrics, canary, role) }));
        }
    }
}

async function local(synthetic = false, serviceLimit = false) {
    const relay = options.baseline ? resolve(options.baseline) : resolve(options.site, "relay/PurrLay/bin/Release/net8.0/PurrLay.dll");
    assert.ok(readFileSync(relay).includes(Buffer.from("--consensus-local", "utf16le")), "Rebuild local PurrLay first.");
    const host = spawn("dotnet", [relay, "--consensus-local"], {
        windowsHide: true, stdio: ["pipe", "pipe", "inherit"], timeout: 85000,
        env: { ...process.env, ...unset, RELAY_LISTEN_LOOPBACK: "true" },
    });
    const ended = once(host, "close");
    host.stdin.on("error", () => {});
    const lines = createInterface({ input: host.stdout })[Symbol.asyncIterator]();
    async function read(type) {
        const { done, value } = await lines.next();
        assert.ok(!done, "Local relay stopped before " + type);
        const row = JSON.parse(value);
        assert.equal(row.type, type);
        return row;
    }
    try {
        host.stdin.write(JSON.stringify({ named: true, seed: 1, build, players: identity.maxPlayers, rooms: 1,
            ticks: serviceLimit ? identity.maxTicks : ticks, summaryOnly: true }) + "\n");
        const ready = await read("ready");
        assert.ok(Number.isInteger(ready.port) && ready.port > 0);
        let probe;
        if (options.stalls) {
            probe = await guestLink(options.site, ready.port, guestPort => synthetic
                ? syntheticPair(options.site, ready.port, guestPort, build, room)
                : play(ready.port, guestPort));
        } else if (options.lead) {
            probe = await guestLink(options.site, ready.port, guestPort => play(ready.port, guestPort), leadProbe(options.lead));
        } else await play(ready.port);
        const created = await read("created");
        assert.equal(created.room, room);
        assert.equal(created.build, build);
        if (serviceLimit) {
            // This local relay has no independent authority to shorten its
            // clock. The players must end from Match.Finish() on their own.
            assert.equal(ready.ticks, identity.maxTicks);
            assert.equal(ready.players, identity.maxPlayers);
            say("Both players finished under the full registration limits.");
            return;
        }
        host.stdin.end("finish\n");
        const result = await read("result");
        await read("stopped");
        assert.equal((await ended)[0], 0);
        assert.equal(result.build, build);
        assert.equal(result.dispute, null);
        const reports = Buffer.from(result.reporters, "base64");
        assert.equal(reports.length, ticks);
        if (probe) {
            assert.equal(result.readyJoins, 1, "Use a current player and relay with opening inputs");
            assert.equal(reports.indexOf(3), probe.first);
        }
        if (options.stalls) {
            const { game, ...timing } = probe;
            const { down, up } = timing;
            say((synthetic ? "Synthetic" : "Unity") + " guest " + JSON.stringify(timing));
            assert.ok(up.inputs > 0 && up.missed > 0, "Upstream hold did not exercise a missed deadline");
            if (synthetic) {
                assert.equal(result.digest, game.digest);
                assert.equal(game.guestMissed, down.missed + up.missed + timing.other);
                assert.ok(down.missed > 0, "The synthetic sender should stall without decisions");
                return;
            }
            assert.ok(down.inputs > 0, "Unity stopped sending inputs while decisions were held");
        }
        const runs = reports.filter((mask, i) => mask !== reports[i - 1]);
        assert.deepEqual([...runs], reconnect ? [1, 3, 2, 3, 1, 3] : [1, 3, 2],
            "Expected uninterrupted reporting across joins and departures");
        assert.ok(reports.indexOf(3) >= (reconnect ? 150 : 12) && reports.indexOf(2) >= 100);
        if (reconnect) assert.equal(result.readyJoins, 3, "Expected readiness for the guest and both returns");
        say("All " + ticks + " ticks reported, " + reports.filter(mask => mask === 3).length + " matching ticks together.");
        if (options.lead) {
            assert.ok(reports.indexOf(2) <= probe.total.start, "Creator left too late for the comparison");
            if (trial !== null) assert.equal(probe.offered, trial === "margin", "Unexpected client offer");
            assert.equal(probe.timed, probe.offered && !options.baseline, "Unexpected relay capability");
            say("Unity lead " + JSON.stringify({ build, installation: identity.installation, trial, ...probe }));
        }
        if (probe) return; // A diagnostic run must never qualify a hosted trial.
        writeFileSync(proof, JSON.stringify(identity) + "\n");
        say(JSON.stringify(identity));
    } finally {
        if (host.exitCode === null) host.kill();
        await ended;
    }
}

if (options.integrated) {
    const { integratedTrial } = await import("./integrated-trial.mjs");
    await integratedTrial(resolve(options.site), room, build, ticks, play);
} else if (options.hosted) {
    assert.deepEqual(JSON.parse(readFileSync(proof, "utf8")), identity, "Run this installation on loopback first");
    await play();
} else {
    if (options.stalls) await local(true);
    if (registered) await local(false, true);
    await local();
}
