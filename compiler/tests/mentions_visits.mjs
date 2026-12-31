// Whether the check of which objects are shared (compiler/src/mentions.h) goes to every expression a game's C is written from:
// one it leaves out can share an object that nothing looked at, and no test of its rules shows that.
//
//   node compiler/tests/mentions_visits.mjs --purrc <purrc> [--only <part of a path>]
//
// The programs are the compiler's own tests and what each C# test becomes, each said to be of a language with objects, as its
// last line. `purrc --sharing` writes its C, and stops with an error at an expression the check never went to. One that has no
// scene is given one, and one that needs more files beside it isn't compiled, which is counted.
import { spawn } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "../..");
const option = (name) => (process.argv.includes(name) ? process.argv[process.argv.indexOf(name) + 1] : null);
const purrc = option("--purrc"), only = option("--only");
if (!purrc) {
    console.error("usage: node compiler/tests/mentions_visits.mjs --purrc <purrc> [--only <part of a path>]");
    process.exit(2);
}

const inFolder = (folder) => fs.readdirSync(path.join(root, folder), { withFileTypes: true, recursive: true })
    .filter((file) => file.isFile() && (file.name.endsWith(".purr") || file.name.endsWith(".purr.expected")) && !file.name.startsWith("."))
    .map((file) => path.join(file.parentPath, file.name));
const programs = ["compiler/tests/e2e", "compiler/csharp/tests", "compiler/csharp/tests-godot"].flatMap(inFolder).filter((file) => !only || file.replaceAll("\\", "/").includes(only)).sort();

const run = (args) => new Promise((resolve) => {
    const child = spawn(purrc, args, { cwd: root, windowsHide: true });
    let said = "";
    child.stdout.on("data", (text) => said += text);
    child.stderr.on("data", (text) => said += text);
    child.on("error", (error) => resolve({ code: -1, said: String(error) }));
    child.on("close", (code) => resolve({ code, said }));
});

const scratch = fs.mkdtempSync(path.join(os.tmpdir(), "purr-mentions-"));
let next = 0, went = 0, wrong = 0;
async function worker() {
    while (next < programs.length) {
        const at = next++, program = programs[at], out = path.join(scratch, String(at));
        fs.mkdirSync(out);
        // Beside the test, as the assets its code names are paths from there
        const source = path.join(path.dirname(program), `.mentions-${process.pid}-${at}.purr`);
        const compile = (more) => {
            fs.writeFileSync(source, `${fs.readFileSync(program, "utf8")}\n${more}// plain values: \n`);
            return run([source, "-o", out, "--name", "game", "--sharing", path.join(out, "types.tsv")]);
        };
        let made = await compile("");
        if (/error: .*(scene Main|'Main')/.test(made.said)) made = await compile("scene Main { }\n");
        fs.rmSync(source);
        fs.rmSync(out, { recursive: true, force: true });
        const left = made.said.split(/\r?\n/).filter((line) => line.includes("error: unexpected line"));
        if (left.length || (made.code !== 0 && made.code !== 1)) {
            wrong++;
            console.log(`FAILED ${path.relative(root, program)}\n${(left.length ? left.slice(0, 5) : [`purrc ended with ${made.code}`, ...made.said.trim().split("\n").slice(-5)]).join("\n")}`);
        } else if (made.code === 0) went++;
        else if (process.argv.includes("--refused")) console.log(`refused ${path.relative(root, program)}: ${/error: (.*)/.exec(made.said)?.[1]}`);
    }
}
try {
    await Promise.all(Array.from({ length: Math.min(4, os.cpus().length) }, worker));
} finally {
    fs.rmSync(scratch, { recursive: true, force: true });
}
console.log(`${programs.length} programs: all of ${went} gone to, ${wrong} not, ${programs.length - went - wrong} need other files`);
if (!only && went < programs.length / 2) console.log("FAILED: most of them don't compile, so this shows little");
process.exit(wrong || (!only && went < programs.length / 2) ? 1 : 0);
