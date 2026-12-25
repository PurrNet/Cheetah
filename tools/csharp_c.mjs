// Compiles the C that each C# test's Purr becomes: purr-cs's own tests hold what a folder lowers to and what purrc says
// of it, and stop there, so C that names what it wasn't given passed them.
//   node tools/csharp_c.mjs --purrc <purrc> --clang <clang> [--only <part of a folder's name>]
// Each folder of compiler/csharp/tests with a <name>.purr.expected, with the Purr files its purr.txt names. The C is
// checked (-fsyntax-only) with the warnings a game's is built with. Notes:
import { spawn } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..");
const option = name => {
    const at = process.argv.indexOf(name);
    return at < 0 ? null : process.argv[at + 1];
};
const purrc = option("--purrc"), clang = option("--clang"), only = option("--only");
if (!purrc || !clang) {
    console.error("usage: node tools/csharp_c.mjs --purrc <purrc> --clang <clang> [--only <part of a folder's name>]");
    process.exit(2);
}

// What --purr's files are to purrc (PurrArguments in compiler/csharp/Cli/Program.cs)
function purrFiles(folder) {
    const list = path.join(folder, "purr.txt");
    const plain = [], packages = new Map();
    for (const line of fs.existsSync(list) ? fs.readFileSync(list, "utf8").split(/\r?\n/).map(l => l.trim()).filter(Boolean) : []) {
        const at = path.resolve(folder, line), isFolder = fs.statSync(at).isDirectory();
        const home = isFolder ? at : path.dirname(at), names = path.join(home, "purr.packages");
        const files = isFolder ? fs.readdirSync(at).filter(f => f.endsWith(".purr")).sort().map(f => path.join(at, f)) : [at];
        const name = fs.existsSync(names) ? /^\s*package\s+(\S+)\s*$/m.exec(fs.readFileSync(names, "utf8"))?.[1] : null;
        if (name) packages.set(name, [...packages.get(name) ?? [], ...files]);
        else plain.push(...files);
    }
    return [...plain, ...[...packages].sort(([a], [b]) => (a < b ? -1 : 1)).flatMap(([name, files]) => ["--package", name, ...files])];
}

const run = (program, args) => new Promise(resolve => {
    const child = spawn(program, args, { cwd: root, windowsHide: true });
    let said = "";
    child.stdout.on("data", d => said += d);
    child.stderr.on("data", d => said += d);
    child.on("error", e => resolve({ code: -1, said: String(e) }));
    child.on("close", code => resolve({ code, said }));
});

const tests = path.join(root, "compiler/csharp/tests"), scratch = fs.mkdtempSync(path.join(os.tmpdir(), "purr-csharp-c-"));
// (A folder with a uses.txt lowers against another assembly, whose Purr isn't in its own)
const folders = fs.readdirSync(tests).filter(f => fs.existsSync(path.join(tests, f, `${f}.purr.expected`))
    && !fs.existsSync(path.join(tests, f, "uses.txt")) && (!only || f.includes(only)));
let failed = 0, next = 0;
async function worker() {
    while (next < folders.length) {
        const name = folders[next++], folder = path.join(tests, name), out = path.join(scratch, name);
        fs.mkdirSync(out);
        // Beside the test, as the assets its code names are paths from there
        const source = path.join(folder, `.csharp-c-${process.pid}.purr`);
        fs.copyFileSync(path.join(folder, `${name}.purr.expected`), source);
        const made = await run(purrc, [source, ...purrFiles(folder), "-o", out, "--name", "game"]);
        fs.rmSync(source);
        const checked = made.code ? made : await run(clang, ["-std=c17", "-fsyntax-only", "-Wall", "-Wextra", "-Wpedantic", "-Werror",
            "-D_CRT_SECURE_NO_WARNINGS", "-ferror-limit=5", `-I${path.join(root, "engine/include")}`, `-I${out}`, path.join(out, "game.c")]);
        if (checked.code) {
            failed++;
            console.log(`FAILED ${name} (${made.code ? "purrc" : "clang"})\n${checked.said.trim().split("\n").slice(0, 12).join("\n")}`);
        }
    }
}
try {
    await Promise.all(Array.from({ length: Math.min(8, os.cpus().length) }, worker));
} finally {
    if (!process.argv.includes("--keep")) fs.rmSync(scratch, { recursive: true, force: true });
}
console.log(`${folders.length - failed} of ${folders.length} compile`);
process.exit(failed ? 1 : 0);
