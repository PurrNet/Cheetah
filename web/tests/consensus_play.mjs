// @purrnet/consensus/play: a match played from code in the replay file `purr replay` makes. A new one, and a recorded one
// whose players are taken over at any tick: told what they did, they do it to the same hash each tick, and told anything
// else, what comes of it is a recording that a studio's own check reads as any other.
//
//   node web/tests/consensus_play.mjs --purr <an installed purr>
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { once } from 'node:events';
import { mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { PlayableBuild, readResult, Replay } from '../packages/consensus/dist/index.js';

const web = resolve(fileURLToPath(new URL('..', import.meta.url)));
const purr = resolve(process.argv[process.argv.indexOf('--purr') + 1]);
const root = join(web, 'tests', '.out', 'consensus-play');
rmSync(root, { recursive: true, force: true });

async function run(...args) {
    const child = spawn(purr, args, { cwd: root, windowsHide: true, env: { ...process.env, PURR_HIDDEN: '1' } });
    let said = '';
    for (const stream of [child.stdout, child.stderr]) stream.on('data', text => { said += text; });
    const [code] = await once(child, 'close');
    assert.equal(code, 0, said);
}
async function replayFile(name, source) {
    mkdirSync(join(root, name), { recursive: true });
    writeFileSync(join(root, name, 'game.purr'), source);
    await run('web', name, '-o', `${name}-web`, '--distribution');
    const id = /^ {4}simulation: "([0-9a-f]{64})",$/m.exec(readFileSync(join(root, `${name}-web`, 'game.js'), 'utf8'))[1];
    await run('replay', name, '--simulation', id, '-o', `${name}.prw`);
    return { id, file: readFileSync(join(root, `${name}.prw`)) };
}

const [arena, silent, solo] = await Promise.all([replayFile('arena', `
settings { tickRate = 30; maxPlayers = 4; title = "Arena"; appId = "tests.play"; }
enum Weapon { None, Bow, Axe }
flags enum Perks { Fast, Strong, Quiet }
struct Aim { float3 at; float power = 1; }
input Controls { float2 move; bool jump; Weapon weapon; Perks perks; Aim aim; int gear = 2; [Absolute] float yaw;
    [Reads("dash.performed")] bool action0; [Reads("InputSystem.actions.FindAction(\\"Player/Aim\\").ReadValue<Vector2>()")] float2 action1; }
component Walker { float2 at; int jumps; int hops; int dashes; float2 aimed; Weapon weapon; Perks perks; float power; int gear; float yaw; string name; long worth; PlayerID friend; Entity target; }
struct Outcome { PlayerID winner; int score; }
singleton Ending { [MatchResult] Outcome outcome; }
singleton Counts { int joined; int left; int ticks; int luck; }
scene Main { }
event(PlayerJoined joined) Come(mut Counts counts) { counts.joined++; Spawn(Walker { }, Owner { player = joined.player }); }
event(PlayerLeft gone) Go(mut Counts counts) { counts.left++; }
system Walk(Controls input, Devices devices, mut Walker walker, with Owner)
{
    walker.at += input.move;
    if (input.jump.down) walker.jumps++;
    if (devices.keyboard.space.pressed) walker.hops++;
    if (input.action0) walker.dashes++;
    walker.aimed = input.action1;
    walker.weapon = input.weapon; walker.perks = input.perks; walker.power = input.aim.power; walker.gear = input.gear; walker.yaw = input.yaw;
}
system Count(mut Counts counts) { counts.ticks++; counts.luck = Random.NextInt(1000000); }
command(string name, long worth = 1, PlayerID friend = default, Entity target = default, List<int> scores = default)
    Rename(Owner owner, mut Walker walker, PlayerID sender)
{
    if (sender != owner.player) return;
    walker.name = name; walker.worth = worth; walker.friend = friend; walker.target = target;
    for (int i = 0; i < scores.count; i++) walker.worth += scores[i];
}
namespace Lobby { command() Names_Shout(mut Counts counts, PlayerID sender) { counts.luck++; } }
command() Other_Shout(mut Counts counts, PlayerID sender) { counts.luck++; }
command() Win(mut Ending ending, PlayerID sender) { ending.outcome.winner = sender; ending.outcome.score = 7; Scene.Finish(); }
`), replayFile('silent', `
settings { maxPlayers = 2; title = "Silent"; appId = "tests.silent"; }
singleton State { int score; }
scene Main { }
system Tick(mut State state) { state.score += 9; }
`), replayFile('solo', 'settings { maxPlayers = 1; title = "Solo"; appId = "tests.solo"; }\nscene Main { }\n')]);

// Fields a tool made for what a game's own code reads, as Unity's actions, go by what that is
const AIM = 'InputSystem.actions.FindAction("Player/Aim").ReadValue<Vector2>()';
const build = await PlayableBuild.load(arena.file);
assert.deepEqual([build.controls.players, build.controls.tickRate, build.controls.input.map(f => f.name)],
    [4, 30, ['move', 'jump', 'weapon', 'perks', 'aim', 'gear', 'yaw', 'dash.performed', AIM, 'camera', 'keyboard.space']]);
assert.deepEqual(build.controls.commands.map(c => [c.name, c.fields.map(f => f.type)]), [['Rename', ['string', 'long', 'player', 'entity', 'list']], ['Lobby.Names_Shout', []], ['Other_Shout', []], ['Win', []]]);
const walkers = match => [...match.entities('Walker').values()], named = (match, name) => walkers(match).find(w => w.name === name);

// A new match: its players hold what they're told until told otherwise, and say commands by the names the code has
const first = build.start({ players: 2, seed: 7 });
assert.deepEqual([first.tick, first.players, first.controlled, first.hash, first.result()], [0, [], [1, 2], 0n, null]);
first.command(1, 'Rename', { name: 'one' }).command(2, 'Rename', { name: 'nobody', worth: 5n });
first.run();
assert.deepEqual([first.players, first.singleton('Counts').joined, walkers(first).length], [[1, 2], 2, 2]);
const [one, two] = ['one', 'two'].map((name, i) => {
    for (const entity of first.entities('Walker').keys()) first.command(i + 1, 'Rename', { name, worth: 9007199254740993n, friend: 2, scores: [1, 2] }, entity);
    return name;
});
first.input(1, { move: [1, 0.5], jump: true, perks: ['Fast', 'Quiet'], weapon: 'Axe', aim: { power: 3 }, yaw: 2, 'keyboard.space': true, 'dash.performed': true, [AIM]: [0, 1] });
assert.equal(first.run(3), 3);
assert.deepEqual([named(first, one).dashes, named(first, one).aimed, first.inputOf(1)[AIM], first.inputOf(1)['dash.performed'], first.inputOf(1).action0],
    [3, { x: 0, y: 1 }, { x: 0, y: 1 }, true, undefined]);
const { at, jumps, hops, weapon, perks, power, gear, yaw, worth, friend } = named(first, one);
assert.deepEqual([at, jumps, hops, weapon, perks, power, gear, yaw, worth, friend], [{ x: 3, y: 1.5 }, 1, 3, 'Axe', 5, 3, 2, 2, 9007199254740996n, 2]);
assert.deepEqual([first.inputOf(1).move, first.inputOf(2).move, first.inputOf(3)], [{ x: 1, y: 0.5 }, { x: 0, y: 0 }, undefined]);
first.input(1, { jump: false, move: { x: -1 } }).run();
assert.deepEqual([named(first, one).at, named(first, one).jumps, named(first, two).at], [{ x: 2, y: 2 }, 1, { x: 0, y: 0 }], "what isn't said stays held");
first.leave(2).run();
assert.deepEqual([first.players, first.singleton('Counts').left], [[1], 1]);
first.control(2).control(4).run();
assert.deepEqual([first.players, first.singleton('Counts').joined, first.finished], [[1, 2, 4], 4, false]);
first.command(4, 'Win');
assert.deepEqual([first.run(100), first.finished, first.run()], [1, true, 0]);
assert.deepEqual([first.result(), first.result(p => `acc_${p}`).winner], [{ winner: 4, score: 7 }, 'acc_4']);

// What it did is a recording as any other, which a studio's check reads
const kept = first.recording();
assert.equal(kept.match.build, arena.id);
const check = await (await Replay.load(arena.file)).run(kept.match, kept.inputs);
assert.deepEqual([check.outcome, check.ticks, readResult(check.result, p => p)], ['finished', first.tick, { winner: 4, score: 7 }], check.reason);

// A longer one, of players who never do the same for long, to be taken over
const steer = (tick, player) => ({ move: [(tick * player) % 7 - 3, (tick >> 3) % 3 - 1], jump: (tick + player) % 5 === 0, weapon: (tick >> 4) % 3, yaw: tick / 8, 'keyboard.space': tick % 11 < player });
const comes = { 0: [1, 2], 40: [3], 90: [4], 250: [2] }, goes = { 120: [2] };
function plays(match, tick, player) {
    match.input(player, steer(tick, player));
    if (tick % 50 === player) match.command(player, 'Rename', { name: `t${tick}` }, [...match.entities('Walker').keys()][0]);
}
const real = build.start({ players: [], seed: 99 }), hashes = [], ticks = 400, here = new Set();
for (let tick = 0; tick < ticks; tick++) {
    for (const p of comes[tick] ?? []) here.add(p) && real.control(p);
    for (const p of goes[tick] ?? []) here.delete(p) && real.leave(p);
    for (const p of here) plays(real, tick, p);
    real.run();
    hashes.push(real.hash);
}
const { match, inputs } = real.recording(), again = async (m) => (await (await Replay.load(arena.file)).run(m.recording().match, m.recording().inputs));
assert.equal(new Set(hashes).size, ticks);

// Followed to its end, it's the same match, to the byte
const seen = build.resume(match, inputs);
for (let tick = 0; tick < ticks; tick++) assert.deepEqual([seen.run(), seen.hash], [1, hashes[tick]], `tick ${tick}`);
assert.deepEqual([Buffer.compare(seen.recording().inputs, inputs), seen.recordingOver], [0, false]);

// Taken over at any tick and told what the player did, each tick after is the one the match had
for (const from of [0, 1, 45, 119, 249, 399]) {
    const taken = build.resume(match, inputs);
    taken.run(from);
    taken.control(1);
    for (let tick = from; tick < ticks; tick++) {
        plays(taken, tick, 1);
        taken.run();
        assert.equal(taken.hash, hashes[tick], `taken at ${from}, tick ${tick}`);
    }
}

// Told nothing they stand still, the others go on as they did, and given back they do what the recording has again
const still = build.resume(match, inputs);
still.run(100);
still.control(1);
const stood = walkers(still).map(w => JSON.stringify(w.at));
still.run(20);
assert.deepEqual([still.controlled, walkers(still).filter((w, i) => JSON.stringify(w.at) === stood[i]).length, still.hash === hashes[119]], [[1], 1, false]);
assert.deepEqual([still.inputOf(1).move, still.inputOf(1).yaw, still.inputOf(3).yaw], [{ x: 0, y: 0 }, 99 / 8, 119 / 8], "...but still look where they did");
still.follow(1).run();
assert.deepEqual([still.controlled, still.inputOf(1).move], [[], { x: (120 % 7) - 3, y: -1 + (120 >> 3) % 3 }]);
assert.deepEqual(still.players, [1, 3, 4], 'the second left there');
still.control(2).run();
assert.deepEqual(still.players, [1, 2, 3, 4], 'one the recording is without can be there');
still.follow(2).run();
assert.deepEqual(still.players, [1, 3, 4]);

// Past the recording's end nobody holds anything, and the match goes on
still.run(1000);
assert.deepEqual([still.recordingOver, still.players, still.inputOf(3).move], [true, [1, 2, 3, 4], { x: 0, y: 0 }]);
assert.equal((await again(still)).outcome, 'unfinished');
still.control(3).command(3, 'Win').run();
assert.deepEqual([still.finished, readResult((await again(still)).result, p => p).winner], [true, 3]);

// Back to any tick, with what was told since gone; and forward again, to the same
const end = still.tick;
for (const back of [end - 1, 700, 301, 300, 119, 5, 0]) {
    const other = still.fork();
    other.rewind(back);
    assert.deepEqual([other.tick, other.finished, still.tick], [back, false, end]);
    if (back && back <= 100) assert.equal(other.hash, hashes[back - 1]);
    if (back === 119) assert.equal(other.controlled[0], 1, 'it has what was told before it');
    other.run(1);
    assert.equal(other.tick, back + 1);
    if (back < 100) assert.deepEqual([other.hash, other.singleton('Counts').ticks], [hashes[back], back + 1]);
}
const steps = [];
for (const m of [still.fork().rewind(301), still.fork({ checkpoints: 1 }).rewind(301)]) steps.push([m.run(50), m.hash, m.singleton('Counts'), m.recording().match.inputs.sha256]);
assert.deepEqual(steps[0], steps[1]);

// A fork goes its own way
const left = build.start({ players: 1 }), right = (left.input(1, { move: [1, 0] }).run(4), left.fork());
left.input(1, { move: [0, 1] });
assert.deepEqual([left.run(2), right.run(2), walkers(left)[0].at, walkers(right)[0].at], [2, 2, { x: 3, y: 2 }, { x: 5, y: 0 }]);
assert.notEqual(left.hash, right.hash);

// What can't be done says why, and changes nothing
const wrong = build.start({ players: 1 }), says = (what, reason) => assert.throws(what, error => reason.test(error.message) || assert.fail(error.message));
says(() => wrong.input(1, { mov: [1, 0] }), /has no "mov"\. It has move, jump, weapon/);
says(() => wrong.input(1, { move: [1, 'x'] }), /^move\.y wants a number\.$/);
says(() => wrong.input(1, { move: [1] }), /^move wants 2 numbers\.$/);
says(() => wrong.input(1, { move: [9, 9], weapon: 'Sword' }), /^weapon wants one of None, Bow, Axe\.$/);
says(() => wrong.input(1, { aim: { at: { w: 1 } } }), /^aim\.at has no "w"\. It has x, y, z\.$/);
says(() => wrong.input(2, { jump: true }), /^You don't control this player\. Take control of them first\.$/);
says(() => wrong.input(5, { jump: true }), /^This match has players 1 to 4\.$/);
says(() => wrong.control(0), /0 is no player\. The first is 1\./);
says(() => wrong.follow(1), /no recording to follow/);
says(() => wrong.command(1, 'Renam'), /^This game has no command "Renam"\. It has Rename, Lobby\.Names_Shout, Other_Shout, Win\.$/);
says(() => wrong.command(1, 'Shout'), /more than one command "Shout": Lobby\.Names_Shout, Other_Shout\. Say which/);
wrong.command(1, 'Names.Shout').command(1, 'Lobby.Names.Shout').command(1, 'Other.Shout');
says(() => wrong.command(1, 'Rename', { name: 4 }), /^Rename\.name wants text\.$/);
says(() => wrong.command(1, 'Rename', { name: 'x', target: 'me' }), /^Rename\.target wants an entity/);
says(() => wrong.command(1, 'Rename', { name: 'x'.repeat(300) }), /255 bytes at most|more in it/);
says(() => { for (let i = 0; i < 17; i++) wrong.command(1, 'Win'); }, /16 commands at most/);
says(() => wrong.recording(), /no ticks yet/);
says(() => wrong.rewind(3), /can go back to 0/);
says(() => wrong.input(1, { action0: true }), /has no "action0"/);
says(() => wrong.singleton('Count'), /no singleton "Count"\. It has/);
says(() => build.start({ seed: 0 }), /seed/);
says(() => build.start({ players: 5 }), /players 1 to 4/);
says(() => build.resume({ ...match, build: '12'.repeat(32) }, inputs).run(), /build/);
says(() => build.resume({ ...match, ticks: null, inputs: null }, inputs), /still being played/);
says(() => build.resume(match, inputs.with(200, inputs[200] ^ 255)), /inputs|sha/i);
wrong.run(2);
assert.deepEqual([wrong.tick, walkers(wrong)[0]?.at], [0 + wrong.tick, { x: 0, y: 0 }]);
const alone = await PlayableBuild.load(solo.file);
says(() => alone.start(), /for one player.*two at least/);
await assert.rejects(PlayableBuild.load(new Uint8Array(40)), /no replay file/);
const older = Buffer.from(arena.file), name = older.indexOf('purr_play_open');
older.write('purr_plax', name);
await assert.rejects(PlayableBuild.load(older), /can only be watched\. Make it again/);

// A game that reads no input and has no commands, whose players' cameras are all there is, and a recording as relays kept them before (protocol 3)
const quiet = await PlayableBuild.load(silent.file), row = tick => Buffer.from([tick, 0, 1, 0]), rows = Buffer.concat([Buffer.from([0, 1, 0, 0, 1, 0]), row(1), row(2)]);
assert.deepEqual([quiet.controls.input.map(f => f.name), quiet.controls.input[0].fields.length, quiet.controls.commands], [['camera'], 8, []]);
const { createHash } = await import('node:crypto');
const older3 = quiet.resume({ build: silent.id, seats: 2, seed: 37, ticks: 3, tickRate: 60, inputs: { format: 3, sha256: createHash('sha256').update(rows).digest('hex') } }, rows);
older3.run(2);
older3.control(2).run(3);
assert.deepEqual([older3.players, older3.singleton('State').score, older3.recordingOver, older3.result()], [[1, 2], 45, true, null]);
says(() => older3.input(1, {}), /don't control this player/);
older3.input(2, { camera: { position: [1, 2, 3], angles: { y: 90 }, fieldOfView: 70 } }).run();
assert.equal(older3.inputOf(2), undefined, "a camera is no input of the game's own");
says(() => older3.input(2, { camera: { position: [1] } }), /^camera\.position wants 3 numbers\.$/);
says(() => older3.command(2, 'Any'), /no commands/);
console.log(`a match played from code: ${ticks} ticks, taken over at 6 of them, to the same hash each`);
