import assert from "node:assert/strict";
import { createHash, randomBytes } from "node:crypto";
import { copyFileSync, mkdirSync, readFileSync, readdirSync } from "node:fs";
import { join } from "node:path";
import { arguments_, copyProject, explain, launch, needsModule, tools, withPurrNet } from "../../batch.mjs";
import { rebuild } from "../player-build.mjs";
import { buildRegistry } from "../routes.mjs";

const usage = "node unity/tests/consensus/browser/build.mjs --editor <Unity> --purr <purr> --purrnet <package> --work <folder>";
const args = arguments_(["--editor", "--purr", "--purrnet", "--work", "--limit"], [], { limit: 900 }, usage);
const { editor, purr, limit } = tools(args, usage);
needsModule(editor, "WebGLSupport", "Web Build Support", "a player for the web");
const { copy, work } = copyProject(editor, args.work, false, join(import.meta.dirname, "../project"), purr, "browser");
withPurrNet(editor, copy, args.purrnet);
mkdirSync(join(copy, "Assets/Editor"), { recursive: true });
copyFileSync(join(import.meta.dirname, "BuildBrowser.cs"), join(copy, "Assets/Editor/BuildBrowser.cs"));
copyFileSync(join(import.meta.dirname, "BrowserTrial.cs"), join(copy, "Assets/BrowserTrial.cs"));
const project = "pk_pub_" + "b".repeat(64), publisher = "pcp_" + randomBytes(32).toString("hex");
const player = join(work, "webgl");
const uploadToken = randomBytes(32).toString("hex");
let received;
const registry = await buildRegistry(project, null, 8, {
    publisher, platform: "web",
    register(build, headers) {
        assert.equal(headers["x-purr-replay-accept"], "wasm-v1");
        return { format: "wasm-v1", independentReplay: true, uploadsAvailable: true, platform: "web",
            uploadToken, uploadLimit: 8 * 1024 * 1024 };
    },
    async receive(req, res) {
        assert.ok(!received, "WebGL sent the replay file twice");
        assert.equal(req.headers["x-purr-upload"], uploadToken);
        assert.equal(req.headers["x-purr-format"], "wasm-v1");
        const chunks = [];
        for await (const chunk of req) chunks.push(chunk);
        const bytes = Buffer.concat(chunks), sha256 = createHash("sha256").update(bytes).digest("hex");
        assert.equal(req.headers["x-purr-sha256"], sha256);
        received = { build: req.headers.build, bytes, sha256, size: bytes.length };
        res.writeHead(201).end(sha256);
    },
});
const unset = Object.fromEntries(Object.keys(process.env)
    .filter(key => /^(?:PURR_TRIAL_|PURR_CONSENSUS_|CONSENSUS_)|(?:^|_)(?:TOKEN|PASSWORD|PRIVATE_KEY)(?:_|$)/i.test(key))
    .map(key => [key, undefined]));
function checkPrivate(bytes, strings, name) {
    for (const value of strings)
        assert.ok(!bytes.includes(value) && !bytes.includes(Buffer.from(value, "utf16le")),
            "Editor registration leaked into " + name);
}
const credentials = [publisher, uploadToken, registry.env.PURR_CONSENSUS_TEST_SESSION];
try {
    for (const [what, method] of [["game", "PurrNet.Cheetah.Editor.PurrBuild.Batch"], ["browser", "BuildBrowser.Run"]]) {
        const env = { ...unset, ...registry.env, PURR_COMMAND: purr, PURR_BROWSER_TRIAL: player,
            PURR_CONSENSUS_TEST_PROJECT: project, PURR_CONSENSUS_PUBLISHER_TOKEN: what === "browser" ? publisher : undefined,
            PURR_CONSENSUS_TEST_PUBLISHER_SHA256: createHash("sha256").update(publisher).digest("hex") };
        const run = await launch(editor, ["-projectPath", copy, "-buildTarget", "WebGL", "-quit", "-executeMethod", method],
            { what, limit, env, log: join(work, what + ".log") });
        checkPrivate(readFileSync(run.log), credentials, what + ".log");
        if (run.code !== 0) throw new Error(explain(run));
    }
    const metadata = join(copy, "Library/PurrPlayer/web");
    const [build, seats, producer, ...rest] = readFileSync(join(metadata, "player.simulation"), "utf8").split("\n");
    assert.deepEqual(registry.registrations, [build]);
    assert.equal(registry.lookups, 0);
    assert.equal(seats, "8");
    assert.equal(rest.length, 0);
    assert.ok(producer && producer === readFileSync(join(metadata, "made-by"), "utf8"));
    for (const name of readdirSync(player, { recursive: true, withFileTypes: true })) {
        if (!name.isFile()) continue;
        const bytes = readFileSync(join(name.parentPath, name.name));
        checkPrivate(bytes, [...credentials, "PURR_CONSENSUS_PUBLISHER_TOKEN",
            "/api/editor/consensus/builds", "/api/editor/consensus/player"], name.name);
    }
    assert.ok(received, "The WebGL build did not send its replay file");
    assert.equal(received.build, build);
    assert.ok(!readdirSync(join(copy, "Library")).some(name => name.startsWith("PurrReplay-")));
    rebuild(copy, work, purr, build, received, [project, ...credentials], undefined, "web");
    console.log("WebGL registered the player simulation once and sent its replay file, the same as an independent build's (" +
        received.size + " bytes).");
} finally {
    registry.server.close();
    registry.server.closeAllConnections();
}
