// Which lists stay in the code that made them (compiler/src/stays.h): the rules, and that none of the names of one is unseen.
//
//   node compiler/tests/stays.mjs --purrc <purrc> [--only <part of a path>] [--said]
//
// stays.purr has a list for each way to use one, and says behind it what it has to be. Each of the compiler's own tests and what
// each C# test becomes is compiled as of a language with objects too: purrc says itself where the checker came by a name of a
// list that stays which the walk that judges them never saw, or where one is given an object, and then has none stay.
import { spawn } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "../..");
const option = (name) => (process.argv.includes(name) ? process.argv[process.argv.indexOf(name) + 1] : null);
const purrc = option("--purrc"), only = option("--only"), said = process.argv.includes("--said");
if (!purrc) {
    console.error("usage: node compiler/tests/stays.mjs --purrc <purrc> [--only <part of a path>] [--said]");
    process.exit(2);
}
const run = (args) => new Promise((resolve) => {
    const child = spawn(purrc, args, { cwd: root, windowsHide: true });
    let text = "";
    child.stdout.on("data", (more) => text += more);
    child.stderr.on("data", (more) => text += more);
    child.on("error", (error) => resolve({ code: -1, said: String(error) }));
    child.on("close", (code) => resolve({ code, said: text }));
});
// { wrong: where one was, all: [{ code, what, name }] }
function read(to) {
    const [first = "", ...lines] = fs.existsSync(to) ? fs.readFileSync(to, "utf8").split("\n").filter(Boolean) : [];
    return { there: first !== "", wrong: first.startsWith("wrong") ? first : null, all: lines.map((line) => line.split("\t")).map(([code, what, name]) => ({ code, what, name })) };
}

const scratch = fs.mkdtempSync(path.join(os.tmpdir(), "purr-stays-"));
let wrong = 0;
async function rules() {
    const source = path.join(root, "compiler/tests/stays.purr"), to = path.join(scratch, "rules.tsv"), faults = [];
    const made = await run([source, "-o", scratch, "--name", "game", "--stays", to]);
    if (made.code !== 0) faults.push(`purrc ended with ${made.code}:\n${made.said.trim().split("\n").slice(-12).join("\n")}`);
    const { all, wrong: fault } = read(to), stays = new Set(all.map((one) => (one.what === "result" ? `${one.code}()` : one.name)));
    if (fault) faults.push(fault);
    let rules = 0;
    for (const line of fs.readFileSync(source, "utf8").split(/\r?\n/)) {
        const gives = /^\w.* (\w+)\(.*\/\/ gives: (stays|object)$/.exec(line), is = !gives && /\/\/ (stays|object)$/.exec(line);
        if (!gives && !is) continue;
        // A local's name is before its first `=` or `in`, and a parameter's is the last word of its type's
        const name = gives ? `${gives[1]}()` : (/^\w.*?\(.*?(?:List<int>) (\w+)/.exec(line) ?? /(\w+) (?:=|in) /.exec(line))?.[1];
        const want = (gives ?? is).at(-1), got = stays.has(name) ? "stays" : "object";
        rules++;
        if (want !== got) faults.push(`${name}: ${got === "stays" ? "it stays" : "it's an object"}, and the file says ${want}`);
    }
    if (rules < 50) faults.push(`only ${rules} rules`);
    if (faults.length) wrong++;
    console.log(faults.length ? `FAILED stays.purr\n  ${faults.join("\n  ")}` : `stays.purr: ${rules} as it says`);
}

const inFolder = (folder) => fs.readdirSync(path.join(root, folder), { withFileTypes: true, recursive: true })
    .filter((file) => file.isFile() && (file.name.endsWith(".purr") || file.name.endsWith(".purr.expected")) && !file.name.startsWith("."))
    .map((file) => path.join(file.parentPath, file.name));
const programs = ["compiler/tests/e2e", "compiler/csharp/tests", "compiler/csharp/tests-godot"].flatMap(inFolder).filter((file) => !only || file.replaceAll("\\", "/").includes(only)).sort();
let next = 0, went = 0, lists = 0;
async function worker() {
    while (next < programs.length) {
        const at = next++, program = programs[at], out = path.join(scratch, String(at));
        fs.mkdirSync(out);
        // Beside the test, as the assets its code names are paths from there
        const source = path.join(path.dirname(program), `.stays-${process.pid}-${at}.purr`), to = path.join(out, "stays.tsv");
        const text = fs.readFileSync(program, "utf8");
        const compile = (more) => {
            fs.writeFileSync(source, `${text}\n${more}// plain code:\n// plain values: \n`);
            return run([source, "-o", out, "--name", "game", "--stays", to]);
        };
        let made = await compile("");
        if (/error: .*(scene Main|'Main')/.test(made.said)) made = await compile("scene Main { }\n");
        fs.rmSync(source);
        const found = read(to), name = path.relative(root, program).replaceAll("\\", "/");
        fs.rmSync(out, { recursive: true, force: true });
        const fault = made.code !== 0 && made.code !== 1 ? `purrc ended with ${made.code}` : found.wrong;
        if (made.code === 0) went++;
        lists += found.all.length;
        if (said) for (const one of found.all) console.log(`${name}: ${one.code} ${one.what} ${one.name}`);
        if (!fault) continue;
        wrong++;
        console.log(`FAILED ${name}\n  ${fault}`);
    }
}
try {
    if (!only) await rules();
    await Promise.all(Array.from({ length: Math.min(4, os.cpus().length) }, worker));
} finally {
    fs.rmSync(scratch, { recursive: true, force: true });
}
console.log(`${programs.length} programs, ${went} compile, ${wrong} wrong: ${lists} lists, parameters and results stay`);
if (!only && (went < programs.length / 2 || lists < 60)) console.log("FAILED: most of them don't compile, so this shows little");
process.exit(wrong || (!only && (went < programs.length / 2 || lists < 60)) ? 1 : 0);
