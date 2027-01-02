// The C# half of a game's check of who joins, with no engine: a game's assembly compiled
// against the package's API, its authenticator put beside a made-up server by `purr-auth --publish`, and asked as a
// server asks it.
//
//   node compiler/csharp/Authenticator/test.mjs [--purr <purr>]
//
// With a purr, which fetches Linux' .NET once a machine, it's put beside a server for Linux too, and asked there where
// this is Linux or Docker runs it.
import { spawn, spawnSync } from "node:child_process";
import { existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, realpathSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { createInterface } from "node:readline";
import { fileURLToPath } from "node:url";
import { askOnLinux, noLinux } from "../../../tools/on_linux.mjs";

const here = dirname(fileURLToPath(import.meta.url));
const repository = join(here, "..", "..", "..");
// By its real path: macOS' is a link, which the relative paths msbuild makes to the repository miss
const folder = realpathSync(mkdtempSync(join(tmpdir(), "purr auth ")));
const purr = process.argv.includes("--purr") ? resolve(process.argv[process.argv.indexOf("--purr") + 1]) : "";
const env = { ...process.env, DOTNET_CLI_TELEMETRY_OPTOUT: "1", DOTNET_NOLOGO: "1" };

function check(ok, what, ...seen) {
    if (!ok) throw new Error([what, ...seen.map((s) => (typeof s === "string" ? s : JSON.stringify(s)))].join("\n"));
}

function dotnet(...args) {
    const ran = spawnSync("dotnet", args, { encoding: "utf8", env });
    return { code: ran.status, said: ran.stdout + ran.stderr };
}

const game = `
using System;
using System.Collections.Generic;
using System.Threading.Tasks;
using PurrNet.Cheetah;

[assembly: Settings(tickRate = 30, prediction = Prediction.Delay, authenticator = typeof(SteamAuth))]
public enum Store : ulong { Steam = 1, Other = ulong.MaxValue }
public struct Badge { public int level; public string name; }
public class Ticket
{
    public string token;
    public byte[] bytes;
    public Store store;
    public List<Badge> badges;
    public int[] numbers;
    public string none;
}
public abstract class Checks : MatchAuthenticator<Ticket> { protected int asked; }
public class SteamAuth : Checks
{
    public static bool waits = true;
    readonly Dictionary<string, int> seen = new Dictionary<string, int>();

    protected override Task<Ticket> GetClientPayload()
    {
        UnityEngine.Debug.Log("the joining machine has its engine");
        return Task.FromResult(new Ticket { token = "tok\\u00e9n", bytes = new byte[] { 1, 2, 3 }, store = Store.Other,
            badges = new List<Badge> { new Badge { level = 7, name = "seven" } }, numbers = new[] { -1, 2 } });
    }

    protected override async Task<AuthenticationResult> ValidateClientPayload(Ticket ticket)
    {
        var thread = Environment.CurrentManagedThreadId;
        if (waits) await Task.Delay(20);
        else await Task.Yield();
        if (Environment.CurrentManagedThreadId != thread) throw new Exception("another thread");
        Console.WriteLine("checking " + ticket.token);
        if (ticket.token == "throws") throw new InvalidOperationException("the store is down");
        if (ticket.token == "bad") return AuthenticationResult.Deny("Buy the game \\u2014 please");
        if (ticket.badges[0].name != "seven" || ticket.badges[0].level != 7 || ticket.bytes.Length != 3 || ticket.numbers[0] != -1
            || ticket.store != Store.Other || ticket.none != null) return AuthenticationResult.Deny("not what was sent");
        seen[ticket.token] = ++asked;
        return AuthenticationResult.Accept(ticket.token + " " + asked);
    }
}
public class EngineAuth : MatchAuthenticator<string>
{
    protected override Task<string> GetClientPayload() => Task.FromResult("x");
    protected override async Task<AuthenticationResult> ValidateClientPayload(string ticket)
    {
        await Task.Yield();
        Func<string, AuthenticationResult> made = t => Helper.Check(t);
        return made(ticket);
    }
}
static class Helper
{
    [System.Runtime.InteropServices.DllImport("store_native")] public static extern int Store();
    public static AuthenticationResult Check(string ticket)
    {
        UnityEngine.Debug.Log(ticket);
        return AuthenticationResult.Accept(UnityEngine.Time.time.ToString());
    }
}
public class Echo : MatchAuthenticator<string>
{
    public static string text;
    protected override Task<string> GetClientPayload() => Task.FromResult(text);
    protected override Task<AuthenticationResult> ValidateClientPayload(string ticket) => Task.FromResult(AuthenticationResult.Accept(ticket));
}
public class NeedsMore : MatchAuthenticator<string>
{
    public NeedsMore(int more) { }
    protected override Task<string> GetClientPayload() => Task.FromResult("x");
    protected override Task<AuthenticationResult> ValidateClientPayload(string ticket) => Task.FromResult(AuthenticationResult.Accept("a"));
}
public class Unsent : MatchAuthenticator<Uri>
{
    protected override Task<Uri> GetClientPayload() => Task.FromResult(new Uri("http://a/"));
    protected override Task<AuthenticationResult> ValidateClientPayload(Uri ticket) => Task.FromResult(AuthenticationResult.Accept("a"));
}
public static class Proofs
{
    public static void Main()
    {
        var auth = new SteamAuth();
        Console.WriteLine(Convert.ToBase64String(auth.Prove().Result));
        try { new Unsent().Prove().Wait(); } catch (AggregateException e) { Console.WriteLine(e.InnerException.Message); }
        // What a stranger sends instead: every cut and every changed byte is read or denied, and throws nothing else
        var proof = auth.Prove().Result;
        SteamAuth.waits = false; // Hundreds of waits, one after another, took minutes on a busy machine
        for (var i = 0; i < proof.Length; i++)
        {
            var cut = new byte[i];
            Array.Copy(proof, cut, i);
            if (auth.Check(cut).Result.accepted) Console.WriteLine("a cut proof was read");
            for (var bit = 1; bit < 256; bit <<= 1)
            {
                var changed = (byte[])proof.Clone();
                changed[i] ^= (byte)bit;
                try { auth.Check(changed).Wait(); }
                catch (AggregateException e) when (e.InnerException is NullReferenceException || e.InnerException is ArgumentOutOfRangeException || e.InnerException is IndexOutOfRangeException || e.InnerException.Message == "another thread") { }
            }
        }
        // A few bytes that say a text of up to 2 GB comes are denied, with no room made for it
        foreach (var most in new byte[] { 1, 3, 7, 15, 127 })
        {
            var before = GC.GetAllocatedBytesForCurrentThread();
            if (new EngineAuth().Check(new byte[] { 1, 255, 255, 255, 255, most, 65 }).Result.accepted) Console.WriteLine("a text that isn't there was read");
            if (GC.GetAllocatedBytesForCurrentThread() - before > 100000) Console.WriteLine("room was made for a text that isn't there");
        }
        // Texts whose length takes one byte, two and three
        foreach (var length in new[] { 0, 127, 128, 16383, 16384, 100000 })
        {
            Echo.text = new string('a', length) + "\u00e9";
            if (new Echo().Check(new Echo().Prove().Result).Result.account != Echo.text) Console.WriteLine("a text of " + length + " came otherwise");
        }
        Console.WriteLine("done");
    }
}
`;

try {
    const tool = join(folder, "tool");
    let ran = dotnet("build", here, "-c", "Release", "-nologo", "-v", "quiet", "-o", tool);
    check(ran.code === 0, "purr-auth builds", ran.said);
    writeFileSync(join(folder, "Game.cs"), game);
    writeFileSync(join(folder, "Game.csproj"), `<Project Sdk="Microsoft.NET.Sdk"><PropertyGroup><OutputType>Exe</OutputType>
        <TargetFramework>net6.0</TargetFramework><RollForward>LatestMajor</RollForward><CheckEolTargetFramework>false</CheckEolTargetFramework>
        <LangVersion>9.0</LangVersion><NoWarn>CS1998;CA1416</NoWarn><EnableDefaultCompileItems>false</EnableDefaultCompileItems></PropertyGroup>
        <ItemGroup><Compile Include="Game.cs" /><ProjectReference Include="${join(repository, "compiler/csharp/Api/PurrNet.Cheetah.Api.csproj")}" />
        <ProjectReference Include="${join(repository, "compiler/csharp/UnityStubs/UnityStubs.csproj")}" /></ItemGroup></Project>`);
    const out = join(folder, "out");
    ran = dotnet("build", join(folder, "Game.csproj"), "-nologo", "-v", "quiet", "-o", out);
    check(ran.code === 0, "the game builds", ran.said);

    ran = dotnet("exec", join(out, "Game.dll"));
    const lines = ran.said.split(/\r?\n/).filter((l) => !l.startsWith("checking") && l !== "the joining machine has its engine");
    check(ran.code === 0 && lines[1].includes("Unsent") === false && lines[1].includes("can't be sent") && lines[2] === "done", "a payload's bytes", ran.said);
    const proof = lines[0];

    const library = process.platform === "win32" ? "store_native.dll" : process.platform === "darwin" ? "libstore_native.dylib" : "libstore_native.so";
    writeFileSync(join(out, library), "a library"); // One the game calls, and the same of a package's for Linux
    mkdirSync(join(out, "runtimes", "linux-x64", "native"), { recursive: true });
    writeFileSync(join(out, "runtimes", "linux-x64", "native", "libstore_native.so"), "Linux' library");

    // What the engine is asked in a check is said where it's written, and nothing is published
    const server = join(folder, "my server.exe");
    const publish = (name) => dotnet("exec", join(tool, "purr-auth.dll"), "--publish", server, "--assembly", join(out, "Game.dll"), ...name ? ["--class", name] : []);
    ran = publish("EngineAuth");
    const line = game.split("\n").findIndex((l) => l.includes("Debug.Log(ticket)")) + 1;
    check(ran.code === 1 && ran.said.includes(`Game.cs(${line},9): error PCS1100: \`Debug.Log\` needs Unity`) && ran.said.includes("`Time.time`"),
        "the engine in a check is an error at its line", ran.said);
    check(!existsSync(join(folder, "my server.authenticator")), "nothing is published for it");
    ran = publish("NeedsMore");
    check(ran.code === 1 && ran.said.includes("needs a constructor without parameters"), "a class that can't be made", ran.said);
    ran = publish("Nobody");
    check(ran.code === 1 && ran.said.includes("the authenticator Nobody isn't in"), "a class that isn't there", ran.said);

    // With no class said, it's the one the game's settings name; a game that names none has an older build's taken away
    const other = join(folder, "other");
    for (const made of [".auth", ".authenticator"]) writeFileSync(other + made, "");
    rmSync(other + ".auth");
    mkdirSync(other + ".auth");
    ran = dotnet("exec", join(tool, "purr-auth.dll"), "--publish", other, "--assembly", join(out, "PurrNet.Cheetah.Api.dll"));
    check(ran.code === 0 && !existsSync(other + ".auth") && !existsSync(other + ".authenticator"), "a game that names no authenticator has none", ran.said);
    ran = publish();
    check(ran.code === 0 && ran.said.trim() === "", "a check with no engine is published, with nothing said", ran.said);
    const beside = join(folder, "my server.auth");
    check(readdirSync(join(beside, "game")).sort().join(" ") === "Game.dll PurrNet.Cheetah.Api.dll Unity.Mathematics.dll" ||
        !readdirSync(join(beside, "game")).some((f) => f.startsWith("UnityEngine")), "the game's assemblies and not the engine's", readdirSync(join(beside, "game")));
    check(existsSync(join(beside, "game", library)), "and the native library they call", readdirSync(join(beside, "game")));
    if (purr) {
        // Beside a server for Linux: that system's .NET of this one's version, and its library
        const there = join(folder, "linux server");
        ran = dotnet("exec", join(tool, "purr-auth.dll"), "--publish", there, "--assembly", join(out, "Game.dll"), "--linux", purr);
        check(ran.code === 0 && ran.said.trim() === "", "a check is published for Linux, with nothing said", ran.said);
        check(readFileSync(join(`${there}.auth`, "dotnet")).toString("latin1", 0, 4) === "\x7fELF" && !existsSync(join(`${there}.auth`, "dotnet.exe")), "with Linux' .NET");
        check(readFileSync(join(`${there}.auth`, "game", "libstore_native.so"), "utf8").includes("library") && !existsSync(join(`${there}.auth`, "game", "store_native.dll")),
            "and Linux' library", readdirSync(join(`${there}.auth`, "game")));
        const why = noLinux();
        if (!why) {
            writeFileSync(there, "#!/bin/sh\nchmod u+x 'linux server.auth/dotnet'\n"); // What a server does before it starts it
            const asked = askOnLinux(there, Buffer.from(proof, "base64"));
            check(asked.answer === "accept tok\u00e9n 1", "which answers on a Linux with nothing installed", asked.answer, asked.server);
        }
        console.log(`on Linux: ${why ? `published, and not run: ${why}` : "answered"}`);
    }
    rmSync(out, { recursive: true }); // It needs nothing of what it was made from
    rmSync(tool, { recursive: true });
    const size = (at) => readdirSync(at, { recursive: true, withFileTypes: true }).filter((f) => f.isFile())
        .reduce((all, f) => all + readFileSync(join(f.parentPath ?? f.path, f.name)).length, 0);
    console.log(`[measured] the program beside the server, with its .NET: ${Math.round(size(beside) / 1e6)} MB`);

    const [program, ...args] = readFileSync(join(folder, "my server.authenticator"), "utf8").trim().split("\n");
    const began = Date.now();
    const child = spawn(join(folder, program), args, { cwd: folder, stdio: ["pipe", "pipe", "pipe"], windowsHide: true,
        env: { PATH: "", SystemRoot: process.env.SystemRoot } }); // With no .NET of the machine's to fall back on
    let complained = "";
    child.stderr.on("data", (d) => { complained += d; });
    const ended = new Promise((resolve) => child.on("close", resolve));
    const answers = new Map(), printed = [];
    createInterface({ input: child.stdout }).on("line", (l) => {
        const [, verb, id, text] = /^purr-auth (accept|deny|fail) (\d+) (\S*)$/.exec(l) ?? [];
        if (!verb) printed.push(l);
        else answers.set(Number(id), `${verb} ${Buffer.from(text, "base64")}`);
    });
    const swap = (from, to) => { // Another token of the same length in the proof
        const bytes = Buffer.from(proof, "base64");
        const at = bytes.indexOf(Buffer.from(from));
        const length = bytes[at - 1], next = Buffer.concat([bytes.subarray(0, at - 1), Buffer.from([Buffer.byteLength(to)]), Buffer.from(to), bytes.subarray(at + length)]);
        return next.toString("base64");
    };
    child.stdin.write(`check 1 ${proof}\ncheck 2 ${swap("tokén", "bad")}\ncheck 3 ${swap("tokén", "throws")}\ncheck 4 \ncheck 5 AAECAw==\nnonsense\ncheck 6 !!!!\n`);
    while (answers.size < 6 && Date.now() - began < 20000 && child.exitCode === null) await new Promise((r) => setTimeout(r, 20));
    console.log(`[measured] started and answered in ${Date.now() - began} ms`);
    child.stdin.end();
    const code = await Promise.race([ended, new Promise((r) => setTimeout(() => r("still running"), 5000))]);
    const said = JSON.stringify([...answers]) + complained;
    check(answers.get(1) === "accept tokén 1", "a good payload is accepted", said);
    check(answers.get(2) === "deny Buy the game — please", "a bad one is denied in its words", said);
    check(answers.get(3) === "fail " && complained.includes("the store is down"), "one that throws is denied, and said", said);
    check(answers.get(4)?.startsWith("deny The server couldn't read") && answers.get(5)?.startsWith("deny The server couldn't read"), "one that is none is denied", said);
    check(answers.get(6) === "fail ", "one that isn't even base64 is denied", said);
    check(printed.includes("checking tokén"), "what the game prints is its own line", printed);
    check(code === 0, "it ends as its input does", String(code), said);
    console.log("authenticator: ok");
} finally {
    rmSync(folder, { recursive: true, force: true, maxRetries: 20, retryDelay: 200 });
}
