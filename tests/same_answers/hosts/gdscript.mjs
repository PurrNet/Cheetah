// GDScript: each program is a simulated script's members (or the lines of its `go`), run as plain GDScript by Godot, and
// lowered by the addon of this checkout into one game with the others, which `purr run` plays.
//
//   node tests/same_answers/run.mjs --host gdscript --purr <installed purr> --work <folder> --godot <Godot's console
//        executable, 4.5 or later> [--addon <the addon's folder: godot/addons/purr>]
import { cpSync, existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { FIELDS, writer } from "../generate.mjs";
import { limited } from "../limited.mjs";
import * as loops from "../loops.mjs";
import * as objects from "../named.mjs";
import { purrcSaid } from "../purrc_said.mjs";
import effects from "./gdscript/effects.mjs";
import * as given from "./gdscript/given.mjs";
import made, { SCENES, UNIT } from "./gdscript/made.mjs";

const here = dirname(fileURLToPath(import.meta.url));

// Godot's own strengths (GDScriptParser::Precedence): bits bind closer than comparisons, `not` looser
const write = writer({
    binary: { "*": 14, "/": 14, "%": 14, "+": 13, "-": 13, "<<": 12, ">>": 12, "&": 11, "^": 10, "|": 9,
        "<": 8, ">": 8, "<=": 8, ">=": 8, "==": 8, "!=": 8, "&&": 5, "||": 4 },
    unary: 15, not: 6, choice: 3,
    said: { "&&": "and", "||": "or", "!": "not " },
    choose: (test, a, b) => `${a} if ${test} else ${b}`,
    leaf(node, write) {
        switch (node.k) {
        case "int": case "bool": return String(node.value);
        case "float": return Number.isInteger(node.value) ? node.value + ".0" : String(node.value);
        case "text": return JSON.stringify(node.value);
        case "field": return hidden.has(node.name) ? "self." + node.name : node.name;
        case "local": return node.name;
        case "call": return `${node.name}(${node.args.map(a => write(a)).join(", ")})`;
        case "index": return `${node.list}[${write(node.at)}]`;
        case "join": return [write(node.a, 13) + " + " + write(node.b, 14), 13];
        case "textLength": return write(node.a, 100) + ".length()";
        }
        throw Error(node.k);
    },
});
// A Dictionary that gets longer or shorter in its own loop is Godot's own "unpredictable"
const LOOPS = { over: ["all", "few", "by"], sized: "live", mapSized: "stops", given: "another", ordered: true, keysOnly: true };
let hidden = new Set(); // The locals so far that have a field's name

const types = { int: "int", float: "float", bool: "bool", text: "String", ints: "Array[int]" };
const members = FIELDS.map(f => `var ${f.name}: ${types[f.type]} = ${JSON.stringify(f.value)}`).join("\n") + `
func bump(by: int) -> int:
	calls += 1
	hp = (hp + by) % 97
	return hp
func mix(a: int, b: int) -> int:
	return a * 10 + b
func ready(n: int) -> bool:
	calls += 1
	return n > 5
`;

function source(body) {
    hidden = new Set();
    const field = name => (hidden.has(name) ? "self." + name : name);
    const lines = (list, pad) => list.flatMap(l => {
        switch (l.k) {
        case "local": {
            const text = `${pad}var ${l.name} := ${write(l.value)}`; // (its value still names the field)
            if (l.hides) hidden.add(l.name);
            return [text];
        }
        case "set": return [`${pad}${field(l.name)} ${l.op} ${write(l.value)}`];
        case "put": return [`${pad}${l.list}[${write(l.at)}] = ${write(l.value)}`];
        case "step": return [`${pad}${l.name} += 1`];
        case "add": return [`${pad}${l.name} += ${write(l.value)}`];
        case "say": {
            // A float in whole parts: Godot writes 3.0 and the match 3 (docs/pages/text.md)
            if (l.value.type !== "float") return [`${pad}print("${l.name}=", ${write(l.value)})`];
            return [`${pad}var ${l.name} := ${write(l.value)}`, `${pad}print("${l.name}=", int(${l.name} * ${l.value.parts ?? 8}))`];
        }
        case "if": return [`${pad}if ${write(l.test)}:`, ...lines(l.then, pad + "\t"), ...(l.other ? [`${pad}else:`, ...lines(l.other, pad + "\t")] : [])];
        case "count": return [`${pad}for ${l.name} in ${l.turns}:`, ...lines(l.body, pad + "\t")];
        }
        throw Error(l.k);
    });
    return members + "func go() -> void:\n" + (lines(body, "\t").join("\n") || "\tpass") + "\n";
}

export default function gdscript(options) {
    if (!options.godot) throw Error("--godot is missing: Godot's console executable, 4.5 or later");
    for (const tool of ["godot", "purr"]) if (!existsSync(options[tool])) throw Error(`--${tool} names ${options[tool]}, which is no file`);
    const addon = resolve(options.addon ?? join(here, "../../../godot/addons/purr"));
    const project = join(options.work, "project"), game = join(options.work, "game");

    const godot = (seconds, ...args) => limited(options.godot, ["--headless", "--path", project, ...args], { seconds });
    const right = run => {
        if (run.over || run.status !== 0) throw Error(`Godot stopped (${run.over ? "over " + run.over : run.status}):\n${run.said}`);
        return run.said;
    };

    rmSync(project, { recursive: true, force: true });
    mkdirSync(join(project, "addons"), { recursive: true });
    mkdirSync(game, { recursive: true });
    // Its GDScript alone: the lowering needs nothing of the built extension
    cpSync(addon, join(project, "addons/purr"), { recursive: true, filter: from => !/purr\.gdextension|[\\/]bin$/.test(from) });
    cpSync(join(here, "gdscript.gd"), join(project, "gdscript.gd"));
    writeFileSync(join(project, "project.godot"), 'config_version=5\n[application]\nconfig/name="Same"\n');
    writeFileSync(join(project, "same_unit.gd"), UNIT);
    for (const [name, text] of Object.entries(SCENES)) writeFileSync(join(project, name + ".tscn"), text);
    const ready = godot(120, "--import").then(right);

    async function ask(what, list, seconds) {
        await ready;
        const [given, made] = [join(options.work, what + ".in.json"), join(options.work, what + ".out.json")];
        rmSync(made, { force: true });
        writeFileSync(given, JSON.stringify(list.map(({ name, source }) => ({ name, source: source.replace(/\bIt\b/g, name) }))));
        const run = await godot(seconds, "--script", "res://gdscript.gd", "--", what, given, made);
        if (run.over) return run;
        // (a list that is emptied while Godot goes through it stops Godot itself, and with it the programs beside)
        if (what === "run" && run.status !== 0 && run.said.includes("Program crashed")) return { error: "Godot crashes" };
        const said = right(run);
        if (!existsSync(made)) throw Error(`gdscript.gd wrote nothing:\n${said}`);
        // Godot writes a control character of a text as it is, which JSON doesn't have
        return JSON.parse(readFileSync(made, "utf8").trim().replace(/[\x00-\x1f]/g, c => "\\u" + c.charCodeAt(0).toString(16).padStart(4, "0")));
    }

    // Each program is a component, and purrc writes C that doesn't build for a game of more than 256
    async function match(list) {
        const answers = new Map();
        for (let i = 0; i < list.length; i += 150) for (const [name, said] of await play(list.slice(i, i + 150))) answers.set(name, said);
        return answers;
    }

    // Lowered and played together. One that purrc refuses, or the game stops at, is said and left out of another go
    async function play(list) {
        const answers = new Map();
        let left = list;
        for (;;) {
            const lowered = await ask("lower", left, 300);
            if (lowered.over) throw Error(`the lowering of these went over ${lowered.over} (${join(options.work, "lower.in.json")})`);
            for (const [name, said] of Object.entries(lowered.said)) answers.set(name, said);
            left = left.filter(c => !(c.name in lowered.said));
            if (!left.length) return answers;
            // One that is right alone, and refused beside the others: a function of theirs has the name of one of its own
            const beside = (lowered.together ?? []).map(e => /^res:\/\/(\w+)\.gd:\d+ (P\w+) (.*)$/s.exec(e));
            if (beside.some(e => !e || !left.some(c => c.name === e[1]))) throw Error("lowered alone they are right, and together they aren't: " + lowered.together.join("; "));
            if (beside.length) {
                for (const [, name, code, message] of beside) answers.set(name, { refused: [{ code, message: "beside the others: " + message }] });
                left = left.filter(c => !answers.has(c.name));
                continue;
            }
            writeFileSync(join(game, "game.purr"), lowered.purr);
            writeFileSync(join(game, "game.purr.map"), lowered.map);
            const run = await limited(options.purr, ["run", game, "--frames", String(left.reduce((ticks, c) => ticks + (c.source.includes("await ") ? 3 : 1), 5))],
                { begins: "purr: starting game", env: { ...process.env, PURR_HIDDEN: "1" } });
            const said = run.said;
            const leaks = new Map();
            for (const [, name, line, message] of purrcSaid(said).matchAll(/(\w+)\.gd\((\d+),\d+\): error: (.*)/g)) {
                if (!leaks.has(name)) leaks.set(name, { leak: message, leaks: [] });
                leaks.get(name).leaks.push({ message, at: lowered.texts[name]?.split("\n")[line - 1] });
            }
            if (leaks.size) {
                for (const [name, leak] of leaks) answers.set(name, leak);
                left = left.filter(c => !leaks.has(c.name));
                continue;
            }
            const from = said.indexOf("purr: starting game");
            if (from < 0) throw Error("purr can't build the game (" + game + "):\n" + said.slice(-3000));
            let at = null;
            for (const line of said.slice(from).split("\n").slice(1)) {
                if (line.startsWith("@@")) answers.set(at = line.slice(2), []);
                else if (at !== null && line !== "") answers.get(at).push(line);
            }
            if (run.status === 0 && !run.over) return answers;
            if (at === null) throw Error(`the game ${run.over ? "went over " + run.over : "ended with " + run.status}:\n${said.slice(-3000)}`);
            const stopped = at;
            answers.set(stopped, run.over ? { over: run.over } : { crash: `the game ended with ${run.status}: ${answers.get(stopped).slice(-3).join("; ")}` });
            left = left.filter(c => c.name !== stopped);
        }
    }

    // Run together. Where one takes all there is or Godot crashes, each half by itself, down to the one
    async function host(list) {
        const answers = await ask("run", list);
        const { over, error } = answers;
        if (typeof (over ?? error) !== "string") return new Map(Object.entries(answers));
        if (list.length === 1) return new Map([[list[0].name, over ? { over } : { error }]]);
        const half = list.length >> 1;
        return new Map([...await host(list.slice(0, half)), ...await host(list.slice(half))]);
    }

    return {
        traits: { wraps: false, ordered: true, shifts: "varying", hides: true },
        source,
        host,
        match,
        also: [{ made: (seed, count) => objects.named(seed, count, { without: ["find", "seek", "sorted"], loops: "listed" }), source: objects.gdscript, smaller: body => objects.smaller(body, "listed"), refusable: 0.8 }, made,
            { made: given.given, source: given.source, smaller: () => [], refusable: 0.4 },
            { made: (seed, count) => loops.loops(seed, count, LOOPS), source: loops.gdscript, smaller: body => loops.smaller(body, LOOPS), refusable: 0.8 }],
        effects,
    };
}
