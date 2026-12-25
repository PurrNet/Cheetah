// Assemble a fresh project from the arena's project settings, assembly definitions and loopback adapter.
import { cpSync, mkdirSync, mkdtempSync, readdirSync } from "node:fs";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { project, stagePurr } from "../demo.mjs";
import { copyProject, explain, launch, named, results, withPurrNet } from "../tests/batch.mjs";
import { freePort } from "../../tools/test_program.mjs";

named("Expedition");
const pair = process.argv.includes("--pair");
const [editor, network, command] = process.argv.slice(2).filter(arg => arg !== "--pair");
if (!editor || !network) throw Error("node unity/Expedition/run.mjs <Unity executable> <Assets/PurrNet> [installed purr]");
const purr = command ? resolve(command) : stagePurr();
const here = fileURLToPath(new URL(".", import.meta.url));
const root = mkdtempSync(join(tmpdir(), "exp-"));
const source = join(root, "source", "Expedition");
const assets = join(source, "Assets");
mkdirSync(assets, { recursive: true });
cpSync(join(project, "ProjectSettings"), join(source, "ProjectSettings"), { recursive: true });
cpSync(join(project, "Packages", "manifest.json"), join(source, "Packages", "manifest.json"));
cpSync(join(project, "Assets", "csc.rsp"), join(assets, "csc.rsp"));
cpSync(join(project, "Assets", "Network"), join(assets, "Network"), { recursive: true });
for (const part of ["Game", "Menu", "Editor", "Tests"]) {
    cpSync(join(here, part), join(assets, part), { recursive: true });
    if (part === "Editor") continue;
    const demo = join(project, "Assets", part);
    for (const name of readdirSync(demo).filter(f => f.endsWith(".asmdef")))
        cpSync(join(demo, name), join(assets, part, name));
}
const { work, copy } = copyProject(editor, root, false, source, purr);
withPurrNet(editor, copy, network);
console.log("Disposable project", copy);
async function run(what, args, folder = copy, env = {}) {
    const ran = await launch(editor, ["-projectPath", folder, ...args],
        { what, log: join(work, what + ".log"), limit: 420, env: { PURR_COMMAND: purr, ...env } });
    if (ran.code !== 0) throw Error(explain(ran));
}
await run("scene", ["-quit", "-executeMethod", "ExpeditionSetup.Make"]);
const build = ["-quit", "-executeMethod", "PurrNet.Cheetah.Editor.PurrBuild.Batch"];
await run("game", build);

async function play(role, folder, filter, port = "") {
    const xml = join(work, role + ".xml");
    await run(role, ["-runTests", "-testPlatform", "PlayMode", "-testFilter", filter, "-testResults", xml],
        folder, { ARCHIVE_ROLE: role, ARCHIVE_SYNC: work, ARCHIVE_PORT: port });
    const report = results(xml);
    if (!report?.passed || report.passed !== report.total) throw Error(JSON.stringify(report));
    console.log(role, report);
}
await play("solo", copy, "ArchiveTests");
if (pair) {
    const guest = join(work, "Guest");
    for (const name of ["Assets", "ProjectSettings", "Packages", "UserSettings"])
        cpSync(join(copy, name), join(guest, name), { recursive: true });
    await run("guest-build", build, guest);
    const port = String(await freePort());
    await Promise.all([play("host", copy, "CooperationTests", port), play("guest", guest, "CooperationTests", port)]);
}
