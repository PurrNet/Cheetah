// Godot's C#. Make Simulated reads GDScript only, so `mark` stands in for it: it writes what the page on moving a game
// to Cheetah tells a C# developer to write, by the words alone, whatever the code does.
//
//   - A class whose base is Node2D, Node3D or a body or an area that moves derives from its simulated one, with the project's
//     classes above and under it: the bases Make Simulated takes of GDScript, less the scripts that hold a camera.
//   - _PhysicsProcess becomes a [Simulate] method with Match.DeltaTime as its seconds, and so does _Process in a class with no
//     _PhysicsProcess. _Ready becomes an [On<Events.Spawned>] one and _ExitTree an [On<Events.Destroyed>] one.
//
// Everything else stays as its author wrote it. purr-cs then lowers the project with the words the addon's build runs it
// with, and `purr schedule` checks the Purr it wrote. No Godot is started and the project's .csproj isn't built, so
// nothing of the project runs; what a scene brings to the match isn't known.
//
// Godot's own source generator writes part of each class (SignalName, the signals' events), and purr-cs doesn't run it.
// Where that stops it, the refusal is noted, and the project is taken again with what the generator writes, for the rest.

import { cpSync, existsSync, mkdirSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { basename, dirname, join, relative, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { run } from "../../tools/test_program.mjs";
import { Away } from "./fetch.mjs";
import { fault, filesOf, linesOf, problemsOf, textOf } from "./said.mjs";

const root = join(dirname(fileURLToPath(import.meta.url)), "../.."), GODOT = "4.7.2";

export const needs = ["purr", "godot-addon"];
export const kinds = ["*.cs", "*.csproj", "project.godot"];

export async function tools(options, work) {
    const dotnet = options.dotnet, csharp = options.csharp ? resolve(options.csharp) : join(root, "compiler/csharp"), purrCs = join(csharp, "Cli/bin/Release/net8.0/purr-cs.dll");
    if (!existsSync(purrCs)) throw new Error(`there's no ${purrCs}. Build it: dotnet build -c Release compiler/csharp/Cli`);
    // The addon's API against Godot's own GodotSharp, as a project's build makes it, and Godot's source generator
    const at = join(work, "godot-csharp"), packages = join(at, "nuget"), api = join(at, "api");
    if (!existsSync(join(api, "PurrNet.Cheetah.Godot.Api.dll"))) {
        rmSync(api, { recursive: true, force: true });
        cpSync(join(resolve(options["godot-addon"]), "csharp"), join(at, "addons/purr/csharp"), { recursive: true });
        const made = await run(dotnet, ["build", join(at, "addons/purr/csharp/PurrNet.Cheetah.Godot.Api.csproj"), "-c", "Release", `-p:GodotSharpVersion=${GODOT}`, "-o", api, "--nologo", "-v", "q"],
            { what: "building the addon's API", cwd: at, seconds: 600, env: { NUGET_PACKAGES: packages, DOTNET_CLI_TELEMETRY_OPTOUT: "1", MSBUILDDISABLENODEREUSE: "1" } });
        if (made.why) throw new (/\bNU1301\b/.test(made.out) ? Away : Error)(`${made.why}\n${made.out.slice(-1500)}`); // NuGet's site didn't answer
    }
    const listed = async (words) => (await run(dotnet, words, { what: `dotnet ${words[0]}`, seconds: 60 })).out.trim().split(/\r?\n/).map((line) => /^(?:\S+ )?(\S+) \[(.+)\]$/.exec(line)).filter(Boolean).map((found) => ({ version: found[1], at: found[2] }));
    const sdk = (await listed(["--list-sdks"])).at(-1), packs = join(dirname(sdk.at), "packs/Microsoft.NETCore.App.Ref");
    const pack = readdirSync(packs).filter((name) => /^8\./.test(name)).sort().at(-1) ?? readdirSync(packs).sort().at(-1), ref = join(packs, pack, "ref"), net = join(ref, readdirSync(ref)[0]);
    return {
        purr: resolve(options.purr), dotnet, purrCs, csc: join(sdk.at, sdk.version, "Roslyn/bincore/csc.dll"),
        sharp: join(packages, "godotsharp", GODOT, "lib/net8.0/GodotSharp.dll"), api: join(api, "PurrNet.Cheetah.Godot.Api.dll"),
        generator: join(packages, "godot.sourcegenerators", GODOT, "analyzers/dotnet/cs/Godot.SourceGenerators.dll"),
        net: readdirSync(net).filter((name) => name.endsWith(".dll")).map((name) => join(net, name)),
    };
}

const PLAIN = /(^|\/)(addons|obj|bin|\.[^/]*)\//; // What the addon's build leaves out too
const scriptsOf = (folder) => filesOf(folder, /\.cs$/).filter((path) => !PLAIN.test(path) && !path.startsWith(`${GENERATED}/`));
const GENERATED = "Godot.SourceGenerators";

/** C#'s own errors in the project as `dotnet build` finds them, with what Godot's generator writes; into `out`, that. */
async function csharp(tools, folder, out, files) {
    rmSync(out, { recursive: true, force: true });
    mkdirSync(join(out, "generated"), { recursive: true });
    const project = filesOf(folder, /\.csproj$/).filter((path) => !path.includes("/"))[0], said = project ? textOf(join(folder, project)) : "";
    const set = (name) => new RegExp(`<${name}>\\s*([^<]*?)\\s*</${name}>`).exec(said)?.[1];
    const config = join(out, "globalconfig");
    writeFileSync(config, `is_global = true\nbuild_property.GodotProjectDir = ${resolve(folder).replaceAll("\\", "/")}/\nbuild_property.GodotSourceGenerators = enabled\n`);
    const added = [];
    if (set("ImplicitUsings") === "enable") {
        added.push(join(out, "usings.cs"));
        writeFileSync(added[0], ["System", "System.Collections.Generic", "System.IO", "System.Linq", "System.Net.Http", "System.Threading", "System.Threading.Tasks"].map((name) => `global using global::${name};\n`).join(""));
    }
    writeFileSync(join(out, "all.rsp"), [
        "-target:library", `-out:"${join(out, "game.dll")}"`, "-nologo", "-warn:0", "-utf8output", "-preferreduilang:en-US", `-langversion:${set("LangVersion") ?? "12.0"}`, "-unsafe+",
        ...(set("Nullable") ? [`-nullable:${set("Nullable")}`] : []), "-define:GODOT;GODOT_WINDOWS;GODOT_PC;TOOLS;DEBUG;TRACE;GODOT4;GODOT4_OR_GREATER;NET8_0;NET8_0_OR_GREATER;NET6_0_OR_GREATER;NET7_0_OR_GREATER",
        ...[tools.sharp, tools.api, ...tools.net].map((path) => `-r:"${path}"`), `-analyzer:"${tools.generator}"`, `-analyzerconfig:"${config}"`, `-generatedfilesout:"${join(out, "generated")}"`,
        ...[...files, ...added].map((path) => `"${path}"`),
    ].join("\n"));
    const ran = await run(tools.dotnet, ["exec", tools.csc, "-noconfig", `@${join(out, "all.rsp")}`], { what: "csc", cwd: folder, seconds: 300, env: { DOTNET_ROLL_FORWARD: "Major" } });
    const errors = [...ran.out.matchAll(/^(?:(.+?)\((\d+),(\d+)\): )?error (\w+): (.*)$/gm)].map(([, file, line, , code, message]) => ({ file: file ? relative(folder, resolve(folder, file)).replaceAll("\\", "/") : "", line: Number(line ?? 0), code, message }));
    if (!errors.length && ran.why) throw new Error(`${ran.why}\n${ran.out.slice(-800)}`);
    return errors;
}

export const prepare = (asked) => asked.slot(() => prepared(asked));

async function prepared({ source, folder, tools }) {
    cpSync(source, folder, { recursive: true, filter: (path) => !/[\\/]\.(git|fetched)$/.test(path) });
    // Those C# doesn't take without a package of NuGet's, or at all, are taken out, with those that fail without them
    const broken = new Map(), why = [];
    for (let round = 0; ; round++) {
        const errors = await csharp(tools, folder, `${folder}.csc`, scriptsOf(folder));
        if (!errors.length) break;
        why.push(...errors.map((error) => `${error.file}(${error.line}): ${error.code} ${error.message}`));
        const files = new Set(errors.map((error) => error.file).filter((file) => file && existsSync(join(folder, file))));
        if (!files.size || round === 12) throw new Error(`its C# doesn't compile untouched: ${why.slice(0, 5).join("; ")}`);
        for (const file of files) {
            broken.set(file, errors.find((error) => error.file === file).message);
            rmSync(join(folder, file));
        }
    }
    writeFileSync(`${folder}.broken.txt`, why.join("\n"));
    const scripts = scriptsOf(folder).map((path) => ({ path, lines: linesOf(textOf(join(folder, path))) }));
    return { scripts, broken: [...broken].map(([path, why]) => ({ path, why })) };
}

export const copy = (from, to) => cpSync(from, to, { recursive: true });

const BASES = { Node3D: "SimulatedIdentity", Node2D: "SimulatedIdentity2D", ...Object.fromEntries(["Area", "CharacterBody", "RigidBody", "AnimatableBody"].flatMap((name) => [`${name}2D`, `${name}3D`]).concat("VehicleBody3D").map((name) => [name, `Simulated${name}`])) };
const CLASS = /\bclass\s+(\w+)\s*(?:<[^>{]*>)?\s*:\s*((?:global::)?(?:Godot\.)?)(\w+)/g;

/** Every class of the project that is on a node the match can have: name → { file, base, root } */
function classesOf(folder) {
    const all = new Map();
    for (const file of scriptsOf(folder)) for (const [, name, , base] of textOf(join(folder, file)).matchAll(CLASS)) if (!all.has(name)) all.set(name, { name, file, base });
    for (const one of all.values()) {
        let top = one;
        for (let up = 0; all.has(top.base) && up < 50; up++) top = all.get(top.base);
        one.root = top.base;
        one.top = top.name;
    }
    return new Map([...all].filter(([, one]) => BASES[one.root]));
}

const EVENTS = [
    { name: "_PhysicsProcess", as: "MatchTick", mark: "[Simulate]", seconds: true },
    { name: "_Process", as: "MatchTick", mark: "[Simulate]", seconds: true, unless: "_PhysicsProcess" },
    { name: "_Ready", as: "MatchBegin", mark: "[On<Events.Spawned>]" },
    { name: "_ExitTree", as: "MatchEnd", mark: "[On<Events.Destroyed>]" },
];

/** The scripts `chosen` ("." for all) marked, with the classes above and under theirs. */
export function mark(folder, chosen) {
    const all = classesOf(folder), whole = chosen.includes("."), ported = new Map(), plain = [], texts = new Map();
    const text = (file) => texts.get(file) ?? texts.set(file, textOf(join(folder, file))).get(file);
    const camera = (one) => whole && ["Node3D", "Node2D"].includes(one.root) && /\bCamera[23]D\b/.test(text(one.file));
    const tops = new Set([...all.values()].filter((one) => (whole || chosen.includes(one.file)) && !camera(one)).map((one) => one.top));
    const taken = [...all.values()].filter((one) => tops.has(one.top));
    for (const one of all.values()) if (!tops.has(one.top) && camera(one)) plain.push({ path: one.file, why: "it holds a camera" });
    const has = (name, method) => all.has(name) && new RegExp(`\\boverride\\s+(?:async\\s+)?void\\s+${method}\\s*\\(`).test(text(all.get(name).file));
    const family = (one) => taken.filter((other) => other.top === one.top);
    // Asked before anything is renamed
    const plans = taken.map((one) => ({
        one, events: EVENTS.filter((event) => !event.unless || !family(one).some((other) => has(other.name, event.unless))).map((event) => {
            let over = false;
            for (let up = one.base; all.has(up); up = all.get(up).base) over ||= has(up, event.name);
            return { ...event, over };
        }),
    }));
    for (const { one, events } of plans) {
        let code = text(one.file);
        for (const { name, as, mark, seconds, over } of events) {
            const signature = (async, takes) => `${over ? "" : `${mark} `}public ${over ? "override" : "virtual"} ${async ? "async PurrTask" : "void"} ${as}()`;
            const starts = (takes) => (seconds && /(\w+)\s*$/.exec(takes) ? ` ${/^\s*(\w+)/.exec(takes)[1]} ${/(\w+)\s*$/.exec(takes)[1]} = Match.DeltaTime;` : "");
            code = code.replace(new RegExp(`\\b(?:public|protected)\\s+(?:sealed\\s+)?override\\s+(async\\s+)?void\\s+${name}\\s*\\(([^)]*)\\)(\\s*)(\\{|=>\\s*([^;]*);)`, "g"),
                (all, async, takes, gap, opens, only) => (opens === "{" ? `${signature(async)}${gap}{${starts(takes)}` : `${signature(async)} {${starts(takes)} ${only}; }`));
            code = code.replace(new RegExp(`\\bbase\\.${name}\\s*\\([^;]*\\)\\s*;`, "g"), over ? `base.${as}();` : "");
        }
        if (BASES[one.base]) code = code.replace(new RegExp(`(\\bclass\\s+${one.name}\\s*(?:<[^>{]*>)?\\s*:\\s*)(?:global::)?(?:Godot\\.)?${one.base}\\b`), `$1${BASES[one.base]}`);
        if (!/^\s*using\s+PurrNet\.Cheetah\s*;/m.test(code)) code = `using PurrNet.Cheetah;\n${code}`;
        texts.set(one.file, code);
        ported.set(one.file, whole || chosen.includes(one.file) ? "chosen" : "it is in one line of classes with it");
    }
    for (const path of ported.keys()) writeFileSync(join(folder, path), texts.get(path));
    return { ported: [...ported].map(([path, why]) => ({ path, why })), plain: plain.filter(({ path }) => !ported.has(path)), changed: [...ported.keys()] };
}

export const port = async ({ folder, chosen }) => ({ faults: [], ...mark(folder, chosen) });

async function lowered({ folder, tools }) {
    const out = `${folder}.out`, purr = join(out, "game.purr");
    rmSync(out, { recursive: true, force: true });
    mkdirSync(out, { recursive: true });
    const ran = await run(tools.dotnet, [tools.purrCs, "--host", "godot", folder, "-o", purr, "--line-map", `${purr}.map`, "--godot-manifest", join(out, "godot_csharp.json"), "--assembly", "Game",
        "--godot-sharp", tools.sharp, "--godot-api", tools.api, "--messages", "json"], { what: "purr-cs", seconds: 600 });
    const problems = problemsOf(ran, folder, "purr-cs");
    if (problems.length) return problems;
    if (!existsSync(purr)) return [fault("front end", "purr-cs said nothing and wrote no game.purr")];
    if (!/^scene\s/m.test(readFileSync(purr, "utf8"))) writeFileSync(join(out, "scene.purr"), "scene Main { }\n");
    return problemsOf(await run(tools.purr, ["schedule", out, "--dev", "--messages", "json"], { what: "purr schedule", seconds: 300 }), folder, "purr schedule");
}

export async function build({ folder, tools }) {
    const first = await lowered({ folder, tools }), wrong = first.filter((problem) => /^CS\d/.test(problem.code));
    if (!wrong.length) return { ok: !first.length, problems: first };
    // C#'s own errors: those the C# build has too are the marks', and those it hasn't are of purr-cs's compile alone
    const out = `${folder}.csc`, real = await csharp(tools, folder, out, scriptsOf(folder)), key = (one) => `${one.file}:${one.line}:${one.code}`, known = new Set(real.map(key));
    const problems = first.map((problem) => (/^CS\d/.test(problem.code) ? { ...problem, stage: known.has(key(problem)) ? "csharp" : "front end" } : problem));
    if (real.length) return { ok: false, problems };
    const parts = filesOf(join(out, "generated"), /_Script(Signals|Methods|Properties)\.generated\.cs$/);
    if (!parts.length) return { ok: false, problems };
    for (const path of parts) {
        mkdirSync(join(folder, GENERATED), { recursive: true });
        cpSync(join(out, "generated", path), join(folder, GENERATED, basename(path)));
    }
    const rest = await lowered({ folder, tools });
    rmSync(join(folder, GENERATED), { recursive: true, force: true });
    return { ok: false, problems: [...problems, ...rest.filter((problem) => !problem.file.startsWith(`${GENERATED}/`) && !problems.some((one) => key(one) === key(problem)))] };
}

export function reset({ folder, template, changed }) {
    for (const path of changed) cpSync(join(template, path), join(folder, path));
}
