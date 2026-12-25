// Loopback only. Hold nine ticks of traffic in one direction while the
// other direction and the actual relay continue. Count the guest's own
// inputs and late bits without recording input values or admission data.
import assert from "node:assert/strict";
import { once } from "node:events";
import { createRequire } from "node:module";
import { resolve } from "node:path";
import { pathToFileURL } from "node:url";

const host = "127.0.0.1";
const url = port => "ws://" + host + ":" + port;

// The same driver as the public trial, on the fixture's named local
// room. No ticket, project key, TLS endpoint or public balancer.
export async function syntheticPair(site, port, guestPort, build, room) {
    const { race } = await import(pathToFileURL(resolve(site, "scripts/consensus-hosting-race.ts")));
    let first = true, guestMissed = 0;
    const access = {
        build, ready: true, batch: true,
        grant: async () => undefined,
        onDecision(slot, tick, sent, received, missed) {
            if (slot === 1 && missed) guestMissed++;
        },
        open() {
            const socket = new WebSocket(url(first ? port : guestPort));
            first = false;
            return socket;
        },
    };
    const game = await race(access, room, 0, 500);
    const result = await game.finished;
    assert.equal(result.readyInputs, 6);
    return { digest: result.digest, guestMissed };
}

function inputs(data) {
    if (data[0] === 0x10) return 1;
    if (data[0] !== 0x17) return 0;
    let count = 0, at = 2;
    for (let i = 0; i < data[1]; ++i) {
        const size = data[at];
        if (size) count++;
        at += 4 + (size || 8); // A zero length is a hash report.
    }
    assert.equal(at, data.length);
    return count;
}

// A 600-tick trial needs at most two bytes for the tick number.
export function decision(data) {
    const start = data[0] === 0x8a ? 2 : 1;
    const low = data.readUInt8(start);
    const at = start + (low < 128 ? 1 : 2);
    const tick = low < 128 ? low : (low & 127) + 128 * data.readUInt8(start + 1);
    const mask = data.readUInt8(at + 1 + 2 * data[at]);
    return { tick, missed: !!(mask & 2) };
}

export function observe(now = () => performance.now()) {
    const down = { start: 200, inputs: 0, missed: 0 };
    const up = { start: 400, inputs: 0, missed: 0 };
    let hold, began, first, next, other = 0;
    const pending = [], firstOtherTicks = [];
    return {
        forward(fromRelay, data, send) {
            if (fromRelay && (data[0] === 0x82 || data[0] === 0x8a)) {
                const { tick, missed } = decision(data);
                if (first === undefined) {
                    assert.ok(tick < down.start, "Guest joined too late for the first hold");
                    first = next = tick;
                }
                assert.equal(tick, next, "Guest live stream skipped or repeated a decision");
                next = tick + 1;
                if (hold && tick === hold.start + 9) {
                    hold.elapsedMs = +(now() - began).toFixed(2);
                    hold = undefined;
                    for (const deliver of pending.splice(0)) deliver();
                }
                if (tick === down.start || tick === up.start) {
                    hold = tick === down.start ? down : up;
                    began = now();
                }
                if (missed) {
                    // Include the outstanding inputs just after release.
                    const phase = [down, up].find(p => tick >= p.start && tick < p.start + 30);
                    if (phase) phase.missed++;
                    else if (++other <= 8) firstOtherTicks.push(tick);
                }
            }
            if (!fromRelay && hold) hold.inputs += inputs(data);
            if (hold === (fromRelay ? down : up)) {
                assert.ok(pending.length < 256, "Too many packets during a nine-tick hold");
                pending.push(send);
            } else send();
        },
        result() {
            assert.equal(next, 600);
            assert.ok(down.elapsedMs > 0 && up.elapsedMs > 0 && pending.length === 0);
            return { first, down, up, other, firstOtherTicks };
        },
    };
}

export async function guestLink(site, port, play, observer = observe()) {
    const { WebSocket, WebSocketServer } = createRequire(resolve(site, "package.json"))("ws");
    const server = new WebSocketServer({ host, port: 0, maxPayload: 4096, perMessageDeflate: false });
    await once(server, "listening");
    let upstream, failure;
    server.on("connection", guest => {
        if (upstream) return guest.terminate();
        guest.pause();
        const relay = new WebSocket(url(port), { perMessageDeflate: false, maxPayload: 4096 });
        upstream = relay;
        const stop = error => {
            failure ??= error;
            relay.terminate();
            guest.terminate();
        };
        for (const [from, to] of [[guest, relay], [relay, guest]]) {
            from.on("error", stop);
            from.on("close", () => to.close());
            from.on("message", (data, binary) => {
                try {
                    assert.ok(binary);
                    observer.forward(from === relay, data, () => to.send(data));
                } catch (error) { stop(error); }
            });
        }
        relay.once("open", () => guest.resume());
    });
    try {
        const game = await play(server.address().port);
        if (failure) throw failure;
        return { ...observer.result(), game };
    } finally {
        observer.dispose?.();
        upstream?.terminate();
        for (const client of server.clients) client.terminate();
        await new Promise(done => server.close(done));
    }
}
