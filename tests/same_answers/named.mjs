// Programs that hand objects about by name, for the languages where a variable, a list and a field may all have one and the
// same object: one is named, changed and read by each of its names, moved from a list to another, taken out and put back.
// The match keeps values, so a front end has to say the same as the language, or refuse the line. Most of the programs put
// an object where no match can follow, and are refused: what is asked here is that none answers wrong in silence.
//
// Half of them have one of the usual ways to move objects from a list to others in them (`moving`): picked by a filter, by a
// loop or one by one, and then taken out of the first. A line of it is left out, doubled or added in half of those, which is
// what makes one object two in the match.
//
// A program is { cls, methods, go }: statements as trees, which `writers.<language>` writes. Most are a few lines, as in a
// long one some other change hides what one of them missed. Each is run once here, strictly (nothing past a list's end,
// no key that isn't there, no loop without an end), and left out where that stops: languages differ in what they do then.
import { randomOf } from "./generate.mjs";

const LISTS = ["bag", "chest"];

function program(pick) {
    const one = list => list[pick(list.length)];
    const chance = percent => pick(100) < percent;
    let names = 0, ids = 10;
    const tight = chance(50); // (All of it about the same few objects)
    const name = start => start + ++names;
    const fresh = () => ({ k: "new", id: ++ids, count: 1 + pick(9) });

    // What names an object, where `at` says what the code has
    function place(at, deep = true) {
        const which = pick(100);
        if (which < (tight ? 60 : 45) && at.slots.length) return { k: "local", name: one(at.slots) };
        if (tight && which < 92) return which < 82 ? { k: "at", list: list(at), i: pick(2) } : { k: "find", list: list(at), id: 1 + pick(2) };
        if (which < 75) return { k: "at", list: list(at), i: chance(80) ? pick(2) : chance(60) ? "n" : "last" };
        if (which < 82) return { k: "find", list: list(at), id: 1 + pick(4) };
        if (which < 91) return { k: "get", key: 1 + pick(2) };
        return deep ? { k: "held" } : place(at);
    }
    // ...and what names the gem that each has
    const gem = at => (at.gems.length && chance(40) ? { k: "local", name: one(at.gems) } : { k: "part", of: place(at) });
    const list = at => (at.lists.length && chance(35) ? one(at.lists) : chance(tight ? 95 : 70) ? "bag" : "chest");
    const change = at => ({ k: chance(75) ? "change" : chance(60) ? "tag" : "hit", of: place(at), by: 1 + pick(9) });

    function statements(outer, depth) {
        const at = { ...outer, slots: [...outer.slots], lists: [...outer.lists], gems: [...outer.gems], lets: [...outer.lets] }, out = [];
        const add = s => out.push(s);
        for (let left = (depth ? 1 : 2) + pick(depth ? 2 : tight ? 6 : 4); left > 0; left--) {
            const which = pick(100);
            if (which < 20) {
                const v = name("s"), which = pick(10);
                if (which < 2) add({ k: "name", v, of: gem(at) });
                else if (which < 4 && at.lets.length) add({ k: "rename", v: one(at.lets), of: place(at) });
                else add({ k: which < 5 ? "let" : "name", v, of: place(at) });
                const { k } = out[out.length - 1];
                if (which < 2) out[out.length - 1].gem = true;
                if (k !== "rename") (which < 2 ? at.gems : at.slots).push(v);
                if (k === "let") at.lets.push(v);
                if (chance(50)) left++;
            } else if (which < 36) add(change(at));
            else if (which < 40) add(chance(70) ? { k: "cut", of: gem(at), by: 1 + pick(9) } : { k: "mount", on: place(at), of: chance(40) ? { k: "gem", v: 1 + pick(9) } : gem(at) });
            else if (which < 50) add({ k: "say", of: place(at) });
            else if (which < 70) add(one([
                () => ({ k: "push", list: list(at), of: chance(45) ? fresh() : place(at) }),
                () => ({ k: "remove", list: list(at), i: pick(2) }),
                () => ({ k: "insert", list: list(at), i: 0, of: chance(60) ? fresh() : place(at) }),
                () => ({ k: "set", list: list(at), i: pick(2), of: chance(50) ? fresh() : place(at) }),
                () => ({ k: "swap", list: list(at), i: 0, j: 1, v: name("t") }),
                () => ({ k: "clear", list: one(LISTS), whole: chance(60) }),
                () => ({ k: "keep", list: one(LISTS), than: 3 + pick(5) }),
                () => ({ k: "hold", of: chance(30) ? fresh() : place(at, false) }),
                () => ({ k: "put", key: 1 + pick(3), of: chance(40) ? fresh() : place(at) }),
                () => ({ k: "drop", key: 1 + pick(2) }),
                () => ({ k: "give", to: "chest", from: "bag", how: one(["whole", "copy", "filter"]), than: 3 + pick(5) }),
                () => ({ k: "n", value: pick(2) }),
            ])());
            else if (which < 75) {
                const v = name("s");
                add({ k: "pop", v, list: list(at), first: chance(50) });
                at.slots.push(v);
            } else if (which < 80) {
                const v = name("l"), how = one(["name", "copy", "filter", "sorted"]);
                add({ k: "list", v, from: list(at), how, than: 3 + pick(5) });
                at.lists.push(v);
            } else if (which < 86 && at.calls.length) {
                const m = one(at.calls);
                add({ k: "call", name: m.name, given: m.takes ? place(at) : null });
            } else if (depth < 2) {
                const v = name("e"), inside = { ...at, slots: [...at.slots, v] };
                add(one([
                    () => ({ k: "each", v, list: list(at), body: statements(inside, depth + 1) }),
                    () => ({ k: "values", v, body: statements(inside, depth + 1) }),
                    () => ({ k: "seek", v, list: list(at), id: 1 + pick(4), body: statements(inside, depth + 1) }),
                    () => ({ k: "if", of: place(at), than: 2 + pick(6), body: statements(at, depth + 1), other: chance(40) ? statements(at, depth + 1) : null }),
                    () => ({ k: "count", i: name("i"), turns: 2, body: statements(at, depth + 1) }),
                ])());
            }
        }
        return out;
    }

    /** The lines that move objects out of a list, right or one line off. */
    function moving() {
        const from = one(LISTS), other = from === "bag" ? "chest" : "bag", than = 3 + pick(4), e = name("e"), l = name("l"), rest = name("l"), i = name("i");
        const self = { k: "local", name: e }, at = i => ({ k: "at", list: from, i }), push = (list, of) => ({ k: "push", list, of });
        const maybe = (percent, ...s) => (chance(percent) ? s : []), changed = of => maybe(40, { k: chance(70) ? "change" : "tag", of, by: 1 + pick(9) });
        const empty = () => ({ k: "clear", list: from, whole: chance(50) }), take = of => ({ k: "take", list: from, of, i: name("i"), asks: chance(30) });
        const apart = (yes, no) => (chance(30) ? [{ k: "if", of: self, than, body: [push(yes, self), { k: "next" }], other: null }, push(no, self)]
            : [{ k: "if", of: self, than, body: [push(yes, self)], other: chance(85) ? [push(no, self)] : null }]);
        const only = (list, not = false) => ({ k: "if", of: self, than, not, body: [push(list, self)], other: null }), each = (...body) => ({ k: "each", v: e, list: from, body });
        const out = one([
            () => { const i = pick(2); return [push(other, at(i)), { k: "remove", list: from, i }]; },
            () => [each(only(other)), ...chance(50) ? [each(only(from === "bag" ? other : "chest", true))] : [{ k: "fresh", v: l }, each(only(l, true)), empty(), { k: "give", to: from, from: l, how: "whole" }]],
            () => [each(only(other), only(other, true)), empty()],
            () => [{ k: "fresh", v: l }, each(...changed(self), chance(60) ? only(l) : push(l, self)), ...chance(50) ? [each(only(l, true))] : [], { k: "give", to: from, from: l, how: "whole" }],
            () => [{ k: "fresh", v: l }, push(l, at(1)), push(l, at(pick(2))), { k: "give", to: from, from: l, how: "whole" }],
            () => [{ k: "make", list: from, of: [at(1), at(pick(2))] }],
            () => { const i = pick(2); return [{ k: "name", v: l, of: at(i) }, ...changed({ k: "local", name: l }), { k: "remove", list: from, i }, push(other, { k: "local", name: l })]; },
            () => [push(other, at(0)), chance(50) ? push(other, at(1)) : { k: "hold", of: at(1) }, empty()],
            () => [{ k: "make", list: other, of: [at(0), at(pick(2))] }, empty()],
            () => [{ k: "make", v: l, of: [at(0), at(1)] }, empty(), ...changed({ k: "at", list: l, i: 0 }), { k: "give", to: other, from: l, how: "whole" }],
            () => [{ k: "each", v: e, list: from, body: [...changed(self), push(other, self)] }, empty()],
            () => [{ k: "count", i, over: from, body: [...changed(at(i)), push(other, at(i))] }, empty()],
            () => [{ k: "fresh", v: l }, { k: "each", v: e, list: from, body: [...changed(self), ...apart(l, other)] }, { k: "give", to: from, from: l, how: "whole" }],
            () => [{ k: "fresh", v: l }, { k: "fresh", v: rest }, { k: "each", v: e, list: from, body: [...changed(self), ...apart(l, rest)] }, { k: "give", to: from, from: l, how: "whole" }, { k: "give", to: other, from: rest, how: "whole" }],
            () => [{ k: "list", v: l, from, how: "filter", than }, { k: "keep", list: from, than, not: true }, ...changed({ k: "at", list: l, i: 0 }),
                ...chance(50) ? [{ k: "each", v: e, list: l, body: [...changed(self), push(chance(80) ? other : from, self)] }] : maybe(70, { k: "give", to: other, from: l, how: "whole" })],
            () => [{ k: "give", to: other, from, how: "filter", than }, { k: "keep", list: from, than, not: true }],
            () => [{ k: "give", to: other, from, how: "filter", than }, { k: "list", v: l, from, how: "filter", than, not: true }, empty(), { k: "give", to: from, from: l, how: "whole" }],
            () => { const it = { k: "local", name: l }; return [{ k: "name", v: l, of: at(pick(2)) }, ...changed(it), take(it), ...changed(it), push(other, it)]; },
            () => { const it = { k: "local", name: l }; return [{ k: "name", v: l, of: at(pick(2)) }, ...changed(it), { k: "if", of: it, than, body: [take(it), ...changed(it), push(other, it)], other: chance(40) ? changed(it) : null }]; },
            () => [{ k: "each", v: e, list: from, copy: true, body: [...changed(self), { k: "if", of: self, than, not: chance(50), body: [take(self), ...changed(self), ...maybe(60, push(other, self))], other: chance(20) ? changed(self) : null }] }],
            () => [{ k: "each", v: e, list: from, body: [...changed(self), { k: "if", of: self, than, not: chance(50), body: [...chance(50) ? [take(self), ...changed(self), push(other, self)] : [push(other, self), take(self)], { k: "stop" }], other: null }] }],
            () => [{ k: "list", v: l, from, how: "copy" }, empty(), ...changed({ k: "at", list: l, i: 0 }), { k: "give", to: other, from: l, how: "whole" }],
        ])();
        if (chance(30)) out.splice(1 + pick(out.length), 0, one([{ k: "n", value: pick(2) }, { k: "say", of: { k: "held" } }, { k: "tag", of: { k: "held" }, by: 2 }]));
        const had = out.filter(s => s.v && s.k !== "name" && !s.body);
        if (had.length && chance(30)) out.push({ k: chance(60) ? "say" : "change", of: { k: "at", list: one(had).v, i: pick(2) }, by: 5 });
        if (chance(50)) {
            const loop = out.find(s => s.body), into = loop && chance(50) ? loop.body : out, at = pick(into.length), which = pick(4);
            if (which === 0 && (!into[at].v || into[at].body)) into.splice(at, 1);
            else if (which === 1 && (!into[at].v || into[at].body)) into.splice(at, 0, into[at]);
            else into.splice(at + 1, 0, ...some(into !== out && loop.k === "each" ? [e] : []));
        }
        return out;
    }
    const some = slots => statements({ slots, lists: [], gems: [], lets: [], calls: [] }, 2).slice(0, 1);

    const methods = [];
    for (let i = pick(3); i > 0; i--) {
        const takes = chance(50);
        methods.push({ name: "m" + i, takes, body: statements({ slots: takes ? ["given"] : [], lists: [], gems: [], lets: [], calls: [...methods] }, 1) });
    }
    const go = statements({ slots: [], lists: [], gems: [], lets: [], calls: methods }, 0);
    if (chance(50)) go.splice(pick(2), 0, ...moving());
    return { cls: chance(40), methods, go };
}

/** The programs with one statement less, or with a block's own in its place. */
export function smaller(body, loops = "live") {
    const less = list => list.flatMap((s, i) => {
        const instead = (...by) => [...list.slice(0, i), ...by, ...list.slice(i + 1)];
        return [instead(), ...(s.body ? [instead(...s.body), ...less(s.body).map(b => instead({ ...s, body: b }))] : []),
            ...(s.other ? [instead({ ...s, other: null }), ...less(s.other).map(o => instead({ ...s, other: o }))] : [])];
    });
    return [...less(body.go).map(go => ({ ...body, go })),
        ...body.methods.flatMap((m, i) => less(m.body).map(b => ({ ...body, methods: body.methods.map((o, k) => (k === i ? { ...m, body: b } : o)) }))),
        ...body.methods.map((_, i) => ({ ...body, methods: body.methods.filter((o, k) => k !== i) }))].filter(b => runs(b, loops));
}

/** `without`: statements, places and ways to make a list (`k`, `how`) that a language has none of. */
export function named(seed, count, { without = [], loops = "live" } = {}) {
    const made = [], has = body => without.some(what => JSON.stringify(body).includes(`":"${what}"`));
    for (let i = 0; made.length < count; i++) {
        const at = (Math.imul(seed, 0x9E3779B1) ^ Math.imul(i + 1, 0x85EBCA6B)) >>> 0, body = program(randomOf(at));
        if (!has(body) && runs(body, loops)) made.push({ name: "N" + made.length, seed: at, body });
    }
    return made;
}

/**
 * Whether it runs to its end with nothing missing on the way. `loops`: "live", over what a list or a Map has by then; "fixed", which
 * stop where that changes, as C#'s do; "listed", over the list of what a Map had at first, and as many times as a list was long
 * then, as GDScript's do.
 */
function runs(body, loops) {
    try {
        new Function("loops", typescript(body, true) + "\nnew It().run();")(loops);
        return true;
    } catch (e) {
        if (e instanceof SyntaxError && !/already been declared/.test(e.message)) throw e;
        return false;
    }
}

const START = [["bag", 1, 5], ["bag", 2, 3], ["bag", 3, 8], ["chest", 4, 6], ["chest", 5, 2]];

const STRICT = `let turns = 0;
const need = e => { if (e === undefined) throw Error(); return e; }, turn = () => { if (++turns > 200) throw Error(); };
const touches = new Map(), touch = of => touches.set(of, (touches.get(of) ?? 0) + 1);
function* over(of, all = of) {
    const had = [...of], before = touches.get(of);
    for (const one of loops === "listed" && all !== of ? [...all] : all) {
        yield one;
        const has = [...of];
        if (loops === "fixed" && (touches.get(of) !== before || has.length !== had.length || has.some((e, i) => Array.isArray(e) ? e[0] !== had[i][0] : e !== had[i]))) throw Error();
    }
}
`;

/** `plain`: as JavaScript, which stops at what isn't there. */
export function typescript({ cls, methods, go }, plain = false) {
    const t = type => (plain ? "" : `: ${type}`), sure = plain ? e => `need(${e})` : e => `${e}!`;
    const on = list => (LISTS.includes(list) ? "this." + list : list);
    const place = p => {
        switch (p.k) {
        case "local": return p.name;
        case "at": return sure(`${on(p.list)}[${p.i === "n" ? "this.n" : p.i === "last" ? `${on(p.list)}.length - 1` : p.i}]`);
        case "find": return sure(`${on(p.list)}.find(x => x.id === ${p.id})`);
        case "get": return sure(`this.byId.get(${p.key})`);
        case "held": return "this.held";
        case "part": return `${place(p.of)}.gem`;
        case "gem": return `{ v: ${p.v} }`;
        case "new": return cls ? `new ItSlot(${p.id}, ${p.count})` : `{ id: ${p.id}, count: ${p.count}, tags: [], gem: { v: 1 } }`;
        }
        throw Error(p.k);
    };
    const lines = (list, pad) => list.flatMap(s => {
        const block = (head, body, tail = "}") => [`${pad}${head} {${plain ? " turn();" : ""}`, ...lines(body, pad + "    "), pad + tail];
        const from = s.from && on(s.from), at = s.list && on(s.list);
        // (.NET counts each line that writes a list, one that puts back what was there too)
        const touched = plain && ["push", "remove", "take", "insert", "set", "swap", "pop"].includes(s.k) ? [`${pad}touch(${at});`] : [];
        const all = how => ({ whole: from, name: from, copy: `[...${from}]`, filter: `${from}.filter(x => x.count ${s.not ? "<=" : ">"} ${s.than})`, sorted: `[...${from}].sort((a, b) => a.id - b.id)` })[how];
        switch (s.k) {
        case "name": return [`${pad}const ${s.v} = ${place(s.of)};`];
        case "let": return [`${pad}let ${s.v} = ${place(s.of)};`];
        case "rename": return [`${pad}${s.v} = ${place(s.of)};`];
        case "cut": return [`${pad}${place(s.of)}.v += ${s.by};`];
        case "mount": return [`${pad}${place(s.on)}.gem = ${place(s.of)};`];
        case "change": return [`${pad}${place(s.of)}.count += ${s.by};`];
        case "tag": return [`${pad}${place(s.of)}.tags.push(${s.by});`];
        case "hit": return [`${pad}${place(s.of)}${cls ? `.hit(${s.by})` : `.count -= ${s.by}`};`];
        case "say": return [`${pad}this.out.push(\`\${${place(s.of)}.id} \${${place(s.of)}.count}\`);`];
        case "push": return [...touched, `${pad}${at}.push(${place(s.of)});`];
        case "remove": return [...touched, ...(plain ? [`${pad}need(${at}[${s.i}]);`] : []), `${pad}${at}.splice(${s.i}, 1);`];
        case "insert": return [...touched, `${pad}${at}.splice(${s.i}, 0, ${place(s.of)});`];
        case "set": return [...touched, ...(plain ? [`${pad}need(${at}[${s.i}]);`] : []), `${pad}${at}[${s.i}] = ${place(s.of)};`];
        case "swap": return [...touched, `${pad}const ${s.v} = ${sure(`${at}[${s.i}]`)};`, `${pad}${at}[${s.i}] = ${sure(`${at}[${s.j}]`)};`, `${pad}${at}[${s.j}] = ${s.v};`];
        case "clear": return [s.whole ? `${pad}${at} = [];` : `${pad}${at}.length = 0;`];
        case "keep": return [...(plain ? [`${pad}if (${at}.some(x => x.count ${s.not ? ">" : "<="} ${s.than})) touch(${at});`] : []), `${pad}${at} = ${at}.filter(x => x.count ${s.not ? "<=" : ">"} ${s.than});`];
        case "make": return [`${pad}${s.v ? `const ${s.v}` : at} = [${s.of.map(place).join(", ")}];`];
        case "fresh": return [`${pad}const ${s.v}${t("ItSlot[]")} = [];`];
        case "next": return [`${pad}continue;`];
        case "stop": return [`${pad}break;`];
        case "take": {
            const of = place(s.of);
            return [...touched, ...(plain ? [`${pad}need(${at}.find(x => x === ${of}));`] : []),
                ...(s.asks ? [`${pad}const ${s.i} = ${at}.indexOf(${of});`, `${pad}if (${s.i} >= 0) ${at}.splice(${s.i}, 1);`] : [`${pad}${at}.splice(${at}.indexOf(${of}), 1);`])];
        }
        case "hold": return [`${pad}this.held = ${place(s.of)};`];
        case "put": return [`${pad}this.byId.set(${s.key}, ${place(s.of)});`];
        case "drop": return [...(plain ? [`${pad}need(this.byId.get(${s.key}));`] : []), `${pad}this.byId.delete(${s.key});`];
        case "give": return [`${pad}${on(s.to)} = ${all(s.how)};`];
        case "n": return [`${pad}this.n = ${s.value};`];
        case "pop": return [...touched, `${pad}const ${s.v} = ${sure(`${at}.${s.first ? "shift" : "pop"}()`)};`];
        case "list": return [`${pad}const ${s.v} = ${all(s.how)};`];
        case "call": return [`${pad}this.${s.name}(${s.given ? place(s.given) : ""});`];
        case "each": return block(`for (const ${s.v} of ${s.copy ? `[...${at}]` : plain ? `over(${at})` : at})`, s.body);
        case "values": return block(`for (const ${s.v} of ${plain ? "over(this.byId, this.byId.values())" : "this.byId.values()"})`, s.body);
        case "seek": return [`${pad}const ${s.v} = ${at}.find(x => x.id === ${s.id});`, ...block(`if (${s.v})`, s.body)];
        case "if": {
            const head = `if (${place(s.of)}.count ${s.not ? "<=" : ">"} ${s.than})`;
            return s.other ? [...block(head, s.body, "} else {"), ...lines(s.other, pad + "    "), pad + "}"] : block(head, s.body);
        }
        case "count": {
            const turns = s.over ? `${on(s.over)}.length` : s.turns;
            return block(plain ? `for (let ${s.i} = 0, end = ${turns}; ${s.i} < (loops === "listed" ? end : ${turns}); ${s.i}++)` : `for (let ${s.i}: i32 = 0; ${s.i} < ${turns}; ${s.i}++)`, s.body);
        }
        }
        throw Error(s.k);
    });
    const slot = cls ? `${plain ? "" : "type ItGem = { v: i32 };\n"}class ItSlot {\n    tags${t("i32[]")} = [];\n    gem${t("ItGem")} = { v: 1 };\n    ${plain ? "constructor(id, count) { this.id = id; this.count = count; }" : "constructor(public id: i32, public count: i32) {}"}\n    hit(by${t("i32")}) { this.count -= by; }\n}`
        : plain ? "" : "type ItGem = { v: i32 };\ntype ItSlot = { id: i32; count: i32; tags: i32[]; gem: ItGem };";
    const shown = (head, each) => `        for (const x of ${each}) { let tags${t("i32")} = 0; for (const t of x.tags) tags += t; this.out.push(\`${head} \${x.id} \${x.count} \${tags} \${x.gem.v}\`); }`;
    return `${plain ? STRICT : ""}${slot}
${plain ? "class It {" : "export class It extends Simulated {"}
    out${t("string[]")} = [];
    bag${t("ItSlot[]")} = [];
    chest${t("ItSlot[]")} = [];
    held${t("ItSlot")} = ${place({ k: "new", id: 6, count: 4 })};
    byId${t("Map<i32, ItSlot>")} = new Map();
    n${t("i32")} = 1;
    ${plain ? "" : "@on(Events.Spawned) "}run() {
${START.map(([list, id, count]) => `        this.${list}.push(${place({ k: "new", id, count })});`).join("\n")}
${[1, 2].map(key => `        this.byId.set(${key}, ${place({ k: "new", id: 6 + key, count: 3 * key })});`).join("\n")}
        this.go();
${shown("bag", "this.bag")}
${shown("chest", "this.chest")}
${shown("map", "this.byId.values()")}
        this.out.push(\`held \${this.held.id} \${this.held.count} \${this.held.tags.length} \${this.held.gem.v}\`);
    }
    go() {
${lines(go, "        ").join("\n")}
    }
${methods.map(m => `    ${m.name}(${m.takes ? `given${t("ItSlot")}` : ""}) {\n${lines(m.body, "        ").join("\n")}\n    }\n`).join("")}}
`;
}

export function csharp({ methods, go }) {
    const place = p => {
        switch (p.k) {
        case "local": return p.name;
        case "at": return `${p.list}[${p.i === "last" ? `${p.list}.Count - 1` : p.i}]`;
        case "find": return `${p.list}.Find(x => x.id == ${p.id})`;
        case "get": return `byId[${p.key}]`;
        case "held": return "held";
        case "part": return `${place(p.of)}.gem`;
        case "gem": return `new ItGem { v = ${p.v} }`;
        case "new": return `new ItSlot { id = ${p.id}, count = ${p.count} }`;
        }
        throw Error(p.k);
    };
    const lines = (list, pad) => list.flatMap(s => {
        const block = (head, body) => [pad + head, pad + "{", ...lines(body, pad + "    "), pad + "}"], at = s.list, from = s.from;
        const all = how => ({ whole: from, name: from, copy: `new List<ItSlot>(${from})`, filter: `${from}.Where(x => x.count ${s.not ? "<=" : ">"} ${s.than}).ToList()`, sorted: `${from}.OrderBy(x => x.id).ToList()` })[how];
        switch (s.k) {
        case "name": case "let": return [`${pad}var ${s.v} = ${place(s.of)};`];
        case "rename": return [`${pad}${s.v} = ${place(s.of)};`];
        case "cut": return [`${pad}${place(s.of)}.v += ${s.by};`];
        case "mount": return [`${pad}${place(s.on)}.gem = ${place(s.of)};`];
        case "change": return [`${pad}${place(s.of)}.count += ${s.by};`];
        case "tag": return [`${pad}${place(s.of)}.tags.Add(${s.by});`];
        case "hit": return [`${pad}${place(s.of)}.Hit(${s.by});`];
        case "say": return [`${pad}Say($"{${place(s.of)}.id} {${place(s.of)}.count}");`];
        case "push": return [`${pad}${at}.Add(${place(s.of)});`];
        case "remove": return [`${pad}${at}.RemoveAt(${s.i});`];
        case "stop": return [`${pad}break;`];
        case "take": return [`${pad}${s.asks ? `if (${at}.Contains(${place(s.of)})) ` : ""}${at}.Remove(${place(s.of)});`];
        case "insert": return [`${pad}${at}.Insert(${s.i}, ${place(s.of)});`];
        case "set": return [`${pad}${at}[${s.i}] = ${place(s.of)};`];
        case "swap": return [`${pad}var ${s.v} = ${at}[${s.i}];`, `${pad}${at}[${s.i}] = ${at}[${s.j}];`, `${pad}${at}[${s.j}] = ${s.v};`];
        case "clear": return [s.whole ? `${pad}${at} = new List<ItSlot>();` : `${pad}${at}.Clear();`];
        case "keep": return [`${pad}${at}.RemoveAll(x => x.count ${s.not ? ">" : "<="} ${s.than});`];
        case "make": return [`${pad}${s.v ? `var ${s.v}` : at} = new List<ItSlot> { ${s.of.map(place).join(", ")} };`];
        case "fresh": return [`${pad}var ${s.v} = new List<ItSlot>();`];
        case "next": return [`${pad}continue;`];
        case "hold": return [`${pad}held = ${place(s.of)};`];
        case "put": return [`${pad}byId[${s.key}] = ${place(s.of)};`];
        case "drop": return [`${pad}byId.Remove(${s.key});`];
        case "give": return [`${pad}${s.to} = ${all(s.how)};`];
        case "n": return [`${pad}n = ${s.value};`];
        case "pop": return [`${pad}var ${s.v} = ${at}[${s.first ? "0" : `${at}.Count - 1`}];`, `${pad}${at}.RemoveAt(${s.first ? "0" : `${at}.Count - 1`});`];
        case "list": return [`${pad}var ${s.v} = ${all(s.how)};`];
        case "call": return [`${pad}${s.name}(${s.given ? place(s.given) : ""});`];
        case "each": return block(`foreach (var ${s.v} in ${s.copy ? `new List<ItSlot>(${at})` : at})`, s.body);
        case "values": return block(`foreach (var ${s.v} in byId.Values)`, s.body);
        case "seek": return [`${pad}var ${s.v} = ${at}.Find(x => x.id == ${s.id});`, ...block(`if (${s.v} != null)`, s.body)];
        case "if": return [...block(`if (${place(s.of)}.count ${s.not ? "<=" : ">"} ${s.than})`, s.body), ...(s.other ? block("else", s.other) : [])];
        case "count": return block(`for (int ${s.i} = 0; ${s.i} < ${s.over ? `${s.over}.Count` : s.turns}; ${s.i}++)`, s.body);
        }
        throw Error(s.k);
    });
    // (The map by its keys: once one is removed, .NET says no order of them)
    const shown = (head, each, x = "") => `        foreach (var ${x ? "key" : "x"} in ${each}) { ${x}int tags = 0; foreach (var t in x.tags) tags += t; Say($"${head} {x.id} {x.count} {tags} {x.gem.v}"); }`;
    return `public class ItGem : object { public int v = 1; }
public class ItSlot : object { public ItGem gem = new ItGem(); public int id; public int count; public List<int> tags = new List<int>(); public void Hit(int by) { count -= by; } }
public class It
{
    List<ItSlot> bag = new List<ItSlot>(), chest = new List<ItSlot>();
    ItSlot held = new ItSlot { id = 6, count = 4 };
    Dictionary<int, ItSlot> byId = new Dictionary<int, ItSlot>();
    int n = 1;
    void Run()
    {
${START.map(([list, id, count]) => `        ${list}.Add(${place({ k: "new", id, count })});`).join("\n")}
${[1, 2].map(key => `        byId[${key}] = ${place({ k: "new", id: 6 + key, count: 3 * key })};`).join("\n")}
        Go();
${shown("bag", "bag")}
${shown("chest", "chest")}
${shown("map", "byId.Keys.OrderBy(k => k)", "var x = byId[key]; ")}
        Say($"held {held.id} {held.count} {held.tags.Count} {held.gem.v}");
    }
    void Go()
    {
${lines(go, "        ").join("\n")}
    }
${methods.map(m => `    void ${m.name}(${m.takes ? "ItSlot given" : ""})\n    {\n${lines(m.body, "        ").join("\n")}\n    }\n`).join("")}}
`;
}

/** Without `find`, `seek` and `sorted`, which GDScript has no call for. */
export function gdscript({ methods, go }) {
    const place = p => {
        switch (p.k) {
        case "local": return p.name;
        case "at": return `${p.list}[${p.i === "last" ? `${p.list}.size() - 1` : p.i}]`;
        case "get": return `by_id[${p.key}]`;
        case "held": return "held";
        case "part": return `${place(p.of)}.gem`;
        case "gem": return `Gem.new(${p.v})`;
        case "new": return `Slot.new(${p.id}, ${p.count})`;
        }
        throw Error(p.k);
    };
    const lines = (list, pad) => list.flatMap(s => {
        const block = (head, body) => [pad + head, ...(body.length ? lines(body, pad + "\t") : [pad + "\tpass"])], at = s.list, from = s.from;
        const all = how => ({ whole: from, name: from, copy: `${from}.duplicate()`, filter: `${from}.filter(func(x): return x.count ${s.not ? "<=" : ">"} ${s.than})` })[how];
        switch (s.k) {
        case "name": case "let": return [`${pad}var ${s.v}: ${s.gem ? "Gem" : "Slot"} = ${place(s.of)}`];
        case "rename": return [`${pad}${s.v} = ${place(s.of)}`];
        case "cut": return [`${pad}${place(s.of)}.v += ${s.by}`];
        case "mount": return [`${pad}${place(s.on)}.gem = ${place(s.of)}`];
        case "change": return [`${pad}${place(s.of)}.count += ${s.by}`];
        case "tag": return [`${pad}${place(s.of)}.tags.append(${s.by})`];
        case "hit": return [`${pad}${place(s.of)}.hit(${s.by})`];
        case "say": return [`${pad}print(${place(s.of)}.id, " ", ${place(s.of)}.count)`];
        case "push": return [`${pad}${at}.append(${place(s.of)})`];
        case "remove": return [`${pad}${at}.remove_at(${s.i})`];
        case "stop": return [`${pad}break`];
        case "take": return s.asks ? [`${pad}if ${at}.has(${place(s.of)}):`, `${pad}\t${at}.erase(${place(s.of)})`] : [`${pad}${at}.erase(${place(s.of)})`];
        case "insert": return [`${pad}${at}.insert(${s.i}, ${place(s.of)})`];
        case "set": return [`${pad}${at}[${s.i}] = ${place(s.of)}`];
        case "swap": return [`${pad}var ${s.v}: Slot = ${at}[${s.i}]`, `${pad}${at}[${s.i}] = ${at}[${s.j}]`, `${pad}${at}[${s.j}] = ${s.v}`];
        case "clear": return [s.whole ? `${pad}${at} = []` : `${pad}${at}.clear()`];
        case "keep": return [`${pad}${at} = ${at}.filter(func(x): return x.count ${s.not ? "<=" : ">"} ${s.than})`];
        case "make": return [`${pad}${s.v ? `var ${s.v}: Array[Slot]` : at} = [${s.of.map(place).join(", ")}]`];
        case "fresh": return [`${pad}var ${s.v}: Array[Slot] = []`];
        case "next": return [`${pad}continue`];
        case "hold": return [`${pad}held = ${place(s.of)}`];
        case "put": return [`${pad}by_id[${s.key}] = ${place(s.of)}`];
        case "drop": return [`${pad}by_id.erase(${s.key})`];
        case "give": return [`${pad}${s.to} = ${all(s.how)}`];
        case "n": return [`${pad}n = ${s.value}`];
        case "pop": return [`${pad}var ${s.v}: Slot = ${at}.${s.first ? "pop_front" : "pop_back"}()`];
        case "list": return [`${pad}var ${s.v}: Array[Slot] = ${all(s.how)}`];
        case "call": return [`${pad}${s.name}(${s.given ? place(s.given) : ""})`];
        case "each": return block(`for ${s.v}: Slot in ${at}${s.copy ? ".duplicate()" : ""}:`, s.body);
        case "values": return block(`for ${s.v}: Slot in by_id.values():`, s.body);
        case "if": return [...block(`if ${place(s.of)}.count ${s.not ? "<=" : ">"} ${s.than}:`, s.body), ...(s.other ? block("else:", s.other) : [])];
        case "count": return block(`for ${s.i} in ${s.over ? `${s.over}.size()` : s.turns}:`, s.body);
        }
        throw Error(s.k);
    });
    const shown = (head, each) => `\tfor x in ${each}:\n\t\tvar tags := 0\n\t\tfor t in x.tags:\n\t\t\ttags += t\n\t\tprint("${head} ", x.id, " ", x.count, " ", tags, " ", x.gem.v)`;
    return `class Gem:
	var v := 1
	func _init(first: int) -> void:
		v = first
class Slot:
	var id := 0
	var gem := Gem.new(1)
	var count := 0
	var tags: Array[int] = []
	func _init(first: int, second: int) -> void:
		id = first
		count = second
	func hit(by: int) -> void:
		count -= by
var bag: Array[Slot] = []
var chest: Array[Slot] = []
var held := Slot.new(6, 4)
var by_id: Dictionary[int, Slot] = {}
var n := 1
func go() -> void:
${START.map(([list, id, count]) => `\t${list}.append(${place({ k: "new", id, count })})`).join("\n")}
${[1, 2].map(key => `\tby_id[${key}] = ${place({ k: "new", id: 6 + key, count: 3 * key })}`).join("\n")}
	through()
${shown("bag", "bag")}
${shown("chest", "chest")}
${shown("map", "by_id.values()")}
	print("held ", held.id, " ", held.count, " ", held.tags.size(), " ", held.gem.v)
func through() -> void:
${go.length ? lines(go, "\t").join("\n") : "\tpass"}
${methods.map(m => `func ${m.name}(${m.takes ? "given: Slot" : ""}) -> void:\n${m.body.length ? lines(m.body, "\t").join("\n") : "\tpass"}\n`).join("")}`;
}
