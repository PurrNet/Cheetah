// Generate complete expressions and their independent, signed 32-bit subexpressions.
// Usage: node compiler/tests/differential.mjs out seed [purr|unity|godot-csharp] [--repro expression sample]
import { mkdirSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { lowerProbe, verifyHost } from "./differential_csharp.mjs";

const [, , out, seedText = "104729", host = "purr", mode, expression, sample] = process.argv;
if (!["purr", "unity", "godot-csharp"].includes(host)) throw Error("expected purr, unity or godot-csharp");
const seed = Number(seedText);
if (!Number.isInteger(seed) || seed < 1 || seed > 0xffffffff) throw Error("expected nonzero uint32 seed");
let state = seed;
function pick(n) {
    state ^= state << 13;
    state ^= state >>> 17;
    state ^= state << 5;
    return (state >>> 0) % n;
}

// BigInt arithmetic is exact. Narrow after each operation, including MIN / -1.
// Purr defines division and remainder by zero as zero.
const i32 = n => BigInt.asIntN(32, n);
const ops = [
    ["+", (a, b) => a + b], ["-", (a, b) => a - b], ["*", (a, b) => a * b],
    ["/", (a, b) => b ? a / b : 0n], ["%", (a, b) => b ? a % b : 0n],
    ["^", (a, b) => a ^ b], ["&", (a, b) => a & b], ["|", (a, b) => a | b],
    [">>", (a, b) => a >> (b & 31n)], ["<<", (a, b) => a << (b & 31n)],
];
const x = { text: "x", eval: a => a, size: 0 };
const y = { text: "y", eval: (_, b) => b, size: 0 };
const cases = new Map();
function record(node) {
    cases.set(node.text, node);
    return node;
}
function binary(a, b, [op, fn]) {
    return record({ text: "(" + a.text + " " + op + " " + b.text + ")", size: 1 + a.size + b.size,
        eval: (u, v) => i32(fn(a.eval(u, v), b.eval(u, v))) });
}
function tree(depth) {
    if (!depth) return pick(2) ? x : y;
    const a = tree(depth - 1);
    const literal = BigInt(1 + pick(0x7ffffffe));
    const b = pick(3) ? tree(pick(depth)) : { text: String(literal), eval: () => literal, size: 0 };
    if (depth > 1 && !pick(5)) {
        return record({ text: "(x < y ? " + a.text + " : " + b.text + ")", size: 1 + a.size + b.size,
            eval: (u, v) => u < v ? a.eval(u, v) : b.eval(u, v) });
    }
    return binary(a, b, ops[pick(ops.length)]);
}
for (const op of ops) binary(x, y, op);
while (cases.size < 256) tree(3 + pick(4));

// Round after every operation. Use bits so signed zero and single-precision ties are observable.
const bits = new DataView(new ArrayBuffer(4));
for (const [op, fn] of host === "purr" ? ops.slice(0, 3) : []) {
    record({ text: "Math.AsInt(float(x) " + op + " float(y))", size: 1,
        eval: (a, b) => {
            bits.setFloat32(0, fn(Math.fround(Number(a)), Math.fround(Number(b))));
            return bits.getInt32(0);
        } });
}

// Loop-carried values exercise mutation, branches, masked shifts and call lowering together.
for (let n = 0; n < 8; n++) {
    const count = 2 + pick(7), k = 1 + pick(0x7ffffffe);
    const name = "Fold" + n;
    record({ text: name + "(x, y)", size: 10,
        helper: "int " + name + "(int x, int y) {\n" +
            "    mut int value = x;\n" +
            "    for (var i = 0; i < " + count + "; i++) {\n" +
            "        if ((value & 1) == 0) value += y << i;\n" +
            "        else value = (value * " + k + ") ^ (y >> i);\n" +
            "    }\n    return value;\n}",
        eval: (a, b) => {
            for (let i = 0n; i < count; i++) {
                a = i32((a & 1n) === 0n ? a + (b << i) : (a * BigInt(k)) ^ (b >> i));
            }
            return a;
        } });
}
const expressions = [...cases.values()].sort((a, b) => a.size - b.size);
const edges = [0, -1, 1, 2, -2, 31, 32, 33, -31, -32, -33, -2147483648, 2147483647, 16777215, 16777217, -16777217];
const inputs = edges.flatMap(a => edges.map(b => [a, b]));
while (inputs.length < 8192) inputs.push([pick(2 ** 32) | 0, pick(2 ** 32) | 0]);

mkdirSync(out, { recursive: true });
if (mode === "--repro") {
    const expr = expressions[expression], pair = inputs[sample];
    if (!expr || !pair) throw Error("expected a valid expression and sample number");
    const [a, b] = pair;
    const expected = expr.eval(BigInt(a), BigInt(b));
    const literal = n => n === -2147483648 ? "0x80000000" : n;
    const body = [
        "// seed " + seed + ", expression " + expression + ", sample " + sample,
        "singleton Probe { int a = " + literal(a) + "; int b = " + literal(b) + "; }", "scene Main { }", expr.helper,
        "system Evaluate(Probe probe, Time time) {", "    if (time.tick != 1) return;",
        /\bx\b/.test(expr.text) && "    int x = probe.a;",
        /\by\b/.test(expr.text) && "    int y = probe.b;",
        "    int result = " + expr.text + ";",
        '    Debug.Log($"expected ' + expected + ', got {result}");', "}",
    ];
    const purr = host === "purr" ? body.filter(Boolean).join("\n") :
        lowerProbe(resolve(out), host, [expr], pair) +
        '\nsystem Report(Probe probe, Time time) { if (time.tick == 2) Debug.Log($"expected ' +
        expected + ', got {probe.results[0]}"); }';
    writeFileSync(join(out, "probe.purr"), purr + "\n");
} else {
    if (mode) throw Error("expected --repro expression sample");
    const lines = [
        "singleton Probe { int a; int b; int[" + expressions.length + "] results; }", "scene Main { }",
        ...expressions.map(e => e.helper).filter(Boolean),
        "system Evaluate(mut Probe probe) {", "    int x = probe.a;", "    int y = probe.b;",
        ...expressions.map((expr, i) => "    probe.results[" + i + "] = " + expr.text + ";"), "}",
    ];
    // Keep multi-million-value data out of the C translation unit. Each little-endian row
    // starts with its actual input pair, independent of the runtime's PRNG.
    const data = Buffer.alloc((3 + inputs.length * (expressions.length + 2)) * 4);
    let at = 0;
    for (const word of [seed, expressions.length, inputs.length]) at = data.writeUInt32LE(word, at);
    for (const [a, b] of inputs) {
        at = data.writeInt32LE(a, at);
        at = data.writeInt32LE(b, at);
        const u = BigInt(a), v = BigInt(b);
        for (const expr of expressions) at = data.writeInt32LE(Number(expr.eval(u, v)), at);
    }
    const purr = host === "purr" ? lines.join("\n") : lowerProbe(resolve(out), host, expressions);
    writeFileSync(join(out, "probe.purr"), purr + "\n");
    writeFileSync(join(out, "oracle.bin"), data);
    if (host !== "purr") verifyHost(resolve(out), expressions);
    writeFileSync(join(out, "oracle.inc"), '#define PROBE_HOST "' + host + '"\n#define PROBE_SEED ' + seed +
        "u\n#define PROBE_SAMPLES " + inputs.length + "u\n");
}
