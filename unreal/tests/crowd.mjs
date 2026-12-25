// What a frame of ten thousand Actors costs in a real Unreal, by hand: the game of purr_unreal_crowd (unreal/native/tests/crowd),
// shown by the plugin in an editor with no window. `[measured]` lines, held to no number; that each Actor has what the match
// says is checked. Run it on a machine with nothing else running.
//   node unreal/tests/crowd.mjs --unreal <engine folder> --library <purr_unreal> --crowd <build>/unreal/native/crowd --work <folder>
//       [--plugin <another checkout's unreal/Purr>] [--runs 5] [--built yes]
import { cpSync, existsSync, mkdirSync, readFileSync, rmSync } from "node:fs";
import { basename, dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { building, editorProgram, run } from "./program.mjs";

const here = dirname(fileURLToPath(import.meta.url));
const args = new Map();
for (let i = 2; i < process.argv.length; i += 2) args.set(process.argv[i], process.argv[i + 1]);
const need = (name) => {
    if (!args.get(name)) {
        console.error(`${name} is missing. See the top of unreal/tests/crowd.mjs.`);
        process.exit(2);
    }
    return resolve(args.get(name));
};
const engine = join(need("--unreal"), "Engine"), library = need("--library"), crowd = need("--crowd"), work = need("--work");
const from = resolve(args.get("--plugin") ?? join(here, "..", "Purr"));
const system = { win32: "Win64", darwin: "Mac", linux: "Linux" }[process.platform];
const project = join(work, "PurrCrowd"), uproject = join(project, "PurrCrowd.uproject"), plugin = join(project, "Plugins", "Purr"), game = join(work, "crowd");
const copy = (a, b) => cpSync(a, b, { recursive: true, preserveTimestamps: true });
if (!args.get("--built")) {
    mkdirSync(project, { recursive: true });
    for (const folder of [join(project, "Source"), join(plugin, "Source"), game]) rmSync(folder, { recursive: true, force: true });
    copy(join(here, "PurrCrowd"), project);
    copy(join(here, "..", "native", "tests", "crowd", "Source"), join(project, "Source", "PurrCrowd"));
    copy(from, plugin);
    copy(join(from, "..", "native", "purr_unreal.h"), join(plugin, "Native", "Include", "purr_unreal.h"));
    copy(library, join(plugin, "Native", system, basename(library)));
    copy(join(crowd, "built"), game);
    copy(join(crowd, "game", "game.fields"), join(game, "game.fields"));
    const scripts = join(engine, "Build", "BatchFiles"), log = join(work, "crowd-build.log");
    const build = process.platform === "win32" ? join(scripts, "Build.bat") : join(scripts, system, "Build.sh");
    if (await run("Unreal's build", build, ["PurrCrowdEditor", system, "Development", `-Project=${uproject}`, ...building, "-NoHotReload", "-WaitMutex"], log, 1500)) {
        console.error(readFileSync(log, "utf8").split("\n").filter((l) => /error|warning|Result/i.test(l)).join("\n") || `See ${log}`);
        process.exit(1);
    }
}
if (!existsSync(game)) {
    console.error(`${game} is missing: run it once without --built.`);
    process.exit(1);
}
for (let i = 0; i < Number(args.get("--runs") ?? 1); i++) {
    const log = join(work, "crowd.log");
    const code = await run("Unreal", editorProgram(engine, system), [uproject, "-run=PurrCrowd", `-Game=${game}`, "-nullrhi", "-unattended", "-nosound", "-nosplash", "-NoShaderCompile",
        "-DDC=InstalledNoZenLocalFallback", "-NoZenAutoLaunch", "-notraceserver", "-stdout", "-FullStdOutLogOutput"], log, 400);
    const lines = readFileSync(log, "utf8").split(/\r?\n/);
    console.log(lines.filter((l) => l.includes("PURR_CROWD ")).map((l) => l.slice(l.indexOf("PURR_CROWD ") + 11)).join("\n"));
    if (code || !lines.some((l) => l.includes("PURR_CROWD PASSED"))) {
        console.error(lines.filter((l) => /Error:|LogPurr|Fatal/.test(l)).slice(0, 40).join("\n"));
        console.error(`Unreal exited with ${code}. Its output: ${log}`);
        process.exit(1);
    }
}
