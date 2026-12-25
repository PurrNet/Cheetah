// batch.mjs without an editor: what a launch does with its log, where nothing holds the log of the launch before
// and where a process does.
//
//   node unity/tests/batch_test.mjs <the stand-in program> <a work folder>
//
// The stand-in (batch_stand_in.c) is started by batch.mjs's own `launch`, as an editor is, and writes the words it
// is given to its -logFile. A log is held as Unity's licensing client holds the log of the editor that started it:
// open in another process, for others to read and write and not to
// remove. Only Windows keeps such a file from being removed, so the held half runs there alone.

import { spawn } from "node:child_process";
import { existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { explain, freshLog, generatedBy, gone, launch, named } from "./batch.mjs";

const said = "unity batch";
named(said);
const [program, folder] = process.argv.slice(2);
if (!program || !folder) {
    console.error(`${said}: node unity/tests/batch_test.mjs <the stand-in program> <a work folder>`);
    process.exit(2);
}
if (!existsSync(program)) {
    console.error(`${said}: there is no stand-in program at ${program}: build purr_unity_batch_stand_in`);
    process.exit(2);
}
const work = resolve(folder);
rmSync(work, { recursive: true, force: true });
mkdirSync(work, { recursive: true });

let checks = 0, failed = 0;
function check(holds, what) {
    checks++;
    if (holds) return;
    failed++;
    console.error(`${said}: FAILED: ${what}`);
}

// Enough shutdown output to push both messages out of the tail.
const setupLog = join(work, "setup.log");
const cause = "Can't add 'PurrRigidbody2D' to Sun because a 'PurrRigidbody2D' is already added to the game object!";
const effect = "NullReferenceException: Object reference not set to an instance of an object";
writeFileSync(setupLog, [cause, "UnityEngine.Debug:ExtractStackTraceNoAlloc ()", "Make:Rig ()", "",
    effect, "  at Make.Rig ()", "  at TestRunner.HandleException ()", "shutdown\n".repeat(500)].join("\n"));
const summary = explain({ log: setupLog });
check(summary.startsWith(cause + "\n" + effect + "\n"), "the component error precedes the exception, without stack frames");

const assembly = "Assembly has duplicate references: UnityEngine.TestRunner,UnityEditor.TestRunner (Assets/Tests/Tests.asmdef)";
const stopped = "Scripts have compiler errors.";
writeFileSync(setupLog, [assembly, assembly, stopped, "shutdown\n".repeat(500)].join("\n"));
check(explain({ log: setupLog }).startsWith(assembly + "\n" + stopped + "\n"), "show the offending asmdef once before the compile failure");

const read = (file) => (existsSync(file) ? readFileSync(file, "utf8") : null);

// A launch of the stand-in that writes `words` to `log`, with the lines the script said meanwhile
async function stand(log, words, code = 0) {
    const lines = [];
    const own = console.log;
    console.log = (line) => lines.push(String(line));
    try {
        const result = await launch(program, ["-say", words, "-code", String(code)], { log, limit: 60, what: "the stand-in" });
        return { result, lines };
    } finally {
        console.log = own;
    }
}

// A process that has `file` open as the licensing client has an ended editor's log. Gives what lets it go, which
// is over when the process has ended. With `ms` the process lets go by itself after that long.
function hold(file, ms = 0) {
    const wait = ms ? `Start-Sleep -Milliseconds ${ms}` : "[Console]::In.ReadLine() | Out-Null";
    const script = `$held = [IO.File]::Open('${file.replaceAll("'", "''")}', 'OpenOrCreate', 'ReadWrite', 'ReadWrite'); [Console]::Out.WriteLine('held'); ${wait}; $held.Close()`;
    const child = spawn("powershell", ["-NoProfile", "-NonInteractive", "-EncodedCommand", Buffer.from(script, "utf16le").toString("base64")],
        { stdio: ["pipe", "pipe", "ignore"], windowsHide: true });
    return new Promise((done, refused) => {
        let out = "", has = false;
        child.stdout.on("data", (chunk) => {
            out += chunk;
            if (has || !out.includes("held")) return;
            has = true;
            done(() => new Promise((gone) => {
                child.on("exit", gone);
                child.stdin.end();
            }));
        });
        child.on("error", refused);
        child.on("exit", (code) => {
            if (!has) refused(new Error(`the process that was to hold ${file} ended with ${code} before it had it`));
        });
    });
}

// Nothing holds the log: it is the file asked for, with what the launch before wrote there gone, and so is a log
// an earlier launch wrote under another name while this one was held
const plain = join(work, "plain.log");
writeFileSync(plain, "what the launch before wrote\n");
writeFileSync(join(work, "plain.2.log"), "what a launch wrote while plain.log was held\n");
const first = await stand(plain, "first");
check(first.result.code === 0, `a launch gives the code its program ended with: ${first.result.code}, not 0`);
check(first.result.log === plain, `a launch whose log nothing holds writes the log asked for: it gave ${first.result.log}`);
check(read(plain) === "first\n", `the log holds what this launch wrote and nothing of the one before: ${JSON.stringify(read(plain))}`);
check(!existsSync(join(work, "plain.2.log")), "the log an earlier launch wrote under another name is removed once the first name is free");
check(first.lines.length === 1 && first.lines[0] === `${said}: the stand-in (at most 60 s): ${plain}`, `the launch says the file it writes: ${JSON.stringify(first.lines)}`);
const second = await stand(plain, "second", 7);
check(second.result.code === 7 && read(second.result.log) === "second\n", `a program that ends with 7 gives 7, its log read: ${second.result.code}, ${JSON.stringify(read(second.result.log))}`);

// Any other reason a log can't be removed is thrown, not taken for a file that is held
const inTheWay = join(work, "folder.log");
mkdirSync(inTheWay);
let thrown = null;
try {
    freshLog(inTheWay);
} catch (error) {
    thrown = error;
}
check(thrown !== null && thrown.code !== "EPERM" && thrown.code !== "EBUSY", `a folder where the log would be is an error of its own: ${thrown === null ? "nothing was thrown" : thrown.code}`);

if (process.platform !== "win32") {
    console.log(`${said}: an open file is removed on this system, so no log is held here: the held half was not run`);
} else {
    // The log is held: the launch writes the name beside it, says so, gives it as its log, and leaves the held
    // file as it was
    const held = join(work, "held.log"), beside = join(work, "held.2.log"), further = join(work, "held.3.log");
    const before = "what the editor that started the licensing client wrote\n";
    writeFileSync(held, before);
    const free = await hold(held);
    let refusal = null;
    try {
        rmSync(held, { force: true });
    } catch (error) {
        refusal = error.code;
    }
    check(refusal === "EPERM" || refusal === "EBUSY", `a log another process has open can't be removed, by EPERM or EBUSY: ${refusal === null ? "it was removed" : refusal}`);
    const one = await stand(held, "beside");
    check(one.result.code === 0, `the launch beside a held log ends as its program did: ${one.result.code}`);
    check(one.result.log === beside, `a launch whose log is held gives the file beside it that it wrote: ${one.result.log}`);
    check(read(beside) === "beside\n", `the file beside the held log holds what the launch wrote: ${JSON.stringify(read(beside))}`);
    check(read(held) === before, `the held log is as it was: ${JSON.stringify(read(held))}`);
    check(one.lines.length === 1 && one.lines[0] === `${said}: the stand-in (at most 60 s): ${beside} (held.log is held open by a process that outlived the launch that wrote it)`,
        `the launch says the file it writes and why it is not the one asked for: ${JSON.stringify(one.lines)}`);

    // That one held too: the next name
    const freeBeside = await hold(beside);
    const two = await stand(held, "further");
    check(two.result.log === further && read(further) === "further\n", `with the second name held too the launch writes the third: ${two.result.log}, ${JSON.stringify(read(further))}`);
    check(read(beside) === "beside\n", `the second name, held, is as it was: ${JSON.stringify(read(beside))}`);

    // Both let go: the log asked for again, and none of the other names left beside it
    await freeBeside();
    await free();
    const three = await stand(held, "again");
    check(three.result.log === held && read(held) === "again\n", `once nothing holds the log the launch writes it again: ${three.result.log}, ${JSON.stringify(read(held))}`);
    check(!existsSync(beside) && !existsSync(further), "the names written while the log was held are removed by the launch that has the log again");
    check(three.lines.length === 1 && three.lines[0] === `${said}: the stand-in (at most 60 s): ${held}`, `and says the log alone: ${JSON.stringify(three.lines)}`);

    // A player's folder whose last process is still ending: it goes once that process lets go of it, and one that is
    // never let go of is an error
    const folder = join(work, "player"), file = join(folder, "UnityPlayer.dll");
    mkdirSync(folder);
    const letGo = await hold(file, 1500);
    let kept = null;
    try {
        gone(folder);
    } catch (error) {
        kept = error.code;
    }
    check(kept === null && !existsSync(folder), `a folder held for a moment more is removed once it is let go of: ${kept ?? "it is still there"}`);
    await letGo();
    mkdirSync(folder, { recursive: true });
    const letGoLater = await hold(file);
    let never = null;
    try {
        gone(folder, 500);
    } catch (error) {
        never = error.code;
    }
    check(never === "EPERM" || never === "EBUSY", `a folder that stays held is an error of its own: ${never ?? "nothing was thrown"}`);
    await letGoLater();
}

// The C# purr wrote of the game into a copy is made again where another purr builds this run (generatedBy): the
// folder goes, and the copy's record names the purr. Its own copy, a purr of a few bytes, another of others.
{
    const copy = join(work, "copy"), generated = join(copy, "Packages", "dev.purrnet.cheetah.generated");
    const purr = join(work, "purr.exe"), other = join(work, "other-purr.exe");
    writeFileSync(purr, "a purr");
    writeFileSync(other, "another purr");
    const written = () => {
        mkdirSync(generated, { recursive: true });
        writeFileSync(join(generated, "PurrGame.cs"), "// what a purr wrote\n");
    };
    const quietly = (run) => {
        const lines = [];
        const own = console.log;
        console.log = (line) => lines.push(String(line));
        try {
            run();
        } finally {
            console.log = own;
        }
        return lines;
    };
    written();
    const unnamed = quietly(() => generatedBy(copy, purr));
    check(!existsSync(generated), "a copy's generated C# that no record names goes");
    check(unnamed.length === 1 && unnamed[0].includes("a purr no record names"), `...and that is said: ${JSON.stringify(unnamed)}`);
    check(/^[0-9a-f]{64}\n$/.test(read(join(copy, "generated-by.txt")) ?? ""), "the record names the purr by its SHA-256");
    written();
    const same = quietly(() => generatedBy(copy, purr));
    check(existsSync(join(generated, "PurrGame.cs")) && same.length === 0, `what the same purr wrote stays, and nothing is said: ${JSON.stringify(same)}`);
    const another = quietly(() => generatedBy(copy, other));
    check(!existsSync(generated), "what another purr wrote goes");
    check(another.length === 1 && another[0].includes("was written by another purr"), `...and that is said: ${JSON.stringify(another)}`);
    const none = quietly(() => generatedBy(copy, other));
    check(!existsSync(generated) && none.length === 0, `a copy with no generated C# loses nothing and says nothing: ${JSON.stringify(none)}`);
}

if (failed) {
    console.error(`${said}: ${failed} of ${checks} checks failed`);
    process.exit(1);
}
console.log(`${said}: ${checks} checks passed`);
