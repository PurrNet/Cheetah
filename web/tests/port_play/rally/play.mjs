// Forward over the first coin and into the ghost behind it, then round a bend, and back, beside the game as it was. (None of its
// waits ends right on a tick, where the match's 32-bit numbers and the page's 64-bit ones can be one tick apart.)
const TICKS = 300, NEAR = 0.01;

export async function play({ url, open, check }) {
    const page = await open('page');
    await page.open(url);
    await page.until('the match runs', "typeof ticks === 'function' && ticks() > 0");
    for (const [from, type, code] of [[1, 'keyDown', 'KeyW'], [130, 'keyDown', 'KeyA'], [165, 'keyUp', 'KeyA'], [170, 'keyDown', 'KeyD'], [200, 'keyUp', 'KeyW'], [205, 'keyUp', 'KeyD'], [210, 'keyDown', 'KeyS']]) {
        await page.until(`tick ${from}`, `ticks() >= ${from}`);
        await page.press(code, type);
    }
    await page.until(`${TICKS} ticks`, `ticks() >= ${TICKS}`);
    await page.press('KeyS', 'keyUp');
    const now = await page.value('seen()');
    check('the ported game is played with each key', [1, 2, 4, 8].every(key => now.keys.some(held => held & key)), now.keys.join(' '));
    check('...takes a coin, and is hit by a ghost', now.taken.includes(true) && now.scores.some((score, i) => score < now.scores[i - 1]), now.scores.join(' '));
    check('...and its page shows the score', await page.value("[...document.querySelectorAll('div')].at(-1).textContent") === `${now.scores.at(-1)}`);
    check('...with nothing in the console', !page.problems.length, page.problems.join('\n'));

    await page.open(`${url}/before.html`);
    await page.until('the page of the game as it was', "typeof replay === 'function'");
    const before = await page.value(`replay(${now.early}, ${JSON.stringify(now.keys)})`);
    for (const [i, [what, each]] of [['the car', 1], ['the coins', 3], ['the ghosts', 2]].entries()) {
        // (Each by where it is, as a match has its objects in an order of its own. A coin with whether it's taken)
        const a = now.places[i], b = before.places[i], ofTick = (all, tick) => all.slice(tick * each, tick * each + each);
        const isSame = (n, m) => a[n].every((value, axis) => Math.abs(value - b[m][axis]) <= NEAR) && (each !== 3 || now.taken[n] === before.taken[m]);
        const far = a.findIndex((_, n) => { const tick = Math.floor(n / each) * each; return !Array.from({ length: each }, (_, k) => tick + k).some(m => isSame(n, m)); }), tick = Math.floor(far / each);
        check(`${what}: at the same place after each of ${TICKS} ticks`, a.length === TICKS * each && b.length === a.length && far < 0,
            far < 0 ? `${a.length} and ${b.length} places` : `tick ${tick + 1}: ${JSON.stringify(ofTick(a, tick))}, and ${JSON.stringify(ofTick(b, tick))} before it was ported`);
    }
    check('...with the same score', `${now.scores}` === `${before.scores}`, `${now.scores}\n${before.scores}`);
}
