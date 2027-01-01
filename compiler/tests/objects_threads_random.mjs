// A game of random programs whose entities each have lists and objects of their own, for threads: in every system each row
// changes its entity's, itself and through functions that are handed the component, a list or an object. A program only
// changes what its entities have (mood 0), makes objects too (1), puts the ones it has in its other places (2), or has
// entities that share some from the third tick on, and each its own again later (3).
//
// The answers are JavaScript's: each line is written in it too, where lists and objects are shared by every name. After each
// tick each program adds up what its entities have. e2e/objects_threads_random_test.c plays the game on one thread and on
// several, which have to be the same match after every tick.
//
//   node compiler/tests/objects_threads_random.mjs <game.purr> <seed> [<programs>]
import { mkdirSync, writeFileSync } from "node:fs";
import { dirname } from "node:path";

const [, , out, seedText, countText] = process.argv, first = Number(seedText), COUNT = Number(countText ?? 16), TICKS = 8;
if (!out || !(first > 0)) throw Error("needs the file to write and a seed: see the top of this file");

// JavaScript's lists, with the names Purr has for what's done to them
class List {
    constructor(...of) { this.of = of; }
    get count() { return this.of.length; }
    at(i) { if (!(i >= 0 && i < this.of.length)) throw Error(`no element ${i}`); return this.of[i]; }
    set(i, v) { this.at(i); this.of[i] = v; }
    Add(v) { this.of.push(v); }
    Clear() { this.of.length = 0; }
    RemoveAt(i) { this.at(i); this.of.splice(i, 1); }
}
const item = (v, log = new List()) => ({ v, log });

function make(seed, id) {
    let state = seed * 2654435761 >>> 0 || 1;
    const rnd = n => { state ^= state << 13; state >>>= 0; state ^= state >>> 17; state ^= state << 5; state >>>= 0; return state % n; };
    const pick = of => of[rnd(of.length)];
    const mood = rnd(4), rows = rnd(8) === 0 ? 1100 : 12 + rnd(60);
    let names = 0;
    const name = () => `x${names++}`;
    const both = (p, j = p) => ({ p, j });

    // Places that have a list, and ones that have an object; `env`: the component's name, or none, and what else there is
    const lists = env => [...(env.m ? ["m.a", "m.b", "m.one.log", "m.two.log"] : []), ...env.lists, ...env.items.map(i => `${i}.log`)];
    const items = env => [...(env.m ? ["m.one", "m.two"] : []), ...env.items];

    function int(env, depth = 0) {
        const list = lists(env).length ? pick(lists(env)) : null, one = items(env).length ? pick(items(env)) : null, r = rnd(12);
        if (r < 2 || depth > 2) return both(String(rnd(40)));
        if (r < 4 && env.m) return both(pick(["m.n", "m.id"]));
        if (r < 5 && env.ints.length) return both(pick(env.ints));
        if (r < 7 && list) return both(`${list}.count`);
        if (r < 9 && list) { const i = rnd(3), other = rnd(9); return both(`(${list}.count > ${i} ? ${list}[${i}] : ${other})`, `(${list}.count > ${i} ? ${list}.at(${i}) : ${other})`); }
        if (r < 10 && one) return both(`${one}.v`);
        if (r < 11 && env.m) return both("m.items.count");
        const a = int(env, depth + 1), b = int(env, depth + 1);
        return rnd(2) ? both(`(${a.p} + ${b.p})`, `(${a.j} + ${b.j})`) : both(`(${a.p} * 3 % 97)`, `(${a.j} * 3 % 97)`);
    }
    const small = env => { const e = int(env); return both(`(${e.p}) % 1009`, `(${e.j}) % 1009`); };

    // A list or an object that's made where it stands
    function newList(env) {
        const given = Array.from({ length: rnd(4) }, () => small(env));
        if (rnd(3) === 0) return both(`Listed_#(${given.length ? given[0].p : 3})`, `Listed(${given.length ? given[0].j : 3})`);
        return both(`[${given.map(e => e.p).join(", ")}]`, `new List(${given.map(e => e.j).join(", ")})`);
    }
    function newItem(env) {
        const e = small(env);
        if (rnd(3) === 0) return both(`Made_#(${e.p})`, `Made(${e.j})`);
        if (rnd(3) === 0) { const list = newList(env); return both(`Item_# { v = ${e.p}, log = ${list.p} }`, `item(${e.j}, ${list.j})`); }
        return both(`Item_# { v = ${e.p} }`, `item(${e.j})`);
    }

    const block = (env, depth, most = 3) => {
        const own = { ...env, lists: [...env.lists], items: [...env.items], ints: [...env.ints] };
        const all = Array.from({ length: 1 + rnd(most) }, () => stmt(own, depth + 1));
        return both(`{ ${all.map(s => s.p).join(" ")} }`, `{ ${all.map(s => s.j).join(" ")} }`);
    };

    function stmt(env, depth = 0) {
        const r = rnd(env.mood > 0 ? 24 : 14), list = pick(lists(env)), one = items(env).length ? pick(items(env)) : null;
        if (r === 0 && env.m) { const e = small(env); return both(`m.n = ${e.p};`, `m.n = ${e.j};`); }
        if (r <= 3) { const e = small(env); return both(`if (${list}.count < 12) ${list}.Add(${e.p}); else ${list}.Clear();`, `if (${list}.count < 12) ${list}.Add(${e.j}); else ${list}.Clear();`); }
        if (r === 4) { const i = rnd(4), e = small(env); return both(`if (${list}.count > ${i}) ${list}[${i}] = ${e.p};`, `if (${list}.count > ${i}) ${list}.set(${i}, ${e.j});`); }
        if (r === 5) { const i = rnd(6); return both(`if (${list}.count > ${i}) ${list}.RemoveAt(${i});`); }
        if (r === 6 && one) { const e = small(env); return both(`${one}.v = ${e.p};`, `${one}.v = ${e.j};`); }
        if (r === 7 && env.m) { const x = name(); return both(`foreach (int ${x} in ${list}) m.n = (m.n * 3 + ${x}) % 1009;`, `for (const ${x} of ${list}.of) m.n = (m.n * 3 + ${x}) % 1009;`); }
        if (r === 8 && depth < 2) {
            const x = name(), body = block({ ...env, ints: [...env.ints, x] }, depth), times = 1 + rnd(3);
            return both(`for (int ${x} = 0; ${x} < ${times}; ${x}++) ${body.p}`, `for (let ${x} = 0; ${x} < ${times}; ${x}++) ${body.j}`);
        }
        if (r === 9 && depth < 2) { const e = int(env), yes = block(env, depth), no = block(env, depth); return both(`if (${e.p} % 3 == 0) ${yes.p} else ${no.p}`, `if (${e.j} % 3 === 0) ${yes.j} else ${no.j}`); }
        if (r === 10 && env.m && depth < 2) { // One of its own, by a name of its own
            const x = name(), e = int(env), body = block({ ...env, items: [...env.items, x] }, depth);
            return both(`if (m.items.count > 0) { mut Item_# ${x} = m.items[${e.p} % m.items.count]; ${x}.v += 1; ${body.p} }`,
                `if (m.items.count > 0) { let ${x} = m.items.at(${e.j} % m.items.count); ${x}.v += 1; ${body.j} }`);
        }
        if (r === 11 && depth < 2) { // ...a list of its own too
            const x = name(), body = block({ ...env, lists: [...env.lists, x] }, depth);
            return both(`{ mut List<int> ${x} = ${list}; ${x}.Add(1); ${body.p} }`, `{ let ${x} = ${list}; ${x}.Add(1); ${body.j} }`);
        }
        if (env.calls) { // What its functions do, each for what it's handed
            const f = pick(env.calls.filter(f => f.mood <= env.mood && (f.takes !== "mob" || env.m) && (f.takes !== "item" || one)));
            if (f && r < 20) {
                const e = small(env), what = f.takes === "mob" ? "m" : f.takes === "item" ? one : list;
                return both(`${f.name}_#(${what}, ${e.p});`, `${f.name}(${what}, ${e.j});`);
            }
        }
        if (env.mood > 0) {
            const q = rnd(env.mood > 1 ? 14 : 8);
            if (q < 2 && depth < 2) { // One that goes as the row does, unless something keeps it
                const x = name(), made = newList(env), body = block({ ...env, lists: [...env.lists, x] }, depth, 4);
                const end = env.m ? `m.n = (m.n + ${x}.count) % 1009;` : `if (${list}.count < 12) ${list}.Add(${x}.count);`;
                return both(`{ mut List<int> ${x} = ${made.p}; ${body.p} ${end} }`, `{ let ${x} = ${made.j}; ${body.j} ${end} }`);
            }
            if (q < 4 && env.m) { const x = pick(["a", "b"]), made = newList(env); return both(`m.${x} = ${made.p};`, `m.${x} = ${made.j};`); }
            if (q < 6 && env.m) { const x = pick(["one", "two"]), made = newItem(env); return both(`m.${x} = ${made.p};`, `m.${x} = ${made.j};`); }
            if (q < 8 && env.m) { const made = newItem(env); return both(`if (m.items.count < 6) m.items.Add(${made.p}); else m.items.RemoveAt(0);`, `if (m.items.count < 6) m.items.Add(${made.j}); else m.items.RemoveAt(0);`); }
            if (q < 9 && env.m) return both("m.a = m.b;");
            if (q < 10 && env.m) return both(pick(["m.one = m.two;", "m.two = m.one;"]));
            if (q < 11 && env.m && one) return both(`if (m.items.count < 6) m.items.Add(${one}); else m.items.Clear();`);
            if (q < 12 && one) return both(`${one}.log = ${list};`);
            if (q < 13 && env.m) { const e = int(env); return both(`if (m.items.count > 0) m.one = m.items[${e.p} % m.items.count];`, `if (m.items.count > 0) m.one = m.items.at(${e.j} % m.items.count);`); }
            if (env.m) return both(`m.${pick(["a", "b"])} = ${list};`);
        }
        return env.m ? both("m.n = (m.n + 1) % 1009;") : both(`if (${list}.count < 12) ${list}.Add(5);`);
    }

    // Functions, each of one kind, which call those before them
    const calls = [];
    for (let k = 0; k < 5; k++) {
        const takes = pick(["mob", "mob", "list", "item"]), own = Math.min(mood, rnd(3)), f = { name: `F${k}`, takes, mood: own };
        const env = { m: takes === "mob", lists: takes === "list" ? ["l"] : [], items: takes === "item" ? ["i"] : [], ints: ["by"], mood: own, calls: [...calls] };
        const body = Array.from({ length: 1 + rnd(4) }, () => stmt(env, 1)), what = { mob: "mut Mob_# m", list: "mut List<int> l", item: "mut Item_# i" }[takes];
        f.p = `void ${f.name}_#(${what}, int by)\n{\n${body.map(s => `    ${s.p}\n`).join("")}}\n`;
        f.j = `function ${f.name}(${{ mob: "m", list: "l", item: "i" }[takes]}, by) { ${body.map(s => s.j).join(" ")} }`;
        calls.push(f);
    }
    // Systems: most only change what their entities have, whatever the program's mood, as those go on threads today
    const systems = Array.from({ length: 3 + rnd(3) }, () => {
        const own = rnd(3) ? 0 : mood, env = { m: true, lists: [], items: [], ints: [], mood: own, calls };
        return Array.from({ length: 2 + rnd(4) }, () => stmt(env));
    });
    const share = mood === 3 ? { from: 3, until: 6, many: 1 + rnd(4) } : null;

    const of = text => text.replaceAll("#", id);
    let last = null;
    const after = () => (last ? `[After(${last})] ` : ""), text = [];
    text.push(`struct Item_# { int v; List<int> log; }`);
    text.push(`component Mob_# { int id; int n; List<int> a; List<int> b; Item_# one; Item_# two; List<Item_#> items; }`);
    text.push(`singleton Pool_# { List<Item_#> items; List<int> row; int sum; }`);
    text.push(`List<int> Listed_#(int from) { mut List<int> l = []; for (int i = 0; i < 3; i++) l.Add((from + i * 7) % 1009); return l; }`);
    text.push(`Item_# Made_#(int v) { mut Item_# i = Item_# { v = v }; i.log.Add(v); return i; }`);
    text.push(...calls.map(f => f.p));
    if (share) {
        text.push(`[Tick] system Shared_#(mut Pool_# pool, Time time)\n{\n    if (time.tick == ${share.from}) for (int i = 0; i < ${share.many}; i++) pool.items.Add(Item_# { v = i });\n`
            + `    if (time.tick == ${share.until}) pool.items.Clear();\n}`);
        text.push(`[Tick] [After(Shared_#)] system Shares_#(mut Mob_# m, Pool_# pool, Time time)\n{\n    if (time.tick == ${share.from} && m.id % 3 == 0) m.one = pool.items[m.id % pool.items.count];\n`
            + `    if (time.tick == ${share.until} && m.id % 3 == 0) m.one = Item_# { v = m.id };\n}`);
        last = "Shares_#";
    }
    systems.forEach((body, k) => {
        text.push(`[Tick] ${after()}system Step${k}_#(mut Mob_# m)\n{\n${body.map(s => `    ${s.p}\n`).join("")}}`);
        last = `Step${k}_#`;
    });
    text.push(`int Digest_#(Mob_# m)
{
    mut int d = m.n + m.id;
    foreach (int x in m.a) d = (d * 31 + x) % 10007;
    d = d * 31 % 10007 + 1;
    foreach (int x in m.b) d = (d * 31 + x) % 10007;
    d = (d * 31 + m.one.v) % 10007;
    foreach (int x in m.one.log) d = (d * 31 + x) % 10007;
    d = (d * 31 + m.two.v) % 10007;
    foreach (int x in m.two.log) d = (d * 31 + x) % 10007;
    foreach (var i in m.items)
    {
        d = (d * 31 + i.v) % 10007;
        foreach (int x in i.log) d = (d * 31 + x) % 10007;
    }
    return d;
}
[Tick] ${after()}system Sum_#(mut Pool_# pool, query (Mob_# m) mobs)
{
    mut int sum = 0;
    foreach (var row in mobs) sum = (sum + Digest_#(row.m) * (row.m.id % 89 + 1)) % 1000003;
    pool.sum = sum;
}`);

    // The same in JavaScript, a tick after the other
    const play = new Function("List", "item", "rows", "TICKS", `
        const Listed = from => new List(...[0, 1, 2].map(i => (from + i * 7) % 1009));
        const Made = v => item(v, new List(v));
        ${calls.map(f => f.j).join("\n")}
        const mobs = Array.from({ length: rows }, (_, id) => ({ id, n: id % 7, a: new List(id % 5, 2), b: new List(), one: item(id % 11), two: item(1), items: new List() })), sums = [];
        for (const m of mobs) for (let i = 0; i < m.id % 3; i++) m.items.Add(item(i));
        let pool = [];
        for (let tick = 0; tick < TICKS; tick++) {
            ${share ? `if (tick === ${share.from}) pool = Array.from({ length: ${share.many} }, (_, v) => item(v));
            if (tick === ${share.from}) for (const m of mobs) if (m.id % 3 === 0) m.one = pool[m.id % pool.length];
            if (tick === ${share.until}) for (const m of mobs) if (m.id % 3 === 0) m.one = item(m.id);` : ""}
            ${systems.map(body => `for (const m of mobs) { ${body.map(s => s.j).join(" ")} }`).join("\n            ")}
            let sum = 0;
            for (const m of mobs) {
                let d = m.n + m.id;
                for (const x of m.a.of) d = (d * 31 + x) % 10007;
                d = d * 31 % 10007 + 1;
                for (const x of m.b.of) d = (d * 31 + x) % 10007;
                for (const i of [m.one, m.two, ...m.items.of]) { d = (d * 31 + i.v) % 10007; for (const x of i.log.of) d = (d * 31 + x) % 10007; }
                sum = (sum + d * (m.id % 89 + 1)) % 1000003;
            }
            sums.push(sum);
        }
        return sums;`);
    return { id, seed, mood, rows, text: of(text.join("\n")), sums: play(List, item, rows, TICKS) };
}

const all = Array.from({ length: COUNT }, (_, i) => make(first * 1000 + i, i));
mkdirSync(dirname(out), { recursive: true });
writeFileSync(out, `scene Main { }

// How many of the programs' sums were what they have to be, and how many weren't
singleton AllSaid { int right; int wrong; int programs; }

void HasToBe(int program, int seed, int tick, int sum, int want) given (mut AllSaid all)
{
    if (sum == want) { all.right++; return; }
    all.wrong++;
    Debug.Log($"program {program}, seed {seed}, tick {tick}: {sum}, not {want}");
}

event(EarlySpawned) Setup(with Main)
{
${all.map(p => `    for (int id = 0; id < ${p.rows}; id++)
    {
        mut Mob_${p.id} m = Mob_${p.id} { id = id, n = id % 7, a = [id % 5, 2], one = Item_${p.id} { v = id % 11 }, two = Item_${p.id} { v = 1 } };
        for (int i = 0; i < id % 3; i++) m.items.Add(Item_${p.id} { v = i });
        Spawn(m);
    }`).join("\n")}
}

${all.map(p => `// Seed ${p.seed}, mood ${p.mood}, ${p.rows} entities\n${p.text}`).join("\n\n")}

${all.map(p => `int Want_${p.id}(int tick)\n{\n    switch (tick)\n    {\n${p.sums.map((s, t) => `        case ${t}: return ${s};\n`).join("")}        default: return -1;\n    }\n}`).join("\n")}

${all.map(p => `[Tick] [After(Sum_${p.id})]${p.id ? ` [After(Check_${p.id - 1})]` : ""} system Check_${p.id}(Pool_${p.id} pool, mut AllSaid all, Time time)
{
    if (time.tick < ${TICKS}) HasToBe(${p.id}, ${p.seed}, time.tick, pool.sum, Want_${p.id}(time.tick));
    all.programs = ${all.length};
}`).join("\n")}

// plain values:
`);
