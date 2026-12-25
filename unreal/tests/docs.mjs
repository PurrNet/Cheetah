// purr_docs_unreal_editor: the developer pages' C++ examples (docs/README.md) as Unreal has them, each page's through Unreal's
// header tool and its compiler, which writes nothing. purr_docs_unreal is what purr says of them.
//   node unreal/tests/docs.mjs --unreal <engine folder> --work <purr_unreal_editor's folder> [--pages <slug,...>]
// It compiles by what Unreal's build of the test project left in that folder, so purr_unreal_editor runs first. Windows alone.

import { spawnSync } from "node:child_process";
import { existsSync, mkdirSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { availableParallelism } from "node:os";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

import { building, run } from "./program.mjs";

const args = new Map();
for (let i = 2; i < process.argv.length; i += 2) args.set(process.argv[i], process.argv[i + 1]);
if (!args.get("--unreal") || !args.get("--work")) {
    console.error("node unreal/tests/docs.mjs --unreal <engine folder> --work <purr_unreal_editor's folder> [--pages <slug,...>]");
    process.exit(2);
}
if (process.platform !== "win32") {
    console.log("SKIPPED: the examples are compiled by MSVC's settings for them, on Windows");
    process.exit(0);
}
const root = resolve(dirname(fileURLToPath(import.meta.url)), "..", "..");
const engine = join(resolve(args.get("--unreal")), "Engine"), work = resolve(args.get("--work"));
const project = join(work, "PurrTest"), source = join(root, "unreal", "Purr", "Source"), out = join(work, "docs");
const objects = join(project, "Intermediate", "Build", "Win64", "x64", "UnrealEditor", "Development", "PurrTest");
const manifestAt = join(project, "Intermediate", "Build", "Win64", "PurrTestEditor", "PurrTestEditor.uhtmanifest");
const read = (path) => readFileSync(path, "utf8").replace(/^\uFEFF/, "").replaceAll("\r\n", "\n");
const back = (path) => path.replaceAll("/", "\\");
const slashes = (path) => path.replaceAll("\\", "/");
const compilerFolder = existsSync(join(work, "build.log")) && /^Using Visual Studio .*? toolchain \((.*?)\) and Windows/m.exec(read(join(work, "build.log")))?.[1];
if (!compilerFolder || !existsSync(manifestAt)) {
    console.error(`${work} has no build of the test project: run purr_unreal_editor first.`);
    process.exit(1);
}
const compiler = join(compilerFolder, "bin", "Hostx64", "x64", "cl.exe");

rmSync(out, { recursive: true, force: true });
const pages = args.has("--pages") ? ["--pages", args.get("--pages")] : [];
const wrote = spawnSync(process.execPath, [join(root, "tools", "docs.mjs"), "--snippets", "unreal", join(out, "pages"), ...pages], { encoding: "utf8" });
if (wrote.status) {
    console.error(wrote.stdout + wrote.stderr);
    process.exit(1);
}

// What an example uses and doesn't say, as a page says it once: the plugin's headers, and Unreal's own
const unreals = `Animation/AnimBlueprint.h Blueprint/UserWidget.h Camera/CameraComponent.h Components/AudioComponent.h Components/BoxComponent.h Components/CapsuleComponent.h
Components/PointLightComponent.h Components/SkeletalMeshComponent.h Components/SphereComponent.h Components/SplineComponent.h Components/StaticMeshComponent.h Components/TextBlock.h
Components/TextRenderComponent.h Engine/DataAsset.h Engine/GameInstance.h Engine/LevelStreaming.h Engine/StaticMeshActor.h Engine/World.h EngineUtils.h GameFramework/GameModeBase.h GameFramework/HUD.h
GameFramework/PlayerController.h GameFramework/SaveGame.h GameFramework/SpringArmComponent.h Kismet/GameplayStatics.h Kismet/KismetMathLibrary.h Misc/AutomationTest.h Misc/FileHelper.h PhysicsEngine/PhysicsConstraintComponent.h
Particles/ParticleSystem.h Particles/ParticleSystemComponent.h Sound/SoundBase.h TimerManager.h`.split(/\s+/);
const always = ["CoreMinimal.h", ...readdirSync(join(source, "Purr", "Public")).filter((f) => f.endsWith(".h")).sort(), "../Simulated/PurrChunkViewer.h", "../Simulated/PurrCharacterMovement.h", ...unreals];
const common = `#pragma once\n${always.map((h) => `#include "${h}"\n`).join("")}`;

const headersIn = (folder) => readdirSync(folder, { recursive: true }).map((f) => join(folder, f)).filter((f) => f.endsWith(".h") && readFileSync(f, "utf8").includes('.generated.h"'));

// A page's files as a project's: each header after those it uses, with the include Unreal's header tool wants. Where each of
// their lines is on the page
function lay(from, code) {
    const texts = new Map(readdirSync(from).filter((f) => /\.(h|cpp)$/.test(f)).sort().map((f) => [f, read(join(from, f))]));
    const types = new Map([...texts].filter(([f]) => f.endsWith(".h")).map(([f, s]) => [f, [...s.matchAll(/^(?:class|struct|enum class)\s+(?:\w+_API\s+)?(\w+)\b(?!\s*;)/gm)].map((m) => m[1])]));
    const added = new Map(), state = new Map(), order = [];
    const visit = (file) => {
        if (state.has(file)) return state.get(file) === "done";
        state.set(file, "open");
        let text = texts.get(file);
        const includes = [], forward = [];
        for (const [other, names] of types) {
            if (other === file || !names.some((n) => new RegExp(`\\b${n}\\b`).test(text))) continue;
            if (visit(other)) includes.push(`#include "${other}"`);
            else forward.push(...names.filter((n) => /^[AU]/.test(n)).map((n) => `class ${n};`)); // They use each other
        }
        if (!text.includes(".generated.h")) {
            const lines = text.split("\n"), last = lines.findLastIndex((l) => /^#(include|pragma)/.test(l));
            const own = /^(UCLASS|USTRUCT|UENUM|UINTERFACE)/m.test(text) ? [`#include "${file.slice(0, -2)}.generated.h"`] : [];
            const more = ['#include "Docs.h"', ...includes, ...own, ...forward];
            added.set(file, { after: last + 1, lines: more.length });
            lines.splice(last + 1, 0, ...more);
            text = lines.join("\n");
        }
        writeFileSync(join(code, file), text);
        state.set(file, "done");
        order.push(file);
        return true;
    };
    for (const file of types.keys()) visit(file);
    const units = [...texts.keys()].filter((f) => f.endsWith(".cpp"));
    for (const file of units) writeFileSync(join(code, file), texts.get(file));
    writeFileSync(join(code, "Docs.h"), common);
    writeFileSync(join(code, "All.cpp"), ["Docs.h", ...order, ...units].map((f) => `#include "${f}"\n`).join(""));
    const origins = new Map(JSON.parse(read(join(from, "origins.json"))).map((o) => [o.name, o]));
    return (line) => {
        const m = /^.*?[\\/](\w+\.(?:h|cpp))\((\d+)(?:,\d+)?\)(.*)$/.exec(line), origin = m && origins.get(m[1]);
        if (!origin) return line;
        const more = added.get(m[1]) ?? { after: 0, lines: 0 }, at = +m[2] <= more.after ? +m[2] : Math.max(more.after, +m[2] - more.lines);
        return `${origin.page}:${origin.first + at - 1 - origin.offset}${m[3]}`;
    };
}

const manifest = JSON.parse(read(manifestAt)), given = read(join(objects, "PurrTest.Shared.rsp"));
const unit = readdirSync(objects).filter((f) => f.endsWith(".cpp.obj.rsp") && !f.startsWith("Module")).sort()[0];
const dotnets = join(engine, "Binaries", "ThirdParty", "DotNet");
const dotnet = readdirSync(dotnets).sort().map((v) => join(dotnets, v, "win-x64", "dotnet.exe")).findLast(existsSync), builder = join(engine, "Binaries", "DotNET", "UnrealBuildTool", "UnrealBuildTool.dll");

const defined = readdirSync(objects).some((f) => /^Definitions.*\.h$/.test(f) && read(join(objects, f)).includes(" HTTP_API "));

async function compile(name) {
    const into = join(out, name), code = join(into, "code"), log = join(into, "said.log");
    mkdirSync(code, { recursive: true });
    const placed = lay(join(out, "pages", name), code);
    const said = (what) => read(log).split("\n").filter((l) => what.test(l)).slice(0, 25).map((l) => `  ${placed(l).slice(0, 400)}`).join("\n");
    // The plugin's module and the test's, whose sources are the page's here. The editor's modules use no example
    const own = structuredClone(manifest);
    own.ExternalDependenciesFile = back(join(into, "headers.deps"));
    own.Modules = own.Modules.filter((m) => !["PurrNet", "PurrNetEditor", "PurrEditor", "PurrGraph"].includes(m.Name));
    for (const m of own.Modules.filter((m) => m.Name === "Purr" || m.Name === "PurrTest")) {
        const base = m.Name === "Purr" ? join(source, "Purr") : code, was = m.BaseDirectory, headers = headersIn(base);
        m.IncludePaths = m.IncludePaths.map((p) => p.replace(was, back(base)));
        m.BaseDirectory = back(base);
        m.OutputDirectory = back(join(into, "headers", m.Name));
        m.GeneratedCPPFilenameBase = back(join(into, "headers", m.Name, `${m.Name}.gen`));
        mkdirSync(m.OutputDirectory, { recursive: true });
        m.PublicHeaders = headers.filter((h) => slashes(h).includes("/Public/")).map(back);
        m.PrivateHeaders = headers.filter((h) => !slashes(h).includes("/Public/")).map(back);
        m.ClassesHeaders = [];
    }
    const at = join(into, "PurrTest.uhtmanifest");
    writeFileSync(at, JSON.stringify(own, null, 1));
    const failed = await run("Unreal's header tool", dotnet, [builder, "-Mode=UnrealHeaderTool", join(project, "PurrTest.uproject"), at, "-installed", ...building], log, 120, process.env, join(engine, "Source"));
    if (failed) return said(/error|exception/i) || read(log) || "  It said nothing.";
    // By the words Unreal's build gave a file of the test's, with the page's sources for its own
    const here = slashes(project);
    const words = slashes(given).replaceAll(`${here}/Source/PurrTest`, slashes(code)).replaceAll(`${here}/Source`, slashes(code)).replaceAll(`${here}/Plugins/Purr/Source`, slashes(source))
        .replaceAll(`${here}/Intermediate/Build/Win64/UnrealEditor/Inc/PurrTest/UHT`, slashes(join(into, "headers", "PurrTest")))
        .replaceAll(`${here}/Plugins/Purr/Intermediate/Build/Win64/UnrealEditor/Inc/Purr/UHT`, slashes(join(into, "headers", "Purr"))).split("\n").filter((l) => !["/c", "/Z7"].includes(l));
    const its = read(join(objects, unit)).split("\n").slice(2).filter((l) => !/^\/(Fo|experimental|sourceDependencies)/.test(l));
    const more = ["Source/Runtime/Online/HTTP/Public", "Source/Runtime/PhysicsCore/Public", "Intermediate/Build/Win64/UnrealEditor/Inc/PhysicsCore/UHT"].map((p) => `/I "${slashes(engine)}/${p}"`);
    writeFileSync(join(into, "words.rsp"), [`"${slashes(join(code, "All.cpp"))}"`, ...its, ...words, ...more, ...(defined ? [] : ["/D HTTP_API="]), "/Zs", ""].join("\n"));
    return await run("The compiler", compiler, [`@${join(into, "words.rsp")}`], log, 300, process.env, join(engine, "Source")) ? said(/error|warning/) || read(log) || "  It said nothing." : "";
}

const names = readdirSync(join(out, "pages")), all = names.length;
let failed = 0;
async function work_off() {
    for (let name; (name = names.shift());) {
        const wrong = await compile(name);
        console.log(`${wrong ? "FAIL" : "ok  "} ${name}${wrong ? `\n${wrong}` : ""}`);
        failed += wrong ? 1 : 0;
    }
}
await Promise.all(Array.from({ length: Math.min(+(process.env.PURR_UNREAL_COMPILERS ?? 4), availableParallelism()) }, work_off));
console.log(failed ? `${failed} of ${all} pages' examples don't compile in Unreal` : `the examples of ${all} pages compile in Unreal`);
process.exit(failed ? 1 : 0);
