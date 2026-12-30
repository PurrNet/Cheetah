// What dev.purrnet.cheetah ships of the C# front end, built with .NET and copied into the package, which needs no
// .NET to use them:
//   - the analyzer: the lowering (compiler/csharp/Lowering) inside a Roslyn analyzer (compiler/csharp/Analyzer),
//     Runtime/Api/Analyzer/PurrNet.Cheetah.CSharp.Analyzer.dll;
//   - the porter: the program `purr port` and the editor's "Make Simulated" window run (compiler/csharp/PortTool, the
//     lowering's, the fixes' and the porter's sources in one DLL), Editor/Porter~/purr-port.dll, in a folder Unity
//     doesn't import, with the runtime's settings beside it;
//   - the program beside a dedicated server that runs the game's MatchAuthenticator (compiler/csharp/Authenticator),
//     Editor/Authenticator~/purr-auth.dll, and the same in Godot's addon, csharp/Authenticator;
//   - the quick fixes for the IDEs (compiler/csharp/CodeFixes, built against the workspace API by CodeFixes/Ide),
//     Runtime/Api/Analyzer/IDE~/PurrNet.Cheetah.CSharp.CodeFixes.dll, in a folder Unity doesn't import, which the
//     projects Unity writes for an IDE name beside the analyzer (Editor/PurrIdeFixes.cs).
//
//   node compiler/csharp/Analyzer/build.mjs          builds them (dotnet), copies them in, and records what they were built from
//   node compiler/csharp/Analyzer/build.mjs --copy   only copies the C# files Godot's addon has of Unity's package, and
//                                                    writes its simulated bases' members (no .NET)
//   node compiler/csharp/Analyzer/build.mjs --check  says whether the DLLs in the package are those of the sources as they
//                                                    are, with no .NET: the sources' digests and the DLLs' are compared
//                                                    with built-from.txt (CTest purr_csharp_analyzer_fresh runs it)
//
// A change to the lowering, the analyzer, the porter or the fixes is committed with the DLLs built again from it.

import { createHash } from "node:crypto";
import { execFileSync } from "node:child_process";
import { copyFileSync, existsSync, mkdirSync, readdirSync, readFileSync, statSync, writeFileSync } from "node:fs";
import { dirname, join, relative } from "node:path";
import { fileURLToPath } from "node:url";

const here = dirname(fileURLToPath(import.meta.url));
const csharp = dirname(here);
const repository = dirname(dirname(csharp));
const pkg = join(repository, "unity", "dev.purrnet.cheetah");
const shipped = join(pkg, "Runtime", "Api", "Analyzer", "PurrNet.Cheetah.CSharp.Analyzer.dll");
const godotAnalyzerFolder = join(repository, "godot", "addons", "purr", "csharp", "Analyzer");
const godotShipped = join(godotAnalyzerFolder, "PurrNet.Cheetah.CSharp.Analyzer.dll");
const porterFolder = join(pkg, "Editor", "Porter~");
const porter = join(porterFolder, "purr-port.dll");
const fixesFolder = join(pkg, "Runtime", "Api", "Analyzer", "IDE~");
const fixes = join(fixesFolder, "PurrNet.Cheetah.CSharp.CodeFixes.dll");
const authenticators = [join(pkg, "Editor", "Authenticator~"), join(repository, "godot", "addons", "purr", "csharp", "Authenticator")];
const record = join(here, "built-from.txt");
// Unity's package and Godot's addon ship apart, so each has these files. The package's is the one to change, with what
// one engine has of its own under #if GODOT; Godot's is a copy, which a run of this makes and --check compares.
const both = ["LocalCommands.cs", ...["PurrNet.Cheetah.cs", "PurrNet.Cheetah.Language.cs", "PurrNet.Cheetah.Generic.cs",
    "PurrNet.Cheetah.Identity.References.cs", "NativeArgument.Layout.cs", "PurrTask.cs", "PurrNet.Cheetah.PlainCSharp.Simulated.cs",
    "PurrNet.Cheetah.Authentication.cs", "PurrNet.Cheetah.Packets.cs", "PurrNet.Cheetah.Packets.Fields.cs", "PurrGeometry.cs", "PurrMeshCollider.cs", "PurrNavigation.cs", "PurrChunks.cs",
    "PurrBehaviorTrees.cs"].map((name) => join("Api", name))];
const text = (file) => readFileSync(file, "utf8").replaceAll("\r\n", "\n");
const theirs = dirname(godotAnalyzerFolder);
function have(to, wanted, from) {
    if (existsSync(to) && text(to) === wanted) return;
    if (process.argv.includes("--check"))
        throw new Error(`Godot's ${relative(repository, to)} isn't Unity's ${relative(repository, from)}. Change Unity's, and run node compiler/csharp/Analyzer/build.mjs --copy.`);
    writeFileSync(to, wanted);
}
for (const name of both) have(join(theirs, name), text(join(pkg, "Runtime", name)), join(pkg, "Runtime", name));

// What a file is where GODOT is defined: its `#if GODOT` parts, and none of the others
function godotPart(source) {
    const lines = [];
    let within = null; // In one of those: whether its lines are Godot's
    for (const line of source.split("\n")) {
        if (/^#if !?GODOT$/.test(line)) within = line === "#if GODOT";
        else if (within !== null && line === "#else") within = !within;
        else if (within !== null && line === "#endif") within = null;
        else if (within ?? true) lines.push(line);
    }
    return lines.join("\n");
}
// A simulated class's members, which C# can't give several classes at once: one source, Unity's own base's, written into
// each of Godot's bases (Simulated*.cs in the addon, a base a file)
const members = join(pkg, "Runtime", "Api", "PurrNet.Cheetah.Identity.Members.cs");
const inEach = /abstract partial class SimulatedIdentity\n    \{\n(.*)\n    \}\n\}\n$/s.exec(godotPart(text(members)))[1];
const bases = readdirSync(join(theirs, "Api")).map((name) => /^(Simulated\w*)\.cs$/.exec(name)?.[1])
    .filter((name) => name && text(join(theirs, "Api", `${name}.cs`)).includes(` partial class ${name} : `)).sort();
have(join(theirs, "Api", "Simulated.Members.g.cs"), `// <auto-generated>
// The members of every simulated base, written by \`node compiler/csharp/Analyzer/build.mjs --copy\` from Unity's
// (${relative(repository, members).replaceAll("\\", "/")}). Change that file and run it again.
// </auto-generated>

using System;
using Godot;

namespace PurrNet.Cheetah
{
${bases.map((name) => `    public abstract partial class ${name}\n    {\n${inEach.replaceAll("SimulatedIdentity.", `${name}.`)}\n    }`).join("\n\n")}
}
`, members);
if (process.argv.includes("--copy")) process.exit(0);
// What the porter's program and the authenticators' are run with: .NET 6, which Unity 6000.0's compiler runs on, or the newest there is
const runtimeConfig = `{
  "runtimeOptions": {
    "tfm": "net6.0",
    "rollForward": "LatestMajor",
    "framework": {
      "name": "Microsoft.NETCore.App",
      "version": "6.0.0"
    }
  }
}
`;

// The .cs files under a folder (and its .csproj where `project`), bin and obj left out
function walk(dir, project, files) {
    for (const name of readdirSync(dir)) {
        const path = join(dir, name);
        if (statSync(path).isDirectory()) {
            if (name !== "bin" && name !== "obj") walk(path, project, files);
        } else if (name.endsWith(".cs") || (project && name.endsWith(".csproj"))) {
            files.push(path);
        }
    }
    return files;
}

// A digest of files, each by its path from compiler/csharp and its text with Windows' line endings as git's
function digestOf(files) {
    const hash = createHash("sha256");
    for (const path of files.map((f) => relative(csharp, f).replaceAll("\\", "/")).sort()) {
        hash.update(path + "\0");
        hash.update(readFileSync(join(csharp, path), "utf8").replaceAll("\r\n", "\n") + "\0");
    }
    return hash.digest("hex");
}

// What both have from outside this folder: the package's own file, which the editor shares (the lowerings kept), and the
// table of Godot's inputs, which its GDScript lowering reads
const shared = [join(pkg, "Editor", "CodeGen", "KeptLowerings.cs"), join(repository, "godot", "addons", "purr", "build", "purr_inputs.txt")];

// What the analyzer is made of: its sources and project, the lowering's sources, and the shared files
function sources() {
    return digestOf([...walk(here, true, []), ...walk(join(csharp, "Lowering"), false, []), ...shared]);
}

// ...and the porter: its program's sources and project, the porter's, the fixes' core, the lowering's and the shared files
function porterSources() {
    return digestOf([
        ...walk(join(csharp, "PortTool"), true, []),
        ...walk(join(csharp, "Porter"), false, []),
        join(csharp, "CodeFixes", "AgentSwap.cs"),
        join(csharp, "CodeFixes", "FixOffers.cs"),
        ...walk(join(csharp, "Lowering"), false, []),
        ...shared,
    ]);
}

// ...and the IDEs' fixes: the fixes' two sources and the project that builds them for the package
function fixesSources() {
    const codeFixes = join(csharp, "CodeFixes");
    return digestOf([join(codeFixes, "AgentSwap.cs"), join(codeFixes, "FixOffers.cs"), join(codeFixes, "Fixes.cs"), ...walk(join(codeFixes, "Ide"), true, [])]);
}

// ...and the authenticators' program
function authenticatorSources() {
    return digestOf(walk(join(csharp, "Authenticator"), true, []));
}

function configured(folder, name) {
    const path = join(folder, `${name}.runtimeconfig.json`);
    return existsSync(path) && readFileSync(path, "utf8").replaceAll("\r\n", "\n") === runtimeConfig;
}

function digest(path) {
    return existsSync(path) ? createHash("sha256").update(readFileSync(path)).digest("hex") : "none";
}

if (process.argv.includes("--check")) {
    const said = existsSync(record) ? readFileSync(record, "utf8") : "";
    const want = {
        sources: sources(), dll: digest(shipped), "godot-dll": digest(godotShipped),
        "porter-sources": porterSources(), "porter-dll": digest(porter),
        "fixes-sources": fixesSources(), "fixes-dll": digest(fixes),
        "authenticator-sources": authenticatorSources(), "authenticator-dll": digest(join(authenticators[0], "purr-auth.dll")),
        "godot-authenticator-dll": digest(join(authenticators[1], "purr-auth.dll")),
    };
    const stale = Object.entries(want).filter(([key, value]) => !said.split(/\r?\n/).includes(`${key} ${value}`));
    const config = configured(porterFolder, "purr-port") && authenticators.every((folder) => configured(folder, "purr-auth"));
    if (stale.length || !config) {
        const what = [...stale.map(([k]) => k), ...(config ? [] : ["a program's runtimeconfig.json"])];
        console.error(`The C# analyzer, porter, IDE fixes and authenticators' program in dev.purrnet.cheetah and Godot's addon aren't built from the sources as they are (${what.join(", ")} differ): ` +
            "run `node compiler/csharp/Analyzer/build.mjs` and commit the DLLs with them");
        process.exit(1);
    }
    console.log("The C# analyzer, porter, IDE fixes and authenticators' program in dev.purrnet.cheetah and Godot's addon are built from the sources as they are");
    process.exit(0);
}

execFileSync("dotnet", ["build", join(here, "PurrNet.Cheetah.CSharp.Analyzer.csproj"), "-c", "Release", "-nologo", "-v", "quiet"], { stdio: "inherit" });
copyFileSync(join(here, "bin", "Release", "netstandard2.0", "PurrNet.Cheetah.CSharp.Analyzer.dll"), shipped);
mkdirSync(godotAnalyzerFolder, { recursive: true });
copyFileSync(join(here, "bin", "Release", "netstandard2.0", "PurrNet.Cheetah.CSharp.Analyzer.dll"), godotShipped);
const tool = join(csharp, "PortTool");
execFileSync("dotnet", ["build", join(tool, "PurrNet.Cheetah.CSharp.PortTool.csproj"), "-c", "Release", "-nologo", "-v", "quiet"], { stdio: "inherit" });
mkdirSync(porterFolder, { recursive: true });
copyFileSync(join(tool, "bin", "Release", "net6.0", "purr-port.dll"), porter);
writeFileSync(join(porterFolder, "purr-port.runtimeconfig.json"), runtimeConfig);
const auth = join(csharp, "Authenticator");
execFileSync("dotnet", ["build", join(auth, "PurrNet.Cheetah.CSharp.Authenticator.csproj"), "-c", "Release", "-nologo", "-v", "quiet"], { stdio: "inherit" });
for (const folder of authenticators) {
    mkdirSync(folder, { recursive: true });
    copyFileSync(join(auth, "bin", "Release", "net6.0", "purr-auth.dll"), join(folder, "purr-auth.dll"));
    writeFileSync(join(folder, "purr-auth.runtimeconfig.json"), runtimeConfig);
}
const ide = join(csharp, "CodeFixes", "Ide");
execFileSync("dotnet", ["build", join(ide, "PurrNet.Cheetah.CSharp.CodeFixes.Ide.csproj"), "-c", "Release", "-nologo", "-v", "quiet"], { stdio: "inherit" });
mkdirSync(fixesFolder, { recursive: true });
copyFileSync(join(ide, "bin", "Release", "netstandard2.0", "PurrNet.Cheetah.CSharp.CodeFixes.dll"), fixes);
writeFileSync(record, `sources ${sources()}\ndll ${digest(shipped)}\ngodot-dll ${digest(godotShipped)}\nporter-sources ${porterSources()}\nporter-dll ${digest(porter)}\n` +
    `fixes-sources ${fixesSources()}\nfixes-dll ${digest(fixes)}\n` +
    `authenticator-sources ${authenticatorSources()}\nauthenticator-dll ${digest(join(authenticators[0], "purr-auth.dll"))}\n` +
    `godot-authenticator-dll ${digest(join(authenticators[1], "purr-auth.dll"))}\n`);
console.log(`Built ${[shipped, godotShipped, porter, fixes, ...authenticators.map((f) => join(f, "purr-auth.dll"))].map((f) => relative(repository, f).replaceAll("\\", "/")).join(", ")}`);
