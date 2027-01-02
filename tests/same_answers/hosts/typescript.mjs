// TypeScript: each program is a module with a simulated class, `It`, run as plain JavaScript by Node, and lowered by the
// Vite plugin of this checkout into one game with the others, which `purr run` plays.
//
//   node tests/same_answers/run.mjs --host typescript --purr <installed purr> --work <folder>
//
// It needs `npm ci` run in web/, and builds the plugin itself, which is quick where nothing changed.
//
// A written case is all the module has but its import:
//
//   ### SumOfTwo
//   type ItPair = { a: i32; b: i32 };
//   export class It extends Simulated {
//       out: string[] = [];
//       pair: ItPair = { a: 1, b: 2 };
//       @on(Events.Spawned) run() { this.out.push(`${this.pair.a + this.pair.b}`); }
//   }
//
// `run` runs once, and what is in `out` two ticks later is its answer (`await Match.nextTick()` waits one). Every name of a case's own starts with It, which becomes the
// case's name: a game has one of each name.
import { spawnSync } from "node:child_process";
import { existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { basename, dirname, join, resolve } from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";
import * as expressions from "../expressions.mjs";
import { FIELDS, writer } from "../generate.mjs";
import { limited } from "../limited.mjs";
import * as loops from "../loops.mjs";
import * as objects from "../named.mjs";
import { purrcSaid } from "../purrc_said.mjs";
import effects from "./typescript/effects.mjs";

const web = join(dirname(fileURLToPath(import.meta.url)), "../../../web");
const IMPORT = 'import { defineEntity, Events, Match, on, Quat, Simulated, simulate, Vec2, Vec3, type f32, type i32 } from "@purrnet/cheetah";\n';
// A case that names THREE has it: Node runs Three.js's own
const THREE = 'import * as THREE from "three";\n', asks = source => /\bTHREE\b/.test(source);

// JavaScript's own strengths, but a shift's, which is in parentheses beside `<` and `>`: TypeScript takes the bare
// `a << 4 > (b)` for a call of `a` with a type between `<` and `>`, and refuses it
const write = writer({
    binary: { "*": 12, "/": 12, "%": 12, "+": 11, "-": 11, "<<": 8.5, ">>": 8.5, "<": 9, ">": 9, "<=": 9, ">=": 9,
        "==": 8, "!=": 8, "&": 7, "^": 6, "|": 5, "&&": 4, "||": 3 },
    unary: 14, choice: 2,
    said: { "==": "===", "!=": "!==" },
    choose: (test, a, b) => `${test} ? ${a} : ${b}`,
    leaf(node, write) {
        switch (node.k) {
        case "int": case "float": case "bool": return String(node.value);
        case "text": return JSON.stringify(node.value);
        case "field": return "this." + node.name;
        case "local": return node.name;
        case "call": return `this.${node.name}(${node.args.map(a => write(a)).join(", ")})`;
        case "index": return `this.${node.list}[${write(node.at)}]!`;
        case "join": return [write(node.a, 11) + " + " + write(node.b, 12), 11];
        case "textLength": return write(node.a, 100) + ".length";
        case "whole": return `Math.trunc(${write(node.of)})`;
        }
        throw Error(node.k);
    },
});

// Whole numbers divided give a fraction in TypeScript: Math.trunc makes the whole number of it, as the docs have it
function whole(node) {
    if (Array.isArray(node)) return node.map(whole);
    if (!node || typeof node !== "object") return node;
    const made = Object.fromEntries(Object.entries(node).map(([key, part]) => [key, whole(part)]));
    return node.k === "binary" && node.op === "/" && node.type === "int" ? { k: "whole", of: made, type: "int" } : made;
}

const GAME = 400; // Programs a game has: its kinds of component are 1024 at most (MAX_COMPONENTS)
const LOOPS = { over: ["all", "few", "by", "tags"], sized: "live", mapSized: "live", given: "another", ordered: true, emptyMaps: true };
const types = { int: "i32", float: "f32", bool: "boolean", text: "string", ints: "i32[]" };
const members = `    out: string[] = [];
${FIELDS.map(f => `    ${f.name}: ${types[f.type]} = ${JSON.stringify(f.value)};`).join("\n")}
    bump(by: i32): i32 { this.calls += 1; this.hp = (this.hp + by) % 97; return this.hp; }
    mix(a: i32, b: i32): i32 { return a * 10 + b; }
    ready(n: i32): boolean { this.calls += 1; return n > 5; }
`;

function source(body) {
    const lines = (list, pad) => list.flatMap(l => {
        switch (l.k) {
        case "local": return [`${pad}${l.changes ? "let" : "const"} ${l.name}: ${types[l.type]} = ${write(l.value)};`];
        case "set": return [`${pad}this.${l.name} ${l.op} ${write(l.value)};`];
        case "put": return [`${pad}this.${l.list}[${write(l.at)}] = ${write(l.value)};`];
        case "step": return [`${pad}${l.name}++;`];
        case "add": return [`${pad}${l.name} += ${write(l.value)};`];
        case "say": {
            // A float in whole parts: 64 bits show more of one than 32 (docs/pages/text.md)
            if (l.value.type !== "float") return [`${pad}this.out.push("${l.name}=" + ${write(l.value, 12)});`];
            return [`${pad}const ${l.name} = ${write(l.value)};`, `${pad}this.out.push(\`${l.name}=\${${l.name} * ${l.value.parts ?? 8}}\`);`];
        }
        case "if": return [`${pad}if (${write(l.test)}) {`, ...lines(l.then, pad + "    "), ...(l.other ? [`${pad}} else {`, ...lines(l.other, pad + "    ")] : []), `${pad}}`];
        case "count": return [`${pad}for (let ${l.name}: i32 = 0; ${l.name} < ${l.turns}; ${l.name}++) {`, ...lines(l.body, pad + "    "), `${pad}}`];
        }
        throw Error(l.k);
    });
    return `export class It extends Simulated {\n${members}    @on(Events.Spawned) run() {\n${lines(whole(body), "        ").join("\n")}\n    }\n}\n`;
}

// What the module's import gives a program run as plain JavaScript
const PAGE = `const on = () => () => {}, simulate = () => {}, Events = {}, Match = { nextTick: () => new Promise(setImmediate) };
class Vec3 {
    static get zero() { return new Vec3(); }
    static get one() { return new Vec3(1, 1, 1); }
    constructor(x = 0, y = 0, z = 0) { this.x = Math.fround(x); this.y = Math.fround(y); this.z = Math.fround(z); } // (an f32 each)
    add(o) { return new Vec3(this.x + o.x, this.y + o.y, this.z + o.z); }
    sub(o) { return new Vec3(this.x - o.x, this.y - o.y, this.z - o.z); }
    dot(v) { return this.x * v.x + this.y * v.y + this.z * v.z; }
    scale(s) { return new Vec3(this.x * s, this.y * s, this.z * s); }
    equals(o) { return this.x === o.x && this.y === o.y && this.z === o.z; }
}
class Vec2 {}
class Quat {}
// An entity of defineEntity is an object for each class it has, all at one place. new Bullet(3), which is read as
// create(Bullet, [3]), and Bullet.spawn() of a class that one has make the others first, before Bullet's own constructor begins
const entities = [];
let place = null;
class Simulated {
    #at = place ?? [new Vec3()]; // (Private: a case may have a method at of its own)
    static spawn({ position, ...given } = {}) {
        const made = create(this, [], position);
        if (position) made.position = position;
        return Object.assign(made, given);
    }
    get position() { return this.#at[0]; }
    set position(to) { this.#at[0] = to; }
    get alive() { return true; } // (No case destroys one)
}
function build(of, given, at) {
    const before = place;
    place = at;
    try { return new of(...given); } finally { place = before; }
}
function create(of, given, position) {
    const whole = entities.filter(e => Object.values(e).includes(of)), at = [position ?? new Vec3()];
    if (whole.length > 1) throw Error("Which entity?");
    for (const other of Object.values(whole[0] ?? {})) if (other !== of) build(other, [], at);
    return build(of, given, at);
}
function defineEntity(classes) {
    entities.push(classes);
    return {
        spawn({ position, ...given } = {}) {
            const at = [position ?? new Vec3()], made = Object.fromEntries(Object.entries(classes).map(([key, of]) => [key, build(of, [], at)]));
            if (position) at[0] = position;
            for (const key in given) Object.assign(made[key], given[key]);
            return { ...made, get position() { return at[0]; } };
        },
    };
}
`;

export default async function typescript(options) {
    if (!existsSync(options.purr)) throw Error(`--purr names ${options.purr}, which is no file`);
    if (!existsSync(join(web, "node_modules"))) throw Error(`web/node_modules isn't there. Run npm ci in ${resolve(web)}`);
    const built = spawnSync(process.execPath, [join(web, "node_modules/typescript/bin/tsc"), "-b", "packages/cheetah", "packages/vite"], { cwd: web, encoding: "utf8" });
    if (built.status !== 0) throw Error(`the Vite plugin doesn't build:\n${built.stdout}${built.stderr}`);
    const { Frontend } = await import(pathToFileURL(join(web, "packages/vite/dist/lower/index.js")).href);
    const { default: ts } = await import(pathToFileURL(join(web, "node_modules/@typescript/typescript6/lib/typescript.js")).href);

    const game = join(options.work, "game"), src = join(game, "src");
    rmSync(game, { recursive: true, force: true });
    mkdirSync(src, { recursive: true });
    writeFileSync(join(game, "tsconfig.json"), JSON.stringify({ compilerOptions: { target: "ES2022", module: "ESNext", moduleResolution: "Bundler",
        lib: ["ES2022"], types: [], strict: true, noEmit: true, skipLibCheck: true,
        paths: { "@purrnet/cheetah": [resolve(web, "packages/cheetah/dist/index.d.ts").replaceAll("\\", "/")],
            three: [resolve(web, "node_modules/@types/three/index.d.ts").replaceAll("\\", "/")] } }, include: ["src"] }));
    const frontend = new Frontend(game);
    const named = c => c.source.replace(/\bIt(?=[A-Z_]|\b)/g, c.name);

    // Run together, by Node. One that it stops at is said, and the rest go on without it
    async function host(list) {
        const answers = new Map(), page = join(options.work, "plain.mjs");
        // (`new Bullet(3)` of a class of the case's: create makes its entity)
        const creates = ({ factory: f }) => file => {
            const own = new Set(file.statements.filter(ts.isClassDeclaration).map(c => c.name?.text)), look = n => {
                n = ts.visitEachChild(n, look, undefined);
                return ts.isNewExpression(n) && own.has(n.expression.text) ? f.createCallExpression(f.createIdentifier("create"), undefined, [n.expression, f.createArrayLiteralExpression(n.arguments)]) : n;
            };
            return ts.visitNode(file, look);
        };
        const code = c => ts.transpileModule(named(c), { transformers: { before: [creates] }, compilerOptions: { target: ts.ScriptTarget.ES2022, module: ts.ModuleKind.ESNext, experimentalDecorators: true } }).outputText.replace(/^export /gm, "");
        for (let left = list; left.length;) {
            const three = left.some(c => asks(c.source)) ? `globalThis.THREE = await import(${JSON.stringify(pathToFileURL(join(web, "node_modules/three/build/three.module.js")).href)});\n` : "";
            writeFileSync(page, `${three}const say = said => console.log("@@" + JSON.stringify(said));\nasync function one(name, code) {\n    say([name]);\n    try {\n`
                + `        const it = new Function(\`${PAGE}\${code}\\nconst it = new \${name}(); it.run(); return it;\`)();\n`
                + `        if (/\\bawait\\b/.test(code)) for (let tick = 0; tick < 2; tick++) await new Promise(setImmediate);\n`
                + `        say([name, it.out]);\n    } catch (e) {\n        say([name, { error: String(e.message) }]);\n    }\n}\n`
                + left.map(c => `await one(${JSON.stringify(c.name)}, ${JSON.stringify(code(c))});\n`).join(""));
            const run = await limited(process.execPath, [page]);
            let at = null;
            for (const [, line] of run.said.matchAll(/^@@(\[.*\])$/gm)) {
                const [name, said] = JSON.parse(line);
                at = name;
                if (said !== undefined) answers.set(name, said);
            }
            if (run.status === 0 && !run.over) return answers;
            if (at === null) throw Error(`Node (${page}) ${run.over ? "went over " + run.over : "ended with " + run.status}:\n${run.said.slice(-3000)}`);
            answers.set(at, run.over ? { over: run.over } : { error: `it ended with ${run.status}: ${run.said.slice(-300)}` });
            left = left.filter(c => !answers.has(c.name));
        }
        return answers;
    }

    const lineOf = (name, line) => readFileSync(join(src, name + ".ts"), "utf8").split("\n")[line - 1];
    function lower(list) {
        rmSync(src, { recursive: true, force: true });
        mkdirSync(src);
        for (const c of list) writeFileSync(join(src, c.name + ".ts"), IMPORT + named(c) + (asks(c.source) ? THREE : ""));
        writeFileSync(join(src, "Starter.ts"), IMPORT + list.map(c => `import { ${c.name} } from "./${c.name}.js";\n`).join("") +
            `export class Starter extends Simulated {\n    @on(Events.Started) static start() {\n${list.map(c => `        ${c.name}.spawn();\n`).join("")}    }\n}\n`);
        return frontend.lower({ title: "Same" });
    }

    // Those the front end itself stops at: each half, down to one
    function stoppers(list) {
        try {
            lower(list);
            return [];
        } catch (e) {
            if (list.length === 1) return [[list[0].name, { crash: String(e.stack).split("\n").slice(0, 3).join(" ") }]];
            const half = list.length >> 1, found = [...stoppers(list.slice(0, half)), ...stoppers(list.slice(half))];
            if (!found.length) throw e;
            return found;
        }
    }

    // Lowered and played together. One that is refused, or the game stops at, is said and left out of another go
    async function match(list) {
        if (list.length > GAME) return new Map([...await match(list.slice(0, GAME)), ...await match(list.slice(GAME))]);
        const answers = new Map();
        let left = list;
        const without = found => {
            if (!found.some(([name]) => left.some(c => c.name === name))) throw Error(`${found[0][0]} is no program of these: ${JSON.stringify(found[0][1])}`);
            for (const [name, said] of found) if (!answers.has(name) || !Array.isArray(said)) answers.set(name, said);
            left = left.filter(c => !found.some(([name]) => name === c.name));
        };
        while (left.length) {
            let lowered;
            try {
                lowered = lower(left);
            } catch {
                without(stoppers(left));
                continue;
            }
            const refused = new Map();
            for (const { code, file, line, message } of lowered.problems) {
                const name = basename(file, ".ts");
                if (!left.some(c => c.name === name)) throw Error(`${file}: ${code} ${message}`);
                if (!refused.has(name)) refused.set(name, []);
                refused.get(name).push({ code, message, at: lineOf(name, line) });
            }
            if (refused.size) {
                without([...refused].map(([name, refused]) => [name, { refused }]));
                continue;
            }
            // What each has to say, once it ran: in Purr, as the page has no console here
            const says = left.map(({ name }) => `[Tick]\nsystem PurrSays_${name}(${name} it, Time time)\n{\n    if (time.tick != 3) return;\n    Debug.Log("@@${name}");\n    foreach (var line in it.out) Debug.Log("@@${name}|" + line);\n}\n`);
            const last = /\n\/\/ plain values: .*\n$/.exec(lowered.purr)?.[0] ?? ""; // Stays the file's last line
            writeFileSync(join(game, "game.purr"), lowered.purr.slice(0, lowered.purr.length - last.length) + "\n" + says.join("\n") + last);
            writeFileSync(join(game, "game.purr.map"), lowered.map);
            const { said, status, over } = await limited(options.purr, ["run", game, "--frames", "8"], { begins: "purr: starting game", env: { ...process.env, PURR_HIDDEN: "1" } });
            const leaks = new Map();
            for (const [, name, line, message] of purrcSaid(said).matchAll(/(\w+)\.ts\((\d+),\d+\): error: (.*)/g)) {
                if (!leaks.has(name)) leaks.set(name, { leak: message, leaks: [] });
                leaks.get(name).leaks.push({ message, at: lineOf(name, line) });
            }
            if (leaks.size) {
                without([...leaks]);
                continue;
            }
            let at = null;
            for (const [, name, line] of said.matchAll(/@@(\w+)(?:\|(.*))?$/gm)) {
                if (line === undefined) answers.set(at = name, []);
                else answers.get(name).push(line);
            }
            if (status === 0 && !over && at !== null) return answers;
            // It crashed, or a program never ends: each half by itself, down to the one
            if (left.length === 1) return answers.set(left[0].name, over ? { over } : { crash: `the game (${game}) ended with ${status}:\n${said.slice(-3000)}` });
            const half = left.length >> 1;
            for (const part of [left.slice(0, half), left.slice(half)]) for (const [name, answer] of await match(part)) answers.set(name, answer);
            return answers;
        }
        return answers;
    }

    // Every expression in every place, but for those that TypeScript can't read or the front end refuses
    function inPlaces() {
        const parses = line => !ts.createSourceFile("line.ts", `async () => { ${line} }`, ts.ScriptTarget.ES2022).parseDiagnostics.length;
        const programs = expressions.made(parses, source => new Set(lower([{ name: "X", source }]).problems.map(p => p.line - 2)));
        const lines = programs.reduce((sum, p) => sum + p.body.length, 0);
        if (lines < 2500) throw Error(`the front end takes ${lines} lines of expressions.mjs, which holds too little`);
        return programs;
    }

    return { traits: { wraps: false, ordered: true, shifts: true, hides: true }, source, host, match,
        also: [{ made: (seed, count) => objects.named(seed, count), source: objects.typescript, smaller: body => objects.smaller(body), refusable: 0.8 },
            { made: (seed, count) => loops.loops(seed, count, LOOPS), source: loops.typescript, smaller: body => loops.smaller(body, LOOPS), refusable: 0.8 },
            { made: (_, count) => (count < 100 ? [] : inPlaces()), source: expressions.source, smaller: expressions.smaller, refusable: 0 }], effects };
}
