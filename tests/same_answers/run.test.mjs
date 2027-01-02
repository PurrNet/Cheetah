// The generator and the judge, with JavaScript as the language and JavaScript as the match: the same answers of a front
// end that is right, and one that loses parentheses, or takes a field for the local that hides it, is found.
//   node --test tests/same_answers/run.test.mjs
import assert from "node:assert/strict";
import { test } from "node:test";
import { effects } from "./effects.mjs";
import { FIELDS, generate, smaller, writer } from "./generate.mjs";
import { limited } from "./limited.mjs";
import { purrcSaid } from "./purrc_said.mjs";
import { inShared, judge, readCases } from "./run.mjs";
import { sometimes } from "./sometimes.mjs";

const binary = { "*": 12, "/": 12, "%": 12, "+": 11, "-": 11, "<<": 10, ">>": 10, "<": 9, ">": 9, "<=": 9, ">=": 9,
    "==": 8, "!=": 8, "&": 7, "^": 6, "|": 5, "&&": 4, "||": 3 };
const traits = { ordered: true, shifts: true };

// `field` how one is named, `flat` a front end that forgets a choice's parentheses
function source(body, { field = n => "self." + n, flat = false } = {}) {
    const write = writer({ binary, unary: 13, choice: 2, choose: (t, a, b) => `${t} ? ${a} : ${b}`,
        leaf(n, write) {
            switch (n.k) {
            case "int": case "float": case "bool": return String(n.value);
            case "text": return JSON.stringify(n.value);
            case "field": return field(n.name);
            case "local": return n.name;
            case "call": return `self.${n.name}(${n.args.map(a => write(a)).join(", ")})`;
            case "index": return `self.${n.list}[${write(n.at)}]`;
            case "join": return [write(n.a, 11) + " + " + write(n.b, 12), 11];
            case "textLength": return write(n.a, 100) + ".length";
            }
            throw Error(n.k);
        } });
    const text = flat ? (n => { const t = write(n); return n.k === "binary" ? t.replace(/[()]/g, m => (/mix|bump|ready/.test(t) ? m : "")) : t; }) : write;
    const whole = e => (e.type === "int" ? `(${text(e)}) | 0` : text(e));
    const lines = list => list.map(l => {
        switch (l.k) {
        case "local": return `let ${l.name} = ${whole(l.value)};`;
        case "set": return `self.${l.name} ${l.op} ${whole(l.value)}; self.${l.name} |= 0;`;
        case "put": return `self.${l.list}[${text(l.at)}] = ${whole(l.value)};`;
        case "step": return `${l.name}++;`;
        case "add": return `${l.name} += ${whole(l.value)};`;
        case "say": return `out.push(String(${whole(l.value)}));`;
        case "if": return `if (${text(l.test)}) { ${lines(l.then)} }` + (l.other ? ` else { ${lines(l.other)} }` : "");
        case "count": return `for (let ${l.name} = 0; ${l.name} < ${l.turns}; ${l.name}++) { ${lines(l.body)} }`;
        }
        throw Error(l.k);
    }).join("\n");
    return lines(body);
}

function run(code) {
    const self = { ...Object.fromEntries(FIELDS.map(f => [f.name, structuredClone(f.value)])),
        bump(by) { this.calls++; this.hp = (this.hp + by) % 97; return this.hp; },
        mix(a, b) { return a * 10 + b; },
        ready(n) { this.calls++; return n > 5; } };
    const out = [];
    new Function("self", "out", code)(self, out);
    return out;
}

test("the same seed makes the same programs, and each runs", () => {
    const made = generate(7, 300, traits);
    assert.deepEqual(made, generate(7, 300, traits));
    assert.notDeepEqual(made, generate(8, 300, traits));
    for (const c of made) {
        const code = source(c.body);
        assert.doesNotThrow(() => assert.ok(run(code).length), code);
    }
    const all = made.map(c => source(c.body)).join("\n");
    for (const part of ["?", "&&", "||", "<<", "~", ".length", "for (", "if (", "self.bump", "self.ready", "let hp"]) assert.ok(all.includes(part), part);
});

test("a host with no order between a read and a call has no expression with both", () => {
    for (const c of generate(3, 300, {})) for (const line of source(c.body).split("\n"))
        assert.ok((line.match(/self\.(bump|ready)\(/g) ?? []).length < 2 || /[{]/.test(line), line);
});

test("lost parentheses and a hidden field are found, and made small", () => {
    for (const broken of [{ flat: true }, { field: n => (["hp", "speed"].includes(n) ? `(typeof ${n} === "undefined" ? self.${n} : ${n})` : "self." + n) }]) {
        const wrong = body => {
            try { return judge({ generated: true }, run(source(body)), run(source(body, broken))); } catch { return null; }
        };
        const bad = generate(11, 200, traits).filter(c => wrong(c.body));
        assert.ok(bad.length > 5, `${bad.length} found`);
        let body = bad[0].body;
        for (let less = body; less;) { less = null; for (const s of smaller(body)) if (wrong(s)) { body = less = s; break; } }
        assert.ok(body.length <= 3, source(body));
    }
});

test("what is judged", () => {
    const [plain, refused, differs, wrong] = readCases("### A\nx\n### B: refused PCS0300\ny\n### C: differs, text.md\nz\n### D: wrong, sharing.ts shares\nw\n", "f.txt");
    assert.equal(plain.source, "x\n");
    assert.equal(judge(plain, ["1"], ["1"]), null);
    assert.match(judge(plain, ["1"], ["2"]), /another answer/);
    assert.match(judge(plain, ["1"], { refused: [{ code: "PCS1", message: "m" }] }), /is refused/);
    assert.match(judge(plain, ["1"], { leak: "bad" }), /purrc/);
    assert.match(judge(plain, [], []), /neither/);
    assert.match(judge(plain, { over: "20 seconds" }, ["1"]), /its own language.*20 seconds/);
    assert.match(judge({ ...plain, mixed: true }, ["1"], { over: "1 GB of memory" }), /the match goes over 1 GB/);
    assert.equal(judge({ ...plain, mixed: true }, { error: "no" }, ["1"]), null);
    assert.equal(judge({ ...plain, mixed: true }, { error: "it ended with 134" }, { over: "20 seconds" }), null);
    assert.equal(judge({ ...plain, mixed: true }, { over: "1 GB of memory" }, { over: "20 seconds" }), null);
    assert.equal(judge({ ...plain, mixed: true }, { error: "no" }, { leak: "PUR0002" }), null);
    assert.equal(judge(refused, ["1"], { refused: [{ code: "PCS0300", message: "" }] }), null);
    assert.match(judge(refused, ["1"], ["1"]), /accepted/);
    assert.equal(judge(differs, ["1"], ["2"]), null);
    assert.match(judge(differs, ["1"], ["1"]), /no longer/);
    assert.equal(wrong.wrong, "sharing.ts shares");
    assert.equal(judge(wrong, ["1"], ["2"]), null);
    assert.equal(judge(wrong, ["1"], { leak: "bad" }), null);
    assert.match(judge(wrong, ["1"], ["1"]), /right now/);
    assert.match(judge(wrong, ["1"], { refused: [{ code: "PCS1", message: "m" }] }), /refused now/);
    // Where two names are one object, a case marked wrong is right, and one marked refused is right or refused
    const [both] = readCases("### E: wrong in both, refs.c\nx\n", "f.txt"), no = { refused: [{ code: "PCS1", message: "m" }] };
    assert.equal(judge(inShared(wrong), ["1"], ["1"]), null);
    assert.match(judge(inShared(wrong), ["1"], ["2"]), /another answer/);
    assert.equal(judge(inShared(both), ["1"], ["2"]), null);
    assert.match(judge(inShared(both), ["1"], ["1"]), /right now/);
    assert.equal(judge(inShared(refused), ["1"], ["1"]), null);
    assert.equal(judge(inShared(refused), ["1"], no), null);
    assert.match(judge(inShared(refused), ["1"], ["2"]), /another answer/);
    assert.match(judge(inShared(refused), { error: "CS1" }, no), /doesn't take it/);
    assert.match(judge(inShared(plain), ["1"], no), /it is refused/);
    assert.throws(() => readCases("### A: maybe\nx", "f.txt"), /f\.txt/);
});

test("a program that takes more and more memory, or never ends, is stopped with what it started", async () => {
    const node = (code, more) => limited(process.execPath, ["-e", code], more);
    const eats = "const all = []; for (;;) all.push(Buffer.alloc(1 << 24, 1));";
    const [right, late, big] = await Promise.all([node("console.log('hi')"), node("console.log('a'); for (;;);", { begins: "a", seconds: 1 }),
        node(`require("node:child_process").spawnSync(process.execPath, ["-e", ${JSON.stringify(eats)}])`)]);
    assert.deepEqual(right, { status: 0, said: "hi\n", over: null });
    assert.equal(late.over, "1 seconds");
    assert.equal(big.over, "1 GB of memory");
});

test("what builds a program may take more memory than the program", async () => {
    // (a process of its own takes it, as a compiler does)
    const takes = `require("node:child_process").spawnSync(process.execPath, ["-e", "const all = []; for (let i = 0; i < 77; i++) all.push(Buffer.alloc(1 << 24, 1)); setTimeout(() => {}, 1000)"]);`; // 1.2 GB
    const node = code => limited(process.execPath, ["-e", code], { begins: "begun" });
    // (...or purr itself, which stays while its game runs)
    const itself = "let all = []; for (let i = 0; i < 77; i++) all.push(Buffer.alloc(1 << 24, 1)); all = null;";
    const [built, alone, ran] = await Promise.all([node(`${takes} console.log("begun");`), node(`${itself} console.log("begun"); setTimeout(() => {}, 1000);`), node(`console.log("begun"); setTimeout(() => { ${takes} }, 500);`)]);
    for (const right of [built, alone]) assert.deepEqual(right, { status: 0, said: "begun\n", over: null });
    assert.equal(ran.over, "1 GB of memory");
});

test("a place whose program throws has no answer, and those after it have theirs", async () => {
    const table = effects({ places: { line: ["Set(#int);", "Stop(#int);", "Go(#int);"], int: [] }, calls: { int: ["Bump(@)"] }, shows: { int: "Show(#int);" }, source: list => list.map(c => c.name).join(" ") });
    const list = table.made(1, 0).map(c => ({ ...c, source: table.source(c.body) }));
    assert.equal(list.length, 3);
    // Each program says two lines, and the second throws after its first
    const run = stops => async some => new Map(some.map(({ name, source }) => {
        const said = [];
        for (const at of source.split(" ")) {
            said.push(`${at} 1`);
            if (stops && at === list[1].name) { said.push("throws Exception"); break; }
            said.push(`${at} 2`);
        }
        return [name, said];
    }));
    const answers = await table.both({ host: run(true), match: run(false) }, list);
    assert.deepEqual(answers.map(c => c.answers), [["1", "2"], [], ["1", "2"]]);
    assert.deepEqual(answers.map(c => judge({ ...c, mixed: true }, c.answers, c.plays)), [null, null, null]);
    assert.equal(judge({ generated: true }, ["1", "throws Exception"], ["1", "2"]), null);
    assert.equal(judge({}, ["1", "throws Exception"], ["1", "2"]), "the match gives another answer");
});

test("a call that is made only for some values of what is beside it is told from one that always is", () => {
    const told = code => sometimes(code, code.indexOf("Next()"));
    for (const code of ["r = map.Has(1) ? map[1] : Next();", "r = a && Next();", "r = f(a || (Next() > 1));", "r = may ?? Next();", "if (a) Next();", "if (a) { b(); Next(); }",
        "if (a) b(); else Next();", "if (a) { b(); } else { Next(); }", "while (Next()) { }", "for (int i = 0; i < Next(); i++) { }", "foreach (var x in list) { if (x != Next()) b(); }",
        "world.Edit<Gate>(e, it) { it.age = a ? f(1, Next()) : 0; }"]) assert.ok(told(code), code);
    for (const code of ["r = f(a ? 1 : 2, Next());", "r = [a && b, Next()];", "r = Next() ? 1 : 2;", "if (Next()) { b(); }", "if (a) b(); Next();", "if (a) { b(); } Next();", "if (a) { b(); } else { c(); } r = Next();",
        "foreach (var x in f(Next())) { b(); }", "r = f(a ?? 1)[Next()];", "world.Edit<Gate>(e, it) { it.age = Next(); }", "int? may = Next();"]) assert.ok(!told(code), code);
});

test("what purrc says of Purr written wrong is the error's own words", () => {
    const said = "gate.gd(7,2): error: PUR0002: Unexpected line. Write it another way, and please report it with the text below.\r\n    7 | \tspeed = absf(speed)\r\n      | \t^\r\n"
        + "      = note: game.purr:35:23: Math has no function 'Abz'\r\n      = note: its Purr: a = Math.Abz(a);\r\ngate.gd(9,1): error: this can't change\r\n   9 | x\r\n";
    assert.equal(purrcSaid(said), "gate.gd(7,2): error: PUR0002: game.purr:35:23: Math has no function 'Abz' | its Purr: a = Math.Abz(a);\ngate.gd(9,1): error: this can't change\n   9 | x\n");
});
