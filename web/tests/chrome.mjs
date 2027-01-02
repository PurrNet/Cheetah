// One page in headless Chrome or Edge, driven over DevTools' pipe: what the benchmarks open their pages in.
import { spawn } from 'node:child_process';
import { mkdirSync, rmSync } from 'node:fs';

/**
 * Starts `browser` with an empty profile in `profile`. `open(url)` goes to a page, `value(js)` is what an expression
 * of the page's comes to (awaited where it's a promise), `problems` what the page threw or warned of since `open`.
 */
export async function openChrome(browser, profile, flags = []) {
    rmSync(profile, { recursive: true, force: true, maxRetries: 20, retryDelay: 250 });
    mkdirSync(profile, { recursive: true });
    const child = spawn(browser, [
        '--headless', '--mute-audio', '--no-first-run', '--no-default-browser-check', '--disable-extensions',
        '--disable-background-timer-throttling', '--disable-renderer-backgrounding', ...flags,
        '--remote-debugging-pipe', `--user-data-dir=${profile}`, 'about:blank',
    ], { stdio: ['ignore', 'ignore', 'ignore', 'pipe', 'pipe'] });
    const gone = new Promise(done => child.on('exit', done));
    const answers = new Map(), problems = [];
    let commands = 0, unread = '', session = null;
    let found = () => {};
    const target = new Promise(done => { found = done; });
    const ask = (method, params = {}) => new Promise((done, refuse) => {
        answers.set(++commands, message => (message.error ? refuse(new Error(`${method}: ${message.error.message}`)) : done(message.result)));
        child.stdio[3].write(JSON.stringify({ id: commands, method, params, ...(session ? { sessionId: session } : {}) }) + '\0');
    });
    child.stdio[3].on('error', () => {});
    child.stdio[4].setEncoding('utf8');
    child.stdio[4].on('data', data => {
        unread += data;
        for (let end; (end = unread.indexOf('\0')) >= 0; unread = unread.slice(end + 1)) {
            const message = JSON.parse(unread.slice(0, end));
            if (message.id) {
                answers.get(message.id)?.(message);
                answers.delete(message.id);
            } else if (message.method === 'Target.targetCreated' && message.params.targetInfo.type === 'page') {
                found(message.params.targetInfo.targetId);
            } else if (message.method === 'Runtime.exceptionThrown') {
                const { exception, text } = message.params.exceptionDetails;
                problems.push(exception?.description ?? text);
            } else if (message.method === 'Runtime.consoleAPICalled' && /error|warning/.test(message.params.type)) {
                problems.push(message.params.args.map(a => a.value ?? a.description).join(' '));
            }
        }
    });
    ask('Target.setDiscoverTargets', { discover: true });
    session = (await ask('Target.attachToTarget', { targetId: await target, flatten: true })).sessionId;
    await Promise.all([ask('Page.enable'), ask('Runtime.enable')]);
    return {
        problems, ask,
        async open(url) {
            problems.length = 0;
            await ask('Page.navigate', { url });
        },
        async value(expression) {
            const { result, exceptionDetails } = await ask('Runtime.evaluate', { expression, awaitPromise: true, returnByValue: true });
            if (exceptionDetails) throw new Error(exceptionDetails.exception?.description ?? exceptionDetails.text);
            return result.value;
        },
        async close() {
            child.stdio[3].write(JSON.stringify({ id: ++commands, method: 'Browser.close' }) + '\0');
            await Promise.race([gone, new Promise(done => setTimeout(done, 10000))]);
        },
    };
}
