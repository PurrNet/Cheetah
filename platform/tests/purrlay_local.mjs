// PurrLay on this machine, for tests: its balancer's HTTP
// calls and its relay's WebSocket, as PurrNet's are, read from
// purrnet-website's relay-balancer and relay/PurrLay on 2026-12-08. Only what a
// client sees: /servers, /ping, /allocate_ws and /join, every parameter a
// header; one binary message of JSON to say who connects; then a star, the
// host hearing [0][id...] joined, [1][id] left and [2][id][datagram], and
// sending [1][id][datagram] (a WebSocket host's has no delivery byte),
// [2][id] to send one away and [0] to say it's there; a player sending and
// hearing bare datagrams. Like PurrLay's: a text message closes the
// connection, a player's message of one byte is dropped, a player who says
// who it is before the host has is held unanswered, and the host leaving
// sends every player away. Host migration as PurrLay's: a host that leaves
// players behind leaves its room too, hostless, and one that leaves none
// takes it away; /migration/claim with a secret of the room (the players' only
// while it has no host) makes new secrets, counts the room's generation up and
// answers the host's; /migration/current answers the players'. A host's
// secret signs in only while the room has no host. Everything listens on
// 127.0.0.1 only.
//
//   const purrlay = await createPurrLay({ projects: { pk_test: 'proj1' } });
//   purrlay.url        the balancer, for PURR_RELAY
//   purrlay.asked      every balancer call: { path, headers }
//   purrlay.rooms      by name: { bytesIn, bytesOut, host, players, generation }
//   purrlay.removed    the names of rooms taken away, their host gone with no players left
//   purrlay.close()

import { createHash, randomBytes } from 'node:crypto';
import { createServer } from 'node:http';

const listen = server => new Promise(resolve => server.listen(0, '127.0.0.1', resolve));

// takenJoins: how many /join calls to answer as if the room were there, whatever their name (a host's code taken);
// takenAllocations: how many /allocate_ws calls to refuse as PurrLay does a code it has a room for already;
// latencyMs: how late what the relay's connections send reaches it, in order (a relay far away)
export async function createPurrLay({ projects = {}, takenJoins = 0, takenAllocations = 0, latencyMs = 0 } = {}) {
    const asked = [];
    const rooms = new Map();
    const removed = new Set();
    let ids = 0;
    const secret = () => randomBytes(16).toString('hex'); // 32 hex digits, as a GUID without its dashes
    let taken = takenJoins;
    let takenRooms = takenAllocations;

    const relay = createServer((request, response) => response.writeHead(404).end());
    // What came with the upgrade request, after its headers, is the connection's first bytes
    relay.on('upgrade', (request, socket, head) => connect(request, socket, head));
    await listen(relay);
    const relayPort = relay.address().port;

    // Pages call it too, as the balancer allows: any origin, any header
    const CORS = { 'Access-Control-Allow-Origin': '*', 'Access-Control-Allow-Methods': '*', 'Access-Control-Allow-Headers': '*' };
    const answer = (response, status, body) => {
        response.writeHead(status, { 'Content-Type': 'application/json', ...CORS });
        response.end(JSON.stringify(body));
    };
    // A project's key names it; no key is the anonymous relay; any other is refused, as the balancer does
    const tenant = (headers, response) => {
        const key = headers.project_key;
        if (key === undefined) return { name: n => n };
        if (!(key in projects)) {
            answer(response, 401, { error: 'PurrBalancer: Invalid project key' });
            return null;
        }
        return { name: n => `p:${projects[key]}:${n}` };
    };

    const balancer = createServer((request, response) => {
        const path = request.url.split('?')[0];
        if (request.method === 'OPTIONS') return response.writeHead(204, CORS).end(); // A page's preflight
        asked.push({ path, headers: { ...request.headers } });
        const h = request.headers;
        if (path === '/servers') {
            answer(response, 200, { servers: [{ apiEndpoint: url, instanceId: 'local', deploymentId: 'local', draining: false,
                host: '127.0.0.1', udpPort: 0, udpPortV2: 0, webSocketsPort: relayPort, region: 'local' }] });
        } else if (path === '/ping') {
            answer(response, 200, { ok: true });
        } else if (path === '/allocate_ws') {
            const t = tenant(h, response);
            if (!t) return;
            if (!h.name || h.region !== 'local') return answer(response, 400, { error: 'PurrBalancer: Invalid headers' });
            const name = t.name(h.name);
            if (rooms.has(name) || takenRooms-- > 0) return answer(response, 500, { error: 'Room already exists' });
            const room = { name, hostSecret: secret(), clientSecret: secret(), generation: 0,
                host: null, players: new Map(), held: [], bytesIn: 0, bytesOut: 0 };
            rooms.set(name, room);
            removed.delete(name);
            answer(response, 200, { ssl: false, secret: room.hostSecret, port: relayPort, udpPort: 0, udpPortV2: 0,
                roomName: name, migrationGeneration: room.generation });
        } else if (path === '/join') {
            const t = tenant(h, response);
            if (!t) return;
            if (!h.name) return answer(response, 400, { error: 'PurrBalancer_join: Invalid headers' });
            if (taken > 0) {
                taken--;
                return answer(response, 200, { ssl: false, secret: 'someone-elses', port: relayPort, host: '127.0.0.1', roomName: h.name });
            }
            const name = t.name(h.name);
            const room = rooms.get(name);
            if (!room) return answer(response, 404, { error: 'PurrBalancer: Room not found' });
            answer(response, 200, { ssl: false, secret: room.clientSecret, port: relayPort, udpPort: 0, udpPortV2: 0,
                host: '127.0.0.1', roomName: name, migrationGeneration: room.generation });
        } else if (path === '/migration/claim' || path === '/migration/current') {
            const t = tenant(h, response);
            if (!t) return;
            if (!h.name) return answer(response, 400, { error: 'PurrBalancer_migration: Invalid headers' });
            const room = rooms.get(t.name(h.name));
            if (!room) return answer(response, 404, { error: 'PurrBalancer: Room not found' });
            const where = { ssl: false, port: relayPort, udpPort: 0, udpPortV2: 0, host: '127.0.0.1', roomName: room.name };
            if (path === '/migration/current') {
                return answer(response, 200, { ...where, secret: room.clientSecret, generation: room.generation });
            }
            const claim = h.migration_secret ?? h.client_secret ?? h.host_secret ?? h.secret;
            if (!claim) return answer(response, 400, { error: 'Missing migration secret' });
            const refuse = (status, code, error) => answer(response, status, { error, code, generation: room.generation });
            const byHost = claim === room.hostSecret;
            if (!byHost && claim !== room.clientSecret) {
                return refuse(403, 'invalid_secret', 'Invalid migration secret: not a secret of this room, or an authorization that was used, expired or issued for another player');
            }
            if (!byHost && room.host) {
                return refuse(409, 'host_connected', 'The host of this room is still connected. A handoff needs an authorization from the host (/migration/authorize).');
            }
            const expected = h.expected_generation ?? h.previous_generation;
            if (expected !== undefined && Number(expected) !== room.generation) {
                return refuse(409, 'generation_mismatch', `Migration generation mismatch. Expected ${expected}, current ${room.generation}`);
            }
            room.hostSecret = secret();
            room.clientSecret = secret();
            room.generation++;
            const old = room.host; // A host that handed its room over goes, and the room stays
            room.host = null;
            old?.close();
            answer(response, 200, { ...where, secret: room.hostSecret, generation: room.generation });
        } else {
            answer(response, 404, { error: 'PurrBalancer: Not found' });
        }
    });
    await listen(balancer);
    const url = `http://127.0.0.1:${balancer.address().port}`;

    function connect(request, socket, head) {
        const key = request.headers['sec-websocket-key'];
        if (!key) return socket.end('HTTP/1.1 400 Bad Request\r\n\r\n');
        const accept = createHash('sha1').update(key + '258EAFA5-E914-47DA-95CA-C5AB0DC85B11').digest('base64');
        socket.write(`HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ${accept}\r\n\r\n`);
        socket.setNoDelay(true);
        const conn = { id: ++ids, socket, room: null, hosting: false, open: true,
            send: bytes => conn.open && socket.write(frame(2, bytes)), close: () => end() };
        let buffer = Buffer.alloc(0);
        const end = () => {
            if (!conn.open) return;
            conn.open = false;
            try { socket.write(frame(8, Buffer.from([0x03, 0xe8]))); } catch { /* gone */ }
            socket.end();
            left(conn);
        };
        const read = chunk => {
            buffer = Buffer.concat([buffer, chunk]);
            for (;;) {
                if (buffer.length < 2) return;
                const opcode = buffer[0] & 0x0f;
                let size = buffer[1] & 0x7f;
                let at = 2;
                if (size === 126) {
                    if (buffer.length < 4) return;
                    size = buffer.readUInt16BE(2);
                    at = 4;
                } else if (size === 127) {
                    return end(); // Bigger than a message of PurrLay's
                }
                if (!(buffer[1] & 0x80)) return end(); // A client's frames are masked
                if (buffer.length < at + 4 + size) return;
                const mask = buffer.subarray(at, at + 4);
                const payload = Buffer.from(buffer.subarray(at + 4, at + 4 + size));
                for (let i = 0; i < payload.length; i++) payload[i] ^= mask[i & 3];
                buffer = buffer.subarray(at + 4 + size);
                if (opcode === 8) return end();
                if (opcode === 9) { socket.write(frame(10, payload)); continue; }
                if (opcode !== 2) return end(); // PurrLay takes binary messages only
                message(conn, payload);
                if (!conn.open) return;
            }
        };
        socket.on('data', latencyMs ? chunk => setTimeout(() => read(chunk), latencyMs) : read);
        if (head?.length) read(head);
        socket.on('close', end);
        socket.on('error', end);
    }

    function message(conn, data) {
        if (!conn.room) {
            let hello;
            try { hello = JSON.parse(data.toString('utf8')); } catch { return conn.send(Buffer.from([4])); }
            const room = rooms.get(hello.roomName);
            if (!room) return conn.send(Buffer.from([4]));
            if (hello.clientSecret === room.hostSecret && !room.host) {
                conn.room = room;
                conn.hosting = true;
                room.host = conn;
                conn.send(Buffer.from([3]));
                for (const held of room.held.splice(0)) admit(room, held);
            } else if (hello.clientSecret === room.clientSecret) {
                conn.room = room;
                if (room.host) admit(room, conn);
                else room.held.push(conn); // Unanswered until the host is in
            } else {
                conn.send(Buffer.from([4]));
            }
            return;
        }
        const room = conn.room;
        room.bytesIn += data.length;
        if (conn.hosting) {
            if (data[0] === 1 && data.length >= 5) { // Send to one
                const to = room.players.get(data.readInt32LE(1));
                const datagram = data.subarray(5);
                if (to) {
                    to.send(datagram);
                    room.bytesOut += datagram.length;
                }
            } else if (data[0] === 2 && data.length >= 5) { // Send one away
                // Later, as PurrLay's: its kick closes the connection, and the
                // player leaves the room once that's done, after what the host
                // sends next may have been read, its own goodbye included
                const away = room.players.get(data.readInt32LE(1));
                if (away) setTimeout(() => away.close(), 50);
            }
        } else if (room.players.has(conn.id) && data.length > 1 && room.host) {
            const out = Buffer.alloc(5 + data.length);
            out[0] = 2;
            out.writeInt32LE(conn.id, 1);
            data.copy(out, 5);
            room.host.send(out);
            room.bytesOut += out.length;
        }
    }

    function admit(room, conn) {
        room.players.set(conn.id, conn);
        conn.send(Buffer.from([3]));
        const joined = Buffer.alloc(5);
        joined[0] = 0;
        joined.writeInt32LE(conn.id, 1);
        room.host.send(joined);
    }

    function left(conn) {
        const room = conn.room;
        if (!room) return;
        if (conn.hosting && room.host === conn) {
            room.host = null;
            // The host's gone: so are its players, and the room with it unless there were some, for one to take over
            const players = [...room.players.values()];
            room.players.clear();
            if (players.length === 0 && rooms.get(room.name) === room) {
                rooms.delete(room.name);
                removed.add(room.name);
            }
            for (const p of players) p.close();
        } else if (room.held.includes(conn)) {
            room.held.splice(room.held.indexOf(conn), 1);
        } else if (room.players.delete(conn.id) && room.host) {
            const out = Buffer.alloc(5);
            out[0] = 1;
            out.writeInt32LE(conn.id, 1);
            room.host.send(out);
        }
    }

    return {
        url,
        asked,
        rooms,
        removed,
        close() {
            for (const room of rooms.values()) {
                room.host?.close();
                for (const p of [...room.players.values()]) p.close();
            }
            balancer.close();
            relay.close();
            balancer.closeAllConnections?.();
            relay.closeAllConnections?.();
        },
    };
}

function frame(opcode, payload) {
    const size = payload.length;
    const head = size < 126 ? Buffer.from([0x80 | opcode, size]) : Buffer.from([0x80 | opcode, 126, size >> 8, size & 0xff]);
    return Buffer.concat([head, payload]);
}
