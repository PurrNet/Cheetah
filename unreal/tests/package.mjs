// purr_unreal_package: a project of the test's (PurrPack) packaged by Unreal as a developer packages one, and the packaged
// game played with no window: each level's match is in it, and it goes from one to the next. Then
// a dedicated server of it, with the project's authenticator beside it.
//   node unreal/tests/package.mjs --unreal <engine folder> --library <purr_unreal> --purr <purr> --work <folder>
// A Shipping build, as a Development one listens for Unreal's profiler, which the Windows Firewall asks about.

import { cpSync, existsSync, mkdirSync, readFileSync, readdirSync, rmSync } from "node:fs";
import { basename, dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

import { publisher, startPackagesSite } from "../../tools/packages_site.mjs";
import { start, until } from "../../tools/test_program.mjs";
import { building, editorProgram, run, withoutZen } from "./program.mjs";

const here = dirname(fileURLToPath(import.meta.url));
const args = new Map();
for (let i = 2; i < process.argv.length; i += 2) args.set(process.argv[i], process.argv[i + 1]);
const need = (name) => {
    if (!args.get(name)) {
        console.error(`${name} is missing. See the top of unreal/tests/package.mjs.`);
        process.exit(2);
    }
    return resolve(args.get(name));
};
const engine = join(need("--unreal"), "Engine"), library = need("--library"), purr = need("--purr"), work = need("--work");
const system = { win32: "Win64", darwin: "Mac", linux: "Linux" }[process.platform], windows = process.platform === "win32";
const project = join(work, "PurrPack"), plugin = join(project, "Plugins", "Purr"), uproject = join(project, "PurrPack.uproject");
mkdirSync(project, { recursive: true });
for (const folder of [join(project, "Source"), join(project, "Content"), join(plugin, "Config"), join(plugin, "Source")]) rmSync(folder, { recursive: true, force: true });
const copy = (from, to) => cpSync(from, to, { recursive: true, preserveTimestamps: true });
copy(join(here, "PurrPack"), project);
copy(join(here, "..", "Purr"), plugin);
copy(join(here, "..", "native", "purr_unreal.h"), join(plugin, "Native", "Include", "purr_unreal.h"));
copy(library, join(plugin, "Native", system, basename(library)));

// The purrnet.dev the package registers its matches with, by a build machine's token, as the project opens Consensus rooms
const site = await startPackagesSite("unreal"), registered = site.builds.asked;
const env = { PURR: purr, PURRNET_API: site.api, PURRNET_CONFIG: join(work, "pack-account"), PURR_CONSENSUS_PUBLISHER_TOKEN: publisher };
const scripts = join(engine, "Build", "BatchFiles");
const quiet = [...withoutZen(engine), "-notraceserver"];
// Ends the test on an error or a warning of the plugin's but `warns`, and gives its lines
async function step(what, command, words, name, seconds, warns = null) {
    const log = join(work, name);
    const code = await run(what, command, words, log, seconds, env);
    const lines = readFileSync(log, "utf8").split(/\r?\n/);
    const wrong = lines.filter((l) => /LogPurr: (Error|Warning)|\berror\b.*:|Error:/i.test(l));
    if (code || lines.some((l) => /LogPurr: (Error|Warning)/.test(l) && !warns?.test(l))) {
        console.error(wrong.slice(0, 20).join("\n"));
        console.error(`FAIL ${what} (${code}). Its output: ${log}`);
        process.exit(1);
    }
    console.log(`ok   ${what}`);
    return lines;
}
await step("the project's editor builds", windows ? join(scripts, "Build.bat") : join(scripts, system, "Build.sh"),
    ["PurrPackEditor", system, "Development", `-Project=${uproject}`, ...building, "-NoHotReload", "-WaitMutex"], "pack-build.log", 1200);
await step("its levels are made", editorProgram(engine, system),
    [uproject, "-run=MakeLevels", "-nullrhi", "-unattended", "-nosound", "-nosplash", "-NoShaderCompile", "-stdout", "-FullStdOutLogOutput", ...quiet], "pack-levels.log", 300);
// The site takes the first match's code only from its next build on
const uncoded = /its matches can be watched, but purrnet\.dev has no copy of the code they run.* \(HTTP 503\)\. Build again to send it\./;
site.builds.refuse("source-v1");
const packing = await step("Unreal packages it", join(scripts, windows ? "RunUAT.bat" : "RunUAT.sh"),
    ["BuildCookRun", `-project=${uproject}`, `-platform=${system}`, "-clientconfig=Shipping", "-build", "-cook", "-stage", "-pak", "-nop4", "-utf8output",
        "-unattended", "-nocompileeditor", "-nodebuginfo", `-ubtargs=${building.filter((w) => w !== "-NoLog").join(" ")}`, `-AdditionalCookerOptions=${quiet.join(" ")}`], "pack-uat.log", 1700, uncoded);

await site.close();

const staged = join(project, "Saved", "StagedBuilds", windows ? "Windows" : system, "PurrPack");
const matches = join(staged, "Intermediate", "PurrStaged");
const has = existsSync(matches) ? readdirSync(matches).sort().join(" ") : "nothing";
let failed = 0;
const check = (ok, what) => {
    console.log(`${ok ? "ok  " : "FAIL"} ${what}`);
    if (!ok) failed = 1;
};
check(has === "Game.First Game.Second", `each level with a match brings it, and no other (${has})`);
const platform = { win32: "windows", darwin: "macos", linux: "linux" }[process.platform];
check(registered.length === 2 && new Set(registered.map((r) => r.build)).size === 2 && registered.every((r) => r.by === "publisher" && r.platform === platform && /^[0-9a-f]{64}$/.test(r.build)),
    `each level's match is registered for Consensus, with the build machine's token (${JSON.stringify(registered)})`);
const replays = site.builds.stored();
check(JSON.stringify(replays.map((r) => r.build + r.platform).sort()) === JSON.stringify(registered.map((r) => r.build + r.platform).sort()),
    `and sends the file its matches are watched with (${replays.length} of ${registered.length})`);
const sources = site.builds.sources();
check(sources.length === 1 && replays.some((r) => r.build === sources[0].build) && !sources[0].assets.length, `and the code they're made of, with no other file (${JSON.stringify(sources.map((s) => s.assets))})`);
check(packing.some((l) => /LogPurr: Warning/.test(l) && uncoded.test(l)), "and warns of the one whose code purrnet.dev didn't take");
const said = join(work, "pack-said.txt");
rmSync(said, { force: true });
const game = join(staged, "Binaries", system, windows ? "PurrPack-Win64-Shipping.exe" : "PurrPack-Linux-Shipping");
const code = await run("the packaged game", game, ["-nullrhi", "-nosound", "-unattended"], join(work, "pack-game.log"), 120, { ...env, PURR_PACK_SAID: said });
const words = existsSync(said) ? readFileSync(said, "utf8") : "";
check(words.startsWith("level 1 at 50, 0 beside it: Placed Level1\n"), "the packaged game plays its first level's match, whose code works out a tag");
check(words.includes("level 2 at 50, 2 beside it: Placed Level2, From2\n"), "then opens the next level, a World Partition, whose match has what its Level Instance holds too, and spawns what code names");
check(words.endsWith("\nagain\n"), "and leaves that match, and starts it again");
check(!existsSync(join(matches, "Game.First", "loaded")), "it writes nothing where it's installed");
const [ending, host] = windows ? [".dll", "purr_embed.dll"] : system === "Mac" ? [".dylib", "libpurr_embed.dylib"] : [".so", "libpurr_embed.so"];
const brings = readdirSync(join(matches, "Game.First")).filter((file) => file !== "pack").sort().join(" ");
check(brings === ["game.fields", `game${ending}`, "made-by", host, "schema.json"].sort().join(" "), `which has what a game loads of its build, by the names it loads it by (${brings})`);
if (failed) console.error(`It exited with ${code} and said: ${words || "nothing"}`);

// A dedicated server for packaged games, from the command line. The project's authenticator, a Blueprint, is packaged beside
// it, and the packaged game joins with a wrong word and then the right one
const servers = join(work, "server"), server = join(servers, `pack-server${windows ? ".exe" : ""}`), packed = join(servers, "pack-server.auth");
rmSync(servers, { recursive: true, force: true });
mkdirSync(servers);
const serverWords = [uproject, "-run=PurrServer", "-Map=First", `-Out=${server}`, "-nullrhi", "-unattended", "-nosound", "-nosplash", "-NoShaderCompile", "-stdout", ...quiet];
await step("a dedicated server is built, with the authenticator beside it", editorProgram(engine, system), serverWords, "pack-server-build.log", 1700);
check(readFileSync(join(servers, "pack-server.authenticator"), "utf8").startsWith("./pack-server.auth/"), "the server's file names the packaged project");
check(registered.length === 2 && !readdirSync(packed, { recursive: true }).some((file) => /PurrStaged/.test(file)), "which has no match in it, and registers none");
const port = 45957, running = start(server, ["--udp-only", "--port", `${port}`, "--frames", "200000"], { what: "the server", seconds: 300, log: join(work, "pack-server.log"), env });
rmSync(said, { force: true });
const joinCode = await run("the packaged game joining it", game, ["-nullrhi", "-nosound", "-unattended"], join(work, "pack-join.log"), 120, { ...env, PURR_PACK_SAID: said, PURR_PACK_JOIN: `${port}` });
const answers = existsSync(said) ? readFileSync(said, "utf8") : "";
check(answers === "wrong isn't the word\nin\n", "the packaged authenticator turns a player away in its own words, and lets the right one in");
if (failed) console.error(`It exited with ${joinCode} and said: ${answers || "nothing"}. The server's output: ${join(work, "pack-server.log")}`);
running.child.kill(); // The server alone: what it started is to end by itself
check(await until("the packaged project ended", () => {
    try { rmSync(packed, { recursive: true }); return true; } catch { } // Windows keeps a running program's file
}, { seconds: 10, every: 100 }).catch(() => false), "and ends as the server does");
const shutLog = join(work, "pack-server-shut.log");
const shut = await run("the server with an authenticator that can't start here", editorProgram(engine, system), serverWords, shutLog, 1700, { ...env, PURR_PACK_SHUT: "1" });
check(shut === 0 && readFileSync(shutLog, "utf8").includes("doesn't start here, beside the dedicated server") && existsSync(join(servers, "pack-server.authenticator")),
    `a server whose authenticator can't start here is built with a warning (${shut}, ${shutLog})`);
process.exitCode = failed;
