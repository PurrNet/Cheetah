// Project Settings > Cheetah > Testing: two games of a project that start at the same moment meet in one match with nothing
// asked, in a Consensus room, Player Hosted, on Godot's own UDP and on a Dedicated Server that the first of them runs; one
// that starts once the host left hosts. With the server flag alone a game runs the match with no player of its own, and
// joins it as it asks, checked by the project's authenticator where it has one. With no flag no match starts until the
// game asks, and Session.leave() leaves it in none. The balancer and the relays are this machine's.
//
//   node godot/tests/start_flags.mjs --godot <Godot console executable> --addon <the addon> --purr <purr> --work <folder>
import assert from 'node:assert/strict';
import { cpSync, existsSync, mkdirSync, readFileSync, renameSync, rmSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { parseArgs } from 'node:util';
import { createConsensus } from '../../platform/tests/consensus_local.mjs';
import { createRelay } from '../../relay/relay.mjs';
import { freePort, start, until as eventually } from '../../tools/test_program.mjs';

const { values } = parseArgs({ options: { godot: { type: 'string' }, addon: { type: 'string' }, work: { type: 'string' }, purr: { type: 'string' } } });
for (const needed of ['godot', 'addon', 'work', 'purr']) assert(values[needed], `--${needed} is needed`);
const here = import.meta.dirname, work = resolve(values.work), root = join(work, 'project');
rmSync(work, { recursive: true, force: true });
mkdirSync(join(root, '.godot'), { recursive: true });
mkdirSync(join(root, 'tests'));
cpSync(values.addon, join(root, 'addons/purr'), { recursive: true });
for (const file of ['lobby.gd', 'game.gd']) cpSync(join(here, 'rooms', file), join(root, file));
cpSync(join(here, 'shared_play/files.gd'), join(root, 'files.gd'));
cpSync(join(here, 'build_game.gd'), join(root, 'tests/build_game.gd'));
cpSync(join(here, 'build_server.gd'), join(root, 'tests/build_server.gd'));
writeFileSync(join(root, '.godot/extension_list.cfg'), 'res://addons/purr/purr.gdextension\n');
writeFileSync(join(root, 'main.tscn'), `[gd_scene load_steps=2 format=3]

[ext_resource type="Script" path="res://lobby.gd" id="1"]

[node name="Main" type="Node3D"]

[node name="Lobby" type="Node3D" parent="."]
script = ExtResource("1")
`);
writeFileSync(join(root, 'door.gd'), `extends MatchAuthenticator

static var word := "open"


func get_client_payload() -> String:
	await (Engine.get_main_loop() as SceneTree).process_frame
	return "%s %d" % [word, OS.get_process_id()]


func validate_client_payload(payload: String) -> AuthenticationResult:
	await (Engine.get_main_loop() as SceneTree).process_frame
	var said := payload.split(" ")
	return AuthenticationResult.accept(said[1]) if said[0] == "open" else AuthenticationResult.deny("Not with %s." % said[0])
`);
writeFileSync(join(root, 'udp.tscn'), `[gd_scene load_steps=2 format=3]

[ext_resource type="Script" path="res://addons/purr/runtime/purr_runner.gd" id="1"]

[node name="Purr" type="Node"]
script = ExtResource("1")
godot_network = true
bind_address = "127.0.0.1"
`);

const write = (cheetah, runner = 'addons/purr/runtime/purr_runner.gd') => writeFileSync(join(root, 'project.godot'), `config_version=5

[application]

config/name="Start flags ${process.pid}"
run/main_scene="res://main.tscn"

[autoload]

Purr="*res://${runner}"
Game="*res://game.gd"

[cheetah]

region="local"
${cheetah}
`);
const step = text => console.log(`godot start flags: ${text}`);

const lay = await createConsensus({ projects: [], registered: [], unlinked: true });
const relay = createRelay({ iceServers: [] });
await new Promise(done => relay.listen(0, '127.0.0.1', done));
const env = { PURR: resolve(values.purr), PURR_RTC_LOCAL: '1' };
let url = lay.url, games = 0;
const godot = (what, args, more = {}) => start(resolve(values.godot), ['--headless', '--path', root, ...args], { what, seconds: 300, env: { ...env, PURR_RELAY: url, ...more } });
async function run(what, args) {
    const { out, why } = await godot(what, args).ended;
    assert(!why && !/SCRIPT ERROR: /.test(out), `${why ?? what}:\n${out}`);
}
const play = (...args) => {
    const at = join(work, `game-${++games}`);
    return Object.assign(godot('the game', ['--max-fps', '60', ...args], { TEST_PLAY: at }), { at });
};
const see = who => {
    try { who.seen = JSON.parse(readFileSync(who.at + '.game', 'utf8')); } catch { } // Not yet, or as it is replaced
    return who.seen ?? {};
};
const until = (who, what, check, seconds = 40, runs = g => g.tick > 0) => eventually(what, () => { const now = see(who); return runs(now) && check(now) && now; },
    { seconds, sees: () => `${JSON.stringify(see(who))}\n${who.out}`, wrong: () => who.over && `it ended: ${who.out}` });
async function tell(who, what, more = {}) {
    writeFileSync(who.at + '.game.do.tmp', JSON.stringify({ do: what, ...more }));
    renameSync(who.at + '.game.do.tmp', who.at + '.game.do');
    await eventually(`the game hears ${what}`, () => !existsSync(who.at + '.game.do'), { seconds: 20, every: 10 });
}
async function quit(...all) {
    for (const who of all) await tell(who, 'quit');
    for (const who of all) {
        await who.ended;
        assert(!/SCRIPT ERROR: /.test(who.out), who.out);
    }
}
// One in no match: it says so for a while, and goes on saying it
async function idle(who, what, check) {
    await eventually(what, () => { const now = see(who); return now.frames > 0 && check(now) && now; },
        { seconds: 40, sees: () => `${JSON.stringify(see(who))}\n${who.out}`, wrong: () => who.over && `it ended: ${who.out}` });
    const from = see(who).frames;
    return await eventually(`${what}, still`, () => { const now = see(who); assert(check(now), `${what}: ${JSON.stringify(now)}`); return now.frames > from + 60 && now; }, { seconds: 20 });
}
// Two games that start together are in one match, and which of them hosts, where one does
async function meet(what, hosted) {
    const two = [play(), play()];
    for (const who of two) await until(who, `${what}: two in the match`, g => g.players === 2 && g.ticks > 30 && g.problems.length === 0);
    const hosts = two.filter(who => see(who).server);
    assert.equal(hosts.length, hosted ? 1 : 0, `${what}: ${JSON.stringify(two.map(see))}`);
    assert.equal(see(two[0]).room, see(two[1]).room, `${what}: ${JSON.stringify(two.map(see))}`);
    return hosted ? [hosts[0], two.find(who => who !== hosts[0])] : two;
}

try {
    write('');
    await run('imported', ['--import']);
    await run('built', ['--script', 'res://tests/build_game.gd']);

    const none = 'testing/start_server_flags=0\ntesting/start_client_flags=0';
    write(none);
    const waits = play();
    const offline = g => g.state === 0 && g.players === 0 && g.ticks === 0 && g.room === '' && g.problems.length === 0;
    await idle(waits, 'with no flag no match starts', offline);
    await tell(waits, 'start');
    await until(waits, 'the game starts one', g => g.state === 2 && g.server && g.players === 1 && g.ticks > 30 && g.room === '');
    await tell(waits, 'leave');
    await idle(waits, 'it left, and is in none', g => g.state === 0 && g.room === '');
    await tell(waits, 'start');
    await until(waits, 'the game starts another', g => g.state === 2 && g.server && g.players === 1);
    await quit(waits);
    step('with no flag no match starts until the game asks, and one it left stays left');

    write('hosting_mode=3');
    const single = play();
    await until(single, 'Single Player starts alone', g => g.state === 2 && g.server && g.players === 1 && g.ticks > 30 && g.room === '');
    await tell(single, 'open');
    await until(single, 'Single Player opens to nobody', g => g.room === '' && /set to Single Player/.test(g.notices.join()));
    await quit(single);
    step('Single Player: it plays alone, and nobody can join');

    write('');
    await quit(...await meet('Consensus', false));
    write('testing/start_client_flags=0');
    await quit(...await meet('Consensus, with one flag', false));
    step('Consensus: two that start together are in one room');

    url = `ws://127.0.0.1:${relay.address().port}`;
    write('hosting_mode=0\ntesting/start_client_flags=0');
    const server = play();
    await idle(server, 'the server has a room and no player', g => g.state === 2 && g.server && g.players === 0 && g.me === 0 && g.room.length === 6);
    write('hosting_mode=0\ntesting/start_server_flags=0');
    const only = play();
    await until(only, 'the one who joins is its only player', g => !g.server && g.players === 1 && g.ticks > 30);
    const shown = await until(server, 'the server shows them', g => g.players === 1 && g.me === 0 && g.ticks > 30);
    step('Player Hosted: with the server flag alone the match runs with no player of its own');
    await tell(server, 'own');
    await until(server, 'the server joined its own match', g => g.me !== 0 && g.players === 2 && g.own === `in ${shown.room}`);
    await until(server, 'which went on', g => g.server && g.room === shown.room && g.ticks > shown.ticks + 60 && g.problems.length === 0);
    await until(only, 'with who was in it', g => !g.server && g.players === 2 && g.room === shown.room);
    write('hosting_mode=0'); // It would host, were it the first here
    const beside = play();
    await until(beside, 'the next game on this computer joins it', g => !g.server && g.players === 3 && g.room === shown.room);
    await quit(beside, only, server);
    step("the server's own player joins its match, and it hosts on");

    // One that joins another match runs its own no more, so the next game on this computer hosts
    write('hosting_mode=0\ntesting/start_client_flags=0');
    const elsewhere = [play()];
    const hosts = g => g.state === 2 && g.server && g.me === 0 && g.room.length === 6;
    await idle(elsewhere[0], 'the first hosts', hosts);
    for (const [what, where] of [['join', 'AAAAAA'], ['connect', 9]]) {
        await tell(elsewhere.at(-1), what, { port: where });
        await until(elsewhere.at(-1), `${what}: it runs its match no more`, g => !g.server, 40, g => g.frames);
        elsewhere.push(play());
        await idle(elsewhere.at(-1), `${what}: the next one hosts`, hosts);
    }
    await quit(...elsewhere);
    step('a server that joins another match leaves its place to the next');

    write('hosting_mode=0\ntesting/start_client_flags=0\nauthenticator="res://door.gd"');
    const checks = play();
    const own = await idle(checks, 'the server that checks who joins has no player', g => g.state === 2 && g.server && g.me === 0 && g.room.length === 6);
    await tell(checks, 'word', { word: 'sesame' });
    await until(checks, 'its own player is refused, and it goes on', g => /^\d+ Not with sesame\.$/.test(g.own) && g.server && g.me === 0 && g.room === own.room, 40, g => g.frames);
    await tell(checks, 'word', { word: 'open' });
    await until(checks, 'its own player is let in', g => g.own === `in ${own.room}` && g.server && g.me !== 0 && g.players === 1 && g.ticks > 30);
    write('hosting_mode=0\nauthenticator="res://door.gd"');
    const guestIn = play();
    await until(guestIn, 'and so is another game', g => !g.server && g.players === 2 && g.ticks > 30 && g.room === own.room);
    await quit(guestIn, checks);
    step("the server's own player is checked by the project's authenticator as it joins");

    write('hosting_mode=0');
    let [host, guest] = await meet('Player Hosted', true);
    await quit(guest);
    write('hosting_mode=0\ntesting/start_server_flags=0');
    guest = play();
    await until(guest, 'one only the client flags name joins', g => !g.server && g.players >= 1 && g.room === see(host).room && g.ticks > 30);
    await quit(guest);
    write('hosting_mode=0');
    await tell(host, 'leave');
    await idle(host, 'the host left', g => g.state === 0 && g.room === '');
    guest = play();
    await until(guest, 'the next one hosts', g => g.server && g.room.length === 6);
    await quit(guest, host);
    step('Player Hosted: the first hosts, the second joins it, and one that starts once it left hosts');

    write('', 'udp.tscn');
    await quit(...await meet("Godot's UDP", true));
    write('testing/start_client_flags=0', 'udp.tscn');
    const dedicated = play();
    await idle(dedicated, "Godot's UDP: the server has no player", g => g.state === 2 && g.server && g.players === 0 && g.me === 0 && g.room !== '');
    write('testing/start_server_flags=0', 'udp.tscn');
    guest = play();
    await until(guest, "Godot's UDP: the one who joins is its only player", g => !g.server && g.players === 1 && g.ticks > 30);
    await quit(guest, dedicated);
    step("the same on Godot's own UDP");

    // As the editor's Play builds it (plugin.gd's _build)
    const port = await freePort();
    write(`hosting_mode=2\ntesting/server_port=${port}`);
    await run('the server built', ['--script', 'res://tests/build_server.gd']);
    const two = [play(), play()];
    for (const who of two) await until(who, 'Dedicated Server: two in its match', g => !g.server && g.players === 2 && g.ticks > 30 && g.problems.length === 0);
    await quit(...two);
    await eventually('the server ended with the game that ran it', () => !existsSync(join(root, '.godot/purr-server/running')), { seconds: 10 });
    step('Dedicated Server: the first runs it on this computer, and both join it');
} finally {
    lay.close();
    relay.close();
}
step('passed');
process.exit(0);
