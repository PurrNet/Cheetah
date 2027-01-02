// A game of random programs over lists, maps and objects that are kept in several places, and what each has to end with.
// The answers are JavaScript's: a program is run here too, on objects that every name shares, as C#, GDScript and
// TypeScript mean it. The game (e2e/objects_random_test.c) holds each program to its answer, built with the types that have
// to be in the store there (compiler/src/mentions.h) and with every type of object there.
//
//   node compiler/tests/objects_random.mjs <game.purr> <seed>
import { mkdirSync, writeFileSync } from "node:fs";
import { dirname } from "node:path";

const [, , out, seedText] = process.argv, first = Number(seedText);
if (!out || !(first > 0)) throw Error("needs the file to write and a seed: see the top of this file");
const SMALL = 16, LARGE = 10; // Programs of a few lines, where less hides a mistake, and longer ones

// A Pack is a plain value, as C#'s structs are: another place has a copy, with the same list in it
const TYPES = { L: "List<int>", I: "Item", LI: "List<Item>", LL: "List<List<int>>", MI: "Map<int, Item>", V: "Pack", LV: "List<Pack>" };
const FIELDS = { a: "L", b: "L", bag: "LI", chest: "LI", best: "I", rest: "I", rows: "LL", by: "MI", pack: "V", spare: "V", packs: "LV" };
const inner = { LI: "I", LL: "L", MI: "I", LV: "V" }, inline = t => inner[t] === "V";

function make(seed, small) {
    let state = seed * 2654435761 >>> 0 || 1;
    const rnd = n => { state ^= state << 13; state >>>= 0; state ^= state >>> 17; state ^= state << 5; state >>>= 0; return state % n; };
    const pick = list => list[rnd(list.length)];
    let names = 0;
    const fns = [];
    const count = small ? rnd(3) : rnd(5), calm = rnd(4) === 0, spot = !calm && rnd(2) === 0; // (In a calm one hardly anything changes an Item, but one just taken out of its list. In a spot one hardly anything is named: it's used where it is)
    // Later ones may call those before
    function places(env, t, depth = 0) { // Every way to say an object of the type, by place
        const out = [];
        for (const v of env.vars) if (v.t === t) out.push({ k: "var", id: v.id, t, mut: v.mut, read: v.read });
        if (env.c) for (const [f, ft] of Object.entries(FIELDS)) if (ft === t) out.push({ k: "field", f, t, mut: env.c === true, read: env.c !== true });
        if (depth < 2) {
            const holderT = { I: "LI", L: "LL", V: "LV" }[t];
            if (holderT) for (const h of places(env, holderT, depth + 1)) out.push({ k: "at", of: h, i: rnd(3) ? 0 : rnd(2) + 1, t, mut: h.mut, read: h.read });
            if (t === "I") for (const h of places(env, "MI", depth + 1)) out.push({ k: "at", of: h, i: rnd(3), t, mut: h.mut, read: h.read });
            if (t === "L") for (const h of [...places(env, "I", depth + 1), ...places(env, "V", depth + 1)]) out.push({ k: "mods", of: h, t, mut: h.mut, read: h.read });
        }
        return out;
    }
    const inList = p => p.k === "at" || (p.k === "mods" && inList(p.of));
    const place = (env, t, mut) => { const all = places(env, t).filter(p => (!mut || p.mut) && (mut !== "handed" || !inList(p))); if (!all.length) return null; const locals = all.filter(p => p.k === "var"); return locals.length && rnd(2) ? pick(locals) : pick(all); };
    // Whether it may be a parameter that is only read, or what's in one: what changes those is handed them by `mut`
    const read = e => !!e?.read || (e?.k === "either" && (read(e.a) || read(e.b))) || (e?.k === "mine" && read(e.of));
    const cond = env => (env.loop && rnd(2) ? { k: "turn", id: env.loop, n: rnd(2) } : { k: "flag", n: rnd(4), c: env.c });
    function fresh(env, t, depth) {
        if (t === "L") return { k: "list", t, items: Array.from({ length: rnd(3) }, () => rnd(9)) };
        if (t === "I" || t === "V") return { k: "item", t, n: rnd(9), mods: rnd(3) || depth > 1 ? fresh(env, "L", 9) : expr(env, "L", depth + 1) };
        const twin = depth < 2 && rnd(3) === 0 && inner[t] !== "V" ? expr(env, inner[t], depth + 1) : null; // The same one twice, or not
        return { k: "objs", t, items: Array.from({ length: rnd(3) }, () => (depth < 2 && rnd(3) === 0 ? twin ?? expr(env, inner[t], depth + 1) : fresh(env, inner[t], 9))) }; // (A map's keys are 0 on)
    }
    function call(env, t, one) {
        const able = one ? [one] : fns.filter(f => (t === undefined || f.ret === t) && (!f.c || env.c === true));
        if (!able.length) return null;
        const f = pick(able), args = [];
        for (const p of f.params) {
            const twin = rnd(2) && args.find((a, i) => f.params[i].t === p.t && (!p.mut || f.params[i].mut)); // The same one twice
            const a = twin || (p.mut ? place(env, p.t, "handed") : expr(env, p.t, 1));
            if (!a) return null;
            args.push(a);
        }
        return { k: "call", f, args, t: f.ret };
    }
    function expr(env, t, depth = 0) {
        const r = rnd(20);
        if (r < 5 || (spot && r > 9 && rnd(12))) return spot && rnd(3) === 0 ? handedOn(env, t) ?? fresh(env, t, depth) : fresh(env, t, depth);
        if (r < 7) { const p = place(env, t); if (p) return t === "V" ? p : { k: "copy", of: p, t }; }
        if (r === 7 && t === "L") { const p = place(env, "I"); if (p) return { k: "mine", of: p, t }; }
        if (r < 10 && depth < 2) { const c = call(env, t); if (c) return c; }
        if (r < 11 && depth < 2) { const x = place(env, t), y = place(env, t); if (x && y) return { k: "either", test: cond(env), a: x, b: y, t }; }
        return place(env, t) ?? fresh(env, t, depth);
    }
    // A local that nothing says after, where the program has luck
    const handedOn = (env, t) => { const own = env.vars.filter(v => v.t === t && !v.param && !v.read); return own.length ? { k: "var", id: pick(own).id, t, mut: true } : null; };
    const type = () => pick(["L", "L", "L", "I", "I", "I", "I", "LI", "LL", "MI", "V", "V", "LV"]);
    const ofItem = p => (p.k === "mods" && p.of.t === "I") || p.t === "I";
    function edit(env) {
        const t = pick(["L", "L", "I", "I", "I", "V"]), p = place(env, t, true);
        if (!p || (calm && ofItem(p) && rnd(40))) return null;
        return t === "L" ? { k: "push", of: p, n: rnd(9) } : { k: "bump", of: p, n: rnd(9) + 1 };
    }
    // Lines that belong together: an object put back, taken out, exchanged with another's place, stored and then used
    function lines(env) {
        const t = pick(["I", "I", "L"]), all = places(env, t).filter(p => p.mut && p.k !== "var"), id = "v" + names++, me = { k: "var", id, t };
        const at = all.filter(p => p.k === "at" && p.i === 0), v = { id, t, mut: true }, what = rnd(7);
        const change = out => (rnd(3) && (out || !(calm && rnd(40))) ? [t === "L" ? { k: "push", of: me, n: rnd(9) } : { k: "bump", of: me, n: rnd(9) + 1 }] : []);
        const other = () => { const s = rnd(4) ? null : stmt(env, 2); return s ? [s] : []; };
        if (what === 4) {
            const p = all.length && pick(all), q = place(env, t === "I" ? "LI" : "LL", true), into = p && (rnd(2) || !q) ? { k: "set", into: p, v: me } : q && { k: "add", of: q, v: me };
            if (!into) return null;
            const out = [{ k: "var", id, t, v: fresh(env, t, 1) }, ...change(), into];
            env.vars.push(v);
            return [...out, ...other(), ...change()];
        }
        if (!all.length || (what === 1 && !at.length)) return null;
        if (what > 4) { // Into another place, and at once out of where it was: by its place or by a name, here or in a call
            const to = place(env, t === "I" ? "LI" : "LL", true), from = pick(at.length ? at : all), one = rnd(2) ? me : from;
            const call = () => { for (const f of fns.filter(f => !f.c || env.c === true)) { const n = f.params.findIndex(p => p.t === t && !p.mut); if (n < 0) continue;
                const args = f.params.map((p, i) => (i === n ? one : p.mut ? place(env, p.t, "handed") : expr(env, p.t, 1))); if (args.every(Boolean)) return { k: "do", c: { k: "call", f, args, t: f.ret } }; } return null; };
            const put = what === 5 ? to && { k: "add", of: to, v: one } : call();
            if (!put) return null;
            env.vars.push(v);
            return [{ k: "var", id, t, v: from }, ...change(), put, from.k === "at" && from.i === 0 ? { k: "remove", of: from.of } : { k: "set", into: from, v: fresh(env, t, 9) }, ...(rnd(2) ? change() : [])];
        }
        const p = pick(what === 1 ? at : all), q = pick(all), out = [{ k: "var", id, t, v: p }, ...change(), ...other()];
        env.vars.push(v);
        const after = () => (rnd(2) ? [...other(), ...change()] : []);
        if (what === 0) return [...out, { k: "set", into: p, v: me }, ...after()];
        if (what === 1) {
            const to = place(env, t === "I" ? "LI" : "LL", true);
            return [...out, { k: "remove", of: p.of }, ...other(), ...(rnd(2) ? change(true) : []), ...(to && rnd(3) ? [{ k: "add", of: to, v: me }] : []), ...after()];
        }
        const hole = q.k === "at" && q.i === 0 && rnd(3) === 0 ? { k: "remove", of: q.of } : { k: "set", into: q, v: rnd(4) ? me : { k: "list", t, items: [] } };
        if (hole.v?.k === "list" && t !== "L") hole.v = me;
        return [...out, { k: "set", into: p, v: q }, ...(rnd(6) ? [] : other()), hole, ...after()];
    }
    function stmt(env, depth) {
        const r = rnd(26);
        if (spot && ((r >= 19 && r < 20) || r === 25) && rnd(12)) return edit(env);
        if (r === 24) { const of = place(env, "I", "handed"); return of && !(calm && rnd(40)) && { k: "take", of, v: expr(env, "L", 1) }; }
        if (r === 25 && depth < 2) {
            const of = place(env, "MI"), id = "v" + names++;
            return of && { k: "tryget", id, of, i: rnd(3), body: block({ ...env, vars: [...env.vars, { id, t: "I", mut: false, read: read(of), param: true }] }, depth + 1) };
        }
        if (r < 5) { const t = type(), id = "v" + names++, s = { k: "var", id, t, v: expr(env, t) }; env.vars.push({ id, t, mut: !read(s.v), read: read(s.v) }); return s; }
        if (r < 8) return edit(env);
        if (r < 12) { // Into a place, or a local
            const t = type(), into = place(env, t, true);
            if (!into || (calm && into.k === "mods" && ofItem(into) && rnd(40)) || (into.k === "var" && !env.vars.find(v => v.id === into.id).local && env.vars.find(v => v.id === into.id).param)) return null;
            const v = expr(env, t);
            return into.k === "var" && read(v) ? null : { k: "set", into, v };
        }
        if (r < 15) { const t = pick(["LI", "LI", "LL", "LV"]), of = place(env, t, true); return of && { k: rnd(5) ? "add" : "insert", of, v: expr(env, inner[t]) }; }
        if (r < 16) { const of = place(env, pick(["LI", "LL", "MI", "LV"]), true); return of && { k: rnd(3) ? "remove" : "clear", of }; }
        if (r < 18 && depth < 2) return { k: "if", test: cond(env), a: block(env, depth + 1), b: rnd(2) ? block(env, depth + 1) : null };
        if (r < 19 && depth < 2) { const id = "i" + names++; return { k: "for", id, body: block({ ...env, loop: id }, depth + 1) }; }
        if (r < 20 && depth < 2) {
            const of = place(env, rnd(4) ? "LI" : "LV"), t = inner[of?.t];
            if (!of) return null;
            const id = "v" + names++;
            return { k: "each", id, of, t, body: block({ ...env, vars: [...env.vars, { id, t, mut: false, read: read(of), param: true }] }, depth + 1) };
        }
        if (r < 23) { const c = call(env); return c && { k: "do", c }; }
        const p = place(env, pick(["L", "I", "LI", "V"]));
        return p && { k: "say", of: p };
    }
    function block(env, depth) {
        const own = { ...env, vars: [...env.vars] }, out = [];
        for (let i = 1 + rnd(depth ? 3 : 8); i > 0; i--) { const s = rnd(spot ? 60 : 5) ? stmt(own, depth) : lines(own); if (s) out.push(...[s].flat()); }
        if (env.ret && depth && !rnd(6)) out.push({ k: "return", v: expr(own, env.ret) });
        return out;
    }
    // Takes one out of the list it's handed, and changes it: what else has that one is the caller's to know
    function taker(i) {
        const p = { id: "p" + names++, t: "LI", mut: true, param: true, read: false }, v = { k: "var", id: "v" + names++, t: "I" };
        const list = { k: "var", id: p.id, t: p.t, mut: true }, env = { vars: [p], c: false, ret: rnd(2) ? "I" : null };
        const change = () => (rnd(3) ? { k: "bump", of: v, n: rnd(9) + 1 } : { k: "push", of: { k: "mods", of: v, t: "L" }, n: rnd(9) });
        const body = [{ ...v, v: { k: "at", of: list, i: 0, t: "I", mut: true } }, { k: "remove", of: list }, ...(rnd(4) ? [change()] : []),
            ...(rnd(2) ? [{ k: "add", of: list, v }] : []), ...(rnd(3) ? [] : [change()]), ...(env.ret ? [{ k: "return", v }] : [])];
        fns.push({ name: "F" + i, params: [p], c: false, ret: env.ret, body });
    }
    if (calm && rnd(2)) taker(count);
    // Handed one object by two ways, or it and what's in it: changes it by one of them and uses it by the other
    const pairs = [];
    function pair(i) {
        const t = pick(["LV", "LV", "LI", "LL", "MI", "I", "L", "V"]), one = pick(places({ vars: [], c: true }, t).filter(p => !inList(p))), whole = rnd(3) === 0;
        const under = places({ vars: [{ id: "x", t, mut: true }] }, inner[t] ?? t).filter(p => p.k !== "var");
        const put = p => (p.k === "var" ? one : { ...p, of: put(p.of), mut: true, read: false }), two = under.length && rnd(3) === 0 ? put(pick(under)) : one;
        const param = (t, mut) => ({ id: "p" + names++, t, mut, read: !mut, param: true });
        const a = param(t, true), b = param(two.t, !inList(two) && rnd(3) === 0), ways = [{ vars: whole ? [] : [a], c: whole }, { vars: [b], c: false }], body = [];
        for (let k = 3 + rnd(4); k > 0; k--) {
            const env = ways[rnd(2)], s = rnd(3) ? (env.vars.some(v => v.read) ? { k: "say", of: place(env, pick(["L", "I", "V", b.t])) } : rnd(4) ? stmt(env, 1) : lines(env))
                : { k: "say", of: place(ways[1], pick(["L", "I", "V", b.t])) };
            for (const l of [s].flat()) if (l && (l.k !== "say" || (l.of && l.of.t !== "MI"))) body.push(l);
        }
        const f = { name: "F" + i, params: whole ? [b] : [a, b], c: whole, ret: null, body };
        fns.push(f);
        pairs.push({ k: "do", c: { k: "call", f, args: whole ? [two] : [one, two], t: null } });
    }
    // Handed one that only a local has, twice: both are in what it gives
    const twins = [];
    function twin(i) {
        const t = pick(["I", "L"]), lt = t === "I" ? "LI" : "LL", param = () => ({ id: "p" + names++, t, mut: rnd(4) === 0, read: false, param: true });
        const a = param(), b = param(), me = p => ({ k: "var", id: p.id, t, mut: p.mut }), change = of => (t === "L" ? { k: "push", of, n: rnd(9) } : { k: "bump", of, n: rnd(9) + 1 });
        const f = { name: "F" + i, params: [a, b], c: false, ret: lt, body: [...[a, b].filter(p => p.mut && rnd(2)).map(p => change(me(p))), { k: "return", v: { k: "objs", t: lt, items: rnd(4) ? [me(a), me(b)] : [me(b), me(a), fresh({ vars: [] }, t, 9)] } }] };
        fns.push(f);
        const own = { k: "var", id: "v" + names++, t, mut: true }, two = { k: "var", id: "v" + names++, t: lt, mut: true }, at = k => ({ k: "at", of: two, i: k, t, mut: true });
        twins.push([{ k: "var", id: own.id, t, v: fresh({ vars: [] }, t, 9) }, ...(rnd(2) ? [change(own)] : []), { k: "var", id: two.id, t: lt, v: { k: "call", f, args: [own, b.mut || rnd(5) ? own : fresh({ vars: [] }, t, 9)], t: lt } }, change(at(rnd(2))),
            { k: "say", of: two }, ...(rnd(2) ? [{ k: "set", into: { k: "field", f: t === "I" ? "bag" : "rows", t: lt, mut: true }, v: two }] : [])]);
    }
    for (let i = 0; i < count; i++) {
        const ret = rnd(3) ? type() : null, params = [];
        for (let k = small ? 1 + rnd(2) : rnd(4); k > 0; k--) { // (Two of one type may be handed the same one)
            const mut = rnd(3) > 0;
            params.push({ id: "p" + names++, t: params.length && rnd(2) ? pick(params).t : type(), mut, read: !mut, param: true });
        }
        const c = [false, true, true, "given"][rnd(4)], env = { vars: [...params], c, ret };
        const body = [];
        for (let k = small ? rnd(3) : 1 + rnd(4); k > 0; k--) { const s = rnd(spot ? 60 : 5) ? stmt(env, 0) : lines(env); if (s) body.push(...[s].flat()); }
        if (ret) body.push({ k: "return", v: expr(env, ret) });
        fns.push({ name: "F" + i, params, c, ret, body });
    }
    for (let k = rnd(3); k > 0; k--) pair(fns.length);
    if (rnd(6) === 0) twin(fns.length);
    const env = { vars: [], c: true };
    const main = [];
    for (const [f, t] of Object.entries(FIELDS)) if (rnd(8)) {
        const v = t === "L" ? { k: "list", t, items: [1, 2] } : t === "I" || t === "V" ? { k: "item", t, n: 1, mods: { k: "list", t: "L", items: [3] } }
            : { k: "objs", t, items: [0, 1, 2].map(n => (t === "LL" ? { k: "list", t: "L", items: [n] } : { k: "item", t: inner[t], n, mods: { k: "list", t: "L", items: [n] } })) };
        main.push({ k: "set", into: { k: "field", f, t }, v });
    }
    const bag = { k: "field", f: "bag", t: "LI", mut: true };
    if (calm && main.some(s => s.into.f === "bag")) for (const f of ["bag", "chest"]) if (rnd(2)) main.push({ k: "add", of: { ...bag, f }, v: { k: "at", of: bag, i: 0, t: "I", mut: true } });
    for (let k = small ? 1 + rnd(3) : 4 + rnd(8); k > 0; k--) { const s = rnd(spot ? 60 : small ? 2 : 5) ? stmt(env, 0) : lines(env); if (s) main.push(...[s].flat()); }
    main.splice(main.length - rnd(2) || 0, 0, ...pairs);
    for (const lines of twins) main.push(...lines);
    for (const f of fns) if (rnd(3) === 0) { const c = call({ vars: [], c: true }, f.ret, f); if (c) main.splice(-rnd(3) || main.length, 0, { k: "do", c }); }
    for (const body of [main, ...fns.map(f => f.body)]) readAll(body);
    return { fns, main };
}

// A local that nothing reads is said at the end of its block: purrc warns of it otherwise, and what it has is checked
function readAll(body) {
    const read = new Set();
    const see = n => {
        if (Array.isArray(n)) n.forEach(see);
        else if (n?.k === "var" && !n.v) read.add(n.id);
        else if (n?.k === "bump" && n.of.k === "var") return; // (Changing it isn't reading it, and neither is putting another in it)
        else if (n?.k === "set" && (n.into.k === "var" || (n.into.k === "mods" && n.into.of.k === "var"))) see(n.v);
        else if (n?.k) for (const [name, v] of Object.entries(n)) if (name !== "f") see(v);
    };
    see(body);
    const block = lines => {
        for (const s of lines) for (const b of [s.a, s.b, s.body]) if (Array.isArray(b)) block(b);
        const unread = lines.filter(s => s.k === "var" && !read.has(s.id)).map(s => ({ k: "say", of: { k: "var", id: s.id, t: s.t } }));
        lines.splice(lines.length - (lines.at(-1)?.k === "return" ? 1 : 0), 0, ...unread);
        for (const s of lines) if (s.k === "tryget" && !read.has(s.id)) s.unread = true;
    };
    block(body);
}

// The program in Purr, each name in it with `mark` after it
function text({ fns, main }, mark) {
    const name = n => n + mark, type = t => TYPES[t].replace(/Item|Pack/, name), C = name("C"), Flag = name("Flag");
    const test = c => (c.k === "turn" ? `${name(c.id)} == ${c.n}` : c.c ? `c.flag > ${c.n}` : `${Flag}() > ${c.n}`);
    const x = e => {
        switch (e.k) {
        case "var": return name(e.id);
        case "field": return "c." + e.f;
        case "at": return `${x(e.of)}[${e.i}]`;
        case "mods": return x(e.of) + ".mods";
        case "list": return `[${e.items.join(", ")}]`;
        case "objs": return `[${e.items.map((i, n) => (e.t === "MI" ? n + ": " : "") + x(i)).join(", ")}]`;
        case "mine": return x(e.of) + ".Mine()";
        case "item": return `${type(e.t)} { n = ${e.n}, mods = ${x(e.mods)} }`;
        case "copy": return x(e.of) + ".Copy()";
        case "either": return `(${test(e.test)} ? ${x(e.a)} : ${x(e.b)})`;
        case "call": return `${name(e.f.name)}(${[...(e.f.c === true ? ["c"] : []), ...e.args.map(x)].join(", ")})`;
        }
    };
    const lines = (body, pad) => body.map(s => line(s, pad)).join("");
    const line = (s, pad) => {
        const inside = body => `${pad}{\n${lines(body, pad + "    ")}${pad}}\n`;
        switch (s.k) {
        case "var": return `${pad}mut ${type(s.t)} ${name(s.id)} = ${x(s.v)};\n`;
        case "push": return `${pad}${x(s.of)}.Add(${s.n});\n`;
        case "bump": return `${pad}${x(s.of)}.n += ${s.n};\n`;
        case "set": return `${pad}${x(s.into)} = ${x(s.v)};\n`;
        case "add": return `${pad}${x(s.of)}.Add(${x(s.v)});\n`;
        case "insert": return `${pad}${x(s.of)}.Insert(0, ${x(s.v)});\n`;
        case "remove": return `${pad}${x(s.of)}.${s.of.t === "MI" ? "Remove" : "RemoveAt"}(0);\n`;
        case "take": return `${pad}${x(s.of)}.Take(${x(s.v)});\n`;
        case "tryget": return `${pad}if (${x(s.of)}.TryGet(${s.i}, out ${s.unread ? "_" : `var ${name(s.id)}`}))\n${inside(s.body)}`;
        case "clear": return `${pad}${x(s.of)}.Clear();\n`;
        case "if": return `${pad}if (${test(s.test)})\n${inside(s.a)}${s.b ? `${pad}else\n${inside(s.b)}` : ""}`;
        case "for": return `${pad}for (int ${name(s.id)} = 0; ${name(s.id)} < 2; ${name(s.id)}++)\n${inside(s.body)}`;
        case "each": return `${pad}foreach (var ${name(s.id)} in ${x(s.of)})\n${inside(s.body)}`;
        case "do": return `${pad}${s.c.f.ret ? "_ = " : ""}${x(s.c)};\n`;
        case "say": return say(s.of.t, x(s.of)).map(l => pad + l + "\n").join("");
        case "return": return `${pad}return ${x(s.v)};\n`;
        }
    };
    // What an object has, a word at a time and with its places for names: a foreach would name what is in it
    let turns = 0;
    const say = (t, X) => {
        const one = (what, of) => (what === "L" ? say("L", of) : [`Said(${mark.slice(1)}, "n", ${of}.n);`, ...say("L", of + ".mods")]);
        if (!TYPES[t].includes("<")) return one(t, X);
        const i = `q${turns++}${mark}`, has = t === "MI" ? `for (int ${i} = 0; ${i} < 3; ${i}++) if (${X}.Has(${i}))` : `for (int ${i} = 0; ${i} < ${X}.count; ${i}++)`;
        if (t === "L") return [`Said(${mark.slice(1)}, "of", ${X}.count);`, `${has} Said(${mark.slice(1)}, "is", ${X}[${i}]);`];
        return [`Said(${mark.slice(1)}, "in", ${X}.count);`, has, "{", `    Said(${mark.slice(1)}, "at", ${i});`, ...one(inner[t], `${X}[${i}]`).map(l => "    " + l), "}"];
    };
    const ends = Object.entries(FIELDS).flatMap(([f, t]) => say(t, "c." + f)).map(l => `    ${l}\n`).join("");
    return `struct ${name("Item")}\n{\n    int n; List<int> mods;\n    mut void Take(List<int> x) { mods = x; }\n    List<int> Mine() { return mods; }\n}\nstruct ${name("Pack")}\n{\n    int n; List<int> mods;\n}\ncomponent ${C}\n{\n    int flag;\n${Object.entries(FIELDS).map(([f, t]) => `    ${type(t)} ${f};\n`).join("")}}\nint ${Flag}() given (${C} c) { return c.flag; }\n\n`
        + fns.map(f => `${f.ret ? type(f.ret) : "void"} ${name(f.name)}(${[...(f.c === true ? [`mut ${C} c`] : []), ...f.params.map(p => `${p.mut ? "mut " : ""}${type(p.t)} ${name(p.id)}`)].join(", ")})${f.c === "given" ? ` given (${C} c)` : ""}\n{\n${lines(f.body, "    ")}}\n\n`).join("")
        + `event(Spawned) ${name("Go")}(mut ${C} c)\n{\n${lines(main, "    ")}}\n\n`
        // ...and a tick later, from where the match keeps it
        + `[Tick] system ${name("Ends")}(${C} c, Time time)\n{\n    if (time.tick != 2) return;\n${ends}}\n`;
}

// Runs it: every word it says, or null where the program breaks a rule of its language's (what isn't there, a list changed
// under the loop over it), which throws in C# and has no answer to hold a match to. Every name is the object's own; a Pack
// is copied wherever it goes, with the same list in it
function play({ fns, main }, flag) {
    const said = [];
    let steps = 0;
    class Stop extends Error {}
    const step = () => { if (++steps > 20000) throw new Stop(); };
    const there = v => { if (v === undefined || v === null) throw new Stop(); return v; };
    const blank = t => (t === "I" || t === "V" ? { t, n: 0, mods: { t: "L", v: [] } } : { t, v: [] });
    const value = o => (o.t === "V" ? { ...o } : o);
    const c = { flag };
    for (const [f, t] of Object.entries(FIELDS)) c[f] = blank(t);
    const test = (t, env) => (t.k === "turn" ? env.get(t.id) === t.n : c.flag > t.n);
    function ev(e, env) {
        step();
        switch (e.k) {
        case "var": return env.get(e.id);
        case "field": return c[e.f];
        case "at": return there(ev(e.of, env).v[e.i]);
        case "mods": case "mine": return ev(e.of, env).mods;
        case "list": return { t: "L", v: [...e.items] };
        case "objs": return { t: e.t, v: e.items.map(i => value(ev(i, env))) };
        case "item": return { t: e.t, n: e.n, mods: ev(e.mods, env) };
        case "copy": { const o = ev(e.of, env); return o.v ? { t: o.t, v: o.v.map(value) } : { ...o }; } // (What is in it is still the same)
        case "either": return test(e.test, env) ? ev(e.a, env) : ev(e.b, env);
        case "call": {
            const own = new Map(e.f.params.map((p, i) => [p.id, i])), args = e.args.map((a, i) => { const o = ev(a, env); return e.f.params[i].mut ? o : value(o); });
            for (const [id, i] of own) own.set(id, args[i]);
            const r = run(e.f.body, own);
            return r && value(r);
        }
        }
    }
    const say = o => {
        if (o.t === "L") { said.push(`of ${o.v.length}`, ...o.v.map(q => `is ${q}`)); return; }
        if (!o.v) { said.push(`n ${o.n}`); say(o.mods); return; }
        const has = [...o.v.keys()].filter(i => o.v[i] !== undefined);
        said.push(`in ${has.length}`);
        for (const i of has) { said.push(`at ${i}`); say(o.v[i]); }
    };
    function run(body, env) {
        for (const s of body) {
            step();
            switch (s.k) {
            case "var": env.set(s.id, value(ev(s.v, env))); break;
            case "push": ev(s.of, env).v.push(s.n); break;
            case "bump": ev(s.of, env).n += s.n; break;
            case "set": {
                if (s.into.k === "var") { env.set(s.into.id, value(ev(s.v, env))); break; }
                const of = s.into.k === "field" ? c : ev(s.into.of, env); // What it is in, and then the value, as C# does
                if (s.into.k === "at" && of.t !== "MI") there(of.v[s.into.i]);
                const v = value(ev(s.v, env));
                if (s.into.k === "at") { if (of.t !== "MI") there(of.v[s.into.i]); of.v[s.into.i] = v; } else of[s.into.k === "field" ? s.into.f : "mods"] = v;
                break;
            }
            case "add": { const l = ev(s.of, env); l.v.push(value(ev(s.v, env))); break; }
            case "insert": { const l = ev(s.of, env); l.v.unshift(value(ev(s.v, env))); break; }
            case "take": { const o = ev(s.of, env); o.mods = ev(s.v, env); break; }
            case "tryget": {
                const o = ev(s.of, env).v[s.i];
                if (o === undefined) break;
                const r = run(s.body, env.set(s.id, o));
                if (r) return r;
                break;
            }
            case "remove": { const o = ev(s.of, env); if (o.t === "MI") delete o.v[0]; else { there(o.v[0]); o.v.shift(); } break; }
            case "clear": ev(s.of, env).v.length = 0; break;
            case "if": { const r = test(s.test, env) ? run(s.a, env) : s.b ? run(s.b, env) : null; if (r) return r; break; }
            case "for": for (let i = 0; i < 2; i++) { const r = run(s.body, env.set(s.id, i)); if (r) return r; } break;
            case "each": {
                const o = ev(s.of, env), was = [...o.v], still = () => { if (o.v.length !== was.length || o.v.some((e, k) => e !== was[k])) throw new Stop(); };
                for (const e of was) { still(); const r = run(s.body, env.set(s.id, value(e))); if (r) return r; }
                still();
                break;
            }
            case "do": ev(s.c, env); break;
            case "say": say(ev(s.of, env)); break;
            case "return": return value(ev(s.v, env));
            }
        }
        return null;
    }
    try { run(main, new Map()); } catch (e) { if (e instanceof Stop) return null; throw e; }
    for (const f of Object.keys(FIELDS)) say(c[f]);
    return said;
}

const list = [], games = [];
for (let seed = first; list.length < SMALL + LARGE; seed++) {
    const p = make(seed, list.length < SMALL), flag = seed % 3 * 2, said = play(p, flag);
    if (!said) continue;
    const id = list.length + 1;
    list.push({ id, seed, flag, said });
    games.push(`// Seed ${seed}\n` + text(p, "_" + id));
}
const checks = [];
for (let i = 0; i < list.length; i += 25) checks.push(list.slice(i, i + 25)); // (A function of thousands of lines is slow to compile)
const game = `scene Main { }

// What each program has said, and how many said what they have to
singleton AllSaid { Map<int, string> texts; int right; int wrong; int programs; }

void Said(int program, string word, int number) given (mut AllSaid all)
{
    if (all.texts.TryGet(program, out var before)) all.texts[program] = $"{before} {word} {number}";
    else all.texts[program] = $"{word} {number}";
}

void HasToSay(int program, int seed, string text) given (mut AllSaid all)
{
    if (all.texts.TryGet(program, out var said) && said == text) { all.right++; return; }
    all.wrong++;
    Debug.Log($"seed {seed} says {said}, not {text}");
}

event(EarlySpawned) Setup(with Main)
{
${list.map(p => `    Spawn(C_${p.id} { flag = ${p.flag} });`).join("\n")}
}

${games.join("\n")}
${checks.map((part, i) => `void Checks${i}() given (mut AllSaid all)\n{\n${part.map(p => `    HasToSay(${p.id}, ${p.seed}, "${p.said.join(" ")}");`).join("\n")}\n}\n`).join("\n")}
[Tick] system Checks(mut AllSaid all, Time time)
{
    if (time.tick != 4) return;
    all.programs = ${list.length};
${checks.map((_, i) => `    Checks${i}();`).join("\n")}
}

// plain values: ${list.map(p => "Pack_" + p.id).join(",")}
`;
mkdirSync(dirname(out), { recursive: true });
writeFileSync(out, game);
