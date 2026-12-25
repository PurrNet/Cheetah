// The host's edits in every editor of its match: two real Godot editors with no window, a copy
// of the project each, and the games they play in a match on this machine. Nothing is asked until the host saves; then
// the other is, once; "No" holds the edit; what can't go in says why. `node shared_play.mjs <godot> <project>`, the
// project as run.cmake leaves it (imported, the Cheetah addon on).
import assert from 'node:assert/strict';
import { mkdtempSync, cpSync, existsSync, readFileSync, renameSync, rmSync, writeFileSync } from 'node:fs';
import { join as path, dirname, resolve } from 'node:path';
import { setTimeout as delay } from 'node:timers/promises';
import { start, until as eventually } from '../../tools/test_program.mjs';

const [exe, project] = process.argv.slice(2).map(file => resolve(file));
const work = mkdtempSync(path(dirname(project), 'shared-'));
const csharp = existsSync(path(project, 'Target.cs'));
const port = csharp ? 45887 : 45876;
const script = csharp ? 'Target.cs' : 'tests/probe/mover.gd';
const original = readFileSync(path(project, script), 'utf8').replaceAll('\r\n', '\n');
// The match's node goes to x = `to`: code inside a method
const moved = to => change(csharp ? 'Vector3.Right * Mathf.Sin(Clock * Pace) * Sway;' : 'position.x += delta',
    csharp ? `Vector3.Right\n            * ${to}f;` : `position.x = 0.0\n\tposition.x = ${to}.0`); // ...of another length
const grown = () => change(csharp ? 'public int Falls;' : 'extends SimulatedIdentity\n',
    csharp ? 'public int Falls;\n    public int Extra;' : 'extends SimulatedIdentity\n\nvar extra := 0\n');
function change(from, to) {
    assert(original.includes(from), `${script} no longer has "${from}"`);
    return original.replace(from, to);
}

const editors = {};
function launch(role) {
    const at = path(work, role), root = path(at, 'project');
    cpSync(project, root, { recursive: true, filter: file => !file.endsWith('purr-export') });
    cpSync(path(import.meta.dirname, 'shared_play'), path(root, 'addons/shared_play_test'), { recursive: true });
    const settings = readFileSync(path(root, 'project.godot'), 'utf8').replaceAll('\r\n', '\n')
        .replace('"res://addons/purr/plugin.cfg"', '"res://addons/purr/plugin.cfg", "res://addons/shared_play_test/plugin.cfg"')
        .replace(/(Purr="\*[^"]*"\n)/, '$1SharedPlayTest="*res://addons/shared_play_test/game.gd"\n');
    assert(settings.includes('SharedPlayTest=') && settings.includes('shared_play_test/plugin.cfg'), 'project.godot has no Purr autoload or plugin');
    // The game's log is a file of its own: both games' are one by the project's name, and later runs write over it
    const log = path(at, 'game.log').replaceAll('\\', '/');
    writeFileSync(path(root, 'project.godot'), `${settings}\n[editor]\n\nrun/main_run_args="--headless --max-fps 60"\n`
        + `\n[debug]\n\nfile_logging/log_path="${log}"\n`);
    const editor = start(exe, ['--headless', '--editor', '--path', root], { what: `the ${role}'s editor`, seconds: 1800, env: { TEST_PLAY: path(at, 'play') } });
    return editors[role] = Object.assign(editor, { at: path(at, 'play'), root, log, seen: {} });
}
function see(editor, who) {
    try { editor.seen[who] = JSON.parse(readFileSync(`${editor.at}.${who}`, 'utf8')); } catch { } // Not yet, or as it is replaced
    return editor.seen[who];
}
async function tell(editor, who, order) {
    const file = `${editor.at}.${who}.do`;
    const heard = () => eventually(`${editor.what} hears ${JSON.stringify(order)}`, () => !existsSync(file), { seconds: 300, every: 10, wrong: () => editor.over && 'it ended by itself' });
    await heard();
    writeFileSync(`${file}.tmp`, JSON.stringify(order));
    renameSync(`${file}.tmp`, file);
    await heard();
    await delay(120); // ...and what it says after it
}
// Plays the project, again where Godot's own fault stopped the game: after a C# build the editor registers each script
// anew and writes .godot/global_script_class_cache.cfg for each, as the game starts. A game that reads it between two
// of them has no class_name at all. The next Play has nothing to build, so nothing writes it.
async function play(editor) {
    for (let left = 2; ; left--) {
        await tell(editor, 'editor', { do: 'play' });
        await eventually(`${editor.what} plays the game`, () => see(editor, 'game')?.tick > 5 || see(editor, 'editor')?.stopped,
            { seconds: 300, sees: () => JSON.stringify(editor.seen), wrong: () => editor.over && 'it ended by itself' });
        const why = editor.seen.editor.stopped;
        if (!why) return;
        assert(csharp && left && /Could not find type/.test(why), `${editor.what}'s debugger stopped the game: ${why}`);
        step(`${editor.what} plays again, as the game read Godot's list of classes while it was written`);
    }
}
const found = () => Object.fromEntries(Object.entries(editors).map(([role, e]) => [role, { ...see(e, 'editor'), ...see(e, 'game') }]));
const until = (what, check, seconds = 300) => eventually(what, () => {
    const f = found();
    return Object.values(f).every(one => 'asks' in one) && check(f) && f;
}, { seconds, sees: () => JSON.stringify(found()), wrong() {
    for (const e of Object.values(editors)) {
        if (e.over) return `${e.what} ended by itself`;
        if (/^(SCRIPT )?ERROR: /m.test(e.out)) return `${e.what} said an error`;
        if (see(e, 'editor')?.stopped) return `${e.what}'s debugger stopped the game: ${e.seen.editor.stopped}`;
    }
} });
const save = (editor, text) => tell(editor, 'editor', { do: 'save', script: `res://${script}`, text });
const game = (editor, what) => tell(editor, 'game', { do: what, port });
const press = (editor, button) => tell(editor, 'editor', { do: 'press', button });
const near = (f, x) => Math.abs(f.x - x) < 6;
// A resync can show the host's new position before the client's own reload completes.
const applied = (f, x, count) => near(f.host, x) && near(f.client, x)
    && f.host.reloads >= count && f.client.reloads >= count;
// At its own code: GDScript's slides on from where the edit left it, never standing on a hundred
const home = f => csharp ? f.x < 10 : f.x % 100 !== 0;
const step = text => console.log(`shared play: ${text}`);

try {
    const host = launch('host'), client = launch('client');
    await until('both editors are up', f => f.host.ready && f.client.ready, 120);
    await Promise.all([play(host), play(client)]);
    await until('both games play', f => f.host.tick > 5 && f.client.tick > 5, 300);
    const join = async () => {
        await game(client, 'join');
        await until('the client is in the match', f => f.client.state === 2 && !f.client.server && f.client.verified > 10);
    };
    await game(host, 'open');
    await until('the host has a match open', f => f.host.state === 2 && f.host.server);
    await join();
    step('joined');

    await save(host, moved(500));
    let f = await until('the client is asked', f => f.client.asks && /Waiting for Player/.test(f.host.says));
    assert(!f.host.asks && !near(f.host, 500) && !near(f.client, 500) && f.host.reloads === 0 && f.client.reloads === 0, JSON.stringify(f));
    await press(client, 'This match');
    f = await until('the edit is in both games', f => applied(f, 500, 1));
    assert(!f.client.asks && f.host.reloads === 1 && f.client.reloads === 1, JSON.stringify(f));
    assert(!readFileSync(path(client.root, script), 'utf8').includes('500'), "the client's project changed");
    const { verified } = f.client, resyncs = f.client.resyncs;
    f = await until('the match is checked on', f => f.client.verified > verified + 60);
    assert(f.client.resyncs <= resyncs + 1 && f.client.state === 2, JSON.stringify(f));
    step('asked once, and the edit is in both');

    await save(host, moved(900));
    f = await until('the next edit is in both with nobody asked', f => {
        assert(!f.client.asks, 'asked again in the same match');
        return applied(f, 900, 2);
    });
    assert(f.host.reloads === 2 && f.client.reloads === 2, JSON.stringify(f));
    await save(host, grown());
    f = await until('a new field is refused, with why', f => /Your edit waits .*data changed/.test(f.host.says));
    assert(near(f.host, 900) && near(f.client, 900));
    await save(host, moved(300));
    await until('an edit after it goes in', f => applied(f, 300, 3));
    step('the next edits go in, and one of another layout says why it waits');

    const before = see(client, 'game').reloads;
    await save(client, moved(700));
    await until("the client's own is built", f => f.client.ready);
    await delay(1500);
    f = await until("the client's own waits", () => true);
    assert(near(f.client, 300) && f.client.reloads === before, JSON.stringify(f));
    await game(client, 'leave');
    await game(client, 'start');
    await until("...until it left, and then it's in", f => near(f.client, 700) && !f.client.held);
    step("a follower's own edit waits until they left");

    // The host alone again: its project's code at once. Both at the same, the client joins and says no
    const again = async () => {
        await save(client, original);
        await save(host, original);
        await game(client, 'start'); // One that left shows the match as it was
        await until('both have the project', f => f.host.ready && f.client.ready && home(f.host) && home(f.client) && f.client.tick > 5);
        await join();
    };
    await again();
    await save(host, moved(500));
    await until('the client is asked in the next match', f => f.client.asks);
    await press(client, 'No');
    f = await until('the host is told', f => /said no to your edits/.test(f.host.says));
    await delay(1000);
    f = await until('the edit is held', () => true);
    assert(!near(f.host, 500) && !near(f.client, 500), JSON.stringify(f));
    await game(client, 'leave');
    await until('it goes in as they leave', f => near(f.host, 500));
    step('"No" holds the edit until they leave');

    await again();
    await save(host, moved(500));
    await until('the client is asked', f => f.client.asks);
    await press(client, 'Always in this project');
    await until('the edit is in both', f => near(f.host, 500) && near(f.client, 500));
    await game(client, 'leave');
    await again();
    await save(host, moved(900));
    await until('nobody is asked again', f => {
        assert(!f.client.asks, 'asked after Always');
        return near(f.host, 900) && near(f.client, 900);
    });
    step('"Always in this project" isn\'t asked in the next match');
    for (const editor of [host, client]) await tell(editor, 'editor', { do: 'quit' }).catch(() => {});
    await Promise.race([Promise.all([host.ended, client.ended]), delay(20000)]);
} catch (error) {
    for (const [role, e] of Object.entries(editors)) {
        console.log(`---- the ${role}'s editor\n${e.out}`);
        console.log(`---- the ${role}'s game\n${existsSync(e.log) ? readFileSync(e.log, 'utf8') : 'It wrote no log: it never started.'}`);
    }
    throw error;
} finally {
    await Promise.all(Object.values(editors).map(editor => editor.stop())); // ...each with the game it plays
    rmSync(work, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
}
