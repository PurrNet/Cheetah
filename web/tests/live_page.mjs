// A page in a headless browser of its own, spoken to over DevTools: for the rehearsals that play over the internet
// (share_live.mjs, and godot/tests/share_live.mjs). Its copies never reach this computer's clipboard.
import { spawn } from 'node:child_process';
import { existsSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { setTimeout as delay } from 'node:timers/promises';

/** Opens browser `exe` with a profile of its own in `work`, and one page in it. */
export async function openPage(exe, work, name) {
    const profile = join(work, `browser-${name}`);
    rmSync(profile, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 });
    const child = spawn(exe, ['--headless=new', '--mute-audio', '--guest', '--disable-sync', '--no-first-run', '--remote-debugging-port=0',
        '--window-size=1280,720', '--enable-unsafe-swiftshader', `--user-data-dir=${profile}`, 'about:blank'], { stdio: 'ignore' });
    const file = join(profile, 'DevToolsActivePort');
    for (let i = 0; !existsSync(file) || !readFileSync(file, 'utf8').includes('\n'); i++) {
        if (i > 150) throw new Error('the browser did not start');
        await delay(100);
    }
    const port = readFileSync(file, 'utf8').split('\n')[0];
    let target;
    while (!(target = (await (await fetch(`http://127.0.0.1:${port}/json`)).json()).find(t => t.type === 'page'))) await delay(100);
    const socket = new WebSocket(target.webSocketDebuggerUrl);
    await new Promise((done, no) => { socket.onopen = done; socket.onerror = no; });
    const waiting = new Map(), said = [];
    let id = 0;
    socket.onmessage = ({ data }) => {
        const message = JSON.parse(data);
        if (message.id) { waiting.get(message.id)?.(message); waiting.delete(message.id); return; }
        if (message.method === 'Runtime.exceptionThrown') said.push(message.params.exceptionDetails.exception?.description ?? message.params.exceptionDetails.text);
        if (message.method === 'Runtime.consoleAPICalled' && message.params.type === 'error') said.push(message.params.args.map(a => a.value ?? a.description).join(' '));
        if (message.method === 'Page.javascriptDialogOpening') void send('Page.handleJavaScriptDialog', { accept: true });
    };
    const send = (method, params = {}) => new Promise(done => { waiting.set(++id, done); socket.send(JSON.stringify({ id, method, params })); });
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
        async close() { await send('Page.navigate', { url: 'about:blank' }); void send('Browser.close'); await Promise.race([new Promise(done => child.on('exit', done)), delay(5000)]); child.kill(); },
    };
}
