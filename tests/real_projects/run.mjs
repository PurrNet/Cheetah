// How much of the code people really write each front end takes: official demos and open-source games (projects.json),
// fetched at a pinned commit, made simulated the way a developer would, and built with no edit by hand.
//
//   node tests/real_projects/run.mjs --frontend godot --purr <purr> --godot <Godot console executable> --godot-addon <the addon>
//        [--only <part of a project's id>] [--work <folder>] [--jobs <n>] [--write]
//        [--mine <list.json>]         projects of your own instead, in folders of this machine (`path` for `from` and `commit`)
//
// What each front end needs is in its file (godot.mjs, unity.mjs, ...), and linux.sh makes all of it on a Linux machine. <purr>
// is an installed one (cmake --install <build folder> --prefix <folder> --component purr), as a build folder's has no packages.
//
// Each project is taken whole: every script handed to the front end's port tool, or to the front end's marks where it
// has none (its file says which), then built. Then each script it made simulated is taken alone, in a fresh copy. The scripts
// that build alone are the number to raise. What is refused is said by its code, grouped by groups.mjs, and compared with
// baseline.json: a project or a script that built and doesn't, and a line refused that wasn't, fail the run. --write takes the
// run as the new baseline, whose `measured` has the commit each front end's part is of.
//
// Nothing of a project is kept in this repository: the baseline names a refused line by a hash of its text. The lines
// themselves are in <work>/<front end>.json and <work>/<front end>.md.
//
// Exit codes: 0 no worse than the baseline, 1 worse, 2 it couldn't be measured. A project whose site doesn't answer or no longer
// has it is said and left out, and a run is no worse for it. Neither is it for code a front end takes now and didn't.

import { createHash } from "node:crypto";
import { existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { availableParallelism, tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { parseArgs } from "node:util";
import { Away, fetchProject } from "./fetch.mjs";
import { groupOf, GROUPS, nameOf, placeOf, shapeOf } from "./groups.mjs";
import { compare, packed, summary, unpacked } from "./baseline.mjs";
import { run } from "../../tools/test_program.mjs";

const here = dirname(fileURLToPath(import.meta.url));
const FRONTENDS = { unity: "Unity C#", godot: "Godot GDScript", "godot-csharp": "Godot C#", unreal: "Unreal C++", web: "web TypeScript", "web-marked": "web TypeScript, by marks alone" };

const { values: options } = parseArgs({
    options: {
        frontend: { type: "string" }, only: { type: "string" }, work: { type: "string" }, jobs: { type: "string" }, write: { type: "boolean" },
        mine: { type: "string" }, purr: { type: "string" }, godot: { type: "string" }, "godot-addon": { type: "string" },
        unity: { type: "string" }, dotnet: { type: "string", default: "dotnet" }, csharp: { type: "string" },
    },
});
const fail = (text) => {
    console.error(`real projects: ${text}`);
    process.exit(2);
};
process.on("uncaughtException", (error) => fail(error.stack)); // Never 1, which says worse
if (!FRONTENDS[options.frontend]) fail(`--frontend is one of ${Object.keys(FRONTENDS).join(", ")}`);
const frontend = await import(`./${options.frontend.replace("-", "_")}.mjs`);
for (const needed of frontend.needs) if (!options[needed]) fail(`--${needed} is needed for ${FRONTENDS[options.frontend]}`);
// A build folder's purr has no packages, and refuses each game that has a body
if (options.purr && !existsSync(join(dirname(resolve(options.purr)), "../src/packages"))) {
    fail(`${resolve(options.purr)} isn't an installed purr, as no src/packages is beside its bin. Install it: cmake --install <build folder> --prefix <folder> --component purr, and give --purr <folder>/bin/purr`);
}
const work = resolve(options.work ?? join(tmpdir(), "purr-real-projects")), jobs = Number(options.jobs ?? Math.max(1, availableParallelism() - 1));
const list = JSON.parse(readFileSync(options.mine ? resolve(options.mine) : join(here, "projects.json"), "utf8"))
    .filter((project) => project.frontend === (frontend.projects ?? options.frontend) && (!options.only || project.id.includes(options.only)));
if (!list.length) fail(`no project of ${options.frontend}${options.only ? ` has "${options.only}" in its id` : ""}`);

// So many programs at once, whichever project they are for
let free = jobs;
const waiting = [];
async function slot(does) {
    if (free > 0) free--;
    else await new Promise((next) => waiting.push(next));
    try {
        return await does();
    } finally {
        if (waiting.length) waiting.shift()();
        else free++;
    }
}

const hash = (text) => createHash("sha256").update(text).digest("hex").slice(0, 10);
const text = (file) => (existsSync(file) ? readFileSync(file, "utf8").replaceAll("\r\n", "\n") : "");

/** One taking of a project in `folder`: the scripts `chosen` made simulated, then all of it built. */
async function taken({ project, folder, template, tools, chosen, alone, gameplay }) {
    const ported = await frontend.port({ project, folder, tools, chosen, alone });
    const built = ported.faults.length ? { ok: false, problems: [] } : await frontend.build({ project, folder, tools, full: !alone, ported });
    const read = new Map(), linesOf = (file) => read.get(file) ?? read.set(file, text(join(folder, file)).split("\n")).get(file);
    const problems = [...ported.faults, ...built.problems].filter((problem) => problem.severity === "error").map((problem) => {
        const above = problem.file && problem.line ? linesOf(problem.file).slice(0, problem.line) : [], line = (above[problem.line - 1] ?? "").trim();
        const within = problem.file?.endsWith(".gd") && above.reverse().map((one) => /^(?:static )?func (\w+)/.exec(one)?.[1]).find(Boolean);
        const said = { ...problem, text: line, ...(within && { within }), ...(alone && placeOf(problem, chosen[0], gameplay)) };
        return { ...said, ...groupOf(said, options.frontend), shape: shapeOf(said), name: nameOf(said), key: [problem.code || problem.stage, problem.file, hash(["crash", "hang"].includes(problem.stage) ? "" : line || shapeOf(said))].join("|") };
    });
    frontend.reset({ project, folder, template, changed: ported.changed, tools });
    return { ok: built.ok && !problems.length, ported: ported.ported, plain: ported.plain, problems };
}

async function measure(project, tools) {
    const began = performance.now(), at = join(work, "projects", project.id.replaceAll("/", "-"));
    rmSync(at, { recursive: true, force: true });
    mkdirSync(at, { recursive: true });
    const source = project.path ? resolve(project.path) : await slot(() => fetchProject(project, join(work, "sources"), frontend.kinds));
    const template = join(at, "as-it-is");
    const { scripts, broken } = await frontend.prepare({ project, source, folder: template, tools, slot });
    const from = (name) => {
        const folder = join(at, name);
        frontend.copy(template, folder);
        return folder;
    };
    const whole = await slot(() => taken({ project, folder: from("whole"), template, tools, chosen: project.code ?? ["."], alone: false }));
    // Those the port took in: a script the project's own engine doesn't take is nobody's to measure
    const own = new Set(broken.map(({ path }) => path)), gameplay = whole.ported.map(({ path }) => path).filter((path) => !own.has(path)).sort();
    if (!gameplay.length) whole.ok = false; // Plain code builds, and none of it is in a match
    const alone = {}, queue = [...gameplay], copies = [];
    const worker = async () => {
        let folder;
        for (let path; (path = queue.shift()) !== undefined;) {
            await slot(async () => {
                if (!folder) copies.push((folder = from(`alone-${copies.length + 1}`)));
                alone[path] = await taken({ project, folder, template, tools, chosen: [path], alone: true, gameplay });
            });
        }
    };
    await Promise.all(Array.from({ length: Math.min(jobs, gameplay.length) }, worker));
    const seconds = Math.round((performance.now() - began) / 1000);
    const good = gameplay.filter((path) => alone[path].ok).length;
    console.log(`${project.id}: ${good} of ${gameplay.length} scripts build alone, the whole ${whole.ok ? "builds" : gameplay.length ? `is refused (${whole.problems.length})` : "has none made simulated"}. ${scripts.length} scripts${broken.length ? `, ${broken.length} the engine doesn't take` : ""}, ${seconds} s`);
    return { id: project.id, scripts: scripts.length, broken, gameplay, whole, alone, seconds };
}

const tools = await frontend.tools(options, work).catch((error) => {
    if (!(error instanceof Away)) fail(error.message);
    console.log(`real projects: ${FRONTENDS[options.frontend]} NOT MEASURED, and no failure, as a site didn't answer: ${error.message}`);
    process.exit(0);
});
console.log(`${FRONTENDS[options.frontend]}: ${list.length} projects, ${jobs} at once, in ${work}`);
const results = [], unmeasured = [], away = [];
await Promise.all(list.map(async (project) => {
    try {
        results.push(await measure(project, tools));
    } catch (error) {
        (error instanceof Away ? away : unmeasured).push(project.id);
        console.error(`${project.id}: NOT MEASURED: ${error.message}`);
    }
}));
results.sort((a, b) => (a.id < b.id ? -1 : 1));
if (away.length) console.log(`\nNOT MEASURED, and no failure, as their sites didn't answer or no longer have them: ${away.join(", ")}`);
if (!results.length) process.exit(unmeasured.length ? 2 : 0);

mkdirSync(work, { recursive: true });
writeFileSync(join(work, `${options.frontend}.json`), JSON.stringify(results, null, 1));
const report = summary(FRONTENDS[options.frontend], results, GROUPS);
writeFileSync(join(work, `${options.frontend}.md`), report.page);
console.log(`\n${report.said}\nEvery refusal with its line: ${join(work, `${options.frontend}.md`)}`);
if (options.mine) process.exit(unmeasured.length ? 2 : 0);

const file = join(here, "baseline.json"), baseline = existsSync(file) ? JSON.parse(readFileSync(file, "utf8")) : {};
const each = (projects, does) => Object.fromEntries(Object.entries(projects ?? {}).map(([id, project]) => [id, does(project)]));
const found = compare(each(baseline[options.frontend], unpacked), results);
const measured = baseline.measured ?? {}, inOrder = (parts) => Object.fromEntries(Object.keys(FRONTENDS).filter((name) => parts[name]).map((name) => [name, parts[name]]));
if (measured[options.frontend]) console.log(`Held to the baseline measured at ${measured[options.frontend]}`);
for (const line of [...found.better, ...found.shown]) console.log(line);
if (options.write) {
    const part = options.only || unmeasured.length || away.length;
    baseline[options.frontend] = { ...(part ? baseline[options.frontend] : {}), ...each(found.now, packed) };
    // (Of a part measured again in part, the commit stays the one all of it was measured at)
    if (!part) measured[options.frontend] = (await run("git", ["rev-parse", "--short=9", "HEAD"], { cwd: here, seconds: 30 })).out.match(/^[0-9a-f]{9,}$/m)?.[0];
    writeFileSync(file, `${JSON.stringify({ measured: inOrder(measured), ...inOrder(baseline) }, null, 1)}\n`);
    console.log(`Written: ${file}`);
} else if (found.worse.length) {
    console.error(`\nWorse than the baseline:\n${found.worse.join("\n")}\n(If that is meant, run it again with --write)`);
}
process.exit(unmeasured.length ? 2 : found.worse.length && !options.write ? 1 : 0);
