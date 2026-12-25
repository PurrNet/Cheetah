import assert from "node:assert/strict";
import { randomBytes } from "node:crypto";
import { once } from "node:events";
import { createServer } from "node:http";
import { resolve } from "node:path";
import { pathToFileURL } from "node:url";

// Stand-in for the authenticated website endpoint. A separate origin catches
// any attempt to send an Editor credential to the relay or the balancer.
export async function buildRegistry(project, build, maxPlayers, player) {
    const session = "pes_" + randomBytes(32).toString("hex");
    const registrations = [];
    const probes = { member: 0, denied: 0 };
    let lookups = 0;
    const server = createServer(async (req, res) => {
        const platform = req.headers["x-purr-platform"];
        const credential = platform && player?.publisher ? player.publisher : session;
        assert.ok(req.headers.authorization === "Bearer " + credential, "Incorrect registration principal");
        assert.ok(req.headers["user-agent"]);
        if (req.url === "/api/editor/consensus/player") {
            assert.ok(player, "Play Mode attempted a private upload");
            assert.equal(platform, player.platform ?? "windows");
            assert.equal(req.headers.project_key, project);
            return player.receive(req, res);
        }
        let body = "";
        for await (const chunk of req) body += chunk;
        if (req.url === "/api/editor/consensus/replay") {
            assert.equal(platform, undefined);
            assert.equal(req.method, "GET");
            assert.ok(req.headers.project_key === project);
            assert.equal(body, "");
            const projectId = "0123456789abcdef01234567", uploadsAvailable = false;
            const samples = [
                { projectId, independentReplay: true, uploadsAvailable },
                { projectId, independentReplay: false, uploadsAvailable },
                { projectId: "../other", independentReplay: true, uploadsAvailable },
                { projectId, uploadsAvailable },
                null, null, // Forbidden and redirect below.
                { projectId, independentReplay: true },
                { projectId, independentReplay: true, uploadsAvailable: true },
            ];
            ++lookups;
            if (lookups === 5) res.writeHead(403);
            else if (lookups === 6) res.writeHead(302, { location: "/must-not-follow" });
            else res.writeHead(200, { "content-type": "application/json" });
            res.end(JSON.stringify(samples[lookups - 1] ?? {}));
            return;
        }
        assert.equal(req.method, "POST");
        assert.equal(req.url, "/api/editor/consensus/builds");
        assert.match(req.headers["content-type"], /^application\/json/);
        const row = JSON.parse(body);
        assert.ok(row.projectKey === project);
        assert.deepEqual(Object.keys(row).sort(), ["build", "maxPlayers", "projectKey"]);
        assert.match(row.build, /^[a-f0-9]{64}$/);
        if (build) assert.equal(row.build, build);
        assert.equal(row.maxPlayers, maxPlayers);
        const probe = player?.publisher && row.build === "d".repeat(64);
        if (probe && platform) {
            assert.equal(platform, "windows");
            ++probes.denied;
            res.writeHead(403).end();
            return;
        }
        if (!platform) assert.equal(req.headers["x-purr-replay-accept"], undefined, "Play Mode asked for an upload");
        if (probe) ++probes.member;
        else {
            registrations.push(row.build);
            assert.equal(platform, player ? (player.platform ?? "windows") : undefined);
        }
        // Even a well-formed unsolicited upload offer must be ignored in Play Mode.
        const offer = player && !probe ? await player.register(row.build, req.headers, body) : { independentReplay: true, uploadsAvailable: true,
            uploadToken: randomBytes(32).toString("hex"), uploadLimit: 2000000, platform: "windows" };
        res.writeHead(200, { "content-type": "application/json" });
        res.end(JSON.stringify({ build: row.build, maxPlayers, ...offer }));
    });
    server.listen(0, "127.0.0.1");
    await once(server, "listening");
    return {
        server, registrations, probes, get lookups() { return lookups; },
        env: { PURR_CONSENSUS_TEST_SESSION: session, PURR_CONSENSUS_TEST_REGISTRY: String(server.address().port) },
    };
}

// Use the website's real HTTP handler and private relay call. Project and build
// lookup, budget and regional discovery are in memory. All four links reach
// the same relay, through separate impairment proxies in the race.
export async function routes(site, ready, relaySecret, build) {
    const module = resolve(site, "src/lib/server/relay-balancer/consensus.ts");
    const { handleConsensus, ConsensusRegistry } = await import(pathToFileURL(module));
    const { admissionPort, port } = ready;
    assert.ok(Number.isInteger(admissionPort) && admissionPort > 0 && admissionPort <= 65535,
        "Rebuild PurrLay with local project admission before running --routed.");
    const relay = { apiEndpoint: "http://127.0.0.1:" + admissionPort, host: "127.0.0.1", region: "local",
        consensusPort: port, consensusProtocol: 3, draining: false };
    const registry = new ConsensusRegistry(relay);
    const project = "pk_pub_" + randomBytes(32).toString("hex");
    const other = "pk_pub_" + randomBytes(32).toString("hex");
    const servers = [], counts = { allocations: 0, joins: 0 }, beforeAdmission = [];
    const approved = await buildRegistry(project, build, 8);
    servers.push(approved.server);
    const room = "p:trial:two-editors";
    let active = false, requests = 0, probes = 0;

    async function listen(link) {
        const destination = { ...relay, consensusPort: link };
        const operations = {
            relaySecret, timeoutMs: 3000,
            resolveTenant: async req => {
                const key = req.headers.get("project_key");
                if (key === project) return { tenant: "trial" };
                if (key === other) return { tenant: "other" };
                return { status: 401, error: "Unknown project." };
            },
            admit: async tenant => tenant === "trial" ? { usage: { currentPlayers: registry.totals.count } } :
                new Response(null, { status: 429 }),
            registeredBuild: async (tenant, id) => tenant === "trial" && approved.registrations.includes(id)
                ? { maxPlayers: 8, maxTicks: 216000 } : null,
            pickServer: async region => region === "local" ? destination : null,
            roomServer: async name => await registry.roomServer(name) ? destination : null,
            countTenant: async (tenant, kind) => {
                assert.equal(tenant, "trial");
                beforeAdmission.push(registry.totals.count);
                counts[kind]++;
            },
        };
        const server = createServer(async (req, res) => {
            requests++;
            assert.ok(!req.headers.authorization);
            try {
                const request = new Request("http://127.0.0.1" + req.url, { method: req.method, headers: req.headers });
                const reply = await handleConsensus(request, operations);
                res.writeHead(reply.status, Object.fromEntries(reply.headers));
                res.end(Buffer.from(await reply.arrayBuffer()));
            } catch {
                res.writeHead(500).end();
            }
        });
        servers.push(server);
        server.listen(0, "127.0.0.1");
        await once(server, "listening");
        return server.address().port;
    }

    async function refuse(port, route, overrides, status) {
        probes++;
        const response = await fetch("http://127.0.0.1:" + port + "/consensus/" + route, {
            headers: { project_key: project, region: "local", protocol: "3", build, name: "two-editors", ...overrides },
            redirect: "error", signal: AbortSignal.timeout(4000),
        });
        await response.body?.cancel();
        assert.equal(response.status, status);
    }

    return {
        project, env: approved.env,
        async open(ports) {
            const mapped = await Promise.all(ports.map(listen));
            const p = mapped[0];
            await refuse(p, "allocate", { project_key: "invalid" }, 401);
            await refuse(p, "allocate", { project_key: other }, 429);
            await refuse(p, "allocate", { protocol: "2" }, 400);
            await refuse(p, "allocate", { region: "outside" }, 503);
            await refuse(p, "allocate", { build: (build[0] === "f" ? "0" : "f") + build.slice(1) }, 428);
            await refuse(p, "join", {}, 404);
            return mapped;
        },
        notice(row) {
            if (!["registered", "usage", "unregistered"].includes(row.type)) return false;
            assert.equal(row.room, room);
            assert.ok(registry.apply(row));
            if (row.type === "registered") active = true;
            if (row.type === "unregistered") active = false;
            return true;
        },
        async created() {
            assert.ok(active);
            assert.deepEqual(approved.registrations, [build]);
            const p = servers[1].address().port;
            await refuse(p, "join", { project_key: other }, 404);
            await refuse(p, "allocate", {}, 409);
        },
        async check(result, joins) {
            assert.ok(!active);
            assert.equal(approved.lookups, 0, "Room startup does not fetch private project settings");
            assert.deepEqual(approved.registrations, [build]);
            assert.equal(requests - probes, 2 + joins, "Only the first allocation can require registration and retry");
            assert.deepEqual(counts, { allocations: 1, joins });
            assert.deepEqual(beforeAdmission, joins === 5 ? [0, 1, 2, 1, 2, 3] : [0, 1, 2, 2, 3]);
            assert.deepEqual(registry.totals, { bytesIn: result.bytesIn, bytesOut: result.bytesOut, count: 0, peakCount: 4 });
            await refuse(servers[1].address().port, "join", {}, 404);
            return { ...counts, ...registry.totals };
        },
        close() {
            for (const server of servers) {
                server.close();
                server.closeAllConnections();
            }
        },
    };
}
