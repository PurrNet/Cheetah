// The standard host's runs of several players (purr/run.h's --players): each
// player is a process of its own, which the first starts, and they go a frame
// at a time together on a made-up network. Every frame each player's game
// writes what it sees into seen.txt in its own data folder (--data-dir gives
// each player of a run one, player-<n>), and this reads each player's.
//
//   node players.mjs <purr_platform_players> <purr_platform_players_menu> <purr_platform_players_leave> <scratch folder>
//
// players.purr's Main is the match's, so the first player opens it and the
// others join; players_menu.purr starts in a menu, and the script has its
// players open and join by the rooms' codes; players_leave.purr's script has
// its players leave, drop, rejoin and sleep.

import { spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';

const [programArg, menuArg, leaveArg, scratchArg] = process.argv.slice(2);
const program = resolve(programArg), menuProgram = resolve(menuArg), leaveProgram = resolve(leaveArg); // They run in the scratch folder
const scratch = resolve(scratchArg);
rmSync(scratch, { recursive: true, force: true });
mkdirSync(scratch, { recursive: true });

let failures = 0;
function check(ok, what) {
    console.log(`${ok ? 'ok' : 'FAIL'}: ${what}`);
    if (!ok) failures++;
}

// A run nobody watches, whoever runs the tests: a program that stops shows no dialog
function run(args, game = program) {
    const ran = spawnSync(game, args, { cwd: scratch, encoding: 'utf8', timeout: 100000, maxBuffer: 1 << 26, env: { ...process.env, PURR_HIDDEN: '1' } });
    return { status: ran.status, out: ran.stdout || '', err: ran.stderr || '', error: ran.error };
}

function script(name, lines) {
    const path = join(scratch, name);
    writeFileSync(path, lines.join('\n') + '\n');
    return path;
}

// What a player's game wrote, by frame: the pairs of its `where` or `stands`
// line, its blocks' steps by seat, the seats that are its own, and its match's
// seats ('in', 'left' or 'none' for each of four; all 'none' in no match).
// `player` 0 is a run of one, whose folder is the run's.
const file = (folder, player) => join(scratch, folder, ...(player ? [`player-${player}`] : []), 'seen.txt');
function seen(folder, player) {
    const frames = new Map();
    const text = existsSync(file(folder, player)) ? readFileSync(file(folder, player), 'utf8') : '';
    for (const line of text.split('\n')) {
        const found = /^frame (\d+) (\w+) (.*)$/.exec(line);
        if (!found) continue;
        const frame = Number(found[1]), words = found[3].split(' ');
        if (!frames.has(frame)) frames.set(frame, { stands: {}, blocks: new Map(), mine: [], seats: 'none none none none' });
        const at = frames.get(frame);
        const pairs = {};
        for (let i = 0; i + 1 < words.length; i += 2) pairs[words[i]] = words[i + 1].replace(/^'(.*)'$/, '$1');
        if (found[2] === 'where' || found[2] === 'stands') at.stands = pairs;
        else if (found[2] === 'block') at.blocks.set(Number(words[0]), Number(words[2] ?? 0)); // `block <seat> steps <n>`, or `block <seat>`
        else if (found[2] === 'mine') at.mine.push(Number(words[0]));
        else if (found[2] === 'seats') {
            const count = Number(words[0]), away = Number(words[2]); // `seats <n> away <bits>`
            at.seats = [0, 1, 2, 3].map(seat => (seat >= count ? 'none' : (away >> seat) & 1 ? 'left' : 'in')).join(' ');
        }
    }
    const none = { stands: {}, blocks: new Map(), mine: [], seats: 'none none none none' };
    return { text, last: Math.max(0, ...frames.keys()), at: frame => frames.get(frame) || none };
}
const steps = at => [...at.blocks.keys()].sort().map(seat => `${seat}:${at.blocks.get(seat)}`).join(' ');

// ---------------------------------------------------------------------------
// A run that's refused says why, with exit code 2, and starts nothing
{
    const refused = (what, args, ...says) => {
        const ran = run([...args, '--data-dir', 'refused']);
        const said = says.every(text => ran.err.includes(text));
        const how = ran.status === 2 && said ? '' : `: exit ${ran.status}, "${ran.err.trim()}" ${ran.error ? ran.error.message : ''}`;
        check(ran.status === 2 && said, `${what} is refused${how}`);
    };
    refused('--players with no number', ['--frames', '5', '--players'], '--players takes how many players');
    refused('a run of no players', ['--frames', '5', '--players', '0'], '--players takes how many players', "not '0'");
    refused('a run of more players than a room has a code for', ['--frames', '5', '--players', '33'], 'from 1 to 32', "not '33'");
    refused('--players that is no number', ['--frames', '5', '--players', 'two'], "not 'two'");
    refused('a run of several that nothing ends', ['--players', '2'], 'nothing ends this run', '--frames');
    refused("more players than the game's maxPlayers", ['--frames', '5', '--players', '5'], "the game's maxPlayers, 4");
    refused('--players with --host', ['--frames', '5', '--players', '2', '--host'], "--players doesn't work with --host, --join or --connect");
    refused('--players with --join', ['--frames', '5', '--players', '2', '--join', 'AAAAAA'], "--players doesn't work with --host, --join or --connect");
    refused('a player with no first player to find', ['--frames', '5', '--players', '2', '--player', '2', '1'],
            "player 2 can't reach the run's first player", '--players');

    const line = (text, players, ...says) =>
        refused(`the line "${text}" in a run of ${players || 'one'}`,
                ['--script', script('bad.txt', ['# A script', '3 key d', text, '9 quit']), ...(players ? ['--players', String(players)] : [])],
                'bad.txt:3:', ...says);
    line('5 player 3 key d', 2, "there's no player 3 in this run of 2 players", '--players 2');
    line('5 player 2 key d', 0, "there's no player 2 in a run of one", 'add --players 2');
    line('5 player 2 key d', 1, "there's no player 2 in a run of one");
    line('5 player key d', 2, "`player` needs a player's number");
    line('5 player 0 key d', 2, "`player` needs a player's number");
    line('5 player 2', 2, 'add an event after the frame');
    line('5 player 2 quit', 2, '`quit` ends the run', 'remove the player before it');
    line('5 player 2 kye d', 2, "'kye' isn't an event");
    line('5 leave', 2, '`leave` needs a player before it', '`5 player 2 leave`');
    line('5 drop', 0, '`drop` needs --players 2 or more');
    line('5 player 2 rejoin now', 2, "unexpected 'now' at the end of the line");
    // A network made worse: what --latency, --jitter and --loss take
    refused('--latency with no number', ['--frames', '5', '--latency'], '--latency takes the delay in milliseconds each way');
    refused('--latency that is no number', ['--frames', '5', '--latency', 'fast'], "not 'fast'");
    refused('a loss over everything', ['--frames', '5', '--loss', '150'], 'the percentage of packets to drop, from 0 to 100', "not '150'");
    refused('a jitter for player 0', ['--frames', '5', '--players', '2', '--jitter', '0:5'], "not '0:5'");
    refused("a player's latency in a run without them", ['--frames', '5', '--players', '2', '--latency', '3:80'],
            '--latency 3:... is for player 3, but this run has only 2 players');
    refused("a player's latency in a run of one", ['--frames', '5', '--latency', '2:80'],
            "sets one player's value", '--players 2');
    check(!existsSync(join(scratch, 'refused')), 'and nothing ran: no game made its data folder');
}

// ---------------------------------------------------------------------------
// Two players, in a game whose Main is the match's: nothing in the script puts
// them in one match. Each holds its own D, at frames of the one script.
const play = script('play.txt', [
    '# Both are in the match by frame 40, with nothing pressed',
    '',
    '# The first holds D, and then the second holds its own',
    '50 key d down',
    '60 player 2 key d down',
    '150 key d up',
    '160 player 2 key d up',
    '210 quit',
]);
const args = folder => ['--players', '2', '--script', play, '--data-dir', folder, '--size', '320', '200'];
const ran = run(args('two'));
check(ran.status === 0, `a run of two players ends with exit code 0${ran.status === 0 ? '' : `: ${ran.status} ${ran.error || ''}\n${ran.err}`}`);
if (ran.status !== 0) process.exit(1);
check(existsSync(file('two', 1)) && existsSync(file('two', 2)) && !existsSync(file('two', 0)),
      "each player's files are in a folder of its own, player-<n>, and none in the run's");
if (!existsSync(file('two', 1)) || !existsSync(file('two', 2))) process.exit(1);

for (const player of [1, 2]) {
    const mine = seen('two', player), joined = mine.at(40), first = mine.at(58), partway = mine.at(75), moved = mine.at(200);
    const who = `player ${player}'s machine`;
    check(mine.last >= 205 && mine.last <= 210, `${who} ran the script's frames (${mine.last})`);
    check(steps(joined) === '0:0 1:0', `${who} has both players in its match, each at its start (${steps(joined)})`);
    check(joined.mine.join() === String(player - 1), `and knows which of them is its own (${joined.mine.join()})`);
    check(joined.stands.server === (player === 1 ? '1' : '0'),
          player === 1 ? 'the first runs the server' : "the second doesn't run the server");
    check(joined.stands.room === 'AAAAAA', `${who}'s match is in the first player's room, AAAAAA ('${joined.stands.room}')`);
    check(first.blocks.get(0) > 0 && first.blocks.get(1) === 0, `${who} sees the first's key move the first's block alone (${steps(first)})`);
    check(partway.blocks.get(0) > 0 && partway.blocks.get(0) < 40 && partway.blocks.get(1) > 0 && partway.blocks.get(1) < partway.blocks.get(0),
          `then both under way, each by its own player's key (${steps(partway)})`);
    check(steps(moved) === '0:40 1:40', `${who} sees both where their 40 steps end (${steps(moved)})`);
    check(moved.stands.ping === (player === 1 ? 'none' : 'near'),
          player === 1 ? 'the first, on its own server, has no ping' : "the second's ping is a network's: more than nothing, and under 100 ms");
}

// The same run again is the same files, byte for byte, on every player's machine
const again = run(args('two-again'));
check(again.status === 0 && [1, 2].every(player => seen('two', player).text.length > 0 && seen('two', player).text === seen('two-again', player).text),
      'a run of two repeats exactly: what both machines saw, frame for frame');

// The same two on a network made worse (--latency, --jitter, --loss): the
// second joined, so it's that far from the first's server, which adds
// nothing. Both still see both blocks end where they do, and the second's
// ping is a slow network's.
const slow = script('slow.txt', ['50 key d down', '60 player 2 key d down', '150 key d up', '160 player 2 key d up', '241 quit']);
const slowArgs = folder => ['--players', '2', '--latency', '80', '--jitter', '10', '--loss', '5', '--script', slow, '--data-dir', folder, '--size', '320', '200'];
const slowRan = run(slowArgs('slow'));
check(slowRan.status === 0, `a run of two 80 ms apart ends with exit code 0${slowRan.status === 0 ? '' : `: ${slowRan.status}\n${slowRan.err}`}`);
if (slowRan.status === 0) {
    for (const player of [1, 2]) {
        const at = seen('slow', player).at(240);
        check(steps(at) === '0:40 1:40', `player ${player}'s machine sees both blocks where their 40 steps end, through the lag and the loss (${steps(at)})`);
        check(at.stands.ping === (player === 1 ? 'none' : 'far'),
              player === 1 ? 'the first runs the server, and has no ping' : `the second's ping is the slow network's: 150 ms or more (${at.stands.ping})`);
    }
    const slowAgain = run(slowArgs('slow-again'));
    check(slowAgain.status === 0 && [1, 2].every(player => seen('slow', player).text === seen('slow-again', player).text),
          'and it repeats exactly: the same datagrams lost and late, the same files');
    check(seen('slow', 2).text !== seen('two', 2).text, "and it isn't the clear network's run");
}

// One player's own: the third is 80 ms away, the second as near as ever
const third = run(['--players', '3', '--latency', '3:80', '--frames', '150', '--data-dir', 'third', '--size', '320', '200']);
check(third.status === 0, `a run of three with the third far away ends with exit code 0${third.status === 0 ? '' : `: ${third.status}\n${third.err}`}`);
if (third.status === 0) {
    const second = seen('third', 2).at(150), last = seen('third', 3).at(150);
    check(second.stands.ping === 'near', `the second's ping is the made-up network's own (${second.stands.ping})`);
    check(last.stands.ping === 'far', `and the third's a slow one's (${last.stands.ping})`);
    check(steps(last) === '0:0 1:0 2:0', `with all three in its match (${steps(last)})`);
}

// Three: the others join in their order, so each one's seat is its number's
const three = run(['--players', '3', '--frames', '90', '--data-dir', 'three', '--size', '320', '200']);
check(three.status === 0, `a run of three ends with exit code 0${three.status === 0 ? '' : `: ${three.status}\n${three.err}`}`);
if (three.status === 0) {
    for (const player of [1, 2, 3]) {
        const at = seen('three', player).at(90);
        check(steps(at) === '0:0 1:0 2:0', `player ${player}'s machine has all three in its match (${steps(at)})`);
        check(at.mine.join() === String(player - 1), `and its own is the ${['first', 'second', 'third'][player - 1]} to arrive (${at.mine.join()})`);
    }
}

// Four, whose processes share the run's stdout and stderr: each line comes out whole, whoever else writes one meanwhile.
// What the game logs, then answers of `get` that no buffer holds, then a `get` that fails for all of them.
const all = [1, 2, 3, 4], frames = [...Array(40).keys()].map(i => 80 + i);
const four = run(['--players', '4', '--script', script('lines.txt', [
    ...all.map(player => `40 player ${player} key l down`), ...all.map(player => `70 player ${player} key l up`),
    ...frames.flatMap(frame => all.map(player => `${frame} player ${player} get Ledger`)),
    ...all.map(player => `130 player ${player} get Nothing`), '200 quit',
]), '--data-dir', 'four', '--size', '320', '200']);
const greeting = /^tick \d+: the player of block [0-3] says hello to everyone in the match$/, failing = /^purr: player ([1-4]): frame 130: get: there's no class 'Nothing' in the simulation/;
const lines = four.err.split(/\r?\n/).filter(line => line), torn = lines.filter(line => !greeting.test(line) && !line.startsWith('purr: '));
check(lines.filter(line => greeting.test(line)).length >= 4 * 4 * 25 && !torn.length, `every line four players' games log is whole (${lines.length}, ${torn.length} torn: '${torn[0] ?? ''}')`);
const answers = four.out.split(/\r?\n/).filter(line => line.includes('Ledger')).map(line => {
    try { return JSON.parse(line.slice('purr: get '.length)); } catch { return null; }
});
if (process.platform === 'darwin') console.log("skipped: that each of their answers to a `get` is whole: macOS can't lock a pipe");
else check(all.every(player => answers.filter(answer => answer?.player === player).length === frames.length) && answers.length === 4 * frames.length,
           `and so is each of their answers to a \`get\` (${answers.length}, ${answers.filter(answer => !answer).length} torn)`);
check(four.status === 2 && all.every(player => lines.some(line => failing.exec(line)?.[1] === String(player))),
      `a \`get\` that fails for all of them ends the run, and each says so with its number (${four.status}: ${lines.filter(line => line.includes('get: ')).join(' | ')})`);

// One: a run of one, whose network is made up too. Its files are in the run's folder.
const one = run(['--players', '1', '--frames', '30', '--data-dir', 'one', '--size', '320', '200']);
check(one.status === 0 && existsSync(file('one', 0)) && !existsSync(join(scratch, 'one', 'player-1')),
      `a run of one ends with exit code 0, and its files have no player's folder (${one.status})`);
if (one.status === 0 && existsSync(file('one', 0))) {
    const at = seen('one', 0).at(30);
    check(steps(at) === '0:0' && at.stands.server === '1' && at.stands.room === 'AAAAAA' && at.mine.join() === '0',
          `its match is open in its room, with nobody else in it (${steps(at)}, '${at.stands.room}')`);
}

// ---------------------------------------------------------------------------
// A player's game that stops ends the run, which says whose and when. The
// others don't wait for it, and none is left running.
const stopped = run(['--players', '2', '--script', script('stop.txt', ['30 player 2 key x', '2000 quit']), '--data-dir', 'stopped', '--size', '320', '200']);
check(stopped.status !== 0 && stopped.status !== null && stopped.err.includes("player 2's game ended at frame 30")
      && stopped.err.includes('so the run stops'), `a player's game that stops ends the run, which says so (${stopped.status}: ${stopped.err.trim()})`);
check(stopped.err.includes('stopped, as the test asked'), "and what that game said is in the run's errors");
check(seen('stopped', 1).last >= 29 && seen('stopped', 1).last < 40 && seen('stopped', 2).last <= 30,
      `and the first went no further than that frame's few (${seen('stopped', 1).last}, ${seen('stopped', 2).last})`);

// ---------------------------------------------------------------------------
// A game that starts in a menu: the script has the first player start a match
// and open it, and the second join by what it types.
const menu = script('menu.txt', [
    '# The first starts a match (S) and opens it (O): read at frame 40',
    '10 key s',
    '20 key o',
    '',
    "# The second types a code that's no player's of the run: read at 60",
    '50 player 2 text K7QF2M',
    '51 player 2 key enter',
    '65 player 2 key r',
    '',
    "# ...then its own room's, which it never opened: read at 80",
    '70 player 2 text BBBBBB',
    '71 player 2 key enter',
    '85 player 2 key r',
    '',
    "# ...then the first's, as a player would type it: read at 150",
    '90 player 2 text aaa aaa',
    '91 player 2 key enter',
    '',
    "# It leaves (L), and comes back by an address, whose port is the match's (C): read at 230",
    '160 player 2 key l',
    '170 player 2 key c',
    '',
    '# ...and leaves for an address nobody is at (V), which never answers: read at 300 and 600',
    '240 player 2 key l',
    '250 player 2 key v',
    '',
    "# It joins the first's room again (read at 700), and then the first leaves its match (read at 730)",
    '610 player 2 key r',
    '620 player 2 text AAAAAA',
    '621 player 2 key enter',
    '710 key l',
    '740 quit',
]);
const menuArgs = folder => ['--players', '2', '--script', menu, '--data-dir', folder, '--size', '320', '200'];
const menuRan = run(menuArgs('menu'), menuProgram);
check(menuRan.status === 0, `a run of two that starts in a menu ends with exit code 0${menuRan.status === 0 ? '' : `: ${menuRan.status}\n${menuRan.err}`}`);
if (menuRan.status === 0) {
    const first = seen('menu', 1), second = seen('menu', 2);
    const is = (at, state) => at.stands.state === state;
    const said = at => `${at.stands.state}, room '${at.stands.room}', failed ${at.stands.failed}, timedOut ${at.stands.timedOut}, serverLeft ${at.stands.serverLeft}`;

    check(is(first.at(40), 'connected') && first.at(40).stands.server === '1' && first.at(40).stands.room === 'AAAAAA' && first.at(40).blocks.size === 1,
          `the first's match is open in its room, AAAAAA, with its own player in it (${said(first.at(40))})`);
    check(is(second.at(40), 'offline') && second.at(40).stands.room === '' && second.at(40).blocks.size === 0,
          `and the second is in no match: nothing joined it (${said(second.at(40))})`);
    check(second.at(60).stands.failed === '1' && is(second.at(60), 'offline'), `a code that's no player's fails at once (${said(second.at(60))})`);
    check(second.at(68).stands.failed === '0', 'R forgets it');
    check(second.at(80).stands.failed === '1' && is(second.at(80), 'offline') && second.at(80).stands.timedOut === '0',
          `and so does the room of a player who opened none: nobody waits for it (${said(second.at(80))})`);
    check(is(second.at(150), 'connected') && second.at(150).stands.server === '0' && second.at(150).stands.room === 'AAAAAA' && second.at(150).stands.failed === '0',
          `the first's code, typed in lower case with a space, joins its match (${said(second.at(150))})`);
    check(first.at(150).blocks.size === 2 && second.at(150).blocks.size === 2, 'and both machines have both players in it');
    check(is(second.at(230), 'connected') && second.at(230).stands.server === '0' && second.at(230).stands.room === '',
          `an address reaches the match that's open on its port, in no room (${said(second.at(230))})`);
    check(second.at(230).blocks.size >= 2, 'with its players');
    check(is(second.at(300), 'connecting') && second.at(300).stands.timedOut === '0' && second.at(300).stands.failed === '0',
          `an address nobody is at is waited for (${said(second.at(300))})`);
    check(is(second.at(600), 'offline') && second.at(600).stands.timedOut === '1', `and times out, as one would on a network (${said(second.at(600))})`);
    check(is(first.at(600), 'connected') && first.at(600).stands.server === '1', "the first's match goes on meanwhile");
    check(is(second.at(700), 'connected') && second.at(700).stands.room === 'AAAAAA' && second.at(700).stands.serverLeft === '0',
          `the second is back in the first's room (${said(second.at(700))})`);
    check(is(second.at(730), 'offline') && second.at(730).stands.serverLeft === '1' && second.at(730).stands.timedOut === '0' && second.at(730).stands.failed === '0',
          `a match whose host leaves ends for the other at once, as its server left: no relay is there to hand it over (${said(second.at(730))})`);
    check(is(first.at(730), 'offline'), 'and the first is in no match');

    const menuAgain = run(menuArgs('menu-again'), menuProgram);
    check(menuAgain.status === 0 && [1, 2].every(player => seen('menu', player).text === seen('menu-again', player).text), 'and that run repeats exactly too');
}

// ---------------------------------------------------------------------------
// A script's leave, drop and rejoin, in a game whose Main is the match's. A
// PlayerID's seat is 'in' while it's in the match and 'left' once it left; a
// fourth seat would be a player who came back as someone new.
const leave = script('leave.txt', [
    '# All three are in by frame 40',
    '',
    '# The second leaves, as Session.Leave does: the match hears it at once (read at 60)',
    '50 player 2 leave',
    '',
    '# The third drops: silent both ways, which nobody hears (read at 100) until it times out (420)',
    '70 player 3 drop',
    '',
    '# Both rejoin, as the same players (read at 520)',
    '430 player 2 rejoin',
    '431 player 3 rejoin',
    '',
    "# A drop the match hasn't noticed yet: the rejoin takes over, with no leaving at all (read at 600)",
    '530 player 2 drop',
    '540 player 2 rejoin',
    '',
    "# The host leaves: the others' match ends (read at 640)",
    '610 player 1 leave',
    '650 quit',
]);
const leaveArgs = folder => ['--players', '3', '--script', leave, '--data-dir', folder, '--size', '320', '200'];
const leaveRan = run(leaveArgs('leave'), leaveProgram);
check(leaveRan.status === 0, `a run whose players leave, drop and rejoin ends with exit code 0${leaveRan.status === 0 ? '' : `: ${leaveRan.status}\n${leaveRan.err}`}`);
if (leaveRan.status === 0) {
    const of = [null, seen('leave', 1), seen('leave', 2), seen('leave', 3)];
    const shot = (frame, player) => of[player].at(frame);
    const connected = at => at.stands.connected === '1', timedOut = at => at.stands.timedOut === '1';
    const serverLeft = at => at.stands.serverLeft === '1';

    for (const player of [1, 2, 3]) check(shot(40, player).seats === 'in in in none' && connected(shot(40, player)), `player ${player} starts in the match with the others (${shot(40, player).seats})`);
    check(shot(60, 1).seats === 'in left in none', `the match hears the second leave at once (${shot(60, 1).seats})`);
    check(!connected(shot(60, 2)) && shot(60, 2).seats === 'none none none none' && !timedOut(shot(60, 2)),
          'and the second is in no match, having left rather than timed out');
    check(shot(100, 1).seats === 'in left in none' && connected(shot(100, 3)),
          "a drop isn't heard at first: the match and the dropped player each still think the other is there");
    check(shot(420, 1).seats === 'in left left none', `until the match times it out (${shot(420, 1).seats})`);
    check(timedOut(shot(420, 3)) && !connected(shot(420, 3)), 'and the dropped player times out the match');
    check(shot(520, 1).seats === 'in in in none', `both rejoin as the same players: their seats, and no new one (${shot(520, 1).seats})`);
    check(connected(shot(520, 2)) && connected(shot(520, 3)) && shot(520, 3).seats === 'in in in none', 'and they see the match again');
    check(shot(600, 1).seats === 'in in in none' && connected(shot(600, 2)),
          `a rejoin before the match noticed the drop takes over, with nobody leaving (${shot(600, 1).seats})`);
    let away = false;
    for (let frame = 525; frame <= 600; frame++) away ||= shot(frame, 1).seats !== 'in in in none';
    check(!away, 'at any frame between');
    check(!connected(shot(640, 1)) && serverLeft(shot(640, 2)) && serverLeft(shot(640, 3)),
          "a host that leaves ends the others' match, as their server left");

    const leaveAgain = run(leaveArgs('leave-again'), leaveProgram);
    check(leaveAgain.status === 0 && [1, 2, 3].every(player => seen('leave', player).text === seen('leave-again', player).text), 'and that run repeats exactly too');
}

// ---------------------------------------------------------------------------
// A machine that slept (a Steam Deck's, a laptop's) leaves a match others can
// be in, as Session.Leave does, at once rather than timing out: a player who
// joined, and a host whose match is open. A match alone and closed goes on.
const sleep = script('sleep.txt', [
    '# Both are in by frame 40',
    '',
    '# The second sleeps: it leaves, and the match hears it at once (read at 60)',
    '50 player 2 sleep',
    '',
    '# It comes back, as the same player (read at 160)',
    '70 player 2 rejoin',
    '',
    '# The host sleeps: it leaves its open match, which ends for the other (read at 200)',
    '170 player 1 sleep',
    '210 quit',
]);
const sleepRan = run(['--players', '2', '--script', sleep, '--data-dir', 'sleep', '--size', '320', '200'], leaveProgram);
check(sleepRan.status === 0, `a run whose players sleep ends with exit code 0${sleepRan.status === 0 ? '' : `: ${sleepRan.status}\n${sleepRan.err}`}`);
if (sleepRan.status === 0) {
    const of = [null, seen('sleep', 1), seen('sleep', 2)];
    const shot = (frame, player) => of[player].at(frame);
    const connected = at => at.stands.connected === '1', timedOut = at => at.stands.timedOut === '1';
    const serverLeft = at => at.stands.serverLeft === '1', left = at => at.stands.left === '1';

    check(shot(40, 1).seats === 'in in none none' && connected(shot(40, 2)), 'both start in the match');
    check(shot(60, 1).seats === 'in left none none', `the match hears the sleeper leave at once (${shot(60, 1).seats})`);
    check(!connected(shot(60, 2)) && left(shot(60, 2)) && !timedOut(shot(60, 2)),
          'and the sleeper left its match, rather than timing out');
    check(shot(160, 1).seats === 'in in none none' && connected(shot(160, 2)), 'it rejoins as the same player');
    check(!connected(shot(200, 1)) && left(shot(200, 1)) && serverLeft(shot(200, 2)),
          'a host that sleeps leaves its open match, which ends for the other, as their server left');
}

// Alone, in a match nobody else can join (Main isn't opened in a run with no --players), sleeping changes nothing
const alone = script('alone.txt', ['20 sleep', '41 quit']);
const aloneRan = run(['--script', alone, '--data-dir', 'alone', '--size', '320', '200'], leaveProgram);
check(aloneRan.status === 0, `a run of one that sleeps ends with exit code 0${aloneRan.status === 0 ? '' : `: ${aloneRan.status}\n${aloneRan.err}`}`);
if (aloneRan.status === 0) {
    const at = seen('alone', 0).at(40);
    check(at.stands.connected === '1' && at.seats === 'in none none none' && at.stands.left === '0',
          `a single-player match goes on through a sleep (${at.seats})`);
}

process.exit(failures ? 1 : 0);
