// Consensus rooms in a Godot project: Consensus where no mode was
// picked, a room opened in the editor's Play whose build the editor registers with the account signed in there, a second
// game in the room, which goes on when the one that opened it leaves, and an export's build registered as it's made, by
// the account and by a build machine's token. Then rooms with no project linked, and its export's warning, and in one
// two editors, each on its own copy of the project, whose edits both go into the match, and the values both change in
// their Inspectors. The
// balancer, the relay and purrnet.dev are this machine's.
//
//   node godot/tests/consensus_rooms.mjs --godot <Godot console executable> --addon <the addon> --purr <purr> --work <folder>
import assert from 'node:assert/strict';
import { randomBytes } from 'node:crypto';
import { cpSync, existsSync, mkdirSync, readFileSync, renameSync, rmSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { parseArgs } from 'node:util';
import { createConsensus } from '../../platform/tests/consensus_local.mjs';
import { consensusBuilds } from '../../platform/tests/consensus_replays.mjs';
import { start, until as eventually } from '../../tools/test_program.mjs';

const { values } = parseArgs({ options: { godot: { type: 'string' }, addon: { type: 'string' }, work: { type: 'string' }, purr: { type: 'string' } } });
for (const needed of ['godot', 'addon', 'work', 'purr']) assert(values[needed], `--${needed} is needed`);
const here = import.meta.dirname, work = resolve(values.work), root = join(work, 'project'), config = join(work, 'config');
rmSync(work, { recursive: true, force: true });
mkdirSync(join(root, '.godot'), { recursive: true });
mkdirSync(config);
cpSync(values.addon, join(root, 'addons/purr'), { recursive: true });
cpSync(join(here, '../addons/purrnet'), join(root, 'addons/purrnet'), { recursive: true });

const project = 'pk_pub_' + randomBytes(32).toString('hex');
const account = 'pk_' + randomBytes(32).toString('hex');
const publisher = 'pcp_' + randomBytes(32).toString('hex');
const lay = await createConsensus({ projects: [project], registered: [], regions: ['far', 'local'], hosts: { far: 'far.invalid' } });
const registry = await consensusBuilds({ tokens: { [account]: 'account', [publisher]: 'publisher' }, projects: [project], registered: lay.registered });
const { asked } = registry;

const signIn = key => writeFileSync(join(config, 'godot-account.cfg'), key ? `[account]\n\napi_key="${key}"\n` : '');
const env = { PURR: resolve(values.purr), PURR_RELAY: lay.url, PURRNET_API: registry.api, PURRNET_CONFIG: config, PURR_CONSENSUS_PUBLISHER_TOKEN: undefined };
const step = text => console.log(`godot consensus: ${text}`);

// A Godot of the project
const godot = (args, more = {}, project = root, options = {}) =>
    Object.assign(start(resolve(values.godot), ['--headless', '--path', project, ...args], { what: 'the Godot', seconds: 1200, env: { ...env, ...more }, ...options }), { at: more.TEST_PLAY, project });
async function run(what, args, seconds, more) {
    const { out, why } = await godot(args, more, root, { what, seconds }).ended;
    assert(!why && !/SCRIPT ERROR: /.test(out), `${why ?? what}:\n${out}`);
    return out;
}

const settings = join(root, 'project.godot');
const write = more => writeFileSync(settings, `config_version=5

[application]

config/name="Rooms"
run/main_scene="res://main.tscn"

[autoload]

Purr="*res://addons/purr/runtime/purr_runner.gd"
${more}
`);
const plugins = (...names) => `\n[editor_plugins]\n\nenabled=PackedStringArray(${names.map(n => `"res://addons/${n}/plugin.cfg"`).join(', ')})\n`;
const read = () => readFileSync(settings, 'utf8');

const see = who => {
    try { who.seen = JSON.parse(readFileSync(who.at + '.game', 'utf8')); } catch { } // Not yet, or as it is replaced
    return who.seen ?? {};
};
async function tell(at, who, order) {
    const file = `${at}.${who}.do`;
    writeFileSync(file + '.tmp', JSON.stringify(order));
    renameSync(file + '.tmp', file);
    await eventually(`the ${who} hears ${JSON.stringify(order)}`, () => !existsSync(file), { seconds: 20, every: 10 });
}
const until = (who, what, check, seconds = 60) => {
    const sees = () => `${JSON.stringify(see(who))}\n${existsSync(who.at + '.editor') ? readFileSync(who.at + '.editor', 'utf8') : ''}\n${who.out}`;
    return eventually(what, () => { const now = see(who); return 'tick' in now && check(now) && now; }, { seconds, sees, wrong: () => who.over && `it ended. ${sees()}` });
};

try {
    writeFileSync(join(root, 'main.tscn'), '[gd_scene format=3]\n\n[node name="Main" type="Node3D"]\n');
    writeFileSync(join(root, '.godot/extension_list.cfg'), 'res://addons/purr/purr.gdextension\n');
    write(plugins('purr', 'purrnet'));
    await run('a new project opened', ['--editor', '--quit'], 120);
    assert.doesNotMatch(read(), /^hosting_mode=/m, 'A mode nobody picked was saved');
    write(plugins('purr', 'purrnet') + '\n[cheetah]\n\nhosting_mode=0\n');
    await run('a Player Hosted project opened', ['--editor', '--quit'], 120);
    assert.match(read(), /^hosting_mode=0$/m, 'A project that picked Player Hosted keeps it');
    step('a mode is saved only where one was picked');

    for (const file of ['lobby.gd', 'game.gd']) cpSync(join(here, 'rooms', file), join(root, file));
    cpSync(join(here, 'shared_play/files.gd'), join(root, 'files.gd'));
    cpSync(join(here, 'shared_play'), join(root, 'addons/shared_play_test'), { recursive: true });
    writeFileSync(join(root, 'main.tscn'), `[gd_scene load_steps=2 format=3]

[ext_resource type="Script" path="res://lobby.gd" id="1"]

[node name="Main" type="Node3D"]

[node name="Lobby" type="Node3D" parent="."]
script = ExtResource("1")
`);
    // Nothing here says the mode: Consensus is what a project has
    const game = `Game="*res://game.gd"\n${plugins('purr', 'purrnet', 'shared_play_test')}
[editor]

run/main_run_args="--headless --max-fps 60"

[cheetah]

region="local"
`;
    write(`${game}\n[purrnet]\n\nproject/public_key="${project}"\n`);
    // Signed out: refused, with what to do, and the match goes on
    signIn('');
    const at = join(work, 'play');
    const editor = godot(['--editor'], { TEST_PLAY: at });
    await eventually('the editor is up', () => JSON.parse(existsSync(at + '.editor') && readFileSync(at + '.editor', 'utf8') || '{}').ready,
        { seconds: 120, sees: () => editor.out, wrong: () => editor.over && `it ended:\n${editor.out}` });
    await tell(at, 'editor', { do: 'play' });
    await until(editor, 'it plays', g => g.ticks > 30, 60);
    await tell(at, 'game', { do: 'open' });
    let said = await until(editor, 'refused', g => g.problems.length > 0);
    assert.match(said.problems.join('\n'), /Sign in to PurrNet as a member of this project/);
    assert(said.server && said.consensus === 0 && said.region === '' && asked.length === 0, JSON.stringify(said));
    await until(editor, 'the match goes on', g => g.ticks > said.ticks + 30);
    step('signed out, the room is refused with what to do');

    // Signed in: the editor registers what plays, once, and the game is in its room, of the code it gave
    signIn(account);
    await tell(at, 'game', { do: 'open', code: 'FRIDAY' });
    said = await until(editor, 'no code', g => g.notices.join().includes('FRIDAY'));
    assert.match(said.notices.join('\n'), /Session\.open: "FRIDAY" can't be a room's code\. A code has 6 characters/);
    await tell(at, 'game', { do: 'open', code: 'frx day' });
    said = await until(editor, 'in its room', g => g.consensus === 2 && g.players === 1);
    assert(!said.server && said.room === 'FRXDAY' && said.region === 'local' && said.problems.length === 0, JSON.stringify(said));
    assert.equal(asked.length, 1);
    assert(asked[0].by === 'account' && asked[0].maxPlayers === 16 && asked[0].build.length === 64, JSON.stringify(asked));
    step('the editor registered the build a room waited for');

    const second = godot(['--max-fps', '60'], { TEST_PLAY: join(work, 'second') });
    await until(second, 'the second plays', g => g.ticks > 10);
    await tell(second.at, 'game', { do: 'join', port: said.room });
    await until(second, 'two in the room, with its region', g => g.consensus === 2 && g.players === 2 && g.region === 'local');
    await until(editor, 'the first sees it', g => g.players === 2);

    // Godot's own @rpc between the two, beside the match: the first is the server
    await until(editor, 'the first is peer 1', g => g.peer === 1 && g.peers.join() === '2');
    await until(second, 'the second is peer 2', g => g.peer === 2 && g.peers.join() === '1');
    await tell(second.at, 'game', { do: 'chat', text: 'hello' });
    for (const one of [editor, second]) await until(one, 'the RPC is heard', g => g.chat.join() === '2 hello');

    // Everyone in the room runs the same code: both games are of one project, so a save goes into their match at one tick
    const lobby = readFileSync(join(here, 'rooms/lobby.gd'), 'utf8');
    await tell(at, 'editor', { do: 'save', script: 'res://lobby.gd', text: lobby.replace('ticks += 1', 'ticks += 1000') });
    for (const one of [editor, second]) await until(one, 'the save is in', g => g.ticks > 100000);
    await until(editor, 'they agree on the match', g => Math.abs(g.ticks - see(second).ticks) < 120000);
    for (const one of [editor, second]) {
        said = see(one);
        assert(said.consensus === 2 && said.players === 2 && !said.server && !said.notices?.length, JSON.stringify(said));
    }
    assert.equal(lay.apart, undefined, `the world came out differently for ${lay.apart}`);
    step('a save goes into the match of everyone in the room');
    await tell(at, 'game', { do: 'leave' });
    const left = await until(second, 'alone in the room', g => g.consensus === 2 && g.players === 1);
    await until(second, "Godot's server now", g => g.peer === 1 && g.peers.length === 0);
    await until(second, 'it goes on', g => g.ticks > left.ticks + 60);
    await tell(second.at, 'game', { do: 'quit' });
    await second.ended;
    step('the match went on when the game that opened it left');
    said = await until(editor, 'in no match, having left', g => g.state === 0 && g.tick === 0 && g.region === '');
    await tell(at, 'game', { do: 'start' });
    await until(editor, 'a match of its own, of the new code', g => g.server && g.ticks > 100000, 30);
    await tell(at, 'editor', { do: 'quit' });
    await editor.ended;
    assert(!/SCRIPT ERROR: /.test(editor.out), editor.out);

    // An export registers what it carries: a pack needs no template. The game is again the one the room opened with
    writeFileSync(join(root, 'lobby.gd'), lobby);
    writeFileSync(join(root, 'export_presets.cfg'), `[preset.0]

name="PC"
platform="${{ win32: 'Windows Desktop', darwin: 'macOS' }[process.platform] ?? 'Linux'}"
runnable=true
export_filter="all_resources"
include_filter=""
exclude_filter=""
export_path=""

[preset.0.options]

`);
    const pack = ['--export-pack', 'PC', join(work, 'game.pck')];
    let output = await run('exported', pack, 300);
    assert.doesNotMatch(output, /isn't registered for Consensus|can't be watched on purrnet\.dev/, output);
    assert.equal(asked.length, 2);
    assert.deepEqual(registry.stored(), [{ build: asked[1].build, platform: asked[1].platform, projectKey: project }], 'the export alone sent the replay file, once');
    // The simulation alone names a build: the exported game and the one in Play can meet in a room
    assert(asked[1].by === 'account' && asked[1].build === asked[0].build && ['windows', 'macos', 'linux'].includes(asked[1].platform), JSON.stringify(asked));
    await run('exported by a build machine', pack, 300, { PURR_CONSENSUS_PUBLISHER_TOKEN: publisher });
    assert.deepEqual({ ...asked[2] }, { ...asked[1], by: 'publisher' });
    assert.equal(registry.stored().length, 1, 'a build whose file is there sends none');
    registry.refuse();
    output = await run('exported while uploads fail', pack, 300, { PURR_CONSENSUS_PUBLISHER_TOKEN: publisher });
    assert.match(output, /its matches can't be watched on purrnet\.dev yet\. purrnet\.dev didn't take the file for it \(HTTP 503\)\. Build again to send it\./);
    assert.equal(asked.pop().by, 'publisher');
    // An offer that says no limit is none: no file is made for it
    registry.answer(200, { body: { build: asked[1].build, maxPlayers: asked[1].maxPlayers, uploadToken: 'a'.repeat(64), platform: asked[1].platform, format: 'wasm-v1',
        independentReplay: true, uploadsAvailable: true } });
    output = await run('exported with an offer that says no limit', pack, 300);
    assert.doesNotMatch(output, /can't be watched on purrnet\.dev|isn't registered for Consensus/, output);
    // A room takes 64 players: purrnet.dev needn't be asked to say so, and the setting is Godot's own
    const linked = read();
    writeFileSync(settings, linked.replace('[cheetah]\n', '[cheetah]\n\nmax_players=65'));
    output = await run('exported with too many players', pack, 300);
    assert.match(output, /isn't registered for Consensus, so Session\.open\(\) will be refused in it\. Consensus takes 2 to 64 players\. Set Project Settings > Cheetah > Max Players to a number from 2 to 64/);
    writeFileSync(settings, linked);
    assert.equal(asked.length, 3);
    signIn('');
    output = await run('exported signed out', pack, 300);
    assert.match(output, /isn't registered for Consensus, so Session\.open\(\) will be refused in it\. Sign in to PurrNet/);
    assert.equal(asked.length, 3);
    step('exports register their build, and say when they can\'t');

    // With no project linked, runs with the editor's program have rooms of their own, and an export says it has none. The
    // start flags have both in this project's test room as they start, with nothing asked
    write(game);
    const [ana, ben] = ['ana', 'ben'].map(who => godot(['--max-fps', '60'], { TEST_PLAY: join(work, who) }));
    said = await until(ana, 'both in a room with no project', g => g.consensus === 2 && g.players === 2);
    await until(ben, 'the same one', g => g.consensus === 2 && g.players === 2 && g.room === said.room);
    await tell(ben.at, 'game', { do: 'leave' });
    await until(ana, 'alone in the room', g => g.consensus === 2 && g.players === 1);
    await until(ben, 'in no match, having left', g => g.state === 0 && g.tick === 0);
    await tell(ben.at, 'game', { do: 'join', port: said.room });
    await until(ben, 'two in the room', g => g.consensus === 2 && g.players === 2);
    assert(asked.length === 3 && [...lay.rooms.keys()].join() === 'unlinked:' + said.room, [...lay.rooms.keys()].join());
    for (const one of [ana, ben]) {
        await tell(one.at, 'game', { do: 'quit' });
        await one.ended;
    }
    output = await run('exported with no project', pack, 300);
    assert.match(output, /this export has no PurrNet project, so Session\.open\(\) and Session\.join\(\) will be refused in it\./);
    step('with no project linked, rooms work from the editor, and an export says that it has none');

    // Two developers, each with an editor on their own copy of the project
    const copy = join(work, 'copy');
    cpSync(root, copy, { recursive: true, filter: file => !file.endsWith('purr-export') });
    const editors = [root, copy].map((at, i) => godot(['--editor'], { TEST_PLAY: join(work, 'editor-' + i) }, at));
    const asks = who => {
        try { who.edits = JSON.parse(readFileSync(who.at + '.editor', 'utf8')); } catch { } // Not yet, or as it is replaced
        return who.edits ?? {};
    };
    const wait = (what, check, seconds = 90) => {
        const sees = () => `${JSON.stringify(editors.map(e => [see(e), asks(e)]))}\n${editors.map(e => e.out).join('\n---- the other editor\n')}`;
        return eventually(what, check, { seconds, sees, wrong: () => editors.some(e => e.over) && `an editor ended. ${sees()}` });
    };
    // What each tick adds in a game now
    const adds = async who => {
        const from = await until(who, 'it plays on', g => 'ticks' in g), to = await until(who, 'it plays on', g => g.tick > from.tick + 30);
        return ['ticks', 'beats'].map(name => Math.round((to[name] - from[name]) / (to.tick - from.tick) / 100) * 100);
    };
    const both = async (what, ...expected) => {
        for (const who of editors) {
            let now;
            await eventually(what, async () => (now = await adds(who)).join() === expected.join(),
                { seconds: 90, sees: () => `${now}, not ${expected}. ${JSON.stringify([see(who), ...editors.map(asks)])}` });
        }
    };
    const save = (who, text) => tell(who.at, 'editor', { do: 'save', script: 'res://lobby.gd', text });
    const [one, two] = editors;
    await wait('both editors are up', () => editors.every(e => asks(e).ready), 120);
    for (const who of editors) await tell(who.at, 'editor', { do: 'play' });
    for (const who of editors) await until(who, 'two in the test room', g => g.consensus === 2 && g.players === 2, 90);

    const faster = lobby.replace('ticks += 1', 'ticks += 1000'), louder = lobby.replace('beats += 1', 'beats += 1000');
    await save(one, faster);
    await wait('the other is asked', () => asks(two).asks);
    assert.deepEqual(await adds(two), [0, 0], 'it ran before the yes');
    await tell(two.at, 'editor', { do: 'press', button: 'This match' });
    await both("the first's edit", 1000, 0);
    assert.equal(readFileSync(join(copy, 'lobby.gd'), 'utf8'), lobby, "the project's files are its own");
    await save(two, louder);
    await wait('the first is asked', () => asks(one).asks);
    await tell(one.at, 'editor', { do: 'press', button: 'This match' });
    await both("the second's edit, with the first's", 1000, 1000);
    await save(one, lobby);
    await both("the first's taken back, and the second's still in", 0, 1000);
    await save(one, lobby.replace('beats += 1', 'beats += 3000'));
    await both('the last save of a line both changed', 0, 3000);
    await wait('who changed it is told', () => /changed the same lines of/.test(one.out));
    for (const who of editors) {
        said = see(who);
        assert(said.consensus === 2 && said.players === 2 && !said.problems.length, JSON.stringify(said));
        assert(!/SCRIPT ERROR: /.test(who.out), who.out);
    }
    assert.equal(lay.apart, undefined, `the world came out differently for ${lay.apart}`);
    step("two editors' edits go into one match, joined");

    // A value changed in either one's Inspector goes to both, in the match's own order. The code adds a little to it each tick
    const shows = who => asks(who).inspector ?? {};
    const from = (value, ticks) => ticks >= value && ticks < value + 1000000;
    for (const who of editors) {
        await tell(who.at, 'editor', { do: 'look', ids: [see(who).lobby] });
        await wait('the Inspector shows the lobby', () => 'ticks' in (shows(who).rows ?? {}));
    }
    await new Promise(done => setTimeout(done, 700));
    for (const [who, value] of [[one, 7000000], [two, 9000000]]) {
        assert(shows(who).note === '' && !shows(who).fixed.includes('ticks'), JSON.stringify(shows(who)));
        await tell(who.at, 'editor', { do: 'type', property: 'ticks', value: `${value}` });
        for (const each of editors) await until(each, 'both have the value', g => from(value, g.ticks));
        await new Promise(done => setTimeout(done, 1300)); // ...past where the node is given what the match has
        for (const each of editors) assert(from(value, see(each).ticks), `${see(each).ticks} is not from ${value}`);
    }
    await tell(one.at, 'game', { do: 'pause' });
    await wait('a paused one says why it takes none', () => shows(one).fixed.includes('ticks')
        && shows(one).note === "These values can't be changed now: the match is paused on this machine alone, and goes on in its Consensus room. Resume it first.");
    assert(!shows(two).fixed.includes('ticks'), 'one that pauses stops the other');
    await tell(one.at, 'game', { do: 'resume' });
    await wait('it takes them again', () => shows(one).note === '' && !shows(one).fixed.includes('ticks'));
    for (const who of editors) assert(!/Can't change|SCRIPT ERROR: /.test(who.out), who.out);
    assert.equal(lay.apart, undefined, `the world came out differently for ${lay.apart}`);
    for (const who of editors) await tell(who.at, 'editor', { do: 'quit' });
    await Promise.all(editors.map(e => e.ended));
    step("a value changed in either editor's Inspector is in both games");
} finally {
    lay.close();
    await registry.close();
}
step('passed');
process.exit(0);
