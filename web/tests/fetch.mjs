// @purrnet/vite's own purr, fetched: against the shared C10_fetch_faults server on
// 127.0.0.1 (tools/fetch_conformance.mjs, PURR_RELEASES), into a temporary folder (PURR_TOOLCHAINS), from release
// files the test writes (useRelease). No browser and no purr: the archives are zips built by fetch_conformance.mjs.
//
//   node web/tests/fetch.mjs        (after `npm run build` in web/; web/tests/run.mjs runs it)
import assert from 'node:assert/strict';
import fsPromises from 'node:fs/promises';
import { syncBuiltinESMExports } from 'node:module';
import { spawn } from 'node:child_process';
import { existsSync, mkdirSync, mkdtempSync, readdirSync, readFileSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { setTimeout as sleep } from 'node:timers/promises';
import { fileURLToPath } from 'node:url';
import {
    currentHost,
    executableName,
    holdLock,
    sha256,
    startFetchFaultServer,
} from '../../tools/fetch_conformance.mjs';

// Another program's fetch, which the tests of two at once start: node fetch.mjs --fetch <release file> <version> <root>
if (process.argv[2] === '--fetch') {
    const { findPurr, useRelease } = await import(new URL('../packages/vite/dist/toolchain.js', import.meta.url).href);
    const [file, version, root] = process.argv.slice(3);
    useRelease(file, version, 20, 500);
    console.log(await findPurr(undefined, root));
    process.exit(0);
}

const { toolKey } = await import(new URL('../packages/vite/dist/cache.js', import.meta.url).href);
const { findPurr, useRelease, webCommandError } = await import(new URL('../packages/vite/dist/toolchain.js', import.meta.url).href);

const host = currentHost();
const executable = executableName();
const server = await startFetchFaultServer({ cutDelayMs: 50, flakyFailCount: 2 });
const good = server.archives['good.zip'].buffer;
const badSha = server.archives['bad-sha.zip'].buffer;
const zipslip = server.archives['zipslip.zip'].buffer;

const temporary = mkdtempSync(join(tmpdir(), 'purr-vite-fetch-'));
const toolchains = join(temporary, 'toolchains');
process.env.PURR_TOOLCHAINS = toolchains;
delete process.env.PURR_COMMAND;
delete process.env.PURR;
const root = join(temporary, 'project');

const asked = () => server.stats.requests.map(r => `${r.url} ${r.range}`.trim());

/** Writes a release naming `archives`, fetched from /<route>/v<version>/<name> (or /v<version>/<name>). */
function release(version, route, archives, { waitMs = 20, silenceMs } = {}) {
    process.env.PURR_RELEASES = route
        ? `${server.baseUrl}/${route}/v{version}/{name}`
        : `${server.baseUrl}/v{version}/{name}`;
    const file = join(temporary, `purr-${version}.json`);
    writeFileSync(file, JSON.stringify({ source: 'https://purrnet.dev/install/simulation/v{version}/{name}', archives }));
    useRelease(file, version, waitMs, silenceMs);
}
const archive = (bytes, name = 'good.zip', hash = sha256(bytes)) => ({ host, name, bytes: bytes.length, sha256: hash });
const leftovers = (prefix = '') => existsSync(toolchains)
    ? readdirSync(toolchains).filter(name => name.startsWith(prefix) && (name.endsWith('.part') || name.endsWith('.unpacking'))) : [];
async function refusal(promise) {
    try {
        await promise;
    } catch (e) {
        return e.message;
    }
    assert.fail('it was expected to be refused');
}

let passed = 0;
async function test(name, body) {
    server.reset();
    try {
        await body();
        passed++;
        console.log(`ok - ${name}`);
    } catch (e) {
        console.log(`FAILED - ${name}\n${e.stack ?? e}`);
        process.exitCode = 1;
    }
}

try {
    await test('a local web runtime replacement invalidates the build even with the same compiler', async () => {
        const bin = join(temporary, 'local', 'bin');
        const lib = join(temporary, 'local', 'lib', 'web');
        mkdirSync(bin, { recursive: true });
        mkdirSync(lib, { recursive: true });
        const command = join(bin, executable);
        writeFileSync(command, 'compiler');
        const key = () => toolKey(command, ['web', '--distribution']);
        const file = join(lib, 'libpurr_platform.a');
        writeFileSync(file, 'runtime');
        const first = key();
        assert.equal(key(), first);
        writeFileSync(file, 'changed runtime');
        assert.notEqual(key(), first);
    });
    await test('the package\'s purr is fetched through a redirect, unpacked and found, and found again with nothing asked', async () => {
        release('1.0.1', 'redirect', [archive(good, 'good.zip')]);
        // Two builds that ask at once wait for one fetch
        const [command, again] = await Promise.all([findPurr(undefined, root), findPurr(undefined, root)]);
        const folder = join(toolchains, `1.0.1-${sha256(good).slice(0, 12)}`);
        assert.equal(command, join(folder, 'bin', executable));
        assert.equal(again, command);
        assert.ok(existsSync(command));
        assert.ok(existsSync(join(folder, 'include', 'purr.h')));
        assert.deepEqual(asked(), ['/redirect/v1.0.1/good.zip', '/files/good.zip']);
        assert.equal(server.stats.counts.redirects, 1);
        assert.deepEqual(leftovers(), []);
        server.reset();
        assert.equal(await findPurr(undefined, root), command);
        assert.deepEqual(asked(), []);
    });

    await test('a fetch cut halfway goes on with Range from where it stopped', async () => {
        release('1.0.2', 'cut', [archive(good, 'good.zip')]);
        const command = await findPurr(undefined, root);
        assert.ok(existsSync(command));
        const seen = asked();
        assert.equal(seen.length, 2, seen.join(', '));
        assert.equal(seen[0], '/cut/v1.0.2/good.zip');
        assert.match(seen[1], /^\/cut\/v1\.0\.2\/good\.zip bytes=(\d+)-$/);
        assert.ok(Number(/bytes=(\d+)-/.exec(seen[1])[1]) > 0);
        assert.equal(server.stats.counts.cuts, 1);
        assert.equal(server.stats.counts.ranges, 1);
        assert.deepEqual(leftovers(), []);
    });

    await test('an archive that isn\'t the one named is fetched twice, then refused, and nothing is unpacked', async () => {
        release('1.0.3', 'redirect', [archive(badSha, 'bad-sha.zip', 'ab'.repeat(32))]);
        const said = await refusal(findPurr(undefined, root));
        assert.match(said, /^purr: purr 1\.0\.3, which builds the game, couldn't be downloaded: .*bad-sha\.zip has the wrong SHA-256, [0-9a-f]{64} instead of (ab){32}\. The next build tries again/);
        assert.match(said, /set another purr in purr\(\{ purr \}\) in vite\.config or the environment variable PURR_COMMAND\.$/);
        assert.deepEqual(asked(), [
            '/redirect/v1.0.3/bad-sha.zip',
            '/files/bad-sha.zip',
            '/redirect/v1.0.3/bad-sha.zip',
            '/files/bad-sha.zip',
        ]);
        assert.ok(!existsSync(join(toolchains, '1.0.3-abababababab')));
        assert.deepEqual(leftovers(), []);
    });

    await test('an archive with a file outside its folder is refused', async () => {
        release('1.0.4', '', [archive(zipslip, 'zipslip.zip')]);
        const said = await refusal(findPurr(undefined, root));
        assert.match(said, /zipslip\.zip has a file that would land outside its folder \(\.\.\/outside\.txt\)\. The next build tries again/);
        assert.ok(!existsSync(join(toolchains, 'outside.txt')));
        assert.ok(!existsSync(join(toolchains, `1.0.4-${sha256(zipslip).slice(0, 12)}`)));
        assert.deepEqual(leftovers().filter(name => name.endsWith('.unpacking')), []);
    });

    await test('a file the source hasn\'t is said at once, with what to do', async () => {
        release('1.0.5', '', [archive(good, 'missing.zip')]);
        const said = await refusal(findPurr(undefined, root));
        const url = `${server.baseUrl}/v1.0.5/missing.zip`;
        const folder = join(toolchains, `1.0.5-${sha256(good).slice(0, 12)}`);
        assert.equal(said, `purr: purr 1.0.5, which builds the game, couldn't be downloaded: ${url} isn't there (404), ` +
            'so that release may have been removed. The next build tries again (a dev server start, a save or vite build). ' +
            `Or download ${url}, unpack it as the folder ${folder}, or set another purr in purr({ purr }) in vite.config or ` +
            'the environment variable PURR_COMMAND.');
        assert.deepEqual(asked(), ['/v1.0.5/missing.zip']);
        assert.equal(server.stats.counts.notFound, 1);
    });

    await test('a flaky source returning 503 retries and succeeds', async () => {
        release('1.0.6', '', [archive(good, 'flaky.zip')]);
        const command = await findPurr(undefined, root);
        assert.ok(existsSync(command));
        assert.equal(server.stats.counts.retries5xx, 2);
        assert.equal(server.stats.counts.ok200, 1);
        assert.deepEqual(leftovers('1.0.6-'), []);
    });

    // The cases engines had drifted apart on (tools/fetch_conformance.mjs)
    await test('a disk with no room is said at once, with what to do', async () => {
        release('1.0.10', '', [archive(good, 'good.zip')]);
        const real = fsPromises.open;
        fsPromises.open = async (...args) => {
            const file = await real(...args);
            if (!String(args[0]).endsWith('.part')) return file;
            let had = 0;
            for (const name of ['write', 'writeFile']) {
                const write = file[name].bind(file);
                file[name] = async chunk => {
                    if ((had += chunk.length) > 100000) throw Object.assign(new Error('ENOSPC: no space left on device, write'), { code: 'ENOSPC' });
                    return write(chunk);
                };
            }
            return file;
        };
        syncBuiltinESMExports();
        let said;
        try {
            said = await refusal(findPurr(undefined, root));
        } finally {
            fsPromises.open = real;
            syncBuiltinESMExports();
        }
        assert.match(said, /can't write .*\.part\. Check that the disk has room and that you may write there/);
        assert.equal(asked().length, 1);
        rmSync(toolchains, { recursive: true, force: true });
    });

    await test('...and while it\'s unpacked', async () => {
        const long = 'a'.repeat(300); // No file system has a name so long: writing it fails as on a full disk
        const zip = server.archives['unwritable.zip'].buffer;
        release('1.0.11', '', [archive(zip, 'unwritable.zip')]);
        assert.match(await refusal(findPurr(undefined, root)), new RegExp(`can't write .*${long}\\. Check that the disk has room`));
    });

    await test('8 redirects are followed, a 9th isn\'t', async () => {
        release('1.0.12', 'hops8', [archive(good, 'good.zip')]);
        assert.ok(existsSync(await findPurr(undefined, root)));
        assert.equal(asked().length, 9);
        server.reset();
        release('1.0.13', 'hops9', [archive(good, 'good.zip')]);
        assert.match(await refusal(findPurr(undefined, root)), /redirects too many times/);
        assert.equal(asked().length, 9);
    });

    for (const [version, route, asks, what] of [['1.0.14', 'whole', 2, 'the whole file where a part was asked for is taken from its start'],
        ['1.0.15', 'wrongpart', 3, 'another part than the one asked for is asked for again'],
        ['1.0.16', 'norange', 3, 'a server that can\'t go on from a byte is asked for the whole'],
        ['1.0.17', 'silent', 2, 'a server that goes silent is asked again from there']]) {
        await test(what, async () => {
            release(version, route, [archive(good, 'good.zip')], { silenceMs: 500 });
            assert.ok(existsSync(await findPurr(undefined, root)));
            assert.equal(asked().length, asks, asked().join(', '));
            assert.deepEqual(leftovers(version), []);
        });
    }

    // Two programs: a dev server and a `vite build`, two projects, or this and another engine's editor
    const program = (version, project) => {
        const child = spawn(process.execPath, [fileURLToPath(import.meta.url), '--fetch', join(temporary, `purr-${version}.json`), version,
            join(temporary, project)], { stdio: ['ignore', 'pipe', 'inherit'], windowsHide: true });
        let said = '';
        child.stdout.on('data', data => (said += data));
        return { child, ended: new Promise(done => child.on('close', code => done([code, said.trim()]))) };
    };
    const until = async (what, seen) => {
        for (const from = Date.now(); !seen(); await sleep(5)) assert.ok(Date.now() - from < 20000, `waited 20 s for ${what}`);
    };

    await test('two projects at once fetch it once', async () => {
        release('1.0.21', 'silent', [archive(good, 'good.zip')]);
        const command = join(toolchains, `1.0.21-${sha256(good).slice(0, 12)}`, 'bin', executable);
        const both = [program('1.0.21', 'one'), program('1.0.21', 'another')];
        for (const { ended } of both) assert.deepEqual(await ended, [0, command]);
        assert.equal(asked().length, 2, `a half, and the rest: ${asked()}`);
        assert.deepEqual(leftovers('1.0.21'), []);
    });

    await test('one that\'s killed leaves what it had to the next, whichever project\'s that is', async () => {
        release('1.0.22', 'silent', [archive(good, 'good.zip')], { silenceMs: 500 });
        const { child, ended } = program('1.0.22', 'one');
        const part = join(toolchains, `1.0.22-${sha256(good).slice(0, 12)}.part`);
        await until('some of it', () => existsSync(part) && statSync(part).size > 1000);
        child.kill('SIGKILL');
        await ended;
        assert.ok(existsSync(await findPurr(undefined, root)));
        assert.match(asked()[1], / bytes=[1-9]\d*-$/);
        assert.deepEqual(leftovers('1.0.22'), []);
    });

    await test('while another engine\'s fetch has it, nothing is asked', async () => {
        release('1.0.23', '', [archive(good, 'good.zip')]);
        const folder = join(toolchains, `1.0.23-${sha256(good).slice(0, 12)}`);
        const letGo = holdLock(`${folder}.lock`), from = Date.now();
        const found = findPurr(undefined, root);
        await sleep(600);
        letGo();
        assert.ok(existsSync(await found));
        assert.equal(asked().length, 1);
        assert.ok(server.stats.requests[0].timestamp - from >= 600, 'asked while another had it');
    });

    await test('a file longer than the one named is refused, and none of it kept', async () => {
        release('1.0.18', 'longer', [archive(good, 'good.zip')]);
        assert.match(await refusal(findPurr(undefined, root)), /is longer than the expected \d+ bytes/);
        assert.equal(asked().length, 1);
        assert.deepEqual(leftovers('1.0.18'), []);
    });

    await test('always busy, it\'s asked 6 times, waiting 2, 4, 8, 8 and 8 s for a real one', async () => {
        release('1.0.19', 'busy', [archive(good, 'good.zip')], { waitMs: 100 });
        assert.match(await refusal(findPurr(undefined, root)), /answered with HTTP 503 \(asked 6 times\)/);
        const at = server.stats.requests.map(r => r.timestamp), waits = at.slice(1).map((t, i) => t - at[i]);
        assert.equal(at.length, 6);
        for (const [i, least] of [100, 200, 400, 400, 400].entries()) assert.ok(waits[i] >= least - 5, `${waits} ms`);
        // A busy machine lengthens a wait, and not all of them
        assert.ok(Math.min(waits[3], waits[4]) < 800, `never 8 times the first: ${waits} ms`);
    });

    await test('a purr of another version, named in its place, is refused', async () => {
        const other = join(temporary, process.platform === 'win32' ? 'other.cmd' : 'other');
        writeFileSync(other, process.platform === 'win32'
            ? '@if "%1 %2"=="--for 2.0.0" (echo purr 2.0.0& exit /b 0) else (echo purr 2.0.0& exit /b 1)\r\n'
            : '#!/bin/sh\necho purr 2.0.0\n[ "$1 $2" = "--for 2.0.0" ]\n', { mode: 0o755 });
        release('1.0.20', 'never', [archive(good, 'good.zip')]);
        process.env.PURR = other;
        try {
            assert.equal(await refusal(findPurr(undefined, root)), `purr: The environment variable PURR names ${other} (purr 2.0.0), but ` +
                '@purrnet/vite needs purr 1.0.20. Set a purr 1.0.20 there, or clear it to use @purrnet/vite\'s own.');
            // The environment's comes before vite.config's: it's one run's
            assert.match(await refusal(findPurr(process.execPath, root)), /^purr: The environment variable PURR names /);
            process.env.PURR = `${other}-gone`;
            assert.equal(await refusal(findPurr(process.execPath, root)), `purr: The environment variable PURR names ${other}-gone, which isn't there. Set the path of ` +
                'a purr\'s bin/purr there, or clear it to use @purrnet/vite\'s own.');
            process.env.PURR = other;
            // And one build's own (purr-server --purr) before both
            assert.match(await refusal(findPurr(process.execPath, root, other)), /^purr: --purr, or buildDedicatedServer\(\{ purr \}\), names .* \(purr 2\.0\.0\), but/);
            delete process.env.PURR;
            assert.match(await refusal(findPurr(other, root)), /^purr: purr\(\{ purr \}\) in vite\.config names .* \(purr 2\.0\.0\), but/);
            release('2.0.0', 'never', [archive(good, 'good.zip')]);
            assert.equal(await findPurr(other, root), other);
        } finally {
            delete process.env.PURR;
        }
        assert.deepEqual(asked(), []);
    });

    await test('a system the purr wasn\'t released for is told so, and nothing is asked', async () => {
        release('1.0.7', 'redirect', [{ ...archive(good, 'good.zip'), host: 'plan9-x64' }]);
        const said = await refusal(findPurr(undefined, root));
        assert.equal(said, `purr: purr 1.0.7 has no release for this system (${host}). Build purr from source and set its ` +
            'path in purr({ purr }) in vite.config or the environment variable PURR_COMMAND.');
        assert.deepEqual(asked(), []);
    });

    await test('a checkout\'s package names no purr and fetches nothing', async () => {
        useRelease(fileURLToPath(new URL('../packages/vite/purr.json', import.meta.url)), '1.0.8');
        assert.deepEqual(JSON.parse(readFileSync(new URL('../packages/vite/purr.json', import.meta.url), 'utf8')).archives, []);
        const path = process.env.PATH;
        try {
            process.env.PATH = temporary;
            const old = join(temporary, executable);
            writeFileSync(old, '');
            const selected = await findPurr(undefined, root);
            assert.equal(selected, old);
            const output = "purr: unknown command 'web'\r\n  = note: see purr help\r\n";
            const message = webCommandError(selected, output);
            assert.ok(message.includes(old) && message.includes('PURR_COMMAND') && message.includes(output.trim()), message);
            assert.equal(webCommandError(selected, "game.purr:1: error: unknown command 'web'"), null);
            process.env.PURR_COMMAND = process.execPath;
            assert.equal(await findPurr(undefined, root), process.execPath);
        } finally {
            delete process.env.PURR_COMMAND;
            if (path === undefined) delete process.env.PATH;
            else process.env.PATH = path;
        }
        assert.deepEqual(asked(), []);
    });
} finally {
    await server.close();
    rmSync(temporary, { recursive: true, force: true });
}
console.log(`${passed} passed${process.exitCode ? ', some FAILED' : ''}`);
console.log(`PURR_CONFORMANCE ${JSON.stringify({ scenario: 'C10_fetch_faults', frontend: 'web', pass: !process.exitCode })}`);
