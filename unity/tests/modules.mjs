// The package compiled as in a project without one of Unity's own modules it can do without (Physics, Physics 2D, Tilemap,
// Vehicles, Terrain, Terrain Physics, Animation, Unity Web Request, AI, and Unity 7's UI Toolkit Controls): a project takes them out in the Package Manager, and the package has to compile
// there still. The modules are those the package's .asmdef files have a define for (`versionDefines`). The editor
// keeps the command it compiled each assembly with (Library/Bee/artifacts/*.dag/<assembly>.rsp, and on Unity 7 what the
// command is made of: compiler.mjs); its own compiler is
// given those again with a module's reference and define taken out, into a folder of the run's own.

import { spawn } from "node:child_process";
import { existsSync, mkdirSync, readdirSync, readFileSync, writeFileSync } from "node:fs";
import { cpus } from "node:os";
import { basename, join } from "node:path";
import { builtIn } from "./batch.mjs";
import { csharpCompiler, msbuildCommand, msbuildRecords } from "./compiler.mjs";

// What goes with a module where it isn't installed: the modules that require it, by their DLLs' names
const with_ = { physics: ["Vehicles", "TerrainPhysics", "Cloth"], physics2d: ["Tilemap"], terrain: ["TerrainPhysics"] };
const dlls = { physics: "Physics", physics2d: "Physics2D", tilemap: "Tilemap", vehicles: "Vehicles", terrain: "Terrain", terrainphysics: "TerrainPhysics", animation: "Animation", uielementscontrols: "UIElementsControls", unitywebrequest: "UnityWebRequest", ai: "AI" };

// The .asmdef files under a folder, by their assembly's name
function assemblies(folder, found = new Map()) {
    for (const entry of readdirSync(folder, { withFileTypes: true })) {
        const at = join(folder, entry.name);
        if (entry.isDirectory()) assemblies(at, found);
        else if (entry.name.endsWith(".asmdef")) {
            const read = JSON.parse(readFileSync(at, "utf8").replace(/^\uFEFF/, ""));
            found.set(read.name, read.versionDefines ?? []);
        }
    }
    return found;
}

// Compiles the package's assemblies of the project at `copy` once without each module and once without any, in `work`.
// Returns { compiled, failed }: how many assemblies were compiled, and what the compiler said of those that weren't.
export async function withoutModules(editor, copy, packageFolder, work) {
    const defines = assemblies(packageFolder);
    const artifacts = join(copy, "Library", "Bee", "artifacts");
    const commands = [];
    for (const dag of existsSync(artifacts) ? readdirSync(artifacts).filter((entry) => entry.endsWith(".dag")) : []) {
        for (const name of defines.keys()) {
            const file = join(artifacts, dag, `${name}.rsp`);
            if (existsSync(file)) commands.push({ dag, name, text: readFileSync(file, "utf8").replace(/^\uFEFF/, "") });
        }
    }
    // Unity 7's, written as Bee's are, so the rest is the same for both
    for (const { name: dag, assemblies: all } of msbuildRecords(copy)) {
        const at = (name) => `Library/Bee/artifacts/${dag}/${name}`;
        const recorded = new Set(all.map((assembly) => assembly.name)); // Not the post-processor's, which has a build of its own
        const reference = (path) => {
            const name = basename(path.replaceAll("\\", "/"), ".dll");
            return defines.has(name) && recorded.has(name) ? `${at(name)}.ref.dll` : path;
        };
        for (const assembly of all) if (defines.has(assembly.name)) commands.push({ dag, name: assembly.name, text: msbuildCommand(copy, assembly, at(assembly.name), reference) });
    }
    const prefix = "com.unity.modules.";
    const modules = [...new Set([...defines.values()].flat().map((d) => d.name).filter((name) => name.startsWith(prefix)))]
        .filter((name) => builtIn(editor, name, null) !== null) // One of a newer Unity's is no module of this one
        .map((name) => name.slice(prefix.length));
    const unknown = modules.filter((m) => !dlls[m]);
    if (unknown.length) return { compiled: 0, failed: [`the package has a define for ${unknown.join(", ")}, which unity/tests/modules.mjs doesn't know: add its DLL's name to \`dlls\` there`] };
    if (!commands.length) return { compiled: 0, failed: [`the project has no kept compiler command of the package's under ${artifacts} or Library/MSBuild: build it first`] };

    const { dotnet, csc } = csharpCompiler(editor);
    const failed = [];
    let compiled = 0;
    async function without(taken) {
        const out = join(work, "modules", taken.length === modules.length ? "none" : `no-${taken[0]}`).replaceAll("\\", "/");
        const gone = new Set(taken.flatMap((m) => [dlls[m], ...(with_[m] ?? [])]));
        const drop = new Set(taken);
        for (const m of modules) if (gone.has(dlls[m])) drop.add(m);
        for (const dag of new Set(commands.map((c) => c.dag))) {
            const left = commands.filter((c) => c.dag === dag);
            const own = new Set(left.map((c) => c.name));
            mkdirSync(`${out}/${dag}`, { recursive: true });
            // Each after those of the package it references
            const done = new Set();
            while (left.length) {
                const next = left.findIndex((c) => [...own].every((n) => n === c.name || done.has(n) || !c.text.includes(`/${n}.ref.dll`)));
                if (next < 0) throw new Error(`the package's assemblies reference each other in a ring: ${left.map((c) => c.name).join(", ")}`);
                const [command] = left.splice(next, 1);
                let text = command.text.split(/\r?\n/).filter((line) => {
                    const dll = /^[-/]r(?:eference)?:.*UnityEngine\.(\w+)Module\.dll"?$/.exec(line.trim());
                    if (dll && gone.has(dll[1])) return false;
                    const define = /^[-/]d(?:efine)?:"?(\w+)"?$/.exec(line.trim());
                    return !define || !defines.get(command.name).some((d) => d.define === define[1] && drop.has(d.name.slice(prefix.length)) && d.name.startsWith(prefix));
                }).join("\n");
                for (const name of own) for (const end of [".ref.dll", ".dll", ".pdb"]) text = text.replaceAll(`Library/Bee/artifacts/${dag}/${name}${end}`, `${out}/${dag}/${name}${end}`);
                const file = `${out}/${dag}/${command.name}.rsp`;
                writeFileSync(file, text);
                const ran = await new Promise((ended) => {
                    const child = spawn(dotnet, ["exec", csc, "-nostdlib", "-noconfig", "-nologo", `@${file}`], { cwd: copy, windowsHide: true });
                    let said = "";
                    child.stdout.on("data", (d) => (said += d));
                    child.stderr.on("data", (d) => (said += d));
                    child.on("error", (e) => ended({ status: -1, said: e.message }));
                    child.on("close", (status) => ended({ status, said }));
                });
                const lines = ran.said.split(/\r?\n/).filter((line) => /\b(error|warning) CS\d+/.test(line));
                if (ran.status !== 0 || lines.length) {
                    failed.push(`${command.name} without ${[...drop].join(", ")}:\n    ${(lines.length ? lines : [ran.said.trim() || `the compiler ended with ${ran.status}`]).slice(0, 8).join("\n    ")}`);
                    break; // What references it can't be compiled either
                }
                done.add(command.name);
                compiled++;
            }
        }
    }
    const cases = [...modules.map((m) => [m]), modules];
    const workers = Math.max(1, Math.min(cases.length, Math.floor(cpus().length / 2)));
    await Promise.all(Array.from({ length: workers }, async () => {
        while (cases.length) await without(cases.shift());
    }));
    return { compiled, failed };
}
