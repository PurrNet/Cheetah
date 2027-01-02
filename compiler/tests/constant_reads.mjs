// Which constants a game only reads (compiler/src/constant_reads.h): the rules, and that every mention of one is looked at.
//
//   node compiler/tests/constant_reads.mjs --purrc <purrc> [--only <part of a path>] [--said]
//   node compiler/tests/constant_reads.mjs --purrc <purrc> --csharp <dotnet> <purr-cs.dll>
//
// constant_reads.purr has a constant for each way to mention one, and says behind it what it has to be. In each of the compiler's
// own tests and what each C# test becomes, each said to be of a language with objects, the mentions are counted three times: the
// names in the text (here), the names the checker bound, and the names the walk that judges them came by. One the walk leaves out
// could be a change nobody looks at, and no test of its rules shows that.
//
// With --csharp it's the tables of a C# game, constant_reads_csharp, and the names are counted in the C#: what purr-cs writes of
// one has to have at least as many, whichever file, part of a class, lambda, attribute or initializer each is in.
import { spawn } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "../..");
const option = (name) => (process.argv.includes(name) ? process.argv[process.argv.indexOf(name) + 1] : null);
const purrc = option("--purrc"), only = option("--only"), said = process.argv.includes("--said");
if (!purrc) {
    console.error("usage: node compiler/tests/constant_reads.mjs --purrc <purrc> [--only <part of a path>] [--said]");
    process.exit(2);
}

const csharp = process.argv.indexOf("--csharp");
const run = (args, program = purrc) => new Promise((resolve) => {
    const child = spawn(program, args, { cwd: root, windowsHide: true });
    let said = "";
    child.stdout.on("data", (text) => said += text);
    child.stderr.on("data", (text) => said += text);
    child.on("error", (error) => resolve({ code: -1, said: String(error) }));
    child.on("close", (code) => resolve({ code, said }));
});

// The names in Purr's text, with those inside `$"{...}"` and none of a comment's or a text's
function names(text) {
    const found = [];
    const code = (at, until) => {
        while (at < text.length) {
            const c = text[at];
            if (c === until) return at + 1;
            if (c === "{" && until) at = code(at + 1, "}");
            else if (text.startsWith("//", at)) at = (text.indexOf("\n", at) + 1) || text.length;
            else if (text.startsWith("/*", at)) at = (text.indexOf("*/", at) + 2) || text.length;
            else if (c === "$" && text[at + 1] === '"') {
                for (at += 2; at < text.length && text[at] !== '"';) {
                    if (text[at] === "\\") at += 2;
                    else if (text[at] === "{" && text[at + 1] === "{") at += 2;
                    else if (text[at] === "{") at = code(at + 1, "}");
                    else at++;
                }
                at++;
            } else if (c === '"' || c === "'") {
                for (at++; at < text.length && text[at] !== c; at++) if (text[at] === "\\") at++;
                at++;
            } else {
                const name = /^[A-Za-z_]\w*|^[0-9]\w*/.exec(text.slice(at, at + 200))?.[0];
                if (name) found.push({ name, at });
                at += name?.length || 1;
            }
        }
        return at;
    };
    code(0, "");
    return found;
}

// How often each name is in the text, but for where it's declared. An array's length and an enum's value are worked out as the
// program is read, `int[SIZES.count] held;`, and nothing is read there as the match runs
function mentions(text) {
    const counts = new Map(), lines = text.split("\n").map((line) => /(^|[{;])\s*\w+(\[[^;]*[A-Za-z][^;]*\])+ \w+;|enum \w+ \{.*=/.test(line));
    let line = 0, from = 0;
    for (const one of names(text)) {
        for (; from < one.at; from++) if (text[from] === "\n") line++;
        if (!lines[line]) counts.set(one.name, (counts.get(one.name) ?? -1) + 1);
    }
    return counts;
}
const read = (to) => (fs.existsSync(to) ? fs.readFileSync(to, "utf8").split("\n").filter(Boolean) : []).map((line) => {
    const [name, is, bound, met, at] = line.split("\t");
    return { name, is, bound: Number(bound), met: Number(met), line: Number(at) };
});

const scratch = fs.mkdtempSync(path.join(os.tmpdir(), "purr-constants-"));
let wrong = 0;

// The rules
async function rules() {
    const source = path.join(root, "compiler/tests/constant_reads.purr"), to = path.join(scratch, "rules.tsv");
    const made = await run([source, "--package", "Pocket", source.replace(".purr", "_package.purr"), "-o", scratch, "--name", "game", "--constants", to]);
    const text = fs.readFileSync(source, "utf8"), lines = text.split(/\r?\n/), found = read(to), counts = mentions(text), faults = [];
    const engine = await run([source, "--package", "Pocket", source.replace(".purr", "_package.purr"), "-o", scratch, "--name", "embedded", "--embed"]);
    for (const one of [made, engine]) if (one.code !== 0) faults.push(`purrc ended with ${one.code}:\n${one.said.trim().split("\n").slice(-8).join("\n")}`);
    const says = new Map(), by = new Map();
    for (const [at, line] of lines.entries()) {
        const is = /(\w+)( = .*)?; \/\/ (constant|object)$/.exec(line), makes = /\/\/ <- (?:\w+\.)?(\w+)$/.exec(line);
        if (is) says.set(is[1], is[3]);
        if (makes) by.set(makes[1], at + 1);
    }
    for (const one of found) {
        const own = one.name.split(".").at(-1);
        if (one.is !== says.get(own)) faults.push(`${one.name} is ${one.is === "object" ? `an object, by line ${one.line}` : "a constant"}, and the file says ${says.get(own) ?? "nothing"}`);
        else if (by.has(own) && by.get(own) !== one.line) faults.push(`${one.name} is an object by line ${one.line}, and the file says by line ${by.get(own)}`);
        if (one.bound !== one.met || one.bound !== (own.startsWith("row_") ? one.bound : counts.get(own))) faults.push(`${one.name}: ${counts.get(own)} in the text, ${one.bound} bound, ${one.met} gone to`);
        says.delete(own);
    }
    for (const name of says.keys()) faults.push(`${name} is missing`);
    if (found.length < 60) faults.push(`only ${found.length} constants`);
    if (faults.length) wrong++;
    console.log(faults.length ? `FAILED constant_reads.purr\n  ${faults.join("\n  ")}` : `constant_reads.purr: ${found.length} as it says`);
}

// ...and those of C#'s tables
async function tables(dotnet, lowering) {
    const folder = path.join(root, "compiler/tests/constant_reads_csharp"), purr = path.join(scratch, "tables.purr"), to = path.join(scratch, "tables.tsv"), faults = [];
    const files = fs.readdirSync(folder).filter((file) => file.endsWith(".cs")).map((file) => path.join(folder, file));
    let made = await run([lowering, ...files, "-o", purr, "--say-copies"], dotnet);
    if (made.code === 0) made = await run([purr, "-o", scratch, "--name", "game", "--constants", to]);
    if (made.code !== 0) faults.push(`ended with ${made.code}:\n${made.said.trim().split("\n").slice(-8).join("\n")}`);
    const text = files.map((file) => fs.readFileSync(file, "utf8")).join("\n"), found = read(to);
    const counts = mentions(text.replace(/nameof\([^)]*\)/g, '""')), says = new Map();
    for (const [, name, is] of text.matchAll(/(\w+)(?: = .*)?; \/\/ (constant|object)$/gm)) says.set(name, is);
    for (const one of found) {
        const own = one.name.split(/[._]/).at(-1), there = counts.get(own);
        if (one.is !== says.get(own)) faults.push(`${own} is ${one.is}, and the file says ${says.get(own) ?? "nothing"}`);
        if (one.bound < there || one.met !== one.bound) faults.push(`${own}: ${there} in the C#, ${one.bound} bound, ${one.met} gone to`);
        says.delete(own);
    }
    for (const name of says.keys()) if (counts.get(name)) faults.push(`${name} is missing`); // (One nothing names isn't in the game)
    if (found.length < 35) faults.push(`only ${found.length} tables`);
    if (faults.length) wrong++;
    console.log(faults.length ? `FAILED constant_reads_csharp\n  ${faults.join("\n  ")}` : `constant_reads_csharp: ${found.length} as it says`);
}

const inFolder = (folder) => fs.readdirSync(path.join(root, folder), { withFileTypes: true, recursive: true })
    .filter((file) => file.isFile() && (file.name.endsWith(".purr") || file.name.endsWith(".purr.expected")) && !file.name.startsWith("."))
    .map((file) => path.join(file.parentPath, file.name));
const programs = ["compiler/tests/e2e", "compiler/csharp/tests", "compiler/csharp/tests-godot"].flatMap(inFolder).filter((file) => !only || file.replaceAll("\\", "/").includes(only)).sort();

let next = 0, went = 0, constants = 0, objects = 0, counted = 0;
async function worker() {
    while (next < programs.length) {
        const at = next++, program = programs[at], out = path.join(scratch, String(at));
        fs.mkdirSync(out);
        // Beside the test, as the assets its code names are paths from there
        const source = path.join(path.dirname(program), `.constants-${process.pid}-${at}.purr`), to = path.join(out, "constants.tsv");
        const text = fs.readFileSync(program, "utf8");
        const compile = (more) => {
            fs.writeFileSync(source, `${text}\n${more}// plain values: \n`);
            return run([source, "-o", out, "--name", "game", "--constants", to]);
        };
        let made = await compile("");
        if (/error: .*(scene Main|'Main')/.test(made.said)) made = await compile("scene Main { }\n");
        fs.rmSync(source);
        const found = read(to), faults = [], counts = mentions(text);
        fs.rmSync(out, { recursive: true, force: true });
        if (made.code !== 0 && made.code !== 1) faults.push(`purrc ended with ${made.code}`);
        for (const { name, is, bound, met, line } of found) {
            constants++;
            if (is === "object") objects++;
            if (bound !== met) faults.push(`${name}: ${bound} bound, ${met} gone to`);
            // A field's name says nothing of the type it's of, and a constant of a package isn't in the text
            if (name.includes(".")) continue;
            counted++;
            if (bound !== counts.get(name)) faults.push(`${name}: ${counts.get(name)} in the text, ${bound} bound`);
            if (said) console.log(`${path.relative(root, program)}: ${name} ${is} ${line || ""}`);
        }
        if (made.code === 0) went++;
        if (faults.length) {
            wrong++;
            console.log(`FAILED ${path.relative(root, program)}\n  ${faults.join("\n  ")}`);
        }
    }
}
try {
    if (csharp > 0) await tables(process.argv[csharp + 1], process.argv[csharp + 2]);
    else {
        if (!only) await rules();
        await Promise.all(Array.from({ length: Math.min(4, os.cpus().length) }, worker));
    }
} finally {
    fs.rmSync(scratch, { recursive: true, force: true });
}
if (csharp > 0) process.exit(wrong ? 1 : 0);
console.log(`${programs.length} programs, ${went} compile, ${wrong} wrong: ${constants} constants, ${objects} of them objects, and the names of ${counted} counted`);
if (!only && (went < programs.length / 2 || counted < 60)) console.log("FAILED: most of them don't compile, so this shows little");
process.exit(wrong || (!only && (went < programs.length / 2 || counted < 60)) ? 1 : 0);
