// Add Cheetah to a project of ordinary Unity colliders, then make its first prefab simulated.
// node unity/tests/first-build.mjs --editor <Unity> --purr <purr> --work <scratch> [--instances 3000] [--packaged]
// (--packaged: the prefab is a package's, com.studio.rocks, in the project's Packages folder)
import { closeSync, copyFileSync, existsSync, mkdirSync, openSync, readFileSync, readdirSync, readSync, rmSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { arguments_, copyProject, explain, launch, repository, tools } from "./batch.mjs";
import { seedObjects } from "./first-build/objects.mjs";

const usage = "node unity/tests/first-build.mjs --editor <Unity> --purr <purr> --work <scratch> [--instances N] [--simulated] [--packaged] [--profile] [--engine-from <work>] [--physics-from <work>]";
const options = arguments_(["--editor", "--purr", "--work", "--limit", "--instances", "--engine-from", "--physics-from"], ["--simulated", "--packaged", "--profile"], { limit: "300", instances: "128" }, usage);
const { editor, purr, limit } = tools(options, usage);
const count = Number(options.instances);
if (!Number.isSafeInteger(count) || count < 1 || count > 100000) throw Error(usage);
const source = resolve(options.work, "fixture", "FirstBuild");
rmSync(source, { recursive: true, force: true });
const home = options.packaged ? "Packages/com.studio.rocks" : "Assets";
for (const dir of ["Assets/Editor", "ProjectSettings", "Packages", home]) mkdirSync(join(source, dir), { recursive: true });
writeFileSync(join(source, "Packages/manifest.json"), JSON.stringify({ dependencies: { "com.unity.modules.physics": "1.0.0" } }));
if (options.packaged) writeFileSync(join(source, home, "package.json"), JSON.stringify({ name: "com.studio.rocks", version: "1.0.0" }));
copyFileSync(join(repository, "unity/tests/first-build/Probe.cs"), join(source, "Assets/Editor/Probe.cs"));
writeFileSync(join(source, "Assets/Editor/Probe.asmdef"), JSON.stringify({
    name: "Identities.EditorTests", references: ["PurrNet.Cheetah.Editor", "PurrNet.Cheetah.Runtime"], includePlatforms: ["Editor"],
}));
const rock = join(repository, "unity/Physics/Assets/Prefabs/Rock.prefab");
const guid = readFileSync(rock + ".meta", "utf8").match(/guid: (\w+)/)[1];
copyFileSync(rock + ".meta", join(source, home, "Rock.prefab.meta"));
const plain = readFileSync(rock, "utf8").split("--- !u!114")[0].replace(/^  - component: \{fileID: 2000618066080755425\}\r?\n/m, "");
if (options.simulated) copyFileSync(rock, join(source, home, "Rock.prefab"));
else writeFileSync(join(source, home, "Rock.prefab"), plain);
let scene = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n", roots = "";
for (let i = 1; i <= count; i++) {
    scene += `--- !u!1001 &${i}
PrefabInstance:
  m_ObjectHideFlags: 0
  serializedVersion: 2
  m_Modification:
    serializedVersion: 3
    m_TransformParent: {fileID: 0}
    m_Modifications:
    - target: {fileID: 3917099577730611147, guid: ${guid}, type: 3}
      propertyPath: m_LocalPosition.x
      value: ${i * 3}
      objectReference: {fileID: 0}
    m_RemovedComponents: []
    m_RemovedGameObjects: []
    m_AddedGameObjects: []
    m_AddedComponents: []
  m_SourcePrefab: {fileID: 100100000, guid: ${guid}, type: 3}
`;
    roots += `  - {fileID: ${i}}\n`;
}
writeFileSync(join(source, "Assets/Track.unity"), scene + "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n" + roots);
const { copy, work, version } = copyProject(editor, options.work, true, source, purr);
if (!options.simulated) copyFileSync(rock, join(copy, "simulated.txt"));
const prior = folder => folder && resolve(folder, version, "FirstBuild");
const checkObjects = seedObjects(copy, prior(options["engine-from"]), prior(options["physics-from"]));
// Follow the real build log from outside Unity. Keep the handle across the editor's
// cleanup so even the last stages before it unlinks the log are included. A separate
// log for each invocation exposes retries. Times have the sampling interval's precision.
function profile(folder) {
    const logs = new Map(), buffer = Buffer.alloc(65536), events = [];
    function read() {
        if (existsSync(folder)) for (const name of readdirSync(folder)) {
            if (!/^build-[a-f0-9]+\.log$/.test(name) || logs.has(name)) continue;
            try {
                logs.set(name, { fd: openSync(join(folder, name), "r"), rest: "", number: logs.size + 1 });
            } catch (e) { if (e.code !== "ENOENT") throw e; }
        }
        for (const log of logs.values()) {
            let n;
            while ((n = readSync(log.fd, buffer, 0, buffer.length, null)) > 0) {
                const lines = (log.rest + buffer.toString("utf8", 0, n)).split(/\r?\n/);
                log.rest = lines.pop();
                for (const line of lines) {
                    let said;
                    try { said = JSON.parse(line); } catch { continue; } // One object a line
                    if (said.event === "progress") events.push([Date.now(), log.number, said.of ? `${said.step} ${said.done}/${said.of}` : said.step]);
                    else if (said.event === "message") events.push([Date.now(), log.number, said.shown.split("\n")[0]]);
                }
            }
        }
    }
    const timer = setInterval(read, 25);
    return () => {
        clearInterval(timer);
        read();
        for (const log of logs.values()) closeSync(log.fd);
        return events;
    };
}

const stop = options.profile && profile(join(copy, "Library/Purr"));
let ran, events;
try {
    ran = await launch(editor, ["-projectPath", copy, "-executeMethod", "FirstBuild.Run"], {
        log: join(work, "first-build.log"), limit, what: `First build with ${count} instances`,
        env: { PURR_COMMAND: purr },
    });
} finally {
    if (stop) events = stop();
}
const lines = readFileSync(ran.log, "utf8").split(/\r?\n/).filter(l => l.startsWith("[measured] "));
console.log(lines.join("\n"));
if (events) {
    const start = Number(lines.find(l => l.includes("Build start (UTC ms)"))?.split(" ").at(-1));
    const trace = events.map(([time, number, line]) => [time - start, number, line].join("\t"));
    writeFileSync(join(work, "build-phases.tsv"), ["ms\tbuild\tmessage", ...trace].join("\n") + "\n");
    console.log(trace.filter(line => !line.includes("\tcompiling C/C++ ")).join("\n"));
    // A build superseded before Play is discarded and won't show in PurrBuild.Builds.
    if (ran.code === 0 && events.some(([, number]) => number > 1))
        throw Error("The first build triggered another compiler invocation. See build-phases.tsv.");
}
if (ran.code !== 0 || !lines.includes(`[measured] Unity opened ${count} instances`)) throw Error(explain(ran));
checkObjects();
const map = JSON.parse(readFileSync(join(copy, "Library/Purr/unity.json"), "utf8"));
const nodes = map.assets.find(a => a.path === "Assets/Track.unity")?.nodes;
if (nodes?.length !== count + 1 || nodes[count] !== (count === 1 ? "Rock" : `Rock#${count - 1}`))
    throw Error("The running game's map lost prefab instances.");
const text = readFileSync(join(copy, "Library/Purr/prefabs/Assets/Track.unity.tprefab"), "utf8");
if (!text.includes(`localPosition = float3(${count * 3},`) || text.split("Box3D.Body {").length !== count + 1)
    throw Error("The level lost a simulated body or its position override.");
