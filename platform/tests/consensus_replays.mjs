// purrnet.dev's side of a build of a Consensus game, for purr's test of purr register and
// each engine's test of its own builds. consensusBuilds is the whole of it: a server that registers builds for the
// tokens it's told of, takes their replay files and what those are made of, and answers whatever else a test wants said. Both routes are held to
// what the website's own code asks (its consensus-builds.ts and consensus-wasm-uploads.ts, read on 2026-12-24), and
// whatever is wrong with a request is said when the test asks what is stored.

import { createHash, randomBytes } from 'node:crypto';
import { once } from 'node:events';
import { createServer } from 'node:http';
import { sourceFiles } from './replay_source.mjs';

const PLATFORMS = ['windows', 'linux', 'macos', 'web', 'android', 'ios'];

/**
 * The replay files alone, for a test whose server registers builds itself, and what they're made of beside them
 * (sources: false is a website that never heard of those).
 */
export function consensusReplays({ limit = 64 << 20, sourceLimit = 64 << 20, isFile = isReplay, sources = true } = {}) {
    const offers = new Map(), stored = [], kept = [], wrong = [];
    let refusing = null;
    const offered = (format, most, row) => {
        const uploadToken = randomBytes(32).toString('hex');
        offers.set(uploadToken, { format, most, ...row });
        return { uploadToken, uploadLimit: most, platform: row.platform, format };
    };
    return {
        /** What a registration's answer holds beside the build: an offer, or nothing. */
        offer(request, { projectKey, build }) {
            const platform = request.headers['x-purr-platform'];
            if (request.headers['x-purr-replay-accept'] !== 'wasm-v1' || !PLATFORMS.includes(platform)) return {};
            const row = { build, platform, projectKey, by: request.headers.authorization }, has = files => files.some(s => s.build === build);
            return {
                ...!has(stored) && { ...offered('wasm-v1', limit, row), independentReplay: true, uploadsAvailable: true },
                ...sources && request.headers['x-purr-source-accept'] === 'source-v1' && !has(kept) && { source: offered('source-v1', sourceLimit, row) },
            };
        },
        /** Takes an upload; false for any other request. */
        receive(request, response) {
            if (request.url !== '/api/editor/consensus/player') return false;
            const h = request.headers, parts = [];
            request.on('data', part => parts.push(part)).on('end', () => {
                const bytes = Buffer.concat(parts), offer = offers.get(h['x-purr-upload']);
                offers.delete(h['x-purr-upload']); // One use, whatever comes of it
                const digest = createHash('sha256').update(bytes).digest('hex');
                const checks = {
                    method: request.method === 'POST', offer: !!offer, bearer: h.authorization === offer?.by, project: h.project_key === offer?.projectKey,
                    build: h.build === offer?.build, platform: h['x-purr-platform'] === offer?.platform, format: h['x-purr-format'] === offer?.format,
                    type: h['content-type'] === 'application/octet-stream', length: h['content-length'] === String(bytes.length) && bytes.length <= offer?.most,
                    encoding: !h['transfer-encoding'] && !h['content-encoding'], digest: h['x-purr-sha256'] === digest,
                    file: offer?.format === 'source-v1' ? isSource(bytes, offer.build) && stored.some(s => s.build === offer.build) : isFile(bytes),
                };
                const failed = Object.keys(checks).filter(name => !checks[name]);
                if (failed.length) wrong.push(`an upload with a wrong ${failed.join(', ')}`);
                const down = refusing !== null && refusing === offer?.format;
                if (down) refusing = null;
                if (down || failed.length) return response.writeHead(down ? 503 : 400).end();
                const row = { build: offer.build, platform: offer.platform, projectKey: offer.projectKey };
                if (offer.format === 'source-v1') kept.push({ ...row, bytes });
                else stored.push(row);
                response.writeHead(201, { 'Content-Type': 'text/plain' }).end(digest);
            });
            return true;
        },
        /** Each file kept: {build, platform, projectKey}. Throws where an upload was wrong. */
        stored() {
            if (wrong.length) throw new Error(wrong.join('\n'));
            return stored.map(s => ({ ...s }));
        },
        /** Each source kept beside one: {build, platform, projectKey, bytes, assets}, `assets` the names of its files that aren't code. */
        sources: () => kept.map(s => ({ ...s, assets: [...sourceFiles(s.bytes).keys()].filter(name => !/(?:^source|\.purr|\.map|(?:^|\/)purr\.packages)$/.test(name)) })),
        /** Forgets every file, and fails the next upload of the format as when the website's storage is down. */
        refuse(format = 'wasm-v1') {
            refusing = format;
            stored.length = kept.length = 0;
        },
    };
}

function isReplay(bytes) {
    if (bytes.length < 20 || bytes.toString('latin1', 0, 4) !== 'PRW1' || 12 + bytes.readUInt32LE(4) + bytes.readUInt32LE(8) !== bytes.length) return false;
    const exports = WebAssembly.Module.exports(new WebAssembly.Module(bytes.subarray(12, 12 + bytes.readUInt32LE(4)))).map(e => e.name);
    return ['purr_replay_begin', 'purr_replay_next', 'purr_replay_verify'].every(name => exports.includes(name));
}

// Whether it's the source of `build`
function isSource(bytes, build) {
    try {
        return sourceFiles(bytes).get('source').toString().split('\n').includes(`simulation\t${build}`);
    } catch {
        return false;
    }
}

const isKey = (key, prefix) => typeof key === 'string' && key.startsWith(prefix) && /^[0-9a-f]{64}$/.test(key.slice(prefix.length));

/**
 * purrnet.dev on this machine: `tokens` is who each bearer is (token to name), `projects` the ones they're members of
 * (all of them, when not said). `site.api` is what PURRNET_API takes; `site.asked` each registration it took. `isFile`
 * says whether an upload is a replay file, for a test whose compiler is a stand-in. `other` answers what isn't about a
 * build: (request, body, answer, response), where `answer` is of JSON. `sources` and `sourceLimit` are consensusReplays'.
 */
export async function consensusBuilds({ tokens = {}, projects = null, limit, sourceLimit, sources, isFile, registered = [], other } = {}) {
    const replays = consensusReplays({ limit, sourceLimit, sources, isFile }), asked = [], requests = [], wrong = [], players = new Map();
    const next = [];
    const server = createServer(async (request, response) => {
        requests.push({ url: request.url, headers: request.headers });
        const said = next[0]?.at === request.url ? next.shift() : null;
        const parts = [];
        if (!said && replays.receive(request, response)) return;
        for await (const part of request) parts.push(part);
        await said?.until;
        if (said?.status === 0) return request.socket.destroy(); // The connection breaks
        if (said?.early) response.writeEarlyHints({ link: '</early.css>; rel=preload; as=style' });
        if (said) return response.writeHead(said.status, said.headers).end(said.body);
        const answer = (status, body) => response.writeHead(status, { 'Content-Type': 'application/json' }).end(JSON.stringify(body));
        const h = request.headers, body = Buffer.concat(parts);
        if (request.url !== '/api/editor/consensus/builds') return other ? other(request, body, answer, response) : answer(404, { error: 'not here' });
        const token = /^Bearer (\S+)$/.exec(h.authorization ?? '')?.[1], by = tokens[token];
        let row = null;
        try { row = JSON.parse(body); } catch { /* Said below */ }
        const checks = {
            method: request.method === 'POST', type: /^application\/json(;|$)/.test(h['content-type'] ?? ''), size: body.length <= 512,
            body: Object.keys(row ?? {}).sort().join() === 'build,maxPlayers,projectKey', project: isKey(row?.projectKey, 'pk_pub_'), build: isKey(row?.build, ''),
            players: Number.isInteger(row?.maxPlayers) && row.maxPlayers >= 2 && row.maxPlayers <= 64, agent: !!h['user-agent'],
            platform: PLATFORMS.includes(h['x-purr-platform']) || (h['x-purr-platform'] === undefined && !isKey(token, 'pcp_')),
        };
        const failed = Object.keys(checks).filter(name => !checks[name]);
        if (failed.length) {
            wrong.push(`a registration with a wrong ${failed.join(', ')}`);
            return answer(400, { error: 'Invalid request' });
        }
        if (!by) return answer(401, { error: 'Unauthorized' });
        if (projects && !projects.includes(row.projectKey)) return answer(403, { error: 'Forbidden' });
        if ((players.get(row.build) ?? row.maxPlayers) !== row.maxPlayers) return answer(409, { error: 'This simulation ID already has a different capacity. Rebuild the simulation.' });
        players.set(row.build, row.maxPlayers);
        asked.push({ by, platform: h['x-purr-platform'], ...row });
        registered.push(row.build);
        answer(200, { build: row.build, maxPlayers: row.maxPlayers, ...replays.offer(request, row) });
    });
    server.listen(0, '127.0.0.1');
    await once(server, 'listening');
    const at = `http://127.0.0.1:${server.address().port}`;
    return {
        at, api: `${at}/api`, asked, registered, server,
        /** Every request it heard, wrong ones too: {url, headers}. */
        requests,
        /** Answers the next registration, or upload, with this instead, one call for each. Status 0 breaks the
         *  connection; `until` is waited for first, and `early` says a 103 before it. */
        answer(status, { headers = {}, body = '', until, early = false, upload = false } = {}) {
            next.push({ at: `/api/editor/consensus/${upload ? 'player' : 'builds'}`, status, headers, until, early, body: typeof body === 'string' ? body : JSON.stringify(body) });
        },
        /** Fails the next upload as when the website's storage is down, and forgets every file. */
        refuse: replays.refuse,
        /** Each replay file kept: {build, platform, projectKey}. Throws where a request was wrong. */
        stored() {
            if (wrong.length) throw new Error(wrong.join('\n'));
            return replays.stored();
        },
        /** Each source kept beside one: {build, platform, projectKey, bytes, assets}. */
        sources: replays.sources,
        async close() {
            server.closeAllConnections();
            server.close();
            await once(server, 'close');
        },
    };
}
