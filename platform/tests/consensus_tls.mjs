// A Consensus room's balancer over HTTPS and its relay over WSS, with certificates and names of the test's own: a player
// (consensus_rooms.c) goes in where both are trusted and named right, and says nothing to one that isn't. By hand, on
// Linux, whose OpenSSL reads the trusted certificates from a file, in a container for the names and for no network:
//
//   docker run --rm --network=none --add-host=balancer.test:127.0.0.1 --add-host=relay.test:127.0.0.1 \
//       --add-host=wrong.test:127.0.0.1 -v <this checkout>:/purr:ro -v <folder of the program>:/bin/purr:ro -w /tmp <image> \
//       node /purr/platform/tests/consensus_tls.mjs /bin/purr/purr_platform_consensus_rooms
//
// The image has Node, OpenSSL 3 and its command.

import { execFileSync, spawn } from 'node:child_process';
import { once } from 'node:events';
import { mkdtempSync, readFileSync, writeFileSync } from 'node:fs';
import { connect } from 'node:net';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { createServer } from 'node:tls';

import { createConsensus } from './consensus_local.mjs';

const program = process.argv[2], KEY = 'pk_pub_' + 'a1'.repeat(32);
const at = mkdtempSync(join(tmpdir(), 'consensus-tls-'));
const openssl = (...args) => execFileSync('openssl', args, { cwd: at, stdio: 'ignore' });

// A certificate for `name` by an authority nobody else has
function certificate(name) {
    openssl('req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-days', '1', '-subj', '/CN=' + name + '-root',
        '-addext', 'basicConstraints=critical,CA:TRUE', '-keyout', name + '-root.key', '-out', name + '-root.pem');
    openssl('req', '-newkey', 'rsa:2048', '-nodes', '-subj', '/CN=' + name, '-keyout', name + '.key',
        '-addext', 'subjectAltName=DNS:' + name, '-out', name + '.csr');
    openssl('x509', '-req', '-in', name + '.csr', '-days', '1', '-CA', name + '-root.pem', '-CAkey', name + '-root.key',
        '-copy_extensions', 'copy', '-out', name + '.pem');
    return { key: readFileSync(join(at, name + '.key')), cert: readFileSync(join(at, name + '.pem')) };
}

// TLS in front of a port of this machine. `heard` counts the connections that said anything inside it
async function secure(name, port) {
    const own = { heard: 0 };
    const server = createServer(certificate(name), player => {
        player.once('data', () => own.heard++);
        const to = connect(port, '127.0.0.1');
        for (const [end, other] of [[player, to], [to, player]]) end.on('error', () => other.destroy()).on('close', () => other.destroy());
        player.pipe(to).pipe(player);
    });
    server.on('tlsClientError', () => {});
    server.listen(0, '127.0.0.1');
    await once(server, 'listening');
    return Object.assign(own, { port: server.address().port, close: () => server.close() });
}

const grant = {};
const lay = await createConsensus({ projects: [KEY], grant });
const relayPort = (await (await fetch(lay.url + '/servers')).json()).servers[0].webSocketsPort;
const balancer = await secure('balancer.test', new URL(lay.url).port), relay = await secure('relay.test', relayPort);
Object.assign(grant, { host: 'relay.test', webSocketsPort: relay.port });
const roots = name => readFileSync(join(at, name + '-root.pem'));
writeFileSync(join(at, 'both.pem'), Buffer.concat([roots('balancer.test'), roots('relay.test')]));

async function play(name, host, trust, relayHost, steps, pattern, heard) {
    const before = [balancer.heard, relay.heard];
    grant.host = relayHost;
    const player = spawn(program, ['--network', '1200', '--consensus', '--', `route:https://${host}:${balancer.port}|${KEY}|local`, 'makes:tls', ...steps],
        { stdio: ['ignore', 'pipe', 'inherit'], env: { ...process.env, SSL_CERT_FILE: join(at, trust) } });
    let said = '';
    player.stdout.on('data', data => { said += data; });
    const [code] = await once(player, 'close');
    const now = [balancer.heard - before[0] > 0, relay.heard - before[1] > 0];
    if (code !== 0 || !pattern.test(said) || now.join() !== heard.join())
        throw Error(`${name}: exit ${code}, the balancer heard ${now[0]}, the relay ${now[1]}\n${said}`);
    lay.rooms.clear();
    console.log('ok: ' + name);
}

const unanswered = /^gone \d+, server 0: PurrLay at https:\/\/.* didn't answer/m, unreached = /^gone \d+, server 0: Couldn't reach PurrLay's relay/m;
await play('both trusted, by their names', 'balancer.test', 'both.pem', 'relay.test', ['in', 'ticks:20', 'leave'], /^room tls player 1/m, [true, true]);
await play('a balancer nobody trusts', 'balancer.test', 'relay.test-root.pem', 'relay.test', ['gone'], unanswered, [false, false]);
await play('a balancer of another name', 'wrong.test', 'both.pem', 'relay.test', ['gone'], unanswered, [false, false]);
await play('a relay nobody trusts', 'balancer.test', 'balancer.test-root.pem', 'relay.test', ['gone'], unreached, [true, false]);
await play('a relay of another name', 'balancer.test', 'both.pem', 'wrong.test', ['gone'], unreached, [true, false]);
lay.close();
balancer.close();
relay.close();
console.log('ok: Consensus rooms over TLS');
process.exit(0);
