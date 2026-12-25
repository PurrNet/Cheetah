// Exercise the same scene and prefab files across real package changes. No
// game, project credentials, transport startup or running player is needed.
import assert from "node:assert/strict";
import { copyFileSync, mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { arguments_, copyProject, explain, launch, named, say, tools, withPurrNet } from "../batch.mjs";

named("PurrTransport defaults");
const usage = "node unity/tests/consensus/defaults.mjs --editor <Unity> --purr <purr> --purrnet <package> --work <folder>";
const options = arguments_(["--editor", "--purr", "--purrnet", "--work", "--limit"], ["--clean"], { limit: 300 }, usage);
const { editor, purr, limit } = tools(options, usage);
const source = join(options.work, "TransportDefaults");
mkdirSync(join(source, "Assets/Editor"), { recursive: true });
mkdirSync(join(source, "ProjectSettings"), { recursive: true });
copyFileSync(join(import.meta.dirname, "TransportDefaults.cs"), join(source, "Assets/Editor/TransportDefaults.cs"));
const { work, copy } = copyProject(editor, options.work, options.clean, source, purr);
withPurrNet(editor, copy, options.purrnet);
const path = join(copy, "Packages/manifest.json");
const manifest = JSON.parse(readFileSync(path, "utf8"));
const simulation = "dev.purrnet.cheetah", location = manifest.dependencies[simulation];

async function check(step, installed) {
    if (installed) manifest.dependencies[simulation] = location;
    else delete manifest.dependencies[simulation];
    writeFileSync(path, JSON.stringify(manifest, null, 2) + "\n");
    const result = await launch(editor, ["-projectPath", copy, "-quit", "-executeMethod", "TransportDefaults." + step], {
        log: join(work, step + ".log"), limit, what: step, env: { PURR_COMMAND: purr },
    });
    if (result.code !== 0) throw new Error(explain(result));
    const log = readFileSync(result.log, "utf8");
    assert.ok(log.includes("Transport defaults passed " + step), "No test completion in " + result.log);
    assert.doesNotMatch(log, /warning CS\d+:/);
}

await check("Before", false);
// Strip the new fields between processes so the installed package actually
// deserializes a pre-Consensus object. Keep the explicit zero in the controls.
for (const suffix of ["unity", "prefab"]) {
    const name = "Legacy." + suffix;
    const file = join(copy, "Assets", name);
    const text = readFileSync(file, "utf8");
    assert.equal(text.match(/^  _hostingMode: 0\r?$/gm)?.length, 1, name);
    writeFileSync(file, text.replace(/^  _hostingMode:.*\r?\n/gm, ""));
    // A previous Consensus component can contain two conflicting URLs.
    // Only its existing Master Server should survive the upgrade.
    const old = join(copy, "Assets", "ExplicitConsensus." + suffix);
    const saved = readFileSync(old, "utf8");
    assert.match(saved, /^  _masterServer: http:\/\/127\.0\.0\.1:8080\/\r?$/m);
    writeFileSync(old, saved.replace(/^  _masterServer:/m, "  _consensusUrl: https://old.invalid/\n  _masterServer:"));
}
await check("Installed", true);
await check("Removed", false);
say("Master Server followed both modes, the custom inspector and registration. Saved modes and Master Server overrides survived.");
