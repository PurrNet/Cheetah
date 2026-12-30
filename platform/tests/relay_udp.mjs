// PurrLay's relay over UDP, as consensus_local.mjs has it for tests of platform/src/relay_udp.c: as little of PurrNet's
// LiteNetLib as one client needs (a connection, one reliable, ordered channel with a window of 64 and no repairs, pings),
// the two bytes that say Consensus (c3 03), TLS by Node's OpenSSL with a certificate made here, and each message after its
// size. Loose messages go beside that, each in an unreliable packet, sealed by a key said on the stream. What real relays
// do besides is checked against PurrNet's own code (unity/tests/consensus/udp).
//
//   const udp = await createRelayUdp(link => ({ message(bytes) {}, loose(bytes) {}, ended() {} }), { loss: 0.05 });
//   udp.port, udp.pin, udp.close(); link.send(bytes), link.close(); link.openLoose() is their key, link.sendLoose(bytes)

import { createSocket } from 'node:dgram';
import { createCipheriv, createDecipheriv, createHash, generateKeyPairSync, randomBytes, sign } from 'node:crypto';
import { Duplex } from 'node:stream';
import { TLSSocket, createSecureContext } from 'node:tls';

const NUMBERS = 32768, WINDOW = 64, CHUNK = 1000, AGAIN = 60, SILENCE = 20000;
const after = (a, b) => (a - b + NUMBERS + NUMBERS / 2) % NUMBERS - NUMBERS / 2;
const plus = (a, n) => (a + n) % NUMBERS;

// ---- A certificate of its own, RSA of 2048 bits, as the relay makes one ----

const der = (tag, ...parts) => {
    const inside = Buffer.concat(parts);
    const size = inside.length < 128 ? [inside.length] : inside.length < 256 ? [0x81, inside.length] : [0x82, inside.length >> 8, inside.length & 255];
    return Buffer.concat([Buffer.from([tag, ...size]), inside]);
};
const SHA256_WITH_RSA = der(0x30, Buffer.from('06092a864886f70d01010b0500', 'hex'));

// `host`: the name it's for, where a client looks (its subjectAltName: OpenSSL 4 doesn't take the subject's own name)
export function selfSigned(bits = 2048, host = '') {
    const { publicKey, privateKey } = generateKeyPairSync('rsa', { modulusLength: bits });
    const name = der(0x30, der(0x31, der(0x30, Buffer.from('0603550403', 'hex'), der(0x0c, Buffer.from('purrlay-udp')))));
    const time = year => der(0x17, Buffer.from(`${year}0101000000Z`));
    const names = host ? [der(0xa3, der(0x30, der(0x30, Buffer.from('0603551d11', 'hex'), der(0x04, der(0x30, der(0x82, Buffer.from(host)))))))] : [];
    const signed = der(0x30, der(0xa0, Buffer.from([2, 1, 2])), der(0x02, Buffer.from([1])), SHA256_WITH_RSA, name,
        der(0x30, time(25), time(45)), name, publicKey.export({ type: 'spki', format: 'der' }), ...names);
    const cert = der(0x30, signed, SHA256_WITH_RSA, der(0x03, Buffer.from([0]), sign('sha256', signed, privateKey)));
    return { privateKey, der: cert, pin: createHash('sha256').update(cert).digest('hex'),
        key: privateKey.export({ type: 'pkcs8', format: 'pem' }),
        cert: `-----BEGIN CERTIFICATE-----\n${cert.toString('base64').replace(/.{64}/g, '$&\n')}\n-----END CERTIFICATE-----\n` };
}

// ---- One client's connection: the channel's bytes in order, both ways ----

class Peer {
    constructor(server, to, request) {
        Object.assign(this, { server, to, id: Buffer.from(request.subarray(5, 13)), heard: performance.now(), open: true, first: 0, next: 0,
            pending: new Map(), queue: Buffer.alloc(0), expects: 0, held: new Map(), acksFrom: 0, acks: Buffer.alloc(13), mustAck: false, ping: 0 });
        this.acks.set([3, 0, 0, 2]);
        this.stream = null;
        this.key = null; // Of its loose messages, and the last number of one each way
        this.said = this.newest = 0;
        this.numbers = new Set();
    }

    // Which way a loose message goes, its number and the number as it's sent
    nonce(way, number) {
        const nonce = Buffer.alloc(12);
        nonce[0] = way;
        nonce.writeUInt32LE(number, 8);
        return nonce;
    }

    sendLoose(bytes) {
        const nonce = this.nonce(1, ++this.said), cipher = createCipheriv('chacha20-poly1305', this.key, nonce, { authTagLength: 16 });
        this.server.post(this.to, Buffer.concat([Buffer.from([0]), nonce.subarray(8), cipher.update(bytes), cipher.final(), cipher.getAuthTag()]));
    }

    hearLoose(m) {
        if (!this.key || m.length <= 20) return;
        const number = m.readUInt32LE(0);
        if (!number || this.numbers.has(number)) throw Error(`the client's loose message ${number} comes twice`);
        this.numbers.add(number);
        const open = createDecipheriv('chacha20-poly1305', this.key, this.nonce(0, number), { authTagLength: 16 });
        open.setAuthTag(m.subarray(-16));
        this.user.loose(Buffer.concat([open.update(m.subarray(4, -16)), open.final()])); // Throws for one it didn't seal
    }

    accept() {
        const m = Buffer.alloc(15);
        m[0] = 7;
        this.id.copy(m, 1);
        this.server.post(this.to, m);
    }

    hear(m) {
        const kind = m[0] & 31;
        this.heard = performance.now();
        if (kind === 13) {
            for (let at = 1; at + 2 <= m.length;) {
                const size = m.readUInt16LE(at);
                if (!size || at + 2 + size > m.length) break;
                this.hear(m.subarray(at + 2, at + 2 + size));
                at += 2 + size;
            }
        } else if (kind === 0) this.hearLoose(Buffer.from(m.subarray(1)));
        else if (kind === 1) this.data(m.readUInt16LE(1) & 0x7fff, Buffer.from(m.subarray(4)));
        else if (kind === 3) {
            for (const s of [...this.pending.keys()]) {
                const away = after(s, m.readUInt16LE(1));
                if (away >= 0 && away < WINDOW && m[4 + (s % WINDOW >> 3)] & 1 << (s & 7)) this.pending.delete(s);
            }
            while (this.first !== this.next && !this.pending.has(this.first)) this.first = plus(this.first, 1);
        } else if (kind === 4) this.server.post(this.to, Buffer.concat([Buffer.from([5]), m.subarray(1, 3), Buffer.alloc(8)]));
        else if (kind === 8) {
            this.server.post(this.to, Buffer.from([14]));
            this.end();
        }
    }

    data(s, bytes) {
        const away = after(s, this.acksFrom);
        this.mustAck = true;
        if (away < 0) return;
        for (; after(s, this.acksFrom) >= WINDOW; this.acksFrom = plus(this.acksFrom, 1)) {
            this.acks[4 + (this.acksFrom % WINDOW >> 3)] &= ~(1 << (this.acksFrom & 7));
        }
        this.acks.writeUInt16LE(this.acksFrom, 1);
        this.acks[4 + (s % WINDOW >> 3)] |= 1 << (s & 7);
        if (after(s, this.expects) >= 0) this.held.set(s, bytes);
        for (let due; (due = this.held.get(this.expects)); this.expects = plus(this.expects, 1)) {
            this.held.delete(this.expects);
            this.read(due);
        }
    }

    read(bytes) {
        if (!this.stream) { // What it's for, in its first two bytes
            if (bytes.length < 2 || bytes[0] !== 0xc3 || bytes[1] !== 3) return this.end();
            bytes = bytes.subarray(2);
            this.secure();
        }
        if (bytes.length) this.stream.push(bytes);
    }

    secure() {
        const peer = this;
        this.stream = new Duplex({
            read() {},
            write(chunk, _, done) {
                peer.queue = Buffer.concat([peer.queue, chunk]);
                peer.update();
                done();
            },
        });
        const tls = new TLSSocket(this.stream, { isServer: true, secureContext: this.server.context });
        tls.on('error', () => this.end());
        const say = bytes => tls.write(Buffer.concat([Buffer.from([bytes.length & 255, bytes.length >> 8]), bytes]));
        const link = { send: bytes => this.open && say(bytes), openLoose: () => this.key = randomBytes(32),
            sendLoose: bytes => this.open && this.sendLoose(bytes), close: () => {
            if (!this.open || this.closing) return;
            this.closing = true;
            say(Buffer.alloc(0));
            setTimeout(() => this.leave(), 50); // Behind what was said
        } };
        this.user = this.server.hear(link);
        let waiting = Buffer.alloc(0);
        tls.on('data', chunk => {
            waiting = Buffer.concat([waiting, chunk]);
            while (this.open && waiting.length >= 2) {
                const size = waiting.readUInt16LE(0);
                if (waiting.length < 2 + size) return;
                const bytes = Buffer.from(waiting.subarray(2, 2 + size));
                waiting = waiting.subarray(2 + size);
                if (size) this.user.message(bytes);
                else { // Its last: this side's goes too
                    this.user.leaving?.();
                    link.close();
                }
            }
        });
    }

    update() {
        const now = performance.now();
        if (!this.open) return;
        if (now - this.heard > SILENCE) return this.end();
        if (this.mustAck) this.server.post(this.to, this.acks);
        this.mustAck = false;
        while (this.queue.length && after(this.next, this.first) < WINDOW) {
            const m = Buffer.concat([Buffer.from([1, this.next & 255, this.next >> 8, 2]), this.queue.subarray(0, CHUNK)]);
            this.queue = this.queue.subarray(CHUNK);
            this.pending.set(this.next, { m, at: -Infinity });
            this.next = plus(this.next, 1);
        }
        for (const p of this.pending.values()) {
            if (now - p.at < AGAIN) continue;
            this.server.post(this.to, p.m);
            p.at = now;
        }
    }

    leave() {
        if (this.open) this.server.post(this.to, Buffer.concat([Buffer.from([8]), this.id]));
        this.end();
    }

    end() {
        if (!this.open) return;
        this.open = false;
        this.stream?.destroy();
        this.server.peers.delete(this.to.key);
        this.user?.ended();
    }
}

// loss: how much of what comes and goes is lost, 0 to 1. silent: nothing answers. other: the certificate isn't the pin's.
// ciphers: the only ones it has
export async function createRelayUdp(hear, { loss = 0, silent = false, other = false, ciphers = undefined } = {}) {
    const own = selfSigned();
    const socket = createSocket('udp4');
    let random = 1;
    const lost = () => (random = random * 48271 % 0x7fffffff) / 0x7fffffff < loss; // The same ones every run
    const server = { hear, peers: new Map(), context: createSecureContext({ key: own.key, cert: own.cert, ciphers }),
        post: (to, m) => !lost() && socket.send(m, to.port, to.address) };
    socket.on('error', () => {}); // A client gone: Windows says so on the next receive
    socket.on('message', (m, { address, port }) => {
        if (silent || lost()) return;
        const key = `${address}:${port}`;
        let peer = server.peers.get(key);
        if ((m[0] & 31) === 6) {
            if (m.length < 36 || m.readUInt32LE(1) !== 13 || m.subarray(36).toString() !== 'PurrNet') return;
            if (!peer?.id.equals(m.subarray(5, 13))) server.peers.set(key, peer = new Peer(server, { address, port, key }, m));
            peer.accept();
        } else peer?.hear(m);
    });
    await new Promise(resolve => socket.bind(0, '127.0.0.1', resolve));
    const timer = setInterval(() => { for (const peer of [...server.peers.values()]) peer.update(); }, 5);
    return { port: socket.address().port, pin: other ? selfSigned().pin : own.pin,
        close() {
            clearInterval(timer);
            for (const peer of [...server.peers.values()]) peer.end();
            socket.close();
        } };
}
