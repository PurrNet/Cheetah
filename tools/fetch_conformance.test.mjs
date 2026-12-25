import test from 'node:test';
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { get as httpGet, request as httpRequest } from 'node:http';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { inflateRawSync } from 'node:zlib';
import {
    currentHost,
    executableName,
    makeStandardArchives,
    makeZip,
    sha256,
    startFetchFaultServer,
} from './fetch_conformance.mjs';

const HERE = dirname(fileURLToPath(import.meta.url));
const SERVER_SCRIPT = join(HERE, 'fetch_conformance.mjs');

/** Minimal zip central-directory inspector for validating makeZip output. */
function readZipEntries(buf) {
    let eocd = -1;
    for (let i = buf.length - 22; i >= Math.max(0, buf.length - 22 - 0xffff); i--) {
        if (buf.readUInt32LE(i) === 0x06054b50) {
            eocd = i;
            break;
        }
    }
    assert.ok(eocd >= 0, 'EOCD not found');
    const count = buf.readUInt16LE(eocd + 10);
    let at = buf.readUInt32LE(eocd + 16);
    const out = [];
    for (let i = 0; i < count; i++) {
        assert.equal(buf.readUInt32LE(at), 0x02014b50);
        const method = buf.readUInt16LE(at + 10);
        const compressed = buf.readUInt32LE(at + 20);
        const size = buf.readUInt32LE(at + 24);
        const nameLen = buf.readUInt16LE(at + 28);
        const extraLen = buf.readUInt16LE(at + 30);
        const commentLen = buf.readUInt16LE(at + 32);
        const mode = buf.readUInt32LE(at + 38) >>> 16;
        const offset = buf.readUInt32LE(at + 42);
        const name = buf.subarray(at + 46, at + 46 + nameLen).toString('utf8');

        assert.equal(buf.readUInt32LE(offset), 0x04034b50);
        const localNameLen = buf.readUInt16LE(offset + 26);
        const localExtraLen = buf.readUInt16LE(offset + 28);
        const dataStart = offset + 30 + localNameLen + localExtraLen;
        const raw = buf.subarray(dataStart, dataStart + compressed);
        const content = method === 0 ? raw : inflateRawSync(raw);
        assert.equal(content.length, size);
        out.push({ name, method, mode, size, content });
        at += 46 + nameLen + extraLen + commentLen;
    }
    return out;
}

/** Raw HTTP GET helper that captures truncated bodies even when the server destroys the socket mid-stream. */
function rawGet(url, headers = {}) {
    return new Promise((resolve, reject) => {
        const req = httpGet(url, { headers }, res => {
            const chunks = [];
            let finished = false;
            const done = (aborted) => {
                if (finished) return;
                finished = true;
                resolve({
                    status: res.statusCode ?? 0,
                    headers: res.headers,
                    body: Buffer.concat(chunks),
                    aborted,
                });
            };
            res.on('data', c => chunks.push(c));
            res.on('end', () => done(false));
            res.on('error', () => done(true));
            res.on('close', () => {
                if (!res.complete) done(true);
            });
        });
        req.on('error', err => reject(err));
    });
}

function rawPost(url) {
    return new Promise((resolve, reject) => {
        const req = httpRequest(url, { method: 'POST' }, res => {
            const chunks = [];
            res.on('data', c => chunks.push(c));
            res.on('end', () => resolve({ status: res.statusCode ?? 0, body: Buffer.concat(chunks).toString('utf8') }));
        });
        req.on('error', reject);
        req.end();
    });
}

test('makeZip supports stored, deflated, mixed modes, and un-sanitized zip-slip paths', () => {
    const zip = makeZip({
        'dir/': { data: '', method: 'store' },
        'stored.txt': { data: 'hello stored', method: 'store', mode: 0o100640 },
        'deflated.txt': { data: 'hello deflated '.repeat(40), method: 'deflate', mode: 0o100755 },
        '../escape.txt': { data: 'zip-slip payload', method: 'deflate' },
    });

    const entries = readZipEntries(zip);
    assert.equal(entries.length, 4);
    assert.equal(entries[0].name, 'dir/');
    assert.equal(entries[0].method, 0);
    assert.equal(entries[1].name, 'stored.txt');
    assert.equal(entries[1].method, 0);
    assert.equal(entries[1].mode, 0o100640);
    assert.equal(entries[1].content.toString('utf8'), 'hello stored');
    assert.equal(entries[2].name, 'deflated.txt');
    assert.equal(entries[2].method, 8);
    assert.equal(entries[2].mode, 0o100755);
    assert.equal(entries[2].content.toString('utf8'), 'hello deflated '.repeat(40));
    assert.equal(entries[3].name, '../escape.txt');
    assert.equal(entries[3].content.toString('utf8'), 'zip-slip payload');

    assert.match(currentHost(), /^(windows|macos|linux)-(x64|arm64)$/);
    assert.ok(executableName() === 'purr.exe' || executableName() === 'purr');

    const std = makeStandardArchives({ fillerBytes: 4096 });
    assert.notEqual(std.archives['good.zip'].sha256, std.archives['bad-sha.zip'].sha256);
    assert.equal(std.archives['good.zip'].bytes, std.archives['bad-sha.zip'].bytes);
});

test('startFetchFaultServer serves all C10_fetch_faults routes, Range resume, cut, flaky, and stats', async () => {
    const srv = await startFetchFaultServer({
        version: '2.0.0',
        fillerBytes: 32000,
        cutDelayMs: 25,
        flakyFailCount: 2,
    });
    try {
        const goodBuf = srv.archives['good.zip'].buffer;

        // 1. Direct /v<ver>/good.zip and Range partial content + 416
        const direct = await rawGet(`${srv.baseUrl}/v2.0.0/good.zip`);
        assert.equal(direct.status, 200);
        assert.equal(direct.aborted, false);
        assert.equal(sha256(direct.body), srv.archives['good.zip'].sha256);

        const partial = await rawGet(`${srv.baseUrl}/v2.0.0/good.zip`, { Range: 'bytes=1000-' });
        assert.equal(partial.status, 206);
        assert.equal(partial.headers['content-range'], `bytes 1000-${goodBuf.length - 1}/${goodBuf.length}`);
        assert.deepEqual(partial.body, goodBuf.subarray(1000));

        const badRange = await rawGet(`${srv.baseUrl}/v2.0.0/good.zip`, { Range: `bytes=${goodBuf.length + 50}-` });
        assert.equal(badRange.status, 416);

        // 2. Redirect route
        const redir = await rawGet(`${srv.baseUrl}/redirect/v2.0.0/good.zip`);
        assert.equal(redir.status, 302);
        assert.equal(redir.headers.location, '/files/good.zip');
        const target = await rawGet(`${srv.baseUrl}${redir.headers.location}`);
        assert.equal(target.status, 200);
        assert.deepEqual(target.body, goodBuf);

        // 3. Cut halfway -> Range resume reconstructs exact archive
        const cutFirst = await rawGet(`${srv.baseUrl}/cut/v2.0.0/good.zip`);
        assert.equal(cutFirst.status, 200);
        assert.equal(cutFirst.aborted, true);
        assert.ok(cutFirst.body.length > 0 && cutFirst.body.length < goodBuf.length);
        const cutRest = await rawGet(`${srv.baseUrl}/cut/v2.0.0/good.zip`, {
            Range: `bytes=${cutFirst.body.length}-`,
        });
        assert.equal(cutRest.status, 206);
        assert.equal(cutRest.aborted, false);
        assert.deepEqual(Buffer.concat([cutFirst.body, cutRest.body]), goodBuf);

        // 4. bad-sha.zip serves mismatched bytes
        const badSha = await rawGet(`${srv.baseUrl}/v2.0.0/bad-sha.zip`);
        assert.equal(badSha.status, 200);
        assert.equal(badSha.body.length, goodBuf.length);
        assert.notEqual(sha256(badSha.body), srv.archives['good.zip'].sha256);
        assert.notEqual(sha256(badSha.body), srv.archives['bad-sha.zip'].wrongSha256);

        // 5. zipslip.zip contains ../outside.txt traversal entry
        const zipslip = await rawGet(`${srv.baseUrl}/v2.0.0/zipslip.zip`);
        assert.equal(zipslip.status, 200);
        const slipEntries = readZipEntries(zipslip.body);
        assert.ok(slipEntries.some(e => e.name === '../outside.txt'));

        // 6. missing.zip returns 404
        const missing = await rawGet(`${srv.baseUrl}/v2.0.0/missing.zip`);
        assert.equal(missing.status, 404);

        // 7. flaky.zip fails first 2 requests with 503 then succeeds
        const f1 = await rawGet(`${srv.baseUrl}/v2.0.0/flaky.zip`);
        const f2 = await rawGet(`${srv.baseUrl}/v2.0.0/flaky.zip`);
        const f3 = await rawGet(`${srv.baseUrl}/v2.0.0/flaky.zip`);
        assert.equal(f1.status, 503);
        assert.equal(f2.status, 503);
        assert.equal(f3.status, 200);
        assert.deepEqual(f3.body, goodBuf);

        // 8. Stats object and /__stats endpoint match, and /__reset clears counters and fault state
        assert.equal(srv.stats.counts.redirects, 1);
        assert.equal(srv.stats.counts.cuts, 1);
        assert.equal(srv.stats.counts.ranges, 2);
        assert.equal(srv.stats.counts.retries5xx, 2);
        assert.equal(srv.stats.counts.notFound, 1);

        const httpStats = await rawGet(`${srv.baseUrl}/__stats`);
        assert.equal(httpStats.status, 200);
        const parsedStats = JSON.parse(httpStats.body.toString('utf8'));
        assert.equal(parsedStats.counts.total, srv.stats.counts.total);
        assert.equal(parsedStats.counts.retries5xx, 2);

        const resetRes = await rawPost(`${srv.baseUrl}/__reset`);
        assert.equal(resetRes.status, 200);
        assert.equal(srv.stats.requests.length, 0);
        assert.equal(srv.stats.counts.total, 0);

        // After reset, flaky.zip fails again from request 1
        const fAgain = await rawGet(`${srv.baseUrl}/v2.0.0/flaky.zip`);
        assert.equal(fAgain.status, 503);
    } finally {
        await srv.close();
    }
});

test('startFetchFaultServer supports cutGood + cutAfter directly on /v<ver>/good.zip and flakyCutAfter', async () => {
    const srv = await startFetchFaultServer({
        version: '3.0.0',
        fillerBytes: 16000,
        cutGood: true,
        cutAfter: 1024,
        cutDelayMs: 25,
        flakyFailCount: 1,
        flakyCutAfter: 512,
    });
    try {
        const goodBuf = srv.archives['good.zip'].buffer;

        const first = await rawGet(`${srv.baseUrl}/v3.0.0/good.zip`);
        assert.equal(first.status, 200);
        assert.equal(first.aborted, true);
        assert.equal(first.body.length, 1024);

        const second = await rawGet(`${srv.baseUrl}/v3.0.0/good.zip`, { Range: 'bytes=1024-' });
        assert.equal(second.status, 206);
        assert.deepEqual(Buffer.concat([first.body, second.body]), goodBuf);

        // flaky.zip: 503 first, then cuts at 512, then Range finishes
        const f1 = await rawGet(`${srv.baseUrl}/v3.0.0/flaky.zip`);
        assert.equal(f1.status, 503);
        const f2 = await rawGet(`${srv.baseUrl}/v3.0.0/flaky.zip`);
        assert.equal(f2.status, 200);
        assert.equal(f2.aborted, true);
        assert.equal(f2.body.length, 512);
        const f3 = await rawGet(`${srv.baseUrl}/v3.0.0/flaky.zip`, { Range: 'bytes=512-' });
        assert.equal(f3.status, 206);
        assert.deepEqual(Buffer.concat([f2.body, f3.body]), goodBuf);
    } finally {
        await srv.close();
    }
});

test('CLI --serve mode prints READY <port> <json>, serves routes, and exits cleanly on /__shutdown', async () => {
    const spec = JSON.stringify({ version: '1.2.3', fillerBytes: 8000, flakyFailCount: 1 });
    const child = spawn(process.execPath, [SERVER_SCRIPT, '--serve', '--port', '0', '--spec', spec], {
        stdio: ['ignore', 'pipe', 'pipe'],
    });

    let stderr = '';
    child.stderr.on('data', chunk => { stderr += chunk.toString('utf8'); });

    try {
        const readyLine = await new Promise((resolve, reject) => {
            let buf = '';
            const timer = setTimeout(() => reject(new Error(`timed out waiting for READY; stderr=${stderr}`)), 10000);
            child.stdout.on('data', chunk => {
                buf += chunk.toString('utf8');
                const nl = buf.indexOf('\n');
                if (nl >= 0) {
                    clearTimeout(timer);
                    resolve(buf.slice(0, nl).trim());
                }
            });
            child.once('exit', code => {
                clearTimeout(timer);
                reject(new Error(`child exited early (${code}); stderr=${stderr}`));
            });
        });

        assert.ok(readyLine.startsWith('READY '), `unexpected ready line: ${readyLine}`);
        const firstSpace = readyLine.indexOf(' ');
        const secondSpace = readyLine.indexOf(' ', firstSpace + 1);
        const port = Number(readyLine.slice(firstSpace + 1, secondSpace));
        const info = JSON.parse(readyLine.slice(secondSpace + 1));

        assert.ok(Number.isInteger(port) && port > 0);
        assert.equal(info.port, port);
        assert.equal(info.version, '1.2.3');
        assert.equal(info.baseUrl, `http://127.0.0.1:${port}`);
        assert.equal(info.routes.good, '/v1.2.3/good.zip');
        assert.equal(info.routes.missing, '/v1.2.3/missing.zip');
        assert.ok(info.archives['good.zip'].bytes > 0);
        assert.match(info.archives['good.zip'].sha256, /^[0-9a-f]{64}$/);

        const goodRes = await rawGet(`${info.baseUrl}${info.routes.good}`);
        assert.equal(goodRes.status, 200);
        assert.equal(sha256(goodRes.body), info.archives['good.zip'].sha256);

        const missingRes = await rawGet(`${info.baseUrl}${info.routes.missing}`);
        assert.equal(missingRes.status, 404);

        const flaky1 = await rawGet(`${info.baseUrl}${info.routes.flaky}`);
        const flaky2 = await rawGet(`${info.baseUrl}${info.routes.flaky}`);
        assert.equal(flaky1.status, 503);
        assert.equal(flaky2.status, 200);

        const statsRes = await rawGet(`${info.baseUrl}${info.routes.stats}`);
        const stats = JSON.parse(statsRes.body.toString('utf8'));
        assert.equal(stats.counts.ok200, 2);
        assert.equal(stats.counts.notFound, 1);
        assert.equal(stats.counts.retries5xx, 1);

        const shutdownRes = await rawPost(`${info.baseUrl}${info.routes.shutdown}`);
        assert.equal(shutdownRes.status, 200);

        const exitCode = await new Promise((resolve, reject) => {
            const timer = setTimeout(() => reject(new Error('child did not exit after /__shutdown')), 5000);
            child.once('exit', code => {
                clearTimeout(timer);
                resolve(code);
            });
        });
        assert.equal(exitCode, 0, stderr);
    } finally {
        if (child.exitCode === null) child.kill('SIGTERM');
    }
});

test('a test puts its own archives at its own paths: a file, a redirect, one cut short and one that fails first', async () => {
    const srv = await startFetchFaultServer({ fillerBytes: 100 });
    const put = (path, body, more = '') =>
        fetch(`${srv.baseUrl}/__put?path=${encodeURIComponent(path)}${more}`, { method: 'PUT', body });
    try {
        const mine = Buffer.from('0123456789');
        await put('/get/mine.zip?of=1', mine);
        const asked = await rawGet(`${srv.baseUrl}/get/mine.zip?of=1`);
        assert.deepEqual([asked.status, asked.body], [200, mine]);
        assert.equal((await rawGet(`${srv.baseUrl}/get/mine.zip?of=2`)).status, 404);

        await put('/v1/mine.zip', undefined, `&to=${encodeURIComponent('/files/case/mine.zip')}`);
        const sent = await rawGet(`${srv.baseUrl}/v1/mine.zip`);
        assert.deepEqual([sent.status, sent.headers.location], [302, '/files/case/mine.zip']);

        await put('/files/case/mine.zip', mine, '&cut=4&fail=2');
        const url = `${srv.baseUrl}/files/case/mine.zip`;
        assert.deepEqual([(await rawGet(url)).status, (await rawGet(url)).status], [503, 503]);
        const cut = await rawGet(url);
        assert.deepEqual([cut.aborted, cut.body.toString()], [true, '0123']);
        assert.equal((await rawGet(url, { Range: 'bytes=4-' })).body.toString(), '456789');
        assert.deepEqual((await rawGet(url)).body, mine);

        assert.equal(srv.stats.requests.length, 8, 'what was put is not counted as asked');
        await rawGet(`${srv.baseUrl}/__reset`);
        assert.equal((await rawGet(url)).status, 404);
    } finally {
        await srv.close();
    }
});
