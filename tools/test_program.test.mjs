// tools/test_program.mjs, which every engine's tests start their programs, wait and serve with. The programs here are Node's own.
import assert from "node:assert/strict";
import { createSocket } from "node:dgram";
import { existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { createServer } from "node:net";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { after, test } from "node:test";
import { pathToFileURL } from "node:url";
import { endTree, exitCode, folder, freePorts, posted, processes, run, serve, start, startedBy, until } from "./test_program.mjs";
import { run as runUnreal } from "../unreal/tests/program.mjs";

const node = process.execPath;
const work = mkdtempSync(join(tmpdir(), "purr-test-program-"));
after(() => rmSync(work, { recursive: true, force: true, maxRetries: 10 }));
const concurrency = { concurrency: true, timeout: 240000 }; // A machine that builds beside this takes seconds to start a program

// A program that starts one that starts another, each of which writes its number and stays. On Windows Node's own children
// end with it unless they're detached, which no other program's do
const tree = join(work, "tree.mjs");
writeFileSync(tree, `
import { spawn } from "node:child_process";
import { appendFileSync, readFileSync } from "node:fs";
const [, , numbers, deep, then] = process.argv;
appendFileSync(numbers, process.pid + "\\n");
if (Number(deep)) spawn(process.execPath, [process.argv[1], numbers, String(Number(deep) - 1)], { stdio: "inherit", windowsHide: true, detached: process.platform === "win32" });
if (then === "leave") setInterval(() => { if (readFileSync(numbers, "utf8").trim().split("\\n").length === 3) process.exit(3); }, 50);
else setInterval(() => {}, 1000);
`);

const alive = (pid) => {
    try {
        process.kill(pid, 0);
        return true;
    } catch {
        return false;
    }
};
const numbersIn = (file) => (existsSync(file) ? readFileSync(file, "utf8").trim().split("\n").filter(Boolean).map(Number) : []);
const allThree = (file) => until("the three programs", () => numbersIn(file).length === 3, { seconds: 60 });

/** Nothing of the tree whose numbers `file` has is there a moment from now. */
async function noneLeft(file) {
    const numbers = numbersIn(file);
    assert.equal(numbers.length, 3, "the program, the one it started and the one that started");
    await until("every program ended", () => !numbers.some(alive), { seconds: 2, sees: () => `still there: ${numbers.filter(alive).join(", ")}` })
        .finally(() => { for (const pid of numbers.filter(alive)) process.kill(pid, "SIGKILL"); });
}

test("a program's end, with its code, its output and a sentence where it failed", concurrency, async () => {
    const good = await run(node, ["-e", "console.log('hé' + process.env.PURR_HIDDEN + process.env.MORE); console.error('b')"], { env: { MORE: "x" } });
    assert.deepEqual([good.code, good.why, good.late], [0, null, false]);
    assert.match(good.out, /hé1x/);
    assert.match(good.out, /^b$/m);
    const bad = await run(node, ["-e", "process.exit(7)"], { what: "the game" });
    assert.deepEqual([bad.code, bad.why], [7, "the game ended with 7"]);
    const none = await run(join(work, "no such program"), [], { what: "the game" });
    assert.equal(none.code, null);
    assert.match(none.why, /^the game couldn't be started: .*ENOENT/);
    const read = await run(node, ["-e", "process.stdin.pipe(process.stdout)"], { input: "what it reads" });
    assert.equal(read.out, "what it reads");
    assert.equal(exitCode(-1073741819), "0xC0000005");
    assert.equal(exitCode(3221225477), "0xC0000005");
});

test("a program at its limit is ended with everything it started", concurrency, async () => {
    const numbers = join(work, "limit");
    const ended = await run(node, [tree, numbers, "2"], { what: "the tree", seconds: 8 });
    assert.deepEqual([ended.code, ended.late, ended.why], [null, true, "the tree didn't end in 8 seconds and was ended"]);
    await noneLeft(numbers);
});

test("so is one of Unreal's programs", concurrency, async () => {
    const numbers = join(work, "unreal"), log = join(work, "unreal.log");
    assert.notEqual(await runUnreal("the tree", node, [tree, numbers, "2"], log, 8), 0);
    await noneLeft(numbers);
});

test("a program that ends and leaves a helper with its output is over", concurrency, async () => {
    const numbers = join(work, "left");
    const ended = await run(node, [tree, numbers, "2", "leave"], { what: "the tree", seconds: 120 });
    assert.deepEqual([ended.code, ended.late, ended.why], [3, false, "the tree ended with 3"]);
    await noneLeft(numbers);
});

test("a program beside the test: what it says, and its end", concurrency, async () => {
    const numbers = join(work, "beside");
    const program = start(node, ["-e", "setTimeout(() => console.log('ready 12'), 200); setInterval(() => {}, 1000)"], { what: "the server" });
    await program.says(/ready \d+/);
    await program.says("ready");
    await assert.rejects(program.says("never", 0.2), /^Error: the server didn't say never in 0\.2 seconds\. It said:\nready 12$/);
    const early = assert.rejects(program.says("never"), /^Error: the server ended before it said never/);
    const ended = await program.stop();
    assert.deepEqual([ended.stopped, ended.why], [true, null]);
    await early;
    const group = start(node, [tree, numbers, "2"]);
    await allThree(numbers);
    await group.stop();
    await noneLeft(numbers);
});

test("nothing a test started outlives it, however it ends", concurrency, async () => {
    const numbers = join(work, "thrown");
    const script = `
        import { existsSync, readFileSync } from "node:fs";
        import { start, until } from ${JSON.stringify(pathToFileURL(join(import.meta.dirname, "test_program.mjs")).href)};
        const [, numbers] = process.argv;
        start(process.execPath, [${JSON.stringify(tree)}, numbers, "2"]);
        await until("three", () => existsSync(numbers) && readFileSync(numbers, "utf8").trim().split("\\n").length === 3);
        throw new Error("the test failed");`;
    const ended = await run(node, ["--input-type=module", "-e", script, numbers], { seconds: 120 });
    assert.match(ended.out, /the test failed/);
    assert.equal(ended.code, 1);
    await noneLeft(numbers);
});

test("a program that something else started is ended whole too", concurrency, async () => {
    const { spawn } = await import("node:child_process");
    const numbers = join(work, "other");
    const child = spawn(node, [tree, numbers, "2"], { stdio: "ignore", windowsHide: true });
    await allThree(numbers).finally(() => child.unref());
    assert.deepEqual(await endTree(child), []);
    await noneLeft(numbers);
});

test("output kept in a file", concurrency, async () => {
    const log = join(work, "kept.log");
    const program = start(node, ["-e", "console.log('to the file'); setInterval(() => {}, 1000)"], { log });
    await program.says("to the file");
    assert.match((await program.stop()).out, /to the file/);
    assert.match(readFileSync(log, "utf8"), /to the file/);
});

test("a .bat, with spaces in its name and its words", { ...concurrency, skip: process.platform !== "win32" && "Windows' own" }, async () => {
    const bat = join(work, "a b.bat");
    writeFileSync(bat, "@echo [%~1] [%~2]\r\n@exit /b 5\r\n");
    const ended = await run(bat, ["one two", "three"]);
    assert.deepEqual([ended.code, ended.out.trim()], [5, "[one two] [three]"]);
});

test("the machine's processes, and those a program started", concurrency, async () => {
    const all = await processes();
    const own = all.find((one) => one.pid === process.pid);
    assert.match(own.name, /node|MainThread/i);
    assert.ok(Math.abs(own.made - (Date.now() - process.uptime() * 1000)) < 5000, `made ${own.made}, now ${Date.now()}`);
    const made = (pid, parent, at) => ({ pid, parent, made: at, name: String(pid) });
    const some = [made(1, 0, 10), made(3, 2, 30), made(2, 1, 20), made(4, 1, 5), made(5, 9, 40), made(6, 8, 50)];
    const of = (known) => startedBy(known, some).map((one) => one.pid).sort();
    const known = new Map([[1, { made: 10, ended: Infinity }]]);
    assert.deepEqual(of(known), [2, 3], "4 is older than the program whose number is its parent's");
    assert.deepEqual(of(known), [], "each is found once");
    assert.deepEqual(of(new Map([[9, { made: 0, ended: 45 }]])), [5], "of one that ended at 45");
    assert.deepEqual(of(new Map([[8, { made: 0, ended: 45 }]])), [], "50 was made by whatever has the number now");
});

test("waiting until something holds", concurrency, async () => {
    let looks = 0;
    assert.equal(await until("the third look", async () => (++looks === 3 ? "third" : null), { every: 1 }), "third");
    await assert.rejects(until("a door", () => false, { seconds: 0.1, sees: () => "It's shut" }), /^Error: a door: not in 0\.1 seconds\. It's shut$/);
    await assert.rejects(until("a door", () => new Promise(() => {}), { seconds: 0.1 }), /^Error: a door: not in 0\.1 seconds$/, "a check that never answers");
    assert.equal(await until("a slow look", () => new Promise((done) => setTimeout(done, 500, "seen")), { seconds: 0.1 }), "seen",
        "a check that is asking as the limit is reached");
    await assert.rejects(until("a door", () => false, { wrong: () => "the house is gone" }), /^Error: a door: the house is gone$/);
    await assert.rejects(until("a door", () => { throw new Error("no wall"); }), /^Error: no wall$/);
});

test("ports that are free by TCP and by UDP", concurrency, async () => {
    const ports = await freePorts(8);
    assert.equal(new Set(ports).size, 8);
    for (const port of ports) {
        const tcp = createServer(), udp = createSocket("udp4");
        await new Promise((done, refused) => tcp.once("error", refused).listen(port, "127.0.0.1", done));
        await new Promise((done, refused) => udp.once("error", refused).bind(port, "127.0.0.1", done));
        await Promise.all([new Promise((done) => tcp.close(done)), new Promise((done) => udp.close(done))]);
    }
});

test("a server, and a folder's files", concurrency, async () => {
    const site = join(work, "site");
    mkdirSync(join(site, "in"), { recursive: true });
    writeFileSync(join(site, "index.html"), "<p>");
    writeFileSync(join(site, "in", "index.html"), "in");
    writeFileSync(join(site, "a b.wasm"), "wasm");
    writeFileSync(join(work, "site.txt"), "outside");
    const files = folder(site, { "x-test": "1" });
    const server = await serve(async (request, response, url) => {
        if (request.method === "POST") return response.end(await posted(request));
        if (url.pathname === "/hangs") return;
        files(request, response, url);
    });
    const get = async (path) => {
        const answer = await fetch(server.url + path);
        return [answer.status, await answer.text(), answer.headers.get("content-type")];
    };
    assert.deepEqual(await get("/?a=1"), [200, "<p>", "text/html; charset=utf-8"]);
    assert.deepEqual(await get("/in/"), [200, "in", "text/html; charset=utf-8"]);
    assert.deepEqual(await get("/a%20b.wasm"), [200, "wasm", "application/wasm"]);
    const rest = await fetch(server.url + "/a%20b.wasm", { headers: { range: "bytes=2-" } });
    assert.deepEqual([rest.status, await rest.text(), rest.headers.get("content-range")], [206, "sm", "bytes 2-3/4"]);
    assert.equal((await get("/none"))[0], 404);
    assert.equal((await get("/favicon.ico"))[0], 204);
    assert.equal((await get("/..%2Fsite.txt"))[0], 404);
    assert.equal((await fetch(server.url + "/")).headers.get("x-test"), "1");
    assert.equal(await (await fetch(server.url, { method: "POST", body: "posted é" })).text(), "posted é");
    const hangs = assert.rejects(fetch(server.url + "/hangs"));
    await until("the server is asked", () => new Promise((done) => server.server.getConnections((_, count) => done(count > 0))));
    await server.close();
    await hangs;
});
