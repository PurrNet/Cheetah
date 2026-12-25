// Times the package's post-processor (unity/dev.purrnet.cheetah/Editor/CodeGen) outside Unity, on assemblies Unity has
// compiled: what each compile of a game waits for after its C#.
//
//   node tools/bench_weaver.mjs --project <a project an editor has built> --unity-data <that editor's Editor/Data>
//                               [--assembly <name>] [--rounds 14] [--against <revision or folder>]
//
// Each assembly of the project that has the package's API among its references is woven --rounds times in one process, as
// Unity's stays: the first time, and the middle one of the later half. --against weaves with another CodeGen too (a git
// revision's, or a folder's), the two in turn, and says whether they write and say the same, byte for byte. The project is
// only read, but Library/Purr/woven, which a weave writes for the editor. Run it with nothing else building.
import { spawnSync } from "node:child_process";
import { existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { basename, dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const repo = dirname(dirname(fileURLToPath(import.meta.url))), source = "unity/dev.purrnet.cheetah/Editor/CodeGen";
const opts = { project: null, "unity-data": null, assembly: null, rounds: "14", against: null };
for (let i = 2; i < process.argv.length; i += 2) {
    const name = process.argv[i].slice(2);
    if (!process.argv[i].startsWith("--") || !(name in opts) || process.argv[i + 1] === undefined) usage();
    opts[name] = process.argv[i + 1];
}
if (!opts.project || !opts["unity-data"]) usage();

function usage() {
    console.error("usage: node tools/bench_weaver.mjs --project <built project> --unity-data <Editor/Data> [--assembly <name>] [--rounds N] [--against <revision or folder>]");
    process.exit(2);
}

function run(exe, args, cwd = repo) {
    const done = spawnSync(exe, args, { cwd, windowsHide: true, encoding: "utf8", maxBuffer: 1 << 28 });
    if (done.status !== 0)
        throw new Error(`${exe} ${args.slice(0, 2).join(" ")} ... failed (exit ${done.status}):\n${(done.stdout ?? "").slice(0, 4000)}${done.stderr ?? done.error}`);
    return done.stdout;
}

const project = resolve(opts.project), data = resolve(opts["unity-data"]);
const need = (path, what) => { if (!existsSync(path)) throw new Error(`${path} isn't there: ${what}`); return path; };
const cache = need(join(project, "Library/PackageCache"), "open the project in Unity once, so its packages and scripts are there");
const cecil = readdirSync(cache).find(name => name.startsWith("com.unity.nuget.mono-cecil"));
if (!cecil) throw new Error(`${cache} has no com.unity.nuget.mono-cecil, which the package depends on: is dev.purrnet.cheetah in the project?`);
const references = [...["Mono.Cecil", "Mono.Cecil.Mdb", "Mono.Cecil.Pdb", "Mono.Cecil.Rocks"].map(name => join(cache, cecil, name + ".dll")),
    join(data, "Managed/Unity.CompilationPipeline.Common.dll")].map(path => need(path, "is --unity-data the editor's Editor/Data?"));

// Unity's side of a post-processor: an assembly as the compiler left it, its references and its defines
const program = `
using System; using System.Diagnostics; using System.IO; using System.Linq; using System.Security.Cryptography;
using Unity.CompilationPipeline.Common.ILPostProcessing;
class Compiled : ICompiledAssembly { public InMemoryAssembly InMemoryAssembly { get; set; } public string Name { get; set; } public string[] References { get; set; } public string[] Defines { get; set; } }
static class Weaves { static void Main(string[] args) {
    var lines = File.ReadAllLines(Path.ChangeExtension(args[0], ".rsp"));
    string[] of(string option) => lines.Where(l => l.StartsWith("-" + option) || l.StartsWith("/" + option)).Select(l => l.Substring(option.Length + 1).Trim('"')).ToArray();
    var references = of("r:").Select(r => r.EndsWith(".ref.dll") ? r.Substring(0, r.Length - 8) + ".dll" : r).ToArray();
    for (int i = 0; i < int.Parse(args[1]); i++) {
        var compiled = new Compiled { Name = Path.GetFileNameWithoutExtension(args[0]), References = references, Defines = of("define:"),
            InMemoryAssembly = new InMemoryAssembly(File.ReadAllBytes(args[0]), File.ReadAllBytes(Path.ChangeExtension(args[0], ".pdb"))) };
        var clock = Stopwatch.StartNew();
        var result = new PurrNet.Cheetah.CodeGen.PurrPostProcessor().Process(compiled);
        Console.WriteLine("ms " + clock.Elapsed.TotalMilliseconds.ToString(System.Globalization.CultureInfo.InvariantCulture));
        if (i > 0) continue;
        if (result?.InMemoryAssembly != null) Console.WriteLine("wrote " + Convert.ToBase64String(SHA256.HashData(result.InMemoryAssembly.PeData)) + " " + Convert.ToBase64String(SHA256.HashData(result.InMemoryAssembly.PdbData)));
        foreach (var said in result?.Diagnostics.ToArray() ?? new Unity.CompilationPipeline.Common.Diagnostics.DiagnosticMessage[0]) Console.WriteLine($"said {said.File}({said.Line},{said.Column}): {said.DiagnosticType} {said.MessageData}");
    }
} }
`;

const work = mkdtempSync(join(tmpdir(), "purr-bench-weaver-"));
try {
    const framework = `net${run("dotnet", ["--version"]).trim().split(".")[0]}.0`;
    const built = (name, at, codegen) => {
        const folder = join(work, at);
        mkdirSync(folder);
        writeFileSync(join(folder, "Weaves.cs"), program);
        writeFileSync(join(folder, "weaves.csproj"), `<Project Sdk="Microsoft.NET.Sdk"><PropertyGroup><OutputType>Exe</OutputType><TargetFramework>${framework}</TargetFramework>
<EnableDefaultCompileItems>false</EnableDefaultCompileItems></PropertyGroup><ItemGroup><Compile Include="Weaves.cs;${codegen}/*.cs" />
${references.map(path => `<Reference Include="${path}" />`).join("\n")}</ItemGroup></Project>\n`);
        run("dotnet", ["build", folder, "-c", "Release", "-o", join(folder, "out"), "-nologo", "-v", "quiet"]);
        return { name, dll: join(folder, "out/weaves.dll") };
    };
    const variants = [built("the checkout's", "checkout", join(repo, source))];
    if (opts.against) {
        let codegen = resolve(opts.against);
        if (!existsSync(codegen)) {
            codegen = join(work, "codegen");
            mkdirSync(codegen);
            for (const path of run("git", ["ls-tree", "--name-only", opts.against, source + "/"]).split("\n").filter(p => p.endsWith(".cs")))
                writeFileSync(join(codegen, basename(path)), run("git", ["show", `${opts.against}:${path}`]));
        }
        variants.push(built(opts.against, "other", codegen));
    }

    const artifacts = need(join(project, "Library/Bee/artifacts"), "open the project in Unity once, so its scripts are compiled");
    const assemblies = readdirSync(artifacts).filter(name => name.endsWith(".dag")).flatMap(dag => readdirSync(join(artifacts, dag)).filter(name => name.endsWith(".rsp"))
        .map(name => join(artifacts, dag, name.slice(0, -4) + ".dll"))).filter(dll => existsSync(dll) && existsSync(dll.slice(0, -4) + ".pdb")
        && (!opts.assembly || basename(dll) === opts.assembly + ".dll") && readFileSync(dll.slice(0, -4) + ".rsp", "utf8").includes("PurrNet.Cheetah.Api"));
    let woven = 0, differ = 0;
    for (const dll of assemblies) {
        const results = variants.map(({ name, dll: weaves }) => {
            const lines = run("dotnet", ["exec", weaves, dll, opts.rounds], project).split(/\r?\n/).filter(Boolean);
            const ms = lines.filter(l => l.startsWith("ms ")).map(l => Number(l.slice(3))), late = ms.slice(ms.length >> 1).sort((a, b) => a - b);
            return { name, first: ms[0], warm: late[late.length >> 1], left: lines.filter(l => !l.startsWith("ms ")).join("\n") };
        });
        if (!results.some(r => r.left)) continue; // (the package's own, and any with nothing to weave)
        woven++;
        console.log(`${basename(dll, ".dll")} (${(readFileSync(dll).length / 1024).toFixed(0)} KB)`);
        for (const { name, first, warm } of results) console.log(`  ${name}: ${warm.toFixed(0)} ms, the first time ${first.toFixed(0)}`);
        if (results.length > 1 && results[0].left !== results[1].left) {
            differ++;
            console.log(`  the two weave it differently:\n${results.map(r => `    ${r.name}: ${r.left.replaceAll("\n", "\n      ")}`).join("\n")}`);
        }
    }
    if (woven === 0) throw new Error(`nothing in ${artifacts} is woven${opts.assembly ? ` by the name ${opts.assembly}` : ""}: is there simulated code in the project, compiled by an editor?`);
    if (opts.against && differ === 0) console.log(`both wove the same, byte for byte: ${woven} assembl${woven === 1 ? "y" : "ies"}`);
    process.exitCode = differ === 0 ? 0 : 1;
} finally {
    rmSync(work, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
}
