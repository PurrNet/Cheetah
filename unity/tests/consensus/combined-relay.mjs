// Run the actual deployment binary with a disposable directory, no live
// credentials and every listener (including the Pion gateway) on loopback.
import assert from "node:assert/strict";
import { execFileSync, spawn } from "node:child_process";
import { randomBytes } from "node:crypto";
import { createSocket } from "node:dgram";
import { once } from "node:events";
import { existsSync, mkdtempSync, rmSync } from "node:fs";
import { createServer } from "node:http";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { setTimeout as wait } from "node:timers/promises";

const ip = "127.0.0.1";
async function ports(udp) {
    const sockets = Array.from({ length: 4 }, () => udp ? createSocket("udp4") : createServer());
    try {
        for (const socket of sockets) {
            socket[udp ? "bind" : "listen"](0, ip);
            await once(socket, "listening");
        }
        return sockets.map(s => s.address().port);
    } finally { for (const socket of sockets) socket.close(); }
}

export async function combinedRelay({ site, gateway, binary, rooms = 8, seats = 32, mib = 384,
    capacityProbe, early }) {
    assert.ok(process.env.PURR_HIDDEN === "1" && !process.env.PURR_EXTERNAL_DIRS && !process.env.FLY_APP_NAME);
    const dir = mkdtempSync(join(tmpdir(), "combined-relay-"));
    const secret = randomBytes(32).toString("hex");
    const headers = { internal_key_secret: secret };
    const deploymentId = "local-combined";
    const registration = randomBytes(16).toString("hex");
    const usage = new Map(), active = new Set();
    let heartbeat, child, exited, logs = "", closed = false, fault;
    const directory = createServer(async (req, res) => {
        try {
            assert.ok(req.headers.internal_key_secret === secret);
            const bytes = [];
            for await (const part of req) bytes.push(part);
            let result = {};
            const id = req.headers.room_instance_id;
            switch (req.url) {
                case "/registerServer":
                    heartbeat = JSON.parse(Buffer.concat(bytes));
                    assert.equal(heartbeat.deploymentId, deploymentId);
                    assert.equal(heartbeat.consensusProtocol, 3);
                    assert.equal(heartbeat.consensusPort, heartbeat.webSocketsPort);
                    assert.ok(!heartbeat.consensusOnly);
                    capacityProbe?.heartbeat(heartbeat.load, heartbeat.consensusFull);
                    result = { registration, deploymentId, acceptingRooms: true, instanceId: heartbeat.instanceId };
                    break;
                case "/reportTraffic":
                    assert.equal(heartbeat.instanceId, req.headers.relay_instance_id);
                    capacityProbe?.traffic(JSON.parse(Buffer.concat(bytes)).rooms);
                    break;
                case "/registerRoom":
                case "/registerRoomAgain":
                    active.add(id);
                    result = { held: true };
                    break;
                case "/unregisterRoom":
                    active.delete(id);
                    result = { closed: true };
                    break;
                case "/consensus/traffic":
                    assert.equal(heartbeat.instanceId, req.headers.relay_instance_id);
                    assert.match(id, /^consensus-3-[0-9a-f]{32}$/);
                    usage.set(id, [+req.headers.bytes_in, +req.headers.bytes_out]);
                    break;
                case "/updateConnectionCount": break;
                default: res.statusCode = 404;
            }
            res.setHeader("Content-Type", "application/json");
            res.end(JSON.stringify(result));
        } catch (e) { fault = e; res.writeHead(500).end(); }
    });
    async function close() {
        if (closed) return;
        closed = true;
        try {
            if (child?.pid && child.exitCode == null && !child.signalCode) {
                if (process.platform === "win32") {
                    try {
                        execFileSync("taskkill.exe", ["/PID", String(child.pid), "/T", "/F"],
                            { windowsHide: true, stdio: "ignore", timeout: 5000 });
                    } catch { child.kill(); }
                } else child.kill();
                await exited;
            }
        } finally {
            directory.closeAllConnections();
            directory.close();
            rmSync(dir, { recursive: true, force: true, maxRetries: 3 });
        }
        if (fault) throw fault;
    }

    try {
        const env = Object.fromEntries(Object.entries(process.env).filter(([key]) =>
            /^(PATH|SystemRoot|TEMP|TMP|DOTNET_ROOT|HOME|USERPROFILE|LOCALAPPDATA|PURR_HIDDEN|PURR_EXTERNAL_DIRS)$/i.test(key)));
        if (!binary) {
            const out = join(dir, "host");
            const name = existsSync(resolve(site, "relay/PurrRelay/PurrRelay.csproj")) ? "PurrRelay" : "PurrLay";
            execFileSync("dotnet", ["publish", resolve(site, "relay", name), "-c", "Release", "-o", out,
                "-v:q"], { windowsHide: true, timeout: 120000, stdio: "pipe", maxBuffer: 8 * 1024 * 1024 });
            binary = join(out, name + ".dll");
        }
        directory.listen(0, ip);
        await once(directory, "listening");
        const [port, webSocketsPort, bridge, signal] = await ports(false);
        const [v1, udpPortV2, ice] = await ports(true);
        const control = "http://" + ip + ":" + port;
        const registry = "http://" + ip + ":" + directory.address().port;
        // The Linux capacity check can reserve a distinct CPU pair for the
        // relay. taskset execs dotnet in place, preserving PID and teardown.
        const command = capacityProbe?.cpus ? ["taskset", "-c", capacityProbe.cpus, "dotnet"] : ["dotnet"];
        child = spawn(command[0], [...command.slice(1), resolve(binary)], { cwd: dir, windowsHide: true, timeout: 300000,
            stdio: ["ignore", "pipe", "pipe"], env: { ...env, HOST: ip, HOST_DOMAIN: ip, HOST_ENDPOINT: control,
                HOST_REGION: "france", HOST_SSL: "false", PORT: port, SECRET: secret, BALANCER_URL: registry,
                RELAY_CONSENSUS_INTEGRATED: "1", RELAY_LISTEN_LOOPBACK: "true", RELAY_DEPLOYMENT_ID: deploymentId,
                RELAY_CONSENSUS_ROOMS: rooms, RELAY_CONSENSUS_SEATS: seats, RELAY_CONSENSUS_MIB: mib,
                ...(early !== undefined && { RELAY_CONSENSUS_EARLY_SENDS: early }),
                ...(capacityProbe && { RELAY_CPU_SOURCE: "process" }),
                WEBSOCKETS_PORT: webSocketsPort, UDP_PORT: v1, UDP_PORT_V2: udpPortV2, WEBRTC_UDP_PORT: ice,
                WEBRTC_BIND_ADDRESS: ip, WEBRTC_ENABLED: gateway ? "true" : "false",
                WEBRTC_GATEWAY_PATH: gateway ? resolve(gateway) : undefined,
                PURR_WEBRTC_BRIDGE_ADDRESS: ip + ":" + bridge, WEBRTC_HTTP_ADDRESS: ip + ":" + signal } });
        for (const stream of [child.stdout, child.stderr])
            stream.on("data", data => { logs = (logs + data).slice(-4096).replaceAll(secret, "[redacted]"); });
        exited = once(child, "close");
        const request = (path, method, extra = {}) => fetch(control + path, { method, headers: { ...headers, ...extra },
            redirect: "error", signal: AbortSignal.timeout(6000) });
        const status = async () => (await request("/admin/status", "GET")).json();
        const deadline = Date.now() + 25000;
        while (true) {
            if (fault) throw fault;
            if (child.exitCode != null || Date.now() > deadline) throw Error("Combined listener did not start. " + logs);
            if (heartbeat && (await status().catch(() => null))?.ready) break;
            await wait(100);
        }
        const { instanceId } = heartbeat;
        assert.match(instanceId, /^[0-9a-f]{32}$/);
        assert.equal(heartbeat.webSocketsPort, webSocketsPort);
        if (gateway) assert.ok((await status()).ready);
        return {
            webSocketsPort, udpPortV2, control, instanceId, webRtcUrl: control + "/webrtc/offer", usage, active,
            close, status, request, secret, pid: child.pid,
            async grant({ name, build, create, players = 8, ticks = 216000 }) {
                const reply = await request("/consensus/" + (create ? "allocate" : "join"), "GET", {
                    name: "p:trial:" + name, build, region: "france", protocol: "3", max_players: String(players), max_ticks: String(ticks) });
                if (reply.status !== 200) throw Error("Consensus admission returned " + reply.status + ". " + logs);
                const grant = await reply.json();
                assert.match(grant.udpTlsSha256, /^[0-9a-f]{64}$/);
                return { ...grant, udpPortV2, host: ip, webSocketsPort, roomName: name };
            },
        };
    } catch (e) { await close(); throw e; }
}
