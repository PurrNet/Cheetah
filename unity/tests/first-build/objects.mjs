// Compare the native step of a first Unity build with the engine, Box3D, both or neither
// supplied by the tools. Input is a disposable FirstBuild project from first-build.mjs.
import { execFileSync } from "node:child_process";
import { copyFileSync, cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, statSync } from "node:fs";
import { join, resolve } from "node:path";
import { arguments_ } from "../batch.mjs";

const pic = process.platform === "linux" ? "-pic" : "";
const engine = "engine" + pic, physics = "c" + pic + "/packages/Box3D";
const cache = (project, folder) => join(project, "Assets/.purr/native-debug", folder);
function objects(dir) {
    const files = readdirSync(dir).filter(f => f.endsWith(".o")).sort();
    if (!files.length) throw Error(`No native objects in ${dir}`);
    return files;
}

// Keep the normal validity checks. Never seed the host, generated code, engine archive or game.
export function seedObjects(project, engineFrom, physicsFrom) {
    if (existsSync(join(project, "Assets/.purr"))) throw Error(`Expected an empty build cache in ${project}`);
    const seeded = new Map();
    for (const [from, folder] of [[engineFrom, engine], [physicsFrom, physics]]) {
        if (!from) continue;
        const src = cache(from, folder), dst = cache(project, folder);
        mkdirSync(dst, { recursive: true });
        const files = objects(src);
        const stamps = folder === engine ? ["stamp"] : files.map(f => f + ".stamp");
        for (const f of [...files, ...stamps]) copyFileSync(join(src, f), join(dst, f));
        for (const f of files) seeded.set(join(dst, f), statSync(join(dst, f)).mtimeMs);
    }
    return () => {
        for (const [file, time] of seeded) if (statSync(file).mtimeMs !== time)
            throw Error(`Recompiled ${file}. Use a seed from the same installation, target and compiler flags.`);
    };
}

function run(cwd, command, args) {
    execFileSync(command, args, { cwd, windowsHide: true, stdio: "pipe", timeout: 120000,
        env: { ...process.env } });
}

// Price the additional payload, preserving debug info. The release uses CMake's ZIP writer.
function size(project, work, folder, name) {
    const dir = cache(project, folder), files = objects(dir);
    const lib = `lib${name}.a`;
    run(dir, "llvm-ar", ["rcs", join(work, lib), ...files]);
    run(work, "cmake", ["-E", "tar", "cf", lib + ".zip", "--format=zip", lib]);
    console.log(`${name}: ${files.length} objects, ${statSync(join(work, lib)).size} bytes, ${statSync(join(work, lib + ".zip")).size} zipped`);
}

function compare(project, purr, work) {
    size(project, work, engine, "engine");
    size(project, work, physics, "box3d");
    const modes = [
        { name: "none" }, { name: "engine", engine: project },
        { name: "physics", physics: project }, { name: "both", engine: project, physics: project },
    ];
    const times = modes.map(() => []);
    for (let round = 0; round < 3; round++) for (let i = 0; i < modes.length; i++) {
        const m = (i + round) % modes.length;
        const mode = modes[m], cwd = join(work, mode.name + "-" + round);
        mkdirSync(join(cwd, "Library/Purr"), { recursive: true });
        for (const input of ["Assets", "ProjectSettings", "Packages", "Library/Purr/csharp"])
            cpSync(join(project, input), join(cwd, input), { recursive: true, filter: path => path !== join(project, "Assets/.purr") });
        const check = seedObjects(cwd, mode.engine, mode.physics);
        const start = performance.now();
        run(cwd, purr, ["unity", "Assets", "-o", "Library/Purr", "--assets", "Assets", "--dev", "--batch"]);
        times[m].push(Math.round(performance.now() - start));
        check();
        for (const f of ["game-hash", "gen/game_identity.c", "schema.json", "schedule.json", "unity.json", "objects.json", "prefabs/Assets/Track.unity.tprefab"]) {
            const read = root => readFileSync(join(root, "Library/Purr", f));
            if (!read(cwd).equals(read(project))) throw Error(`${mode.name} changed ${f}`);
        }
    }
    for (const [i, runs] of times.entries())
        console.log(`${modes[i].name}: ${runs.join(", ")} ms, median ${runs.toSorted((a, b) => a - b)[1]} ms`);
}

if (import.meta.main) {
    const usage = "node unity/tests/first-build/objects.mjs --project <FirstBuild> --purr <purr> --work <scratch>";
    const { project, purr, work } = arguments_(["--project", "--purr", "--work"], [], {}, usage);
    if (!project || !purr || !work) throw Error(usage);
    mkdirSync(work, { recursive: true });
    compare(resolve(project), resolve(purr), mkdtempSync(resolve(work, "objects-")));
}
