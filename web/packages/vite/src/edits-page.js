// Edits in every dev server's page of a match, the page's side of it, which the dev server alone
// puts in: what the match says goes to the dev server's `purr edits` (edits.ts), and what that answers goes into the
// match, but for what is the page's own: a build started beside the running one and put in when the match says so, and
// what its person is asked and told.
const hot = import.meta.hot;

let sim = null;
let held = false;   // The match runs only what every machine in it has
let swapping = false;
let settled = 0;    // The timer that lets go of a match nobody came back to after an edit
const next = new Map(); // Builds started beside the running one, by simulation

const tell = line => hot.send('purr:edits', { line });

function drop(keep = 0) {
    for (const [simulation, build] of next) {
        if (next.size <= keep) return;
        next.delete(simulation);
        build.page.dispose?.();
    }
}

async function load(simulation, url) {
    const of = sim;
    try {
        const { game } = await import(/* @vite-ignore */ url);
        const build = await of.prepare(game);
        if (sim !== of) {
            build.page.dispose?.();
            return;
        }
        next.get(simulation)?.page.dispose?.();
        next.delete(simulation);
        next.set(simulation, build);
        drop(2); // The one going in now, and this
        tell(`loaded\t${simulation}`);
    } catch (error) {
        if (sim === of) tell(`unloaded\t${simulation}\t${String(error?.message ?? error).replace(/[\t\r\n]+/g, ' ')}`);
    }
}

// What the match says
function heard(line) {
    if (line.startsWith('hold\t')) {
        clearTimeout(settled);
        held = true;
    } else if (line === 'release') {
        release();
        return;
    }
    tell(line);
}

// Alone again, or out of the match: it runs the project's newest build, which the tool has the dev server send
function release() {
    clearTimeout(settled);
    held = false;
    drop();
    tell('release');
}

async function swap(simulation) {
    const build = next.get(simulation);
    if (!build) {
        sim.takeEdits('say\tfailed\tthe page no longer has the build');
        return;
    }
    next.delete(simulation);
    drop();
    swapping = true;
    // The new program's match says it is held once it has the others again
    settled = setTimeout(() => { if (held && !swapping) release(); }, 20000);
    try {
        if (!await sim.constructor.hotReload(build.game, build.page)) throw new Error('the match could not go on in the new build');
        document.querySelectorAll('vite-error-overlay').forEach(overlay => overlay.remove());
    } catch (error) {
        console.error("purr: the edit couldn't be taken in, reloading the page:", error);
        location.reload();
    } finally {
        swapping = false;
    }
}

// What the tool says
hot.on('purr:edits', ({ line }) => {
    if (!sim || sim.takeEdits(line)) return;
    const [what, ...said] = line.split('\t').map(text => text.replaceAll('\v', '\n'));
    if (what === 'load') void load(said[0], said[1]);
    else if (what === 'swap') void swap(said[0]);
    else if (what === 'ask') ask(said);
    else if (what === 'dismiss') dismiss();
    else if (what === 'warn') note(said[0], true);
    else if (what === 'note' && said[0]) note(said[0]);
});

// A Consensus room takes the builds its project knows: the dev server registers this one, with the account signed in
// on its machine
const asked = new Map(); // Who waits to hear of a build
const register = (projectKey, build, players) => new Promise(done => {
    asked.set(build, done);
    hot.send('purr:consensus', { projectKey, build, players }); // The match says it itself where no answer comes in time
});

hot.on('purr:consensus', ({ build, why }) => {
    asked.get(build)?.(why);
    asked.delete(build);
});

addEventListener('purr:loaded', event => {
    drop();
    clearTimeout(settled);
    dismiss();
    sim = event.detail;
    held = false;
    sim.registered(register);
    sim.hearEdits(heard);
    hot.send('purr:edits', {});
});

// Everyone in a Consensus room runs the same code: a build waits until this page has left it
let waits = 0;
const sayItWaits = () => note("Your change to the game's code waits until this page leaves the Consensus room, where everyone " +
    'runs the same code. Call Session.leave() or reload the page to run it.', true);
addEventListener('purr:waits', sayItWaits); // One loading as the page entered a room

function waitToLeave() {
    if (waits) return;
    const of = sim;
    sayItWaits();
    waits = setInterval(() => {
        if (sim === of && of.hostless) return;
        clearInterval(waits);
        waits = 0;
        if (sim === of && !of.closed) hot.send('purr:edits', { newest: true });
    }, 250);
}

// The project was built: a match with others in it takes an edit from every machine at once, as the tool says, and a
// player's own when they left it
addEventListener('purr:reload', event => {
    if (sim?.hostless) {
        event.preventDefault();
        waitToLeave();
    }
    if (held) event.preventDefault();
});

// ---- What the person sees, apart from the page's own styles ----

const STYLE = `:host { all: initial; position: fixed; inset: auto 16px 16px auto; z-index: 2147483646; max-width: 420px;
    font: 14px/1.45 system-ui, sans-serif; color: #eee; }
div { background: #1c1c22; border: 1px solid #555; border-radius: 8px; padding: 14px 16px; margin-top: 8px;
    box-shadow: 0 6px 24px #0008; overflow-wrap: anywhere; }
.warn { border-color: #d9a13b; }
p { margin: 0 0 10px; } b { display: block; margin-bottom: 6px; }
button { font: inherit; color: inherit; background: #34343e; border: 1px solid #666; border-radius: 6px; padding: 5px 12px;
    margin-right: 8px; cursor: pointer; } button:hover, button:focus-visible { background: #4a4a58; }`;
let shown = null, question = null, line = null, gone = 0;

function root() {
    if (!shown) {
        const host = document.createElement('purr-edits');
        shown = host.attachShadow({ mode: 'open' });
        shown.append(Object.assign(document.createElement('style'), { textContent: STYLE }));
        // The game doesn't hear what is done here
        for (const type of ['pointerdown', 'pointerup', 'mousedown', 'mouseup', 'click', 'keydown', 'keyup', 'touchstart', 'touchend', 'wheel'])
            host.addEventListener(type, event => event.stopPropagation());
    }
    if (!shown.host.isConnected) document.body.append(shown.host);
    return shown;
}

function note(text, warns = false) {
    line?.remove();
    line = Object.assign(document.createElement('div'), { textContent: text, className: warns ? 'warn' : '' });
    line.setAttribute('role', 'status');
    root().append(line);
    clearTimeout(gone);
    gone = setTimeout(() => line?.remove(), warns ? 12000 : 4000);
}

function dismiss() {
    question?.remove();
    question = null;
}

function ask([title, what, means, yes, always, no, ...tips]) {
    dismiss();
    document.exitPointerLock?.();
    question = document.createElement('div');
    question.setAttribute('role', 'dialog');
    question.setAttribute('aria-label', title);
    question.append(
        Object.assign(document.createElement('b'), { textContent: what }),
        Object.assign(document.createElement('p'), { textContent: means }));
    for (const [i, [text, answer]] of [[yes, 'yes'], [always, 'always'], [no, 'no']].entries()) {
        const button = Object.assign(document.createElement('button'), { textContent: text, type: 'button', title: tips[i] });
        button.onclick = () => {
            dismiss();
            tell(`answer\t${answer}`);
        };
        question.append(button);
    }
    root().append(question);
}
