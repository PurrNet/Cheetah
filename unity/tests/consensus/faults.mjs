import assert from "node:assert/strict";
import { spawn } from "node:child_process";
import { once } from "node:events";
import { existsSync, truncateSync } from "node:fs";
import { join } from "node:path";
import { createInterface } from "node:readline";

// Two real v3 WebSockets on the approved Unity game. Send no race commands
// and deliberately claim made-up hashes. Neither connection is trusted.
export async function faults(relay, worker) {
    let reference;
    for (const mode of ["interrupted", "dispute", "unanimous"]) {
        const name = "recovery", seed = 41, ticks = mode === "interrupted" ? 600 : 90;
        const trial = worker.trial({ seed, name, ticks, players: 2, extended: true });
        const host = spawn("dotnet", [relay, "--consensus-local"], {
            stdio: ["pipe", "pipe", "inherit"], windowsHide: true, timeout: 20000,
            env: { ...process.env, RELAY_LISTEN_LOOPBACK: "true" },
        });
        const ended = once(host, "close");
        const lines = createInterface({ input: host.stdout })[Symbol.asyncIterator]();
        const clients = [];
        async function read(type) {
            const { value, done } = await lines.next();
            if (done) throw new Error("Relay stopped before " + type);
            const row = JSON.parse(value);
            assert.equal(row.type, type);
            return row;
        }
        try {
            host.stdin.write(JSON.stringify({ named: true, seed, ticks, rooms: 1, players: 2, build: trial.build,
                archive: trial.archive, notifyPlaying: true, notifySealed: true }) + "\n");
            const ready = await read("ready");
            assert.equal(ready.sealedArchive, 1, "Rebuild PurrLay with private replay handoff support.");
            for (let p = 0; p < 2; p++) {
                const ws = new WebSocket("ws://127.0.0.1:" + ready.port + "/");
                ws.binaryType = "arraybuffer";
                ws.onmessage = event => {
                    const packet = Buffer.from(event.data);
                    if (packet[0] !== 0x82 || ws.readyState !== WebSocket.OPEN) return;
                    const report = Buffer.alloc(13, mode === "dispute" && p ? 0x77 : 0x33);
                    report[0] = 0x13;
                    // This test uses the first 90 ticks. Their varints are one byte.
                    if (packet[1] >= 90) return;
                    report.writeUInt32LE(packet[1], 1);
                    ws.send(report);
                };
                clients.push(ws);
            }
            await Promise.all(clients.map(ws => once(ws, "open")));
            const hello = create => Buffer.from(JSON.stringify({ protocol: 2, recovery: 3, capacity: 4, create,
                room: name, build: trial.build }));
            clients[0].send(hello(true));
            await read("created");
            clients[1].send(hello(false));
            await read("playing"); // Both slots reported tick 60.
            if (mode !== "interrupted") await read("sealed");
            if (mode === "dispute") {
                host.stdin.end("finish\n");
                const result = await read("result");
                assert.equal(result.dispute, 0);
                assert.equal(result.record, null);
                await read("stopped");
                assert.equal((await ended)[0], 0);
            } else {
                // In the unanimous case, lose the relay after the handoff but
                // before finish. In the interrupted case there is no handoff.
                assert.ok(host.kill());
                await ended;
            }
            if (mode === "interrupted") {
                assert.throws(trial.recover, { code: "ENOENT" });
                assert.ok(!existsSync(join(trial.archive.directory, trial.archive.id + ".json")));
                continue;
            }
            const { state, hashes } = trial.recover();
            assert.equal(state.applied, ticks);
            assert.equal(state.players, 2);
            assert.equal(state.ready, 0);
            for (let i = 0; i < hashes.length; i += 8)
                assert.notEqual(hashes.readBigUInt64LE(i), 0x3333333333333333n);
            if (reference) assert.deepEqual(hashes, reference);
            reference = hashes;
            assert.deepEqual(trial.recover().hashes, hashes, "Retry from the same receipt must reproduce every hash");
            truncateSync(join(trial.archive.directory, trial.archive.id + ".bin"), 1);
            trial.refuseCorrupt();
        } finally {
            if (host.exitCode == null) host.kill();
            for (const ws of clients) ws.close();
            await Promise.allSettled([ended]);
            trial.dispose();
        }
    }
}
