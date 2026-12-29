// Shared test-only adapters. Build in an isolated work directory and never modify authored fixtures.
import { spawnSync } from "node:child_process";
import { copyFileSync, existsSync, mkdirSync, readdirSync, readFileSync, writeFileSync } from "node:fs";
import { basename, dirname, join, resolve } from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), "../..");
const QUIET_ENV = { ...process.env, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "" };

export function findDefaultGodot() {
    if (process.env.PURR_GODOT && existsSync(process.env.PURR_GODOT)) return process.env.PURR_GODOT;
    if (process.env.LOCALAPPDATA) {
        const p = join(process.env.LOCALAPPDATA, "Programs", "Godot", "4.7.2", "Godot_v4.7.2-stable_win64_console.exe");
        if (existsSync(p)) return p;
    }
    return null;
}

function findPrebuiltPurrCs() {
    const candidates = [
        join(ROOT, "build", "sanitize", "compiler", "tests", "csharp", "purr-cs.dll"),
        join(ROOT, "build", "release", "compiler", "tests", "csharp", "purr-cs.dll"),
        join(ROOT, "compiler", "csharp", "Cli", "bin", "Release", "net8.0", "purr-cs.dll"),
        join(ROOT, "compiler", "csharp", "Cli", "bin", "Debug", "net8.0", "purr-cs.dll"),
    ];
    for (const c of candidates) {
        if (existsSync(c)) return c;
    }
    return null;
}

// `source`: a C# file, or several
export function lowerCSharp(workDir, source, godot, enableDotnet) {
    const built = join(workDir, "purr-cs-bin", "purr-cs.dll");
    let purrCsDll = existsSync(built) ? built : findPrebuiltPurrCs();
    if (!purrCsDll && !enableDotnet) {
        return { status: "skipped", reason: "pass --dotnet (or build purr-cs) to lower C#" };
    }
    if (!purrCsDll) {
        const dotnetCheck = spawnSync("dotnet", ["--version"], { env: QUIET_ENV, encoding: "utf8" });
        if (dotnetCheck.status !== 0) {
            return { status: "skipped", reason: "dotnet SDK not found in PATH" };
        }
        const outDir = join(workDir, "purr-cs-bin");
        const build = spawnSync(
            "dotnet",
            ["build", join(ROOT, "compiler", "csharp", "Cli"), "-c", "Release", "-o", outDir, "--nologo", "-v", "q"],
            { cwd: ROOT, env: QUIET_ENV, encoding: "utf8", timeout: 120000 }
        );
        if (build.status !== 0) {
            return { status: "failed", reason: `dotnet build purr-cs failed:\n${build.stdout}\n${build.stderr}` };
        }
        purrCsDll = join(outDir, "purr-cs.dll");
    }

    const outPurr = join(workDir, godot ? "godot-csharp.purr" : "unity.purr");
    const run = spawnSync(
        "dotnet",
        [purrCsDll, ...(godot ? ["--host", "godot"] : []), ...[source].flat(), "-o", outPurr],
        { cwd: ROOT, env: QUIET_ENV, encoding: "utf8", timeout: 120000 }
    );
    if (run.status !== 0 || !existsSync(outPurr)) {
        return { status: "failed", reason: `purr-cs failed (code ${run.status}):\n${run.stdout}\n${run.stderr}` };
    }
    const purr = readFileSync(outPurr, "utf8");
    return { status: "ok", purrPath: outPurr, purr };
}

export async function lowerWebTypeScript(workDir, source, title, library) {
    const viteLower = join(ROOT, "web", "packages", "vite", "dist", "lower", "index.js");
    if (!existsSync(viteLower)) {
        return { status: "skipped", reason: "web/packages/vite/dist/lower/index.js not built (run npm install && npm run build in web/)" };
    }
    const { Frontend } = await import(pathToFileURL(viteLower).href);
    const tsProj = join(workDir, "web-ts-proj");
    mkdirSync(join(tsProj, "src"), { recursive: true });
    copyFileSync(source, join(tsProj, "src", basename(source)));

    const simPkg = join(ROOT, "web", "packages", "cheetah", "dist", "index.d.ts").replace(/\\/g, "/");
    const simSrc = join(ROOT, "web", "packages", "cheetah", "src", "index.ts").replace(/\\/g, "/");
    const simEntry = existsSync(simPkg) ? simPkg : simSrc;

    writeFileSync(join(tsProj, "tsconfig.json"), JSON.stringify({
        compilerOptions: {
            target: "ES2022",
            module: "ESNext",
            moduleResolution: "Bundler",
            lib: ["ES2022", "DOM"],
            strict: true,
            noEmit: true,
            skipLibCheck: true,
            verbatimModuleSyntax: true,
            paths: {
                "@purrnet/cheetah": [simEntry],
            },
        },
        include: ["src"],
    }, null, 2));

    let shared;
    if (library) {
        writeFileSync(join(tsProj, "purr.packages"), library.manifest);
        const { prepareShared } = await import(new URL("../shared.js", pathToFileURL(viteLower)).href);
        shared = await prepareShared(tsProj, join(tsProj, "node_modules/.purr/game"), join(tsProj, "src/game"), async () => library.purr);
    }
    const lowered = new Frontend(tsProj).lower({ title, tickRate: 60 }, shared);
    if (lowered.problems.length > 0) {
        const detail = lowered.problems.map((p) => `${p.file}:${p.line}: ${p.code} ${p.message}`).join("\n");
        return { status: "failed", reason: `TypeScript lowering reported ${lowered.problems.length} problem(s):\n${detail}` };
    }
    const outPurr = join(workDir, "web.purr");
    writeFileSync(outPurr, lowered.purr, "utf8");
    return { status: "ok", purrPath: outPurr, purr: lowered.purr };
}

// These scripts of the addon and every one they name, by class, preloaded or extended, themselves or through another
function withNamed(addon, from) {
    const all = {}, classes = {}, found = new Set();
    for (const folder of ["build", "runtime"]) for (const file of readdirSync(join(addon, folder)).filter(f => f.endsWith(".gd"))) {
        const path = `${folder}/${file}`, text = readFileSync(join(addon, path), "utf8").replace(/^\s*#.*$/gm, "");
        const name = /^class_name (\w+)/m.exec(text)?.[1];
        if (name) classes[name] = path;
        all[path] = {
            path, name, tool: /^@tool\b/m.test(text), base: /^extends (\w+)/m.exec(text)?.[1] ?? "RefCounted", classes: text.match(/\b[A-Z]\w+/g) ?? [],
            loads: [...text.matchAll(/(?:preload\(|^extends )"(res:\/\/addons\/purr\/)?([^":]+\.gd)"/gm)].map(m => m[1] ? m[2] : `${folder}/${m[2]}`),
        };
    }
    for (let path; (path = from.pop());) {
        if (!all[path] || found.has(path)) continue;
        found.add(path);
        from.push(...all[path].loads, ...all[path].classes.map(c => classes[c]).filter(Boolean));
    }
    return [...found].map(path => all[path]);
}

export function lowerGodotGDScript(workDir, godotBin, sources, title, instances = [], library) {
    if (!godotBin || !existsSync(godotBin)) {
        return { status: "skipped", reason: "pass --godot <Godot console exe> to lower GDScript" };
    }
    const buildDir = join(ROOT, "godot", "addons", "purr", "build");
    if (!existsSync(join(buildDir, "purr_lower.gd"))) {
        return { status: "skipped", reason: "godot/addons/purr/build/purr_lower.gd not found" };
    }

    const projDir = join(workDir, "godot-lower-proj");
    mkdirSync(join(projDir, "addons", "purr", "build"), { recursive: true });
    const lowerer = withNamed(join(buildDir, ".."), ["build/purr_lower.gd", ...library ? ["build/purr_shared.gd"] : []]);
    mkdirSync(join(projDir, "addons", "purr", "runtime"), { recursive: true });
    for (const { path } of lowerer) copyFileSync(join(buildDir, "..", path), join(projDir, "addons", "purr", path));
    copyFileSync(join(buildDir, "purr_inputs.txt"), join(projDir, "addons", "purr", "build", "purr_inputs.txt"));
    writeFileSync(join(projDir, "project.godot"), [
        "; Engine configuration file.",
        "config_version=5",
        "",
        "[application]",
        'config/name="ConformanceLower"',
        'config/features=PackedStringArray("4.7")',
        "",
        "[physics]",
        "common/physics_ticks_per_second=60",
        "",
    ].join("\n"), "utf8");

    const outPurr = join(workDir, "godot.purr");
    // Copy only the input text into the temporary project. The scripts use host classes
    // provided by the authoring package and never execute in Godot here.
    for (const source of sources) copyFileSync(source, join(projDir, basename(source)));
    const scripts = sources.map(source => "res://" + basename(source));
    if (library) writeFileSync(join(projDir, "purr.packages"), library.manifest);
    const declarations = library ? `
\tvar shared = preload("res://addons/purr/build/purr_shared.gd").new()
\tif not shared.prepare(${JSON.stringify(library.purr)}, false):
\t\tprinterr(shared.error)
\t\tquit(1)
\t\treturn
\tlower.shared_types = shared.types
\tlower.shared_helpers = shared.helpers` : "";
    const harness = `extends SceneTree

func _initialize() -> void:
\tvar lower := PurrLower.new()${declarations}
\tvar scripts := []
\tfor path in ${JSON.stringify(scripts)}:
\t\tscripts.append({"path": path, "text": FileAccess.get_file_as_string(path)})
\tvar scene := []
\tfor entry in ${JSON.stringify(instances)}:
\t\tvar pos: Array = entry.position
\t\tscene.append({
\t\t\t"path": entry.name, "class": entry.name, "fields": {},
\t\t\t"position": Vector3(pos[0], pos[1], pos[2]),
\t\t\t"rotation": Quaternion.IDENTITY, "scale": Vector3.ONE, "body": {},
\t\t})
\tvar ok := lower.lower(scripts, scene, {}, ${JSON.stringify(title)})
\tif not ok:
\t\tfor e in lower.errors:
\t\t\tprinterr("LOWER_ERR %s:%d:%d %s %s" % [e.file, e.line, e.col, e.code, e.message])
\t\tquit(1)
\t\treturn
\tvar f := FileAccess.open(OS.get_cmdline_user_args()[0], FileAccess.WRITE)
\tf.store_string(lower.text)
\tf.close()

\tquit(0)
`;
    const harnessPath = join(projDir, "lower.gd");
    writeFileSync(harnessPath, harness, "utf8");

    // This temporary script-only project has no assets to import. Register the
    // lowering scripts directly to avoid launching the editor (4.7.2 can crash on exit).
    const entries = lowerer.filter(of => of.name).map(of => `{
        "base": &"${of.base}", "class": &"${of.name}", "icon": "", "is_abstract": false,
        "is_tool": ${of.tool}, "language": &"GDScript", "path": "res://addons/purr/${of.path}"
    }`);
    mkdirSync(join(projDir, ".godot"), { recursive: true });
    writeFileSync(join(projDir, ".godot", "global_script_class_cache.cfg"), `list=[${entries.join(", ")}]\n`);

    const run = spawnSync(
        godotBin,
        [
            "--headless", "--quit-after", "1", "--path", projDir, "--script", "res://lower.gd", "--",
            outPurr,
        ],
        { env: QUIET_ENV, encoding: "utf8", timeout: 120000 }
    );
    // Godot goes on past a script it can't read, and exits 0 with a game that has no code in it
    if (run.status !== 0 || !existsSync(outPurr) || run.stderr.includes("SCRIPT ERROR")) {
        return { status: "failed", reason: `Godot PurrLower failed (code ${run.status}):\n${run.stdout}\n${run.stderr}` };
    }
    const purr = readFileSync(outPurr, "utf8");
    return { status: "ok", purrPath: outPurr, purr };
}

// An Unreal project's simulated C++, by the `purr unreal` its plugin runs. Its classes are A<Name>, as Unreal's Actors are.
export function lowerUnreal(workDir, purrBin, sources, title, library) {
    if (!purrBin || !existsSync(purrBin)) return { status: "skipped", reason: "pass --purr <path> to lower Unreal's C++" };
    const project = join(workDir, "unreal-proj"), module = join(project, "Source", title), out = join(workDir, "unreal-out");
    mkdirSync(module, { recursive: true });
    writeFileSync(join(project, title + ".uproject"), "{}");
    writeFileSync(join(module, title + ".Build.cs"), "");
    for (const source of sources) copyFileSync(source, join(module, basename(source)));
    if (library) writeFileSync(join(project, "purr.packages"), library.manifest);
    const run = spawnSync(purrBin, ["unreal", join(project, "Source"), "-o", out, "--title", title,
        ...(library ? ["--project", project] : [])], { cwd: workDir, env: QUIET_ENV, encoding: "utf8", timeout: 120000 });
    const outPurr = join(out, "game.purr");
    if (run.status !== 0 || !existsSync(outPurr)) {
        return { status: "failed", reason: `purr unreal failed (code ${run.status}):\n${run.stdout}\n${run.stderr}` };
    }
    return { status: "ok", purrPath: outPurr, purr: readFileSync(outPurr, "utf8") };
}

// Strict single-class fixtures use the same C# file for both hosts and spawn from the shared harness.
export async function lowerAll(workDir, fixtureDir, godotBin, purrBin, name = "Courier") {
    workDir = resolve(workDir);
    fixtureDir = resolve(fixtureDir);
    mkdirSync(workDir, { recursive: true });
    const title = name.toLowerCase();
    const cs = join(fixtureDir, name + ".cs");
    const result = {};
    const adapters = {
        unity: () => lowerCSharp(workDir, cs, false, true),
        "godot-csharp": () => lowerCSharp(workDir, cs, true, true),
        web: () => lowerWebTypeScript(workDir, join(fixtureDir, title + ".ts"), title),
        godot: () => lowerGodotGDScript(workDir, godotBin ?? findDefaultGodot(), [join(fixtureDir, title + ".gd")], title),
        unreal: () => lowerUnreal(workDir, purrBin, [join(fixtureDir, name + ".h")], title),
    };
    for (const [frontend, lower] of Object.entries(adapters)) {
        const { status, reason, purr } = await lower();
        if (status !== "ok") throw new Error(`${frontend}: ${reason}`);
        if (!/\bscene\s+Main\s*\{/.test(purr) || !purr.includes("component " + (frontend === "unreal" ? "A" : "") + name)) {
            throw new Error(`${frontend}: expected scene Main and component ${name} in the lowered simulation`);
        }
        result[frontend] = purr;
    }
    return result;
}
