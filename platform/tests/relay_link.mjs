// What PurrLay's relay over UDP costs a match (relay_link.c): how long messages take there and back, on a clean path and
// on ones that are far and lose some.
//
//   node relay_link.mjs <relay_link> [seconds] [--relay <program> [its words]]
//
// The relay is relay_udp.mjs's stand-in, or with --relay a program that prints its port and its certificate's SHA-256 and
// says every message back until its input ends: unity/tests/consensus/udp is one of PurrLay's own code.

import { spawn } from 'node:child_process';
import { createSocket } from 'node:dgram';
import { once } from 'node:events';
import { createInterface } from 'node:readline';
import { createRelayUdp } from './relay_udp.mjs';

const at = process.argv.indexOf('--relay');
const [program, ...relay] = at < 0 ? [] : process.argv.slice(at + 1);
const [link, seconds = '6'] = process.argv.slice(2, at < 0 ? undefined : at);
if (!link || at >= 0 && !program) throw Error('Use: node relay_link.mjs <relay_link> [seconds] [--relay <program> [its words]]');

// The path to a relay: `delay` ms each way, `loss` of the packets of each way gone, the same ones every run
async function path(port, delay, loss) {
    const socket = createSocket('udp4');
    let player, random = 1, open = true;
    socket.on('error', () => {});
    socket.on('message', (m, from) => {
        if (from.port !== port) player = from.port;
        random = random * 48271 % 0x7fffffff;
        if (random / 0x7fffffff < loss) return;
        const to = from.port === port ? player : port;
        if (delay) setTimeout(() => open && socket.send(m, to, '127.0.0.1'), delay);
        else socket.send(m, to, '127.0.0.1');
    });
    socket.bind(0, '127.0.0.1');
    await once(socket, 'listening');
    return { port: socket.address().port, close() { open = false; socket.close(); } };
}

async function start() {
    if (!program) return createRelayUdp(to => ({ message: m => to.send(m), ended() {} }));
    const own = spawn(program, relay, { stdio: ['pipe', 'pipe', 'inherit'], windowsHide: true });
    const [line] = await once(createInterface(own.stdout), 'line');
    const [port, pin] = line.split(' ');
    return { port: Number(port), pin, close: () => own.stdin.end() };
}

// Side by side: they wait nearly all of the time
const failed = (await Promise.all([[0, 0], [20, 0], [20, 0.02], [20, 0.05], [20, 0.1]].map(async ([delay, loss]) => {
    const to = await start();
    const by = await path(to.port, delay, loss);
    const player = spawn(link, [String(by.port), to.pin, '60', seconds], { stdio: ['ignore', 'pipe', 'inherit'], windowsHide: true });
    let said = '';
    player.stdout.on('data', data => { said += data; });
    const [code] = await once(player, 'close');
    by.close();
    to.close();
    console.log(`${delay} ms each way, ${loss * 100}% lost: ${said.trim()}`);
    return code;
}))).some(code => code !== 0);
if (failed) throw Error('Not every message came back in order');
