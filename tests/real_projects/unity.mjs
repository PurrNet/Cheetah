// Unity's C#, as a developer moves a project to Cheetah: the scripts' folders handed to Make Simulated (`purr port`'s porter),
// which writes them, then Unity's compile with the package's analyzer, which lowers them, then the package's own `purr unity`,
// which reads the scenes and prefabs and builds the game.
//
// No Unity is started, so none of a project's editor scripts run. Its compile is made as the editor makes it
// (unity/compile.mjs), with the compiler and the DLLs of an editor's Data folder (--unity), and what Unity's import alone
// knows (a model's meshes) isn't there. A project that doesn't compile in this Unity untouched keeps to the scripts that do.

import { createHash } from "node:crypto";
import { cpSync, existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { run } from "../../tools/test_program.mjs";
import { fault, filesOf, linesOf, problemsOf, textOf } from "./said.mjs";
import { csc, editorOf, leaveBuild, projectOf } from "./unity/compile.mjs";

const root = join(dirname(fileURLToPath(import.meta.url)), "../.."), cheetah = join(root, "unity/dev.purrnet.cheetah");

export const needs = ["unity", "purr"];
// Of what isn't text (a model, a texture) its .meta alone: what the scenes and prefabs know it by
export const kinds = ["*.cs", "*.meta", "*.asmdef", "*.asmref", "*.dll", "*.unity", "*.prefab", "*.asset", "*.physicMaterial", "*.physicsMaterial2D", "*.controller", "*.anim", "*.inputactions",
    "Packages/manifest.json", "Packages/**/package.json", "ProjectSettings/*"];

export async function tools(options, work) {
    const editor = editorOf(options.unity, options.dotnet), csharp = options.csharp ? resolve(options.csharp) : join(root, "compiler/csharp");
    const built = (project, dll) => {
        const file = join(csharp, project, "bin/Release", dll);
        if (!existsSync(file)) throw new Error(`there's no ${file}. Build it: dotnet build -c Release compiler/csharp/${project}`);
        return file;
    };
    const analyzer = built("Analyzer", "netstandard2.0/PurrNet.Cheetah.CSharp.Analyzer.dll"), porter = built("PortTool", "net6.0/purr-port.dll");
    return { purr: resolve(options.purr), editor, analyzer, porter, work: join(work, "unity") };
}

const about = new Map(); // What a project's template was found to be, for its copies

/** The Purr of the package's own simulated scripts, which Unity's compile leaves beside the project's: its folder */
const components = new Map();
async function componentsOf(tools, { packages, built, without }, slot) {
    const one = packages.find((compile) => compile.name === "PurrNet.Cheetah.Components");
    if (!built.has(one.name)) throw new Error(`the package itself doesn't compile: ${without.join("; ")}`);
    const folder = join(dirname(built.get(one.name)), "project");
    if (!components.has(folder)) components.set(folder, slot(async () => {
        rmSync(folder, { recursive: true, force: true });
        mkdirSync(folder, { recursive: true });
        const made = await csc(tools.editor, { ...one, own: true }, { folder, out: join(folder, "out"), built, analyzer: tools.analyzer });
        if (made.errors.length || !existsSync(join(folder, "Library/Purr/csharp"))) throw new Error(`the package's own scripts don't lower: ${made.errors[0]?.message ?? made.ran.out}`);
        return join(folder, "Library/Purr/csharp");
    }));
    return components.get(folder);
}

const compile = async (tools, folder, { order, built }, analyzer, slot = (does) => does()) => {
    const out = join(folder, "Library/ScriptAssemblies"), dlls = new Map(built), errors = [];
    for (const one of order) {
        const own = { ...one, sources: one.sources.map((path) => join(folder, path)) };
        const made = await slot(() => csc(tools.editor, own, { folder, out, built: dlls, analyzer }));
        errors.push(...made.errors);
        if (!made.errors.length && made.ran.why) errors.push({ file: "", line: 0, code: "", message: `${made.ran.why}\n${made.ran.out.slice(-600)}`, late: made.ran.late });
        dlls.set(one.name, made.dll);
    }
    return errors;
};

// Unity asks to update a script older than itself, and its updater writes these types' new names: they were in UnityEngine
const MOVED = /(?<![\w.])NavMesh(Agent|Obstacle|ObstacleShape|Path|PathStatus|Hit|Triangulation|)(?=\s*[\w.>[\](,;)])/g;
function asUpdated(file) {
    const text = textOf(file);
    if (/\bNavMesh/.test(text) && !/UnityEngine\.AI\b/.test(text)) writeFileSync(file, text.replace(MOVED, "UnityEngine.AI.$&"));
}

/** `folder` made the project with nothing of the match in it yet. Its scripts, and those C# itself doesn't take here. */
export async function prepare({ project, source, folder, tools, slot }) {
    cpSync(source, folder, { recursive: true, filter: (path) => !/[\\/]\.(git|fetched)$/.test(path) });
    if (!existsSync(join(folder, "Assets"))) { // Scripts alone, as a tutorial gives them
        const scripts = `${folder}.scripts`;
        cpSync(folder, scripts, { recursive: true });
        rmSync(folder, { recursive: true, force: true });
        cpSync(scripts, join(folder, "Assets"), { recursive: true });
        rmSync(scripts, { recursive: true, force: true });
    }
    mkdirSync(join(folder, "ProjectSettings"), { recursive: true });
    const version = join(folder, "ProjectSettings/ProjectVersion.txt"); // Unity writes it as it opens a folder, and purr knows a Unity project by it
    if (!existsSync(version)) writeFileSync(version, `m_EditorVersion: ${tools.editor.version}f1\n`);
    for (const file of filesOf(join(folder, "Assets"), /\.cs$/)) {
        const at = join(folder, "Assets", file);
        asUpdated(at);
        if (!existsSync(`${at}.meta`)) writeFileSync(`${at}.meta`, `fileFormatVersion: 2\nguid: ${createHash("md5").update(file).digest("hex")}\n`); // As Unity writes one it lacks
    }
    const found = await projectOf(tools.editor, folder, { cheetah, work: tools.work, slot });
    const at = resolve(folder).replaceAll("\\", "/");
    for (const one of found.order) one.sources = one.sources.map((path) => path.slice(at.length + 1));
    found.components = await componentsOf(tools, found, slot);
    const ours = found.order.flatMap((one) => one.sources);
    // Scripts that don't compile as they came aren't measured: they are taken out, with those that fail without them
    const broken = new Map(), why = [];
    for (let round = 0; round < 8; round++) {
        const errors = await compile(tools, folder, found, null, slot), files = new Set(errors.map((error) => error.file).filter((file) => ours.includes(file)));
        if (!errors.length) break;
        why.push(...errors.slice(0, 5).map((error) => `${error.file}(${error.line}): ${error.code} ${error.message}`));
        if (!files.size || round === 7) throw new Error(`it doesn't compile in this Unity: ${why.slice(0, 5).join("; ")}${found.without.length ? `\nPackages left out: ${found.without.join("; ")}` : ""}`);
        for (const file of files) broken.set(file, errors.find((error) => error.file === file).message);
        for (const one of found.order) one.sources = one.sources.filter((path) => !broken.has(path));
    }
    rmSync(join(folder, "Library/ScriptAssemblies"), { recursive: true, force: true });
    writeFileSync(`${folder}.broken.txt`, [...why, ...found.without].join("\n"));
    about.set(project.id, found);
    const code = (project.code ?? ["Assets"]).map((path) => `${path}/`), chosen = (path) => code.some((under) => `${path}/`.startsWith(under));
    const scripts = found.order.flatMap((one) => one.sources).filter(chosen).map((path) => ({ path, lines: linesOf(textOf(join(folder, path))) }));
    return { scripts, broken: [...broken].map(([path, why]) => ({ path, why })).filter(({ path }) => chosen(path)) };
}

export const copy = (from, to) => cpSync(from, to, { recursive: true });

export async function port({ project, folder, tools, chosen }) {
    const { order, built } = about.get(project.id), out = join(folder, "Library/ScriptAssemblies");
    // The last compile Unity made, which the porter reads: this harness's own, of the project as it came
    if (!existsSync(join(folder, "Library/Bee"))) {
        const errors = await compile(tools, folder, { order, built }, null);
        if (errors.length) throw new Error(`it compiled, and its copy doesn't: ${errors[0].file} ${errors[0].message}`);
        leaveBuild(tools.editor, folder, order, out);
    }
    const paths = (chosen.includes(".") ? ["Assets"] : chosen).map((path) => join(folder, path));
    const changed = new Set(), plain = new Map(), faults = [];
    for (let again = 0; ; again++) {
        const ran = await run(tools.editor.dotnet, [tools.porter, "--project", folder, "--write", "--json", ...paths], { what: "purr port", seconds: 600, env: { DOTNET_ROLL_FORWARD: "Major" } });
        let answer = null;
        try {
            answer = JSON.parse(ran.out.slice(ran.out.indexOf("{")));
        } catch { /* Said below */ }
        if (!answer) {
            faults.push(fault(ran.late ? "hang" : "crash", `purr port: ${ran.why ?? "it gave no answer"}\n${ran.out.slice(-800)}`));
            break;
        }
        writeFileSync(`${folder}.port-${again + 1}.json`, ran.out);
        for (const file of answer.files) if (file.leftAlone && !/it has no MonoBehaviour|hasn't compiled it/.test(file.leftAlone)) plain.set(file.path, file.leftAlone);
        for (const path of answer.written ?? []) changed.add(path);
        // "The port stopped after 8 rounds with fixes left. Run it again to continue."
        if (!answer.stopped || !answer.written?.length) break;
        if (again === 9) {
            faults.push(fault("hang", `purr port: after ${again + 1} runs it still says "${answer.stopped}"`));
            break;
        }
    }
    const of = (paths) => [...paths].sort().map((path) => ({ path, why: plain.get(path) ?? "" }));
    return { faults, ported: of(changed), plain: of([...plain.keys()].filter((path) => !changed.has(path))), changed: [...changed] };
}

export async function build({ project, folder, tools, full }) {
    const { order, built, components } = about.get(project.id);
    rmSync(join(folder, "Library/Purr"), { recursive: true, force: true });
    cpSync(components, join(folder, "Library/Purr/csharp"), { recursive: true });
    const errors = await compile(tools, folder, { order, built }, tools.analyzer);
    const problems = errors.map((error) => ({ ...error, severity: "error", stage: error.late ? "hang" : /^Compiling .* failed with /.test(error.message) ? "crash" : /^CS\d/.test(error.code) ? "csharp" : error.code ? "lowering" : "crash" }));
    if (problems.length) return { ok: false, problems };
    const words = full ? ["unity", "Assets", "-o", "Library/Purr", "--assets", "Assets", "--messages", "json", "--dev"] : ["schedule", "Assets", "--assets", "Assets", "--dev", "--messages", "json"];
    const ran = await run(tools.purr, words, { what: `purr ${words[0]}`, cwd: folder, seconds: 900 });
    const found = problemsOf(ran, folder, `purr ${words[0]}`);
    return { ok: !found.length, problems: found };
}

export function reset({ folder, template, changed }) {
    for (const path of changed) cpSync(join(template, path), join(folder, path));
    rmSync(join(folder, "Library/Purr"), { recursive: true, force: true });
}
