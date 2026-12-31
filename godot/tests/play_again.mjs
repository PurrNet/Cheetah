// Play, Stop and Play again: the editor's Stop ends its games at once, with no word to the room they are in, so the next
// Play has a room of its own, with no player of the last one's. Games that run at once still meet, also once the first
// of them has left. The relay is this machine's.
//
//   node godot/tests/play_again.mjs --godot <Godot console executable> --addon <the addon> --purr <purr> --work <folder>
import assert from 'node:assert/strict';
import { cpSync, existsSync, mkdirSync, readFileSync, renameSync, rmSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { parseArgs } from 'node:util';
import { createConsensus } from '../../platform/tests/consensus_local.mjs';
import { start, until as eventually } from '../../tools/test_program.mjs';

const { values } = parseArgs({ options: { godot: { type: 'string' }, addon: { type: 'string' }, work: { type: 'string' }, purr: { type: 'string' } } });
for (const needed of ['godot', 'addon', 'work', 'purr']) assert(values[needed], `--${needed} is needed`);
const here = import.meta.dirname, work = resolve(values.work), root = join(work, 'project');
rmSync(work, { recursive: true, force: true });
mkdirSync(join(root, '.godot/editor'), { recursive: true });
cpSync(values.addon, join(root, 'addons/purr'), { recursive: true });
cpSync(join(here, '../addons/purrnet'), join(root, 'addons/purrnet'), { recursive: true });
cpSync(join(here, 'shared_play'), join(root, 'addons/shared_play_test'), { recursive: true });
for (const file of ['lobby.gd', 'game.gd']) cpSync(join(here, 'rooms', file), join(root, file));
cpSync(join(here, 'shared_play/files.gd'), join(root, 'files.gd'));
writeFileSync(join(root, '.godot/extension_list.cfg'), 'res://addons/purr/purr.gdextension\n');
writeFileSync(join(root, 'main.tscn'), `[gd_scene load_steps=2 format=3]

[ext_resource type="Script" path="res://lobby.gd" id="1"]

[node name="Main" type="Node3D"]

[node name="Lobby" type="Node3D" parent="."]
script = ExtResource("1")
`);
writeFileSync(join(root, 'project.godot'), `config_version=5

[application]

config/name="Play again"
run/main_scene="res://main.tscn"

[autoload]

Purr="*res://addons/purr/runtime/purr_runner.gd"
Game="*res://game.gd"

[editor]

run/main_run_args="--headless --max-fps 60"

[editor_plugins]

enabled=PackedStringArray("res://addons/purr/plugin.cfg", "res://addons/purrnet/plugin.cfg", "res://addons/shared_play_test/plugin.cfg")

[cheetah]

region="local"
`);

const lay = await createConsensus({ projects: [], regions: ['local'], udp: {} }); // UDP: a WebSocket's relay hears of a game's end from the system
const env = { PURR: resolve(values.purr), PURR_RELAY: lay.url, PURRNET_CONFIG: work };
const step = text => console.log(`godot play again: ${text}`);
const godot = (who, args) => Object.assign(start(resolve(values.godot), ['--headless', '--path', root, ...args],
    { what: who, seconds: 600, env: { ...env, TEST_PLAY: join(work, who) } }), { at: join(work, who) });
const read = (who, what) => {
    try { return JSON.parse(readFileSync(`${who.at}.${what}`, 'utf8')); } catch { return {}; } // Not yet, or as it is replaced
};
async function tell(who, what, order) {
    const file = `${who.at}.${what}.do`;
    writeFileSync(file + '.tmp', JSON.stringify(order));
    renameSync(file + '.tmp', file);
    await eventually(`${what} hears ${JSON.stringify(order)}`, () => !existsSync(file), { seconds: 60, every: 10, sees: () => who.out });
}
const until = (who, what, check, seconds = 60) => {
    const sees = () => `${JSON.stringify(read(who, 'game'))}\n${JSON.stringify(read(who, 'editor'))}\n${who.out}`;
    return eventually(what, () => { const now = read(who, 'game'); return 'tick' in now && check(now) && now; }, { seconds, sees, wrong: () => who.over && `it ended. ${sees()}` });
};
const together = (who, what, players) => until(who, what, g => g.consensus === 2 && g.players === players);

try {
    // The editor's Play, stopped and played again at once
    const editor = godot('editor', ['--editor']);
    await eventually('the editor is up', () => read(editor, 'editor').ready, { seconds: 120, sees: () => editor.out, wrong: () => editor.over && `it ended:\n${editor.out}` });
    await tell(editor, 'editor', { do: 'play' });
    const first = await together(editor, 'in the test room', 1);
    const other = godot('other', ['--max-fps', '60']);
    const met = await together(other, 'a game started beside it is in its room', 2);
    assert.equal(met.room, first.room);
    await tell(other, 'game', { do: 'quit' });
    await other.ended;
    await together(editor, 'the other left', 1);

    await tell(editor, 'editor', { do: 'stop' });
    rmSync(editor.at + '.game', { force: true });
    await tell(editor, 'editor', { do: 'play' });
    const again = await until(editor, 'in a room again', g => g.consensus === 2 && g.players > 0);
    assert.equal(again.players, 1, `the last Play's player is in this one's match: ${JSON.stringify(again)}`);
    assert.notEqual(again.room, first.room);
    step('the next Play has no player of the last');

    // Whoever is still in the room says it to the next, once the game that picked it left
    const second = godot('second', ['--max-fps', '60']);
    assert.equal((await together(second, 'in the room of the new Play', 2)).room, again.room);
    await tell(editor, 'game', { do: 'leave' });
    await together(second, 'alone in it', 1);
    await new Promise(done => setTimeout(done, 1500)); // It looks once a second
    const third = godot('third', ['--max-fps', '60']);
    assert.equal((await together(third, 'in the room of who is left', 2)).room, again.room);
    step('games that run at once meet, also once the first has left');
    for (const one of [second, third]) {
        await tell(one, 'game', { do: 'quit' });
        await one.ended;
    }
    await tell(editor, 'editor', { do: 'quit' });
    await editor.ended;
    for (const one of [editor, other, second, third]) assert(!/SCRIPT ERROR: /.test(one.out), one.out);
} finally {
    lay.close();
}
step('passed');
process.exit(0);
