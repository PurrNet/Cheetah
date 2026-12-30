// Cold checkout and live external package edits in a disposable Unity project.
import { ok, match } from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { copyFileSync, mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { arguments_, copyProject, explain, launch, repository, tools, withPurrNet } from "./batch.mjs";

const usage = "node unity/tests/shared.mjs --editor <Unity> --purr <purr> --purrnet <PurrNet package> --work <scratch>";
const options = arguments_(["--editor", "--purr", "--purrnet", "--work", "--limit"], [], { limit: "240" }, usage);
const { editor, purr, limit } = tools(options, usage);
const source = resolve(options.work, "fixture", "Shared");
const fixture = join(repository, "compiler/csharp/tests/shared-library");
mkdirSync(join(source, "Assets/Editor"), { recursive: true });
mkdirSync(join(source, "ProjectSettings"), { recursive: true });
copyFileSync(join(repository, "unity/Identities/Assets/csc.rsp"), join(source, "Assets/csc.rsp"));
copyFileSync(join(repository, "unity/tests/shared/Probe.cs"), join(source, "Assets/Editor/Probe.cs"));
copyFileSync(join(fixture, "Rules.cs"), join(source, "Assets/Rules.cs"));
writeFileSync(join(source, "Assets/purr.packages"), "../../combat\n");
const { copy, work } = copyProject(editor, options.work, true, source, purr);
withPurrNet(editor, copy, options.purrnet);
mkdirSync(join(work, "combat"), { recursive: true });
writeFileSync(join(work, "combat/purr.packages"), "package Combat\n");
copyFileSync(join(fixture, "Combat.purr"), join(work, "combat/Combat.purr"));
for (let i = 0; i < 128; i++) {
    writeFileSync(join(work, "combat", "Rule" + i + ".purr"),
        "namespace Combat;\nint Rule" + i + "(int value) { return value + " + i + "; }\n");
}
// What C# can't have of a library is in Unity's C# too, each a declaration that no script can use, and Unity compiles them
writeFileSync(join(work, "combat", "Without.purr"), "namespace Combat;\n"
    + "struct Grid { int[2][3] cells; int kept; bool Full() { return kept > 0; } T Of<T>(T a) { return a; } }\n"
    + "struct Pair<T> { T a; T b; }\nT Same<T>(T a) { return a; }\nint At(Time t) { return 1; }\n");
const env = { PURR_COMMAND: purr, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "" };
// On a clean checkout the generated C# has to exist before the first Unity compile.
const initial = spawnSync(purr, ["unity", "Assets", "-o", "Library/Purr", "--assets", "Assets"],
    { cwd: copy, env: { ...process.env, ...env }, encoding: "utf8", windowsHide: true, timeout: limit * 1000 });
ok(initial.status === 0, [initial.error, initial.stdout, initial.stderr].join("\n"));
// Let Unity compile once, including any domain reload needed to import its first schema.
const warm = await launch(editor, ["-projectPath", copy, "-quit", "-executeMethod", "PurrNet.Cheetah.Editor.PurrBuild.Batch"],
    { what: "Compile clean caller", log: join(work, "initial.log"), env, limit });
if (warm.code !== 0) throw Error(explain(warm));
const probe = await launch(editor, ["-projectPath", copy, "-executeMethod", "SharedProbe.Run"],
    { what: "Shared package edit", log: join(work, "shared.log"), env, limit });
if (probe.code !== 0) throw Error(explain(probe));
const text = readFileSync(probe.log, "utf8");
match(text, /Rules.cs.*CS0117:.*CalculateDamage/);
for (const action of ["rename", "C seen", "repair"]) {
    const line = text.match(new RegExp("Shared " + action + " in [0-9]+ ms"));
    ok(line, "Missing " + action + " result");
    console.log(line[0]);
}
const final = await launch(editor, ["-projectPath", copy, "-quit", "-executeMethod", "PurrNet.Cheetah.Editor.PurrBuild.Batch"],
    { what: "Compile repaired caller", log: join(work, "repaired.log"), env, limit });
if (final.code !== 0) throw Error(explain(final));
ok(!/error (?:P?CS)\d+/.test(readFileSync(final.log, "utf8")), "The repaired caller still failed");
