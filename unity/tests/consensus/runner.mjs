// A PurrRunner's own Consensus rooms in a Unity project, with no PurrNet network: the mode a project gets, a room
// opened in Play whose build the editor registers, a player build registered as it's made with the file its matches are
// watched with, two of that player in one room that goes on when the one that opened it leaves, and builds that aren't
// registered, which are made and say why. The balancer, the relay and purrnet.dev are this machine's
// (platform/tests/consensus_local.mjs and consensus_replays.mjs). Without --purrnet the project has only this package, which signs in,
// links and registers by itself.
import assert from "node:assert/strict";
import { randomBytes } from "node:crypto";
import { cpSync, existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { createConsensus } from "../../../platform/tests/consensus_local.mjs";
import { consensusBuilds } from "../../../platform/tests/consensus_replays.mjs";
import { arguments_, copyProject, explain, fail, launch, named, results, say, tools, withPurrNet } from "../batch.mjs";

named("Runner rooms");
const usage = "node unity/tests/consensus/runner.mjs --editor <Unity> --purr <purr> --work <folder> [--purrnet <package>] [--clean] [--only new,account,play,player,refused,old]";
const options = arguments_(["--editor", "--purr", "--purrnet", "--work", "--limit", "--only"], ["--clean"], { limit: 600 }, usage);
const { editor, purr, limit } = tools(options, usage);
const steps = (options.only ?? "new,account,play,player,refused,old").split(",");
const here = join(import.meta.dirname, "runner");
const source = join(options.work, "RunnerRooms");
rmSync(source, { recursive: true, force: true });
mkdirSync(join(source, "Assets/Editor"), { recursive: true });
mkdirSync(join(source, "ProjectSettings"), { recursive: true });
cpSync(join(here, "RunnerSetup.cs"), join(source, "Assets/Editor/RunnerSetup.cs"));
if (options.purrnet) cpSync(join(here, "HostedSetup.cs"), join(source, "Assets/Editor/HostedSetup.cs"));
writeFileSync(join(source, "Assets/Editor/RunnerRooms.Editor.asmdef"), JSON.stringify({ name: "RunnerRooms.Editor",
    references: ["PurrNet.Cheetah.Editor", "PurrNet.Cheetah.Runtime", "PurrNet.Cheetah.Api", ...options.purrnet ? ["PurrNet.Runtime"] : []], includePlatforms: ["Editor"] }) + "\n");
const { work, copy } = copyProject(editor, options.work, options.clean, source, purr);
if (options.purrnet) withPurrNet(editor, copy, options.purrnet);
const settings = join(copy, "ProjectSettings/PurrCheetahProject.asset");

const project = "pk_pub_" + randomBytes(32).toString("hex");
const account = "pk_" + randomBytes(32).toString("hex");
const session = options.purrnet ? "pes_" + randomBytes(32).toString("hex") : account; // PurrServices' or this package's own
const lay = await createConsensus({ projects: [project], registered: [], kept: ["unlinked:", "kept"] });
let asked = 0;
const site = await consensusBuilds({ tokens: { [session]: "builder" }, projects: [project], registered: lay.registered,
    other(request, body, answer) {
        if (!request.url.startsWith("/api/projects")) return answer(404, { error: "Not here" });
        if (request.headers.authorization !== "Bearer " + account) return answer(401, { error: "Authentication required" });
        if (request.method === "GET") return answer(200, { projects: [{ id: "a", name: "Mine", publicKey: "pk_pub_" + "b".repeat(64), role: "owner" },
            { id: "b", name: "No key", publicKey: null, role: "owner" }, { id: "c", name: "A team's", publicKey: project, role: "member" }] });
        asked++;
        if (asked === 1) return answer(201, { project: { id: "c", name: JSON.parse(body).name, publicKey: project }, url: null });
        if (asked === 2) return answer(400, { error: "You have used your 1 free projects. A new project needs a plan.", code: "free_limit" });
        return answer(401, { error: "Authentication required" });
    } });
const env = {
    PURR_COMMAND: purr, PURR_RELAY: lay.url, PURR_CONSENSUS_TEST_PROJECT: project, PURR_CONSENSUS_TEST_SESSION: session,
    PURR_CONSENSUS_TEST_REGISTRY: new URL(site.at).port, PURR_CONSENSUS_PUBLISHER_TOKEN: undefined,
    PURR_ROOMS_PLAYER: join(work, "player/Rooms.exe"), PURR_ROOMS_FOLDER: work,
};

// Fails on a warning of the package's, but where the test asks for them
async function step(name, method, more = {}, quit = ["-quit"], warns = false) {
    const result = await launch(editor, ["-projectPath", copy, ...quit, "-executeMethod", method], { log: join(work, name + ".log"), limit, what: name, env: { ...env, ...more } });
    if (result.code !== 0) fail(explain(result));
    const log = readFileSync(result.log, "utf8");
    const warnings = [...new Set(log.match(/^.*(?:warning CS|isn't registered for Consensus|can't be watched|has no copy of the code).*$/gm) ?? [])];
    if (warnings.length && !warns) fail(`${name} warned:\n${warnings.join("\n")}`);
    if (/^(?:Runner|Hosted)Setup\./.test(method)) assert.ok(log.includes("Runner rooms passed " + method.split(".")[1]), result.log);
    assert.ok(!log.includes(session), `The sign-in is in ${result.log}`);
    return warnings;
}

if (steps.includes("new")) {
    rmSync(settings, { force: true });
    await step("new", "RunnerSetup.New");
    const saved = readFileSync(settings, "utf8");
    writeFileSync(settings, saved.replace(/projectKey:.*/, "projectKey: pk_kept").replace(/region:.*/, "region: france"));
    await step("kept", "RunnerSetup.Kept");
    writeFileSync(settings, saved);
} else {
    writeFileSync(settings, readFileSync(join(work, "new-settings.asset")));
}
cpSync(settings, join(work, "new-settings.asset"));
if (steps.includes("account")) {
    await step("account", "RunnerSetup.Account", { PURR_CONSENSUS_TEST_SESSION: undefined, PURR_ROOMS_ACCOUNT: account }, []);
    assert.equal(asked, 3);
    writeFileSync(settings, readFileSync(join(work, "new-settings.asset")));
    say("Signed in and linked a project with no PurrNet window");
}
mkdirSync(join(copy, "Assets/Game"), { recursive: true });
mkdirSync(join(copy, "Assets/Tests"), { recursive: true });
for (const file of ["Lobby.cs", "Placed.cs", "RunnerPlayer.cs"]) cpSync(join(here, file), join(copy, "Assets/Game", file));
for (const file of ["RunnerTests.cs", "RunnerTests.Session.cs"]) cpSync(join(here, file), join(copy, "Assets/Tests", file));
if (options.purrnet) cpSync(join(here, "ManagerTests.cs"), join(copy, "Assets/Tests/ManagerTests.cs"));
const consensus = join(import.meta.dirname, "project/Assets");
cpSync(join(consensus, "csc.rsp"), join(copy, "Assets/csc.rsp"));
const asmdef = (name, references, more = {}) => JSON.stringify({ name, references, allowUnsafeCode: true, ...more }, null, 4) + "\n";
writeFileSync(join(copy, "Assets/Game/RunnerRooms.asmdef"), asmdef("RunnerRooms",
    ["PurrNet.Runtime", "PurrNet.Cheetah.Api", "PurrNet.Cheetah.Runtime", "Unity.Mathematics"]));
writeFileSync(join(copy, "Assets/Tests/RunnerRooms.Tests.asmdef"), asmdef("RunnerRooms.Tests",
    ["UnityEngine.TestRunner", "UnityEditor.TestRunner", "RunnerRooms", "PurrNet.Cheetah.Api", "PurrNet.Cheetah.Runtime", "PurrNet.Runtime"],
    { overrideReferences: true, precompiledReferences: ["nunit.framework.dll"], autoReferenced: false, defineConstraints: ["UNITY_INCLUDE_TESTS"] }));

if (["play", "player", "refused"].some(s => steps.includes(s))) await step("scenes", "RunnerSetup.Scenes");
if (["play", "player", "refused"].some(s => steps.includes(s))) await step("game", "PurrNet.Cheetah.Editor.PurrBuild.Batch");
if (steps.includes("play")) {
    const file = join(work, "play-results.xml");
    rmSync(file, { force: true });
    const run = await launch(editor, ["-projectPath", copy, "-runTests", "-testPlatform", "PlayMode", "-testResults", file], { log: join(work, "play.log"), limit, what: "play", env });
    const said = results(file);
    if (!said || said.failed || !said.total || said.passed !== said.total) fail(`${said?.failures.join("\n") ?? "no results"}\n${explain(run)}`);
    assert.equal(lay.registered.length, 1, "The editor registers its build once");
    say(`${said.passed} Play tests passed`);
}
if (steps.includes("player")) {
    lay.registered.length = 0;
    await step("player", "RunnerSetup.Player");
    assert.equal(lay.registered.length, 1, "The player's build is registered");
    assert.deepEqual(site.stored(), [{ build: lay.registered[0], platform: { win32: "windows", darwin: "macos" }[process.platform] ?? "linux", projectKey: project }]);
    assert.deepEqual(site.sources().map(s => [s.build, s.assets]), [[lay.registered[0], []]], "Its code is sent, and no other file");
    rmSync(join(work, "code.txt"), { force: true });
    const [opened, joined] = await Promise.all(["opens", "joins"].map(role => launch(env.PURR_ROOMS_PLAYER, [],
        { log: join(work, role + ".log"), limit: 90, what: "the player that " + role, env: { ...env, PURR_ROOMS_ROLE: role } })));
    for (const one of [opened, joined]) if (one.code !== 0) fail(readFileSync(one.log, "utf8").split(/\r?\n/).filter(l => /Purr|Runner rooms|Exception/.test(l)).join("\n") || one.log);
    say("Two built players met in a room, and it went on when the one that opened it left");
}
// A build that isn't registered is made, by either way its matches meet, and a warning says why with what to set
if (steps.includes("refused")) {
    const twice = !!options.purrnet; // The runner's own rooms, then a PurrTransport's
    lay.registered.length = 0;
    site.answer(500);
    if (twice) site.answer(502);
    const down = await step("refused", (twice ? "HostedSetup" : "RunnerSetup") + ".Refused", {}, undefined, true);
    assert.equal(down.length, twice ? 2 : 1, down.join("\n"));
    assert.match(down[0], /so Session\.Open\(\) will be refused in it\. purrnet\.dev answered HTTP 500\..*Hosting Mode/);
    if (twice) assert.match(down[1], /so its PurrTransport can't open a room\. purrnet\.dev answered HTTP 502\..*Hosting Mode/);
    const lobby = join(copy, "Assets/Game/Lobby.cs"), text = readFileSync(lobby, "utf8"), before = site.requests.length;
    writeFileSync(lobby, text.replace("maxPlayers = 8", "maxPlayers = 100"));
    const many = await step("many", "RunnerSetup.Refused", {}, undefined, true);
    writeFileSync(lobby, text);
    assert.equal(many.length, 1, many.join("\n"));
    assert.match(many[0], /Consensus takes 2 to 64 players\. Set Max players in Project Settings > PurrNet Cheetah > Match/);
    assert.equal(site.requests.length, before, "Nothing is asked for a build no room can hold");
    assert.deepEqual(lay.registered, []);
    site.refuse("source-v1");
    const uncoded = await step("uncoded", "RunnerSetup.Refused", {}, undefined, true);
    assert.equal(uncoded.length, 1, uncoded.join("\n"));
    assert.match(uncoded[0], /^Purr: The build is registered and its matches can be watched, but purrnet\.dev has no copy of the code they run.* \(HTTP 503\)\. Build again to send it\./);
    assert.equal(lay.registered.length, 1, "Its rooms open all the same");
    say("Builds that aren't registered are made, and say why");
}
if (steps.includes("old")) {
    rmSync(settings, { force: true });
    const room = join(copy, "Assets/Room.unity");
    if (!existsSync(room)) fail("--only old needs the player step's scene");
    writeFileSync(room, readFileSync(room, "utf8").replace(/^  (?:hostingMode|region):.*\r?\n/gm, ""));
    await step("old", "RunnerSetup.Old");
}
lay.close();
await site.close();
say("passed");
