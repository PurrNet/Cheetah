// Random programs over lists, maps and objects, for the proof of which places keep objects nobody else keeps
// (compiler/src/sharing.h). Each runs twice, here: as C#, GDScript and TypeScript mean it, where every name is the object's,
// and as the proof says it can be kept, where a place it proved holds its object inline and only the others hold handles,
// and each local is, line by line, what the proof says it is: a place's own name, a copy, or the one that has the object.
// What is stored is moved there, a name says what is where it was then, and where one is used it's always the same line that
// said what it is. Another answer is a wrong proof.
//
//   node compiler/tests/sharing_fuzz.mjs --purrc <purrc> --work <folder> [--from <seed>] [--count <n>] [--small] [--teeth]
//
// --small  programs of a few lines, where less hides a mistake
// --sanitized  purrc is built with a sanitizer
// --games <file>  writes the programs there, each with what its lines have to say, to be played
// --teeth  also takes each place found to be kept twice for proved, and says how many of those give another answer: a few
//          must, or this finds nothing
import { spawn } from "node:child_process";
import { existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { join } from "node:path";

const option = name => { const at = process.argv.indexOf("--" + name); return at < 0 ? undefined : process.argv[at + 1] ?? ""; };
const [SMALL, TEETH] = ["--small", "--teeth"].map(name => process.argv.includes(name));

// A random program can make a compiler run away: each has 1 GB and 20 seconds, and going over is a failure of its seed. On
// Windows, --under says what sets the memory's limit: a program that is given the line to run
const sanitized = process.argv.includes("--sanitized"); // (Its own memory is far more than the program's, so it's told the limit)
const env = !sanitized ? process.env : { ...process.env, ...Object.fromEntries(["ASAN_OPTIONS", "TSAN_OPTIONS"].map(n => [n, [process.env[n], "hard_rss_limit_mb=1000"].filter(Boolean).join(":")])) };
const limited = (program, args) => (option("under") ? [option("under"), ["1000", "20", program, ...args]]
    : process.platform === "win32" || sanitized ? [program, args] : ["sh", ["-c", 'ulimit -v 1000000; exec "$@"', "sh", program, ...args]]);

// purrc's word on one game's places, or what it refuses
const prove = (file, out, values) => new Promise(done => {
    mkdirSync(out, { recursive: true });
    const json = join(out, "sharing.json");
    rmSync(json, { force: true });
    const run = spawn(...limited(option("purrc"), [file, "-o", out, "--sharing", json, "--sharing-values", values]), { windowsHide: true, timeout: 20000, env });
    let said = "";
    for (const stream of [run.stdout, run.stderr]) stream.setEncoding("utf8").on("data", text => { said += text; });
    run.on("error", e => done({ failed: String(e) }));
    run.on("close", (code, killed) => done(killed || code === 125 || code === 124 ? { over: code === 124 ? "1000 MB" : "20 seconds" } : existsSync(json) ? { said: JSON.parse(readFileSync(json, "utf8")) } : { failed: said }));
});

// A Pack is a plain value, as C#'s structs are: another place has a copy, with the same list in it
const TYPES = { L: "List<int>", I: "Item", LI: "List<Item>", LL: "List<List<int>>", MI: "Map<int, Item>", V: "Pack", LV: "List<Pack>" };
const FIELDS = { a: "L", b: "L", bag: "LI", chest: "LI", best: "I", rest: "I", rows: "LL", by: "MI", pack: "V", spare: "V", packs: "LV" };
const inner = { LI: "I", LL: "L", MI: "I", LV: "V" }, inline = t => inner[t] === "V";

function make(seed) {
    let state = seed * 2654435761 >>> 0 || 1;
    const rnd = n => { state ^= state << 13; state >>>= 0; state ^= state >>> 17; state ^= state << 5; state >>>= 0; return state % n; };
    const pick = list => list[rnd(list.length)];
    let names = 0;
    const fns = [];
    const small = SMALL, count = small ? rnd(3) : rnd(5), calm = rnd(4) === 0, spot = !calm && rnd(2) === 0; // (In a calm one hardly anything changes an Item, but one just taken out of its list. In a spot one hardly anything is named: it's used where it is)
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
        case "item": return `${TYPES[e.t]} { n = ${e.n}, mods = ${x(e.mods)} }`;
        case "copy": return x(e.of) + ".Copy()";
        case "either": return `(${test(e.test)} ? ${x(e.a)} : ${x(e.b)})`;
        case "call": return `${e.f.name}(${[...(e.f.c === true ? ["c"] : []), ...e.args.map(x)].join(", ")})`;
        }
    };
    let ids = 0;
    const lines = (body, pad) => body.map(s => {
        s.id_ = ++ids;
        return line(s, pad).replace("\n", ` //@${s.id_}\n`);
    }).join("");
    const line = (s, pad) => {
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
        case "say": {
            const X = x(s.of), each = what => `${pad}for (int q = 0; q < ${X}.count; q++) Debug.Log($"{${what}");\n`; // (By its place: a foreach would name what's in it)
            return s.of.t === "LI" || s.of.t === "LV" ? each(`${X}[q].n} {${X}[q].mods.count}`) : s.of.t === "LL" ? each(`${X}[q].count}`)
                : s.of.t === "I" || s.of.t === "V" ? `${pad}Debug.Log($"{${X}.n}");\n${pad}Debug.Log($"{${X}.mods.count}");\n` : `${pad}Debug.Log($"{${X}.count}");\n`;
        }
        case "return": return `${pad}return ${x(s.v)};\n`;
        }
    };
    return `struct Item\n{\n    int n; List<int> mods;\n    mut void Take(List<int> x) { mods = x; }\n    List<int> Mine() { return mods; }\n}\nstruct Pack\n{\n    int n; List<int> mods;\n}\ncomponent C\n{\n    int flag;\n${Object.entries(FIELDS).map(([f, t]) => `    ${TYPES[t]} ${f};\n`).join("")}}\nint Flag() given (C c) { return c.flag; }\nscene Main { }\nevent(EarlySpawned) Setup(with Main) { Spawn(C); }\n\n`
        + fns.map(f => `${f.ret ? TYPES[f.ret] : "void"} ${f.name}(${[...(f.c === true ? ["mut C c"] : []), ...f.params.map(p => `${p.mut ? "mut " : ""}${TYPES[p.t]} ${p.id}`)].join(", ")})${f.c === "given" ? " given (C c)" : ""}\n{\n${lines(f.body, "    ")}}\n\n`).join("")
        + `event(Spawned) Go(mut C c)\n{\n${lines(main, "    ")}}\n`;
}

const GONE = { t: "L", v: [] }; // In a local whose object was handed on

// Runs it. `twice(place)`: whether a place holds handles; without it everything does. `sites`: which line said what a local
// is, at each use of one, in all of a program's runs
function play({ fns, main }, flag, twice, does, sites = new Map()) {
    const out = [], ref = !twice, is = p => ref || twice(p);
    let steps = 0, line = 0;
    function aimed(id, env) {
        const at = line + id, by = env.get("by " + id) ?? "itself";
        if ((sites.get(at) ?? by) !== by) out.push(`!${id} is what two lines say`);
        sites.set(at, by);
    }
    class Stop extends Error {}
    const get = r => {
        if (!r.base) return r.obj;
        const b = get(r.base), v = r.i === undefined ? b[r.f] : b.v[r.i];
        if (v === GONE) out.push("!what was handed on is used again");
        if (v === undefined) throw new Stop();
        return v;
    };
    const mods = o => is(TYPES[o.t] + ".mods");
    const clone = o => (o.t === "L" ? { t: "L", v: [...o.v] } : o.t === "I" || o.t === "V" ? { t: o.t, n: o.n, mods: mods(o) ? o.mods : clone(o.mods) }
        : { t: o.t, by: o.by, v: o.v.map(e => ((ref || o.by) && !inline(o.t) || !e ? e : clone(e))) });
    const shallow = o => (inner[o.t] && !inline(o.t) ? { t: o.t, by: o.by || undefined, v: o.v.map(e => (ref || o.by || !e ? e : clone(e))) } : clone(o)); // (Its elements are kept as where it goes keeps them)
    // A list that was just made is where it goes from here on: what is in it are handles there, or its own
    const made = (o, by) => { if (by === undefined || o.by !== undefined) return; o.by = by; if (!by) o.v = o.v.map(e => e && clone(e)); };
    // The object as a place keeps it. `box`: what's a local's own is handed on whole
    const keep = (r, handles, name) => {
        const o = get(r);
        if (o.t === "V") return clone(o);
        if (!ref && inner[o.t] && !inline(o.t) && name) made(o, twice(name + "[]"));
        const kept = ref ? o : handles ? (r.base && !r.box ? clone(o) : o) : clone(o);
        if (!ref && inner[kept.t] && !inline(kept.t) && name) {
            const by = twice(name + "[]");
            if (kept.by !== undefined && kept.by !== by && kept.v.length) out.push(`!insides of ${name}`);
            kept.by = by;
        }
        return kept;
    };
    const blank = t => (t === "I" || t === "V" ? { t, n: 0, mods: { t: "L", v: [] } } : { t, v: [] });
    const c = { flag };
    for (const [f, t] of Object.entries(FIELDS)) { c[f] = blank(t); if (inner[t] && !inline(t) && !ref) c[f].by = twice(`C.${f}[]`); }
    const cr = { obj: c };
    const test = (t, env) => (t.k === "turn" ? env.get(t.id) === t.n : c.flag > t.n);
    function ev(e, env) {
        if (++steps > 20000) throw new Stop();
        switch (e.k) {
        case "var": if (!ref) aimed(e.id, env); return env.get(e.id);
        case "field": { const at = env.get("given") ?? cr; return e.t !== "V" && is("C." + e.f) ? { obj: at.obj[e.f], held: true } : { base: at, f: e.f }; }
        case "at": {
            const l = ev(e.of, env), o = get(l);
            if (o.v[e.i] === undefined) throw new Stop();
            return !inline(o.t) && (ref || o.by !== false) ? { obj: o.v[e.i], held: true, made: o.by === undefined } : { base: l, i: e.i };
        }
        case "mods": { const l = ev(e.of, env); return mods(get(l)) ? { obj: get(l).mods, held: true } : { base: l, f: "mods" }; }
        case "list": return { obj: { t: "L", v: [...e.items] } };
        case "objs": return { obj: { t: e.t, v: e.items.map(i => { const o = get(ev(i, env)); return o.t === "V" ? clone(o) : o; }) } };
        case "item": { const m = ev(e.mods, env); return { obj: { t: e.t, n: e.n, mods: keep(m, mods(e)) } }; }
        case "copy": return { obj: shallow(get(ev(e.of, env))) };
        case "mine": { const l = ev(e.of, env); return is("Item.mods") ? { obj: get(l).mods, held: true } : { base: l, f: "mods" }; }
        case "either": return test(e.test, env) ? ev(e.a, env) : ev(e.b, env);
        case "call": {
            const own = new Map();
            e.f.params.forEach((p, i) => {
                const r = ev(e.args[i], env), a = p.mut && (p.t === "V" || e.args[i].k === "var") ? r : copied(r);
                // Made for the call, or handed as a value: the parameter's own, as it was then
                const box = !ref && !a.held && p.t !== "V" && (!a.base || !p.mut) && { obj: a.base ? value(get(a)) : a.obj };
                if (box && !a.base && inner[p.t] && !inline(p.t)) made(box.obj, twice(p.id + "[]"));
                if (box && twice(p.id)) { // One name before the call, two after: in the store from here
                    if (a.base) out.push(`!${p.id} is handed a place's own`);
                    own.set(p.id, { obj: box.obj, held: true });
                    return;
                }
                if (box) own.set("box " + p.id, box);
                own.set(p.id, box ? { base: { obj: box }, f: "obj", box: true } : a.box ? { ...a, lent: true } : a);
            });
            if (e.f.c === "given" && !ref) own.set("given", { obj: Object.defineProperties({}, Object.fromEntries(Object.keys(FIELDS).map(f => [f, asGiven(f)]))) });
            const at = line, r = run(e.f.body, own);
            line = at;
            if (!r) return null;
            if (ref || r.v.held || get(r.v).t === "V") return r.v;
            if (r.v.base && !r.v.box) out.push(`!${e.f.name} gives a place's own`);
            return { obj: get(r.v) }; // Nobody else's
        }
        }
    }
    // How a parameter that is only read has it: as it was. (Writing one of a list's own elements may give the list, and not
    // what was handed before, others of its own)
    const value = o => (o.t === "I" || o.t === "V" ? { t: o.t, n: o.n, mods: mods(o) ? o.mods : value(o.mods) } : { ...o, v: o.v.map(e => (e?.t && !o.by ? value(e) : e)) });
    // ...and a component. (A number of its own, or a handle, that has two names is another matter, which the proof lists by itself)
    const asGiven = f => {
        if (c[f].t !== "V") return is("C." + f) ? { get: () => c[f] } : { value: value(c[f]) };
        const of = { t: "V", mods: mods(c[f]) ? null : value(c[f].mods) };
        Object.defineProperty(of, "n", { get: () => c[f].n });
        if (!of.mods) Object.defineProperty(of, "mods", { get: () => c[f].mods });
        return { value: of };
    };
    const plainly = r => ({ base: { obj: { obj: clone(get(r)) } }, f: "obj" });
    const copied = r => (get(r).t === "V" ? plainly(r) : r);
    // A local is given what a line says: what the proof says it is from there on, for as long as that isn't in the store
    function bind(s, id, r, env) {
        if (get(r).t === "V") { const is = env.get(id); if (is) is.base.obj.obj = clone(get(r)); else env.set(id, plainly(r)); return; }
        if (ref) { env.set(id, r); return; }
        const said = does(s, id).filter(d => ["own", "name", "copy"].includes(d));
        if (said.length !== 1) out.push(`!${id} is ${said}`);
        if (r.base && said[0] !== "own" && !does(s, id).includes("follows")) { has(id, { obj: clone(get(r)) }, env); return; } // (A copy as of here says the same)
        if (said[0] === "copy" && !r.held) out.push(`!${id} has to be one of two`);
        const kind = r.held ? "a handle" : r.base ? "a place" : null; // One name is always one or the other
        if (kind) { if ((env.get("kind " + id) ?? kind) !== kind) out.push(`!${id} is both`); env.set("kind " + id, kind); }
        if (r.base && said[0] === "own" && r.box && !r.lent) { const o = get(r); r.base.obj.obj = GONE; has(id, { obj: o }, env); return; } // (Handed on: nobody may say the first again)
        if (r.base) { if (said[0] === "own") out.push(`!${id} has another's`); env.set(id, r); env.set("by " + id, s.id_); return; }
        if (!r.held && said[0] === "name") out.push(`!${id} names nothing`);
        has(id, r, env);
    }
    // Its own object, or a handle: in its slot unless that is one of the store's
    function has(id, r, env) {
        env.set("by " + id, "itself");
        const o = r.obj, handles = twice(id) || env.get("kind " + id) === "a handle"; // (On one of its lines, so on all)
        if (inner[o.t] && !inline(o.t)) { const by = twice(id + "[]"); if (by !== undefined && o.by !== undefined && o.by !== by && o.v.length && env.main) out.push(`!insides of ${id}`); made(o, by); }
        if (handles || r.held) { env.set(id, handles ? { obj: o, held: true } : r); return; }
        let box = env.get("box " + id);
        if (!box) env.set("box " + id, box = { obj: null });
        box.obj = o;
        env.set(id, { base: { obj: box }, f: "obj", box: true });
    }
    const logs = []; // ...as the program's own lines say it
    const tell = o => { if (inner[o.t] && o.t !== "MI") for (const e of o.v) logs.push(e.t === "L" ? `${e.v.length}` : `${e.n} ${e.mods.v.length}`); else if (o.t === "I" || o.t === "V") logs.push(`${o.n}`, `${o.mods.v.length}`); else logs.push(`${Object.keys(o.v).length}`); };
    const say = o => (o.t === "L" ? `[${o.v}]` : o.t === "I" || o.t === "V" ? `{${o.n} ${say(o.mods)}}` : `[${Array.from(o.v, e => (e ? say(e) : "-")).join().replace(/(,-)+$/, "").replace(/^-$/, "")}]`);
    function run(body, env) {
        for (const [n, s] of body.entries()) {
            if (++steps > 20000) throw new Stop();
            line = s.id_;
            switch (s.k) {
            case "var": bind(s, s.id, ev(s.v, env), env); break;
            case "push": get(ev(s.of, env)).v.push(s.n); break;
            case "bump": get(ev(s.of, env)).n += s.n; break;
            case "set": {
                if (s.into.k === "var") { bind(s, s.into.id, ev(s.v, env), env); break; }
                // C# works out what it's in first, then the value
                const of = s.into.k === "field" ? cr : ev(s.into.of, env);
                if (s.into.k === "at" && get(of).t !== "MI" && get(of).v[s.into.i] === undefined) throw new Stop();
                const v = ev(s.v, env), o = get(of), handles = ref || (s.into.k === "at" ? o.by !== false : s.into.k === "field" ? is("C." + s.into.f) : mods(o));
                if (handles && v.base && !v.box) get(v); // (It may be there no more)
                const k = keep(v, handles, s.into.k === "field" ? "C." + s.into.f : undefined);
                if (s.into.k === "field") c[s.into.f] = k;
                else if (s.into.k === "mods") o.mods = k;
                else { if (o.t !== "MI" && o.v[s.into.i] === undefined) throw new Stop(); o.v[s.into.i] = k; }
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
                bind(s, s.id, ref || o.by !== false ? { obj: o.v[s.i], held: true } : { base: l, i: s.i }, env);
                const r = run(s.body, env);
                if (r) return r;
                break;
            }
            case "remove": { const l = ev(s.of, env), o = get(l); if (o.t === "MI") { delete o.v[0]; break; } if (!o.v.length) throw new Stop(); o.v.shift(); break; }
            case "clear": get(ev(s.of, env)).v.length = 0; break;
            case "if": { const r = test(s.test, env) ? run(s.a, env) : s.b ? run(s.b, env) : null; if (r) return r; break; }
            case "for": for (let i = 0; i < 2; i++) { env.set(s.id, i); const r = run(s.body, env); if (r) return r; } break;
            case "each": {
                const over = ev(s.of, env), o = get(over), n = o.v.length, was = [...o.v];
                for (let i = 0; i < n; i++) {
                    if (ref && (o.v.length !== n || o.v.some((e, k) => e !== was[k]))) throw new Stop(); // C# throws
                    const at = get(over);
                    if (at.v[i] === undefined) throw new Stop();
                    bind(s, s.id, ref || at.by !== false ? { obj: at.v[i], held: true } : { base: over, i }, env);
                    const r = run(s.body, env);
                    if (r) return r;
                }
                if (ref && (o.v.length !== n || o.v.some((e, k) => e !== was[k]))) throw new Stop();
                break;
            }
            case "do": ev(s.c, env); break;
            case "say": { const o = get(ev(s.of, env)); out.push(say(o)); tell(o); break; }
            case "return": { const v = ev(s.v, env); return { v: get(v).t === "V" ? { obj: clone(get(v)) } : v }; }
            }
        }
        return null;
    }
    let ended = true;
    try { run(main, Object.assign(new Map(), { main: true })); } catch (e) { if (!(e instanceof Stop)) { if (ref) throw e; out.push("!" + e.stack); } ended = false; }
    if (ended) for (const f of Object.keys(FIELDS)) out.push(f + say(c[f]));
    if (ended && ref) logs.push(...allIn(c));
    return { out, logs, ended };
}

// All that is in the component, in the program's own lines at its end, and what those say
const inAll = Object.entries(FIELDS).map(([f, t]) => {
    const X = "c." + f, list = l => `foreach (int q in ${l}) Debug.Log($"${f} {q}");\n`, one = i => `Debug.Log($"${f} {${i}.n}");\n${list(i + ".mods")}`;
    return t === "L" ? list(X) : t === "I" || t === "V" ? one(X) : t === "MI" ? `for (int i = 0; i < 3; i++) if (${X}.Has(i))\n{\n${one(X + "[i]")}}\n`
        : `for (int i = 0; i < ${X}.count; i++)\n{\nDebug.Log($"${f} at {i}");\n${t === "LL" ? list(X + "[i]") : one(X + "[i]")}}\n`;
}).join("");
const allIn = c => Object.entries(FIELDS).flatMap(([f, t]) => {
    const list = l => l.v.map(q => `${f} ${q}`), one = o => [`${f} ${o.n}`, ...list(o.mods)], o = c[f];
    return t === "L" ? list(o) : t === "I" || t === "V" ? one(o) : t === "MI" ? [0, 1, 2].flatMap(i => (o.v[i] ? one(o.v[i]) : [])) : o.v.flatMap((e, i) => [`${f} at ${i}`, ...(t === "LL" ? list(e) : one(e))]);
});

{
    const games = []; // For --games
    const from = +(option("from") ?? 1), count = +(option("count") ?? 5000), work = option("work");
    if (!option("purrc") || !work) throw Error("--purrc and --work are needed: see the top of this file");
    mkdirSync(work, { recursive: true });
    const seeds = Array.from({ length: count }, (_, i) => from + i);
    let flips = 0, seen = 0, refused = 0, whole = 0, wrong = 0, provedPlaces = 0, allPlaces = 0; const why = new Map(), bad = [];
    // Many in one game, each with names of its own
    const PER = 50, lots = [];
    for (let i = 0; i < seeds.length; i += PER) lots.push(seeds.slice(i, i + PER));
    const one = async list => {
        const file = join(work, `g${list[0]}.purr`), alone = seed => text(make(seed)).replace(/^scene Main.*\n.*\n/m, "").replace(/\b(Item|Pack|C|F\d+|Go|Flag|[vpi]\d+)\b/g, `$1_${seed}`);
        const game = `scene Main { }\nevent(EarlySpawned) Setup(with Main) { ${list.map(n => `Spawn(C_${n});`).join(" ")} }\n` + list.map(n => alone(n).replace(/\/\/@/g, `//@${n}_`)).join("\n");
        writeFileSync(file, game);
        const r = await prove(file, join(work, "og" + list[0]), list.map(n => "Pack_" + n).join());
        if (r.over) { console.log(`purrc went over ${r.over} in one of the seeds ${list[0]} to ${list.at(-1)}: ${file}`); process.exit(1); }
        if (r.failed) { refused += list.length; const m = /error: (.*)/.exec(r.failed)?.[1]?.replace(/'[^']*'/g, "'_'") ?? r.failed.slice(0, 100); why.set(m, [(why.get(m)?.[0] ?? 0) + 1, list[0]]); return; }
        const kept = new Map();
        for (const q of r.said.places) kept.set(q.of + "." + q.name + q.path, q.twice);
        for (const q of [...r.said.locals, ...r.said.params]) kept.set(q.name + q.path, q.twice);
        for (const q of r.said.places) { allPlaces++; if (!q.twice) provedPlaces++; }
        const at = new Map(), lines = new Map(); // What it says of each line's locals
        game.split("\n").forEach((l, i) => { const id = /\/\/@(\S+)$/.exec(l)?.[1]; if (id) at.set(id, i + 1); });
        for (const l of r.said.lines) lines.set(l.line + l.name, [...(lines.get(l.line + l.name) ?? []), l.does, ...(l.follows ? ["follows"] : [])]);
        for (const seed of list) {
            const p = make(seed), sites = new Map(), does = (s, id) => lines.get(at.get(seed + "_" + s.id_) + `${id}_${seed}`) ?? [];
            text(p);
            if (option("games")) {
                const flag = seed % 3 * 2, meant = play(p, flag);
                if (meant.ended) games.push({ id: seed, of: `seed ${seed}`, text: alone(seed).replace(/ \/\/@\d+/g, "").replace(/\}\s*$/, inAll.replace(/\bc\./g, "c.") + "}\n").replaceAll('Debug.Log($"', `Debug.Log($"@${seed} `).replace(/^scene Main.*$|^event\(EarlySpawned\).*$/gm, ""), spawn: `C_${seed} { flag = ${flag} }`, expected: meant.logs.join("|"), many: true });
            }
            const of = n => kept.get(n.replace(/^(Item|Pack|C|[vpi]\d+)\b/, `$1_${seed}`));
            if (TEETH) for (const name of ["Item.mods", "Pack.mods", ...Object.entries(FIELDS).flatMap(([f, t]) => (inner[t] && !inline(t) ? ["C." + f, "C." + f + "[]"] : ["C." + f]))]) {
                if (!of(name)) continue;
                flips++;
                if ([0, 2, 4].some(flag => { const a = play(p, flag), b = play(p, flag, n => (n === name ? false : of(n)), does); return a.out.some((l, i) => l !== b.out[i]) || b.out.some(l => l[0] === "!"); })) seen++;
            }
            for (const flag of [0, 2, 4]) {
                const a = play(p, flag), b = play(p, flag, of, does, sites);
                if (a.ended) whole++;
                const same = a.ended ? a.out.join() === b.out.join() : a.out.every((l, i) => l === b.out[i]) && !b.out.some(l => l[0] === "!");
                if (!same) { wrong++; bad.push({ seed, flag, a: a.out, b: b.out }); break; }
            }
        }
    };
    await Promise.all(Array.from({ length: 2 }, async () => { while (lots.length) await one(lots.shift()); }));
    console.log(`${count} programs, ${refused} refused by purrc, ${whole} runs to the end, ${provedPlaces} of ${allPlaces} places proved, ${wrong} wrong: ${bad.slice(0, 12).map(b => b.seed + "/" + b.flag).join(" ")}`);
    if (option("games")) writeFileSync(option("games"), JSON.stringify(games));
    if (flips) console.log(`${flips} places taken for proved: ${seen} give another answer`);
    for (const [m, [n, seed]] of [...why].sort((a, b) => b[1][0] - a[1][0]).slice(0, 8)) console.log(`  ${n} ${m} (${seed})`);
    if (bad[0]) { bad.sort((x, y) => text(make(x.seed)).length - text(make(y.seed)).length); const b = bad[0]; console.log(b.seed, b.flag, "\n as it means:", b.a.join(" | "), "\n as proved:  ", b.b.join(" | ")); }
    if (refused || wrong || !provedPlaces) process.exit(1);
}
