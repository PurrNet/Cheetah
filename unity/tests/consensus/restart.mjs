// Stop and Play on one saved Room Name. One Editor hosts a Consensus room,
// leaves Play Mode and hosts the room of that name again at once, against
// the real combined relay on loopback.
import assert from "node:assert/strict";
import { randomBytes } from "node:crypto";
import { once } from "node:events";
import { cpSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { createServer } from "node:http";
import { join, resolve } from "node:path";
import { setTimeout as wait } from "node:timers/promises";
import { arguments_, copyProject, explain, fail, launch, named, results, say, tools, withPurrNet } from "../batch.mjs";
import { combinedRelay } from "./combined-relay.mjs";
import { simulationIdentity } from "./identity.mjs";

named("Unity consensus restart");
const usage = "node unity/tests/consensus/restart.mjs --site <website> --editor <Unity> --purr <purr> --purrnet <package> --work <folder>";
const options = arguments_(["--editor", "--purr", "--purrnet", "--work", "--site", "--limit"], ["--clean"], { limit: 360 }, usage);
const { editor, purr, limit } = tools(options, usage);
if (!options.site || !options.purrnet || process.env.FLY_APP_NAME) fail(usage);

const { copy, work } = copyProject(editor, options.work, options.clean, join(import.meta.dirname, "project"), purr, "restart");
withPurrNet(editor, copy, options.purrnet);
cpSync(join(import.meta.dirname, "restart"), join(copy, "Assets/Restart"), { recursive: true });
// The largest room, of 32 players to the other trials' 8. EditorRestart.cs opens it at 30 ticks to their 60
const game = join(copy, "Assets/Game/Round.cs"), settings = readFileSync(game, "utf8");
const large = settings.replace("maxPlayers = 8", "maxPlayers = 32");
assert.notEqual(large, settings, "Round.cs has other settings than this trial changes.");
writeFileSync(game, large);
const run = (step, args, env = {}) => launch(editor, ["-projectPath", copy, ...args], {
    log: join(work, step + ".log"), limit, what: step, env: { PURR_COMMAND: purr, ...env },
});

// The name of a room that closed is free once the Editor has asked for it and
// waited three quarters of a second, and four seconds after the close at the
// latest. The balancer frees one about a second after its relay says so: a
// Play pressed sooner than that is the case, and this makes every run be it.
const AskedMs = 750, ClosedMs = 4000, ticks = 1800;

async function trial(build) {
    const key = "pk_pub_" + randomBytes(32).toString("hex");
    const room = "unity-" + randomBytes(8).toString("hex");
    const backend = await combinedRelay({ site: resolve(options.site) });
    const rooms = [];
    let failure = null, refused = 0, asked = 0;
    const watch = setInterval(() => {
        const last = rooms.at(-1);
        if (last && last.closed === undefined && !backend.active.has(last.id)) last.closed = Date.now();
    }, 10);
    const router = createServer(async (req, res) => {
        try {
            assert.equal(req.method, "GET");
            assert.equal(req.url, "/consensus/allocate", "A join would be a return to the room that was left.");
            assert.equal(req.headers.name, room);
            assert.equal(req.headers.build, build);
            assert.equal(req.headers.region, "france");
            assert.equal(req.headers.protocol, "3");
            assert.ok(req.headers.project_key === key, "The Editor used another project.");
            const last = rooms.at(-1), now = Date.now();
            if (last) {
                last.asked ??= now;
                asked++;
                if (last.closed === undefined || now < Math.min(last.asked + AskedMs, last.closed + ClosedMs)) {
                    refused++;
                    res.writeHead(409, { "content-type": "application/json", "cache-control": "no-store" });
                    res.end(JSON.stringify({ error: "PurrBalancer: Room already exists" }));
                    return;
                }
            }
            assert.ok(rooms.length < 2, "A third room was asked for.");
            const before = new Set(backend.active);
            const grant = await backend.grant({ name: room, build, create: true, players: 32, ticks });
            const made = [...backend.active].filter(id => !before.has(id));
            assert.equal(made.length, 1);
            rooms.push({ id: made[0], created: Date.now() });
            // The WebSocket alone: which link carries a match is another trial's.
            delete grant.udpPortV2;
            delete grant.udpTlsSha256;
            res.writeHead(200, { "content-type": "application/json", "cache-control": "no-store" });
            res.end(JSON.stringify(grant));
        } catch (error) {
            failure ??= error;
            res.writeHead(503).end();
        }
    });
    try {
        router.listen(0, "127.0.0.1");
        await once(router, "listening");
        const file = join(work, "restart-results.xml");
        rmSync(file, { force: true });
        const result = await run("restart", ["-runTests", "-testPlatform", "EditMode", "-testFilter", "EditorRestart",
            "-testResults", file], { PURR_CONSENSUS_PORT: String(router.address().port),
            PURR_CONSENSUS_TEST_PROJECT: key, PURR_CONSENSUS_ROOM: room });
        const tests = results(file);
        if (failure) throw failure;
        if (result.code !== 0 || tests?.total !== 1 || tests.passed !== 1)
            throw new Error((tests?.failures.join("\n") ?? "No test ran.") + "\n" + explain(result));
        const deadline = Date.now() + 15000;
        while (backend.active.size && Date.now() < deadline) await wait(50);
        assert.equal(backend.active.size, 0, "Stopping Play Mode left a room open.");
        assert.equal(rooms.length, 2, "Each Play creates a room.");
        const [first, second] = rooms;
        assert.ok(first.id !== second.id && first.closed <= second.created, "The first room closes before its name is used again.");
        // Only a reload longer than the hold finds the name free at its first request.
        if (first.asked < first.closed + ClosedMs) assert.ok(refused > 0, "The name was held and never refused.");
        say("Stop, then Play, created " + room + " twice. The first room closed " + (first.closed - first.created) +
            " ms after it was made, Play asked " + (first.asked - first.closed) + " ms later, " + asked + " times with " +
            refused + " refused, and had its room " + (second.created - first.asked) + " ms after asking.");
    } finally {
        clearInterval(watch);
        router.close();
        router.closeAllConnections();
        await backend.close();
    }
}

try {
    const built = await run("game", ["-quit", "-executeMethod", "PurrNet.Cheetah.Editor.PurrBuild.Batch"]);
    if (built.code !== 0) throw new Error(explain(built));
    await trial(simulationIdentity(copy));
} catch (error) { fail(error.stack); }
