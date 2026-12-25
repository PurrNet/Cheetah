// The match of a dev server's page as the profiler's page sees it (profiler.ts), which the dev
// server alone puts in: it is timed while a profiler's page asks, a few times a second, and by nobody else.
const hot = import.meta.hot;

const me = crypto.getRandomValues(new Uint32Array(2)).join('-');
let sim = null, of = 0; // `of`: the match's number here, another once another program runs it
let gone = 0;

function base64(bytes) {
    let text = '';
    for (let i = 0; i < bytes.length; i += 4096) text += String.fromCharCode(...bytes.subarray(i, i + 4096));
    return btoa(text);
}

const stop = () => sim?.timed(false);

hot.on('purr:profile', asked => {
    if (!asked.asker || !sim || sim.closed) return;
    clearTimeout(gone);
    if (!asked.spans) return stop(); // Record off, or its page left: another that goes on asking has it timed again
    sim.timed(true); // Said each time: a new build's program begins with it off
    gone = setTimeout(stop, 3000);
    const spans = asked.spans.map(seconds => sim.timeSpent(seconds, false)?.slice() ?? null);
    // A window has a number that's another whenever the rest is: what the asker has already isn't sent again
    const number = spans[0] && new DataView(spans[0].buffer).getUint32(4, true);
    const { player, server } = sim.status;
    hot.send('purr:profile', {
        to: asked.asker, page: me, of, title: document.title, player, server, hidden: document.hidden, number,
        spans: asked.has?.[me] === `${of}:${number}` ? null : spans.map(bytes => bytes && base64(bytes)),
    });
});

hot.on('purr:profile-clear', () => sim?.timeSpent(0, true));

addEventListener('purr:loaded', event => {
    sim = event.detail;
    of++;
});
addEventListener('purr:reloaded', () => { of++; });
