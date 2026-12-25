// Build a real Windows player in a disposable project. Only the local
// registration endpoint should receive the throwaway Editor session.
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { createHash, randomBytes } from "node:crypto";
import { copyFileSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { Readable } from "node:stream";
import { pathToFileURL } from "node:url";
import { copyProject, editorVersion, explain, launch, say, tools, withPurrNet } from "../batch.mjs";
import { installPackages } from "./packages.mjs";
import { retain } from "./artifact.mjs";
import { buildRegistry } from "./routes.mjs";
import { simulationIdentity } from "./identity.mjs";

function excludes(bytes, secrets) {
    for (const secret of secrets)
        assert.ok(!bytes.includes(Buffer.from(secret)) && !bytes.includes(Buffer.from(secret, "utf16le")),
            "The player, build log or private library contains confidential build data");
}

// This supervisor owns the fixture sources. Compile them independently.
// The receiver's .bin is never loaded, including when its bytes match.
// `player` is its folder of Library/PurrPlayer.
export function rebuild(copy, work, purr, build, received, secrets, wasm, player = "windows") {
    const root = mkdtempSync(join(copy, "Library/Trusted-"));
    try {
        const source = join(root, "replay.prw");
        const run = spawnSync(purr, ["replay", "Assets", "--assets", "Assets", "--simulation", build, "-o", source],
            { cwd: copy, env: { ...process.env, DATABASE_URL: undefined, DATABASE_DIRECT_URL: undefined,
                PURR_CONSENSUS_PUBLISHER_TOKEN: undefined },
              windowsHide: true, timeout: 240000, encoding: "utf8" });
        if (run.error) throw run.error;
        assert.equal(run.status, 0, run.stderr);
        const bytes = readFileSync(source);
        assert.equal(bytes.toString("latin1", 0, 4), "PRW1");
        assert.equal(bytes.readUInt32LE(12), 0x6d736100);
        assert.equal(bytes.readUInt32LE(8), 0, "The race uses no assets");
        excludes(bytes, [...secrets, copy, work, "Library/Purr", ".pdb", ".purr", "pk_pub_", "pes_", "pcp_"]);
        assert.doesNotMatch(bytes.toString("latin1"), /[a-zA-Z]:[\\/](?:Users|wkspaces)[\\/]/i);
        assert.ok(bytes.equals(received.bytes), "Transfer differs from the independent local build");
        const producer = readFileSync(join(copy, "Library/PurrPlayer", player, "made-by"), "utf8");
        const artifact = retain(work, source);
        assert.equal(artifact.sha256, received.sha256);
        assert.equal(artifact.size, received.size);
        return { ...artifact, producer, build, capacity: 8, wasm };
    } finally { rmSync(root, { force: true, recursive: true }); }
}

function prepare(options, usage, role) {
    const { editor, purr, limit } = tools(options, usage, !!options["cheetah-tag"]);
    assert.ok((options.purrnet || options["purrnet-tag"]) && process.platform === "win32", usage);
    if (options["purrnet-tag"]) {
        mkdirSync(resolve(options.work), { recursive: true });
        mkdirSync(join(resolve(options.work), editorVersion(editor)));
    }
    const { copy, work } = copyProject(editor, options.work, options.clean, join(import.meta.dirname, "project"), purr, role);
    const packages = options["purrnet-tag"] ? installPackages(editor, copy, work, options) : null;
    if (!packages) withPurrNet(editor, copy, options.purrnet);
    mkdirSync(join(copy, "Assets/Editor"), { recursive: true });
    copyFileSync(join(import.meta.dirname, "PlayerRegistration.cs"), join(copy, "Assets/Editor/PlayerRegistration.cs"));
    return { editor, purr, limit, copy, work, packages };
}

async function compile({ editor, purr, limit, copy, work, packages }, { env, project, publisher, secrets, method, retry }) {
    // The local service can hold a database URL and a wrapping key. Unity
    // needs just a throwaway publisher credential for the player step.
    const unset = Object.fromEntries(Object.keys(process.env)
        .filter(key => /^(?:PG|POSTGRES|DATABASE|REDIS|SUPABASE|PURR_TRIAL_|FLY_|RELAY_|PURR_CONSENSUS_|CONSENSUS_)|(?:^|_)(?:DB|DATABASE|SECRET|TOKEN|PASSWORD|PRIVATE_KEY)(?:_|$)/i.test(key))
        .map(key => [key, undefined]));
    for (const [step, entry] of [["game", "PurrNet.Cheetah.Editor.PurrBuild.Batch"], ["player", method]]) {
        const run = await launch(editor, ["-projectPath", copy, "-quit", "-executeMethod", entry], {
            log: join(work, step + ".log"), limit, what: step,
            env: { ...unset, ...packages?.env, ...env, PURR_CONSENSUS_TEST_PROJECT: project, PURR_COMMAND: purr ?? "",
                PURR_CONSENSUS_PUBLISHER_TOKEN: step === "player" ? publisher : undefined,
                PURR_CONSENSUS_TEST_PUBLISHER_SHA256: step === "player" && publisher
                    ? createHash("sha256").update(publisher).digest("hex") : undefined,
                PURR_CONSENSUS_TEST_LOCAL: retry ? "1" : "0",
                PURR_CONSENSUS_TEST_OUTPUT: join(work, "player/Trial.exe") },
        });
        excludes(readFileSync(run.log), secrets);
        if (run.code !== 0) {
            const key = project ?? env?.PURR_TRIAL_PROJECT;
            throw new Error(key ? explain(run).replaceAll(key, "[project key]") : explain(run));
        }
        if (step === "game") packages?.check();
    }
    const [build, seats] = readFileSync(join(copy, "Library/PurrPlayer/windows/player.simulation"), "utf8").split(/\r?\n/);
    assert.equal(seats, "8");
    if (publisher) {
        for (const file of readdirSync(join(work, "player"), { recursive: true, withFileTypes: true }))
            if (file.isFile()) excludes(readFileSync(join(file.parentPath, file.name)), secrets);
    }
    return { build, seats: Number(seats) };
}

export async function standaloneBuild(options, usage) {
    const setup = prepare(options, usage, "standalone");
    copyFileSync(join(import.meta.dirname, "StandaloneTrial.cs"), join(setup.copy, "Assets/StandaloneTrial.cs"));
    const player = await compile(setup, { secrets: [],
        method: options.integrated ? "PlayerRegistration.Integrated" : "PlayerRegistration.Standalone" });
    assert.equal(player.build, simulationIdentity(setup.copy));
    if (options.integrated) writeFileSync(join(setup.work, "integrated-trial"), player.build);
    else rmSync(join(setup.work, "integrated-trial"), { force: true });
    return { ...player, work: setup.work };
}

// Only --publish in a separate disposable project can use a real CI key.
// The same production player hook handles both builds. A loopback trial
// cannot inherit a real key or authorize the hosted run on different bytes.
export async function pilotBuild(options, usage, credentials) {
    const setup = prepare(options, usage, "standalone");
    const project = credentials?.key ?? "pk_pub_" + randomBytes(32).toString("hex");
    const publisher = credentials?.publisher ?? "pcp_" + randomBytes(32).toString("hex");
    copyFileSync(join(import.meta.dirname, "StandaloneTrial.cs"), join(setup.copy, "Assets/StandaloneTrial.cs"));
    copyFileSync(join(import.meta.dirname, "PilotFinish.cs"), join(setup.copy, "Assets/Game/PilotFinish.cs"));
    const local = !credentials && await buildRegistry(project, null, 8, { publisher, register: () => ({}) });
    try {
        const player = await compile(setup, { env: { ...local?.env, PURR_TRIAL_PROJECT: project },
            project: local ? project : undefined, publisher, secrets: [publisher], method: "PlayerRegistration.Pilot" });
        assert.equal(player.build, simulationIdentity(setup.copy));
        if (local) assert.deepEqual(local.registrations, [player.build]);
        rmSync(join(setup.work, "integrated-trial"), { force: true });
        return { ...player, work: setup.work };
    } finally { if (local) local.server.close(); }
}

// Use the local service directly. A successful player build can still be
// metadata-only, so the caller also checks the server's publication record.
export async function publishLocal(options, { port, projectKey, token }) {
    assert.ok(Number.isInteger(port) && port > 0 && port <= 65535, "Expected a loopback service port");
    assert.ok(typeof projectKey === "string" && /^pk_pub_[0-9a-f]{64}$/.test(projectKey), "Expected a public project key");
    assert.ok(typeof token === "string" && /^pcp_[0-9a-f]{64}$/.test(token) && token !== "pcp_" + "0".repeat(64),
        "Expected a disposable CI publisher credential");
    const setup = prepare({ limit: 600, ...options, work: join(options.work, "publish") },
        "Use a Windows batch Editor, installed purr and the local PurrNet test package.", "publish");
    const player = await compile(setup, { env: { PURR_CONSENSUS_TEST_REGISTRY: String(port) },
        project: projectKey, publisher: token, secrets: [token], method: "PlayerRegistration.Publish" });
    assert.equal(player.build, simulationIdentity(setup.copy), "The Editor and published player must use the same simulation");
    return player;
}

// The website's disposable PostgreSQL test can supply an actual dashboard
// credential and registration handler. No endpoint comes from that test.
export async function playerBuild(options, usage, registry) {
    const setup = prepare(options, usage, "build");
    const { purr, copy, work } = setup;
    const project = registry?.projectKey ?? "pk_pub_" + randomBytes(32).toString("hex");
    const publisher = registry?.token ?? (options.ci ? "pcp_" + randomBytes(32).toString("hex") : undefined);
    const secrets = publisher ? [publisher] : [];
    const policy = { projectId: "trial", independentReplay: true, uploadsAvailable: true };
    const service = registry || (options.site && await import(pathToFileURL(resolve(options.site, "src/lib/server/consensus-upload.ts"))));
    const directory = mkdtempSync(join(work, "incoming-"));
    let transfer, received, actor, refused = false;
    const registration = await buildRegistry(project, null, 8, {
        publisher,
        async register(build, headers, body) {
            assert.equal(headers["x-purr-replay-accept"], "wasm-v1");
            if (!service || received) return {}; // A metadata-only website, or one that has the file already
            actor = { projectId: policy.projectId, platform: "windows", build, policy,
                publisher: { kind: publisher ? "ci" : "member", id: "builder", grant: "grant-7" } };
            const previous = transfer?.offer.uploadToken;
            transfer = registry ? await registry.register(new Request("http://127.0.0.1/api/editor/consensus/builds", {
                method: "POST", headers, body,
            })) : service.playerUpload({ ...actor, origin: "player" }, policy, 8 * 1024 * 1024, "wasm-v1");
            assert.equal(transfer.offer.format, "wasm-v1");
            secrets.push(transfer.offer.uploadToken);
            assert.notEqual(transfer.offer.uploadToken, previous);
            return transfer.offer;
        },
        async receive(req, res) {
            assert.ok(transfer && !received, "Unexpected private transfer");
            const request = new Request("http://127.0.0.1" + req.url, {
                method: req.method, headers: req.headers, body: Readable.toWeb(req), duplex: "half" });
            if (options.retry && !refused) {
                // Permission disappears during the first upload. The player
                // should still build, and the next build needs a fresh grant.
                let checks = 0;
                const authorized = async () => ++checks === 1 ? actor : null;
                assert.equal(await transfer.receive(request, authorized, directory), null);
                assert.equal(checks, 2);
                assert.deepEqual(readdirSync(directory), []);
                refused = true;
                res.writeHead(307, { location: "/must-not-follow" });
                res.end();
                return;
            }
            const receive = message => registry ? transfer.receive(message, directory)
                : transfer.receive(message, async () => actor, directory);
            received = await receive(request);
            // Let purr finish its cleanup on refusal. An assertion in the
            // HTTP callback would kill the harness in the middle of its upload.
            if (!received) return res.writeHead(503).end();
            received.bytes = registry?.open ? await registry.open(received.sha256) : readFileSync(received.path);
            assert.ok(Buffer.isBuffer(received.bytes));
            const duplicate = new Request(request.url, { method: "POST", headers: request.headers, body: received.bytes });
            assert.equal(await receive(duplicate), null, "Reused transfer grant");
            res.writeHead(201);
            res.end(received.sha256);
        },
    });
    secrets.push(registration.env.PURR_CONSENSUS_TEST_SESSION);
    try {
        const { build } = await compile(setup, { env: registration.env, project, publisher, secrets,
            method: "PlayerRegistration.Build", retry: options.retry });
        assert.equal(refused, !!options.retry);
        assert.deepEqual(registration.registrations, [build, build], "Each player build registers");
        assert.equal(registration.lookups, 8);
        assert.deepEqual(registration.probes, publisher ? { member: 1, denied: 1 } : { member: 0, denied: 0 });
        if (publisher) say("The CI publisher registered only player builds. The Inspector and Play Mode used the Editor session.");
        const managed = join(work, "player/Trial_Data/Managed");
        const assemblies = readdirSync(managed).filter(name => /^PurrNet\..*\.dll$/.test(name));
        assert.ok(assemblies.includes("PurrNet.Cheetah.Transports.dll"));
        for (const name of assemblies) {
            const bytes = readFileSync(join(managed, name));
            for (const marker of ["PurrConsensusRegistration", "PurrServices.editorSession:", "/api/editor/consensus/builds",
                                  "/api/editor/consensus/replay", "/api/editor/consensus/player", "x-purr-upload",
                                  "PURR_CONSENSUS_PUBLISHER_TOKEN", ...secrets])
                assert.ok(!bytes.includes(Buffer.from(marker)) && !bytes.includes(Buffer.from(marker, "utf16le")),
                    "Editor-only registration leaked into " + name);
        }
        say("The player registered its compiled simulation using the build profile. No registration code in the player.");
        if (!service) return null;
        assert.ok(received, "The website did not accept the player build. Check the private worker and its local backend.");
        assert.equal(readdirSync(directory).length, registry?.open ? 0 : 1);
        const wasm = await import(pathToFileURL(resolve(options.site, "src/lib/server/consensus-wasm.mjs")));
        const artifact = rebuild(copy, work, purr, build, received, [project, ...secrets], wasm);
        if (refused) say("A revoked transfer left no bytes. The next player build obtained a new grant.");
        say("One accepted transfer matched an independent stripped build (" + received.size + " bytes).");
        return artifact;
    } finally {
        registration.server.close();
        registration.server.closeAllConnections();
        rmSync(directory, { force: true, recursive: true });
    }
}
