// Exercise a single real combined relay process with both Windows players.
// The test registry and HTTP router never run outside loopback. Grant order
// is enforced by the existing creator, late admission and rejoin signals.
import assert from "node:assert/strict";
import { randomBytes } from "node:crypto";
import { createSocket } from "node:dgram";
import { once } from "node:events";
import { createServer } from "node:http";
import { setTimeout as wait } from "node:timers/promises";
import { say } from "../batch.mjs";
import { combinedRelay } from "./combined-relay.mjs";

export async function integratedTrial(site, name, build, ticks, play) {
    const key = "pk_pub_" + randomBytes(32).toString("hex");
    const backend = await combinedRelay({ site });
    const tickets = new Set();
    const blocked = createSocket("udp4");
    let failure = null, calls = 0, attempts = 0, roomId;
    blocked.on("message", data => {
        ++attempts;
        if ([...tickets].some(ticket => data.includes(ticket) || data.includes(Buffer.from(ticket, "hex"))))
            failure = new Error("Unprotected UDP carried a ticket.");
    });
    const router = createServer(async (req, res) => {
        try {
            const i = calls++;
            assert.ok(i < 4, "Unexpected extra allocation or join.");
            const create = i === 0;
            assert.equal(req.method, "GET");
            assert.equal(req.url, create ? "/consensus/allocate" : "/consensus/join");
            assert.equal(req.headers.name, name);
            assert.equal(req.headers.build, build);
            assert.equal(req.headers.region, create ? "france" : undefined);
            assert.equal(req.headers.protocol, "3");
            assert.ok(req.headers.project_key === key, "The player used the wrong local project.");
            const grant = await backend.grant({ name, build, create, players: 2, ticks });
            if (create) [roomId] = backend.active;
            assert.match(roomId, /^consensus-3-[a-f0-9]{32}$/);
            assert.deepEqual([...backend.active], [roomId]);
            assert.ok(/^[a-f0-9]{64}$/.test(grant.ticket) && !tickets.has(grant.ticket));
            assert.equal(grant.udpPortV2, backend.udpPortV2);
            assert.ok(/^[a-f0-9]{64}$/.test(grant.udpTlsSha256));
            assert.equal(grant.host, "127.0.0.1");
            assert.equal(grant.webSocketsPort, backend.webSocketsPort);
            tickets.add(grant.ticket);
            // Start the creator with a WebSocket-only grant. Use real UDP
            // for the late guest and returning creator. Block the final UDP
            // handshake so the guest must fall back with the original grant.
            if (i === 0) {
                delete grant.udpPortV2;
                delete grant.udpTlsSha256;
            } else if (i === 3) grant.udpPortV2 = blocked.address().port;
            res.writeHead(200, { "content-type": "application/json", "cache-control": "no-store" });
            res.end(JSON.stringify(grant));
        } catch (error) {
            failure ??= error;
            res.writeHead(503).end();
        }
    });
    try {
        blocked.bind(0, "127.0.0.1");
        await once(blocked, "listening");
        router.listen(0, "127.0.0.1");
        await once(router, "listening");
        const { port } = router.address();
        try { await play(port, port, key); }
        catch (error) { throw failure ?? error; }
        if (failure) throw failure;
        assert.equal(calls, 4);
        assert.equal(tickets.size, 4);
        assert.ok(attempts > 0, "Guest did not attempt UDP before fallback.");
        const deadline = Date.now() + 15000;
        while (backend.active.size && Date.now() < deadline) await wait(50);
        assert.equal(backend.active.size, 0, "The relay left a room open.");
        assert.equal(backend.usage.size, 1);
        const [incoming, outgoing] = backend.usage.get(roomId);
        assert.ok(incoming > 0 && outgoing > 0);
        say("Both IDs survived UDP and WebSocket fallback. Closed room bytes " +
            JSON.stringify({ incoming, outgoing }));
    } finally {
        router.close();
        router.closeAllConnections();
        blocked.close();
        await backend.close();
    }
}
