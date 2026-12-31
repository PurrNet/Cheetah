// The compiler's own test programs with every object in a store (compiler/src/objects.h), each as a game that hides things
// from players: whether purrc writes them all, and whether their C compiles with no warning. A kind of code that works on
// objects and leaves out what a stored one needs (its cause, its key, a held one let go) mostly fails one of the two, in some
// program nobody wrote for it. No suite runs this, as it takes minutes: run it after a change to how objects are compiled.
//
//   node compiler/tests/objects_everywhere.mjs --purrc <purrc> --clang <clang> [--clang-flag <flag>]... [--only <part of a path>]
//        [--refused] [-- <more purrc flags>]
//
// With a clang that needs to be told where its headers are, as on Windows: --clang-flag=--target=x86_64-w64-windows-gnu
// --clang-flag=--sysroot=<llvm-mingw>/sysroot. `-- --embed` writes each for another program; `--refused` says what purrc said
// of those it refuses. Many need other files beside them, and some do with objects what an object can't: these are counted.
import { spawn } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "../..");
const split = process.argv.indexOf("--");
const own = process.argv.slice(2, split < 0 ? undefined : split), more = split < 0 ? [] : process.argv.slice(split + 1);
const values = (name) => own.flatMap((arg, i) => (arg === name ? [own[i + 1]] : arg.startsWith(`${name}=`) ? [arg.slice(name.length + 1)] : []));
const [purrc] = values("--purrc"), [clang] = values("--clang"), [only] = values("--only"), clangFlags = values("--clang-flag");
if (!purrc || !clang) {
    console.error("usage: node compiler/tests/objects_everywhere.mjs --purrc <purrc> --clang <clang> [--clang-flag <flag>]... [--only <part of a path>] [--refused] [-- <more purrc flags>]");
    process.exit(2);
}

const folder = path.join(root, "compiler/tests/e2e");
// Some have a second file, `<name>_values.purr`
const first = (file) => path.join(folder, file.replace(/_values\.purr$/, ".purr")), second = (file) => path.join(folder, file.replace(/\.purr$/, "_values.purr"));
const programs = fs.readdirSync(folder, { recursive: true }).map(String)
    .filter((file) => file.endsWith(".purr") && !(file.endsWith("_values.purr") && fs.existsSync(first(file))) && !path.basename(file).startsWith(".")
        && (!only || file.replaceAll("\\", "/").includes(only))).sort();

const run = (program, args) => new Promise((resolve) => {
    const child = spawn(program, args, { cwd: root, windowsHide: true, timeout: 120000 });
    let said = "";
    child.stdout.on("data", (text) => said += text);
    child.stderr.on("data", (text) => said += text);
    child.on("error", (error) => resolve({ code: -1, said: String(error) }));
    child.on("close", (code) => resolve({ code, said }));
});

// Naming an audience is what makes a game one that hides things; and in some of these the match has nothing of its own
const hides = "\ncomponent SweptNote { int n; }\nAudience SweptAudience() { return Audience.All; }\n"
    + "system SweptSpawn(Time time) { if (time.tick == 0) Spawn(SweptNote { n = 1 }); }\n";
const scratch = fs.mkdtempSync(path.join(os.tmpdir(), "purr-objects-"));
let next = 0, compiled = 0, stored = 0, refused = 0, wrong = 0;
const failed = (program, what, said) => {
    wrong++;
    console.log(`FAILED ${program}: ${what}\n${said.trim().split(/\r?\n/).filter((line) => line.includes("error")).slice(0, 3).join("\n") || said.trim().slice(-500)}`);
};

async function worker() {
    while (next < programs.length) {
        const at = next++, program = programs[at], out = path.join(scratch, String(at));
        fs.mkdirSync(out);
        // Beside the test, as the assets its code names are paths from there
        const source = path.join(folder, path.dirname(program), `.objects-${process.pid}-${at}.purr`);
        const text = fs.readFileSync(path.join(folder, program), "utf8");
        const plain = /\n\/\/ plain values:[^\n]*\s*$/.exec(text); // It has to stay the last line
        const compile = (added) => {
            fs.writeFileSync(source, `${plain ? text.slice(0, plain.index) : text}\n${added}${plain ? plain[0] : ""}`);
            return run(purrc, [source, ...(fs.existsSync(second(program)) ? [second(program)] : []), "-o", out, "--name", "game", "--no-line", "--objects-stored", ...more]);
        };
        let made = await compile(hides);
        if (/error: .*(scene Main|'Main')/.test(made.said)) made = await compile(`${hides}scene Main { }\n`);
        fs.rmSync(source);
        if (made.code === 1) {
            // A line of a program purrc wrote itself is a fault of its own, not one of the test's
            if (made.said.includes("unexpected line")) failed(program, "purrc refused what it wrote", made.said);
            else {
                refused++;
                if (own.includes("--refused")) console.log(`refused ${program}: ${/error: (.*)/.exec(made.said)?.[1]}`);
            }
        } else if (made.code !== 0) failed(program, `purrc ended with ${made.code}`, made.said);
        else {
            const files = fs.readdirSync(out).filter((file) => file.endsWith(".c"));
            let ok = true;
            for (const file of files) {
                if (ok && fs.readFileSync(path.join(out, file), "utf8").includes("purr_object_key")) stored++;
                const c = await run(clang, [...clangFlags, "-fsyntax-only", "-std=c17", "-Wall", "-Wextra", "-Wpedantic", "-Werror",
                    "-Iengine/include", "-Iplatform/include", `-I${out}`, path.join(out, file)]);
                if (c.code !== 0 && ok) failed(program, `its ${file} doesn't compile`, c.said);
                ok &&= c.code === 0;
            }
            if (ok) compiled++;
        }
        fs.rmSync(out, { recursive: true, force: true });
    }
}
try {
    await Promise.all(Array.from({ length: Math.min(4, os.cpus().length) }, worker));
} finally {
    fs.rmSync(scratch, { recursive: true, force: true });
}
console.log(`${programs.length} programs: ${compiled} compile, ${stored} of them with objects in a store; ${wrong} don't; purrc refuses ${refused}`);
if (!only && compiled < programs.length / 2) console.log("FAILED: most of them don't compile, so this shows little");
process.exit(wrong || (!only && compiled < programs.length / 2) ? 1 : 0);
