// The fetch of an engine's own purr that Godot's extension and Unreal's native library have (platform/editor/get_purr.c):
// every case of C10_fetch_faults (tools/fetch_conformance.mjs), and what one fetch in C has of its own.
//
//   node platform/tests/get_purr.mjs <purr_get_tests>            the cases
//   node platform/tests/get_purr.mjs <purr_get_tests> --speed    how long a release's archive takes, beside curl and tar
import assert from "node:assert/strict";
import { existsSync, mkdirSync, mkdtempSync, readdirSync, readFileSync, rmSync, statSync, symlinkSync, writeFileSync } from "node:fs";
import { request } from "node:http";
import { connect } from "node:net";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { setTimeout as sleep } from "node:timers/promises";
import { createServer as createTls } from "node:tls";
import { currentHost, executableName, holdLock, makeDeterministicFiller, makeZip, startFetchFaultServer } from "../../tools/fetch_conformance.mjs";
import { run, serve, start, until } from "../../tools/test_program.mjs";
import { selfSigned } from "./relay_udp.mjs";

const program = resolve(process.argv[2]);
const temporary = mkdtempSync(join(tmpdir(), "purr-get-"));
const everything = {
    [`bin/${executableName()}`]: { data: makeDeterministicFiller(300000, 7), method: "store" },
    "share/none/": "", "share/empty.txt": "", "share/größe 猫.txt": "ü", "share/long.txt": "again ".repeat(50000),
    ...Object.fromEntries(Array.from({ length: 200 }, (_, i) => [`include/${i % 9}/deep/header_${i}.h`, `#define H${i} ${i * i}\n`.repeat(1 + (i % 40))])),
};
const server = await startFetchFaultServer({
    archives: {
        "everything.zip": makeZip(everything),
        "nopurr.zip": makeZip({ "share/readme.txt": "x" }),
        "notzip.zip": Buffer.from("not a zip, not at all, no"),
    },
});
let made = 0;

/** A machine of its own: a folder for purrs, whose name has letters no code page has together. */
function machine(under = temporary) {
    const root = join(under, `purrs of Zoë 猫 ${made++}`);
    mkdirSync(root, { recursive: true });
    return root;
}

/** What's in a folder for purrs, but for the lock's empty file, which stays except on Windows. */
const left = (root) => readdirSync(root).filter((name) => process.platform === "win32" || !name.endsWith(".lock"));

/** Asks for `name` by the route `at`, as a plugin of this release does. */
function fetch(at, { name = "good.zip", root = machine(), options = [], env = {}, release, base = server.baseUrl, hash } = {}) {
    const archive = server.archives[name] ?? server.archives["good.zip"];
    const file = join(temporary, `release-${made++}.json`);
    writeFileSync(file, release ?? JSON.stringify({
        source: "https://example.invalid/never/v{version}/{name}",
        archives: [{ host: currentHost(), name, bytes: archive.bytes, sha256: hash ?? archive.sha256 }],
    }));
    const noProxy = Object.fromEntries(Object.keys(process.env).filter((k) => /_proxy$/i.test(k) && !(k.toLowerCase() in env)).map((k) => [k, undefined]));
    const one = start(program, [file, ...options], {
        what: "the fetch", env: { ...noProxy, PURR_RELEASES: `${base}${at}/v{version}/{name}`, PURR_TOOLCHAINS: root, ...env },
    });
    const ended = one.ended.then(({ out }) => {
        // What the platform says on stderr comes first
        const [phase, got, command, url, ...words] = out.replace(/\r/g, "").replace(/^(purr: .*\n)+/, "").split("\n");
        return { phase, got: Number(got), command, url, words: words.join("\n").trim(), root, left: left(root) };
    });
    return Object.assign(ended, { stop: one.stop });
}

const asked = () => server.stats.requests.map((r) => `${r.path} ${r.range}`.trim());
const isPurr = (r) => {
    assert.equal(r.phase, "ready", r.words);
    assert.ok(existsSync(r.command), r.command);
    assert.equal(r.left.length, 1, `nothing is left beside it: ${r.left}`);
};
const refused = (r, ...said) => {
    assert.equal(r.phase, "failed");
    for (const words of said) assert.ok(r.words.includes(words), `${JSON.stringify(words)} in: ${r.words}`);
    for (const words of ["purr 0.0.1, which builds the game, couldn't be downloaded: ", `Press Play to try again. Or download ${r.url}`, "PURR_COMMAND"])
        assert.ok(r.words.includes(words), `${JSON.stringify(words)} in: ${r.words}`);
    assert.ok(!existsSync(r.command));
    assert.ok(!r.left.some((f) => f.endsWith(".unpacking") || f.endsWith(".lock")), `${r.left}`);
};

const cases = {
    async "through a redirect"() {
        const r = await fetch("/redirect");
        isPurr(r);
        const again = await fetch("/never", { root: r.root });
        isPurr(again);
        assert.equal(asked().length, 2, "one that's there is never asked for");
        if (process.platform !== "win32") assert.ok(statSync(r.command).mode & 0o100, "it can be run");
        assert.ok(readFileSync(join(r.command, "..", "purr"), "utf8").startsWith("#!/bin/sh"));
    },
    async "cut short, it goes on from there"() {
        isPurr(await fetch("/cut"));
        assert.match(asked()[1], /^\/cut\/.* bytes=[1-9]\d*-$/);
        assert.equal(asked().length, 2);
    },
    async "a server that's busy is asked until it answers"() {
        isPurr(await fetch("/flaky"));
        assert.equal(asked().length, 3);
    },
    async "always busy, it's asked 6 times, waiting longer"() {
        // A busy machine lengthens a wait, and not all of them: where both of the last two were, it's asked over. Waits
        // that went on doubling would be 480 ms or more every time
        const longest = [];
        do {
            server.reset();
            refused(await fetch("/busy"), "answered with HTTP 503 (asked 6 times)");
            const at = server.stats.requests.map((r) => r.timestamp), waits = at.slice(1).map((t, i) => t - at[i]);
            assert.equal(at.length, 6);
            // The program's first wait is 60 ms, for the 2 s of a real one: then 120 and 240
            for (const [i, least] of [60, 120, 240, 240, 240].entries()) assert.ok(waits[i] >= least - 5, `${waits} ms`);
            longest.push(Math.min(waits[3], waits[4]));
        } while (longest.at(-1) >= 480 && longest.length < 5);
        assert.ok(longest.at(-1) < 480, `never 8 times the first: ${longest} ms`);
    },
    async "another file than the one named is fetched once more, and refused"() {
        const r = await fetch("", { name: "bad-sha.zip", hash: server.archives["bad-sha.zip"].wrongSha256 });
        refused(r, "has the wrong SHA-256");
        assert.deepEqual([asked().length, r.left.length], [2, 0]);
    },
    async "a file that would land outside is refused"() {
        const r = await fetch("", { name: "zipslip.zip" });
        refused(r, "would land outside its folder (../outside.txt)");
        assert.ok(!existsSync(join(r.root, "outside.txt")));
    },
    async "a release that's gone is asked for once"() {
        refused(await fetch("", { name: "missing.zip" }), "isn't there (404)");
        assert.equal(asked().length, 1);
    },
    async "8 redirects are followed, a 9th isn't"() {
        isPurr(await fetch("/hops8"));
        assert.equal(asked().length, 9);
        server.reset();
        refused(await fetch("/hops9"), "redirects too many times");
        assert.equal(asked().length, 9);
    },
    async "the whole file where a part was asked for is taken from its start"() {
        isPurr(await fetch("/whole"));
        assert.equal(asked().length, 2);
    },
    async "another part than the one asked for is asked for again"() {
        isPurr(await fetch("/wrongpart"));
        assert.equal(asked().length, 3);
    },
    async "a server that can't go on from a byte is asked for the whole"() {
        isPurr(await fetch("/norange"));
        assert.equal(asked().length, 3);
        assert.ok(!asked()[2].includes("bytes="));
    },
    async "a file longer than the one named is refused, and none of it kept"() {
        const r = await fetch("/longer");
        refused(r, "is longer than the expected");
        assert.deepEqual([asked().length, r.left.length], [1, 0]);
    },
    async "a server that goes silent is asked again from there"() {
        isPurr(await fetch("/silent"));
        assert.match(asked()[1], / bytes=[1-9]\d*-$/);
    },
    async "a full disk is said at once"() {
        const r = await fetch("", { options: ["--lock-from", "100000"] });
        refused(r, "can't write ", ".part. Check that the disk has room and that you may write there");
        assert.equal(asked().length, 1);
    },
    async "...and while it's unpacked"() {
        refused(await fetch("", { name: "unwritable.zip" }), "can't write ", "Check that the disk has room");
        assert.equal(asked().length, 1);
    },
    async "each file of an archive is as it was"() {
        const r = await fetch("", { name: "everything.zip" });
        isPurr(r);
        for (const [name, was] of Object.entries(everything)) {
            if (name.endsWith("/")) continue; // A folder is made by the files in it, and purr has no empty one
            assert.ok(readFileSync(join(r.command, "..", "..", name)).equals(Buffer.from(was.data ?? was)), name);
        }
    },
    async "an archive that isn't purr's, or no archive"() {
        refused(await fetch("", { name: "nopurr.zip" }), `has no bin/${executableName()}, so it isn't purr for this system`);
        refused(await fetch("", { name: "notzip.zip" }), "is damaged (");
    },
    async "stopped, it keeps what came and goes on from there"() {
        const r = await fetch("/silent", { options: ["--stop-at", "1000"] });
        assert.equal(r.phase, "idle", r.words);
        assert.ok(r.left.some((f) => f.endsWith(".part")) && !r.left.some((f) => f.endsWith(".lock")), `${r.left}`);
        isPurr(await fetch("/silent", { root: r.root }));
        assert.match(asked()[1], / bytes=[1-9]\d*-$/);
    },
    async "begun again as it stops"() {
        isPurr(await fetch("/silent", { options: ["--stop-at", "1000", "--begin-again"] }));
        assert.equal(asked().length, 2);
    },
    async "two editors at once fetch it once"() {
        const root = machine();
        const both = await Promise.all([fetch("/silent", { root }), fetch("/silent", { root })]);
        for (const r of both) assert.equal(r.phase, "ready", r.words);
        assert.equal(asked().length, 2, "a half, and the rest");
        assert.equal(left(root).length, 1);
    },
    async "while another engine's has it, nothing is asked"() {
        const root = machine(), from = Date.now();
        const letGo = holdLock(join(root, `0.0.1-${server.archives["good.zip"].sha256.slice(0, 12)}.lock`));
        const waits = fetch("", { root });
        await sleep(600);
        letGo();
        isPurr(await waits);
        assert.equal(asked().length, 1);
        assert.ok(server.stats.requests[0].timestamp - from >= 600, "asked while another had it");
    },
    async "one that's killed leaves what it had to the next"() {
        const root = machine(), first = fetch("/silent", { root });
        await until("some of it is there", () => readdirSync(root).some((f) => f.endsWith(".part") && statSync(join(root, f)).size > 1000), { every: 5 });
        await first.stop();
        isPurr(await fetch("/silent", { root }));
        assert.match(asked()[1], / bytes=[1-9]\d*-$/);
    },
    async "into a folder past 260 letters"() {
        let deep = temporary;
        for (let i = 0; i < 6; i++) deep = join(deep, "purrs in a folder with a name of fifty letters " + i);
        isPurr(await fetch("", { root: machine(deep) }));
    },
    async "through the proxy the environment names"() {
        const passed = [];
        const proxy = await serve((req, res, url) => {
            passed.push(url.host);
            const on = request(server.baseUrl + url.pathname, { headers: { ...req.headers, host: url.host } }, (answer) => {
                res.writeHead(answer.statusCode, answer.headers);
                answer.pipe(res);
            });
            req.pipe(on);
        });
        const http_proxy = proxy.url;
        isPurr(await fetch("", { base: "http://releases.invalid", env: { http_proxy } }));
        assert.deepEqual(passed, ["releases.invalid"]);
        isPurr(await fetch("", { env: { http_proxy, no_proxy: "localhost,127.0.0.1" } }));
        assert.equal(passed.length, 1, "no_proxy's go there themselves");
        await proxy.close();
    },
    async "a server with no secure connection"() {
        refused(await fetch("", { base: server.baseUrl.replace("http:", "https:") }), "has no secure connection this system trusts");
        refused(await fetch("", { base: "ftp://127.0.0.1" }), "isn't an http or https address");
        refused(await fetch("", { base: "http://0.0.0.0:1" }), "can't reach http://0.0.0.0:1/");
    },
    // Linux has OpenSSL by a name with its version (platform/src/rtc/tls.c), so one system stands in for each: a folder of
    // its own libssl by one of the names and nothing that loads by the others, which the system looks in first
    async "OpenSSL by each name a Linux has it by, and none"() {
        if (process.platform !== "linux") return;
        const names = ["libssl.so.4", "libssl.so.3", "libssl.so.1.1"];
        const own = (await run("ldconfig", ["-p"], { env: { PATH: `${process.env.PATH}:/sbin:/usr/sbin` } })).out.split("\n")
            .map((line) => line.trim().match(/^(libssl\.so\.(?:4|3|1\.1)) \(.*(?:x86-64|AArch64).*\) => (\S+)$/)).find(Boolean)?.[2];
        assert.ok(own, "this test needs the system's OpenSSL (libssl)");
        const having = (name) => {
            const folder = join(temporary, `openssl-${made++}`);
            mkdirSync(folder);
            for (const other of names) other === name ? symlinkSync(own, join(folder, other)) : writeFileSync(join(folder, other), "no library");
            return folder;
        };
        const { key, cert } = selfSigned(2048, "localhost");
        const trusted = join(temporary, "trusted.pem");
        writeFileSync(trusted, cert);
        const secure = createTls({ key, cert }, (from) => {
            const to = connect(new URL(server.baseUrl).port, "127.0.0.1");
            for (const [end, other] of [[from, to], [to, from]]) end.on("error", () => other.destroy()).on("close", () => other.destroy());
            from.pipe(to).pipe(from);
        }).on("tlsClientError", () => {});
        await new Promise((done) => secure.listen(0, "127.0.0.1", done));
        const base = `https://localhost:${secure.address().port}`;
        for (const name of names) isPurr(await fetch("", { base, env: { SSL_CERT_FILE: trusted, LD_LIBRARY_PATH: having(name) } }));
        refused(await fetch("", { base, env: { SSL_CERT_FILE: join(temporary, "none.pem") } }), "has no secure connection this system trusts");
        const without = await fetch("", { base, env: { SSL_CERT_FILE: trusted, LD_LIBRARY_PATH: having("none of them") } });
        refused(without, "needs OpenSSL for its secure connection", "Install the system's openssl package");
        assert.ok(!without.words.includes("times)"), `there's nothing to ask again for: ${without.words}`);
        secure.close();
    },
    async "releases with no purr for it"() {
        const none = await fetch("/never", { release: '{"source":"https://example.invalid/","archives":[]}' });
        assert.deepEqual([none.phase, none.words], ["none", ""]);
        assert.equal((await fetch("/never", { release: "" })).phase, "none");
        const says = async (release, words) => {
            const r = await fetch("/never", { release });
            assert.equal(r.phase, "missing");
            assert.ok(r.words.includes(words) && r.words.includes("Editor Settings > Cheetah > Purr Path"), r.words);
        };
        await says("{ not json", "The addon's purr.json can't be read. Install the addon again");
        await says('{"archives":[{"host":"plan9-x64","name":"a.zip","bytes":1,"sha256":""}]}', `purr 0.0.1 has no release for this system (${currentHost()})`);
        await says(`{"archives":[{"host":"${currentHost()}","name":"../a.zip","bytes":1,"sha256":"${"ab".repeat(32)}"}]}`, "has an invalid archive for");
        assert.equal(asked().length, 0);
    },
};

/** A release's archive: purr's is some 4,300 files, most of them small, and a few that are nearly all of its bytes. */
async function speed() {
    const files = { [`bin/${executableName()}`]: makeDeterministicFiller(60 << 20) };
    const text = makeDeterministicFiller(4 << 20, 7).toString("hex");
    for (let i = 0; i < 4300; i++) files[`include/${i % 90}/header_${i}.h`] = text.slice(i * 900, i * 900 + 12000);
    const big = await startFetchFaultServer({ archives: { "good.zip": makeZip(files) } });
    const archive = big.archives["good.zip"];
    const release = JSON.stringify({ archives: [{ host: currentHost(), name: "good.zip", bytes: archive.bytes, sha256: archive.sha256 }] });
    const best = async (once) => {
        let least = Infinity;
        for (let i = 0; i < 3; i++) least = Math.min(least, await once());
        return Math.round(least);
    };
    const own = await best(async () => {
        const r = await fetch("", { base: big.baseUrl, release, options: ["--time"] });
        assert.equal(r.phase, "ready", r.words);
        rmSync(r.root, { recursive: true, force: true });
        return parseFloat(r.words);
    });
    const zip = join(temporary, "curl.zip"), into = join(temporary, "tar");
    const took = async (command, args) => {
        const { why, out, seconds } = await run(command, args);
        assert.equal(why, null, out);
        return seconds * 1000;
    };
    const curl = await best(() => took("curl", ["-s", "-f", "-o", zip, `${big.baseUrl}/v0.0.1/good.zip`]));
    console.log(`${Math.round(archive.bytes / 1e6)} MB in ${Object.keys(files).length} files: ${own} ms fetched, checked and unpacked; curl alone ${curl} ms`);
    if (process.platform === "win32") {
        const tar = join(process.env.SystemRoot, "System32", "tar.exe");
        const unpacked = await best(() => {
            rmSync(into, { recursive: true, force: true });
            mkdirSync(into);
            return took(tar, ["-xf", zip, "-C", into]);
        });
        console.log(`Windows's tar unpacks it in ${unpacked} ms`);
    }
    await big.close();
}

let failed = 0;
if (process.argv.includes("--speed")) await speed();
else {
    for (const [name, body] of Object.entries(cases)) {
        server.reset();
        try {
            await body();
            console.log(`ok   ${name}`);
        } catch (e) {
            failed++;
            console.log(`FAIL ${name}: ${e.message}\n     asked: ${asked().join(", ")}`);
        }
    }
    console.log(`PURR_CONFORMANCE ${JSON.stringify({ scenario: "C10_fetch_faults", frontend: "purr-get", pass: !failed })}`);
}
await server.close();
rmSync(temporary, { recursive: true, force: true });
process.exit(failed ? 1 : 0);
