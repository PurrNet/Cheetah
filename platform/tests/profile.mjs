// --profile's report (purr/profile_report.h) as the standard host writes it,
// over profile.purr: a system of the match and two views, at known places in
// that file. What's checked is what a report counts and says of its run; how
// long anything took is this machine's, and only has to be a time.
//
//   node profile.mjs <purr_platform_profile> <purr_platform_players> <scratch folder> [<its .names>]
//
// players.purr writes what it sees every frame into seen.txt in its data
// folder, so a measured run of it is compared with an unmeasured one.
//
// A release build's names are stripped: its report has "system 0" and "view 1",
// with no file or place, and the private map purrc writes beside the generated
// C (.names) says which they are.

import assert from 'node:assert/strict';
import { spawn, spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const [programArg, playersArg, scratchArg, namesArg] = process.argv.slice(2);
const program = resolve(programArg), players = resolve(playersArg), scratch = resolve(scratchArg);
rmSync(scratch, { recursive: true, force: true });
mkdirSync(scratch, { recursive: true });
const env = { ...process.env, PURR_HIDDEN: '1' };
const path = name => join(scratch, name);
const report = name => JSON.parse(readFileSync(path(name), 'utf8'));

// Each run and the interactive one end when the program does; their limits are for one that hangs, past what a loaded
// machine takes (the whole test passed ctest's 120 s there once, every run of it having passed)
function run(args, status = 0, which = program) {
    const result = spawnSync(which, ['--size', '320', '240', '--data-dir', 'data', ...args], { cwd: scratch, env, encoding: 'utf8', timeout: 120000 });
    assert.equal(result.error, undefined, String(result.error));
    assert.equal(result.status, status, `${args.join(' ')}: ${result.status}\n${result.stderr}\n${result.stdout}`);
    assert.doesNotMatch(result.stderr, /AddressSanitizer|UndefinedBehaviorSanitizer|runtime error:/);
    return result;
}

// Where profile.purr declares `kind name`: the line and column of the name, from 1
const game = readFileSync(fileURLToPath(new URL('./profile.purr', import.meta.url)), 'utf8').split('\n');
function declared(kind, name) {
    const line = game.findIndex(text => text.startsWith(`${kind} ${name}(`));
    assert.ok(line >= 0, `profile.purr declares no ${kind} ${name}`);
    return { line: line + 1, column: kind.length + 2 };
}
// The stripped names' map, `view 0` -> `Count`, where the build wrote one
const stripped = namesArg && existsSync(namesArg)
    ? new Map(readFileSync(namesArg, 'utf8').split('\n').filter(line => line && !line.startsWith('#')).map(line => line.trimEnd().split('\t')))
    : null;
// A row's name as written in profile.purr, through the map where the build stripped it
const nameOf = source => /^(system|view) \d+$/.test(source.name) && stripped?.has(source.name) ? stripped.get(source.name) : source.name;
function checkSource(source, kind, name) {
    if (nameOf(source) !== source.name) { // Stripped: no file or place in the report, only the map's name
        assert.equal(nameOf(source), name);
        assert.deepEqual({ file: source.file, line: source.line, column: source.column }, { file: null, line: 0, column: 0 });
        return;
    }
    assert.equal(source.name, name);
    assert.match(source.file.replaceAll('\\', '/'), /(^|\/)platform\/tests\/profile\.purr$/);
    assert.deepEqual({ line: source.line, column: source.column }, declared(kind, name), `where ${kind} ${name} is declared`);
}

// A row's times: its total over its calls and over the report's frames, and no frame's more than the total
function checkRow(row, measured) {
    for (const key of ['total_ms', 'mean_call_ms', 'mean_frame_ms', 'max_frame_ms']) assert.ok(Number.isFinite(row[key]) && row[key] >= 0, `${key}: ${row[key]}`);
    const near = (a, b) => Math.abs(a - b) <= 1e-6 * Math.max(a, b) + 1e-12;
    assert.ok(near(row.mean_call_ms, row.total_ms / row.calls), `mean_call_ms ${row.mean_call_ms} of ${row.total_ms} over ${row.calls}`);
    assert.ok(near(row.mean_frame_ms, row.total_ms / measured), `mean_frame_ms ${row.mean_frame_ms} of ${row.total_ms} over ${measured}`);
    assert.ok(row.max_frame_ms <= row.total_ms * (1 + 1e-6) + 1e-12);
}

const sha256 = createHash('sha256').update(readFileSync(program)).digest('hex');

// A report of `total` frames whose first `warmup` weren't measured. `alone`:
// a run of one, whose match is its own, so its system ran once every tick.
function checkReport(r, total, warmup, alone = true) {
    const measured = Math.max(0, total - warmup);
    assert.deepEqual(Object.keys(r), ['schema', 'version', 'metadata', 'frames', 'cpu_work', 'cpu_phases', 'ticks', 'ticks_alongside',
                                      'systems', 'views', 'workers', 'limits', 'semantics']);
    assert.equal(r.schema, 'purr.profile');
    assert.equal(r.version, 1);
    assert.deepEqual(r.frames, { total, warmup_requested: warmup, measured, first: measured ? warmup + 1 : 0, last: measured ? total : 0 });
    assert.deepEqual(Object.keys(r.metadata), ['title', 'compiler', 'executable_sha256', 'layout_hash', 'simulation_id', 'optimized', 'sanitized',
                                               'threads', 'player', 'players', 'width', 'height', 'scale', 'exit_code']);
    assert.equal(r.metadata.title, 'purr_platform_profile');
    assert.ok(typeof r.metadata.compiler === 'string' && r.metadata.compiler.length > 0);
    assert.equal(r.metadata.executable_sha256, sha256, "the program's own bytes");
    assert.match(r.metadata.layout_hash, /^[0-9a-f]{16}$/);
    assert.match(r.metadata.simulation_id, /^[0-9a-f]{64}$/);
    assert.equal(typeof r.metadata.optimized, 'boolean');
    assert.equal(typeof r.metadata.sanitized, 'boolean');
    assert.ok(Number.isInteger(r.metadata.threads) && r.metadata.threads >= 1);
    // The run's size is --size's, and its scale always 1
    assert.equal(r.metadata.width, 320);
    assert.equal(r.metadata.height, 240);
    assert.deepEqual(r.metadata.scale, [1, 1]);
    assert.equal(r.metadata.exit_code, 0);
    assert.deepEqual(Object.keys(r.cpu_phases), ['input', 'match', 'views', 'other']);
    for (const metric of [r.cpu_work, ...Object.values(r.cpu_phases)]) {
        assert.equal(metric.samples, measured);
        assert.equal(metric.quantile_samples, measured);
        assert.equal(metric.quantiles_estimated, false);
        if (measured) {
            for (const key of ['total_ms', 'mean_ms', 'min_ms', 'max_ms', 'p50_ms', 'p95_ms']) assert.ok(Number.isFinite(metric[key]) && metric[key] >= 0, `${key}: ${metric[key]}`);
            assert.ok(metric.min_ms <= metric.p50_ms && metric.p50_ms <= metric.p95_ms && metric.p95_ms <= metric.max_ms);
            assert.ok(metric.max_ms <= metric.total_ms * (1 + 1e-6) + 1e-12);
        } else {
            assert.equal(metric.total_ms, 0);
            for (const key of ['mean_ms', 'min_ms', 'max_ms', 'p50_ms', 'p95_ms']) assert.equal(metric[key], null);
        }
    }
    if (measured) { // A frame's parts are its work
        const parts = Object.values(r.cpu_phases).reduce((sum, metric) => sum + metric.total_ms, 0);
        assert.ok(Math.abs(parts - r.cpu_work.total_ms) <= 0.001 * measured + 1e-6, `parts ${parts} against work ${r.cpu_work.total_ms}`);
    }
    // No tick ran beside a frame: the game doesn't ask for that, and the run didn't
    assert.equal(r.ticks_alongside.samples, 0);
    assert.equal(r.ticks_alongside.mean_ms, null);
    assert.deepEqual(r.limits, { dropped_timing_observations: 0 });
    assert.deepEqual(Object.keys(r.semantics), ['cpu_work', 'ticks_alongside', 'systems', 'workers', 'quantiles']);
    if (!measured) {
        assert.deepEqual(r.ticks, { count: 0, systems_ms: 0, changes_events_tasks_ms: 0 });
        assert.deepEqual([r.systems, r.views, r.workers], [[], [], []]);
        return;
    }
    assert.ok(Number.isInteger(r.ticks.count) && r.ticks.count > 0);
    assert.ok(Number.isFinite(r.ticks.systems_ms) && r.ticks.systems_ms >= 0 && Number.isFinite(r.ticks.changes_events_tasks_ms) && r.ticks.changes_events_tasks_ms >= 0);
    assert.deepEqual(r.views.map(row => nameOf(row.source)).sort(), ['Count', 'Marks']);
    for (const row of r.views) { // Each view once a frame
        checkSource(row.source, 'view', nameOf(row.source));
        assert.equal(row.calls, measured);
        assert.equal(row.frames, measured);
        checkRow(row, measured);
    }
    assert.deepEqual(r.systems.map(row => nameOf(row.source)), ['Advance']);
    const system = r.systems[0];
    checkSource(system.source, 'system', 'Advance');
    assert.ok(system.calls > 0 && system.frames > 0 && system.frames <= measured);
    if (alone) assert.equal(system.calls, r.ticks.count, 'the system ran once a tick');
    checkRow(system, measured);
}

run(['--frames', '12', '--profile', path('baseline.json'), '--profile-warmup', '3']);
checkReport(report('baseline.json'), 12, 3);
writeFileSync(path('script.txt'), '3 key d\n20 quit\n');
run(['--script', path('script.txt'), '--profile', path('script.json')]);
checkReport(report('script.json'), 20, 0);
// A relative path is the folder's the run was started in
run(['--frames', '4', '--profile', 'relative.json', '--profile-warmup', '1']);
checkReport(report('relative.json'), 4, 1);
console.log('ok: frames, warmup, the run, every part of a frame, and each system and view by where it is declared');

// A warmup of every frame, or more: a report of the run with nothing measured
run(['--frames', '2', '--profile', path('empty.json'), '--profile-warmup', '2']);
checkReport(report('empty.json'), 2, 2);
run(['--frames', '2', '--profile', path('past.json'), '--profile-warmup', '50']);
checkReport(report('past.json'), 2, 50);
const unwritable = run(['--frames', '1', '--profile', path(`missing-${process.pid}/report.json`)], 1);
assert.match(unwritable.stderr, /couldn't write profile '.*report\.json'; choose a writable JSON path/);
for (const [args, said] of [
    [['--profile', path('unbounded.json')], /--profile needs --frames, --script or --interactive/],
    [['--frames', '1', '--profile-warmup', '0'], /--profile-warmup needs --profile <file\.json>/],
    [['--frames', '1', '--profile', path('bad.json'), '--profile-warmup', '-1'], /--profile-warmup/],
    [['--frames', '1', '--profile', path('bad.json'), '--profile-warmup', '1.5'], /--profile-warmup/],
    [['--frames', '1', '--profile', path('bad.json'), '--profile-warmup', '1000000001'], /a frame count from 0 to 1000000000/],
    [['--frames', '1', '--profile'], /a report path, like --profile profile\.json/],
    [['--frames', '1', '--profile', ''], /--profile takes a report path/],
    [['--frames', '1', '--profile', path('one.json'), '--profile', path('two.json')], /--profile takes one report path/],
    [['--frames', '1', '--profile', path('one.json'), '--profile-warmup', '1', '--profile-warmup', '2'], /--profile-warmup takes one frame count/],
]) assert.match(run(args, 2).stderr, said);
for (const name of ['unbounded.json', 'bad.json', 'one.json', 'two.json']) assert.ok(!existsSync(path(name)), `${name} was written by a refused run`);
console.log('ok: reports with nothing measured, a report that cannot be written, and arguments refused before anything runs');

// Several players: each writes its own, named by its number
run(['--frames', '30', '--players', '2', '--profile', path('players.json'), '--profile-warmup', '5']);
assert.ok(!existsSync(path('players.json')));
for (const player of [1, 2]) {
    const r = report(`players-${player}.json`);
    checkReport(r, 30, 5, false);
    assert.equal(r.metadata.player, player);
    assert.equal(r.metadata.players, 2);
}
const alone = report('baseline.json');
assert.deepEqual([alone.metadata.player, alone.metadata.players], [0, 0], 'a run of one has no player numbers');
console.log('ok: each player of a run writes its own report');

// Measuring changes nothing a game sees: players.purr's run, frame for frame
const seen = folder => readFileSync(join(scratch, folder, 'seen.txt'), 'utf8');
writeFileSync(path('play.txt'), '5 key d down\n25 key d up\n40 quit\n');
run(['--script', path('play.txt'), '--data-dir', 'measured', '--profile', path('play.json'), '--profile-warmup', '4'], 0, players);
run(['--script', path('play.txt'), '--data-dir', 'unmeasured'], 0, players);
assert.ok(seen('unmeasured').includes('frame 39 block 0 steps ') && seen('measured') === seen('unmeasured'));
assert.equal(report('play.json').frames.measured, 36);
console.log('ok: a measured run plays as an unmeasured one does');

// An interactive run: what it's asked while it waits adds no frame to the report
const child = spawn(program, ['--interactive', path('interactive.txt'), '--size', '320', '240', '--data-dir', 'data',
                              '--profile', path('interactive.json'), '--profile-warmup', '2'], { cwd: scratch, env, stdio: ['pipe', 'pipe', 'pipe'] });
let output = '', errors = '', pending, ended;
const lines = [];
const exit = new Promise((accept, reject) => {
    child.once('error', reject);
    child.once('exit', (code, signal) => {
        ended = { code, signal };
        if (pending) pending.reject(new Error(`unexpected interactive exit ${code}/${signal}: ${errors}`));
        accept(code);
    });
});
child.stderr.on('data', data => { errors += data; });
child.stdout.on('data', data => {
    output += data;
    for (;;) {
        const end = output.indexOf('\n');
        if (end < 0) break;
        const line = output.slice(0, end).trimEnd();
        output = output.slice(end + 1);
        if (!line.startsWith('purr: interactive ')) continue;
        if (pending) { const take = pending; pending = null; take.accept(line); }
        else lines.push(line);
    }
});
const next = () => {
    if (lines.length) return Promise.resolve(lines.shift());
    if (ended) return Promise.reject(new Error(`interactive already ended: ${JSON.stringify(ended)} ${errors}`));
    return new Promise((accept, reject) => { pending = { accept, reject }; });
};
const command = async (text, expected) => {
    child.stdin.write(text + '\n');
    assert.equal(await next(), expected, `${text}: ${errors}`);
};
const deadline = setTimeout(() => {
    child.kill();
    console.error(`profile interactive test timed out: ${errors}`);
    process.exit(1);
}, 120000);
try {
    assert.equal(await next(), 'purr: interactive ready 1');
    await command('step 4', 'purr: interactive ready 5');
    await command('status', 'purr: interactive ok 5');
    await command('20 key d', 'purr: interactive ok 5');
    await command('status', 'purr: interactive ok 5');
    await command('step 3', 'purr: interactive ready 8');
    child.stdin.end('quit\n');
    assert.equal(await exit, 0, errors);
    checkReport(report('interactive.json'), 8, 2);
    console.log('ok: an interactive run measures the frames it stepped, and no more for what it was asked between them');
} finally {
    clearTimeout(deadline);
    if (!ended) child.kill();
}
