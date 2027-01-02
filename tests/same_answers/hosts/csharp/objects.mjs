// Programs that do anything C# has a word for with objects that other names have too: classes, lists, dictionaries, arrays and the
// structs they're in, over several ticks, since an object the match lets go of too soon is another one only after that. A class has
// its own kind in it, and two have each other, so objects hold themselves and each other in rings.
//
// Nothing here knows how the match keeps an object. A statement is any of `statements`, with any expressions of the types that fit,
// so what comes up is what nobody thought of. Each statement is run here as it's made, by a small model of C# (`ev`, `run`), on a
// copy of what the program has by then, and another is made in its place where it throws: a program .NET stops in tells little,
// as most of its lines never run. The model says no answer: .NET does.
//
// A program ends by changing each object by each of its names and telling all there is, so two where C# has one always show.
import { randomOf } from "../../generate.mjs";

const TYPES = { int: "int", bool: "bool", G: "AnyGem", R: "AnyRow", P: "AnyPair", LG: "List<AnyGem>", LR: "List<AnyRow>", LP: "List<AnyPair>", LI: "List<int>", LL: "List<List<int>>",
    MR: "Dictionary<int, AnyRow>", ML: "Dictionary<int, List<int>>", AG: "AnyGem[]", void: "void" };
const ELEMENT = { LG: "G", LR: "R", LP: "P", LI: "int", LL: "LI", MR: "R", ML: "LI", AG: "G" };
const IN = { G: { v: "int", tags: "LI", home: "R" }, R: { n: "int", gem: "G", spare: "G", gems: "LG", next: "R" }, P: { n: "int", gem: "G", list: "LI" } };
const FIELDS = { a: "int", b: "int", gem: "G", gem2: "G", row: "R", row2: "R", pair: "P", pair2: "P", gems: "LG", gems2: "LG", rows: "LR", rows2: "LR", pairs: "LP",
    nums: "LI", nums2: "LI", lists: "LL", by: "MR", named: "ML", all: "AG" };
const isObject = t => !["int", "bool", "P", "void"].includes(t), isList = t => t[0] === "L", isMap = t => t[0] === "M";

// ---------------------------------------------------------------------------
// The model: objects by reference, structs copied where they're read, and everything C# throws at throws

class Stop extends Error {}
const stop = why => { throw new Stop(why); };
const of = object => object ?? stop("null");
const copied = value => (value?.T === "P" ? { ...value } : value);
const gem = (v, tags = { T: "L", a: [] }) => ({ T: "G", v, tags, home: null });
const row = n => ({ T: "R", n, gem: null, spare: null, gems: { T: "L", a: [] }, next: null });
const pair = () => ({ T: "P", n: 0, gem: null, list: { T: "L", a: [] } });
const item = (list, i) => (i >= 0 && i < of(list).a.length ? list.a[i] : stop("index"));
const touched = list => { of(list).times = (list.times ?? 0) + 1; return list; };
const entry = (map, k) => (of(map).m.has(k) ? map.m.get(k) : stop("key"));
// Everything that can be reached from `value`, once more, with each object that two places have still one
function again(value, seen = new Map()) {
    if (value === null || typeof value !== "object") return value;
    if (seen.has(value)) return seen.get(value);
    const made = Array.isArray(value) ? [] : value instanceof Map ? new Map() : {};
    seen.set(value, made);
    if (value instanceof Map) for (const [k, v] of value) made.set(k, again(v, seen));
    else for (const k of Object.keys(value)) made[k] = again(value[k], seen);
    return made;
}

// ---------------------------------------------------------------------------

function program(pick) {
    const one = list => list[pick(list.length)], chance = percent => pick(100) < percent;
    let names = 0, left = 0;
    const name = start => start + names++;
    const methods = [];
    // What has a second name by now (`second`), by each of its names: what comes after takes those rather than others, in later ticks too
    const twice = [], named = place => { twice.push(place); if (twice.length > 10) twice.shift(); };
    const reached = (c, p) => (p.cs.match(/\b[vpxi]\d+\b/g) ?? []).every(v => c.vars.some(had => had.name === v)) && !(c.still && !/^[vp]\d/.test(p.cs));
    // Each program leans to some of what there is, as one with a bit of everything has too little of any two together
    const leans = new Map();
    const choose = (all, tag) => {
        const rest = all.map(([weight, make], i) => {
            const key = tag + i;
            if (!leans.has(key)) leans.set(key, one(weight > 9 ? [1, 1, 2] : [0, 0, 1, 1, 1, 3]));
            return [weight * leans.get(key), make];
        }).filter(([weight]) => weight > 0);
        while (rest.length) {
            let at = pick(rest.reduce((sum, [weight]) => sum + weight, 0)), i = 0;
            while (at >= rest[i][0]) at -= rest[i++][0];
            const made = rest[i][1]();
            if (made) return made;
            rest.splice(i, 1);
        }
        return null;
    };
    const turn = e => { if (++e.turns > 3000) stop("turns"); };

    // --- Expressions: { t, cs, ev, set? }, `ev` and `set` being given { self, vars, turns }
    const number = () => { const v = pick(10); return { t: "int", cs: String(v), ev: () => v }; };
    const small = () => { const v = one([0, 0, 0, 1, 1, 2]); return { t: "int", cs: String(v), ev: () => v, plain: true }; };
    const truth = () => { const v = chance(50); return { t: "bool", cs: String(v), ev: () => v }; };

    // A place of the type: what has a name there, and can be given another value where `set` is
    function place(c, t, d = 0, settable = false) {
        return choose([
            [25, () => one(twice.filter(p => p.t === t && reached(c, p) && !(settable && !(p.set && (t !== "P" || p.ref))))) ?? null],
            [30, () => {
                const v = one(c.vars.filter(v => v.t === t && !(settable && v.fixed)));
                return v && { t, cs: v.name, ev: e => e.vars[v.name], set: v.fixed ? undefined : (e, to) => { e.vars[v.name] = to; }, simple: true, ref: !v.fixed };
            }],
            [25, () => {
                const f = c.still ? null : one(Object.keys(FIELDS).filter(f => FIELDS[f] === t));
                return f && { t, cs: f, ev: e => e.self[f], set: (e, to) => { e.self[f] = to; }, simple: true, ref: true };
            }],
            [20, () => {
                if (d > 2) return null;
                const from = one(Object.keys(IN).filter(k => Object.values(IN[k]).includes(t)));
                if (!from) return null;
                const has = from === "P" ? place(c, "P", d + 1, settable) : settable ? known(c, from, d + 1) : object(c, from, d + 1), f = one(Object.keys(IN[from]).filter(f => IN[from][f] === t));
                if (!has || (from === "P" && settable && !has.ref)) return null;
                return { t, cs: `${has.cs}.${f}`, ev: e => of(has.ev(e))[f], simple: has.simple, ref: has.simple, in: has,
                    set: from === "P" && !has.ref ? undefined : from === "P" ? (e, to) => { const p = { ...has.ev(e) }; p[f] = to; has.set(e, p); } : (e, to) => { of(has.ev(e))[f] = to; } };
            }],
            [15, () => {
                const from = one(Object.keys(ELEMENT).filter(k => ELEMENT[k] === t && (isList(k) || k === "AG")));
                const has = from && d < 3 && (settable ? known(c, from, d + 1) : object(c, from, d + 1)), last = has?.simple && chance(20), at = last ? null : chance(85) ? small() : int(c, d + 2);
                if (!has) return null;
                const from0 = from === "AG" ? "Length" : "Count", i = (e, list) => (last ? of(list).a.length - 1 : at.ev(e));
                return { t, cs: `${has.cs}[${last ? (chance(50) ? "^1" : `${has.cs}.${from0} - 1`) : at.cs}]`, ev: e => { const l = has.ev(e); return item(l, i(e, l)); }, simple: has.simple && !!(last || at.plain), ref: from === "AG" && has.simple,
                    set: (e, to) => { const l = has.ev(e), n = i(e, l); item(l, n); l.a[n] = to; touched(l); } };
            }],
            [6, () => {
                const from = one(Object.keys(ELEMENT).filter(k => ELEMENT[k] === t && isMap(k)));
                const has = from && d < 3 && (settable ? known(c, from, d + 1) : object(c, from, d + 1)), k = small();
                return has && { t, cs: `${has.cs}[${k.cs}]`, ev: e => entry(has.ev(e), k.ev(e)), set: (e, to) => { touched(has.ev(e)).m.set(k.ev(e), to); }, simple: has.simple };
            }],
        ], settable ? "set" : "place");
    }

    // A value of a type that's an object, or of a struct. Never `null` by itself, which has no type
    function object(c, t, d = 0) {
        const had = (d > 3 || chance(d ? 75 : 55)) && place(c, t, d + 1);
        if (had) return had;
        if (d > 3) return maker(c, t, d);
        const made = choose([
            [14, () => maker(c, t, d)],
            [3, () => {
                const test = bool(c, d + 1), x = object(c, t, d + 1), y = object(c, t, d + 1);
                return { t, cs: `(${test.cs} ? ${x.cs} : ${y.cs})`, ev: e => (test.ev(e) ? x.ev(e) : y.ev(e)) };
            }],
            [3, () => {
                if (t !== "G" && t !== "R") return null;
                const x = object(c, t, d + 1), y = object(c, t, d + 1);
                return { t, cs: `(${x.cs} ?? ${y.cs})`, ev: e => x.ev(e) ?? y.ev(e) };
            }],
            [3, () => {
                const from = one(["G", "R"].filter(k => Object.values(IN[k]).includes(t)));
                if (!from || t === "P") return null;
                const has = object(c, from, d + 1), f = one(Object.keys(IN[from]).filter(f => IN[from][f] === t)), or = t !== "G" && object(c, t, d + 1);
                return { t, cs: or ? `(${has.cs}?.${f} ?? ${or.cs})` : `(${has.cs}?.${f})`, ev: e => { const v = has.ev(e)?.[f] ?? null; return v === null && or ? or.ev(e) : v; } };
            }],
            [5, () => call(c, t, d)],
            [2, () => {
                if (t !== "G" && t !== "R") return null;
                const has = object(c, "G", d + 1), x = object(c, t, d + 1);
                return { t, cs: `${has.cs}.${t === "G" ? "Or" : "And"}(${x.cs})`, ev: e => { const o = of(has.ev(e)), v = x.ev(e); o.v = (o.v + 1) | 0; return v; } };
            }],
            [3, () => {
                if (t !== "G" && t !== "R") return null;
                const from = object(c, "L" + t, d + 1), x = name("x"), f = t === "G" ? "v" : "n", n = number(), over = chance(50);
                const way = one(["Find", "FirstOrDefault", "LastOrDefault"]);
                return { t, cs: `${from.cs}.${way}(${x} => ${x} != null && ${x}.${f} ${over ? ">" : "<"} ${n.cs})`, ev: e => {
                    const all = of(from.ev(e)).a.filter(o => o !== null && (over ? o[f] > n.ev() : o[f] < n.ev()));
                    return (way === "LastOrDefault" ? all[all.length - 1] : all[0]) ?? null;
                } };
            }],
            [3, () => {
                if (!["LG", "LR", "LI"].includes(t)) return null;
                const from = object(c, t, d + 1), skip = pick(2), way = pick(4), x = name("x"), f = { LG: ".v", LR: ".n", LI: "" }[t], n = number();
                const cs = [`${from.cs}.ToList()`, `${from.cs}.GetRange(0, ${skip})`, `${from.cs}.Where(${x} => ${f ? `${x} != null && ` : ""}${x}${f} > ${n.cs}).ToList()`, `${from.cs}.Skip(${skip}).ToList()`][way];
                return { t, cs, ev: e => {
                    const { a } = of(from.ev(e));
                    if (way === 1 && a.length < skip) stop("range");
                    return { T: "L", a: way === 0 ? [...a] : way === 1 ? a.slice(0, skip) : way === 3 ? a.slice(skip) : a.filter(o => o !== null && (f ? o[f.slice(1)] : o) > n.ev()) };
                } };
            }],
            [2, () => {
                if (t !== "LG") return null;
                const from = object(c, "LR", d + 1), x = name("x");
                return { t, cs: `${from.cs}.Select(${x} => ${x}?.gem).ToList()`, ev: e => ({ T: "L", a: of(from.ev(e)).a.map(r => (r === null ? null : r.gem)) }) };
            }],
            [2, () => {
                const to = !c.calm && place(c, t, d + 1, true), x = object(c, t, d + 1);
                return to && { t, cs: `(${to.cs} = ${x.cs})`, ev: e => given(to, x, e) };
            }],
            [2, () => {
                const on = int(c, d + 1), x = object(c, t, d + 1), y = object(c, t, d + 1), n = pick(4);
                return { t, cs: `(${on.cs} switch { ${n} => ${x.cs}, _ => ${y.cs} })`, ev: e => (on.ev(e) === n ? x.ev(e) : y.ev(e)) };
            }],
        ], "object");
        return made ?? maker(c, t, d);
    }
    // ...that the program has a name for, mostly: what is changed shows elsewhere then
    const known = (c, t, d = 1) => (chance(92) && place(c, t, d)) || object(c, t, d);
    // C# finds the place first, then the value, and then sets it
    function given(to, x, e) {
        if (to.cs.includes(".") || to.cs.includes("[")) to.ev(e);
        const v = copied(x.ev(e));
        to.set(e, v);
        return v;
    }
    const maybe = (c, t, d = 0) => ((t === "G" || t === "R") && chance(8) ? { t, cs: "null", ev: () => null, none: true } : value(c, t, d));
    const value = (c, t, d = 0) => (t === "int" ? int(c, d) : t === "bool" ? bool(c, d) : object(c, t, d));

    function maker(c, t, d) {
        const some = (of, most) => Array.from({ length: d > 2 ? 0 : pick(most + 1) }, () => (d > 1 && of === "int" ? number() : maybe(c, of, d + 2)));
        if (t === "G") {
            const v = d > 2 ? number() : int(c, d + 2), tags = chance(25) && maybe(c, "LI", d + 2);
            return tags ? { t, cs: `new AnyGem { v = ${v.cs}, tags = ${tags.cs} }`, ev: e => gem(v.ev(e), tags.ev(e)), made: true } : { t, cs: `new AnyGem(${v.cs})`, ev: e => gem(v.ev(e)), made: true };
        }
        if (t === "R" || t === "P") {
            const has = Object.keys(IN[t]).filter(f => (t === "P" && f === "list") || chance(d > 2 ? 20 : 45)).map(f => [f, maybe(c, IN[t][f], d + 2)]);
            return { t, cs: `new ${TYPES[t]} { ${has.map(([f, v]) => `${f} = ${v.cs}`).join(", ")} }`.replace("{  }", "{ }"), ev: e => {
                const o = t === "R" ? row(0) : pair();
                for (const [f, v] of has) o[f] = copied(v.ev(e));
                return o;
            }, made: true };
        }
        if (isList(t) || t === "AG") {
            const all = t === "AG" ? [0, 1, 2].map(() => maybe(c, "G", d + 2)) : some(ELEMENT[t], 3);
            const from = isList(t) && chance(20) && object(c, t, d + 1);
            if (from) return { t, cs: `new ${TYPES[t]}(${from.cs})`, ev: e => ({ T: "L", a: of(from.ev(e)).a.map(copied) }), made: true };
            return { t, cs: `new ${TYPES[t]}${t === "AG" ? "" : ""} { ${all.map(v => v.cs).join(", ")} }`.replace("{  }", "{ }"), ev: e => ({ T: "L", a: all.map(v => copied(v.ev(e))) }), made: true };
        }
        const k = [1, 2].filter(() => chance(50)).map(k => [k, maybe(c, ELEMENT[t], d + 2)]);
        return { t, cs: `new ${TYPES[t]} { ${k.map(([k, v]) => `[${k}] = ${v.cs}`).join(", ")} }`.replace("{  }", "{ }"), ev: e => ({ T: "M", m: new Map(k.map(([k, v]) => [k, v.ev(e)])) }), made: true };
    }

    function int(c, d = 0) {
        if (d > 3) return number();
        return choose([
            [14, number],
            [22, () => place(c, "int", d + 1)],
            [8, () => {
                const x = int(c, d + 1), y = int(c, d + 1), op = one(["+", "-", "*"]);
                return { t: "int", cs: `(${x.cs} ${op} ${y.cs})`, ev: e => { const a = x.ev(e), b = y.ev(e); return (op === "+" ? a + b : op === "-" ? a - b : Math.imul(a, b)) | 0; } };
            }],
            [8, () => {
                const t = one(["LG", "LR", "LI", "LL", "LP", "MR", "AG"]), x = object(c, t, d + 1);
                return { t: "int", cs: `${x.cs}.${t === "AG" ? "Length" : "Count"}`, ev: e => { const o = of(x.ev(e)); return o.m ? o.m.size : o.a.length; } };
            }],
            [5, () => {
                const x = object(c, "G", d + 1), by = number();
                return c.calm ? null : { t: "int", cs: `${x.cs}.Hit(${by.cs})`, ev: e => { const o = of(x.ev(e)); o.v = (o.v + by.ev(e)) | 0; return o.v; } };
            }],
            [4, () => {
                const x = object(c, one(["G", "R"]), d + 1), f = x.t === "G" ? "v" : "n", n = number();
                const by = chance(40) ? small() : null, twice = chance(50);
                if (by) return { t: "int", cs: twice ? `(${by.cs} - ${x.cs}?.${f} ?? ${n.cs})` : `((${x.cs}?.${f} * 3 + ${by.cs}) ?? ${n.cs})`, ev: e => { const o = x.ev(e); return o === null ? n.ev(e) : twice ? (by.ev(e) - o[f]) | 0 : (Math.imul(o[f], 3) + by.ev(e)) | 0; } };
                return { t: "int", cs: `(${x.cs}?.${f} ?? ${n.cs})`, ev: e => { const o = x.ev(e); return o === null ? n.ev(e) : o[f]; } };
            }],
            [3, () => {
                const t = one(["LG", "LR", "LI"]), x = object(c, t, d + 1), y = value(c, ELEMENT[t], d + 1);
                return { t: "int", cs: `${x.cs}.IndexOf(${y.cs})`, ev: e => { const l = of(x.ev(e)); return l.a.indexOf(y.ev(e)); } };
            }],
            [3, () => {
                const x = object(c, "LG", d + 1), o = name("x");
                return { t: "int", cs: `${x.cs}.Sum(${o} => ${o} == null ? 1 : ${o}.v)`, ev: e => of(x.ev(e)).a.reduce((sum, g) => (sum + (g === null ? 1 : g.v)) | 0, 0) };
            }],
            [3, () => {
                const test = bool(c, d + 1), x = int(c, d + 1), y = int(c, d + 1);
                return { t: "int", cs: `(${test.cs} ? ${x.cs} : ${y.cs})`, ev: e => (test.ev(e) ? x.ev(e) : y.ev(e)) };
            }],
            [3, () => call(c, "int", d)],
        ], "int") ?? number();
    }

    function bool(c, d = 0) {
        if (d > 3) return truth();
        const some = () => one(["G", "G", "R"]);
        return choose([
            [1, truth],
            [12, () => { const t = some(), x = object(c, t, d + 1), is = chance(60); const way = pick(3); return { t: "bool", cs: way === 0 ? `(${x.cs} is ${is ? "" : "not "}null)` : `(${x.cs} ${is ? "==" : "!="} null)`, ev: e => (x.ev(e) === null) === is }; }],
            [14, () => {
                const t = chance(25) ? one(["LG", "LR", "LI", "MR"]) : some(), x = object(c, t, d + 1), y = object(c, t, d + 1), is = chance(70);
                return chance(10) ? { t: "bool", cs: `ReferenceEquals(${x.cs}, ${y.cs})`, ev: e => x.ev(e) === y.ev(e) } : { t: "bool", cs: `(${x.cs} ${is ? "==" : "!="} ${y.cs})`, ev: e => (x.ev(e) === y.ev(e)) === is };
            }],
            [10, () => { const x = int(c, d + 1), y = int(c, d + 1), op = one(["<", ">", "==", "!="]); return { t: "bool", cs: `(${x.cs} ${op} ${y.cs})`, ev: e => { const a = x.ev(e), b = y.ev(e); return op === "<" ? a < b : op === ">" ? a > b : (a === b) === (op === "=="); } }; }],
            [5, () => { const x = bool(c, d + 1), y = bool(c, d + 1), and = chance(50); return { t: "bool", cs: `(${x.cs} ${and ? "&&" : "||"} ${y.cs})`, ev: e => (and ? x.ev(e) && y.ev(e) : x.ev(e) || y.ev(e)) }; }],
            [3, () => { const x = bool(c, d + 1); return { t: "bool", cs: `!${x.cs}`, ev: e => !x.ev(e) }; }],
            [6, () => { const t = one(["LG", "LR", "LI"]), x = object(c, t, d + 1), y = value(c, ELEMENT[t], d + 1); return { t: "bool", cs: `${x.cs}.Contains(${y.cs})`, ev: e => { const l = of(x.ev(e)); return l.a.includes(y.ev(e)); } }; }],
            [3, () => { const x = object(c, "G", d + 1), n = number(); return { t: "bool", cs: `(${x.cs} is { v: > ${n.cs} })`, ev: e => { const o = x.ev(e); return o !== null && o.v > n.ev(e); } }; }],
            [3, () => { const t = one(["MR", "ML"]), x = object(c, t, d + 1), k = small(); return { t: "bool", cs: `${x.cs}.ContainsKey(${k.cs})`, ev: e => of(x.ev(e)).m.has(k.ev(e)) }; }],
            [2, () => { const x = object(c, "LR", d + 1), o = name("x"), y = object({ ...c, vars: c.vars.filter(v => !v.way) }, "G", 3); return { t: "bool", cs: `${x.cs}.Any(${o} => ${o} != null && ${o}.gem == ${y.cs})`, ev: e => of(x.ev(e)).a.some(r => r !== null && r.gem === y.ev(e)) }; }],
        ], "bool") ?? truth();
    }

    // A call of one of the program's own methods, which were made before it
    function call(c, t, d) {
        const m = !c.calm && one(methods.filter(m => m.t === t && !(c.still && !m.still)));
        if (!m || d > 2) return null;
        const args = m.params.map(p => (p.way ? place(c, p.t, 2, true) : maybe(c, p.t, d + 1)));
        if (args.some((a, i) => !a || (m.params[i].way && !(a.ref && a.simple)))) return null;
        const refs = args.filter((a, i) => m.params[i].way).map(a => a.cs);
        if (new Set(refs).size < refs.length) return null;
        return { t, cs: `${m.name}(${args.map((a, i) => (m.params[i].way ? m.params[i].way + " " : "") + a.cs).join(", ")})`, ev: e => {
            turn(e);
            if ((e.deep = (e.deep ?? 0) + 1) > 20) stop("deep");
            const vars = {};
            args.forEach((a, i) => { vars[m.params[i].name] = copied(a.ev(e)); });
            const inside = { self: e.self, vars, turns: e.turns, deep: e.deep };
            const end = m.run(inside);
            e.turns = inside.turns, e.deep--;
            args.forEach((a, i) => { if (m.params[i].way) a.set(e, vars[m.params[i].name]); });
            return end?.value ?? null;
        } };
    }

    // --- Statements: { lines, run }, where `run` gives undefined, or { end: "break" | "continue" | "return", value }
    const plain = (text, run) => ({ lines: [text], run });
    const inside = (c, more = {}) => ({ ...c, vars: [...c.vars], ...more });
    const pad = lines => lines.map(l => "    " + l);
    const all = body => e => { for (const s of body) { const end = s.run(e); if (end) return end; } };
    function some(c, most, calm) { const body = []; for (let n = 1 + pick(most); n--;) { const s = statement(c, calm); if (s) body.push(s); } return body; }
    const written = body => body.flatMap(s => s.lines);

    // A change of what `x` names, which each of its names shows
    function changed(c, x) {
        const n = number(), t = x.t, way = pick(4), add = (o, f, by) => { of(o)[f] = (o[f] + by) | 0; };
        const added = (l, at, v) => plain(`${l.cs}.Add(${v.cs});`, e => { const list = of(l.ev(e)), more = copied(v.ev(e)); if (list.a.length > 12) stop("long"); list.a.push(more); touched(list); });
        const inner = (f, ft) => ({ t: ft, cs: `${x.cs}.${f}`, ev: e => of(x.ev(e))[f] });
        if (t === "G" && way < 3) return plain([`${x.cs}.v += ${n.cs};`, `${x.cs}.Hit(${n.cs});`, `${x.cs}.v++;`][way], e => add(x.ev(e), "v", way === 2 ? 1 : n.ev(e)));
        if (t === "G") return added(inner("tags", "LI"), 0, n);
        if (t === "R" && way < 2) return plain(`${x.cs}.n ${way ? "-=" : "+="} ${n.cs};`, e => add(x.ev(e), "n", way ? -n.ev(e) : n.ev(e)));
        if (t === "R" && way === 2) return added(inner("gems", "LG"), 0, maybe(c, "G", 2));
        if (t === "R") { const g = maybe(c, "G", 2); return plain(`${x.cs}.gem = ${g.cs};`, e => { const o = of(x.ev(e)); o.gem = g.ev(e); }); }
        if (isList(t) && way < 3) return added(x, 0, maybe(c, ELEMENT[t], 2));
        const v = maybe(c, ELEMENT[t], 2), k = small();
        return plain(`${x.cs}[${k.cs}] = ${v.cs};`, e => { const o = of(x.ev(e)), at = k.ev(e), to = copied(v.ev(e)); if (o.m) o.m.set(at, to); else item(o, at), (o.a[at] = to); touched(o); });
    }
    // A second name for an object that has one: a local, a place, a list's or a dictionary's element, a field of a struct, what a
    // method or a lambda is given or gives back, what a loop went through last
    function second(c) {
        const t = one(["G", "G", "G", "R", "R", "LI", "LI", "LG", "LR", "MR"]), from = place(c, t, 1), v = name("v");
        if (!from) return null;
        const local = (cs, at = ev => ev) => ({ t, cs, ev: e => at(e.vars[v]), simple: true, ref: cs === v, set: cs === v ? (e, to) => { e.vars[v] = to; } : undefined });
        const into = one(Object.keys(ELEMENT).filter(k => ELEMENT[k] === t && k !== "AG")), box = into && place(c, into, 1), k = small(), n = number();
        return choose([
            [10, () => { c.vars.push({ name: v, t }); return { lines: [`var ${v} = ${from.cs};`], run: e => { e.vars[v] = of(from.ev(e)); }, names: [from, local(v)] }; }],
            [16, () => { const to = place(c, t, 1, true), x = maker(c, t, 1); if (to) c.vars.push({ name: v, t }); return to && { lines: [`var ${v} = ${x.cs};`, `${to.cs} = ${v};`], run: e => { e.vars[v] = x.ev(e), given(to, local(v), e); }, names: [local(v), to] }; }],
            [14, () => { const to = place(c, t, 1, true); return to && to.cs !== from.cs && { lines: [`${to.cs} = ${from.cs};`], run: e => { of(from.ev(e)), given(to, from, e); }, names: [from, to] }; }],
            [12, () => into && isList(into) && box && { lines: [`${box.cs}.Add(${from.cs});`], run: e => { const list = of(box.ev(e)), o = of(from.ev(e)); if (list.a.length > 12) stop("long"); list.a.push(o), touched(list); },
                names: [from, { t, cs: `${box.cs}[^1]`, ev: e => { const l = of(box.ev(e)); return item(l, l.a.length - 1); }, simple: box.simple }] }],
            [10, () => into && isMap(into) && box && { lines: [`${box.cs}[${k.cs}] = ${from.cs};`], run: e => { const map = of(box.ev(e)), o = of(from.ev(e)); map.m.set(k.ev(e), o), touched(map); },
                names: [from, { t, cs: `${box.cs}[${k.cs}]`, ev: e => entry(box.ev(e), k.ev(e)), simple: box.simple }] }],
            [30, () => { const x = call(c, t, 0); if (x) c.vars.push({ name: v, t }); return x && { lines: [`var ${v} = ${x.cs};`], run: e => { e.vars[v] = of(x.ev(e)); }, names: [local(v), local(v), from] }; }],
            [20, () => { const to = place(c, t, 1, true), x = call(c, t, 0); return to && x && { lines: [`${to.cs} = ${x.cs};`], run: e => { of(given(to, x, e)); }, names: [to, to, from] }; }],
            [10, () => {
                const f = { G: "gem", LI: "list" }[t];
                if (!f) return null;
                c.vars.push({ name: v, t: "P" });
                return { lines: [`var ${v} = new AnyPair { ${f} = ${from.cs}${f === "list" ? "" : ", list = new List<int>()"} };`], run: e => { e.vars[v] = { ...pair(), [f]: of(from.ev(e)) }; }, names: [from, local(`${v}.${f}`, p => p[f])] };
            }],
            [10, () => {
                if (!into || !box || !isList(into) || (t !== "G" && t !== "R" && t !== "LI")) return null;
                const x = name("x"), f = { G: ".v", R: ".n" }[t], by = chance(50) && f;
                c.vars.push({ name: v, t });
                return { lines: [`${TYPES[t]} ${v} = ${t === "LI" ? "new List<int>()" : "null"};`, `foreach (var ${x} in ${box.cs})`, "{", `    ${v} = ${x};`, ...(by ? [`    if (${x} != null) ${x}${f} += ${n.cs};`] : []), "}"], run: e => {
                    e.vars[v] = t === "LI" ? { T: "L", a: [] } : null;
                    for (const o of of(box.ev(e)).a) { turn(e); e.vars[v] = o; if (by && o) o[f.slice(1)] = (o[f.slice(1)] + n.ev(e)) | 0; }
                    of(e.vars[v]);
                }, names: [local(v), { t, cs: `${box.cs}[^1]`, ev: e => { const l = of(box.ev(e)); return item(l, l.a.length - 1); }, simple: box.simple }] };
            }],
            [8, () => {
                const own = { ...c, vars: c.vars.filter(had => !had.way) }, f = { G: "v", R: "n" }[t], x = name("x");
                if (!f || !reached(own, from)) return null;
                return { lines: [`System.Action<int> ${v} = ${x} => ${from.cs}.${f} += ${x};`, `${v}(${n.cs});`], run: e => { const o = of(from.ev(e)); o[f] = (o[f] + n.ev(e)) | 0; }, names: [from] };
            }],
        ], "second");
    }

    function statement(c, depth = 0) {
        left--;
        const anyObject = () => one(["G", "G", "G", "R", "R", "LG", "LG", "LI", "LR", "P", "LL", "MR", "ML", "LP", "AG"]);
        return choose([
            [40, () => {
                const made = second(c);
                if (!made) return null;
                const then = chance(65) && changed(c, one(made.names));
                made.names.forEach(named);
                return { lines: [...made.lines, ...(then ? then.lines : [])], run: e => { made.run(e); if (then) then.run(e); } };
            }],
            [16, () => { const x = one(twice.filter(p => reached(c, p))); return x && changed(c, x); }],
            [20, () => {
                const t = chance(85) ? anyObject() : "int", x = value(c, t), v = name("v");
                c.vars.push({ name: v, t });
                return plain(`${chance(70) ? "var" : TYPES[t]} ${v} = ${x.cs};`, e => { e.vars[v] = copied(x.ev(e)); });
            }],
            [26, () => {
                const t = chance(85) ? anyObject() : "int", to = place(c, t, 0, true), x = maybe(c, t);
                return to && (to.cs !== x.cs) && plain(`${to.cs} = ${x.cs};`, e => { given(to, x, e); });
            }],
            [12, () => {
                const to = place(c, "int", 0, true), x = int(c, 1), op = one(["+=", "-=", "++"]);
                if (to && chance(25)) { // What may be none, kept
                    const on = object(c, one(["G", "R"]), 2), f = on.t === "G" ? "v" : "n", kept = name("k"), or = number(), more = chance(40) ? small() : null;
                    return plain(`int? ${kept} = ${on.cs}?.${f}${more ? ` + ${more.cs}` : ""}; ${to.cs} = ${kept} ?? ${or.cs};`, e => { const o = on.ev(e), had = o === null ? null : more ? (o[f] + more.ev(e)) | 0 : o[f]; to.set(e, had ?? or.ev(e)); });
                }
                return to && plain(op === "++" ? `${to.cs}++;` : `${to.cs} ${op} ${x.cs};`, e => { const had = to.ev(e), by = op === "++" ? 1 : x.ev(e); to.set(e, (op === "-=" ? had - by : had + by) | 0); });
            }],
            [18, () => {
                const t = one(["LG", "LG", "LR", "LR", "LI", "LL", "LP"]), l = known(c, t), x = maybe(c, ELEMENT[t], 1);
                return plain(`${l.cs}.Add(${x.cs});`, e => { const list = of(l.ev(e)), v = copied(x.ev(e)); if (list.a.length > 12) stop("long"); list.a.push(v); touched(list); });
            }],
            [14, () => {
                const t = one(["LG", "LR", "LI", "LL", "LP"]), l = known(c, t), i = small(), x = maybe(c, ELEMENT[t], 1), way = pick(7);
                if (way === 2 && ["LL", "LP"].includes(t)) return null;
                return [
                    plain(`${l.cs}.RemoveAt(${i.cs});`, e => { const list = of(l.ev(e)); item(list, i.ev(e)); list.a.splice(i.ev(e), 1); touched(list); }),
                    plain(`${l.cs}.Insert(${i.cs}, ${x.cs});`, e => { const list = of(l.ev(e)), v = copied(x.ev(e)); if (i.ev(e) > list.a.length) stop("index"); list.a.splice(i.ev(e), 0, v); touched(list); }),
                    plain(`${l.cs}.Remove(${x.cs});`, e => { const list = of(l.ev(e)), at = list.a.indexOf(x.ev(e)); if (at >= 0) list.a.splice(at, 1), touched(list); }),
                    plain(`${l.cs}.Clear();`, e => { const list = of(l.ev(e)); list.a.length = 0; touched(list); }),
                    plain(`${l.cs}.Reverse();`, e => { const list = of(l.ev(e)); list.a.reverse(); touched(list); }),
                    plain(`${l.cs}.RemoveAt(${i.cs});`, e => { const list = of(l.ev(e)); item(list, i.ev(e)); list.a.splice(i.ev(e), 1); touched(list); }),
                    (() => { const from = object(c, t, 1); return plain(`${l.cs}.AddRange(${from.cs});`, e => { const list = of(l.ev(e)), more = [...of(from.ev(e)).a]; if (list.a.length + more.length > 12) stop("long"); list.a.push(...more.map(copied)); touched(list); }); })(),
                ][way];
            }],
            [5, () => {
                const t = one(["LG", "LR"]), l = known(c, t), x = name("x"), n = number(), f = t === "LG" ? "v" : "n", way = pick(2);
                return way ? plain(`${l.cs}.RemoveAll(${x} => ${x} == null || ${x}.${f} > ${n.cs});`, e => { const list = of(l.ev(e)); list.a = list.a.filter(o => o !== null && o[f] <= n.ev(e)); touched(list); })
                    : t === "LG" && plain(`${l.cs}.Sort((${x}, ${x}b) => (${x}?.v ?? 0) - (${x}b?.v ?? 0));`, e => { const list = of(l.ev(e)), key = o => (o === null ? 0 : o.v); if (new Set(list.a.map(key)).size < list.a.length) stop("alike"); list.a.sort((a, b) => key(a) - key(b)); touched(list); });
            }],
            [6, () => {
                const t = one(["MR", "MR", "ML"]), m = known(c, t), k = small(), v = name("v"), way = pick(3);
                if (way === 0) return plain(`${m.cs}.Remove(${k.cs});`, e => { touched(m.ev(e)).m.delete(k.ev(e)); });
                if (way === 1) { const x = maybe(c, ELEMENT[t], 1); return plain(`${m.cs}[${k.cs}] = ${x.cs};`, e => { const map = of(m.ev(e)); const o = x.ev(e); map.m.set(k.ev(e), o); touched(map); }); }
                const within = inside(c), body = (within.vars.push({ name: v, t: ELEMENT[t] }), some(within, 2, depth + 1));
                return { lines: [`if (${m.cs}.TryGetValue(${k.cs}, out var ${v}))`, "{", ...pad(written(body)), "}"], run: e => { const map = of(m.ev(e)); if (!map.m.has(k.ev(e))) return; e.vars[v] = map.m.get(k.ev(e)); return all(body)(e); } };
            }],
            [8, () => { const x = call(c, one(["void", "void", "G", "R", "LI", "int"]), 0); return x && plain(`${x.cs};`, e => { x.ev(e); }); }],
            [5, () => { const x = known(c, "G"), by = number(); return plain(`${x.cs}.Hit(${by.cs});`, e => { const o = of(x.ev(e)); o.v = (o.v + by.ev(e)) | 0; }); }],
            [6, () => {
                const t = one(["G", "G", "R", "LG", "LI", "P"]), x = place(c, t, 1, true), y = place(c, t, 1, true), way = pick(3);
                if (!x?.simple || !y?.simple || x.cs === y.cs) return null;
                if (way === 0) return plain(`(${x.cs}, ${y.cs}) = (${y.cs}, ${x.cs});`, e => { x.ev(e), y.ev(e); const a = copied(y.ev(e)), b = copied(x.ev(e)); x.set(e, a); y.set(e, b); });
                const v = name("v");
                return { lines: [`var ${v} = ${x.cs};`, `${x.cs} = ${y.cs};`, `${y.cs} = ${v};`], run: e => { const was = copied(x.ev(e)); x.set(e, copied(y.ev(e))); y.set(e, was); } };
            }],
            // `nums = new List<int>(nums);`: one of its own, of what may have another name too
            [12, () => {
                const t = one(["LI", "LI", "LG", "LR", "LL"]), to = place(c, t, 1, true), v = name("v"), first = pick(5), x = first === 2 && maker(c, t, 1), y = maybe(c, ELEMENT[t], 1), adds = chance(75), way = chance(70);
                if (!to?.simple) return null;
                // ...that something made just before has
                const box = first > 2 && { LI: one(["G", "LL"]), LG: "R" }[t], into = box && place(c, box, 1, true), f = { G: "tags", R: "gems" }[box];
                if (first > 2) {
                    if (!into?.simple || into.cs.startsWith(to.cs) || to.cs.startsWith(into.cs)) return null;
                    const made = box === "LL" ? `new List<List<int>> { ${to.cs} }` : `new ${TYPES[box]} { ${f} = ${to.cs} }`, own = { t, cs: f ? `${into.cs}.${f}` : `${into.cs}[0]`, ev: e => (f ? of(into.ev(e))[f] : item(into.ev(e), 0)), simple: true };
                    const then = chance(75) && changed(c, one([to, own]));
                    named(to), named(own);
                    return { lines: [`${into.cs} = ${made};`, `${to.cs} = ${way ? `new ${TYPES[t]}(${to.cs})` : `${to.cs}.ToList()`};`, ...(then ? then.lines : [])], run: e => {
                        const has = of(to.ev(e));
                        into.set(e, box === "LL" ? { T: "L", a: [has] } : { ...(box === "G" ? gem(0) : row(0)), [f]: has });
                        to.set(e, { T: "L", a: [...of(to.ev(e)).a] });
                        if (then) then.run(e);
                    } };
                }
                if (first) c.vars.push({ name: v, t });
                return { lines: [...(first === 1 ? [`var ${v} = ${to.cs};`] : first === 2 ? [`var ${v} = ${x.cs};`, `${to.cs} = ${v};`] : []), `${to.cs} = ${way ? `new ${TYPES[t]}(${to.cs})` : `${to.cs}.ToList()`};`, ...(adds ? [`${to.cs}.Add(${y.cs});`] : [])], run: e => {
                    if (first === 1) e.vars[v] = to.ev(e);
                    if (first === 2) e.vars[v] = x.ev(e), to.set(e, e.vars[v]);
                    to.set(e, { T: "L", a: [...of(to.ev(e)).a] });
                    if (!adds) return;
                    const list = of(to.ev(e)), more = y.ev(e);
                    if (list.a.length > 12) stop("long");
                    list.a.push(more), touched(list);
                } };
            }],
            // What a method gives back, changed by the name it gets
            [6, () => {
                const t = one(["G", "R", "LI", "LG"]), x = call(c, t, 0), v = name("v"), y = isList(t) ? maybe(c, ELEMENT[t], 1) : number(), f = t === "G" ? "v" : "n";
                if (!x) return null;
                c.vars.push({ name: v, t });
                return { lines: [`var ${v} = ${x.cs};`, isList(t) ? `${v}.Add(${y.cs});` : `${v}.${f} += ${y.cs};`], run: e => {
                    const it = of((e.vars[v] = x.ev(e)));
                    if (!isList(t)) return void (it[f] = (it[f] + y.ev(e)) | 0);
                    const more = y.ev(e);
                    if (it.a.length > 12) stop("long");
                    it.a.push(more), touched(it);
                } };
            }],
            [3, () => {
                const t = one(["G", "R"]), to = place(c, t, 1, true), x = object(c, t, 1);
                return to && plain(`${to.cs} ??= ${x.cs};`, e => { if (to.ev(e) === null) to.set(e, x.ev(e)); });
            }],
            [10, () => {
                if (depth > 1) return null;
                const test = bool(c, 1), then = inside(c), other = inside(c), a = some(then, 2, depth + 1), b = chance(35) ? some(other, 2, depth + 1) : null;
                return { lines: [`if (${test.cs})`, "{", ...pad(written(a)), "}", ...(b ? ["else", "{", ...pad(written(b)), "}"] : [])], run: e => (test.ev(e) ? all(a)(e) : b ? all(b)(e) : undefined) };
            }],
            [9, () => {
                if (depth > 1) return null;
                const t = one(["LG", "LG", "LR", "LR", "LI", "LL", "LP", "AG"]), l = known(c, t), v = name("v"), c2 = inside(c, { loop: true });
                c2.vars.push({ name: v, t: ELEMENT[t], fixed: true });
                const body = some(c2, 3, depth + 1);
                return { lines: [`foreach (var ${v} in ${l.cs})`, "{", ...pad(written(body)), "}"], run: e => {
                    const list = of(l.ev(e)), times = list.times;
                    for (let i = 0; i < list.a.length; i++) {
                        turn(e);
                        e.vars[v] = copied(list.a[i]);
                        const end = all(body)(e);
                        if (end?.end === "break") return;
                        if (end?.end === "return") return end;
                        if (list.times !== times) stop("changed");
                    }
                } };
            }],
            [12, () => {
                if (depth > 1) return null;
                const t = one(["LG", "LR", "LI"]), l = place(c, t, 2), v = name("i"), down = chance(40), c2 = inside(c, { loop: true });
                if (!l?.simple) return null;
                c2.vars.push({ name: v, t: "int", fixed: true });
                const o = name("v"), body = (c2.vars.push({ name: o, t: ELEMENT[t] }), some(c2, 3, depth + 1));
                // ...which once has another list there, or one of another length
                const whole = [l, l.in].filter(p => p?.set), once = chance(65) && small(), to = once && whole.length && chance(50) && one(whole), x = once && maybe(c, to ? to.t : ELEMENT[t], 1);
                if (once && to?.cs !== x.cs) body.splice(pick(body.length + 1), 0, to ? plain(`if (${v} == ${once.cs}) ${to.cs} = ${x.cs};`, e => { if (e.vars[v] === once.ev()) given(to, x, e); })
                    : chance(50) ? plain(`if (${v} == ${once.cs}) ${l.cs}.Add(${x.cs});`, e => { if (e.vars[v] === once.ev()) { const list = of(l.ev(e)); if (list.a.length > 12) stop("long"); list.a.push(copied(x.ev(e))); touched(list); } })
                        : plain(`if (${v} == ${once.cs}) ${l.cs}.RemoveAt(0);`, e => { if (e.vars[v] === once.ev()) { const list = of(l.ev(e)); item(list, 0); list.a.shift(); touched(list); } }));
                return { lines: [down ? `for (int ${v} = ${l.cs}.Count - 1; ${v} >= 0; ${v}--)` : `for (int ${v} = 0; ${v} < ${l.cs}.Count; ${v}++)`, "{", `    var ${o} = ${l.cs}[${v}];`, ...pad(written(body)), "}"], run: e => {
                    for (let i = down ? of(l.ev(e)).a.length - 1 : 0; down ? i >= 0 : i < of(l.ev(e)).a.length; i += down ? -1 : 1) {
                        turn(e);
                        e.vars[v] = i, e.vars[o] = item(l.ev(e), i);
                        const end = all(body)(e);
                        if (end?.end === "break") return;
                        if (end?.end === "return") return end;
                    }
                } };
            }],
            [3, () => {
                if (depth > 1) return null;
                const v = name("i"), c2 = inside(c, { loop: true }), most = 1 + pick(3), first = chance(50), body = some(c2, 2, depth + 1);
                return { lines: [`int ${v} = 0;`, ...(first ? ["do"] : [`while (${v}++ < ${most})`]), "{", ...pad(written(body)), first ? `} while (++${v} < ${most});` : "}"], run: e => {
                    for (let i = 0; i < most; i++) {
                        turn(e);
                        const end = all(body)(e);
                        if (end?.end === "break") return;
                        if (end?.end === "return") return end;
                    }
                } };
            }],
            [3, () => {
                if (depth > 1) return null;
                const on = int(c, 1), ways = [pick(3), 3 + pick(3)].map(n => ({ n, body: some(inside(c, { loop: false }), 2, depth + 1) })), or = some(inside(c, { loop: false }), 1, depth + 1);
                return { lines: [`switch (${on.cs})`, "{", ...ways.flatMap(w => [`    case ${w.n}:`, "    {", ...pad(pad(written(w.body))), "        break;", "    }"]), "    default:", "    {", ...pad(pad(written(or))), "        break;", "    }", "}"],
                    run: e => { const n = on.ev(e); return all(ways.find(w => w.n === n)?.body ?? or)(e); } };
            }],
            [3, () => { if (!c.loop || !depth) return null; const test = bool(c, 1), end = one(["break", "continue"]); return plain(`if (${test.cs}) ${end};`, e => (test.ev(e) ? { end } : undefined)); }],
            [3, () => { if (!c.gives || !depth) return null; const x = c.gives === "void" ? null : maybe(c, c.gives, 1), test = bool(c, 1); return plain(`if (${test.cs}) return${x ? " " + x.cs : ""};`, e => (test.ev(e) ? { end: "return", value: x && copied(x.ev(e)) } : undefined)); }],
            [3, () => {
                const p = place(c, "P", 1, true), v = name("v");
                if (!p?.simple) return null;
                const c2 = inside(c);
                c2.vars.push({ name: v, t: "P" });
                const body = some(c2, 2, depth + 1);
                if (body.some(s => s.lines.some(l => /\bbreak;|\bcontinue;|\breturn\b/.test(l)))) return null;
                c.vars.push({ name: v, t: "P" });
                return { lines: [`var ${v} = ${p.cs};`, "{", ...pad(written(body)), "}", `${p.cs} = ${v};`], run: e => { e.vars[v] = copied(p.ev(e)); const end = all(body)(e); p.set(e, copied(e.vars[v])); return end; } };
            }],
        ], "statement");
    }

    // --- The program
    const state = { self: { a: 1, b: 2, gem: null, gem2: null, row: null, row2: null, pair: pair(), pair2: pair(), gems: { T: "L", a: [] }, gems2: { T: "L", a: [] }, rows: { T: "L", a: [] }, rows2: { T: "L", a: [] },
        pairs: { T: "L", a: [] }, nums: { T: "L", a: [3, 4] }, nums2: { T: "L", a: [] }, lists: { T: "L", a: [] }, by: { T: "M", m: new Map() }, named: { T: "M", m: new Map() }, all: { T: "L", a: [null, null, null] } } };
    // Statements that run to their end where the program is by then
    function held(c, e, many) {
        const out = [];
        for (let tries = 0; out.length < many && tries < many * 12; tries++) {
            const c2 = inside(c), s = statement(c2);
            if (!s) continue;
            const was = again({ self: state.self, vars: e.vars });
            const going = { ...was, turns: 0 };
            try { s.run(going); } catch (error) { if (error instanceof Stop) continue; throw error; }
            state.self = going.self, e.vars = going.vars, c.vars = c2.vars;
            out.push(s);
        }
        return out;
    }
    // Methods that give back what has a name already, by itself or after a change, and that put what they're given somewhere
    for (let n = pick(4); n--;) {
        const t = one(["G", "G", "G", "R", "R", "LI", "LG", "LR"]), p = { name: name("p"), t }, way = pick(5), c = { vars: way === 0 ? [] : way === 1 ? [{ ...p, t: "L" + t }] : [p], gives: t };
        if (way === 1 && !ELEMENT["L" + t]) continue;
        const has = way === 0 || way === 4 ? place({ vars: [] }, t, 1) : way === 1 ? { t, cs: `${p.name}[^1]`, ev: e => { const l = of(e.vars[p.name]); return item(l, l.a.length - 1); } } : { t, cs: p.name, ev: e => e.vars[p.name], simple: true };
        const to = way > 2 && place({ vars: [] }, t, 1, true), then = chance(50) && has && changed(c, has);
        if (!has || (way > 2 && (!to || to.cs === has.cs))) continue;
        const gives = way !== 3, body = [...(to ? [plain(`${to.cs} = ${p.name};`, e => { given(to, { ev: e => e.vars[p.name] }, e); })] : []), ...(then ? [then] : [])];
        if (!body.length && !gives) continue;
        const run = all(body);
        methods.push({ name: name("M"), t: gives ? t : "void", params: c.vars.map(({ name, t }) => ({ name, t, way: "" })), still: false, run: e => { run(e); return { end: "return", value: gives ? has.ev(e) : null }; }, lines: [...written(body), ...(gives ? [`return ${has.cs};`] : [])] });
    }
    for (let n = pick(4); n--;) {
        const params = Array.from({ length: pick(4) }, () => ({ name: name("p"), t: one(["G", "G", "R", "LG", "LI", "LR", "int", "P"]), way: chance(18) ? "ref" : "" }));
        const t = one(["void", "void", "G", "G", "R", "int", "LI", "LG"]), still = chance(15);
        const c = { vars: params.map(p => ({ name: p.name, t: p.t, way: p.way })), gives: t, still };
        const body = some(c, 3, 0), end = t === "void" ? null : maybe(c, t, 1);
        const run = all(body);
        methods.push({ name: name("M"), t, params, still, run: e => { const ended = run(e); return ended?.end === "return" ? ended : { end: "return", value: end && copied(end.ev(e)) }; },
            lines: [...written(body), ...(end ? [`return ${end.cs};`] : [])] });
    }
    const first = ["gem = new AnyGem(5);", "gem2 = new AnyGem(7);", "row = new AnyRow { n = 1, gem = gem };", "row2 = new AnyRow { n = 2, gem = gem2 };", "gems.Add(gem);", "gems.Add(new AnyGem(9));", "rows.Add(row);", "rows.Add(row2);", "lists.Add(nums);", "by[1] = row;", "named[1] = nums;", "all[0] = gem;",
        "pair.gem = gem;", "pair.list = nums;", "pairs.Add(pair);", "rows2 = rows;", "if (row != null) row.next = row2;", "if (row2 != null) row2.next = row;", "if (gem != null) gem.home = row;"].filter(() => chance(75));
    const s = state.self;
    for (const line of first) ({ gem: () => { s.gem = gem(5); }, gem2: () => { s.gem2 = gem(7); }, row: () => { s.row = { ...row(1), gem: s.gem }; }, row2: () => { s.row2 = { ...row(2), gem: s.gem2 }; } }[line.split(" ")[0]] ?? (() => {
        if (line.startsWith("if (row !=")) { if (s.row) s.row.next = s.row2; }
        else if (line.startsWith("if (row2")) { if (s.row2) s.row2.next = s.row; }
        else if (line.startsWith("if (gem")) { if (s.gem) s.gem.home = s.row; }
        else if (line === "gems.Add(gem);") s.gems.a.push(s.gem);
        else if (line.startsWith("gems.Add(new")) s.gems.a.push(gem(9));
        else if (line === "rows.Add(row);") s.rows.a.push(s.row);
        else if (line === "rows.Add(row2);") s.rows.a.push(s.row2);
        else if (line.startsWith("lists")) s.lists.a.push(s.nums);
        else if (line.startsWith("by")) s.by.m.set(1, s.row);
        else if (line.startsWith("named")) s.named.m.set(1, s.nums);
        else if (line.startsWith("all")) s.all.a[0] = s.gem;
        else if (line.startsWith("pair.gem")) s.pair.gem = s.gem;
        else if (line.startsWith("pair.list")) s.pair.list = s.nums;
        else if (line.startsWith("pairs")) s.pairs.a.push({ ...s.pair });
        else s.rows2 = s.rows;
    }))();
    const steps = [];
    const waits = chance(25), vars = {}, over = { vars: [] };
    for (let n = 2 + pick(3); n--;) {
        const c = waits ? over : { vars: [] }, e = { vars: waits ? vars : {} };
        if (waits) e.vars = over.now ?? {};
        steps.push(held(c, e, 1 + pick(4)));
        if (waits) over.now = e.vars;
    }
    return { first, methods: methods.map(({ name, t, params, still, lines }) => ({ name, t, params, still, lines })), waits, steps: steps.map(list => list.map(s => s.lines)) };
}

// ---------------------------------------------------------------------------

// What tells a program's state, and what shows which of its names are one object's
const TELL = `    static int Way(AnyRow r) { int sum = 0; for (int i = 0; i < 5 && r != null; i++) { sum = (sum * 7 + r.n * 5 + (r.gem == null ? 1 : r.gem.v)) % 100003; r = r.next; } return sum; }
    static int G(AnyGem g) => g == null ? -1 : ((g.v * 31 + L(g.tags)) % 100003 * 31 + Way(g.home)) % 100003;
    static int L(List<int> l) { int sum = l.Count; foreach (var n in l) sum = (sum * 7 + n) % 100003; return sum; }
    static int LG(List<AnyGem> l) { int sum = l.Count; foreach (var g in l) sum = (sum * 7 + G(g)) % 100003; return sum; }
    static int R(AnyRow r) => r == null ? -1 : ((((r.n * 31 + G(r.gem)) % 100003 * 31 + G(r.spare)) % 100003 * 31 + LG(r.gems)) % 100003 * 31 + Way(r.next)) % 100003;
    static int LR(List<AnyRow> l) { int sum = l.Count; foreach (var r in l) sum = (sum * 7 + R(r)) % 100003; return sum; }
    static int P(AnyPair p) => ((p.n * 31 + G(p.gem)) % 100003 * 31 + L(p.list)) % 100003;
    void Tell()
    {
        int sum = pairs.Count;
        foreach (var p in pairs) sum = (sum * 7 + P(p)) % 100003;
        int some = lists.Count;
        foreach (var l in lists) some = (some * 7 + L(l)) % 100003;
        int keyed = by.Count;
        for (int k = 0; k < 3; k++) if (by.TryGetValue(k, out var r)) keyed = (keyed * 7 + k + R(r)) % 100003;
        int called = named.Count;
        for (int k = 0; k < 3; k++) if (named.TryGetValue(k, out var l)) called = (called * 7 + k + L(l)) % 100003;
        int parts = all.Length;
        foreach (var g in all) parts = (parts * 7 + G(g)) % 100003;
        Say($"{a} {b} gems {G(gem)} {G(gem2)} {LG(gems)} {LG(gems2)} {parts} rows {R(row)} {R(row2)} {LR(rows)} {LR(rows2)} {keyed} pairs {P(pair)} {P(pair2)} {sum} nums {L(nums)} {L(nums2)} {some} {called}");
    }
    static void Mark(AnyGem g, int by) { if (g == null) return; g.v = (g.v * 3 + by) % 100003; g.tags.Add(by); if (g.home != null) g.home.n = (g.home.n + by) % 100003; }
    static void Mark(AnyRow r, int by) { if (r == null) return; r.n = (r.n * 3 + by) % 100003; Mark(r.gem, by + 1); Mark(r.spare, by + 2); foreach (var g in r.gems) Mark(g, by + 3); r.gems.Add(r.gem); if (r.next != null) { r.next.n = (r.next.n * 5 + by) % 100003; Mark(r.next.gem, by + 4); } }
    void Marks()
    {
        Mark(gem, 1); Mark(gem2, 2); Mark(row, 3); Mark(row2, 4); Mark(pair.gem, 5); Mark(pair2.gem, 6);
        foreach (var g in gems) Mark(g, 7);
        gems.Add(gem2);
        foreach (var g in gems2) Mark(g, 8);
        gems2.Add(gem);
        foreach (var r in rows) Mark(r, 9);
        rows.Add(row2);
        foreach (var r in rows2) Mark(r, 10);
        rows2.Add(row);
        nums.Add(11);
        nums2.Add(12);
        pair.list.Add(13);
        pair2.list.Add(14);
        foreach (var l in lists) l.Add(15);
        foreach (var p in pairs) { Mark(p.gem, 16); p.list.Add(17); }
        foreach (var g in all) Mark(g, 18);
        for (int k = 0; k < 3; k++) if (by.TryGetValue(k, out var r)) Mark(r, 19);
        for (int k = 0; k < 3; k++) if (named.TryGetValue(k, out var l)) l.Add(20);
    }
`;

// The classes of all of them, which are one game's: a few hundred programs would otherwise be thousands of types
export const common = `public class AnyGem : object { public int v; public List<int> tags = new List<int>(); public AnyRow home; public AnyGem() { } public AnyGem(int v) { this.v = v; } public int Hit(int by) { v += by; return v; } public AnyGem Or(AnyGem other) { v++; return other; } public AnyRow And(AnyRow other) { v++; return other; } }
public class AnyRow : object { public int n; public AnyGem gem; public AnyGem spare; public List<AnyGem> gems = new List<AnyGem>(); public AnyRow next; }
public struct AnyPair { public int n; public AnyGem gem; public List<int> list; }
`;

export function source({ first, methods, waits, steps }) {
    const put = (lines, by) => lines.map(l => " ".repeat(by) + l).join("\n");
    const params = m => m.params.map(p => `${p.way ? p.way + " " : ""}${TYPES[p.t]} ${p.name}`).join(", ");
    const last = ["Tell();", "Marks();", "Tell();"];
    const turns = waits
        ? `    async PurrTask Later()\n    {\n${put(steps.flatMap((s, i) => [...(i ? ["await Wait.Ticks(1);"] : []), ...s.flat(), "Tell();"]), 8)}\n${put(last, 8)}\n    }\n`
        : `    int step;\n    [Simulate] void Step()\n    {\n${put(steps.flatMap((s, i) => [`${i ? "else " : ""}if (step == ${i})`, "{", ...pad4(s.flat()), "    Tell();", "}"]), 8)}\n${put([`else if (step == ${steps.length})`, "{", ...pad4(last), "}", "step++;"], 8)}\n    }\n`;
    return `public class It
{
${Object.keys(FIELDS).map(f => `    ${f === "all" ? "[Length(3)] " : ""}public ${TYPES[FIELDS[f]]} ${f}${{ a: " = 1", b: " = 2", pair: " = new AnyPair { list = new List<int>() }", pair2: " = new AnyPair { list = new List<int>() }", nums: " = new List<int> { 3, 4 }", all: " = new AnyGem[3]" }[f] ?? (isList(FIELDS[f]) || isMap(FIELDS[f]) ? ` = new ${TYPES[FIELDS[f]]}()` : "")};`).join("\n")}
${TELL}${methods.map(m => `    ${m.still ? "static " : ""}${TYPES[m.t]} ${m.name}(${params(m)})\n    {\n${put(m.lines, 8)}\n    }\n`).join("")}${turns}    void Run()
    {
${put([...first, "Tell();", ...(waits ? ["Later();"] : [])], 8)}
    }
}
`;
}
const pad4 = lines => lines.map(l => "    " + l);

// The programs with a statement less
export function smaller(body) {
    const out = [];
    body.steps.forEach((step, i) => {
        if (body.steps.length > 1) out.push({ ...body, steps: body.steps.filter((_, n) => n !== i) });
        step.forEach((_, k) => out.push({ ...body, steps: body.steps.map((s, n) => (n === i ? s.filter((_, m) => m !== k) : s)) }));
    });
    body.first.forEach((_, i) => out.push({ ...body, first: body.first.filter((_, n) => n !== i) }));
    body.methods.forEach((m, i) => out.push({ ...body, methods: body.methods.filter((_, n) => n !== i) }));
    return out;
}

export function objects(seed, count) {
    return Array.from({ length: count }, (_, i) => ({ name: "Any" + i, seed: seed + i, body: program(randomOf(seed + i)) }));
}
