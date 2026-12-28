// 3D Arena E2E multiplayer conformance page (C07_arena_multiplayer, web/tests/arena.mjs):
// runs either as host (?mode=host&relay=...) or joiner (?mode=join&room=...&relay=...) in headless Chrome,
// coordinates barriers with arena.mjs over the test server, and verifies spawn, Three.js models, movement,
// target sway, firing/hit/damage (@local + View), Restart command, and clean teardown on BOTH peers.
import { BoxGeometry, Mesh, MeshBasicMaterial, Scene, SphereGeometry } from "three";
import { Session, Simulation } from "@purrnet/three";
import { game } from "./game/game.js";
import { ArenaPlayer, arenaSeen, ArenaShot, ArenaTarget, TargetHit } from "./arena.js";

const params = new URLSearchParams(location.search);
const rounds = Number(params.get("rounds") ?? 1);
const mode = params.get("mode") === "join" ? "joiner" : "host";
const isHost = mode === "host";
const room = params.get("room") ?? "";
const relay = params.get("relay") ?? "";

const post = (path: string, body: string) =>
    fetch(`${path}${path.includes("?") ? "&" : "?"}who=${mode}`, { method: "POST", body });
const log = (line: string) => post("/log", line);
const sendEvent = (payload: Record<string, unknown>) => post("/event", JSON.stringify(payload));
const waitBarrier = async (round: number, phase: string) => {
    const response = await fetch(`/wait?phase=${round}-${encodeURIComponent(phase)}&who=${mode}`);
    if (!response.ok) throw new Error(`barrier "${phase}" failed with ${response.status}`);
};

let finished = false;
async function finish(code: number, line: string) {
    if (finished) return;
    finished = true;
    await log(line).catch(() => {});
    await post("/result", String(code)).catch(() => {});
}

function check(what: string, ok: boolean, detail = "") {
    if (!ok) throw new Error(`${what}${detail ? `: ${detail}` : ""}`);
    void log(`ok: ${what}`);
}

const scene = new Scene();
const playerGeo = new BoxGeometry(0.8, 1.0, 0.8);
const playerMat = new MeshBasicMaterial({ color: 0x3b82f6 });
const targetGeo = new BoxGeometry(1.0, 1.4, 0.4);
const targetMat = new MeshBasicMaterial({ color: 0xef4444 });
const shotGeo = new SphereGeometry(0.2);
const shotMat = new MeshBasicMaterial({ color: 0xfacc15 });

let pumpId: ReturnType<typeof setInterval> | null = null;
let frameError: Error | null = null;
let waiter: (() => void) | null = null;

function stopPump() {
    if (pumpId !== null) {
        clearInterval(pumpId);
        pumpId = null;
    }
}

const wasmBytes = () => (window.Purr as { memory(): WebAssembly.Memory }).memory().buffer.byteLength;
// Bounded even on a long run. Each bin covers 0.1 ms, with an overflow bin.
const frameTimes = new Uint32Array(10001);
let frames = 0, maxFrameMs = 0;
function percentile(fraction: number) {
    let remaining = Math.ceil(frames * fraction);
    for (let bin = 0; bin < frameTimes.length; bin++) {
        remaining -= frameTimes[bin]!;
        if (remaining <= 0) return Math.min(bin / 10, Number(maxFrameMs.toFixed(2)));
    }
    throw new Error("no frame time samples");
}
function startPump(sim: Simulation) {
    pumpId = setInterval(() => {
        try {
            const before = performance.now();
            sim.frame();
            const elapsed = performance.now() - before;
            maxFrameMs = Math.max(maxFrameMs, elapsed);
            frameTimes[Math.min(frameTimes.length - 1, Math.round(elapsed * 10))]!++;
            ++frames;
            waiter?.();
        } catch (err) {
            frameError = err instanceof Error ? err : new Error(String(err));
            stopPump();
            waiter?.();
        }
    }, 16);
}

function until(what: string, ready: () => boolean, timeoutMs = 25000): Promise<void> {
    if (frameError) return Promise.reject(frameError);
    if (ready()) return Promise.resolve();
    return new Promise((resolve, reject) => {
        const timer = setTimeout(() => {
            waiter = null;
            reject(new Error(`${what}: timed out after ${timeoutMs}ms`));
        }, timeoutMs);
        waiter = () => {
            if (frameError) {
                clearTimeout(timer);
                waiter = null;
                reject(frameError);
                return;
            }
            if (ready()) {
                clearTimeout(timer);
                waiter = null;
                resolve();
            }
        };
    });
}

let sim: Simulation | null = null;
try {
    if (!isHost && !room) throw new Error("joiner page requires ?room=<code>");
    // Count requests synchronously, before a relay retry could mask a second startup join.
    let joins = 0;
    const originalFetch = window.fetch;
    if (!isHost) window.fetch = (input, init) => {
        if (String(input) === relay.replace(/\/+$/, "") + "/join") joins++;
        return originalFetch(input, init);
    };
    sim = await Simulation.load(game, {
        scene,
        desyncCheck: rounds > 1,
        ...(relay ? { relay } : {}),
        hosting: "player-hosted",
        print: () => {},
        printErr: (line: string) => {
            void log(`stderr: ${line}`);
            frameError ??= new Error(line);
        },
    });

    sim.models(ArenaPlayer, () => new Mesh(playerGeo, playerMat));
    sim.models(ArenaTarget, () => new Mesh(targetGeo, targetMat));
    sim.models(ArenaShot, () => new Mesh(shotGeo, shotMat));

    const answer = isHost ? Session.open() : Session.join(room); // What each says is checked once it's in the match
    if (!isHost) {
        window.fetch = originalFetch;
        check("the invite and immediate Session.join share one relay request", joins === 1, String(joins));
    }

    startPump(sim);

    if (isHost) {
        await until("host room code", () => sim!.status.state === "connected" && Session.room.length > 0);
        check("host opened room", Session.room.length > 0, Session.room);
        await sendEvent({ type: "room", room: Session.room });
    }

    const answered = await answer;
    check(`the awaited ${isHost ? "open" : "join"} says it went well, with the room`,
        answered.ok && answered.room === Session.room && (isHost || answered.room === room), JSON.stringify(answered));

    // Phase 1: Both peers connected, 2 players and 3 targets spawned with Three.js Mesh models and @view running
    await until("connected with 2 players and 3 targets", () => {
        if (sim!.status.state !== "connected" || sim!.status.player < 1) return false;
        const players = sim!.entities(ArenaPlayer);
        const targets = sim!.entities(ArenaTarget);
        if (players.length !== 2 || targets.length !== 3) return false;
        return players.every(p => sim!.modelOf(p) instanceof Mesh && sim!.modelOf(p)!.parent === scene && p.viewFrames > 0)
            && targets.every(t => sim!.modelOf(t) instanceof Mesh && sim!.modelOf(t)!.parent === scene && t.viewFrames > 0);
    });

    const players = sim.entities(ArenaPlayer);
    const targets = sim.entities(ArenaTarget);
    const p1 = players.find(p => p.owner === 1);
    const me = players.find(p => p.isOwner);
    check("connected with 2 ArenaPlayers and 3 ArenaTargets", players.length === 2 && targets.length === 3 && !!p1 && !!me);
    check("ownership matches host/joiner role", isHost ? me === p1 : me !== p1,
        `player=${sim.status.player}, p1.owner=${p1?.owner}, me.owner=${me?.owner}`);

    if (!isHost && rounds === 1) {
        // Measure the guest's reported network round trip, independent of browser launch and join time.
        // Skip the initial zero and use a median so one slow loopback frame can't satisfy the test.
        const pings: number[] = [];
        await until("guest ping samples after joining with latency=80", () => {
            const { ping } = sim!.status;
            if (ping > 0) pings.push(ping);
            return pings.length === 15;
        });
        const median = pings.sort((a, b) => a - b)[7]!;
        check(`guest invite adds 80 ms each way (median ${median} ms)`, median >= 160, pings.join(", "));
    }

    const p1Start = { x: p1!.position.x, z: p1!.position.z };
    const initialBytes = wasmBytes();
    let completed = 0; // Counted while both are in the match: one that has left ends it for the other
    for (let round = 1; round <= rounds; ++round) {
        arenaSeen.hits.length = arenaSeen.views.length = 0;
        const targetStart = new Map(targets.map(t => [t, t.position.x]));
        await sendEvent({ round, type: "spawned", player: sim.status.player });
        await waitBarrier(round, "move");

        // Phase 2: Input movement (Peer 1 drives WASD) + swaying targets verified on BOTH peers
        if (isHost) {
            window.dispatchEvent(new KeyboardEvent("keydown", { code: "KeyD", key: "d" }));
            window.dispatchEvent(new KeyboardEvent("keydown", { code: "KeyW", key: "w" }));
        }
        try {
            await until("peer 1 movement replicated and model synced", () => {
                const model = sim!.modelOf(p1!);
                return p1!.position.x > p1Start.x + 1.0
                    && p1!.position.z > p1Start.z + 1.0
                    && !!model && model.position.x > p1Start.x + 1.0 && model.position.z > p1Start.z + 1.0;
            });
        } finally {
            if (isHost) {
                window.dispatchEvent(new KeyboardEvent("keyup", { code: "KeyD", key: "d" }));
                window.dispatchEvent(new KeyboardEvent("keyup", { code: "KeyW", key: "w" }));
            }
        }
        check("player 1 moved via input and synced to Three.js model",
            p1!.position.x > p1Start.x + 1.0 && p1!.position.z > p1Start.z + 1.0,
            `from (${p1Start.x.toFixed(2)}, ${p1Start.z.toFixed(2)}) to (${p1!.position.x.toFixed(2)}, ${p1!.position.z.toFixed(2)})`);

        await until("targets sway across ticks", () =>
            targets.some(t => Math.abs(t.position.x - targetStart.get(t)!) > 0.25));
        check("targets sway smoothly across ticks", true);

        await sendEvent({ round, type: "moved" });
        await waitBarrier(round, "fire");

        // Phase 3: Firing, projectile hit, target damage, @local TargetHit & View(() => ...) verified on BOTH peers
        if (isHost) {
            window.dispatchEvent(new KeyboardEvent("keydown", { code: "Space", key: " " }));
            try {
                await until("host shot fired", () => p1!.shotsFired >= 1);
            } finally {
                window.dispatchEvent(new KeyboardEvent("keyup", { code: "Space", key: " " }));
            }
        }

        await until("shot hits swaying target on this peer", () =>
            p1!.shotsFired >= 1
            && p1!.hits >= 1
            && p1!.score >= 100
            && targets.some(t => t.hp < t.maxHp && sim!.modelOf(t)?.userData.hp === t.hp)
            && arenaSeen.hits.length >= 1
            && arenaSeen.views.length >= 1);

        const firstHit = arenaSeen.hits[0]!;
        const firstView = arenaSeen.views[0]!;
        check("shot damaged target and updated score/hits",
            p1!.shotsFired >= 1 && p1!.hits >= 1 && p1!.score >= 100 && targets.some(t => t.hp < t.maxHp),
            `shots=${p1!.shotsFired}, hits=${p1!.hits}, score=${p1!.score}`);
        check("TargetHit @local handler and View(() => ...) fired",
            firstHit instanceof TargetHit && firstHit.damage === 1 && firstHit.by === p1 && firstView.hp < 3,
            `localHits=${arenaSeen.hits.length}, viewHits=${arenaSeen.views.length}, hp=${firstView.hp}`);

        await sendEvent({ round, type: "hit" });
        await waitBarrier(round, "restart");

        // Phase 4: Restart command (sent by Joiner across PurrLay) resets scores, positions, and target HP on BOTH peers
        if (!isHost) {
            me!.restart();
        }

        await until("restart command resets targets, scores, and player positions", () =>
            ArenaPlayer.restarts === round
            && sim!.entities(ArenaShot).length === 0 && scene.children.length === 5
            && sim!.entities(ArenaTarget).every(t => t.hp === t.maxHp && sim!.modelOf(t)?.userData.hp === t.maxHp)
            && sim!.entities(ArenaPlayer).every(p => p.score === 0 && p.hits === 0 && p.shotsFired === 0)
            && Math.abs(p1!.position.x - p1Start.x) < 0.2
            && Math.abs(p1!.position.z - p1Start.z) < 0.2);
        check("Restart command restored all targets to full HP and reset players/scores", true);

        await sendEvent({ round, type: "restarted" });
        await waitBarrier(round, "done");

        check("both players and all targets remain connected", sim.status.state === "connected"
            && sim.entities(ArenaPlayer).length === 2 && sim.entities(ArenaTarget).length === 3);
        completed = ArenaPlayer.restarts;
        await sendEvent({ round, type: "checked" });
        await waitBarrier(round, "next"); // Neither leaves before the other has looked
    }
    if (frameError) throw frameError;
    await sendEvent({ type: "summary", rounds: completed, frames, maxFrameMs,
        p95: percentile(0.95), p99: percentile(0.99), initialBytes, wasmBytes: wasmBytes() });
    stopPump();
    sim.close();
    check("sim.close() removed all Three.js models", scene.children.length === 0, `${scene.children.length} left`);
    await finish(0, "passed");
} catch (error) {
    stopPump();
    try { sim?.close(); } catch { /* ignore */ }
    await finish(1, `FAILED: ${error instanceof Error ? error.stack ?? error.message : String(error)}`);
}
