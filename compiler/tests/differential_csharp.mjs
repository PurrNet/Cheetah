// Optional C# source and independent CLR execution for the generated integer corpus.
import { spawnSync } from "node:child_process";
import { mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { fileURLToPath } from "node:url";

function dotnet(cwd, ...args) {
    const run = spawnSync("dotnet", args, { cwd, encoding: "utf8", timeout: 180000 });
    if (run.status !== 0) throw Error([run.error, run.stdout, run.stderr].filter(Boolean).join("\n"));
    return run.stdout;
}

function helpers(expressions) {
    return expressions.filter(e => e.helper).map(e => "static " + e.helper.replace("mut int", "int")).join("\n");
}

export function lowerProbe(out, host, expressions, pair) {
    const tool = join(out, "tool");
    const cli = fileURLToPath(new URL("../csharp/Cli/", import.meta.url));
    dotnet(out, "build", cli, "-o", tool, "-c", "Release", "--nologo", "-v", "q");
    const source = join(out, "Probe.cs");
    const input = (name, i) => (pair ? "[Default(" + pair[i] + ")] " : "") + "public int " + name + ";";
    const lines = [
        "using PurrNet.Cheetah;",
        '[assembly: Settings(title = "generated", tickRate = 60)]',
        "public struct Main : IScene { }", "public struct Probe : ISingleton {",
        input("a", 0), input("b", 1), "[Length(" + expressions.length + ")] public int[] results;", "}",
        "public static class Systems {", helpers(expressions),
        "[Simulate] public static void Evaluate(ref Probe probe) {",
        expressions.some(e => /\bx\b/.test(e.text)) && "    int x = probe.a;",
        expressions.some(e => /\by\b/.test(e.text)) && "    int y = probe.b;",
        ...expressions.map((expr, i) => "    probe.results[" + i + "] = " + expr.text + ";"), "}", "}",
    ];
    writeFileSync(source, lines.filter(Boolean).join("\n") + "\n");
    const target = join(out, "probe.purr");
    dotnet(out, join(tool, "purr-cs.dll"), ...(host === "unity" ? [] : ["--host", "godot"]), source, "-o", target);
    return readFileSync(target, "utf8");
}

export function verifyHost(out, expressions) {
    const project = join(out, "clr");
    mkdirSync(project, { recursive: true });
    writeFileSync(join(project, "Reference.csproj"), '<Project Sdk="Microsoft.NET.Sdk"><PropertyGroup>' +
        '<TargetFramework>net8.0</TargetFramework><OutputType>Exe</OutputType></PropertyGroup></Project>\n');
    // Keep Roslyn arithmetic untouched. The CLR throws on some divisions and remainders for
    // which Purr defines a value. Those samples are still checked against BigInt by the C test.
    const lines = [
        "using System;", "using System.IO;", "class Reference {", helpers(expressions),
        "static int Eval(int index, int x, int y) { switch(index) {",
        ...expressions.map((expr, i) => "    case " + i + ": return " + expr.text + ";"),
        "    default: throw new ArgumentOutOfRangeException(); } }",
        "static void Main(string[] args) {",
        "    using var file = new BinaryReader(File.OpenRead(args[0]));",
        "    uint seed = file.ReadUInt32(); int count = file.ReadInt32(), rows = file.ReadInt32();",
        "    int checkedValues = 0, exceptions = 0;",
        "    for (int row = 0; row < rows; row++) {",
        "        int x = file.ReadInt32(), y = file.ReadInt32();",
        "        for (int i = 0; i < count; i++) {",
        "            int expected = file.ReadInt32(), value;",
        "            try { value = Eval(i, x, y); }",
        "            catch (DivideByZeroException) { exceptions++; continue; }",
        "            catch (OverflowException) { exceptions++; continue; }",
        '            if (value != expected) throw new Exception($"seed {seed} expression {i} sample {row}: expected {expected}, CLR {value}");',
        "            checkedValues++;",
        "        }",
        "    }",
        '    Console.WriteLine($"CLR vs BigInt: {checkedValues} comparisons, {exceptions} throwing samples");',
        "} }",
    ];
    writeFileSync(join(project, "Program.cs"), lines.join("\n") + "\n");
    process.stdout.write(dotnet(project, "run", "-c", "Release", "--", join(out, "oracle.bin")));
}
