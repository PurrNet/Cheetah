// A real WebGL player behind a test-only HTTPS origin. Chrome trusts just
// the ephemeral local certificate. No project key or service is required.
import assert from "node:assert/strict";
import { spawn, execFileSync } from "node:child_process";
import { createHash, X509Certificate } from "node:crypto";
import { mkdtempSync, readFileSync, rmSync } from "node:fs";
import { createServer } from "node:https";
import { connect } from "node:net";
import { once } from "node:events";
import { join, resolve } from "node:path";
import { arguments_, fail } from "../../batch.mjs";
import { combinedRelay } from "../combined-relay.mjs";

const usage = "node unity/tests/consensus/browser/run.mjs --player <WebGL folder> --site <website> --gateway <PurrLay.WebRtcGateway> --browser <Chrome>";
const args = arguments_(["--player", "--site", "--gateway", "--browser"], [], {}, usage);
if (process.env.PURR_HIDDEN !== "1" || process.env.PURR_EXTERNAL_DIRS || process.env.FLY_APP_NAME ||
    !args.player || !args.site || !args.gateway || !args.browser) fail(usage);
const site = resolve(args.site), gateway = resolve(args.gateway);
const folder = resolve(args.player);
const expectedBuild = readFileSync(join(folder, "../project-browser/Library/PurrPlayer/web/player.simulation"), "utf8").split("\n")[0];
process.env.PURR_WEB_PLAYER = folder;
delete process.env.PURR_MATCH_RECORD;
const { default: asset } = await import("../../web_player.mjs");
const work = mkdtempSync(join(folder, "../browser-check-"));
const cert = join(work, "test.pem"), key = join(work, "test.key");
const html = readFileSync(join(folder, "index.html"), "utf8").replace("<head>", `<head><script>
    function failed(message) { fetch("/failure", { method:"POST", body:String(message).slice(0,512) }); }
    window.alert = failed;
    addEventListener("error", event => failed(event.message));
    addEventListener("unhandledrejection", event => failed(event.reason));
</script>`);
const host = "consensus.test";
const requestBody = async request => {
    const parts = [];
    let length = 0;
    for await (const part of request) {
        length += part.length;
        assert.ok(length <= 128 * 1024);
        parts.push(part);
    }
    return Buffer.concat(parts);
};

async function test(mode, tls, pin) {
    const relay = await combinedRelay({ site, gateway });
    let grantCount = 0, offerCount = 0, upgrades = 0;
    const offerPath = "/relay/" + relay.instanceId + "/webrtc/offer";
    assert.match(offerPath, /^\/relay\/[a-f0-9]{32}\/webrtc\/offer$/);
    const result = Promise.withResolvers();
    const browserError = reason => result.reject(new Error("WebGL " + mode + " trial: " +
        String(reason).replace(/[A-Za-z0-9_]{32,}/g, "[redacted]")));
    const peers = new Set();
    let child, timeout, origin, port;
    async function route(request, response) {
        const path = request.url.split("?")[0];
        response.setHeader("cache-control", "no-store");
        if (path === "/" && request.method === "GET") {
            response.writeHead(200, {
                "content-type": "text/html;charset=utf-8",
                "cross-origin-opener-policy": "same-origin", "cross-origin-embedder-policy": "require-corp",
            });
            return response.end(html);
        }
        if ((path === "/consensus/allocate" || path === "/consensus/join") && request.method === "GET") {
            const create = path === "/consensus/allocate";
            assert.equal(create, ++grantCount === 1);
            assert.ok(create || (mode === "rejoin" && grantCount === 2));
            const { name, protocol, region, build, project_key } = request.headers;
            assert.equal(name, "browser");
            assert.equal(protocol, "3");
            assert.equal(region, create ? "france" : undefined);
            assert.equal(project_key, "pk_pub_" + "b".repeat(64));
            assert.match(build, /^[0-9a-f]{64}$/);
            assert.equal(build, expectedBuild, "The browser must request the simulation registered by its build");
            const grant = await relay.grant({ name, build, create });
            assert.match(grant.ticket, /^[0-9a-f]{64}$/);
            response.writeHead(200, { "content-type": "application/json" });
            return response.end(JSON.stringify({ protocol: 3, roomName: name, build, host,
                ticket: grant.ticket, webSocketsPort: port, webRtcUrl: mode === "ws" || !create ? undefined : origin + offerPath }));
        }
        assert.equal(request.headers.project_key, undefined);
        if (path === offerPath && request.method === "POST") {
            assert.equal(++offerCount, 1);
            if (mode === "fallback") { response.writeHead(503); return response.end(); }
            const offer = await requestBody(request);
            assert.equal(JSON.parse(offer).type, "offer");
            assert.equal(new URL(relay.webRtcUrl).hostname, "127.0.0.1");
            const answer = await fetch(relay.webRtcUrl, { method: "POST", redirect: "error", body: offer,
                headers: { "content-type": "application/json" }, signal: AbortSignal.timeout(5000) });
            assert.equal(answer.status, 200);
            response.writeHead(200, { "content-type": "application/json" });
            return response.end(await answer.text());
        }
        if (path === "/result" || path === "/failure") {
            const body = (await requestBody(request)).toString().slice(0, 512);
            response.end();
            if (path === "/result" && body === "pass") result.resolve();
            else browserError(body);
            return;
        }
        if (!asset(request, response)) { response.writeHead(404); response.end(); }
    }
    const server = createServer(tls, (request, response) => route(request, response).catch(result.reject));
    server.on("upgrade", (request, browser, head) => {
        if (request.url !== "/" || request.headers.project_key || ++upgrades > 1 || mode === "rtc") {
            browser.destroy();
            return browserError("Unexpected WebSocket fallback");
        }
        const target = connect(relay.webSocketsPort, "127.0.0.1");
        peers.add(target); peers.add(browser);
        target.on("error", () => browser.destroy());
        browser.on("error", () => target.destroy());
        browser.on("close", () => target.destroy());
        target.on("close", () => browser.destroy());
        target.write("GET / HTTP/1.1\r\nHost: 127.0.0.1:" + relay.webSocketsPort +
            "\r\nConnection: Upgrade\r\nUpgrade: websocket\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: " +
            request.headers["sec-websocket-key"] + "\r\n\r\n");
        if (head.length) target.write(head);
        target.pipe(browser).pipe(target);
    });
    try {
        server.listen(0, "127.0.0.1");
        await once(server, "listening");
        port = server.address().port;
        origin = "https://" + host + ":" + port;
        child = spawn(resolve(args.browser), ["--headless", "--no-first-run", "--no-default-browser-check",
            "--disable-extensions", "--mute-audio", "--no-proxy-server", "--enable-unsafe-swiftshader",
            "--host-resolver-rules=MAP " + host + " 127.0.0.1", "--ignore-certificate-errors-spki-list=" + pin,
            "--user-data-dir=" + join(work, mode), origin + "/?script=consensus&mode=" + mode],
            { windowsHide: true, stdio: "ignore", timeout: 95000 });
        child.once("error", result.reject);
        child.once("exit", () => browserError("Chrome ended before the player reported a result"));
        timeout = setTimeout(() => browserError(`timeout (${grantCount} grants, ${offerCount} offers, ${upgrades} upgrades)`), 90000);
        await result.promise;
        assert.equal(grantCount, mode === "rejoin" ? 2 : 1);
        assert.equal(offerCount, mode === "ws" ? 0 : 1);
        assert.equal(upgrades, mode === "rtc" ? 0 : 1);
        console.log(mode === "rejoin" ? "WebGL reclaimed the same WebRTC seat over WebSocket."
            : "WebGL " + mode + " finished at verified tick 180 with one grant.");
    } finally {
        clearTimeout(timeout);
        if (child?.pid && child.exitCode == null && child.signalCode == null) {
            const exited = once(child, "exit");
            child.kill();
            await exited;
        }
        for (const peer of peers) peer.destroy();
        server.closeAllConnections();
        server.close();
        await relay.close();
    }
}

try {
    execFileSync("openssl", ["req", "-x509", "-nodes", "-newkey", "rsa:2048", "-keyout", key,
        "-out", cert, "-days", "1", "-subj", "/CN=" + host, "-addext", "subjectAltName=DNS:" + host],
        { stdio: "ignore", windowsHide: true, timeout: 15000 });
    const tls = { cert: readFileSync(cert), key: readFileSync(key) };
    const spki = new X509Certificate(tls.cert).publicKey.export({ type: "spki", format: "der" });
    const pin = createHash("sha256").update(spki).digest("base64");
    for (const mode of ["rejoin", "rtc", "fallback", "ws"]) await test(mode, tls, pin);
} finally {
    rmSync(work, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
}
