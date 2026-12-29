// A page in a headless browser of its own, spoken to over DevTools: for the rehearsals that play over the internet
// (share_live.mjs, and godot/tests/share_live.mjs). Its copies never reach this computer's clipboard.
import { existsSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { setTimeout as delay } from 'node:timers/promises';
import { start } from '../../tools/test_program.mjs';

/**
 * Opens browser `exe` with a profile of its own in `work`, and one page in it, within `seconds`. It ends with the test,
 * however that ends (tools/test_program.mjs), and where it can't be opened.
 */
export async function openPage(exe, work, name, { seconds = 30 } = {}) {
    const profile = join(work, `browser-${name}`);
    rmSync(profile, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 });
    const program = start(exe, ['--headless=new', '--mute-audio', '--guest', '--disable-sync', '--no-first-run', '--remote-debugging-port=0',
        '--window-size=1280,720', '--enable-unsafe-swiftshader', `--user-data-dir=${profile}`, 'about:blank'], { what: `browser ${name}`, seconds: 1800 });
    const opening = new AbortController();
    try {
        return await Promise.race([
            pageOf(program, profile, name, opening.signal),
            delay(seconds * 1000, null, { signal: opening.signal }).then(() => { throw new Error(`browser ${name} didn't open in ${seconds} seconds`); }),
            program.ended.then(({ why }) => { throw new Error(why ?? `browser ${name} ended as it was opened`); }),
        ]);
    } catch (error) {
        await program.stop();
        throw error;
    } finally {
        opening.abort();
    }
}

async function pageOf(program, profile, name, signal) {
    const file = join(profile, 'DevToolsActivePort');
    while (!existsSync(file) || !readFileSync(file, 'utf8').includes('\n')) await delay(100, null, { signal });
    const port = readFileSync(file, 'utf8').split('\n')[0];
    let target;
    while (!(target = (await (await fetch(`http://127.0.0.1:${port}/json`, { signal })).json()).find(t => t.type === 'page'))) await delay(100, null, { signal });
    const socket = new WebSocket(target.webSocketDebuggerUrl);
    await new Promise((done, no) => { socket.onopen = done; socket.onerror = no; });
    const waiting = new Map(), said = [];
    let id = 0;
    socket.onmessage = ({ data }) => {
        const message = JSON.parse(data);
        if (message.id) { waiting.get(message.id)?.done(message); waiting.delete(message.id); return; }
        if (message.method === 'Runtime.exceptionThrown') said.push(message.params.exceptionDetails.exception?.description ?? message.params.exceptionDetails.text);
        if (message.method === 'Runtime.consoleAPICalled' && message.params.type === 'error') said.push(message.params.args.map(a => a.value ?? a.description).join(' '));
        if (message.method === 'Page.javascriptDialogOpening') send('Page.handleJavaScriptDialog', { accept: true }).catch(() => {});
    };
    const send = (method, params = {}) => new Promise((done, no) => {
        if (program.over) return no(new Error(`${name}: the browser has ended`));
        waiting.set(++id, { done, no: () => no(new Error(`${name}: the browser ended before it answered ${method}`)) });
        socket.send(JSON.stringify({ id, method, params }));
    });
    void program.ended.then(() => { for (const { no } of waiting.values()) no(); });
    await Promise.all([send('Runtime.enable'), send('Page.enable')]);
    // The copied link is read from here: never from this computer's own clipboard
    await send('Page.addScriptToEvaluateOnNewDocument', { source: `Object.defineProperty(navigator, 'clipboard', { value: {
        write: async items => { window.copied = await (await items[0].getType('text/plain')).text(); }, writeText: async text => { window.copied = text; } } });` });
    const read = async expression => (await send('Runtime.evaluate', { expression, returnByValue: true, awaitPromise: true })).result?.result?.value;
    return {
        said, read, go: url => send('Page.navigate', { url }), shot: async path => writeFileSync(path, Buffer.from((await send('Page.captureScreenshot')).result.data, 'base64')),
        /** Opens a game's link, and presses Play on the page purrgames.dev shows before it. */
        async play(url) {
            await send('Page.navigate', { url });
            const form = "[...document.querySelectorAll('button')].find(b => b.textContent.trim() === 'Play')";
            await this.until('the page opens', `location.href !== 'about:blank' && document.readyState === 'complete' && (!!document.querySelector('canvas') || !!${form})`, 30);
            if (await read(`!document.querySelector('canvas') && !!${form}`)) await read(`${form}.click()`);
        },
        async click(selector) {
            const at = await read(`JSON.stringify((r => ({ x: r.x + r.width / 2, y: r.y + r.height / 2 }))(document.querySelector(${JSON.stringify(selector)}).getBoundingClientRect()))`);
            if (!at) throw new Error(`the page has no ${selector} to click`);
            const { x, y } = JSON.parse(at);
            await this.clickAt(x, y);
        },
        clickAt: async (x, y) => {
            await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y });
            for (const type of ['mousePressed', 'mouseReleased']) {
                await delay(150); // An engine reads the mouse once a frame: a press let go in the same one is missed
                await send('Input.dispatchMouseEvent', { type, x, y, button: 'left', clickCount: 1 });
            }
        },
        /** What `expression` is once it's true. `never`: an expression that says why it never will be. */
        async until(what, expression, seconds = 45, never = "''") {
            const end = Date.now() + seconds * 1000;
            for (;;) {
                const value = await read(expression);
                if (value) return value;
                const why = await read(never) || (Date.now() > end ? `not in ${seconds} s` : '');
                if (why) throw new Error(`${name}: ${what}: ${why}. The page says "${await read('document.body.innerText')}"\n${said.join('\n')}`);
                await delay(100);
            }
        },
        /** Lets the page leave first, which its match hears of, where the browser still answers. */
        async close() {
            await Promise.race([send('Page.navigate', { url: 'about:blank' }).then(() => send('Browser.close')).then(() => program.ended), delay(5000)]).catch(() => {});
            await program.stop();
        },
    };
}
