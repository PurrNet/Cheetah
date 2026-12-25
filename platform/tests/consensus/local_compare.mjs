// Each side runs the ordinary two-player trial, including independent replay.
// The same seed fixes the trace. Socket reads and OS scheduling can still vary.
import { execFile } from 'node:child_process';
import { resolve } from 'node:path';
import { parseArgs, promisify } from 'node:util';

const { values, positionals } = parseArgs({ allowPositionals: true, options: {
    runs: { type: 'string', default: '2' }
} });
if (positionals.length !== 1 || !/^[1-5]$/.test(values.runs))
    throw Error('Use local_compare.mjs <website checkout> [--runs 1..5].');
if (process.env.FLY_APP_NAME) throw Error('Run this trial on a development machine.');
const site = resolve(positionals[0]), pairs = Number(values.runs), seed = 1847;
const env = { PURR_HIDDEN: '1', PURR_EXTERNAL_DIRS: '' };
for (const name of ['PATH', 'SystemRoot', 'TEMP', 'TMP', 'HOME', 'USERPROFILE', 'DOTNET_ROOT'])
    if (process.env[name]) env[name] = process.env[name];

const execute = promisify(execFile);
const stop = new AbortController();
process.once('SIGINT', () => stop.abort());
process.once('SIGTERM', () => stop.abort());

function metrics(row, profile, mode) {
    const peers = row?.prediction;
    if (row?.players !== 2 || row.seed !== seed || row.ticks !== 600 || row.reports !== 1200 ||
        row.history !== 0 || row.commands !== 23 || row.attachments !== 3 ||
        !Array.isArray(peers) || peers.length !== 2 || !peers.some(p => p?.slot === 0) ||
        (profile === 'clean' && row.network != null) ||
        (profile === 'impair' && !(row.network?.stalls > 0 && row.delayed > 0 && row.dropped > 0)) ||
        (profile === 'changing' && !row.network?.upstream))
        throw Error('Unexpected game, network profile or incomplete trial.');
    const p = peers.find(peer => peer?.slot === 1);
    if (!p || p.adaptive !== (mode === 'adaptive') ||
        ![p.eligible, p.missed, p.peak, p.replayed, p.reused, p.finalLead].every(Number.isSafeInteger) ||
        ![p.meanLead, p.p50Ms, p.p95Ms].every(Number.isFinite) ||
        p.eligible < 1 || p.eligible > row.ticks || p.missed < 0 || p.missed > p.eligible ||
        p.peak < 1 || p.peak > 60 || p.replayed < 0 || p.reused < 0 || p.reused > row.ticks ||
        p.finalLead < 0 || p.finalLead > 60 || p.meanLead < 0 || p.meanLead > 60 ||
        p.p50Ms < 0 || p.p95Ms < p.p50Ms)
        throw Error('Missing or inconsistent slot 1 metrics.');
    return p;
}

async function trial(profile, mode) {
    const args = ['local.mjs', site, '--players', '2', '--seed', String(seed)];
    if (profile !== 'clean') args.push('--' + profile);
    if (mode === 'adaptive') args.push('--adaptive');
    let stdout;
    try {
        // The supervisor bounds its own relay and peers. Give it time to drain
        // both replay checks and keep a hard outer limit for a stuck process.
        ({ stdout } = await execute(process.execPath, args, {
            cwd: import.meta.dirname, env, windowsHide: true, signal: stop.signal,
            timeout: 80000, killSignal: 'SIGKILL', maxBuffer: 128 * 1024
        }));
    } catch (error) {
        if (stop.signal.aborted) throw Error('Comparison stopped.');
        throw Error(`Trial failed (${error.signal ?? error.code}). Run local.mjs with the same options to diagnose it.`);
    }
    let row;
    try { row = JSON.parse(stdout.trimEnd().split('\n').at(-1)); }
    catch { throw Error('Missing JSON summary from local.mjs.'); }
    return metrics(row, profile, mode);
}

function aggregate(rows) {
    const sum = key => rows.reduce((total, row) => total + row[key], 0);
    const mean = key => Number((sum(key) / rows.length).toFixed(2));
    const eligible = sum('eligible'), missed = sum('missed');
    return { eligible, missed, missPct: Number((100 * missed / eligible).toFixed(2)),
        meanLead: mean('meanLead'), finalLead: mean('finalLead'), peak: Math.max(...rows.map(p => p.peak)),
        replayed: mean('replayed'), reused: mean('reused'), p50Ms: mean('p50Ms'), p95Ms: mean('p95Ms') };
}

console.error('Slot 1 totals count distinct scheduled input ticks, including expired unsent inputs and excluding scripted holds and drops.');
console.error('Peak is the maximum. Other metrics average the runs, including per-run percentiles from sampling to receipt for accepted eligible inputs.');
for (const profile of ['clean', 'impair', 'changing']) {
    const results = { fixed: [], adaptive: [] };
    for (let i = 0; i < pairs; i++) {
        for (const mode of i % 2 ? ['adaptive', 'fixed'] : ['fixed', 'adaptive']) {
            try { results[mode].push(await trial(profile, mode)); }
            catch (error) { throw Error(`${profile} pair ${i + 1} ${mode} — ${error.message}`); }
        }
        if (results.fixed[i].eligible !== results.adaptive[i].eligible)
            throw Error(`${profile} pair ${i + 1} has different eligible input counts.`);
    }
    console.log(JSON.stringify({ profile, pairs, seed, slot: 1,
        fixed: aggregate(results.fixed), adaptive: aggregate(results.adaptive) }));
}
