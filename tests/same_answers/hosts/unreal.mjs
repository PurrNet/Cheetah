// Unreal's C++: each program is a simulated Actor's class in a file of its own, run as plain C++ by clang with the few
// headers of hosts/unreal/ in Unreal's place, and lowered by `purr unreal` into one game with the others, which
// `purr run` plays.
//
//   node tests/same_answers/run.mjs --host unreal --purr <installed purr> --work <folder> [--clang <clang++>]
//
// A case is the lines of the method that runs, and may have more before them, each part after a line of its own:
//   // file     what the file has before the class: its enums, structs and functions
//   // class    more members of the class, which has the fields and the methods of generate.mjs
//   // run      the lines that run
// AIt is the class itself.
// Say(x) writes one line of the answer: a number, a bool or an FString, each by its own type.
import { spawn, spawnSync } from "node:child_process";
import { existsSync, mkdirSync, rmSync, writeFileSync } from "node:fs";
import { availableParallelism } from "node:os";
import { basename, dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { FIELDS, writer } from "../generate.mjs";
import { limited } from "../limited.mjs";
import { purrcSaid } from "../purrc_said.mjs";
import effects from "./unreal/effects.mjs";
import * as loops from "../loops.mjs";

const here = dirname(fileURLToPath(import.meta.url));
// The programs of one executable, and how often a class in the match may be left out before what remains is run
const TOGETHER = 24, ROUNDS = 40;
const GAME = 150; // Programs a game has: its kinds of component are 256 at most (MAX_COMPONENTS)

const upper = name => name[0].toUpperCase() + name.slice(1);
const fields = Object.fromEntries(FIELDS.map(f => [f.name, f.type === "bool" ? "b" + upper(f.name) : upper(f.name)]));
let hidden = new Set(); // The locals so far that have a field's name
const field = name => (hidden.has(name) ? "this->" : "") + fields[name];

const write = writer({
    binary: { "*": 13, "/": 13, "%": 13, "+": 12, "-": 12, "<<": 11, ">>": 11, "<": 9, ">": 9, "<=": 9, ">=": 9,
        "==": 8, "!=": 8, "&": 7, "^": 6, "|": 5, "&&": 4, "||": 3 },
    unary: 14, choice: 2,
    choose: (test, a, b) => `${test} ? ${a} : ${b}`,
    leaf(node, write) {
        switch (node.k) {
        case "int": case "bool": return String(node.value);
        // Every other way: a float's, and a double's, which C++ works the rest out in
        case "float": return (Number.isInteger(node.value) ? node.value + ".0" : String(node.value)) + (node.value * 8 % 3 ? "f" : "");
        case "text": return `TEXT(${JSON.stringify(node.value)})`;
        case "field": return field(node.name);
        case "local": return upper(node.name);
        case "call": return `${upper(node.name)}(${node.args.map(a => write(a)).join(", ")})`;
        case "index": return `${fields[node.list]}[${write(node.at)}]`;
        case "join": return [write(node.a, 12) + " + " + write(node.b, 13), 12];
        case "textLength": return `(${write(node.a)}).Len()`;
        }
        throw Error(node.k);
    },
});

// A ranged for says it's an error where what it goes through got longer or shorter
const LOOPS = { over: ["all", "few", "by", "tags"], sized: "stops", mapSized: "stops", given: "same", ordered: false };
const types = { int: "int32", float: "float", bool: "bool", text: "FString", ints: "TArray<int32>" };
const starts = f => (f.type === "text" ? `TEXT("${f.value}")` : f.type === "ints" ? `{${f.value.join(", ")}}` : f.type === "float" ? `${f.value}f` : f.value);

function source(body) {
    hidden = new Set();
    const lines = (list, pad) => list.flatMap(l => {
        switch (l.k) {
        case "local": {
            if (l.hides) hidden.add(l.name); // C++ has it from its own value on
            return [`${pad}${types[l.type]} ${upper(l.name)} = ${write(l.value)};`];
        }
        case "set": return [`${pad}${field(l.name)} ${l.op} ${write(l.value)};`];
        case "put": return [`${pad}${fields[l.list]}[${write(l.at)}] = ${write(l.value)};`];
        case "step": return [`${pad}${upper(l.name)}++;`];
        case "add": return [`${pad}${upper(l.name)} += ${write(l.value)};`];
        case "say": return [`${pad}Say(${write(l.value)});`];
        case "if": return [`${pad}if (${write(l.test)}) {`, ...lines(l.then, pad + "\t"), ...(l.other ? [`${pad}} else {`, ...lines(l.other, pad + "\t")] : []), `${pad}}`];
        case "count": return [`${pad}for (int32 ${upper(l.name)} = 0; ${upper(l.name)} < ${l.turns}; ${upper(l.name)}++) {`, ...lines(l.body, pad + "\t"), `${pad}}`];
        }
        throw Error(l.k);
    });
    return lines(body, "").join("\n") + "\n";
}

// A program's file. What it declares is its own, so two may each have an FItem
function file(name, text) {
    text = text.replace(/\bAIt\b/g, "A" + name);
    const part = { file: "", class: "", run: "" };
    let at = "run";
    for (const line of text.replace(/\bAIt\b/g, "A" + name).split("\n")) {
        const head = /^\/\/ (file|class|run)$/.exec(line);
        if (head) at = head[1];
        else part[at] += line + "\n";
    }
    const own = [...part.file.matchAll(/^\s*(?:struct|class|enum class|enum|namespace)\s+(\w+)/gm)].map(m => m[1]);
    for (const m of part.file.matchAll(/^(?:static|constexpr|const|template|inline|int32|int64|float|double|bool|void|F\w+)\b[^=;{(]*?(\w+)\s*(?:\(|=)/gm)) own.push(m[1]);
    const mine = own.length ? new RegExp(`\\b(?:${[...new Set(own)].join("|")})\\b`, "g") : null;
    const said = s => (mine ? s.replace(mine, word => word + name) : s);
    const tabs = s => s.replace(/^(?=.)/gm, "\t").trimEnd();
    const says = [["int32", "%d", "V"], ["int64", "%lld", "V"], ["float", "%.9f", "V"], ["double", "%.9f", "V"], ["bool", "%s", 'V ? TEXT("true") : TEXT("false")'], ["const FString&", "%s", "*V"]]
        .map(([type, format, value]) => `\tvoid Say(${type} V) { UE_LOG(LogTemp, Display, TEXT("@${name} ${format}"), ${value}); }`).join("\n");
    return `#include "CoreMinimal.h"
#include "Simulated.h"

${said(part.file)}
UCLASS()
class A${name} : public ASimulatedActor
{
	GENERATED_BODY()

public:
${FIELDS.map(f => `\tUPROPERTY() ${types[f.type]} ${fields[f.name]} = ${starts(f)};`).join("\n")}
	UPROPERTY() bool bWent = false;
${tabs(said(part.class))}
	int32 Bump(int32 By) { Calls += 1; Hp = (Hp + By) % 97; return Hp; }
	int32 Mix(int32 A, int32 B) { return A * 10 + B; }
	bool Ready(int32 N) { Calls += 1; return N > 5; }
${says}
	SIMULATE() void Go()
	{
		if (bWent) return;
		bWent = true;
		Run();
	}
	void Run()
	{
${tabs(tabs(said(part.run)))}
	}
};
`;
}

export default function unreal(options) {
    const windows = process.platform === "win32";
    const clang = options.clang ?? [`C:/Program Files/LLVM/bin/clang++.exe`, "/usr/bin/clang++"].find(existsSync) ?? "clang++";
    if (!existsSync(options.purr)) throw Error(`--purr names ${options.purr}, which is no file`);
    if (spawnSync(clang, ["--version"]).status !== 0) throw Error(`--clang is missing: a clang++ that makes programs of this machine (${clang} doesn't run)`);
    const [plain, project, game] = ["plain", "project", "game"].map(name => join(options.work, name));
    const env = { ...process.env, PURR_HIDDEN: "1", NO_COLOR: "1" };

    const run = (program, args, limit = 120) => new Promise(done => {
        const child = spawn(program, args, { env, windowsHide: true, timeout: limit * 1000 }), out = [];
        for (const from of [child.stdout, child.stderr]) from.on("data", some => out.push(some));
        child.on("error", error => done({ code: null, said: String(error) }));
        child.on("close", code => done({ code, said: Buffer.concat(out).toString("utf8").replace(/\r/g, "") }));
    });
    const answersIn = (text, into) => {
        // A number that shows as zero has no minus in the match (docs/pages/text.md)
        for (const [, name, line] of text.matchAll(/^@(\w+) (.*)$/gm)) into.get(name)?.push(line.replace(/^-(0\.0+)$/, "$1"));
    };

    // One executable of several programs. Where it isn't made, or stops, each of them is tried alone
    async function together(list, answers) {
        const main = join(plain, list[0].name + (list.length > 1 ? "_all" : "_one"));
        writeFileSync(main + ".cpp", list.map(c => `#include "${c.name}.cpp"\n`).join("")
            + "int main()\n{\n" + list.map(c => `\t{ A${c.name} One; One.Go(); std::fflush(stdout); }\n`).join("") + "}\n");
        const exe = main + (windows ? ".exe" : "");
        // Unreal is built with -fwrapv, or MSVC's same
        const made = await run(clang, ["-std=c++20", "-fwrapv", "-ffp-contract=off", "-w", "-O0", "-I", join(here, "unreal"), "-I", plain, main + ".cpp", "-o", exe]);
        const ran = made.code === 0 ? await limited(exe, [], { env }) : null;
        if (ran?.status === 0 && !ran.over) {
            for (const c of list) answers.set(c.name, []);
            answersIn(ran.said, answers);
        } else if (list.length > 1) for (const c of list) await together([c], answers);
        else answers.set(list[0].name, ran?.over ? { over: ran.over } : { error: made.code === 0 ? `it stops with ${ran.status}: ${ran.said.trim().split("\n").at(-1)}` : /error: .*/.exec(made.said)?.[0] ?? made.said });
    }

    async function host(list) {
        rmSync(plain, { recursive: true, force: true });
        mkdirSync(plain, { recursive: true });
        for (const c of list) writeFileSync(join(plain, c.name + ".cpp"), file(c.name, c.source));
        const answers = new Map(), some = [];
        for (let i = 0; i < list.length; i += TOGETHER) some.push(list.slice(i, i + TOGETHER));
        await Promise.all(Array.from({ length: Math.min(8, availableParallelism()) }, async () => {
            for (let next; (next = some.shift());) await together(next, answers);
        }));
        return answers;
    }

    // Lowered and played together. One the front end refuses, or purrc does, is said and left out of another go
    async function match(list) {
        if (list.length > GAME) return new Map([...await match(list.slice(0, GAME)), ...await match(list.slice(GAME))]);
        const source = join(project, "Source"), answers = new Map();
        rmSync(project, { recursive: true, force: true });
        for (const folder of [source, game]) mkdirSync(folder, { recursive: true }); // The game keeps what purr built of the engine
        const texts = new Map(list.map(c => [c.name, file(c.name, c.source)]));
        for (const c of list) writeFileSync(join(source, c.name + ".cpp"), texts.get(c.name));
        let left = list;
        const leave = (found, as) => {
            for (const [name, said] of found) {
                answers.set(name, as ? { [as]: said } : said);
                rmSync(join(source, name + ".cpp"));
            }
            left = left.filter(c => !found.has(c.name));
        };
        for (let round = 0; round < ROUNDS && left.length; round++) {
            for (const old of ["game.purr", "game.purr.map", "rig.purr"]) rmSync(join(game, old), { force: true });
            const lowered = await run(options.purr, ["unreal", source, "-o", game]);
            const refused = new Map(), known = new Set(left.map(c => c.name));
            for (const [, path, line, other, code, message] of lowered.said.matchAll(/^(.+?)(?:\((\d+),\d+\)|:(\d+):\d+): error: (?:(PUE\d+): )?(.*)$/gm)) {
                const name = basename(path.replaceAll("\\", "/"), ".cpp");
                if (!known.has(name)) throw Error(`an error of no program: ${path}: ${message}`);
                refused.set(name, [...(refused.get(name) ?? []), { code: code ?? "none", message, at: texts.get(name).split("\n")[(line ?? other) - 1] }]);
            }
            if (refused.size) {
                leave(refused, "refused");
                continue;
            }
            if (lowered.code !== 0) throw Error(`purr unreal ended with ${lowered.code}:\n${lowered.said.slice(-3000)}`);
            writeFileSync(join(game, "rig.purr"), "event(EarlySpawned) Rig(with Main)\n{\n" + left.map(c => `    Spawn(ASimulatedActor, A${c.name}, Transform { });\n`).join("") + "}\n\n"
                + "prefab Class_ASimulatedActor { ASimulatedActor; Transform; }\n" + left.map(c => `prefab Class_A${c.name} { ASimulatedActor; A${c.name}; Transform; }\n`).join(""));
            const played = await limited(options.purr, ["run", game, "--frames", "4"], { begins: "purr: starting game", env });
            const leaks = new Map();
            for (const [, path, line, other, message] of purrcSaid(played.said).matchAll(/^(.+?)(?:\((\d+),\d+\)|:(\d+):\d+): error: (.*)$/gm)) {
                const name = basename(path.replaceAll("\\", "/"), ".cpp");
                if (!known.has(name)) throw Error(`an error of no program: ${path}: ${message}`);
                if (!leaks.has(name)) leaks.set(name, { leak: message, leaks: [] });
                leaks.get(name).leaks.push({ message, at: texts.get(name).split("\n")[(line ?? other) - 1] });
            }
            if (leaks.size) {
                leave(leaks);
                continue;
            }
            for (const c of left) answers.set(c.name, []);
            answersIn(played.said, answers);
            if (played.status === 0 && !played.over) return answers;
            // The last one that said something is the one it stopped at, or the one after it, which said nothing
            const at = left.findLastIndex(c => answers.get(c.name).length);
            const stopped = [left[at], left[at + 1]].filter(Boolean);
            if (left.length > 2) {
                for (const c of left) if (!stopped.includes(c)) answers.delete(c.name);
                const alone = left;
                for (const c of stopped) for (const [name, said] of await match([c])) answers.set(name, said);
                for (const [name, said] of await match(alone.filter(c => !stopped.includes(c)))) answers.set(name, said);
                return answers;
            }
            for (const c of left) answers.set(c.name, played.over ? { over: played.over } : { crash: `the match ended with ${played.status}: ${played.said.trim().split("\n").slice(-3).join("; ")}` });
            return answers;
        }
        if (left.length) throw Error(`still refused after ${ROUNDS} rounds: ${left.length} programs`);
        return answers;
    }

    return { traits: { wraps: true, shifts: true }, source, host, match,
        also: [{ made: (seed, count) => loops.loops(seed, count, LOOPS), source: loops.unreal, smaller: body => loops.smaller(body, LOOPS) }], effects };
}
