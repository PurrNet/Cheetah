// Random programs over lists, maps and objects, for the proof of which places keep objects nobody else keeps
// (compiler/src/sharing.h). Each runs twice, here: as C#, GDScript and TypeScript mean it, where every name is the object's,
// and as the proof says it can be kept, where a place it proved holds its object inline, a name for one is the place's own,
// and only the others hold handles. Another answer is a wrong proof.
//
//   node compiler/tests/sharing_fuzz.mjs --purrc <purrc> --work <folder> [--from <seed>] [--count <n>] [--small] [--teeth]
//
// --small  programs of a few lines, where less hides a mistake
// --teeth  also takes each place found to be kept twice for proved, and says how many of those give another answer: a few
//          must, or this finds nothing
import { spawn } from "node:child_process";
import { existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { join } from "node:path";

const option = name => { const at = process.argv.indexOf("--" + name); return at < 0 ? undefined : process.argv[at + 1] ?? ""; };
const [SMALL, TEETH] = ["--small", "--teeth"].map(name => process.argv.includes(name));

// purrc's word on one game's places, or what it refuses
const prove = (file, out) => new Promise(done => {
    mkdirSync(out, { recursive: true });
    const json = join(out, "sharing.json");
    rmSync(json, { force: true });
    const run = spawn(option("purrc"), [file, "-o", out, "--sharing", json], { windowsHide: true });
    let said = "";
    for (const stream of [run.stdout, run.stderr]) stream.setEncoding("utf8").on("data", text => { said += text; });
    run.on("error", e => done({ failed: String(e) }));
    run.on("close", () => done(existsSync(json) ? { said: JSON.parse(readFileSync(json, "utf8")) } : { failed: said }));
});

const TYPES = { L: "List<int>", I: "Item", LI: "List<Item>", LL: "List<List<int>>", MI: "Map<int, Item>" };
const FIELDS = { a: "L", b: "L", bag: "LI", chest: "LI", best: "I", rest: "I", rows: "LL", by: "MI" };
const inner = { LI: "I", LL: "L", MI: "I" };

function make(seed) {
    let state = seed * 2654435761 >>> 0 || 1;
    const rnd = n => { state ^= state << 13; state >>>= 0; state ^= state >>> 17; state ^= state << 5; state >>>= 0; return state % n; };
    const pick = list => list[rnd(list.length)];
    let names = 0;
    const fns = [];
    const small = SMALL, count = small ? rnd(3) : rnd(5);
    // Later ones may call those before
    function places(env, t, depth = 0) { // Every way to say an object of the type, by place
        const out = [];
        for (const v of env.vars) if (v.t === t) out.push({ k: "var", id: v.id, t, mut: v.mut });
        if (env.c) for (const [f, ft] of Object.entries(FIELDS)) if (ft === t) out.push({ k: "field", f, t, mut: true });
        if (depth < 2) {
            const holderT = t === "I" ? "LI" : t === "L" ? "LL" : null;
            if (holderT) for (const h of places(env, holderT, depth + 1)) out.push({ k: "at", of: h, i: rnd(3) ? 0 : rnd(2) + 1, t, mut: h.mut });
            if (t === "I") for (const h of places(env, "MI", depth + 1)) out.push({ k: "at", of: h, i: rnd(3), t, mut: h.mut });
            if (t === "L") for (const h of places(env, "I", depth + 1)) out.push({ k: "mods", of: h, t, mut: h.mut });
        }
        return out;
    }
    const place = (env, t, mut) => { const inList = p => p.k === "at" || (p.k === "mods" && inList(p.of)); const all = places(env, t).filter(p => (!mut || p.mut) && (mut !== "handed" || !inList(p))); if (!all.length) return null; const locals = all.filter(p => p.k === "var"); return locals.length && rnd(2) ? pick(locals) : pick(all); };
    const cond = env => (env.loop && rnd(2) ? { k: "turn", id: env.loop, n: rnd(2) } : { k: "flag", n: rnd(4), c: env.c });
    function fresh(env, t, depth) {
        if (t === "L") return { k: "list", t, items: Array.from({ length: rnd(3) }, () => rnd(9)) };
        if (t === "I") return { k: "item", t, n: rnd(9), mods: rnd(3) || depth > 1 ? fresh(env, "L", 9) : expr(env, "L", depth + 1) };
        return { k: "objs", t, items: Array.from({ length: rnd(3) }, () => fresh(env, inner[t], 9)) }; // (A map's keys are 0 on)
    }
    function call(env, t) {
        const able = fns.filter(f => (t === undefined || f.ret === t) && (!f.c || env.c));
        if (!able.length) return null;
        const f = pick(able), args = [];
        for (const p of f.params) {
            const a = p.mut ? place(env, p.t, "handed") : expr(env, p.t, 1);
            if (!a) return null;
            args.push(a);
        }
        return { k: "call", f, args, t: f.ret };
    }
    function expr(env, t, depth = 0) {
        const r = rnd(20);
        if (r < 5) return fresh(env, t, depth);
        if (r < 7) { const p = place(env, t); if (p) return { k: "copy", of: p, t }; }
        if (r === 7 && t === "L") { const p = place(env, "I"); if (p) return { k: "mine", of: p, t }; }
        if (r < 10 && depth < 2) { const c = call(env, t); if (c) return c; }
        if (r < 11 && depth < 2) { const x = place(env, t), y = place(env, t); if (x && y) return { k: "either", test: cond(env), a: x, b: y, t }; }
        return place(env, t) ?? fresh(env, t, depth);
    }
    const type = () => pick(["L", "L", "I", "I", "I", "LI", "LL", "MI"]);
    function edit(env) {
        const t = pick(["L", "I", "I"]), p = place(env, t, true);
        if (!p) return null;
        return t === "L" ? { k: "push", of: p, n: rnd(9) } : { k: "bump", of: p, n: rnd(9) + 1 };
    }
    function stmt(env, depth) {
        const r = rnd(26);
        if (r === 24) { const of = place(env, "I", "handed"); return of && { k: "take", of, v: expr(env, "L", 1) }; }
        if (r === 25 && depth < 2) {
            const of = place(env, "MI"), id = "v" + names++;
            return of && { k: "tryget", id, of, i: rnd(3), body: block({ ...env, vars: [...env.vars, { id, t: "I", mut: false, param: true }] }, depth + 1) };
        }
        if (r < 5) { const t = type(), v = { id: "v" + names++, t, mut: true }, s = { k: "var", id: v.id, t, v: expr(env, t) }; env.vars.push(v); return s; }
        if (r < 8) return edit(env);
        if (r < 12) { // Into a place, or a local
            const t = type(), into = place(env, t, true);
            if (!into || (into.k === "var" && !env.vars.find(v => v.id === into.id).local && env.vars.find(v => v.id === into.id).param)) return null;
            return { k: "set", into, v: expr(env, t) };
        }
        if (r < 15) { const t = pick(["LI", "LI", "LL"]), of = place(env, t, true); return of && { k: rnd(5) ? "add" : "insert", of, v: expr(env, inner[t]) }; }
        if (r < 16) { const of = place(env, pick(["LI", "LL", "MI"]), true); return of && { k: rnd(3) ? "remove" : "clear", of }; }
        if (r < 18 && depth < 2) return { k: "if", test: cond(env), a: block(env, depth + 1), b: rnd(2) ? block(env, depth + 1) : null };
        if (r < 19 && depth < 2) { const id = "i" + names++; return { k: "for", id, body: block({ ...env, loop: id }, depth + 1) }; }
        if (r < 20 && depth < 2) {
            const of = place(env, "LI");
            if (!of) return null;
            const id = "v" + names++;
            return { k: "each", id, of, t: "I", body: block({ ...env, vars: [...env.vars, { id, t: "I", mut: false, param: true }] }, depth + 1) };
        }
        if (r < 23) { const c = call(env); return c && { k: "do", c }; }
        const p = place(env, pick(["L", "I", "LI"]));
        return p && { k: "say", of: p };
    }
    function block(env, depth) {
        const own = { ...env, vars: [...env.vars] }, out = [];
        for (let i = 1 + rnd(depth ? 3 : 8); i > 0; i--) { const s = stmt(own, depth); if (s) out.push(s); }
        if (env.ret && depth && !rnd(6)) out.push({ k: "return", v: expr(own, env.ret) });
        return out;
    }
    for (let i = 0; i < count; i++) {
        const ret = rnd(3) ? type() : null, params = Array.from({ length: small ? 1 + rnd(2) : rnd(3) }, () => ({ id: "p" + names++, t: type(), mut: rnd(3) > 0, param: true }));
        const c = rnd(3) > 0, env = { vars: [...params], c, ret };
        const body = [];
        for (let k = small ? rnd(3) : 1 + rnd(4); k > 0; k--) { const s = stmt(env, 0); if (s) body.push(s); }
        if (ret) body.push({ k: "return", v: expr(env, ret) });
        fns.push({ name: "F" + i, params, c, ret, body });
    }
    const env = { vars: [], c: true };
    const main = [];
    for (const [f, t] of Object.entries(FIELDS)) if (rnd(8)) {
        const v = t === "L" ? { k: "list", t, items: [1, 2] } : t === "I" ? { k: "item", t, n: 1, mods: { k: "list", t: "L", items: [3] } }
            : { k: "objs", t, items: [0, 1, 2].map(n => (t === "LL" ? { k: "list", t: "L", items: [n] } : { k: "item", t: "I", n, mods: { k: "list", t: "L", items: [n] } })) };
        main.push({ k: "set", into: { k: "field", f, t }, v });
    }
    for (let k = small ? 2 + rnd(4) : 4 + rnd(8); k > 0; k--) { const s = stmt(env, 0); if (s) main.push(s); }
    return { fns, main };
}

function text({ fns, main }) {
    const test = c => (c.k === "turn" ? `${c.id} == ${c.n}` : c.c ? `c.flag > ${c.n}` : `Flag() > ${c.n}`);
    const x = e => {
        switch (e.k) {
        case "var": return e.id;
        case "field": return "c." + e.f;
        case "at": return `${x(e.of)}[${e.i}]`;
        case "mods": return x(e.of) + ".mods";
        case "list": return `[${e.items.join(", ")}]`;
        case "objs": return `[${e.items.map((i, n) => (e.t === "MI" ? n + ": " : "") + x(i)).join(", ")}]`;
        case "mine": return x(e.of) + ".Mine()";
        case "item": return `Item { n = ${e.n}, mods = ${x(e.mods)} }`;
        case "copy": return x(e.of) + ".Copy()";
        case "either": return `(${test(e.test)} ? ${x(e.a)} : ${x(e.b)})`;
        case "call": return `${e.f.name}(${[...(e.f.c ? ["c"] : []), ...e.args.map(x)].join(", ")})`;
        }
    };
    const lines = (body, pad) => body.map(s => {
        switch (s.k) {
        case "var": return `${pad}mut ${TYPES[s.t]} ${s.id} = ${x(s.v)};\n`;
        case "push": return `${pad}${x(s.of)}.Add(${s.n});\n`;
        case "bump": return `${pad}${x(s.of)}.n += ${s.n};\n`;
        case "set": return `${pad}${x(s.into)} = ${x(s.v)};\n`;
        case "add": return `${pad}${x(s.of)}.Add(${x(s.v)});\n`;
        case "insert": return `${pad}${x(s.of)}.Insert(0, ${x(s.v)});\n`;
        case "remove": return `${pad}${x(s.of)}.${s.of.t === "MI" ? "Remove" : "RemoveAt"}(0);\n`;
        case "take": return `${pad}${x(s.of)}.Take(${x(s.v)});\n`;
        case "tryget": return `${pad}if (${x(s.of)}.TryGet(${s.i}, out var ${s.id}))\n${pad}{\n${lines(s.body, pad + "    ")}${pad}}\n`;
        case "clear": return `${pad}${x(s.of)}.Clear();\n`;
        case "if": return `${pad}if (${test(s.test)})\n${pad}{\n${lines(s.a, pad + "    ")}${pad}}\n` + (s.b ? `${pad}else\n${pad}{\n${lines(s.b, pad + "    ")}${pad}}\n` : "");
        case "for": return `${pad}for (int ${s.id} = 0; ${s.id} < 2; ${s.id}++)\n${pad}{\n${lines(s.body, pad + "    ")}${pad}}\n`;
        case "each": return `${pad}foreach (var ${s.id} in ${x(s.of)})\n${pad}{\n${lines(s.body, pad + "    ")}${pad}}\n`;
        case "do": return `${pad}${x(s.c)};\n`;
        case "say": return `${pad}Debug.Log($"{${x(s.of)}.${s.of.t === "I" ? "n" : "count"}}");\n`;
        case "return": return `${pad}return ${x(s.v)};\n`;
        }
    }).join("");
    return `struct Item\n{\n    int n; List<int> mods;\n    mut void Take(List<int> x) { mods = x; }\n    List<int> Mine() { return mods; }\n}\ncomponent C\n{\n    int flag;\n${Object.entries(FIELDS).map(([f, t]) => `    ${TYPES[t]} ${f};\n`).join("")}}\nint Flag() given (C c) { return c.flag; }\nscene Main { }\nevent(EarlySpawned) Setup(with Main) { Spawn(C); }\n\n`
        + fns.map(f => `${f.ret ? TYPES[f.ret] : "void"} ${f.name}(${[...(f.c ? ["mut C c"] : []), ...f.params.map(p => `${p.mut ? "mut " : ""}${TYPES[p.t]} ${p.id}`)].join(", ")})\n{\n${lines(f.body, "    ")}}\n\n`).join("")
        + `event(Spawned) Go(mut C c)\n{\n${lines(main, "    ")}}\n`;
}

// Runs it. `twice(place)`: whether a place holds handles; without it everything does
function play({ fns, main }, flag, twice) {
    const out = [], ref = !twice, is = p => ref || twice(p);
    let steps = 0;
    class Stop extends Error {}
    const get = r => {
        if (!r.base) return r.obj;
        const b = get(r.base), v = r.i === undefined ? b[r.f] : b.v[r.i];
        if (v === undefined) throw new Stop();
        return v;
    };
    const clone = o => (o.t === "L" ? { t: "L", v: [...o.v] } : o.t === "I" ? { t: "I", n: o.n, mods: is("Item.mods") ? o.mods : clone(o.mods) }
        : { t: o.t, by: o.by, v: o.v.map(e => (ref || o.by || !e ? e : clone(e))) });
    const shallow = o => (o.t === "L" ? clone(o) : o.t === "I" ? { t: "I", n: o.n, mods: is("Item.mods") ? o.mods : clone(o.mods) } : { t: o.t, by: o.by, v: o.v.map(e => (ref || o.by || !e ? e : clone(e))) });
    // The object as a place keeps it. `box`: what's a local's own is handed on whole
    const keep = (r, handles, name) => {
        const o = get(r);
        const kept = ref ? o : handles ? (r.base && !r.box ? clone(o) : o) : clone(o);
        if (!ref && inner[kept.t] && name) {
            const by = twice(name + "[]");
            if (kept.by !== undefined && kept.by !== by && kept.v.length) out.push(`!insides of ${name}`);
            kept.by = by;
        }
        return kept;
    };
    const blank = t => (t === "I" ? { t, n: 0, mods: { t: "L", v: [] } } : { t, v: [] });
    const c = { flag };
    for (const [f, t] of Object.entries(FIELDS)) { c[f] = blank(t); if (inner[t] && !ref) c[f].by = twice(`C.${f}[]`); }
    const cr = { obj: c };
    const test = (t, env) => (t.k === "turn" ? env.get(t.id) === t.n : c.flag > t.n);
    function ev(e, env) {
        if (++steps > 20000) throw new Stop();
        switch (e.k) {
        case "var": return env.get(e.id);
        case "field": return is("C." + e.f) ? { obj: c[e.f], held: true } : { base: cr, f: e.f };
        case "at": {
            const l = ev(e.of, env), o = get(l);
            if (o.v[e.i] === undefined) throw new Stop();
            return ref || o.by !== false ? { obj: o.v[e.i], held: true } : { base: l, i: e.i };
        }
        case "mods": { const l = ev(e.of, env); return is("Item.mods") ? { obj: get(l).mods, held: true } : { base: l, f: "mods" }; }
        case "list": return { obj: { t: "L", v: [...e.items] } };
        case "objs": return { obj: { t: e.t, v: e.items.map(i => get(ev(i, env))) } };
        case "item": { const m = ev(e.mods, env); return { obj: { t: "I", n: e.n, mods: keep(m, is("Item.mods")) } }; }
        case "copy": return { obj: shallow(get(ev(e.of, env))) };
        case "mine": { const l = ev(e.of, env); return is("Item.mods") ? { obj: get(l).mods, held: true } : { base: l, f: "mods" }; }
        case "either": return test(e.test, env) ? ev(e.a, env) : ev(e.b, env);
        case "call": {
            const args = e.args.map(a => ev(a, env)), own = new Map();
            e.f.params.forEach((p, i) => own.set(p.id, args[i]));
            const r = run(e.f.body, own);
            if (!r) return null;
            if (!r.v.box) return r.v;
            const given = get(r.v); // A function is compiled for each way its lists are kept, as a generic one is
            if (given.by === false) given.by = undefined;
            return { obj: given };
        }
        }
    }
    function bind(id, r, env) { // A local's name
        if (ref || r.base) { env.set(id, r); return; }
        // Its own object, or a handle: in its slot unless that is one of the store's
        const o = r.obj, handles = twice(id);
        if (inner[o.t]) { const by = twice(id + "[]"); if (by !== undefined && o.by !== undefined && o.by !== by && o.v.length && env.main) out.push(`!insides of ${id}`); if (by !== undefined && o.by === undefined) o.by = by; }
        if (handles === undefined || handles || r.held) { env.set(id, r); return; }
        let box = env.get("box " + id);
        if (!box) env.set("box " + id, box = { obj: null });
        box.obj = o;
        env.set(id, { base: { obj: box }, f: "obj", box: true });
    }
    const say = o => (o.t === "L" ? `[${o.v}]` : o.t === "I" ? `{${o.n} ${say(o.mods)}}` : `[${Array.from(o.v, e => (e ? say(e) : "-")).join().replace(/(,-)+$/, "").replace(/^-$/, "")}]`);
    function run(body, env) {
        for (const s of body) {
            if (++steps > 20000) throw new Stop();
            switch (s.k) {
            case "var": bind(s.id, ev(s.v, env), env); break;
            case "push": get(ev(s.of, env)).v.push(s.n); break;
            case "bump": get(ev(s.of, env)).n += s.n; break;
            case "set": {
                if (s.into.k === "var") { bind(s.into.id, ev(s.v, env), env); break; }
                // C# works out what it's in first, then the value
                const of = s.into.k === "field" ? cr : ev(s.into.of, env);
                if (s.into.k === "at" && get(of).t !== "MI" && get(of).v[s.into.i] === undefined) throw new Stop();
                const v = ev(s.v, env), o = get(of);
                if (s.into.k === "field") c[s.into.f] = keep(v, is("C." + s.into.f), "C." + s.into.f);
                else if (s.into.k === "mods") o.mods = keep(v, is("Item.mods"));
                else { if (o.t !== "MI" && o.v[s.into.i] === undefined) throw new Stop(); o.v[s.into.i] = keep(v, ref || o.by !== false); }
                break;
            }
            case "add": case "insert": {
                const l = ev(s.of, env), v = ev(s.v, env), o = get(l), k = keep(v, ref || o.by !== false);
                if (s.k === "add") o.v.push(k); else o.v.unshift(k);
                break;
            }
            case "take": { const l = ev(s.of, env), v = ev(s.v, env); get(l).mods = keep(v, is("Item.mods")); break; }
            case "tryget": {
                const l = ev(s.of, env), o = get(l);
                if (o.v[s.i] === undefined) break;
                env.set(s.id, ref || o.by !== false ? { obj: o.v[s.i], held: true } : { base: l, i: s.i });
                const r = run(s.body, env);
                if (r) return r;
                break;
            }
            case "remove": { const o = get(ev(s.of, env)); if (o.t === "MI") { delete o.v[0]; break; } if (!o.v.length) throw new Stop(); o.v.shift(); break; }
            case "clear": get(ev(s.of, env)).v.length = 0; break;
            case "if": { const r = test(s.test, env) ? run(s.a, env) : s.b ? run(s.b, env) : null; if (r) return r; break; }
            case "for": for (let i = 0; i < 2; i++) { env.set(s.id, i); const r = run(s.body, env); if (r) return r; } break;
            case "each": {
                const l = ev(s.of, env), o = get(l), n = o.v.length, was = [...o.v];
                for (let i = 0; i < n; i++) {
                    if (ref && (o.v.length !== n || o.v.some((e, k) => e !== was[k]))) throw new Stop(); // C# throws
                    const at = get(l);
                    if (at.v[i] === undefined) throw new Stop();
                    bind(s.id, ref || at.by !== false ? { obj: at.v[i], held: true } : { base: l, i }, env);
                    const r = run(s.body, env);
                    if (r) return r;
                }
                break;
            }
            case "do": ev(s.c, env); break;
            case "say": { const o = get(ev(s.of, env)); out.push(say(o)); break; }
            case "return": return { v: ev(s.v, env) };
            }
        }
        return null;
    }
    let ended = true;
    try { run(main, Object.assign(new Map(), { main: true })); } catch (e) { if (!(e instanceof Stop)) throw e; ended = false; }
    if (ended) for (const f of Object.keys(FIELDS)) out.push(f + say(c[f]));
    return { out, ended };
}

{
    const from = +(option("from") ?? 1), count = +(option("count") ?? 5000), work = option("work");
    if (!option("purrc") || !work) throw Error("--purrc and --work are needed: see the top of this file");
    mkdirSync(work, { recursive: true });
    const seeds = Array.from({ length: count }, (_, i) => from + i);
    let flips = 0, seen = 0, refused = 0, whole = 0, wrong = 0, provedPlaces = 0, allPlaces = 0, strict = 0; const why = new Map(), bad = [];
    // Many in one game, each with names of its own
    const PER = 50, games = [];
    for (let i = 0; i < seeds.length; i += PER) games.push(seeds.slice(i, i + PER));
    const one = async list => {
        const file = join(work, `g${list[0]}.purr`), alone = seed => text(make(seed)).replace(/^scene Main.*\n.*\n/m, "").replace(/\b(Item|C|F\d+|Go|Flag|[vpi]\d+)\b/g, `$1_${seed}`);
        writeFileSync(file, `scene Main { }\nevent(EarlySpawned) Setup(with Main) { ${list.map(n => `Spawn(C_${n});`).join(" ")} }\n` + list.map(alone).join("\n"));
        const r = await prove(file, join(work, "og" + list[0]));
        if (r.failed) { refused += list.length; const m = /error: (.*)/.exec(r.failed)?.[1]?.replace(/'[^']*'/g, "'_'") ?? r.failed.slice(0, 100); why.set(m, [(why.get(m)?.[0] ?? 0) + 1, list[0]]); return; }
        const kept = new Map();
        for (const q of r.said.places) kept.set(q.of + "." + q.name + q.path, q.twice);
        for (const q of r.said.locals) kept.set(q.name + q.path, q.twice);
        for (const q of r.said.places) { allPlaces++; if (!q.twice) provedPlaces++; }
        for (const seed of list) {
            const p = make(seed), of = n => kept.get(n.replace(/^(Item|C|[vpi]\d+)\b/, `$1_${seed}`));
            if (TEETH) for (const name of ["Item.mods", ...Object.entries(FIELDS).flatMap(([f, t]) => (inner[t] ? ["C." + f, "C." + f + "[]"] : ["C." + f]))]) {
                if (!of(name)) continue;
                flips++;
                if ([0, 2, 4].some(flag => { const a = play(p, flag), b = play(p, flag, n => (n === name ? false : of(n))); return a.out.some((l, i) => l !== b.out[i]) || b.out.some(l => l[0] === "!"); })) seen++;
            }
            for (const flag of [0, 2, 4]) {
                const a = play(p, flag), b = play(p, flag, of);
                if (a.ended) whole++;
                const same = a.ended ? a.out.join() === b.out.join() : a.out.every((l, i) => l === b.out[i]) && !b.out.some(l => l[0] === "!");
                if (!same) { wrong++; bad.push({ seed, flag, a: a.out, b: b.out }); break; }
            }
        }
    };
    await Promise.all(Array.from({ length: 4 }, async () => { while (games.length) await one(games.shift()); }));
    console.log(`${count} programs, ${refused} refused by purrc, ${whole} runs to the end, ${provedPlaces} of ${allPlaces} places proved, ${wrong} wrong: ${bad.slice(0, 12).map(b => b.seed + "/" + b.flag).join(" ")}`);
    if (flips) console.log(`${flips} places taken for proved: ${seen} give another answer`);
    for (const [m, [n, seed]] of [...why].sort((a, b) => b[1][0] - a[1][0]).slice(0, 8)) console.log(`  ${n} ${m} (${seed})`);
    if (bad[0]) { bad.sort((x, y) => text(make(x.seed)).length - text(make(y.seed)).length); const b = bad[0]; console.log(b.seed, b.flag, "\n as it means:", b.a.join(" | "), "\n as proved:  ", b.b.join(" | ")); }
    if (refused || wrong || !provedPlaces) process.exit(1);
}
