// A page whose frames are players (consensus_rooms.html), for consensus_rooms.mjs: headless Chrome or Edge opens it,
// and each player is as a child process of Node's to its caller, with what it prints, its exit and kill().

import { spawn } from 'node:child_process';
import { EventEmitter } from 'node:events';
import { mkdirSync, rmSync } from 'node:fs';
import { readFile } from 'node:fs/promises';
import { createServer } from 'node:http';
import { resolve } from 'node:path';
import { PassThrough } from 'node:stream';

import { killTrees } from '../../tools/test_program.mjs';

const frames = `<!doctype html>
<meta charset="utf-8">
<title>Players</title>
<script>
  new EventSource('players').onmessage = ({ data }) => {
    const { id, src } = JSON.parse(data);
    const at = document.getElementById(id);
    if (!src) return at?.remove();
    const frame = document.createElement('iframe');
    frame.id = id;
    frame.src = src;
    document.documentElement.append(frame);
  };
</script>`;

// PurrLay's WebRTC gateway, as another page of the same browser: it answers a player's offer, and carries what comes on
// PurrNet's reliable, ordered channel (purr-2) to the relay's WebSocket and back, and on its unreliable one (purr-4) as text
const gateway = `<!doctype html>
<meta charset="utf-8">
<title>Gateway</title>
<script>
  new EventSource('offers').onmessage = async ({ data }) => {
    const { id, sdp, relay } = JSON.parse(data);
    const pc = new RTCPeerConnection();
    const channels = {};
    let ws;
    pc.ondatachannel = ({ channel }) => {
      channels[channel.label] = channel;
      channel.binaryType = 'arraybuffer';
      if (channel.label === 'purr-4' && !channel.ordered && channel.maxRetransmits === 0) {
        channel.onmessage = m => { if (ws?.readyState === 1) ws.send(String.fromCharCode(...new Uint8Array(m.data))); };
      }
      if (channel.label !== 'purr-2' || !channel.ordered) return;
      const early = [];
      ws = new WebSocket(relay);
      ws.binaryType = 'arraybuffer';
      ws.onopen = () => early.splice(0).forEach(m => ws.send(m));
      ws.onmessage = m => {
        const text = typeof m.data === 'string', to = text ? channels['purr-4'] : channel;
        if (to.readyState === 'open') to.send(text ? Uint8Array.from(m.data, c => c.charCodeAt(0)) : m.data);
      };
      ws.onclose = () => { channel.close(); setTimeout(() => pc.close(), 500); };
      channel.onmessage = m => ws.readyState ? ws.send(m.data) : early.push(m.data);
      channel.onclose = () => ws.close();
    };
    await pc.setRemoteDescription({ type: 'offer', sdp });
    await pc.setLocalDescription(await pc.createAnswer());
    if (pc.iceGatheringState !== 'complete') await new Promise(done => {
      pc.onicegatheringstatechange = () => { if (pc.iceGatheringState === 'complete') done(); };
    });
    fetch('answer?id=' + id, { method: 'POST', body: pc.localDescription.sdp });
  };
</script>`;

export async function openPlayers(browser, gamePage, profile) {
    const game = await readFile(gamePage);
    const players = new Map(), unsent = [];
    const answers = new Map();
    let events = null, offers = null, next = 0;
    const tell = what => {
        const text = `data: ${JSON.stringify(what)}\n\n`;
        if (events) events.write(text);
        else unsent.push(text);
    };
    const server = createServer(async (request, response) => {
        const url = new URL(request.url, 'http://here');
        if (url.pathname === '/players') {
            events = response.writeHead(200, { 'content-type': 'text/event-stream', 'cache-control': 'no-store' });
            events.write(unsent.splice(0).join('') || ':\n\n');
        } else if (url.pathname === '/say') {
            let body = '';
            for await (const chunk of request) body += chunk;
            response.end();
            const player = players.get(url.searchParams.get('id'));
            player?.stdout.write(body);
            const exit = /^exited (\d+)$/m.exec(body);
            if (exit) player?.emit('exit', Number(exit[1]));
        } else if (url.pathname === '/offers') {
            offers = response.writeHead(200, { 'content-type': 'text/event-stream', 'cache-control': 'no-store' });
            offers.write(':\n\n');
        } else if (url.pathname === '/answer') {
            let body = '';
            for await (const chunk of request) body += chunk;
            response.end();
            answers.get(url.searchParams.get('id'))?.(body);
        } else if (['/', '/game.html', '/gateway.html'].includes(url.pathname)) {
            response.writeHead(200, { 'content-type': 'text/html; charset=utf-8' })
                .end(url.pathname === '/' ? frames : url.pathname === '/gateway.html' ? gateway : game);
        } else response.writeHead(404).end();
    });
    await new Promise(ready => server.listen(0, '127.0.0.1', ready));

    // Absolute, and there already: otherwise Chrome shows a dialog about it, even headless
    const folder = resolve(profile);
    rmSync(folder, { recursive: true, force: true });
    mkdirSync(folder, { recursive: true });
    const child = spawn(browser, ['--headless', '--no-first-run', '--no-default-browser-check', '--disable-extensions',
        '--mute-audio', '--disable-features=WebRtcHideLocalIpsWithMdns', `--user-data-dir=${folder}`, '--remote-debugging-pipe', `http://127.0.0.1:${server.address().port}/`],
    { stdio: ['ignore', 'ignore', 'ignore', 'pipe', 'pipe'] });
    child.stdio[4].resume();
    child.stdio[3].on('error', () => {});
    const gone = new Promise(done => child.on('close', () => done(true)));

    tell({ id: 'gateway', src: 'gateway.html' });
    return {
        // An offer's answer, as consensus_local.mjs asks for one (`webrtc`)
        async answer(sdp, relay) {
            while (!offers) await new Promise(soon => setTimeout(soon, 20));
            const id = String(++next);
            const answer = new Promise(done => answers.set(id, done));
            offers.write(`data: ${JSON.stringify({ id, sdp, relay })}\n\n`);
            return answer;
        },
        player(args, relay, key, unlinked) {
            const id = String(++next);
            const player = Object.assign(new EventEmitter(), { stdout: new PassThrough(), stderr: new PassThrough(),
                kill: () => players.delete(id) && tell({ id }) });
            players.set(id, player);
            tell({ id, src: 'game.html?' + new URLSearchParams({ id, args: JSON.stringify(args), relay, key, ...unlinked && { unlinked: '' } }) });
            return player;
        },
        async close() {
            child.stdio[3].end(JSON.stringify({ id: 1, method: 'Browser.close' }) + '\0');
            const closed = await Promise.race([gone, new Promise(late => setTimeout(() => late(false), 30000))]);
            if (!closed) {
                console.log('the browser did not close within 30 seconds');
                killTrees(child);
            }
            server.close();
            server.closeAllConnections();
            return closed;
        },
    };
}
