// Two players in a room, in headless Chrome or Edge: a relay on this machine
// (relay/relay.mjs), and a page with two frames running web_rooms.c's
// program, one hosting and one joining from the invite link the host says
// (Session.invite: the page's address and ?join=<code>, checked here). Their
// packets go over WebRTC, as between two players' browsers. Once they meet,
// the host's page goes hidden for a while, as when its player switches tabs,
// and the match goes on. Passes once both say "ok".
//
//   node web_rooms.mjs <browser> <purr_platform_web_rooms.html> <scratch folder> [handover]
//
// With `isolated`, give the joiner another loopback site so its first WebRTC
// constructor cannot warm the host's renderer when measuring first join.
//
// With `handover`, three frames check host migration: the page tells the host
// to leave once both players say they're in, however long that took, and
// passes once both say "ok after", each the same
// player as before, one of them hosting the room now. With `ended`, a host
// ends its match as soon as it has a room, which the relay may not know yet,
// and a frame that goes to its room again once the relay heard, as a player
// who missed the goodbye, has to hear from the relay that it ended.
//
// With `purrlay`, the two players meet through PurrLay instead, PurrNet's
// relay, as a stand-in on this machine (purrlay_local.mjs): every byte goes
// through it, and it has to have counted some each way. `handover+purrlay` and
// `ended+purrlay` check the two above on PurrLay; there a bystander is in the
// match its host ends, whom the host sends away, else PurrLay keeps the room.
//
// With PURR_RELAY set, like wss://relay.example.com, the players meet
// through that relay instead, to check a deployed one. PURR_ICE_POLICY=relay
// sends their packets through its TURN servers, as for players whose networks
// can't connect directly.

import { spawn } from 'node:child_process';
import { existsSync, mkdirSync, rmSync } from 'node:fs';
import { readFile } from 'node:fs/promises';
import { createServer } from 'node:http';
import { resolve } from 'node:path';

import { createRelay } from '../../relay/relay.mjs';
import { killTrees } from '../../tools/test_program.mjs';
import { createPurrLay } from './purrlay_local.mjs';

const [browser, gamePage, profile, mode] = process.argv.slice(2);
// `handover` or `ended`, each with `+purrlay` too
const modes = (mode || '').split('+');
const handover = modes.includes('handover');
const ended = modes.includes('ended');
const onPurrLay = modes.includes('purrlay');
if (!browser || !existsSync(browser)) {
    console.log('SKIPPED: no Chrome or Edge found. Set PURR_BROWSER to run web tests.');
    process.exit(0);
}

const listen = server => new Promise(resolve => server.listen(0, '127.0.0.1', resolve));

const relay = createRelay({ iceServers: [] }); // Players on one machine need no STUN
await listen(relay);
// A page's host allocates its room with no `GET /join` probe first (a 404 a browser prints in red on every open): the
// stand-in refuses its first code as taken, and the host has to open the room under another
const purrlay = onPurrLay ? await createPurrLay({ takenAllocations: handover || ended ? 0 : 1 }) : null;
const relayUrl = process.env.PURR_RELAY || purrlay?.url || `ws://127.0.0.1:${relay.address().port}`;
const game = await readFile(gamePage);

const page = `<!doctype html>
<meta charset="utf-8">
<title>Purr rooms test</title>
<body>
<script>
  const relay = ${JSON.stringify(relayUrl)};
  const handover = ${JSON.stringify(handover)};
  const ended = ${JSON.stringify(ended)};
  // On PurrLay, with \`ended\`, a bystander is in the match as its host ends it, whom the host has to send away
  const bystander = ${JSON.stringify(ended && onPurrLay)};
  let hosted = null; // Its code and key, with \`ended\`
  const policy = ${JSON.stringify(process.env.PURR_ICE_POLICY || 'all')};
  const playing = {}; // Each player's frame
  function openFrame(who, src) {
    const frame = document.createElement('iframe');
    frame.src = ${modes.includes('isolated')} && who === 'joiner' ? src.replace('127.0.0.1', 'localhost') : src;
    document.body.append(frame);
    playing[who] = frame;
  }
  const player = (who, args) => openFrame(who, 'game.html?who=' + who + '&relay=' + encodeURIComponent(relay) + '&policy=' + policy + '&args=' + args);
  let hostCode = '';
  const log = [];
  const ok = new Set();
  const before = {}, after = {};
  let reported = false;
  const accounts = { asked: false, given: 0 }; // Frames asked how their channels stand, once one failed
  function report(passed) {
    if (reported) return;
    reported = true;
    fetch('result', { method: 'POST', body: JSON.stringify({ passed, log }) });
  }
  addEventListener('message', ({ data }) => {
    log.push((performance.now() / 1000).toFixed(3) + ' ' + data.who + ': ' + data.line);
    fetch('say', { method: 'POST', body: data.who + ': ' + data.line }); // As it happens, in case the page hangs
    const keyed = /^room ([0-9A-Z]{6}) key ([0-9a-f]+)$/.exec(data.line);
    if (keyed) {
      hosted = keyed;
      if (bystander) player('bystander', 'handover-join,' + keyed[1] + ',2');
      else playing.host.contentWindow.postMessage({ tell: 'end' }, '*');
    }
    if (bystander && data.who === 'bystander' && data.line === 'connected') playing.host.contentWindow.postMessage({ tell: 'end' }, '*');
    if (ended && data.who === 'host' && data.line === 'ended') {
      fetch('heard?code=' + hosted[1]).then(r => r.text()).then(heard => {
        if (heard === 'yes') player('late', 'migrate,' + hosted[1] + ',' + hosted[2]);
        else log.push('the relay never heard the match ended'), report(false);
      });
    }
    if (ended && data.who === 'late' && data.line.startsWith('migrated')) {
      if (data.line !== 'migrated -2') log.push('the relay never said the match ended');
      report(data.line === 'migrated -2');
    }
    const room = /^room ([0-9A-Z]{6})$/.exec(data.line);
    if (room && data.who === 'host') hostCode = room[1];
    // The joiner's page is the host's invite, as a friend would open it: the host's page without its query, and
    // ?join= with the code, which purr.js makes --join. What the page needs besides goes after it.
    const invite = /^invite (.*)$/.exec(data.line);
    if (invite && data.who === 'host' && !handover) {
      const expected = new URL('game.html', location.href).href + '?join=' + hostCode;
      if (invite[1] !== expected) log.push('the invite is "' + invite[1] + '", not "' + expected + '"'), report(false);
      else openFrame('joiner', invite[1] + '&who=joiner&relay=' + encodeURIComponent(relay) + '&policy=' + policy);
    }
    if (room && data.who === 'host' && handover) {
      player('a', 'handover-join,' + room[1] + ',2');
      player('b', 'handover-join,' + room[1] + ',3');
    }
    const number = /player ([0-9]+)/.exec(data.line);
    if (handover && data.line.startsWith('ok before')) {
      before[data.who] = number[1];
      if (Object.keys(before).length === 2) playing.host.contentWindow.postMessage({ tell: 'leave' }, '*');
    }
    if (handover && data.line.startsWith('ok after')) {
      after[data.who] = { player: number[1], hosting: data.line.endsWith('hosting') };
      const done = Object.keys(after);
      if (done.length === 2) {
        const same = done.every(w => before[w] === after[w].player);
        const hosts = done.filter(w => after[w].hosting).length;
        if (!same) log.push('another player after the match changed hands');
        if (hosts !== 1) log.push(hosts + ' of them host the room');
        report(same && hosts === 1);
      }
    }
    if (!handover && data.line.startsWith('ok')) {
      ok.add(data.who);
      if (ok.size === 2) report(true);
    }
    // A player failed: every frame says how its data channels stand first (web_rooms.html), so the log says
    // which way messages stopped
    // The bystander's match ends with its host's: that's no failure
    if (/^(FAIL|exit|abort)/.test(data.line) && !accounts.asked && data.who !== 'bystander') {
      accounts.asked = true;
      for (const frame of Object.values(playing)) frame.contentWindow.postMessage({ account: true }, '*');
    }
    if (data.line === 'account given' && ++accounts.given === Object.keys(playing).length) report(false);
  });
  player('host', ended ? 'end-host' : handover ? 'handover-host' : 'host');
</script>
`;

const said = []; // Every line, as it came
let finish;
const result = new Promise(resolve => { finish = resolve; });
const server = createServer((request, response) => {
    if (request.url === '/') {
        response.writeHead(200, { 'content-type': 'text/html; charset=utf-8' });
        response.end(page);
    } else if (request.url.startsWith('/game.html')) {
        response.writeHead(200, { 'content-type': 'text/html; charset=utf-8' });
        response.end(game);
    } else if (request.url === '/say' && request.method === 'POST') {
        let body = '';
        request.on('data', chunk => { body += chunk; });
        request.on('end', () => {
            response.end();
            said.push(body);
        });
    } else if (request.url.startsWith('/heard?')) {
        // Whether the relay heard the match in room `code` ended, once it did
        // (or 15 seconds on), so the late player can't get there first. A
        // relay elsewhere can't be asked: yes at once.
        const code = new URL(request.url, 'http://here').searchParams.get('code');
        const asked = Date.now();
        const answer = () => {
            // PurrLay hears so as it takes the room away
            if (process.env.PURR_RELAY || (purrlay ? purrlay.removed.has(code) : relay.ended.has(code))) response.end('yes');
            else if (Date.now() - asked > 15000) response.end('no');
            else setTimeout(answer, 20);
        };
        answer();
    } else if (request.url === '/result' && request.method === 'POST') {
        let body = '';
        request.on('data', chunk => { body += chunk; });
        request.on('end', () => {
            response.end();
            finish(JSON.parse(body));
        });
    } else {
        response.writeHead(404);
        response.end();
    }
});
await listen(server);

// Absolute, and there already: otherwise Chrome shows a dialog about it, even headless
const profileDir = resolve(profile);
rmSync(profileDir, { recursive: true, force: true });
mkdirSync(profileDir, { recursive: true });
const child = spawn(browser, [
    '--headless',
    ...(modes.includes('isolated') ? ['--site-per-process', '--host-resolver-rules=MAP localhost 127.0.0.1'] : []),
    '--no-first-run',
    '--no-default-browser-check',
    '--disable-extensions',
    '--mute-audio', // Headless, it still plays through the machine's device
    `--user-data-dir=${profileDir}`,
    '--remote-debugging-pipe', // Ask Chrome to close its children and release the profile.
    // Both players are on this machine: let WebRTC use its real addresses
    '--disable-features=WebRtcHideLocalIpsWithMdns',
    '--allow-loopback-in-peer-connection',
    `http://127.0.0.1:${server.address().port}/`,
], { stdio: ['ignore', 'ignore', 'ignore', 'pipe', 'pipe'] });
child.stdio[4].resume();
child.stdio[3].on('error', error => finish({ passed: false, log: [`browser control: ${error.message}`] }));
child.on('error', error => finish({ passed: false, log: [`${browser}: ${error.message}`] }));
let exited = false;
const gone = new Promise(resolve => child.on('close', code => {
    exited = true;
    finish({ passed: false, log: [...said, `the browser exited with ${code} before reporting a result`] });
    resolve(true);
}));
const timeout = setTimeout(() => finish({ passed: false, log: [...said, 'the page said nothing more for 60 seconds'] }), 60000);

let { passed, log } = await result;
clearTimeout(timeout);
// Every byte went through PurrLay, and it counted them (a match ended has none); a deployed one isn't seen from here
if (purrlay && !process.env.PURR_RELAY) {
    const counted = [...purrlay.rooms.values()];
    if (!ended && !counted.some(room => room.bytesIn > 0 && room.bytesOut > 0)) {
        passed = false;
        log.push('PurrLay counted no bytes both ways: ' + JSON.stringify(counted.map(r => [r.bytesIn, r.bytesOut])));
        log.push('it was asked ' + purrlay.asked.map(a => a.path + (a.headers.name ? ' ' + a.headers.name : '')).join(', ')
            + '; its rooms: ' + [...purrlay.rooms].map(([name, r]) => name + (r.host ? ' hosted' : ' with no host')
            + ', ' + r.players.size + ' players').join('; '));
    }
    const paths = purrlay.asked.map(a => a.path);
    const allocations = purrlay.asked.filter(a => a.path === '/allocate_ws');
    if (paths.indexOf('/join') >= 0 && paths.indexOf('/join') < paths.indexOf('/allocate_ws')) {
        passed = false;
        log.push('the host probed its code with /join before it allocated its room: ' + paths.join(', '));
    }
    if (!handover && !ended && (allocations.length !== 2 || allocations[0].headers.name === allocations[1].headers.name)) {
        passed = false;
        log.push('the host did not open its room under a new code once its first was taken: '
            + allocations.map(a => a.headers.name).join(', '));
    }
    purrlay.close();
}
if (!exited) {
    let guard;
    const deadline = new Promise(resolve => { guard = setTimeout(() => resolve(false), 30000); });
    child.stdio[3].end(JSON.stringify({ id: 1, method: 'Browser.close' }) + '\0');
    const closed = await Promise.race([gone, deadline]);
    clearTimeout(guard);
    if (!closed) {
        passed = false;
        log.push('the browser did not close within 30 seconds');
        killTrees(child);
    }
}
for (const line of log) console.log(line);
if (ended) console.log(passed ? 'The match stayed ended.' : 'The match didn\'t stay ended.');
else if (handover) console.log(passed ? 'The match changed hands.' : 'The match didn\'t change hands.');
else console.log(passed ? 'Both players met in a room, and played on while the host\'s page was hidden.'
                        : 'The players didn\'t meet, or the match didn\'t go on while the host\'s page was hidden.');
process.exit(passed ? 0 : 1);
