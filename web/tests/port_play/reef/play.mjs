// The first player's game beside the game as it was: a pearl, a bite, and a bend, and a crab that bumps into rocks. And two machines in one room, the second with a
// slow line: with a range of 700 pixels it predicts the eel and the crate that are near its fish, and shows the far ones as the
// first's machine last confirmed them, until its fish gets there.
import { join } from 'node:path';
import { start } from '../../../../tools/test_program.mjs';

const TICKS = 300, CRATES = 400, NEAR = 0.05, RANGE = 700;

export async function play({ web, url, open, check }) {
    const relay = start(process.execPath, [join(web, 'packages', 'vite', 'bin', 'purr-relay.mjs')], { what: 'purr-relay', seconds: 300, env: { PORT: '0' } });
    try {
        await relay.says('\n', 60);
        const at = `relay=${encodeURIComponent(relay.out.split(/\r?\n/)[0])}`, [host, guest] = await Promise.all([open('host'), open('guest')]);
        await host.open(`${url}/?host&${at}`);
        await host.until('the match runs', "typeof ticks === 'function' && ticks() > 0");
        await host.until('the room is open', 'room()');
        const swims = async () => {
            for (const [from, type, code] of [[1, 'keyDown', 'KeyW'], [130, 'keyDown', 'KeyA'], [160, 'keyUp', 'KeyA'], [170, 'keyDown', 'KeyD'], [205, 'keyUp', 'KeyD'], [290, 'keyUp', 'KeyW']]) {
                await host.until(`tick ${from}`, `ticks() >= ${from}`);
                await host.press(code, type);
            }
        };
        const joins = async () => {
            await guest.open(`${url}/?join=${await host.value('room()')}&${at}&latency=80`);
            await guest.until('the second player is in the match', "typeof crates === 'function' && crates() > 0");
            await guest.until('its crates hop', 'crates() > 60');
            await guest.press('KeyW', 'keyDown');
            await guest.until('it gets to what was far', "frames().at(-1)?.mine > 1900");
            await guest.press('KeyW', 'keyUp');
            for (const page of [host, guest]) await page.until(`${CRATES} ticks of the crates`, `crates() >= ${CRATES} && ticks() >= ${TICKS}`);
        };
        await Promise.all([swims(), joins()]);
        await new Promise(done => setTimeout(done, 1000)); // (What the second has of those ticks is confirmed by then)
        const now = await host.value('seen()'), other = await guest.value('seen()'), frames = await guest.value('frames()');
        check('the ported game is played with each key', [1, 2, 4].every(key => now.keys.some(held => held & key)), now.keys.join(' '));
        check('...takes a pearl, and is bitten', now.taken.includes(true) && now.scores.some((score, i) => score < now.scores[i - 1]), now.scores.join(' '));
        check('...and its page shows the score', await host.value('score()') === `${now.scores.at(-1)}`);
        check('...with nothing in the console of either machine', !host.problems.length && !guest.problems.length, [...host.problems, ...guest.problems].join('\n'));
        check('both machines have the same match', JSON.stringify(now) === JSON.stringify(other), JSON.stringify(Object.keys(now).filter(key => JSON.stringify(now[key]) !== JSON.stringify(other[key]))));

        // Whatever is far is as many ticks behind as the line is slow, and what's near is not. (The two of a kind are as old as each other)
        const behind = { eels: [0, 0, 0], crates: [0, 0, 0] }, off = [];
        for (const { mine, eels, crates } of frames) for (const [kind, all] of [['eels', eels.map(([age, x]) => [age, x])], ['crates', crates.map(([, age, x]) => [age, x])]]) {
            const newest = Math.max(...all.map(([age]) => age));
            for (const [age, x] of all) {
                const apart = Math.abs(x - mine), is = apart < RANGE - 250 ? 0 : apart > RANGE + 250 ? 1 : 2;
                if (is === 2) continue; // (About as far as the range, or just there)
                if (is === 0 ? newest === age : newest - age >= 4) behind[kind][is]++;
                else behind[kind][2]++, off.push([kind, Math.round(mine), Math.round(x), age, newest]);
            }
        }
        for (const kind of ['eels', 'crates']) check(`the ${kind} near its fish are predicted, and the far ones shown as confirmed`, behind[kind][0] > 60 && behind[kind][1] > 60 && behind[kind][2] <= behind[kind][0] / 20,
            `${behind[kind].join(' ')}: ${JSON.stringify(off.slice(0, 20))}`);
    
        await host.open(`${url}/before.html`);
        await host.until('the page of the game as it was', "typeof replay === 'function'");
        const before = await host.value(`replay(${JSON.stringify(now.keys)})`);
        for (const [i, [what, each]] of [['the fish', 1], ['the pearls', 3], ['the eels', 2]].entries()) {
            const a = now.places[i], b = before.places[i];
            const far = a.findIndex((place, n) => !b[n] || Math.hypot(place[0] - b[n][0], place[1] - b[n][1]) > NEAR), tick = Math.floor(far / each);
            check(`${what}: at the same place after each of ${TICKS} ticks`, a.length === TICKS * each && b.length === a.length && far < 0,
                far < 0 ? `${a.length} and ${b.length} places` : `tick ${tick + 1}: ${JSON.stringify(a.slice(tick * each, tick * each + each))}, and ${JSON.stringify(b.slice(tick * each, tick * each + each))} before it was ported`);
        }
        // The two physics hear of a bump a tick apart or so, and the crab walks 2 pixels a tick
        const [crab, then] = [now, before].map(({ places }) => places[3].map(([x]) => x)), apart = Math.max(...crab.map((x, i) => Math.abs(x - then[i])));
        const turns = all => { let way = 0; return all.flatMap((x, i) => { const to = Math.sign(Math.round((x - (all[i - 1] ?? x)) * 10)), is = to && way && to !== way; way = to || way; return is ? [i] : []; }); };
        check('the crab: turns at the same rocks', crab.length === TICKS && turns(crab).length >= 3 && turns(crab).length === turns(then).length && turns(crab).every((t, i) => Math.abs(t - turns(then)[i]) <= 2 * (i + 1)) && apart <= 2 * 2 * (turns(then).length + 1), `${apart} apart, turns at ${turns(crab)} and ${turns(then)}`);
        const turned = now.turns.findIndex((turn, i) => Math.abs(turn - before.turns[i]) > 0.001);
        check('...turned the same way, with the same score and pearls', turned < 0 && `${now.scores}` === `${before.scores}` && `${now.taken}` === `${before.taken}`, `${turned}\n${now.scores}\n${before.scores}`);
    } finally {
        await relay.stop();
    }
}
