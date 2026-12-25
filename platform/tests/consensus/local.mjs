// The supervisor provisions rooms and compares results. Only the impaired
// peer's TCP stream passes through a local delay queue.
import { spawn, spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { once } from 'node:events';
import { readFileSync } from 'node:fs';
import { resolve } from 'node:path';
import { createInterface } from 'node:readline';
import { parseArgs } from 'node:util';
import { stress } from './local_stress.mjs';
import { impairedLink } from './local_link.mjs';

const { values, positionals } = parseArgs({ allowPositionals: true, options: {
    players: { type: 'string' }, seed: { type: 'string' }, stress: { type: 'string' }, android: { type: 'string' },
    sanitize: { type: 'boolean' }, impair: { type: 'boolean' }, interrupt: { type: 'boolean' },
    mixed: { type: 'boolean' }, settled: { type: 'boolean' }, baseline: { type: 'string' },
    'predict-baseline': { type: 'boolean' }, 'measure-replay': { type: 'boolean' }, lifecycle: { type: 'boolean' },
    adaptive: { type: 'boolean' }, changing: { type: 'boolean' }, browser: { type: 'boolean' },
    'false-reports': { type: 'string' }, build: { type: 'string' }, 'early-finish': { type: 'boolean' }
} });
const early = values['early-finish'];
const falseReports = values['false-reports'];
const savedBuild = values.build;
const revision = /^[0-9a-f]{7,40}$/;
const rooms = Number(values.stress ?? 1);
const players = Number(values.players ?? (values.stress || early ? 2 : 4));
if (values.android !== undefined && (!/^emulator-[0-9]+$/.test(values.android) ||
    Object.keys(values).some(key => !['android', 'players', 'seed', 'impair', 'adaptive', 'changing'].includes(key))))
    throw Error('Use --android emulator-<port> [--players 2|4] [--seed n] [--adaptive] [--impair | --changing].');
const androidSlots = !values.android ? undefined : players === 4 ? [1, 3] : [1];
if (early && (players !== 2 || Object.keys(values).some(key => !['early-finish', 'players', 'seed', 'sanitize'].includes(key))))
    throw Error('Use local.mjs <website checkout> --early-finish [--seed n] [--sanitize] for the two-player race.');
// In a two-player lifecycle run, let the browser exercise voluntary exit.
// Mixed runs reserve slot zero for the settled or older native client.
const browserSlots = !values.browser ? undefined : players === 4 ? [1, 3] :
    values.lifecycle && !values.mixed ? [0] : [1];
const seed = Number(values.seed ?? (players === 4 ? 2980 : 1847));
if (positionals.length !== 1 || ![2, 4].includes(players) || !Number.isInteger(rooms) ||
    rooms < 1 || rooms > 200 || [values.stress, values.impair, values.changing, values.interrupt].filter(Boolean).length > 1 ||
    (values.stress && (players !== 2 || values.settled || values.mixed || values.adaptive || values.browser)) ||
    (values.settled && (values.mixed || values.adaptive || values.browser || values.changing)) ||
    (values['predict-baseline'] && !values.baseline) ||
    (falseReports !== undefined && !['one', 'all'].includes(falseReports)) ||
    (falseReports && (values.lifecycle || values.stress || values.interrupt)) ||
    (values.baseline && falseReports === 'all') ||
    (values.lifecycle && (values.stress || values.interrupt || values.baseline)) ||
    (values['measure-replay'] && (values.stress || values.interrupt || values.sanitize)) ||
    (values.baseline !== undefined && (!values.mixed || !revision.test(values.baseline))) ||
    (savedBuild !== undefined && (!revision.test(savedBuild) || !values.baseline || savedBuild === values.baseline ||
        values.sanitize || values.interrupt)) ||
    !Number.isInteger(seed) || seed < 1 || seed > 0x7fffffff)
    throw Error('Use local.mjs <website checkout> [--players 2|4] [--mixed [--baseline sha [--build sha] [--predict-baseline]] | --settled] [--adaptive] [--browser] [--lifecycle | --false-reports one|all] [--impair | --changing | --interrupt | --stress 1..200] [--seed n] [--sanitize | --measure-replay]');

const dll = resolve(positionals[0], 'relay/PurrLay/bin/Release/net8.0/PurrLay.dll');
const binary = sha => resolve(import.meta.dirname, '../../../build', values.sanitize ? 'sanitize' : 'release',
    'bin/purr_platform_consensus' + (early ? '_finish' : sha ? '_baseline_' + sha : '') + (process.platform === 'win32' ? '.exe' : ''));
// A revision selects local files only. The game itself supplies the simulation
// ID for the relay, both clients' admission checks and the independent replay.
const game = binary(savedBuild), baseline = values.baseline ? binary(values.baseline) : game;
// Older PurrLay binaries ignore unrecognized flags and would start their normal listeners.
if (!readFileSync(dll).includes(Buffer.from('--consensus-local', 'utf16le')))
    throw Error('Build the website checkout with local consensus support first.');
if (process.env.FLY_APP_NAME) throw Error('Run this trial on a development machine.');
const env = { PURR_HIDDEN: '1', PURR_EXTERNAL_DIRS: '', DOTNET_CLI_TELEMETRY_OPTOUT: '1',
    DOTNET_NOLOGO: '1', RELAY_LISTEN_LOOPBACK: 'true', ASAN_OPTIONS: 'detect_leaks=0' };
for (const name of ['PATH', 'SystemRoot', 'TEMP', 'TMP', 'HOME', 'USERPROFILE', 'DOTNET_ROOT'])
    if (process.env[name]) env[name] = process.env[name];
const options = { env, windowsHide: true, cwd: import.meta.dirname };
const frames = ['--frames', '600'];
const identity = spawnSync(game, [...frames, '--build-id'], { ...options, timeout: 5000 });
const build = identity.stdout?.toString().trim();
if (identity.status !== 0 || !/^[0-9a-f]{64}$/.test(build))
    throw Error(savedBuild ? `Check the saved Release executable for ${savedBuild} in this checkout.` :
        `Build the native purr_platform_consensus${early ? '_finish' : ''} target in this checkout first.`);
if (values.baseline) {
    const previous = spawnSync(baseline, [...frames, '--build-id'], { ...options, timeout: 5000 });
    if (previous.status !== 0 || previous.stdout.toString().trim() !== build)
        throw Error('Use a saved client from this checkout with the same simulation ID.');
}
const controls = new Set();
const abort = new AbortController();
function start(program, args, timeout, stderr = 'inherit') {
    const child = spawn(program, args, { ...options, stdio: ['pipe', 'pipe', stderr], timeout });
    controls.add(child);
    child.stdin.on('error', () => {}); // Failure is reported by the child exit check.
    child.once('close', () => controls.delete(child));
    return child;
}
function stop() { abort.abort(); for (const child of controls) child.kill(); }
process.once('SIGINT', stop);
process.once('SIGTERM', stop);

function hello(room, slot) {
    return { protocol: 1, room: room.room, ticket: room.tickets[slot], build };
}

async function refused(port, request) {
    const ws = new WebSocket(`ws://127.0.0.1:${port}/`);
    const limit = setTimeout(() => ws.close(), 3000);
    try {
        await new Promise((ok, fail) => {
            let sent = 0;
            ws.onopen = () => { sent = performance.now(); ws.send(Buffer.from(JSON.stringify(request))); };
            ws.onmessage = () => fail(Error('The relay welcomed an incompatible peer.'));
            ws.onclose = () => sent && performance.now() - sent < 2800 ? ok() : fail(Error('Admission timeout.'));
        });
    } finally { clearTimeout(limit); ws.close(); }
}

let emulator;
async function nativePeer(port, room, slot, predict, impaired, previous, script) {
    const mode = !predict ? '--peer' : values.adaptive && !previous ? '--adaptive' : '--predict';
    const args = [...frames, mode, port, slot, players, seed, Number(slot === 3),
        Number(impaired), ...(script ? [script] : [])].map(String);
    const peer = androidSlots?.includes(slot) ? emulator.play(start, args) : start(previous ? baseline : game,
        args, values.interrupt ? 10000 : 30000, values.interrupt ? 'pipe' : 'inherit');
    const done = once(peer, 'close');
    let output = '', diagnostic = '';
    peer.stdout.setEncoding('utf8').on('data', data => { output += data; });
    peer.stderr?.setEncoding('utf8').on('data', data => { diagnostic += data; });
    peer.stdin.end(JSON.stringify(hello(room, slot)) + '\n');
    const [exit] = await done;
    if (values.interrupt) {
        const failure = /^Local PurrLay peer (\d+) failed at tick (\d+) \(history 0, commands \d+, uploads \d+\)\.$/.exec(diagnostic.trim());
        if (exit !== 1 || output || !failure || Number(failure[1]) !== slot ||
            Number(failure[2]) < 60 || Number(failure[2]) >= 600)
            throw Error(`Unexpected result from player ${slot} after relay loss (exit ${exit}).`);
        return Number(failure[2]);
    }
    if (exit !== 0) throw Error(`Player ${slot} failed (exit ${exit}).`);
    return JSON.parse(output);
}

function checkTiming(p) {
    if (![p.eligible, p.missed, p.unsent, p.finalLead, p.highestLead, p.raises, p.decreases]
            .every(n => Number.isSafeInteger(n) && n >= 0) ||
        ![p.p50Ms, p.p95Ms, p.meanLead].every(Number.isFinite) || p.p50Ms < 0 || p.p95Ms < p.p50Ms ||
        p.adaptive !== !!values.adaptive || !p.eligible || p.eligible > 600 || p.missed > p.eligible ||
        p.unsent > p.missed || p.highestLead < 5 || p.highestLead > 12 || p.meanLead < 3 ||
        p.meanLead > p.highestLead || p.finalLead < 3 || p.finalLead > p.highestLead ||
        (!values.adaptive && (p.finalLead !== 5 || p.meanLead !== 5 || p.raises || p.decreases)))
        throw Error(`Invalid input timing for player ${p.slot}.`);
    if (p.slot === 1 && values.adaptive && values.changing &&
        (!p.raises || !p.decreases || p.highestLead <= 5 || p.finalLead >= p.highestLead))
        throw Error('Lead did not rise above five and recover on the changing link.');
}

async function play(port, room, slot) {
    const impaired = Boolean(values.impair && slot === 1);
    const previous = values.mixed && slot === 0;
    const predict = !values.settled && (!previous || values['predict-baseline']);
    const browser = browserSlots?.includes(slot);
    const alter = falseReports === 'all' || (falseReports === 'one' && slot === 1);
    const script = alter ? '--false-reports' : values.lifecycle ? '--lifecycle' : undefined;
    const result = browser
        ? await (await import('./local_browser.mjs')).browserPeer({ port, slot, players, seed,
            hello: hello(room, slot), adaptive: !!values.adaptive, impair: impaired,
            interrupt: !!values.interrupt, script, savedBuild, signal: abort.signal })
        : await nativePeer(port, room, slot, predict, impaired, previous, script);
    if (values.interrupt) {
        if (!Number.isInteger(result) || result < 60 || result >= 600)
            throw Error(`Player ${slot} did not report an interrupted match.`);
        return result;
    }
    if (values.lifecycle) {
        if (result.endAttempts !== 2) throw Error(`Player ${slot} did not try End twice.`);
        if (slot === 0) {
            if (result.slot !== slot || result.left !== 450 || 'winner' in result || 'score' in result)
                throw Error('The creator must leave after 450 ticks without a match result.');
            return result;
        }
    }
    if (result.slot !== slot || (slot === 3 ? result.history <= 260 : result.history !== 0))
        throw Error('Incorrect slot or resume boundary.');
    if (impaired && (!result.delayed || !result.dropped)) throw Error('Missing input impairment.');
    if (predict && (![result.replayed, result.reused, result.peak, result.batch].every(Number.isSafeInteger) ||
        result.replayed < 1 || result.reused < 1 || result.peak < 2 || result.peak > 60 ||
        result.batch < 1 || result.batch > 8))
        throw Error(`Player ${slot} did not exercise bounded prediction, reuse and rollback.`);
    if (predict && !previous) checkTiming(result);
    if (predict && impaired && (!result.independent || result.peak <= 9 || result.batch < 2))
        throw Error('The local clock did not predict through a remote input timeout.');
    if (!predict && result.peak) throw Error('The settled client unexpectedly predicted.');
    return result;
}

// A close can reach the relay a few ticks after the last report. Rebuild
// the unread traffic from the retained roster, never a peer's estimate.
function validateExit(answer, creator) {
    const { left } = creator;
    if (answer.leaveDigest !== creator.digest || answer.hashes[left - 1] !== creator.hash ||
        answer.active.length !== 600 || answer.sizes.length !== 600)
        throw Error('The creator did not leave on the verified prefix.');
    const removed = answer.active.findIndex(mask => !(mask & 1));
    if (removed < left || answer.active.slice(removed).some(mask => mask & 1))
        throw Error('The creator must be removed exactly once and stay gone.');
    return { left, removed, unread: answer.sizes.slice(left, removed).reduce((sum, size) => sum + size + 1, 0) };
}

function validate(row, peers) {
    const record = Buffer.from(row.record, 'base64');
    const header = Buffer.alloc(68);
    header.writeUInt32LE(seed);
    header.write(build, 4, 'hex');
    header.write(row.digest, 36, 'hex');
    if (row.build !== build || row.seed !== seed || createHash('sha256').update(record).digest('hex') !== row.digest)
        throw Error('The local service returned a mismatched match record.');
    const replay = input => spawnSync(game, [...frames, values.lifecycle ? '--validate-exit' : '--validate'],
        { ...options, input, timeout: 10000 });
    const input = Buffer.concat([header, record]);
    const started = performance.now();
    const verified = replay(input);
    if (verified.status !== 0) throw Error('The independent replay failed.');
    const answer = JSON.parse(verified.stdout);
    const processMs = Number((performance.now() - started).toFixed(2));
    let validation;
    if (values['measure-replay']) {
        const measured = spawnSync(game, [...frames, '--measure-replay'], { ...options, input, timeout: 30000 });
        if (measured.status !== 0) throw Error('Failed to time independent replay.');
        validation = { processMs, ...JSON.parse(measured.stdout) };
        if (!(validation.cpuMsPerMatch > 0 && validation.p50Ms > 0 && validation.p95Ms >= validation.p50Ms))
            throw Error('Invalid replay timings.');
    }
    input[input.length - 1] ^= 1;
    if (replay(input).status !== 1) throw Error('A damaged record must fail validation.');
    const exit = values.lifecycle ? validateExit(answer, peers[0]) : undefined;
    const survivors = exit ? peers.slice(1) : peers;
    for (const peer of survivors) {
        if (peer.digest !== row.digest || peer.hash !== answer.hash || peer.score !== answer.score ||
            peer.winner !== answer.winner || peer.late !== survivors[0].late)
            throw Error(`Player ${peer.slot} disagrees with the verified match.`);
    }
    const reports = Buffer.from(row.reporters, 'base64'), hashes = Buffer.from(row.hashes, 'base64');
    const history = peers[3]?.history ?? 0;
    const expected = players * 600 - Math.max(0, history - 260) - (exit ? 600 - exit.left : 0);
    if (row.dispute !== (falseReports === 'one' ? 120 : null) || row.reports !== expected ||
        reports.length !== 600 || hashes.length !== 4800 || answer.hashes.length !== 600)
        throw Error('Unexpected first dispute or incomplete reports.');
    const mismatches = [];
    for (let t = 0; t < 600; t++) {
        let mask = t >= 260 && t < history ? 7 : (1 << players) - 1;
        if (exit && t >= exit.left) mask &= ~1;
        if (reports[t] !== mask) throw Error(`Incomplete world reports at tick ${t}.`);
        // Protocol 1 retains the first report, which can come from either
        // side of a disagreement. Replay has already derived its own hash.
        const difference = hashes.readBigUInt64LE(t * 8) ^ BigInt('0x' + answer.hashes[t]);
        if (difference === 0n) continue;
        if (!falseReports || (t !== 120 && t !== 599) || difference !== 1n)
            throw Error(`Unexpected world report at tick ${t}.`);
        mismatches.push(t);
    }
    if (falseReports === 'all' && mismatches.length !== 2)
        throw Error('Replay must detect both unanimous false reports.');
    const audit = falseReports ? { falseReports, firstDispute: row.dispute, firstReportMismatches: mismatches } : undefined;
    const prediction = peers.filter(p => p.peak).map(({ slot, peak, replayed, reused, independent, batch,
        adaptive, eligible, missed, unsent, meanLead, highestLead, finalLead, raises, decreases, p50Ms, p95Ms }) =>
        ({ slot, peak, replayed, reused, independent, batch, adaptive, eligible, missed, unsent, meanLead,
            highestLead, finalLead, raises, decreases, p50Ms, p95Ms }));
    return { players, seed, ticks: 600, history, reports: row.reports, audit, prediction, baseline: values.baseline, savedBuild,
        exit, endAttempts: exit ? peers.map(p => p.endAttempts) : undefined, commands: survivors[0].commands,
        attachments: survivors[0].attachments, late: survivors[0].late, delayed: peers[1].delayed, dropped: peers[1].dropped,
        winner: answer.winner, score: answer.score, validation,
        hash: answer.hash, recordBytes: record.length, bytesSent: peers.reduce((n, p) => n + p.bytesSent, 0),
        bytesReceived: peers.reduce((n, p) => n + p.bytesReceived, 0), unread: (peers[3]?.unread ?? 0) + (exit?.unread ?? 0) };
}

async function run() {
    const host = start('dotnet', [dll, '--consensus-local'], 50000);
    const exited = once(host, 'close');
    const lines = createInterface({ input: host.stdout })[Symbol.asyncIterator]();
    async function read(type) {
        const { value, done } = await lines.next();
        if (done) throw Error(`Local relay stopped before ${type}.`);
        let message;
        try { message = JSON.parse(value); } catch { throw Error('Invalid local relay control record.'); }
        if (message.type !== type) throw Error(`Expected local relay ${type}.`);
        return message;
    }
    host.stdin.write(JSON.stringify({ rooms, players, seed, build, notifyPlaying: !!values.interrupt,
        verifiedFinish: early }) + '\n');
    const ready = await read('ready'), { port } = ready;
    if (!Number.isInteger(port) || port < 1 || port > 65535 || ready.rooms.length !== rooms)
        throw Error('Invalid loopback listener or room count.');
    const room = ready.rooms[0], good = hello(room, 0);
    console.log(`Local PurrLay on 127.0.0.1:${port}, ${rooms} room(s), ${players} players per room.`);
    await refused(port, { ...good, protocol: 2 });
    await refused(port, { ...good, build: '0'.repeat(64) });
    await refused(port, { ...good, ticket: '0'.repeat(64) });
    if (early) {
        const { finishRoom } = await import('./local_finish.mjs');
        const summary = await finishRoom({ port, room, seed, build, game, frames, options, start,
            hello, host, read, signal: abort.signal });
        const { cpuMs, peakBytes } = await read('stopped');
        if ((await exited)[0] !== 0) throw Error('Local PurrLay failed to seal the finish.');
        console.log(JSON.stringify({ ...summary, relayCpuMs: Math.round(cpuMs), relayPeakBytes: peakBytes }));
        return;
    }
    if (values.interrupt) {
        const stopDuringPlay = async () => {
            const { tick } = await read('playing');
            if (tick < 60 || tick >= 600 || !host.kill()) throw Error('Failed to interrupt the live relay.');
            if ((await exited)[0] === 0) throw Error('Relay completed an interrupted match.');
            return tick;
        };
        const peers = room.tickets.map((_, slot) => play(port, room, slot));
        try {
            const [tick, ...applied] = await Promise.all([stopDuringPlay(), ...peers]);
            console.log(JSON.stringify({ players, interruptedAt: tick, applied, results: 0, browserSlots }));
        } finally {
            stop();
            await Promise.allSettled(peers);
        }
        return;
    }
    const link = values.impair || values.changing
        ? await impairedLink(port, seed, values.changing ? 'changing' : undefined) : null;
    let trial, network;
    const peers = values.stress ? [] :
        room.tickets.map((_, slot) => play(slot === 1 && link ? link.port : port, room, slot));
    try {
        trial = values.stress ? await stress(port, ready.rooms, seed, build) : await Promise.all(peers);
    } catch (error) {
        stop();
        await Promise.allSettled(peers);
        if (link) await link.close().catch(() => {});
        throw error;
    }
    if (link) network = await link.close();
    if (values.changing && (!network.upstream ||
        Object.values(network.upstream).some(phase => !phase.reads || !phase.bytes)))
        throw Error('The peer did not send through all three delay phases.');
    if (values.impair && (!network.stalls || network.minDelayMs >= network.maxDelayMs))
        throw Error('No retransmission stall or jitter observed on the impaired connection.');
    host.stdin.end('finish\n');
    const results = [];
    for (const expected of ready.rooms) {
        const row = await read('result');
        if (row.room !== expected.room) throw Error('Incorrect room in the relay record.');
        results.push(row);
    }
    const { cpuMs, peakBytes, queuedPasses } = await read('stopped');
    if ((await exited)[0] !== 0) throw Error('Local PurrLay failed to shut down.');
    const summary = values.stress ? trial : validate(results[0], trial);
    if (results.reduce((n, r) => n + r.bytesIn, 0) !== summary.bytesSent ||
        results.reduce((n, r) => n + r.bytesOut, 0) !== summary.bytesReceived + (summary.unread ?? 0))
        throw Error('Relay and peer traffic counts differ.');
    console.log(JSON.stringify({ ...summary, browserSlots, androidSlots,
        network, relayCpuMs: Math.round(cpuMs), relayPeakBytes: peakBytes, queuedPasses }));
}

try {
    if (androidSlots) emulator = (await import('./local_android.mjs')).connect(values.android, build);
    await run();
} finally {
    stop();
    emulator?.close();
}
