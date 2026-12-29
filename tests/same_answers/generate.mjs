// Small programs with no language: trees of statements and expressions that every front end's language can say, made
// from a seed. A language's writer (hosts/<host>.mjs) makes each its own source, with the parentheses its grammar asks
// for and no more, so what a front end does with precedence is in the test.
//
// What a program is made of, and why each is here:
//   - operators side by side without parentheses, of every pair of kinds, and a choice or a comparison as an operand
//   - locals and parameters named as fields are, beside the field itself
//   - calls that change a field, among the reads of it
//   - an index kept in a local and changed after
//   - conditions that call, so that what is run, and how many times, is seen
//
// Where languages differ by design, a program stays off it:
//   - An int that leaves 32 bits: Purr's wraps, GDScript's has 64 and JavaScript's none. Every expression has a bound
//     (`most`), and one past 2^30 is not made for a host whose ints don't wrap (`wraps`)
//   - A float that isn't exact in 32 bits: every float is a whole number of eighths with a small bound
//   - Division by zero: a divisor is a literal
//   - The order of a read and a call that changes what is read: only a host that says so (`ordered`) has both in one
//     expression. C++ has no order between them, and Godot reads some members late
const LIMIT = 2 ** 30;

export function randomOf(seed) {
    let state = seed >>> 0 || 1;
    return n => {
        state ^= state << 13;
        state ^= state >>> 17;
        state ^= state << 5;
        return (state >>> 0) % n;
    };
}

// The fields every program has, with what they start as. `most` is the bound of the value a field ever has.
export const FIELDS = [
    { name: "hp", type: "int", value: 7, most: 1000 },
    { name: "speed", type: "int", value: -3, most: 1000 },
    { name: "calls", type: "int", value: 0, most: 1000 },
    { name: "size", type: "float", value: 2.5, most: 64 },
    { name: "armed", type: "bool", value: true },
    { name: "title", type: "text", value: "ab" },
    { name: "items", type: "ints", value: [4, 9, -2, 30], most: 1000 },
];

export function generate(seed, count, host) {
    const cases = [];
    for (let i = 0; i < count; i++) {
        // A program's own seed, so that one can be made again without those before it
        const at = (Math.imul(seed, 0x9E3779B1) ^ Math.imul(i + 1, 0x85EBCA6B)) >>> 0;
        cases.push({ name: "G" + i, seed: at, body: program(randomOf(at), host) });
    }
    return cases;
}

function program(pick, host) {
    const locals = [];
    const one = list => list[pick(list.length)];
    const wraps = host.wraps === true;
    let changed = false; // The expression being made has a call that changes a field
    let reads = false;   // ...or reads one

    const literal = value => ({ k: "int", value, type: "int", most: Math.abs(value) });
    const fits = node => (wraps || node.most <= LIMIT ? node : null);
    const mayCall = () => host.ordered || (!changed && !reads);
    const mayRead = () => host.ordered || !changed;
    const field = name => {
        reads = true;
        const f = FIELDS.find(f => f.name === name);
        return { k: "field", name, type: f.type, most: f.most };
    };
    const local = type => {
        const some = locals.filter(l => l.type === type);
        if (!some.length) return null;
        const l = one(some);
        return { k: "local", name: l.name, type, most: l.most };
    };

    const varies = node => ["field", "local", "index", "call"].includes(node.k) || [node.test, node.a, node.b].some(n => n && varies(n));

    function int(depth) {
        if (depth <= 0) {
            const which = pick(6);
            if (which < 2) return local("int") ?? literal(1 + pick(20));
            if (which < 4 && mayRead()) return field(one(["hp", "speed"]));
            return literal(1 + pick(20));
        }
        for (;;) {
            const which = pick(13);
            if (which < 6) {
                const op = one(["+", "-", "*", "+", "-", "&", "|", "^"]);
                const a = int(depth - 1), b = int(depth - 1 - pick(2));
                // The bits of a number up to m are under the next power of two
                const bits = 2 ** Math.ceil(Math.log2(Math.max(a.most, b.most) + 1));
                const node = { k: "binary", op, a, b, type: "int",
                    most: op === "*" ? a.most * b.most : op === "+" || op === "-" ? a.most + b.most : bits };
                if (fits(node)) return node;
            } else if (which === 6) {
                const a = int(depth - 1);
                return { k: "binary", op: one(["/", "%"]), a, b: literal(1 + pick(9)), type: "int", most: a.most };
            } else if (which === 7) {
                const a = int(depth - 1), by = pick(6), op = one(["<<", ">>"]);
                const node = { k: "binary", op, a, b: literal(by), type: "int", most: op === "<<" ? a.most * 2 ** by : a.most };
                // GDScript refuses a shift of a number below 0 that it knows as it reads the script
                if (!host.shifts || !fits(node) || (host.shifts === "varying" && !varies(a))) continue;
                return node;
            } else if (which === 8) {
                const a = int(depth - 1);
                return { k: "unary", op: one(["-", "-", "~"]), a, type: "int", most: a.most + 1 };
            } else if (which === 9) {
                const test = bool(depth - 1), a = int(depth - 1), b = int(depth - 1);
                return { k: "choice", test, a, b, type: "int", most: Math.max(a.most, b.most) };
            } else if (which === 10 && mayCall()) {
                changed = true;
                return { k: "call", name: "bump", args: [literal(1 + pick(5))], type: "int", most: 1000 };
            } else if (which === 11) {
                const a = int(depth - 1), b = int(depth - 1);
                const node = { k: "call", name: "mix", args: [a, b], type: "int", most: a.most * 10 + b.most };
                if (fits(node)) return node;
            } else if (which === 12 && mayRead()) {
                reads = true;
                return { k: "index", list: "items", at: literal(pick(4)), type: "int", most: 1000 };
            }
        }
    }

    // Eighths under 2^20, which 24 bits hold
    function float(depth) {
        if (depth <= 0) {
            if (pick(2) && mayRead()) return field("size");
            const value = (1 + pick(40)) / 8;
            return { k: "float", value, type: "float", most: value, parts: 8 };
        }
        for (;;) {
            const a = float(depth - 1), b = float(depth - 1 - pick(2));
            const which = pick(5);
            if (which === 4) return { k: "choice", test: bool(depth - 1), a, b, type: "float", most: Math.max(a.most, b.most), parts: Math.max(a.parts ?? 8, b.parts ?? 8) };
            const op = one(["+", "-", "*", "-"]);
            const parts = op === "*" ? (a.parts ?? 8) * (b.parts ?? 8) : Math.max(a.parts ?? 8, b.parts ?? 8);
            const most = op === "*" ? a.most * b.most : a.most + b.most;
            if (most * parts < 2 ** 23) return { k: "binary", op, a, b, type: "float", most, parts };
        }
    }

    function bool(depth) {
        if (depth <= 0) {
            const which = pick(4);
            if (which === 0 && mayRead()) return field("armed");
            if (which === 1) { const l = local("bool"); if (l) return l; }
            return { k: "bool", value: pick(2) === 1, type: "bool" };
        }
        const which = pick(9);
        if (which < 4) {
            const of = pick(5) ? int : float;
            const a = of(depth - 1), b = of(depth - 1 - pick(2));
            return { k: "binary", op: one(["<", ">", "<=", ">=", "==", "!="]), a, b, type: "bool" };
        }
        if (which < 7) return { k: "binary", op: one(["&&", "||"]), a: bool(depth - 1), b: bool(depth - 1 - pick(2)), type: "bool" };
        if (which === 7 && mayCall()) {
            changed = true;
            return { k: "call", name: "ready", args: [int(0)], type: "bool" };
        }
        return { k: "unary", op: "!", a: bool(depth - 1), type: "bool" };
    }

    const of = { int, float, bool };
    // A whole expression, which knows of no other's calls
    const make = (type, depth) => {
        changed = reads = false;
        return of[type](depth);
    };

    const lines = [];
    // A local with a field's name, which hides it where the language lets a member be named bare
    const hiding = one([null, "hp", "speed"]);
    if (hiding && host.hides !== false) {
        const e = make("int", 1);
        lines.push({ k: "local", name: hiding, type: "int", value: small(e), hides: true });
        locals.push({ name: hiding, type: "int", most: 1000 });
    }
    let kept = 0, said = 0;
    const say = value => lines.push({ k: "say", name: "a" + said++, value });
    // What goes into a field or is worked with again is held under 1000
    function small(e) {
        return e.most <= 1000 && !wraps ? e : { k: "binary", op: "%", a: e, b: literal(997), type: "int", most: 997 };
    }
    for (let n = 3 + pick(4); n > 0; n--) {
        const which = pick(10);
        if (which < 3) {
            const type = one(["int", "int", "float", "bool"]);
            say(make(type, 1 + pick(3)));
        } else if (which === 3) {
            const name = "k" + kept++, value = small(make("int", 1 + pick(2)));
            lines.push({ k: "local", name, type: "int", value });
            locals.push({ name, type: "int", most: 1000 });
        } else if (which === 4) {
            const name = one(["hp", "speed"]);
            lines.push({ k: "set", name, op: "=", value: small(make("int", 1 + pick(2))) });
        } else if (which === 5) {
            // hp += e, held under its bound by the line after
            const name = one(["hp", "speed"]);
            lines.push({ k: "set", name, op: one(["+=", "-="]), value: small(make("int", 1)) });
            changed = reads = false;
            lines.push({ k: "set", name, op: "=", value: { k: "binary", op: "%", a: field(name), b: literal(97), type: "int", most: 97 } });
        } else if (which === 6) {
            // An index read, then changed: the item is the one it was
            const at = "at" + kept++, item = "item" + kept++;
            lines.push({ k: "local", name: at, type: "int", value: literal(pick(3)), changes: true });
            lines.push({ k: "local", name: item, type: "int", value: { k: "index", list: "items", at: { k: "local", name: at, type: "int", most: 3 }, type: "int", most: 1000 } });
            lines.push({ k: "step", name: at });
            lines.push({ k: "put", list: "items", at: { k: "local", name: at, type: "int", most: 3 }, value: small(make("int", 1)) });
            say({ k: "local", name: item, type: "int", most: 1000 });
            say({ k: "index", list: "items", at: { k: "local", name: at, type: "int", most: 3 }, type: "int", most: 1000 });
            locals.push({ name: item, type: "int", most: 1000 });
        } else if (which === 7) {
            const inner = small(make("int", 1)), name = one(["hp", "speed"]);
            lines.push({ k: "if", test: make("bool", 1 + pick(2)), then: [{ k: "set", name, op: "=", value: inner }],
                other: pick(2) ? [{ k: "set", name, op: "=", value: literal(1 + pick(9)) }] : null });
        } else if (which === 8) {
            const sum = "sum" + kept++, turns = 1 + pick(4);
            lines.push({ k: "local", name: sum, type: "int", value: literal(1), changes: true });
            const each = "n" + kept++;
            locals.push({ name: each, type: "int", most: 4 });
            const e = small(make("int", 1));
            locals.pop();
            lines.push({ k: "count", name: each, turns, body: [{ k: "add", name: sum, value: e }] });
            say({ k: "local", name: sum, type: "int", most: 5000 });
        } else {
            // Text: what is joined, and a method of what is joined
            changed = reads = false;
            const joined = { k: "join", a: field("title"), b: { k: "text", value: one(["cd", "x", "ab"]), type: "text" }, type: "text" };
            say(pick(2) ? joined : { k: "textLength", a: joined, type: "int", most: 100 });
        }
    }
    // What every call and write left behind
    for (const name of ["hp", "speed", "calls"]) {
        changed = reads = false;
        say(field(name));
    }
    say({ k: "index", list: "items", at: literal(pick(4)), type: "int", most: 1000 });
    return lines;
}

// The same program with less in it, to find the least that still goes wrong: one line left out, or an expression
// replaced by a part of it that has its type.
export function* smaller(body) {
    for (let i = 0; i < body.length; i++) {
        const line = body[i];
        const makes = line.k === "local" ? line.name : null;
        const rest = [...body.slice(0, i), ...body.slice(i + 1)];
        if (!makes || !names(rest).has(makes)) yield rest;
    }
    for (let i = 0; i < body.length; i++)
        for (const line of lessOf(body[i])) yield [...body.slice(0, i), line, ...body.slice(i + 1)];
}

function names(node, found = new Set()) {
    if (Array.isArray(node)) for (const n of node) names(n, found);
    else if (node && typeof node === "object") {
        if (["local", "step", "add"].includes(node.k) && !("type" in node && "value" in node && node.k === "local")) found.add(node.name);
        for (const v of Object.values(node)) if (v && typeof v === "object") names(v, found);
    }
    return found;
}

function* lessOf(node) {
    for (const [key, part] of Object.entries(node)) {
        if (Array.isArray(part)) {
            for (let i = 0; i < part.length; i++)
                if (part[i] && typeof part[i] === "object")
                    for (const less of lessOf(part[i])) yield { ...node, [key]: [...part.slice(0, i), less, ...part.slice(i + 1)] };
        } else if (part && typeof part === "object") {
            for (const less of partsOf(part)) yield { ...node, [key]: less };
            for (const less of lessOf(part)) yield { ...node, [key]: less };
        }
    }
}

function* partsOf(e) {
    for (const key of ["a", "b"]) if (e[key]?.type === e.type) yield e[key];
    if (e.k === "call") for (const arg of e.args) if (arg.type === e.type) yield arg;
}

// What a language's writer is made with: `write(node, least)` gives a node's text, in parentheses where the node binds
// looser than `least`. A language gives its operators' strength, highest first bound:
//   table.binary: { "*": 12, ... } and table.right: the operators whose right side may be as loose as themselves
//   table.unary, table.choice: a prefix operator's and a ?:'s
//   leaf(node, write): the text of what has no operator (a name, a call), or null for the common ones
export function writer(table) {
    const write = (node, least = 0) => {
        let text, strength = 100;
        if (node.k === "binary") {
            strength = table.binary[node.op];
            const loose = table.right?.includes(node.op);
            text = write(node.a, strength + (loose ? 1 : 0)) + " " + (table.said?.[node.op] ?? node.op) + " "
                + write(node.b, strength + (loose ? 0 : 1));
        } else if (node.k === "unary") {
            strength = node.op === "!" && table.not !== undefined ? table.not : table.unary;
            const inner = write(node.a, strength);
            const said = table.said?.[node.op] ?? node.op;
            // - -x: a space, as every one of the languages asks for but GDScript, which takes it too
            text = said + (inner.startsWith(said) && !/\w$/.test(said) ? " " : "") + inner;
        } else if (node.k === "choice") {
            strength = table.choice;
            text = table.choose(write(node.test, strength + 1), write(node.a, strength + 1), write(node.b, strength));
        } else {
            text = table.leaf(node, write);
            if (Array.isArray(text)) [text, strength] = text; // (a leaf that has an operator: text joined with +)
        }
        return strength < least ? "(" + text + ")" : text;
    };
    return write;
}
