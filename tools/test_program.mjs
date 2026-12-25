// What every engine's tests start their programs, wait and serve with:
//
//   run(command, words, { what, seconds })    a program to its end, or to its limit, where it's ended with everything it started
//   start(command, words, { what, seconds })  ...one that goes on beside the test: says(words), stop(), ended
//   until(what, check, { seconds })           what `check` gives once it holds; past its limit, an error that says what didn't
//   freePort(), freePorts(4)                  ports of this machine nothing has, by TCP and by UDP
//   serve(answer), folder(path)               a server of this machine's own, and one that gives a folder's files
//
// Tested by tools/test_program.test.mjs, on Windows, Linux and macOS.

import { spawn, spawnSync } from "node:child_process";
import { closeSync, createReadStream, openSync, readFileSync, readdirSync, statSync } from "node:fs";
import { createServer } from "node:http";
import { createServer as createTcp } from "node:net";
import { createSocket } from "node:dgram";
import { basename, extname, resolve, sep } from "node:path";
import { setTimeout as wait } from "node:timers/promises";

const windows = process.platform === "win32";

// ---- The machine's processes ----

// Linux: read, as a container has no `ps`
function ofLinux() {
    const booted = Number(readFileSync("/proc/stat", "utf8").match(/^btime (\d+)/m)[1]) * 1000;
    const all = [];
    for (const entry of readdirSync("/proc")) {
        if (!/^\d+$/.test(entry)) continue;
        try {
            // The name is in brackets and may hold spaces and brackets of its own. After it: the state, the parent and,
            // 22nd of the whole line, when it was made, in hundredths of a second since the machine started
            const line = readFileSync(`/proc/${entry}/stat`, "utf8"), named = line.lastIndexOf(")");
            const words = line.slice(named + 2).split(" ");
            if (words[0] === "Z") continue; // Over, and not yet asked about by its parent
            all.push({ pid: Number(entry), parent: Number(words[1]), made: booted + Number(words[19]) * 10, name: line.slice(line.indexOf("(") + 1, named) });
        } catch { /* It ended meanwhile */ }
    }
    return all;
}

function ofMac() {
    const said = spawnSync("ps", ["-A", "-o", "pid=,ppid=,state=,lstart=,comm="], { encoding: "utf8", env: { ...process.env, LC_ALL: "C" }, maxBuffer: 1 << 24 });
    const all = [];
    for (const line of (said.stdout ?? "").split("\n")) {
        const one = line.trim().match(/^(\d+)\s+(\d+)\s+(\S+)\s+(\S+\s+\S+\s+\d+\s+[\d:]+\s+\d+)\s+(.+)$/);
        if (one && !one[3].startsWith("Z")) all.push({ pid: Number(one[1]), parent: Number(one[2]), made: Date.parse(one[4]), name: basename(one[5]) });
    }
    return all;
}

// Windows: a PowerShell that stays for the next time, as starting one is most of what asking costs (seconds, on a busy
// machine). It ends with the test, whose end closes what it reads
let lister = null;
function ofWindows() {
    if (!lister) {
        const script = `while ($null -ne [Console]::In.ReadLine()) { Get-CimInstance Win32_Process -Property ProcessId,ParentProcessId,CreationDate,Name |
            ForEach-Object { "$($_.ProcessId) $($_.ParentProcessId) $(([DateTimeOffset]$_.CreationDate).ToUnixTimeMilliseconds()) $($_.Name)" }; "." }`;
        const child = spawn("powershell", ["-NoProfile", "-NonInteractive", "-EncodedCommand", Buffer.from(script, "utf16le").toString("base64")],
            { stdio: ["pipe", "pipe", "ignore"], windowsHide: true });
        const asking = [];
        let text = "";
        const over = () => { // Where the system can't be asked, nothing is known
            lister = null;
            for (const done of asking.splice(0)) done([]);
        };
        child.on("error", over).on("exit", over);
        child.stdin.on("error", () => {});
        child.stdout.setEncoding("utf8").on("data", (part) => {
            text += part;
            for (let end; (end = /^\.\r?\n/m.exec(text)); text = text.slice(end.index + end[0].length)) {
                const all = [];
                for (const line of text.slice(0, end.index).split(/\r?\n/)) {
                    const one = line.match(/^(\d+) (\d+) (\d+) (.+)$/);
                    if (one) all.push({ pid: Number(one[1]), parent: Number(one[2]), made: Number(one[3]), name: one[4] });
                }
                asking.shift()?.(all);
            }
            if (!asking.length) child.stdout.unref();
        });
        for (const held of [child, child.stdin, child.stdout]) held.unref();
        lister = (done) => {
            asking.push(done);
            child.stdout.ref();
            child.stdin.write("\n");
        };
    }
    return new Promise(lister);
}

/** Every process of the machine: its number, its parent's, when it was made and its name. None where the system can't be asked. */
export const processes = async () => (windows ? ofWindows() : process.platform === "linux" ? ofLinux() : ofMac());

/**
 * Of `all`, what the programs in `known` started and what those started, each added to `known`: by its number, when it was
 * made and, once it's over, when it ended. A number is given again once its process has gone, so a process is a program's
 * only where it was made while that program ran.
 */
export function startedBy(known, all) {
    const found = [];
    for (let before = -1; before !== found.length;) {
        before = found.length;
        for (const one of all) {
            const parent = known.get(one.parent), own = known.get(one.pid);
            if (!parent || own?.made === one.made || one.pid === one.parent || one.made < parent.made || one.made > parent.ended) continue;
            if (own && own.ended === Infinity) continue; // The program asked about, whose number `all` has too
            known.set(one.pid, { made: one.made, ended: Infinity });
            found.push(one);
        }
    }
    return found;
}

const gone = (child) => child.exitCode !== null || child.signalCode !== null;

export function kill(pid) {
    try {
        process.kill(pid, "SIGKILL");
    } catch { /* It has gone, or isn't this account's to end */ }
}

/** Ends programs and what they started, at once: for the way out of a test. `endTree` also waits, and finds what stayed. */
export function killTrees(...children) {
    // Elsewhere than on Windows a program `start` made has its group too, with those whose own parent has gone
    for (const child of children) if (grouped.has(child)) kill(-child.pid);
    const left = children.filter((child) => child?.pid && !gone(child)); // The number of one that has gone may be another's
    if (!left.length) return;
    if (windows) {
        spawnSync("taskkill", [...left.flatMap((child) => ["/PID", String(child.pid)]), "/T", "/F"], { stdio: "ignore", windowsHide: true });
        return;
    }
    const started = startedBy(new Map(left.map((child) => [child.pid, { made: 0, ended: Infinity }])), process.platform === "linux" ? ofLinux() : ofMac());
    for (const { pid } of [...left, ...started]) kill(pid);
}

/**
 * Ends a program with everything it started, and is over when all of it has gone: gives what is still there `seconds` later
 * (none, but where the system won't end it). Nothing else is touched. `taskkill /T` doesn't do: it goes only as far as the
 * chain of parents is whole, and an editor it ended while that compiled left its build tools holding the project.
 * `ended`: when the program itself did, where it has.
 */
export async function endTree(child, { seconds = 30, ended = Infinity } = {}) {
    if (!child?.pid || (gone(child) && ended === Infinity)) return [];
    const since = performance.now(), known = new Map([[child.pid, { made: 0, ended }]]);
    const all = new Map();
    let goes; // Listened for once, however many times it is asked to end
    for (;;) {
        // Listed while it is there: a child of one that has gone is found by its parent's number all the same, on Windows
        const now = await processes();
        for (const one of startedBy(known, now)) all.set(one.pid, one);
        const left = [...all.values()].filter((one) => now.some((other) => other.pid === one.pid && other.made === one.made));
        if (grouped.has(child)) kill(-child.pid);
        if (!gone(child)) kill(child.pid);
        for (const one of left) kill(one.pid);
        for (const one of known.values()) one.ended = Math.min(one.ended, Date.now());
        if (!left.length && gone(child)) return [];
        if (performance.now() - since > seconds * 1000) return left;
        if (!gone(child)) await Promise.race([goes ??= new Promise((done) => child.once("exit", done)), wait(1000)]);
    }
}

// ---- Programs ----

const running = new Set(), grouped = new WeakSet();
let watched = false;

// No program outlives its test, however the test ends: by itself, by an error, or by Ctrl+C
function watch() {
    if (watched) return;
    watched = true;
    process.on("exit", () => killTrees(...running));
    for (const signal of ["SIGINT", "SIGTERM", "SIGHUP"]) {
        process.once(signal, () => {
            killTrees(...running);
            running.clear();
            if (!process.listenerCount(signal)) process.kill(process.pid, signal);
        });
    }
}

/** An exit code as it's looked up: Windows' own are written in hexadecimal (0xC0000005 is a crash). */
export const exitCode = (code) => (code < 0 || code > 255 ? `0x${(code >>> 0).toString(16).toUpperCase()}` : String(code));

const holding = 5; // Seconds a program's helpers may hold its output once it has ended, and a check its answer past its limit

/**
 * Starts a program that is ended, with everything it started, when `seconds` are up. Its environment is the test's with no
 * window and no sound (PURR_HIDDEN), and `env` over it, a variable of which that is undefined is left out. Its output is
 * kept as text (`out`), or in the file `log`. `input` is what it reads, or true for a test that writes to `child.stdin`.
 *
 * `ended` never rejects: `{ code, signal, late, stopped, out, seconds, why }`. `why` is null where it ended with 0, and
 * otherwise a sentence that says what happened to it.
 */
export function start(command, words = [], { what = basename(command), seconds = 120, log, env, cwd, input } = {}) {
    watch();
    const file = log ? openSync(log, "w") : null;
    const output = file ?? "pipe";
    const options = {
        cwd, env: { ...process.env, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "", ...env }, windowsHide: true, detached: !windows,
        stdio: [input === undefined ? "ignore" : "pipe", output, output],
    };
    const since = performance.now();
    // A .bat goes through cmd, which wants one more pair of quotes around a line of quoted words
    const child = windows && /\.(bat|cmd)$/i.test(command)
        ? spawn("cmd.exe", ["/d", "/s", "/c", `"${[command, ...words].map((word) => `"${word}"`).join(" ")}"`], { ...options, windowsVerbatimArguments: true })
        : spawn(command, words, options);
    running.add(child);
    if (!windows) grouped.add(child);
    let text = "", late = false, stopped = false, exited = Infinity, over = null, finish, ending = null;
    const listeners = new Set();
    const ended = new Promise((done) => { finish = done; });
    for (const stream of [child.stdout, child.stderr]) {
        stream?.setEncoding("utf8").on("data", (part) => {
            text += part;
            for (const heard of listeners) heard();
        });
    }
    if (input !== undefined) {
        child.stdin.on("error", () => {}); // It ended before it had read it all
        if (input !== true) child.stdin.end(input);
    }
    const out = () => (file === null ? text : readFileSync(log, "utf8"));

    const finished = (code, signal, error) => {
        if (over) return;
        clearTimeout(timer);
        running.delete(child);
        for (const stream of [child.stdout, child.stderr]) stream?.destroy();
        if (file !== null) closeSync(file);
        const why = error ? `${what} couldn't be started: ${error.message}`
            : late ? `${what} didn't end in ${seconds} seconds and was ended`
            : stopped || code === 0 ? null
            : signal ? `${what} was ended by ${signal}` : `${what} ended with ${exitCode(code)}`;
        over = { code: error || late ? null : code, signal, late, stopped, out: out(), seconds: (performance.now() - since) / 1000, why };
        for (const heard of listeners) heard();
        finish(over);
    };
    const end = () => ending ??= endTree(child, { ended: exited }).then(() => finished(child.exitCode, child.signalCode));
    const timer = setTimeout(() => {
        late = !gone(child) && !ending;
        end();
    }, seconds * 1000);
    child.on("error", (error) => finished(null, null, error));
    child.on("close", (code, signal) => { if (!ending) finished(code, signal); });
    // A helper it left may hold its output open: the program is over all the same, and the helper is ended
    child.on("exit", () => {
        exited = Date.now();
        if (file === null) setTimeout(() => { if (!over) end(); }, holding * 1000);
    });

    return {
        what, child, ended,
        get out() { return out(); },
        /** What `ended` gives, once it has ended; null until then. */
        get over() { return over; },
        /** Resolves once its output has `words` (text, or an expression): an error where it ends first, or `limit` seconds pass. */
        says(words, limit = seconds) {
            const has = () => (typeof words === "string" ? out().includes(words) : words.test(out()));
            return new Promise((done, refused) => {
                const settle = (error) => {
                    listeners.delete(heard);
                    clearTimeout(limited);
                    clearInterval(reading);
                    if (error) refused(new Error(`${error}. It said:\n${out().trim()}`));
                    else done();
                };
                const heard = () => {
                    if (has()) settle();
                    else if (over) settle(`${over.why ?? `${what} ended`} before it said ${words}`);
                };
                const limited = setTimeout(() => settle(`${what} didn't say ${words} in ${limit} seconds`), limit * 1000);
                const reading = file === null ? null : setInterval(heard, 100);
                listeners.add(heard);
                heard();
            });
        },
        /** Ends it with everything it started. What `ended` gives, with `stopped`. */
        stop() {
            if (!over && !gone(child)) {
                stopped = true;
                end();
            }
            return ended;
        },
    };
}

/** A program to its end: what `start`'s `ended` gives. */
export const run = (command, words, options) => start(command, words, options).ended;

// ---- Waiting ----

/**
 * What `check` gives once it gives anything that holds; it may be async. Past `seconds`, an error that says what was waited
 * for and what `sees` gives then. `wrong` gives a sentence as soon as there's no use in waiting on (or throws).
 */
export async function until(what, check, { seconds = 60, every = 50, wrong, sees } = {}) {
    const since = performance.now();
    let looking, timer;
    // The limit holds for a check that never answers too. One that is asking as it is reached may still be the one that
    // sees it, where the machine is busy, and has a few seconds to say
    const limit = new Promise((_, refused) => {
        timer = setTimeout(async () => {
            await Promise.race([looking, new Promise((done) => { timer = setTimeout(done, holding * 1000); })]).catch(() => {});
            const seen = await Promise.resolve().then(() => sees?.()).catch((error) => error.message);
            refused(new Error(`${what}: not in ${seconds} seconds${seen === undefined || seen === "" ? "" : `. ${seen}`}`));
        }, seconds * 1000);
    });
    limit.catch(() => {});
    try {
        for (;;) {
            looking = check();
            const got = await Promise.race([looking, limit]);
            if (got) return got;
            const problem = await Promise.race([wrong?.(), limit]);
            if (problem) throw new Error(`${what}: ${problem}`);
            // A machine that held this back past the limit gets one more look, at once
            if (performance.now() - since >= seconds * 1000) await limit;
            await wait(every);
        }
    } finally {
        clearTimeout(timer);
    }
}

// ---- Ports ----

/**
 * `count` ports of the loopback address that nothing has now, by TCP and by UDP alike. Windows keeps stretches of hundreds
 * of ports from TCP, and others from UDP (netsh int ipv4 show excludedportrange protocol=udp), and gives free ones in
 * their order: after one that isn't free by both, the next asked for is anywhere.
 */
export async function freePorts(count) {
    const held = [], ports = [];
    const bound = (socket, begin) => new Promise((done, refused) => {
        socket.once("error", refused).once("listening", () => {
            held.push(socket);
            done(socket.address().port);
        });
        begin();
    });
    try {
        for (let tries = 0, wanted = 0; ports.length < count; tries++) {
            const tcp = createTcp();
            let udp;
            try {
                const port = await bound(tcp, () => tcp.listen(wanted, "127.0.0.1"));
                udp = createSocket("udp4");
                await bound(udp, () => udp.bind({ port, address: "127.0.0.1", exclusive: true }));
                ports.push(port);
            } catch (error) {
                if (tries >= 200 + count) throw new Error(`no port of 127.0.0.1 is free by TCP and by UDP: ${error.message}`);
                udp?.close();
                wanted = 20000 + Math.floor(Math.random() * 45000);
                continue;
            }
            wanted = 0;
        }
        return ports;
    } finally {
        await Promise.all(held.map((socket) => new Promise((done) => socket.close(done))));
    }
}

export const freePort = async () => (await freePorts(1))[0];

// ---- Servers ----

/**
 * A server on the loopback address that answers with `answer(request, response, url)`, which may be async; what it throws is
 * said and answered with 500. `close` also ends what is still connected.
 */
export async function serve(answer, { port = 0 } = {}) {
    const server = createServer(async (request, response) => {
        try {
            await answer(request, response, new URL(request.url, "http://127.0.0.1"));
        } catch (error) {
            console.error(`the test's server, answering ${request.method} ${request.url}: ${error.stack}`);
            if (!response.headersSent) response.writeHead(500);
            response.end();
        }
    });
    await new Promise((done, refused) => server.once("error", refused).listen(port, "127.0.0.1", done));
    const at = server.address().port;
    return {
        server, port: at, url: `http://127.0.0.1:${at}`,
        close: () => new Promise((done) => {
            server.close(() => done());
            server.closeAllConnections();
        }),
    };
}

/** What a request posted, as text. */
export async function posted(request) {
    let text = "";
    for await (const part of request.setEncoding("utf8")) text += part;
    return text;
}

const types = {
    ".html": "text/html; charset=utf-8", ".js": "text/javascript; charset=utf-8", ".mjs": "text/javascript; charset=utf-8", ".css": "text/css",
    ".json": "application/json", ".wasm": "application/wasm", ".png": "image/png", ".svg": "image/svg+xml",
};

/** What a page needs to have threads. */
export const isolated = { "cross-origin-opener-policy": "same-origin", "cross-origin-embedder-policy": "require-corp" };

/** An answer for `serve` that gives the files under `path`, a folder's index.html for the folder, and 404 for anything else. */
export function folder(path, headers = {}) {
    const root = resolve(path);
    return (request, response, url = new URL(request.url, "http://127.0.0.1")) => {
        let file = resolve(root, "." + decodeURIComponent(url.pathname));
        let found = file === root || file.startsWith(root + sep) ? statSync(file, { throwIfNoEntry: false }) : undefined;
        if (found?.isDirectory()) found = statSync(file = resolve(file, "index.html"), { throwIfNoEntry: false });
        if (!found?.isFile()) return void response.writeHead(url.pathname === "/favicon.ico" ? 204 : 404).end();
        const asked = /^bytes=(\d+)-$/.exec(request.headers.range ?? ""), start = asked ? Number(asked[1]) : 0; // The rest of a fetch cut short
        response.writeHead(asked ? 206 : 200, {
            "content-type": types[extname(file)] ?? "application/octet-stream", "content-length": found.size - start, "cache-control": "no-store",
            ...(asked && { "content-range": `bytes ${start}-${found.size - 1}/${found.size}` }), ...headers,
        });
        createReadStream(file, { start }).pipe(response);
    };
}
