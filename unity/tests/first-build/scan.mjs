// Cold and unchanged editor builds in a project with many unrelated asset folders. No Unity launch.
// node unity/tests/first-build/scan.mjs <installed-purr> <scratch> [folders] [assets per folder]
import { spawn } from "node:child_process";
import { mkdirSync, mkdtempSync, readFileSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { performance } from "node:perf_hooks";

const [, , tool, scratch, dirs = "3000", per = "10"] = process.argv;
if (!tool || !scratch || ![dirs, per].every(n => Number.isSafeInteger(+n) && +n >= 0)) throw Error("Expected purr, scratch and optional folder and file counts");
mkdirSync(scratch, { recursive: true });
const project = mkdtempSync(join(resolve(scratch), "scan-"));
const assets = join(project, "Assets");
for (const name of ["Assets/Logic", "ProjectSettings", "Packages"]) mkdirSync(join(project, name), { recursive: true });
writeFileSync(join(project, "ProjectSettings/ProjectVersion.txt"), "m_EditorVersion: 6000.6.12f1\n");
function edit(amount) {
    writeFileSync(join(assets, "Logic/Game.purr"), "scene Main { }\nsingleton Score { int points; }\nsystem Tick(mut Score score) { score.points += " + amount + "; }\n");
}
edit(1);
for (let d = 0; d < +dirs; d++) {
    const dir = join(assets, "Art", String(d >> 6), String(d));
    mkdirSync(dir, { recursive: true });
    for (let i = 0; i < +per; i++) {
        const path = join(dir, i + ".txt");
        writeFileSync(path, "");
        const guid = (d * +per + i + 1).toString(16).padStart(32, "0");
        writeFileSync(path + ".meta", "fileFormatVersion: 2\nguid: " + guid + "\n");
    }
}
console.log(project, dirs, "folders,", +dirs * +per, "unrelated assets plus metadata");
async function run(kind, expected = 1) {
    const start = performance.now();
    const child = spawn(resolve(tool), ["unity", "Assets", "-o", "Library/Purr", "--assets", "Assets", "--dev", "--batch"], {
        cwd: project, windowsHide: true, env: { ...process.env, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "" },
    });
    let text = "", rest = "";
    function read(chunk) {
        text += chunk;
        const lines = (rest + chunk).split(/\r?\n/);
        rest = lines.pop();
        for (const line of lines) if (/^purr: (preparing|resolving|compiling|linking|nothing changed)/.test(line))
            console.log(" ", Math.round(performance.now() - start), "ms", line.slice(6).split(":")[0]);
    }
    child.stdout.on("data", read);
    child.stderr.on("data", read);
    const code = await new Promise((accept, reject) => child.on("error", reject).on("close", accept));
    if (code || (kind === "unchanged" && !text.includes("nothing changed"))) throw Error(text.slice(-1500));
    const ms = Math.round(performance.now() - start);
    const program = readFileSync(join(project, "Library/Purr/gen/game.c"), "utf8");
    if (!program.includes("purr_add_i(score->points, " + expected + ")")) throw Error("Source change was missed");
    console.log(kind, ms, "ms");
}
await run("cold");
await run("second"); // The generated components.json is itself an input.
await run("unchanged");
for (let n = 2; n <= 4; n++) {
    edit(n);
    await run("edit", n);
}
