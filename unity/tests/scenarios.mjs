// Unity's Play Mode Scenarios (Multiplayer Play Mode) started on a game whose build is owed, whose script changes as
// the scenario starts, and which has errors: Play runs the game as it is now, and Stop stops the main editor
// (scenarios/Probe.cs).
// node unity/tests/scenarios.mjs --editor <Unity> --purr <purr> --work <scratch> [--limit 600] [--clean]
import { copyFileSync, mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { arguments_, builtIn, copyProject, editorVersion, explain, fail, launch, named, repository, say, tools } from "./batch.mjs";

named("unity scenarios");
const usage = "node unity/tests/scenarios.mjs --editor <Unity> --purr <purr> --work <scratch> [--limit <seconds>] [--clean]";
const options = arguments_(["--editor", "--purr", "--work", "--limit"], ["--clean"], { limit: "600" }, usage);
const { editor, purr, limit } = tools(options, usage);

const source = resolve(options.work, "fixture", "Scenarios");
rmSync(source, { recursive: true, force: true });
for (const folder of ["Assets/Editor", "ProjectSettings", "Packages"]) mkdirSync(join(source, folder), { recursive: true });
copyFileSync(join(repository, "unity/tests/scenarios/Probe.cs"), join(source, "Assets/Editor/Probe.cs"));
// (named as a test assembly the package's editor shows its internals to)
writeFileSync(join(source, "Assets/Editor/Probe.asmdef"), JSON.stringify({
    name: "Identities.EditorTests", references: ["PurrNet.Cheetah.Editor", "PurrNet.Cheetah.Runtime", "PurrNet.Cheetah.Api"], includePlatforms: ["Editor"],
}));
writeFileSync(join(source, "Assets/Mover.cs"), `using PurrNet.Cheetah;
using UnityEngine;

public class Mover : SimulatedIdentity
{
    public float speed = 5;

    [Simulate]
    void Move()
    {
        transform.localPosition += new Vector3(1, 0, 0) * speed * Match.deltaTime;
    }
}
`);
// Unity 6000.3 has the scenarios in the editor itself, turned on by the package; before it they are the package's
const [major, minor] = editorVersion(editor).split(".").map(Number);
const playMode = "com.unity.multiplayer.playmode";
writeFileSync(join(source, "Packages/manifest.json"), JSON.stringify({ dependencies: { "com.unity.modules.physics": "1.0.0" } }));
const { copy, work, version } = copyProject(editor, options.work, options.clean, source, purr);
const listed = join(copy, "Packages/manifest.json");
const manifest = JSON.parse(readFileSync(listed, "utf8"));
manifest.dependencies[playMode] = builtIn(editor, playMode, major === 6000 && minor < 3 ? "1.6.1" : "2.0.2");
writeFileSync(listed, JSON.stringify(manifest, null, 2) + "\n");

const ran = await launch(editor, ["-projectPath", copy, "-scenario-probe"], {
    log: join(work, "scenarios.log"), limit, what: `Play Mode Scenarios on Unity ${version}`, env: { PURR_COMMAND: purr },
});
const log = readFileSync(ran.log, "utf8").split(/\r?\n/);
const lines = log.filter((line) => line.startsWith("[scenario] "));
for (const line of lines) say(line.slice("[scenario] ".length));
if (ran.code !== 0 || !lines.includes("[scenario] all passed")) fail(`${ran.code === "time" ? `ended after ${limit} seconds` : `the editor ended with ${ran.code}`}.\n${explain(ran)}`);
// The editor plays whether the game in it does or not
const stopped = log.findIndex((line) => line.startsWith("Purr: the game didn't start"));
if (stopped >= 0) fail(`Play began and the game didn't:\n${log.slice(0, stopped + 1).filter((line) => /^purr: |^Purr: /.test(line)).slice(-5).join("\n")}`);
say(`passed in ${ran.seconds} s`);
