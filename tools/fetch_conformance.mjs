#!/usr/bin/env node
// Shared purr-fetch fault-injection conformance server & zip builder for C10_fetch_faults.
// Zero external dependencies.
//
// Programmatic API:
//   import { makeZip, makeStandardArchives, startFetchFaultServer, sha256, currentHost, executableName, holdLock } from './fetch_conformance.mjs';
//
// CLI mode (for non-Node frontends: Godot, Unity, Unreal, ...):
//   node tools/fetch_conformance.mjs --serve [--port 0] [--version 0.0.1] [--spec <json-or-file>]
//   Prints one line on stdout when ready:
//     READY <port> <json>

import { spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { closeSync, constants, existsSync, mkdirSync, openSync, readFileSync } from 'node:fs';
import { createServer } from 'node:http';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { crc32, deflateRawSync } from 'node:zlib';

export function sha256(bytes) {
    return createHash('sha256').update(bytes).digest('hex');
}

export function currentHost(platform = process.platform, arch = process.arch) {
    const system = platform === 'win32' ? 'windows' : platform === 'darwin' ? 'macos' : 'linux';
    const cpu = arch === 'arm64' ? 'arm64' : 'x64';
    return `${system}-${cpu}`;
}

export function executableName(platform = process.platform) {
    return platform === 'win32' ? 'purr.exe' : 'purr';
}

/**
 * Takes `<purr's folder>.lock` as another engine's fetch does, and
 * answers what lets it go. On Windows the file is open, shared with nobody, and gone as it's closed; elsewhere it's under
 * flock(2), and stays.
 */
export function holdLock(path) {
    mkdirSync(dirname(path), { recursive: true });
    const { O_RDWR, O_CREAT, O_NONBLOCK } = constants;
    const EXCLUSIVE = { win32: 0x10000000 | 0x40, darwin: 0x20 | O_NONBLOCK }[process.platform] ?? 0;
    const file = openSync(path, O_RDWR | O_CREAT | EXCLUSIVE, 0o666);
    if (process.platform === 'linux' && spawnSync('flock', ['-n', '3'], { stdio: ['ignore', 'ignore', 'ignore', file] }).status !== 0) {
        throw new Error(`${path} is another program's`);
    }
    return () => closeSync(file);
}

/**
 * Deterministic incompressible bytes (xorshift32), so deflated test zips remain large enough
 * for mid-stream cut / Range resume tests while keeping hashes repeatable across runs.
 */
export function makeDeterministicFiller(byteCount = 100000, seed = 0x50555252) {
    const out = Buffer.allocUnsafe(byteCount);
    let state = (seed >>> 0) || 1;
    for (let i = 0; i < byteCount; i++) {
        state ^= (state << 13) >>> 0;
        state ^= state >>> 17;
        state ^= (state << 5) >>> 0;
        out[i] = state & 0xff;
    }
    return out;
}

function resolveMethod(method) {
    if (method === 0 || method === 'store' || method === 'stored') return 0;
    if (method === 8 || method === 'deflate' || method === 'deflated' || method === undefined) return 8;
    throw new Error(`makeZip: unsupported compression method '${method}' (expected 'store'|0 or 'deflate'|8)`);
}

function normalizeZipEntries(files) {
    if (Array.isArray(files)) {
        return files.map(entry => ({
            name: String(entry.name),
            data: entry.data ?? '',
            method: entry.method,
            mode: entry.mode,
        }));
    }
    return Object.entries(files).map(([name, value]) => {
        if (value && typeof value === 'object' && !Buffer.isBuffer(value) && !(value instanceof Uint8Array)) {
            return {
                name,
                data: value.data ?? '',
                method: value.method,
                mode: value.mode,
            };
        }
        return { name, data: value ?? '', method: undefined, mode: undefined };
    });
}

/**
 * Builds a ZIP archive supporting both stored (method 0) and deflated (method 8) entries.
 * Entry paths are written verbatim without sanitization so callers can construct malicious
 * zip-slip paths such as `../escape.txt` or `../outside.txt`.
 */
export function makeZip(files, options = {}) {
    const defaultMethod = resolveMethod(options.method);
    const entries = normalizeZipEntries(files);
    const locals = [];
    const central = [];
    let offset = 0;

    for (const item of entries) {
        const data = Buffer.isBuffer(item.data)
            ? item.data
            : item.data instanceof Uint8Array
                ? Buffer.from(item.data.buffer, item.data.byteOffset, item.data.byteLength)
                : Buffer.from(String(item.data), 'utf8');
        const method = item.method === undefined ? defaultMethod : resolveMethod(item.method);
        const packed = method === 0 ? data : deflateRawSync(data);
        const checksum = crc32(data) >>> 0;
        const nameBytes = Buffer.from(item.name, 'utf8');
        const isDir = item.name.endsWith('/');
        const unixMode = item.mode ?? (isDir ? 0o040755 : 0o100644);

        const local = Buffer.alloc(30);
        local.writeUInt32LE(0x04034b50, 0);
        local.writeUInt16LE(20, 4);
        local.writeUInt16LE(0x0800, 6);
        local.writeUInt16LE(method, 8);
        local.writeUInt32LE(checksum, 14);
        local.writeUInt32LE(packed.length, 18);
        local.writeUInt32LE(data.length, 22);
        local.writeUInt16LE(nameBytes.length, 26);

        const entry = Buffer.alloc(46);
        entry.writeUInt32LE(0x02014b50, 0);
        entry.writeUInt16LE((3 << 8) | 20, 4); // Unix external attributes
        entry.writeUInt16LE(20, 6);
        entry.writeUInt16LE(0x0800, 8);
        entry.writeUInt16LE(method, 10);
        entry.writeUInt32LE(checksum, 16);
        entry.writeUInt32LE(packed.length, 20);
        entry.writeUInt32LE(data.length, 24);
        entry.writeUInt16LE(nameBytes.length, 28);
        entry.writeUInt32LE((unixMode << 16) >>> 0, 38);
        entry.writeUInt32LE(offset, 42);

        locals.push(local, nameBytes, packed);
        central.push(entry, nameBytes);
        offset += 30 + nameBytes.length + packed.length;
    }

    const directory = Buffer.concat(central);
    const end = Buffer.alloc(22);
    end.writeUInt32LE(0x06054b50, 0);
    end.writeUInt16LE(entries.length, 8);
    end.writeUInt16LE(entries.length, 10);
    end.writeUInt32LE(directory.length, 12);
    end.writeUInt32LE(offset, 16);
    return Buffer.concat([...locals, directory, end]);
}

/**
 * Generates the canonical C10_fetch_faults test archives:
 * - `good.zip`: valid archive with bin/purr, bin/purr.exe, include/purr.h and filler bytes
 * - `bad-sha.zip`: same byte length as `good.zip`, but corrupt/altered bytes so SHA-256 differs
 * - `zipslip.zip`: valid archive containing a path-traversal entry (`../outside.txt` by default)
 * - `flaky.zip`: same bytes as `good.zip` (faults injected at HTTP layer)
 * - `unwritable.zip`: a file whose name is longer than any file system here takes, so writing it fails as on a full disk
 */
export function makeStandardArchives(options = {}) {
    const fillerBytes = options.fillerBytes ?? 100000;
    const seed = options.seed ?? 0x50555252;
    const method = options.method ?? 'deflate';
    const zipslipPath = options.zipslipPath ?? '../outside.txt';
    const filler = makeDeterministicFiller(fillerBytes, seed).toString('base64');

    const goodFiles = options.goodFiles ?? {
        'bin/': { data: '', method: 'store' },
        'bin/purr': { data: `#!/bin/sh\n${filler}`, mode: 0o100755 },
        'bin/purr.exe': `MZ${filler}`,
        'include/purr.h': '// purr\n',
    };
    const good = makeZip(goodFiles, { method });

    const badSha = Buffer.from(good);
    badSha[badSha.length - 1] ^= 0xff;
    const wrongSha256 = 'ab'.repeat(32);

    const zipslipFiles = options.zipslipFiles ?? {
        'bin/purr': 'purr',
        'bin/purr.exe': 'purr',
        [zipslipPath]: 'outside',
    };
    const zipslip = makeZip(zipslipFiles, { method });

    const unwritable = makeZip({ 'bin/purr': 'purr', 'bin/purr.exe': 'purr', [`share/${'a'.repeat(300)}`]: 'x' }, { method });

    const goodSha = sha256(good);
    const badActualSha = sha256(badSha);
    const zipslipSha = sha256(zipslip);

    return {
        good,
        badSha,
        zipslip,
        zipslipPath,
        archives: {
            'good.zip': { buffer: good, bytes: good.length, sha256: goodSha },
            'bad-sha.zip': { buffer: badSha, bytes: badSha.length, sha256: badActualSha, wrongSha256 },
            'zipslip.zip': { buffer: zipslip, bytes: zipslip.length, sha256: zipslipSha, escapePath: zipslipPath },
            'flaky.zip': { buffer: good, bytes: good.length, sha256: goodSha },
            'unwritable.zip': { buffer: unwritable, bytes: unwritable.length, sha256: sha256(unwritable) },
        },
    };
}

/**
 * C10's cases as data, for the engines whose tests aren't in Node (Godot's and Unreal's): what each asks for, the phase it
 * ends in and the words it says then. An engine runs each with the release's text and PURR_RELEASES that `info()` gives it,
 * and a folder of its own but where it's `kept`; nothing is left beside purr's folder, but for the archive (its .part file)
 * where `leaves` is 1: it's the one named, so the next try needn't fetch it again. `asks` and `resumes` are the server's
 * to check (`caseChecks`). `name` is good.zip and `phase` ready where a case doesn't say.
 */
const CASES = [
    { what: 'purr is fetched through a redirect, unpacked and found', at: 'redirect', asks: 2 },
    { what: "one that's there is found, and not asked for", at: 'never', kept: true, asks: 0 },
    { what: 'a fetch cut short goes on from where it stopped', at: 'cut', asks: 2, resumes: true },
    { what: "a server that's busy is asked until it answers", at: 'flaky', asks: 3 },
    { what: "always busy, it's asked 6 times", at: 'busy', phase: 'failed', says: ['answered with HTTP 503 (asked 6 times)'], asks: 6 },
    { what: '8 redirects are followed', at: 'hops8', asks: 9 },
    { what: "a 9th redirect isn't", at: 'hops9', phase: 'failed', says: ['redirects too many times'], asks: 9 },
    { what: 'the whole file where a part was asked for is taken from its start', at: 'whole', asks: 2 },
    { what: 'another part than the one asked for is asked for again', at: 'wrongpart', asks: 3 },
    { what: "a server that can't go on from a byte is asked for the whole", at: 'norange', asks: 3 },
    { what: 'a server that goes silent is asked again from there', at: 'silent', asks: 2, resumes: true },
    { what: 'a file longer than the one named is refused', at: 'longer', phase: 'failed', says: ['is longer than the expected'], asks: 1 },
    { what: "an archive that isn't the one named is fetched once more, and refused", name: 'bad-sha.zip', phase: 'failed', says: ['has the wrong SHA-256'], asks: 2 },
    { what: 'a file that would land outside its folder is refused', name: 'zipslip.zip', phase: 'failed', says: ['would land outside its folder'], leaves: 1, asks: 1 },
    { what: "a file that can't be written while it's unpacked is said at once", name: 'unwritable.zip', phase: 'failed', says: ["can't write ", 'the disk has room'], leaves: 1, asks: 1 },
    { what: "a release that's gone is said at once", name: 'missing.zip', phase: 'failed', says: ["isn't there (404)", 'Or download ', 'unpack it as the folder'], asks: 1 },
    { what: 'a system with no purr is told so', at: 'elsewhere', host: 'plan9-x64', phase: 'missing', says: ['has no release for this system'], asks: 0 },
    { what: "a checkout's release names no purr, and says nothing", at: 'checkout', phase: 'none', asks: 0 },
];

const DRIFTED = new Set(['whole', 'wrongpart', 'norange', 'longer', 'silent', 'busy']);

function emptyCounts() {
    return {
        total: 0,
        redirects: 0,
        ranges: 0,
        cuts: 0,
        retries5xx: 0,
        notFound: 0,
        ok200: 0,
        partial206: 0,
    };
}

function parseRangeHeader(header, totalLength) {
    if (!header) return null;
    const match = /^bytes=(\d+)-(\d*)$/.exec(String(header).trim());
    if (!match) return { invalid: true };
    const from = Number(match[1]);
    const end = match[2] === '' ? totalLength - 1 : Number(match[2]);
    if (!Number.isSafeInteger(from) || !Number.isSafeInteger(end) || from < 0 || from >= totalLength || end < from || end >= totalLength) {
        return { invalid: true };
    }
    return { invalid: false, from, to: end };
}

/**
 * Starts a 127.0.0.1 HTTP fault-injection server implementing all canonical C10_fetch_faults routes:
 *   - /v<ver>/good.zip     (Range resume; optional redirectGood / cutGood / ?cut=<bytes>)
 *   - /redirect/v<ver>/<name> -> 302 Location: /files/<name>
 *   - /cut/v<ver>/<name>   -> cuts first non-Range response halfway (or at cutAfter) to force Range resume
 *   - /v<ver>/bad-sha.zip  -> corrupt/mismatched bytes so client retries once from start then refuses
 *   - /v<ver>/zipslip.zip  -> valid zip containing traversal entry (default ../outside.txt)
 *   - /v<ver>/missing.zip  -> 404 Not Found
 *   - /v<ver>/flaky.zip    -> fails first flakyFailCount requests (default 2 x 503), optional cut, then serves
 *   - /flaky/v<ver>/<name> -> flaky fault wrapper for any named archive
 *   - /files/<name>        -> direct archive target (used by /redirect/...)
 *   - /at/<case>/...       -> what the rest of the path is, counted as that one of `cases`
 * The cases engines had drifted apart on, each as /<case>/v<ver>/<name>; "cut first" sends half of the first whole answer:
 *   - /hops<n>/...         -> <n> redirects, then the file: 8 are followed, a 9th is refused
 *   - /whole/...           -> cut first, then the whole file with a 200 whatever Range asks: taken from its start
 *   - /wrongpart/...       -> cut first, then once another part than the one asked for: asked again
 *   - /norange/...         -> cut first, then 416 to any Range: fetched again from its start
 *   - /longer/...          -> more bytes than the release names: refused, and nothing of it kept
 *   - /silent/...          -> half, then nothing on a connection left open: goes on after the silence
 *   - /busy/...            -> always 503: asked 6 times, waiting 1, 2, 4, 4 and 4 times the first wait between them
 *   - /__put?path=<path>   -> PUT: what <path> answers with from now on, before any route above. &to=<path> answers with
 *                             a redirect, &cut=<bytes> ends the first answer after so many, &fail=<n> answers n times with
 *                             503 first
 *   - /__stats             -> GET JSON request log & counters (excluded from stats)
 *   - /__reset             -> GET/POST resets request log, transient fault counters & what was put
 *   - /__shutdown          -> POST closes the server cleanly
 */
export async function startFetchFaultServer(options = {}) {
    const listenHost = options.host ?? '127.0.0.1';
    const requestedPort = options.port ?? 0;
    const version = String(options.version ?? '0.0.1');
    const cutCount = options.cutCount ?? 1;
    const cutAfter = options.cutAfter;
    const cutGood = Boolean(options.cutGood);
    const redirectGood = Boolean(options.redirectGood);
    const cutDelayMs = options.cutDelayMs ?? 50;
    const flakyFailCount = options.flakyFailCount ?? 2;
    const flakyStatus = options.flakyStatus ?? 503;
    const flakyCutAfter = options.flakyCutAfter;

    const standard = makeStandardArchives({
        fillerBytes: options.fillerBytes,
        seed: options.seed,
        method: options.method,
        zipslipPath: options.zipslipPath,
        goodFiles: options.goodFiles,
        zipslipFiles: options.zipslipFiles,
    });

    const archiveMap = new Map(Object.entries(standard.archives));
    if (options.archives) {
        for (const [name, value] of Object.entries(options.archives)) {
            const buf = Buffer.isBuffer(value) ? value : value.buffer;
            archiveMap.set(name, {
                buffer: buf,
                bytes: buf.length,
                sha256: sha256(buf),
                ...(Buffer.isBuffer(value) ? {} : value),
            });
        }
    }

    const cutsDone = new Map();
    const flakyDone = new Map();
    const placed = new Map(); // /__put's
    const stats = {
        requests: [],
        counts: emptyCounts(),
        byPath: {},
        reset() {
            this.requests.length = 0;
            this.counts = emptyCounts();
            this.byPath = {};
            cutsDone.clear();
            flakyDone.clear();
            placed.clear();
        },
    };

    const sendJson = (res, code, body) => {
        const text = JSON.stringify(body);
        res.writeHead(code, {
            'Content-Type': 'application/json; charset=utf-8',
            'Content-Length': Buffer.byteLength(text),
        });
        res.end(text);
    };

    const serveArchive = (req, res, bytes, record, { shouldCut = false, cutBytes } = {}) => {
        const rangeHeader = req.headers.range ?? '';
        const parsedRange = parseRangeHeader(rangeHeader, bytes.length);
        if (parsedRange) {
            if (parsedRange.invalid) {
                record.status = 416;
                res.writeHead(416, {
                    'Content-Range': `bytes */${bytes.length}`,
                    'Content-Length': 0,
                });
                res.end();
                return;
            }
            const slice = bytes.subarray(parsedRange.from, parsedRange.to + 1);
            stats.counts.ranges++;
            stats.counts.partial206++;
            record.status = 206;
            res.writeHead(206, {
                'Content-Type': 'application/zip',
                'Accept-Ranges': 'bytes',
                'Content-Length': slice.length,
                'Content-Range': `bytes ${parsedRange.from}-${parsedRange.to}/${bytes.length}`,
            });
            res.end(slice);
            return;
        }

        stats.counts.ok200++;
        record.status = 200;
        res.writeHead(200, {
            'Content-Type': 'application/zip',
            'Accept-Ranges': 'bytes',
            'Content-Length': bytes.length,
        });
        if (shouldCut && bytes.length > 1) {
            stats.counts.cuts++;
            record.cut = true;
            const at = Math.max(1, Math.min(bytes.length - 1, cutBytes ?? (bytes.length >> 1)));
            res.write(bytes.subarray(0, at), () => {
                setTimeout(() => res.destroy(), cutDelayMs);
            });
            return;
        }
        res.end(bytes);
    };

    let server;
    const handleRequest = (req, res) => {
        const rawUrl = req.url ?? '/';
        const parsedUrl = new URL(rawUrl, 'http://127.0.0.1');
        const pathname = parsedUrl.pathname;

        // Control endpoints (not recorded in stats)
        if (pathname === '/__stats') {
            sendJson(res, 200, {
                requests: stats.requests,
                counts: stats.counts,
                byPath: stats.byPath,
            });
            return;
        }
        if (pathname === '/__put') {
            const { path, to, cut, fail } = Object.fromEntries(parsedUrl.searchParams);
            const chunks = [];
            req.on('data', chunk => chunks.push(chunk)).on('end', () => {
                placed.set(path, { buffer: Buffer.concat(chunks), to, cut: Number(cut ?? 0), fail: Number(fail ?? 0) });
                sendJson(res, 200, { ok: true });
            });
            return;
        }
        if (pathname === '/__reset') {
            stats.reset();
            sendJson(res, 200, { ok: true });
            return;
        }
        if (pathname === '/__shutdown') {
            sendJson(res, 200, { ok: true });
            res.on('finish', () => {
                server.close();
                server.closeAllConnections?.();
            });
            return;
        }

        const rangeHeader = String(req.headers.range ?? '');
        const record = {
            method: req.method ?? 'GET',
            url: rawUrl,
            path: pathname,
            range: rangeHeader,
            status: 0,
            cut: false,
            timestamp: Date.now(),
            case: '',
        };
        stats.requests.push(record);
        stats.counts.total++;
        stats.byPath[pathname] = (stats.byPath[pathname] ?? 0) + 1;

        const segments = pathname.split('/').filter(Boolean);
        const within = segments[0] === 'at' ? `/${segments.splice(0, 2).join('/')}` : ''; // Where it sends a case on, too
        record.case = within.slice(4);
        const queryCutRaw = parsedUrl.searchParams.get('cut');
        const queryCut = queryCutRaw !== null && /^\d+$/.test(queryCutRaw) ? Number(queryCutRaw) : undefined;

        const notFound = () => {
            stats.counts.notFound++;
            record.status = 404;
            res.writeHead(404, { 'Content-Type': 'text/plain; charset=utf-8', 'Content-Length': 9 });
            res.end('not found');
        };

        const handleFlaky = (key, entry) => {
            const failedSoFar = flakyDone.get(key) ?? 0;
            if (failedSoFar < flakyFailCount) {
                flakyDone.set(key, failedSoFar + 1);
                stats.counts.retries5xx++;
                record.status = flakyStatus;
                res.writeHead(flakyStatus, { 'Content-Type': 'text/plain; charset=utf-8', 'Content-Length': 19 });
                res.end('service unavailable');
                return;
            }
            let shouldCut = false;
            let cutBytes = queryCut ?? cutAfter;
            if (!rangeHeader && flakyCutAfter !== undefined && flakyCutAfter !== false) {
                const done = cutsDone.get(key) ?? 0;
                if (done < cutCount) {
                    cutsDone.set(key, done + 1);
                    shouldCut = true;
                    if (typeof flakyCutAfter === 'number') cutBytes = flakyCutAfter;
                }
            }
            serveArchive(req, res, entry.buffer, record, { shouldCut, cutBytes });
        };

        const put = placed.get(rawUrl);
        if (put?.to) {
            stats.counts.redirects++;
            record.status = 302;
            res.writeHead(302, { Location: put.to, 'Content-Length': 0 });
            res.end();
            return;
        }
        if (put?.fail > 0) {
            put.fail--;
            stats.counts.retries5xx++;
            record.status = 503;
            res.writeHead(503, { 'Content-Length': 0 });
            res.end();
            return;
        }
        if (put) {
            serveArchive(req, res, put.buffer, record, { shouldCut: put.cut > 0 && !rangeHeader, cutBytes: put.cut });
            put.cut = 0;
            return;
        }

        // /redirect/... -> 302 to /files/<name>
        if (segments[0] === 'redirect' && segments.length >= 2) {
            const filename = segments[segments.length - 1];
            const location = `${within}/files/${filename}${parsedUrl.search}`;
            stats.counts.redirects++;
            record.status = 302;
            res.writeHead(302, { Location: location, 'Content-Length': 0 });
            res.end();
            return;
        }

        // /cut/... -> cuts first cutCount non-Range requests halfway (or at cutAfter)
        if (segments[0] === 'cut' && segments.length >= 2) {
            const filename = segments[segments.length - 1];
            if (filename === 'missing.zip') return notFound();
            const entry = archiveMap.get(filename);
            if (!entry) return notFound();
            const key = `cut:${pathname}`;
            const done = cutsDone.get(key) ?? 0;
            let shouldCut = false;
            if (!rangeHeader && done < cutCount) {
                cutsDone.set(key, done + 1);
                shouldCut = true;
            }
            serveArchive(req, res, entry.buffer, record, { shouldCut, cutBytes: queryCut ?? cutAfter });
            return;
        }

        // /flaky/... -> fails first flakyFailCount requests then serves
        if (segments[0] === 'flaky' && segments.length >= 2) {
            const filename = segments[segments.length - 1];
            if (filename === 'missing.zip') return notFound();
            const entry = archiveMap.get(filename);
            if (!entry) return notFound();
            handleFlaky(`flaky:${pathname}`, entry);
            return;
        }

        const hops = /^hops(\d+)$/.exec(segments[0] ?? '');
        if (hops && segments.length >= 2) {
            const left = Number(hops[1]);
            const to = within + (left > 1 ? `/hops${left - 1}/${segments.slice(1).join('/')}` : `/files/${segments[segments.length - 1]}`);
            stats.counts.redirects++;
            record.status = 302;
            res.writeHead(302, { Location: to, 'Content-Length': 0 });
            res.end();
            return;
        }

        if (DRIFTED.has(segments[0]) && segments.length >= 2) {
            const entry = archiveMap.get(segments[segments.length - 1]);
            if (!entry) return notFound();
            const bytes = entry.buffer;
            const answer = (status, body, headers = {}) => {
                record.status = status;
                res.writeHead(status, { 'Content-Length': body.length, ...headers });
                res.end(body);
            };
            if (segments[0] === 'busy') return answer(503, Buffer.from('busy'));
            if (segments[0] === 'longer') return answer(200, Buffer.concat([bytes, Buffer.alloc(1000)]));
            const key = `drifted:${pathname}`;
            const done = cutsDone.get(key) ?? 0;
            cutsDone.set(key, done + 1);
            if (done === 0) {
                record.status = 200;
                record.cut = true;
                res.writeHead(200, { 'Accept-Ranges': 'bytes', 'Content-Length': bytes.length });
                res.write(bytes.subarray(0, bytes.length >> 1), () => {
                    if (segments[0] !== 'silent') setTimeout(() => res.destroy(), cutDelayMs);
                });
                return;
            }
            if (segments[0] === 'whole') return answer(200, bytes);
            if (segments[0] === 'norange' && rangeHeader) return answer(416, Buffer.alloc(0), { 'Content-Range': `bytes */${bytes.length}` });
            if (segments[0] === 'wrongpart' && rangeHeader && done === 1) {
                const from = parseRangeHeader(rangeHeader, bytes.length).from + 1;
                return answer(206, bytes.subarray(from), { 'Content-Range': `bytes ${from}-${bytes.length - 1}/${bytes.length}` });
            }
            serveArchive(req, res, bytes, record);
            return;
        }

        // /files/<name> -> direct archive target
        if (segments[0] === 'files' && segments.length === 2) {
            const filename = segments[1];
            if (filename === 'missing.zip') return notFound();
            const entry = archiveMap.get(filename);
            if (!entry) return notFound();
            if (filename === 'flaky.zip') {
                handleFlaky(`files:${filename}`, entry);
                return;
            }
            let shouldCut = false;
            if (!rangeHeader && queryCut !== undefined) {
                const key = `files:${pathname}`;
                const done = cutsDone.get(key) ?? 0;
                if (done < cutCount) {
                    cutsDone.set(key, done + 1);
                    shouldCut = true;
                }
            }
            serveArchive(req, res, entry.buffer, record, { shouldCut, cutBytes: queryCut ?? cutAfter });
            return;
        }

        // Canonical /v<ver>/<name>
        if (segments.length === 2 && /^v[^/]+$/.test(segments[0])) {
            const filename = segments[1];
            if (filename === 'missing.zip') return notFound();
            const entry = archiveMap.get(filename);
            if (!entry) return notFound();
            if (filename === 'good.zip' && redirectGood) {
                const location = `/files/${filename}${parsedUrl.search}`;
                stats.counts.redirects++;
                record.status = 302;
                res.writeHead(302, { Location: location, 'Content-Length': 0 });
                res.end();
                return;
            }
            if (filename === 'flaky.zip') {
                handleFlaky(`ver:${pathname}`, entry);
                return;
            }
            let shouldCut = false;
            if (!rangeHeader && ((filename === 'good.zip' && cutGood) || queryCut !== undefined)) {
                const key = `ver:${pathname}`;
                const done = cutsDone.get(key) ?? 0;
                if (done < cutCount) {
                    cutsDone.set(key, done + 1);
                    shouldCut = true;
                }
            }
            serveArchive(req, res, entry.buffer, record, { shouldCut, cutBytes: queryCut ?? cutAfter });
            return;
        }

        notFound();
    };

    server = createServer(handleRequest);
    await new Promise((done, fail) => {
        server.once('error', fail);
        server.listen(requestedPort, listenHost, () => {
            server.off('error', fail);
            done();
        });
    });

    const address = server.address();
    const port = typeof address === 'object' && address ? address.port : requestedPort;
    const baseUrl = `http://${listenHost}:${port}`;
    const routes = {
        good: `/v${version}/good.zip`,
        redirect: `/redirect/v${version}/good.zip`,
        cut: `/cut/v${version}/good.zip`,
        badSha: `/v${version}/bad-sha.zip`,
        zipslip: `/v${version}/zipslip.zip`,
        missing: `/v${version}/missing.zip`,
        flaky: `/v${version}/flaky.zip`,
        stats: '/__stats',
        reset: '/__reset',
        shutdown: '/__shutdown',
    };

    const archives = {};
    const archivesSummary = {};
    for (const [name, entry] of archiveMap.entries()) {
        archives[name] = entry;
        const summary = { bytes: entry.bytes, sha256: entry.sha256 };
        if (entry.wrongSha256) summary.wrongSha256 = entry.wrongSha256;
        if (entry.escapePath) summary.escapePath = entry.escapePath;
        archivesSummary[name] = summary;
    }

    const cases = CASES.map(({ what, at = '', name = 'good.zip', kept = false, host: system = currentHost(), phase = 'ready', says = [], leaves = 0 }, i) => {
        const entry = archiveMap.get(name) ?? archiveMap.get('good.zip');
        const named = { host: system, name, bytes: entry.bytes, sha256: entry.wrongSha256 ?? entry.sha256 };
        return {
            what, kept, phase, says, leaves,
            source: `${baseUrl}/at/${i}${at && `/${at}`}/v{version}/{name}`,
            release: JSON.stringify({ source: 'https://example.invalid/never/{version}/{name}', archives: phase === 'none' ? [] : [named] }),
        };
    });
    // What the server saw of each of `cases`, once an engine has run them all: [whether it's so, what]
    const caseChecks = () => CASES.map(({ what, asks, resumes }, i) => {
        const its = stats.requests.filter(r => r.case === String(i));
        const right = its.length === asks && (!resumes || its.some(r => /^bytes=[1-9]\d*-$/.test(r.range)));
        return [right, `${what}: ${its.length} asks${right ? '' : `, not ${asks}${resumes ? ' with one from a byte' : ''} (${its.map(r => `${r.path} ${r.range}`.trim()).join(', ')})`}`];
    });

    const info = () => ({
        port,
        host: listenHost,
        baseUrl,
        version,
        routes,
        archives: archivesSummary,
        cases,
    });

    const close = () => new Promise(done => {
        server.close(() => done());
        server.closeAllConnections?.();
    });

    return {
        server,
        port,
        host: listenHost,
        baseUrl,
        version,
        archives,
        routes,
        stats,
        reset: () => stats.reset(),
        caseChecks,
        info,
        close,
    };
}

function parseCliArgs(argv) {
    const opts = { serve: false, port: 0, host: '127.0.0.1', version: undefined, spec: null, help: false };
    for (let i = 0; i < argv.length; i++) {
        const a = argv[i];
        if (a === '--serve') opts.serve = true;
        else if (a === '--port') opts.port = Number(argv[++i]);
        else if (a === '--host') opts.host = argv[++i];
        else if (a === '--version') opts.version = argv[++i];
        else if (a === '--spec') opts.spec = argv[++i];
        else if (a === '--help' || a === '-h') opts.help = true;
        else throw new Error(`unknown argument '${a}'`);
    }
    return opts;
}

function loadSpec(raw) {
    if (!raw) return {};
    const trimmed = raw.trim();
    if (trimmed.startsWith('{')) return JSON.parse(trimmed);
    const path = trimmed.startsWith('@') ? trimmed.slice(1) : trimmed;
    if (existsSync(path)) return JSON.parse(readFileSync(path, 'utf8'));
    return JSON.parse(trimmed);
}

async function main() {
    let cli;
    try {
        cli = parseCliArgs(process.argv.slice(2));
    } catch (err) {
        console.error(`fetch_conformance: ${err.message}`);
        process.exit(2);
    }

    if (cli.help || !cli.serve) {
        console.log(`Usage:
  node tools/fetch_conformance.mjs --serve [--port 0] [--host 127.0.0.1] [--version 0.0.1] [--spec <json-or-file>]

Prints 'READY <port> <json>' on stdout when listening.`);
        process.exit(cli.help ? 0 : 2);
    }

    let spec = {};
    try {
        spec = loadSpec(cli.spec);
    } catch (err) {
        console.error(`fetch_conformance: invalid --spec: ${err.message}`);
        process.exit(2);
    }

    const serverOptions = {
        ...spec,
        host: cli.host ?? spec.host ?? '127.0.0.1',
        port: Number.isFinite(cli.port) ? cli.port : (spec.port ?? 0),
        ...(cli.version !== undefined ? { version: cli.version } : {}),
    };

    const instance = await startFetchFaultServer(serverOptions);
    const shutdown = async () => {
        await instance.close();
        process.exit(0);
    };
    process.once('SIGINT', shutdown);
    process.once('SIGTERM', shutdown);

    process.stdout.write(`READY ${instance.port} ${JSON.stringify(instance.info())}\n`);
}

if (process.argv[1] && resolve(process.argv[1]) === resolve(fileURLToPath(import.meta.url))) {
    main().catch(err => {
        console.error(`fetch_conformance: ${err.stack ?? err}`);
        process.exit(1);
    });
}
