// The dev server's page of where the match's time goes (profiler.ts). Four times a second it asks
// the pages that play the game (profiled.js), and draws what the engine worked out for a window
// (platform/include/purr/embed.h, purr_embed_profile_window, whose bytes `read` follows).
const hot = import.meta.hot;
const $ = id => document.getElementById(id);

const SPANS = [1, 5, 0];    // Seconds, by the page's choices; 0: since cleared
const EACH = 250, LOST = 1500; // Milliseconds between two asks, and after which a page that said nothing is gone
const me = crypto.getRandomValues(new Uint32Array(2)).join('-');

let record = localStorage.getItem('purr:profiler:record') !== 'off';
const games = new Map();    // What each page that plays said last, by its number
let chosen = null, shown = null, places = {}, placesOf = '', held = false;

function read(base64) {
    const text = atob(base64), bytes = Uint8Array.from(text, c => c.charCodeAt(0)), view = new DataView(bytes.buffer), decoder = new TextDecoder();
    let at = 0;
    const u32 = () => view.getUint32((at += 4) - 4, true), f64 = () => view.getFloat64((at += 8) - 8, true);
    const words = () => { const size = view.getUint16(at, true); at += 2 + size; return decoder.decode(bytes.subarray(at - size, at)); };
    const several = one => Array.from({ length: u32() }, one);
    const row = () => ({ ms: f64(), share: f64(), line: u32(), column: u32(), name: words(), file: words(), columns: Array.from({ length: 5 }, words) });
    if (u32() !== 1) return null; // Another purr's
    const said = { number: u32(), state: u32(), ticks: u32(), again: u32(), rollbacks: u32(), frames: u32() };
    at += 5 * 8; // The sums, which its sentences say
    return { ...said, summary: words(), cost: words(), highest: words(), bars: several(f64), systems: several(row), views: several(row) };
}

// ---- Asking ----

const ask = data => hot.send('purr:profile', { asker: me, ...data });
const askAgain = () => { if (record) ask({ spans: SPANS, has: Object.fromEntries([...games].map(([page, game]) => [page, `${game.of}:${game.number}`])) }); };

hot.on('purr:profile', said => {
    if (said.to !== me || !record) return;
    const had = games.get(said.page);
    const game = { ...said, at: performance.now(), spans: said.spans ? said.spans.map(bytes => bytes && read(bytes)) : had?.spans ?? [] };
    if (said.spans) game.bytes = said.spans;
    else game.bytes = had?.bytes;
    // A new match, or the program of a new build: what the last one took stays until this one has as much to show
    if (!game.spans[0] && had?.spans[0]) Object.assign(game, { spans: had.spans, bytes: had.bytes, last: true });
    games.set(said.page, game);
    draw();
});

// Where its rows' code is now: asked once the program is another's, as the person comes back from their editor, and as a
// name is pressed, since an edit that moves lines alone makes no other program
async function find() {
    try {
        const found = await (await fetch('./profiler/places')).json();
        if (found) places = found; // Else the game doesn't build, and these are the last
        draw();
    } catch { /* The dev server is starting again: these are the last */ }
}

function findOf(game) {
    const of = `${game.page}:${game.of}`;
    if (placesOf === of) return;
    placesOf = of;
    void find();
}

// ---- Drawing ----

const lost = game => performance.now() - game.at > LOST;

function current() {
    const live = [...games.values()].filter(game => !lost(game));
    if (chosen !== null && games.has(chosen) && !lost(games.get(chosen))) return games.get(chosen);
    // The first that plays, or the one that did last
    return live[0] ?? [...games.values()].sort((a, b) => b.at - a.at)[0] ?? null;
}

const label = game => `${game.title || 'The game'}: ${game.player ? `player ${game.player}` : 'in no match'}${game.server ? ', the host' : ''}`;

function choose(game) {
    const live = [...games.values()].filter(one => one === game || !lost(one)), which = $('which');
    for (const [page, one] of games) if (!live.includes(one)) games.delete(page);
    which.hidden = live.length < 2;
    if (document.activeElement === which && which.options.length === live.length) return; // Being chosen from
    const options = live.map(one => new Option(label(one), one.page, false, one === game));
    if (options.map(o => o.value + o.text + o.selected).join() !== [...which.options].map(o => o.value + o.text + o.selected).join()) which.replaceChildren(...options);
}

function rows(id, given, none) {
    const table = $(id), body = table.tBodies[0], had = new Map([...body.rows].map(row => [row.dataset.name, row])), focused = document.activeElement;
    table.hidden = !!none;
    $(`no-${id}`).hidden = !none;
    $(`no-${id}`).textContent = none ?? '';
    // A name keeps its row from one look to the next, wherever it goes
    given.forEach((one, i) => {
        let row = had.get(one.name);
        had.delete(one.name);
        if (!row) {
            row = document.createElement('tr');
            row.dataset.name = one.name;
            for (let n = 0; n < 6; n++) row.append(document.createElement('td'));
        }
        if (body.rows[i] !== row) body.insertBefore(row, body.rows[i] ?? null);
        row.style.setProperty('--share', `${one.share * 100}%`);
        const now = Object.hasOwn(places, one.name) ? places[one.name] : one.file ? { at: `${one.file}:${one.line}:${one.column}`, shown: `${one.file.split(/[\\/]/).pop()}:${one.line}` } : null;
        const at = now ? `${now.at}\n${now.shown}` : '';
        if (row.dataset.at !== at) {
            row.dataset.at = at;
            const name = document.createElement(now ? 'a' : 'span');
            name.textContent = one.name;
            if (now) Object.assign(name, { href: '#', title: now.shown }).dataset.at = now.at;
            row.cells[0].replaceChildren(name, ...(now ? [Object.assign(document.createElement('span'), { className: 'at', textContent: now.shown })] : []));
        }
        one.columns.forEach((text, n) => { if (row.cells[n + 1].textContent !== text) row.cells[n + 1].textContent = text; });
    });
    for (const row of had.values()) row.remove();
    if (focused !== document.activeElement && body.contains(focused)) focused.focus(); // Moved with its row
}

function bars(read) {
    const most = Math.max(1e-6, ...read.bars), each = $('bars').querySelectorAll('i');
    for (let i = each.length; i < read.bars.length; i++) $('bars').append(document.createElement('i'));
    for (let i = read.bars.length; i < each.length; i++) each[i].remove();
    $('bars').querySelectorAll('i').forEach((bar, i) => { bar.style.height = `${read.bars[i] / most * 100}%`; });
    $('highest').textContent = read.highest;
    $('bars').setAttribute('aria-label', `A tick's time over the last 16 seconds. ${read.highest}`);
}

// Which numbers these are, where they aren't the match's as it runs
function state(game, read) {
    if (!record) return ['Record is off', 'The match goes on, and these are from before Record was turned off'];
    if (lost(game) || game.last) return ['Last Play', 'The match that ran last. These stay until another one has run for half a second'];
    return read.state === 1 ? ['Paused', 'These are from before the pause'] : ['', ''];
}

function draw() {
    if (held) return;
    const game = current(), read = game?.spans[Number($('span').value)];
    if (game) choose(game);
    $('record').setAttribute('aria-pressed', record);
    document.querySelector('main').hidden = !read;
    $('says').hidden = !!read;
    [$('state').textContent, $('state').title] = read ? state(game, read) : ['', ''];
    if (!read) {
        $('says').textContent = !record ? "Turn on Record to see where the match's time goes."
            : !game || lost(game) ? "No page plays the game. Open it from this dev server, and it's timed while this page is open."
            : 'Measuring...';
        return;
    }
    findOf(game);
    if (shown?.read === read && shown.places === places) return;
    shown = { read, places };
    $('summary').textContent = read.summary;
    $('cost').textContent = read.cost;
    bars(read);
    rows('systems', read.systems, read.ticks ? null : 'No tick ran.');
    rows('views', read.views, !read.views.length ? 'The game has no views.' : read.frames || !game.hidden ? null : 'The page is hidden, so it draws no frames.');
}

// ---- What its person does ----

// A row stays where it is from a press to its click, as the next look may move it
addEventListener('pointerdown', event => { held = !!event.target.closest('a[data-at]'); });
for (const type of ['pointerup', 'pointercancel']) addEventListener(type, () => setTimeout(() => { held = false; draw(); }));

addEventListener('click', async event => {
    const link = event.target.closest('a[data-at]');
    if (!link) return;
    event.preventDefault();
    const name = link.textContent;
    await find();
    void fetch(`../../__open-in-editor?file=${encodeURIComponent(Object.hasOwn(places, name) ? places[name].at : link.dataset.at)}`);
});
addEventListener('focus', () => void find());

$('record').onclick = () => {
    record = !record;
    localStorage.setItem('purr:profiler:record', record ? 'on' : 'off');
    if (record) askAgain();
    else ask({ spans: null });
    draw();
};
$('clear').onclick = () => hot.send('purr:profile-clear', {});
$('span').onchange = () => { sessionStorage.setItem('purr:profiler:span', $('span').value); draw(); };
$('which').onchange = () => { chosen = $('which').value; draw(); };

// Vite loads every page again for some edits, and the numbers that said what to edit are still wanted
$('span').value = sessionStorage.getItem('purr:profiler:span') ?? '0';
addEventListener('pagehide', () => {
    const game = current();
    if (record) ask({ spans: null });
    if (game?.spans[0]) sessionStorage.setItem('purr:profiler:kept', JSON.stringify({ ...game, spans: null, number: null }));
});
try {
    const kept = JSON.parse(sessionStorage.getItem('purr:profiler:kept'));
    if (kept) games.set(kept.page, { ...kept, spans: kept.bytes.map(bytes => bytes && read(bytes)), at: -LOST });
} catch { /* Another version's */ }

// The build's error is shown on this page too, and goes as it's fixed
hot.on('purr:clear', () => document.querySelectorAll('vite-error-overlay').forEach(overlay => overlay.remove()));
setInterval(() => { askAgain(); draw(); }, EACH);
askAgain();
draw();
