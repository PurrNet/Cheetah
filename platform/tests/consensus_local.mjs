// PurrLay's Consensus on this machine, for tests: its balancer's calls and its relay's
// WebSocket as a client sees them, as PurrNet's are, read from purrnet-website's relay-balancer/consensus.ts and
// relay/PurrLay/Consensus on 2026-12-21. The balancer gives a ticket for one connection: /consensus/allocate opens a
// room, /consensus/join enters one, every parameter a header. The relay hears one message of JSON with the ticket,
// answers with the player's seat token (0x84) and the match (0x80), then closes the match's ticks as they come due (0x82):
// who joined and left, everyone's inputs, their commands in order. A player who comes late asks for the ticks before,
// a page at a time (0x15, answered with 0x81 and 0x87). There are no checkpoints, and hashes that differ are only noted (`apart`), for a test to say: the world a
// player comes back with (0x1a) is let go, as a relay that keeps no marks does, and it reads the ticks as anyone. A seat is its
// token's again, however its player went, and also while the connection before is still there. A room nobody is in goes at once where each of them said goodbye (0x19). Everything listens on 127.0.0.1 only.

import { createHash, randomBytes } from 'node:crypto';
import { createServer } from 'node:http';

import { createRelayUdp } from './relay_udp.mjs';

const listen = server => new Promise(resolve => server.listen(0, '127.0.0.1', resolve));
const sha256 = (...parts) => parts.reduce((h, p) => h.update(p), createHash('sha256')).digest();
const varint = n => {
    const out = [];
    for (; n > 127; n = Math.floor(n / 128)) out.push(n % 128 | 128);
    out.push(n);
    return Buffer.from(out);
};
const TICKS = 216000;
const COMMANDS = 16; // That one tick takes, as the relay's: a player refuses a tick with more (PURR_COMMANDS_PER_TICK)
const CORS = { 'Access-Control-Allow-Origin': '*', 'Access-Control-Allow-Methods': '*', 'Access-Control-Allow-Headers': '*' };

// projects: the public keys there are. unlinked: whether an editor with no project gets rooms, apart from theirs (a room's
// name in `rooms` then begins with `unlinked:`). registered: the builds the project has, or null for any. regions: every region,
// `without` the ones with no Consensus, `says` a balancer that lists which, `slow` the ones whose ping never answers, `away` the milliseconds the others' take,
// `hosts` the hosts of those whose relay isn't on this machine, `unlisted` how many times to list none at first. taken: how many rooms to say are there
// already. batches: whether a frame's messages may come as one. sized: whether it takes more than 8 players, inputs over
// 64 bytes and another rate than 60, as a relay from before 2026-12-21 doesn't. piece: the most of a message sent whole;
// a longer one goes in parts. warmup: how long, in milliseconds, before the first
// tick. strays: how many commands of an opening come before that tick, the others 400 ms on. redirect: where every call is sent instead. down: the
// relay takes no connection. kept: rooms whose name in `rooms` begins with one of these go on with nobody in them, as if somebody were.
// tools: whether it passes on what development tools say to each other (0x1b, 0x90, 0x91), and has whoever joins ask with the
// build most of its players say they run (0x1c), as a relay from before 2026-12-24 doesn't.
// packets: whether it passes on what players' machines send each other beside the match (0x1f, 0x20, 0x94), as a relay from
// before 2026-12-30 doesn't. `passed` counts those it did.
// early: whether it tells players the others' inputs before their ticks close, in a room whose opener takes it, as a relay from
// before 2026-12-29 doesn't: `told` then counts those it told, `leftOut` the ones it left out of a closed tick for it, `guessed` those
// that came as ones the others guess right, and `hellos` has what each player's hello said of it.
// ends: the ticks its matches have, after which it says so (0x83) and closes their players a while later, as the relay does.
// matches: the ones a studio's server made, by their IDs of 32 hex digits, each `{ players, build, over }`. A pass to one is
// its room's name m_<ID>, the player's seat in two digits and a proof of 22 characters, which here is any.
// udp: whether a ticket names the relay's UDP port as well, with createRelayUdp's options (relay_udp.mjs), or null.
// loose: whether it takes messages beside the stream of whoever comes by either (0x95), as a relay from before 2026-12-31
// doesn't: `loosely` then counts the inputs that came so, `letters` the messages they came in, `thin` those of them without an
// input of the three ticks before their newest though it came before, and `inOrder` the inputs on the stream.
// webrtc: what a page's offer is answered with, a function of the offer and the relay's address, or null for no WebRTC.
// grant: what a ticket says instead of what it would.
// older: the relay takes whoever comes with no ticket and has matches of two players and 600 ticks, as one on this machine
// started with --consensus-local has them, whose welcome is an older one. late: how many hellos it answers only once their player closes.
// silence: whether a player it hears nothing of for the timeout the room's opener said leaves the match until it does, as a
// relay from before 2026-12-31 doesn't: `silent` then counts them, and `timeouts` has what each player's hello said.
// seats: whether somebody new gets the seat of whoever left for good first once every one had a player, as a relay from
// before 2026-12-31 doesn't: `reseated` then counts them. One who was lost keeps theirs, as they do there for two minutes.
// free: how many seats of a room are there for who comes, the others being somebody's who is away, or null for all.
// margins: whether it says how early each input really came, as the relay does, or the same of all. pressed: called
// with a seat and the message its input came in, each time a key goes down or up (the last byte of the test's game's).
// lates: how each player said it joins. refuses: the reason a late player hears instead of the ticks.
// A test changes any of them as it goes. `over` counts the players of each way in.
export async function createConsensus(options = {}) {
    const lay = { projects: [], registered: null, unlinked: true, regions: ['local'], without: [], says: false, slow: [], away: {}, hosts: {}, unlisted: 0, taken: 0, batches: true, sized: true, piece: 1200, warmup: 150, strays: Infinity,
        redirect: null, down: false, kept: [], tools: true, early: true, packets: true, passed: 0, loose: true, silence: true, silent: 0, seats: true, reseated: 0, free: null, timeouts: [], margins: false, loosely: 0, letters: 0, thin: 0, inOrder: 0, matches: {}, udp: null, webrtc: null, older: false, late: 0, over: { udp: 0, websocket: 0, webrtc: 0 }, ...options, asked: [], lates: [], rooms: new Map(), batched: 0, plain: 0, reports: 0, apart: undefined, farewells: 0, parted: 0, claims: 0, whispers: 0, told: 0, leftOut: 0, guessed: 0, hellos: [] };
    const tickets = new Map();

    const relay = createServer((request, response) => response.writeHead(404).end());
    relay.on('upgrade', connect);
    await listen(relay);
    const port = relay.address().port;
    const direct = lay.udp && await createRelayUdp(link => {
        const conn = { open: true, over: 'udp', send: link.send, sendLoose: link.sendLoose, key: link.openLoose, close: () => {
            link.close();
            end();
        } };
        const end = () => {
            if (!conn.open) return;
            conn.open = false;
            left(conn);
        };
        return { message: bytes => conn.open && message(conn, bytes), loose: bytes => conn.open && loosely(conn, bytes), leaving: () => conn.answer?.(), ended: end };
    }, lay.udp);

    // A region's answer, as far after those of the nearer ones as it's further `away`: on a busy machine this program can stand
    // still for longer than that, and would answer them all at once
    const ponged = {};
    function pong(region, asked, response, answer) {
        const away = lay.away[region] ?? 0;
        const nearer = lay.regions.filter(r => !lay.slow.includes(r) && lay.away[r] < away).map(r => (ponged[r] ?? Infinity) + away - lay.away[r]);
        const left = Math.max(asked + away, ...nearer) - performance.now();
        if (left > 0) return setTimeout(pong, Math.min(left, 20), region, asked, response, answer);
        response.on('finish', () => { ponged[region] = performance.now(); });
        answer();
    }

    const balancer = createServer((request, response) => {
        const path = request.url.split('?')[0];
        const answer = (status, body) => {
            response.writeHead(status, { 'Content-Type': 'application/json', ...CORS });
            response.end(JSON.stringify(body));
        };
        if (request.method === 'OPTIONS') return response.writeHead(204, CORS).end();
        lay.asked.push({ path, headers: { ...request.headers } });
        if (lay.redirect) return response.writeHead(302, { location: lay.redirect, ...CORS }).end();
        // A relay's own, which a client asks itself: through the balancer it would hear how far the balancer is
        const ping = /^\/at\/([^/]+)\/ping$/.exec(path);
        if (ping) return lay.slow.includes(ping[1]) ? undefined : pong(ping[1], performance.now(), response, () => answer(200, { ok: true }));
        if (path === '/servers') {
            if (lay.unlisted-- > 0) return answer(200, { servers: [] });
            return answer(200, { servers: lay.regions.map(region => ({ region, instanceId: 'at-' + region, host: lay.hosts[region] ?? '127.0.0.1',
                apiEndpoint: lay.url + '/at/' + region, webSocketsPort: port, udpPort: 0, draining: false, ...(lay.says ? { consensus: !lay.without.includes(region) } : {}) })) });
        }
        if (request.method === 'POST' && lay.webrtc && /^\/relay\/[0-9a-f]{32}\/webrtc\/offer$/.test(path)) {
            let body = '';
            request.on('data', chunk => { body += chunk; }).on('end', async () => {
                const sdp = await lay.webrtc(JSON.parse(body).sdp, `ws://127.0.0.1:${port}/?webrtc`);
                answer(sdp ? 200 : 503, sdp ? { type: 'answer', sdp } : { error: 'No gateway.' });
            });
            return;
        }
        const create = path === '/consensus/allocate';
        if (!create && path !== '/consensus/join') return answer(404, { error: 'Unknown route.' });
        const h = request.headers;
        const unlinked = !h.project_key && lay.unlinked && /^([2-9]|[1-5]\d|6[0-4])$/.test(h.unlinked_players ?? '');
        if (!unlinked && !lay.projects.includes(h.project_key)) return answer(401, { error: 'Unknown project.' });
        const made = /^m_([0-9a-f]{32})/.exec(h.name ?? ''), pass = /^m_[0-9a-f]{32}_(\d\d)_[\w-]{22}$/.exec(h.name ?? '');
        const match = made && !unlinked ? lay.matches[made[1]] : undefined, seat = pass ? Number(pass[1]) : undefined;
        if (made && (!match || !pass || seat >= match.players)) return answer(403, { error: 'This pass is not for a match of this game. Ask for a new one.' });
        if (match?.build && match.build !== h.build) return answer(403, { error: 'This match is for another version of the game. Update the game.' });
        if (!unlinked && lay.blocked) return answer(403, { error: 'This version of the game is out of date. Update the game.', code: 'build_blocked' });
        const name = unlinked ? 'unlinked:' + h.name : match ? made[0] : h.name;
        if (h.protocol !== '3' || !/^[0-9a-f]{64}$/.test(h.build ?? '') || !h.name) return answer(400, { error: 'Invalid.' });
        const room = lay.rooms.get(name);
        if (create) {
            if (room || lay.taken-- > 0) return answer(409, { error: 'Room already exists.' });
            if (match?.over) return answer(410, { error: 'This match is over.' });
            if (!lay.regions.includes(h.region) || lay.without.includes(h.region)) return answer(503, { error: 'Unavailable.' });
            if (!unlinked && lay.registered && !lay.registered.includes(h.build)) {
                lay.refused?.(h.build);
                return answer(428, { code: 'build_required' });
            }
            makeRoom(name, { ...h, name: match ? name : h.name }, match);
        } else {
            if (!room) return answer(404, { error: 'Room not found.' });
            if (room.build !== h.build) return answer(409, { error: 'Another build.' });
        }
        const ticket = randomBytes(32).toString('hex');
        tickets.set(ticket, { name, seat });
        answer(200, { protocol: 3, build: h.build, host: '127.0.0.1', webSocketsPort: port, roomName: h.name, ticket,
            ...direct && { udpPortV2: direct.port, udpTlsSha256: direct.pin },
            ...lay.webrtc && { webRtcUrl: `${lay.url}/relay/${'ab'.repeat(16)}/webrtc/offer` }, ...lay.grant });
    });
    await listen(balancer);
    lay.url = `http://127.0.0.1:${balancer.address().port}`;
    lay.port = port;

    function makeRoom(key, { name, build, region }, match) {
        lay.rooms.set(key, { key, name, build, region, match, came: 0, capacity: 0, seats: [], tick: 0, chain: Buffer.alloc(32), rows: [],
            hashes: [], events: [], commands: [], seed: 1 + randomBytes(3).readUIntBE(0, 3), timer: null });
    }

    // A tick of the room: what everyone hears of it, and what a late player is given of it
    function closeTick(room) {
        // Who said nothing for so long is out of the match, whose ticks they go on hearing. The room's own standstill is
        // nobody's: only while it hears somebody does it count
        const heard = performance.now() - room.heardAt < 1000;
        for (const c of room.seats) {
            if (!heard || !room.timeout || c?.live !== true || ++c.quiet <= room.timeout * room.rate) continue;
            room.events.push(1, c.slot);
            Object.assign(c, { live: 'away', before: null, hearsFrom: undefined });
            lay.silent++;
        }
        // In the order they came
        for (const c of room.seats.filter(s => s?.live === 'next').sort((a, b) => a.came - b.came)) {
            c.live = true;
            room.events.push(c.anew ? 2 : 0, c.slot);
            c.anew = false;
        }
        const active = room.seats.filter(c => c?.live === true);
        if (room.early) return closeCompact(room, active);
        const late = Buffer.alloc(Math.ceil(room.capacity / 8));
        const inputs = [];
        for (const c of active) {
            const input = c.inputs.get(room.tick);
            c.inputs.delete(room.tick);
            if (input) inputs.push(Buffer.from([input.length]), input);
            else late[c.slot >> 3] |= 1 << (c.slot & 7);
        }
        const commands = room.commands.splice(0, COMMANDS);
        const row = Buffer.concat([varint(room.tick), Buffer.from([room.events.length / 2, ...room.events]), late, ...inputs,
            Buffer.from([commands.length]),
            ...commands.flatMap(c => [Buffer.from([c.slot]), varint(c.sequence), Buffer.from([c.data.length]), c.data])]);
        room.events = [];
        room.rows.push(row);
        room.chain = sha256(room.chain, row);
        room.tick++;
        for (const c of hearing(room)) say(c, Buffer.concat([Buffer.from([0x82]), row]));
    }

    const hearing = room => room.seats.filter(c => c?.live === true || c?.live === 'away');

    // The same where inputs are told early: only what changed is in the row, and those who were told an input aren't sent it again
    function closeCompact(room, active) {
        const tick = room.tick++, events = room.events, commands = room.commands.splice(0, COMMANDS), changed = [];
        const mask = seats => {
            const bits = Buffer.alloc(Math.ceil(room.capacity / 8));
            for (const c of seats) bits[c.slot >> 3] |= 1 << (c.slot & 7);
            return seats.length ? bits : Buffer.alloc(0);
        };
        const late = [], same = [];
        for (const c of active) {
            const input = c.inputs.get(tick);
            if (tick % 300 === 0) c.before = null;
            c.margin = !input ? 255 : !lay.margins ? 40 : Math.min(254, Math.floor((performance.now() - c.times.get(tick)) * 16 * room.rate / 1000));
            c.times.delete(tick);
            if (!input) late.push(c);
            else if (c.before?.equals(input)) same.push(c);
            else changed.push({ c, input, told: c.told.get(tick) === input });
            c.before = input ?? null;
            c.inputs.delete(tick);
            c.told.delete(tick);
        }
        const flags = (events.length ? 1 : 0) | (late.length ? 2 : 0) | (same.length ? 4 : 0) | (commands.length ? 8 : 0);
        const row = (left, more) => Buffer.concat([varint(tick), Buffer.from([flags | (left.length ? 16 : 0) | (more.length ? 32 : 0)]),
            ...events.length ? [varint(events.length / 2), Buffer.from(events)] : [], mask(late), mask(same), mask(left.map(one => one.c)),
            ...changed.filter(one => !left.includes(one)).flatMap(one => [Buffer.from([one.input.length]), one.input]),
            ...commands.length ? [Buffer.from([commands.length]), ...commands.flatMap(c => [Buffer.from([c.slot]), varint(c.sequence), Buffer.from([c.data.length]), c.data])] : [], more]);
        const whole = row([], Buffer.alloc(0)), left = changed.filter(one => one.told);
        room.events = [];
        room.rows.push(whole);
        room.chain = sha256(room.chain, whole);
        const more = waiting(room);
        for (const c of hearing(room)) {
            // One who came since some of it was told gets those ticks whole
            const heard = c.live === 'away' ? Infinity : c.hearsFrom ??= room.toldThrough + 1;
            const without = tick >= heard ? left : [];
            lay.leftOut += without.length;
            say(c, Buffer.concat([Buffer.from([0x92, lay.margins ? c.margin ?? 255 : 40]), row(without, more)]));
        }
    }

    // Has an input told, once at the most
    function hear(conn, tick, input, guessed) {
        const room = conn.room;
        if (guessed) lay.guessed++;
        if (!room.early || guessed || conn.live !== true || tick >= room.tick + 64) return;
        if (!conn.toldOnce.has(tick)) room.fresh.push({ conn, tick, input });
        conn.toldOnce.add(tick);
    }

    // What waits to be told, a group each: how far past the next tick it is, one, its seat, its size and it
    function waiting(room) {
        const out = [];
        for (const { conn, tick, input } of room.fresh.splice(0).sort((a, b) => a.tick - b.tick)) {
            if (tick < room.tick || conn.live !== true || conn.inputs.get(tick) !== input) continue;
            out.push(Buffer.from([tick - room.tick, 1, conn.slot, input.length]), input);
            conn.told.set(tick, input);
            room.toldThrough = Math.max(room.toldThrough, tick);
            lay.told++;
        }
        return Buffer.concat(out);
    }

    function tellEarly(room) {
        const more = room.fresh.length ? waiting(room) : [];
        if (!more.length) return;
        for (const c of room.seats) if (c?.live === true && c.hearsFrom !== undefined) c.send(Buffer.concat([Buffer.from([0x93]), more]));
    }

    // What a player says a tick's world hashes to, next to who said it first
    function report(conn, tick, hash) {
        const said = conn.room.hashes[tick];
        lay.reports++;
        if (!said) conn.room.hashes[tick] = { slot: conn.slot, hash: Buffer.from(hash) };
        else if (!said.hash.equals(hash)) lay.apart ??= `players ${said.slot + 1} and ${conn.slot + 1} at tick ${tick}`;
    }

    // A long message goes in parts, each after 0x8c, the last after 0x8d
    function say(conn, bytes) {
        if (bytes.length <= lay.piece) return conn.send(bytes);
        for (let at = 0; at < bytes.length; at += lay.piece - 1) {
            const last = at + lay.piece - 1 >= bytes.length;
            conn.send(Buffer.concat([Buffer.from([last ? 0x8d : 0x8c]), bytes.subarray(at, at + lay.piece - 1)]));
        }
        lay.parted++;
    }

    function admit(conn, hello) {
        if (lay.older && hello.create && !lay.rooms.has(hello.room)) makeRoom(hello.room, { name: hello.room, build: hello.build });
        const ticket = lay.older ? { name: hello.room } : tickets.get(hello.ticket), room = lay.rooms.get(ticket?.name);
        tickets.delete(hello.ticket);
        if (!room || hello.protocol !== 2 || !(room.match ? hello.room.startsWith(room.name + '_') : hello.room === room.name) || hello.build !== room.build || hello.recovery !== 3
            || hello.create !== !room.capacity) return conn.close();
        const inline = lay.sized && hello.inline || 64, rate = lay.sized && hello.rate || 60;
        if (hello.capacity > (lay.sized ? 64 : 8)) return conn.close();
        const timeout = lay.silence && !lay.older && hello.timeout || 0;
        const seats = lay.seats && !lay.older && hello.seats === 1;
        if (!room.capacity) Object.assign(room, { capacity: lay.older ? 2 : hello.capacity, inline, rate, timeout, heardAt: 0, seated: seats && !room.match,
            early: lay.early && lay.sized && !lay.older && hello.early === 1, fresh: [], toldThrough: -1 });
        lay.hellos.push(hello.early);
        lay.timeouts.push(hello.timeout);
        if (rate !== room.rate || (room.timeout && !timeout) || (room.seated && !seats) || inline < room.inline || (room.early && hello.early === 0)) return conn.close();
        let slot, anew = false;
        if (ticket.seat !== undefined) { // Theirs, wherever they were with it before
            slot = ticket.seat;
            const before = room.seats[slot];
            before?.close();
            conn.token = before?.token ?? randomBytes(32).toString('hex');
            conn.sequence = before?.sequence ?? 0;
        } else if (hello.resume && (!room.seated || room.seats.some(s => s.token === hello.resume))) {
            slot = room.seats.findIndex(s => s?.token === hello.resume);
            if (slot < 0) return conn.close();
            room.seats[slot].close(); // Whatever became of the connection before: it may not be missed yet
            conn.token = hello.resume;
            conn.sequence = room.seats[slot].sequence;
        } else {
            // One nobody had, or else whose player left first. A room keeps count of a slot's commands whoever has it
            slot = room.seats.length;
            if (slot >= (lay.free ?? room.capacity)) {
                const gone = room.seated ? room.seats.filter(s => !s.open && !s.lost).sort((a, b) => a.leftAt - b.leftAt) : [];
                if (!gone.length) return conn.close();
                slot = gone[0].slot;
                anew = true;
                lay.reseated++;
            }
            conn.token = randomBytes(32).toString('hex');
            conn.sequence = room.seats[slot]?.sequence ?? 0;
        }
        lay.lates.push(hello.late);
        // (One that never came to be in the match leaves its seat to somebody new all the same)
        Object.assign(conn, { room, slot, anew: anew || room.seats[slot]?.anew, came: room.came++, inputs: new Map(), times: new Map(), said: new Set(), live: false, quiet: 0, lost: false, farewell: false, history: room.tick,
            batches: lay.batches && hello.batch === 1, tools: lay.tools && hello.tools === 1, hears: lay.packets && hello.packets === 1 ? [] : null, runs: null, told: new Map(), toldOnce: new Set(), before: null, hearsFrom: undefined });
        room.seats[slot] = conn;
        lay.over[conn.over]++;
        const token = Buffer.concat([Buffer.from([0x84]), Buffer.from(conn.token, 'hex'), Buffer.from(conn.batches ? [1] : [])]);
        let welcome = Buffer.alloc(lay.sized && hello.inline ? 57 : 56, room.inline); // Its last byte: how long an input may be
        welcome.fill(0, 0, 56);
        welcome.set([0x80, lay.older ? 2 : 3, room.capacity, slot]);
        [room.seed, lay.older ? 600 : lay.ends ?? TICKS, room.rate, room.tick].forEach((n, i) => welcome.writeUInt32LE(n, 4 + 4 * i));
        room.chain.copy(welcome, 20);
        if (room.early) welcome = Buffer.concat([welcome, Buffer.from([3])]);
        if (lay.older) welcome = Buffer.concat([welcome.subarray(0, room.tick ? 52 : 20), welcome.subarray(56)]);
        conn.answer = () => {
            conn.answer = null;
            conn.send(token);
            conn.send(welcome);
        };
        if (lay.late) lay.late--;
        else conn.answer();
        if (conn.tools) sayTools(room);
        if (conn.hears) conn.send(Buffer.from([0x94]));
        conn.loose = lay.loose && hello.loose === 1 && Boolean(conn.sendLoose);
        if (conn.loose) conn.send(Buffer.concat([Buffer.from([0x95]), conn.key?.() ?? Buffer.alloc(0)]));
        if (!room.tick) conn.live = 'next';
        if (room.timer) return;
        const began = performance.now() + lay.warmup; // As the relay's: the opener's first commands are in tick 0
        room.timer = setInterval(() => {
            while (room.tick < Math.min(lay.ends ?? TICKS, (performance.now() - began) * room.rate / 1000)) closeTick(room);
            if (room.tick !== lay.ends) return tellEarly(room);
            clearInterval(room.timer);
            for (const c of hearing(room)) say(c, Buffer.concat([Buffer.from([0x83]), room.chain]));
            setTimeout(() => room.seats.forEach(c => c?.close()), 1000);
        }, 4);
    }

    // Every tool hears whose machine has one
    function sayTools(room) {
        const mask = Buffer.alloc(1 + Math.ceil(room.capacity / 8));
        mask[0] = 0x91;
        const have = room.seats.filter(c => c?.open && c.tools);
        for (const c of have) mask[1 + (c.slot >> 3)] |= 1 << (c.slot & 7);
        for (const c of have) c.send(mask);
    }

    // One beside the stream: inputs, with some said before, and what players tell each other. Nothing else may be lost
    function loosely(conn, m) {
        if (conn.loose && [0x10, 0x17, 0x1d, 0x1e, 0x20].includes(m[0])) return message(conn, m, true);
        lay.unknown = `${m[0]}, loose`;
        conn.close();
    }

    function message(conn, m, loose = false) {
        if (!conn.room) {
            let hello;
            try { hello = JSON.parse(m.toString('utf8')); } catch { return conn.close(); }
            return admit(conn, hello);
        }
        const room = conn.room;
        conn.quiet = 0;
        room.heardAt = performance.now();
        if (conn.live === 'away') Object.assign(conn, { live: 'next', came: room.came++ });
        const number = m.length >= 5 ? m.readUInt32LE(1) : 0;
        const ticks = []; // Of the inputs in it that came beside the stream
        const take = (tick, input, guessed) => {
            if (loose) ticks.push(tick);
            else lay.inOrder++;
            if (tick > (conn.sampled?.tick ?? -1)) { // (Some come again with later ones)
                if (conn.sampled && conn.sampled.keys !== input.at(-1)) lay.pressed?.(conn.slot, m);
                conn.sampled = { tick, keys: input.at(-1) };
            }
            if (tick < room.tick || conn.inputs.get(tick)?.equals(input)) return;
            conn.times.set(tick, performance.now());
            conn.inputs.set(tick, input);
            hear(conn, tick, input, guessed);
        };
        if (m[0] === 0x10 || (m[0] === 0x1d && room.early)) {
            lay.plain++;
            if (m.length > 5 + room.inline) return conn.close();
            take(number, m.subarray(5), m[0] === 0x1d);
        } else if (m[0] === 0x11) {
            if (number !== ++conn.sequence) return conn.close();
            const command = { slot: conn.slot, sequence: number, data: Buffer.from(m.subarray(5)) };
            // `strays`: a packet of the opening lost on the way, which comes after the first tick
            if (command.data.readUInt16LE(0) === 0xffff && number > lay.strays && !conn.strayed) {
                conn.strayed = [];
                setTimeout(() => { room.commands.push(...conn.strayed); conn.strayed = null; }, 400);
            }
            (conn.strayed ?? room.commands).push(command); // In order still, as the relay takes them
        } else if (m[0] === 0x17 || (m[0] === 0x1e && room.early)) { // The second says which the others guess right, a bit each
            if (!conn.batches || m[1] < 2 || m[1] > 8 || (m[0] === 0x1e && !m[2])) return conn.close();
            lay.batched++;
            let at = m[0] === 0x1e ? 3 : 2;
            for (let i = 0; i < m[1]; i++) {
                const size = m[at] || 8, tick = m.readUIntLE(at + 1, 3);
                if (!m[at]) report(conn, tick, m.subarray(at + 4, at + 12));
                if (m[at]) take(tick, m.subarray(at + 4, at + 4 + size), m[0] === 0x1e && (m[2] >> i & 1) === 1);
                at += 4 + size;
            }
            if (at !== m.length) conn.close();
        } else if (m[0] === 0x13) {
            report(conn, number, m.subarray(5, 13));
        } else if (m[0] === 0x15 && lay.refuses !== undefined) {
            conn.send(Buffer.from([0x89, lay.refuses]));
            conn.close();
        } else if (m[0] === 0x15) {
            pull(conn, number);
        } else if (m[0] === 0x19) {
            lay.farewells++;
            conn.farewell = true;
        } else if (m[0] === 0x1a) {
            lay.claims++;
        } else if (m[0] === 0x1b && lay.tools) {
            const to = room.seats[m[1]];
            if (m.length < 3 || m.length > 1199 || !conn.tools || to === conn) return conn.close();
            lay.whispers++;
            if (to?.open && to.tools) to.send(Buffer.concat([Buffer.from([0x90, conn.slot]), m.subarray(2)]));
        } else if (m[0] === 0x1f && conn.hears) {
            if (m.length % 4 !== 1 || m.length > 129) return conn.close();
            conn.hears = Array.from({ length: (m.length - 1) / 4 }, (_, i) => m.readUInt32LE(1 + 4 * i));
        } else if (m[0] === 0x20 && conn.hears) {
            if (m.length < 13 || m.length > 13 + 512) return conn.close();
            const type = m.readUInt32LE(9), heard = Buffer.concat([Buffer.from([0x94, conn.slot]), m.subarray(9)]);
            for (const to of conn.live === true ? room.seats : []) {
                if (!to?.open || to === conn || to.live !== true || !to.hears?.includes(type) || !(m.readBigUInt64LE(1) >> BigInt(to.slot) & 1n)) continue;
                lay.passed++;
                to.loose ? to.sendLoose(heard) : to.send(heard);
            }
        } else if (m[0] === 0x1c) { // One from before says nothing of either
            if (m.length !== 33) return conn.close();
            conn.runs = m.subarray(1).toString('hex');
            const here = room.seats.filter(c => c?.live === true);
            if (lay.tools && 2 * here.filter(c => c.runs === conn.runs).length > here.length) room.build = conn.runs;
        } else if (![0x14, 0x16].includes(m[0]) && !(m[0] === 0x21 && m.length === 1 && room.timeout)) {
            lay.unknown = m[0]; // The session's notes to its own machine never come here
            conn.close();
        }
        if (!ticks.length) return;
        const newest = Math.max(...ticks);
        lay.loosely += ticks.length;
        lay.letters++;
        if ([1, 2, 3].some(back => conn.said.has(newest - back) && !ticks.includes(newest - back))) lay.thin++;
        for (const tick of ticks) conn.said.add(tick);
    }

    // The ticks from `from` on, for a player who isn't in the match yet, and once they have nearly all, their first tick
    function pull(conn, from) {
        const room = conn.room;
        if (from === conn.history) {
            conn.history = room.tick;
            const last = conn.history - from <= 128;
            const more = Buffer.alloc(38);
            more[0] = 0x87;
            more.writeUInt32LE(conn.history, 1);
            room.chain.copy(more, 5);
            more[37] = last ? 1 : 0;
            conn.send(more);
            if (last) conn.live = 'next';
        }
        for (let t = from; t < Math.min(from + 128, conn.history); t++) {
            say(conn, Buffer.concat([Buffer.from([0x81]), Buffer.alloc(9), room.rows[t]]));
        }
    }

    function left(conn) {
        const room = conn.room;
        if (!room || room.seats[conn.slot] !== conn) return;
        if (conn.live === true) room.events.push(1, conn.slot);
        // As the relay's: leaving drops the commands no tick has, and the count is the ticks'
        const kept = room.commands.filter(c => c.slot !== conn.slot);
        conn.sequence -= room.commands.length - kept.length + (conn.strayed?.length ?? 0);
        room.commands = kept;
        if (conn.strayed) conn.strayed = [];
        conn.live = false;
        conn.leftAt = performance.now();
        conn.lost = !conn.farewell;
        if (conn.tools) sayTools(room);
        if (lay.kept.some(name => room.key.startsWith(name))) return;
        // A match of passes waits for each of its players to have been there
        if (Object.keys(room.seats).length < (room.match?.players ?? 0)) return;
        if (room.seats.every(s => !s.open && !s.lost)) remove(room);
    }

    function remove(room) {
        if (room.match) room.match.over = true;
        clearInterval(room.timer);
        lay.rooms.delete(room.key);
    }

    function connect(request, socket, head) {
        socket.on('error', () => socket.destroy());
        if (lay.down) return socket.destroy();
        const accept = createHash('sha1').update(request.headers['sec-websocket-key'] + '258EAFA5-E914-47DA-95CA-C5AB0DC85B11').digest('base64');
        socket.write(`HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ${accept}\r\n\r\n`);
        socket.setNoDelay(true);
        const conn = { open: true, over: request.url.endsWith('?webrtc') ? 'webrtc' : 'websocket', send: bytes => conn.open && socket.write(frame(2, bytes)), close: () => end() };
        // The gateway of a test's page (consensus_page.mjs) says what goes beside the stream as text, a letter a byte
        if (conn.over === 'webrtc') conn.sendLoose = bytes => conn.open && socket.write(frame(1, Buffer.from(bytes.toString('latin1'))));
        let buffer = Buffer.alloc(0);
        const end = () => {
            if (!conn.open) return;
            conn.open = false;
            if (socket.writable) socket.end(frame(8, Buffer.from([0x03, 0xe8])));
            left(conn);
        };
        const read = chunk => {
            buffer = Buffer.concat([buffer, chunk]);
            while (conn.open && buffer.length >= 2) {
                const opcode = buffer[0] & 15;
                let size = buffer[1] & 127, at = 2;
                if (size === 126) {
                    if (buffer.length < 4) return;
                    size = buffer.readUInt16BE(2);
                    at = 4;
                }
                if (size === 127 || !(buffer[1] & 128)) return end();
                if (buffer.length < at + 4 + size) return;
                const mask = buffer.subarray(at, at + 4), payload = Buffer.from(buffer.subarray(at + 4, at + 4 + size));
                for (let i = 0; i < size; i++) payload[i] ^= mask[i & 3];
                buffer = buffer.subarray(at + 4 + size);
                if (opcode === 9) socket.write(frame(10, payload));
                else if (opcode === 2) message(conn, payload);
                else if (opcode === 1 && conn.over === 'webrtc') loosely(conn, Buffer.from(payload.toString(), 'latin1'));
                else if (opcode !== 10) {
                    conn.answer?.();
                    return end();
                }
            }
        };
        socket.on('data', read);
        socket.on('close', end);
        socket.on('end', end);
        if (head?.length) read(head);
    }

    // The relay loses a player's connection, as a network's
    lay.drop = (name, slot) => lay.rooms.get(name).seats[slot].close();
    lay.close = () => {
        for (const room of [...lay.rooms.values()]) remove(room);
        direct?.close();
        for (const server of [balancer, relay]) {
            server.close();
            server.closeAllConnections();
        }
    };
    return lay;
}

function frame(opcode, payload) {
    const size = payload.length;
    const head = size < 126 ? Buffer.from([0x80 | opcode, size]) : Buffer.from([0x80 | opcode, 126, size >> 8, size & 255]);
    return Buffer.concat([head, payload]);
}
