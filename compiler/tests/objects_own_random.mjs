// A game of random programs with lists and maps that a local has, and what each has to end with. A list only one local ever
// has stays a plain value (compiler/src/mentions.h, 5). A third of these programs have only such ones, and each of the others
// does one of WAYS, that gives a list a second name or might, and then changes it by one name to read it by the other. Each
// program has a type of its own in its lists, so that one can't put another's in the store.
//
// The answers are JavaScript's: each program is written in it too, with lists that every name shares. The game is built twice,
// with the types that have to be in the store there and with all of them (e2e/objects_random_test.c).
//
//   node compiler/tests/objects_own_random.mjs <game.purr> <seed> [<programs>]
//   node compiler/tests/objects_own_random.mjs --plain <purrc> <game.purr> <folder>     that most of them have plain lists
import { spawnSync } from "node:child_process";
import { mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";

if (process.argv[2] === "--plain") {
    const [, , , purrc, game, folder] = process.argv;
    mkdirSync(folder, { recursive: true });
    const said = spawnSync(purrc, [game, "-o", folder, "--sharing", join(folder, "types.tsv")], { encoding: "utf8" });
    if (said.status !== 0) throw Error(said.stdout + said.stderr);
    const stored = new Set([...readFileSync(join(folder, "types.tsv"), "utf8").matchAll(/^(?:List<|Map<int, )N_(\d+)>\t/gm)].map(m => m[1]));
    const text = readFileSync(game, "utf8"), all = [...text.matchAll(/^\/\/ Seed \d+, (\d+) that may share\nstruct N_(\d+)/gm)];
    const calm = all.filter(m => m[1] === "0"), plain = calm.filter(m => !stored.has(m[2]));
    console.log(`${plain.length} of ${calm.length} programs that share nothing have plain lists and maps, and ${all.length - stored.size - plain.length} of the other ${all.length - calm.length}`);
    if (calm.length < 5 || plain.length < calm.length) throw Error(`stored: ${calm.filter(m => stored.has(m[2])).map(m => m[2]).join(" ")}`);
    process.exit(0);
}
const [, , out, seedText, countText] = process.argv, first = Number(seedText), COUNT = Number(countText ?? 80);
if (!out || !(first > 0)) throw Error("needs the file to write and a seed: see the top of this file");

// What may give a list a second name: where the other comes from, and where it goes
const FROM = ["name", "place", "gives", "either", "back", "copy", "row"], TO = ["var", "set", "field", "add"];
const WAYS = [...FROM.flatMap(from => TO.map(to => [to, from])), ...["look", "block", "loop", "sort", "call", "touch", "fill", "renew", "bump", "count", "kept", "keep"].map(way => [way])];
// ...and what a loop over what a component has does to that, or calls
const EACH = ["add", "set", "other", "rows", "touch", "next", "gives", "keep", "put"];
WAYS.push(...EACH.map(from => ["each", from]));

// Each part of a program is written twice: { p: in Purr, j: in JavaScript }. `#` stands for the program's number. `mood`: it
// shares nothing (0), does so in this one way (1), or in all (2)
function make(seed, id, mood, [way, from]) {
    let state = seed * 2654435761 >>> 0 || 1;
    const rnd = n => { state ^= state << 13; state >>>= 0; state ^= state >>> 17; state ^= state << 5; state >>>= 0; return state % n; };
    const pick = list => list[rnd(list.length)];
    let names = 0, risks = 0;
    const risky = kind => (mood === 2 ? rnd(4) === 0 : mood === 1 && way === kind && risks < 6 && rnd(2) === 0) && !!++risks;
    const both = (p, j = p) => ({ p, j });
    const lists = env => env.has.filter(v => v.t === "L"), maps = env => env.has.filter(v => v.t === "M");
    const list = env => { const v = pick(lists(env)); return v && both(v.id); };
    const field = env => env.c && both(`c.${pick(["f", "g"])}`);
    const N = v => both(`N_# { v = ${v.p} }`, `{ v: ${v.j} }`);

    function int(env, depth = 0) {
        const r = rnd(mood ? 16 : 14), x = list(env);
        if (env.simple) return both(rnd(2) ? "t" : String(rnd(40)));
        if (r < 3 || depth > 2) return both(String(rnd(40)));
        if (r < 5) return both("t");
        if (r < 8 && x) return both(`${x.p}.count`);
        if (r < 10 && x) { const i = rnd(3) ? 0 : 1, other = rnd(9); return both(`(${x.p}.count > ${i} ? ${x.p}[${i}].v : ${other})`, `(${x.j}.count > ${i} ? ${x.j}.at(${i}).v : ${other})`); }
        if (r < 11 && env.c) return both("c.n");
        if (r < 12 && env.c && env.next) return both("Next_#(c)", "Next(c)");
        if (r < 13 && depth < 2) { // Lines in the middle of one. (What they change of a list around them puts it in the store)
            const own = { ...env, has: [...env.has], frozen: env.frozen || !risky("block") }, body = [];
            for (let k = 1 + rnd(2); k > 0; k--) body.push(stmt(own, 2));
            body.push(read(own, env.has.length));
            const last = int(own, 3);
            return both(`purr_value {\n${body.map(b => b?.p ?? "").join("")}return ${last.p};\n}`, `(() => {\n${body.map(b => b?.j ?? "").join("")}return ${last.j};\n})()`);
        }
        if (r > 13 && x && risky("look")) return pick([both(`Look_#(${x.p})`, `Look(${x.j})`), both(`${x.p}.Copy().count`, `${x.j}.count`)]);
        return both(String(rnd(9)));
    }
    function made(env, depth = 0) {
        const r = rnd(10);
        if (r > 6 && env.makes?.length && !env.simple) {
            const f = pick(env.makes.filter(f => !f.c || (env.c && !env.frozen))) ?? null, a = int(env, 2);
            if (f) return both(`${f.name}_#(${f.c ? "c, " : ""}${a.p})`, `${f.name}(${f.c ? "c, " : ""}${a.j})`);
        }
        const items = Array.from({ length: rnd(4) }, () => N(int(env, depth + 1)));
        return both(`[${items.map(i => i.p).join(", ")}]`, `new L([${items.map(i => i.j).join(", ")}])`);
    }
    // What may be another name of a list that something has
    function shared(env, not) {
        const x = list({ ...env, has: env.has.filter(v => v.id !== not) }), y = list(env), f = field(env), n = rnd(60), ways = {};
        if (x) Object.assign(ways, { name: x, back: both(`Back_#(${x.p})`, `Back(${x.j})`), copy: both(`${x.p}.Copy()`, `${x.j}.copy()`), either: both(`(t > ${n} ? ${x.p} : ${y.p})`) });
        if (f) Object.assign(ways, { place: f, gives: both("Kept_#(c)", "c.g"), row: both(`(c.rows.count > 0 ? c.rows[0] : ${f.p})`, `(c.rows.count > 0 ? c.rows.at(0) : ${f.j})`) });
        const one = mood === 1 ? ways[from] : pick(Object.values(ways)); // (None where there's nothing to name)
        return one && both(one.p, `same(${one.j})`);
    }
    function over(x) {
        const q = "q" + names++;
        return [q, both(`foreach (var ${q} in ${x.p})`, `for (const ${q} of ${x.j}.each())`)];
    }
    function stmt(env, depth) {
        const x = env.frozen ? null : list(env), any = list(env), f = env.frozen ? null : field(env), r = rnd(30), add = both("t");
        const set = v => both(`t = (t * 3 + ${v.p}) % 997;\n`, `t = (t * 3 + ${v.j}) % 997;\n`);
        if (r < 4) return set(int(env));
        if (r < 7 && !env.frozen) return local(env);
        if (r < 11 && x) { const v = N(int(env)), at = rnd(4) === 0; return both(`${x.p}.${at ? "Insert(0, " : "Add("}${v.p});\n`, `${x.j}.${at ? "insert(0, " : "add("}${v.j});\n`); }
        if (r < 12 && x) { const i = rnd(2); return both(`if (${x.p}.count > 1) ${x.p}.RemoveAt(${i});\n`, `if (${x.j}.count > 1) ${x.j}.removeAt(${i});\n`); }
        if (r < 13 && x) return rnd(3) ? both(`if (${x.p}.count > 0) ${x.p}[0].v += 3;\n`, `if (${x.j}.count > 0) ${x.j}.at(0).v += 3;\n`) : both(`${x.p}.Clear();\n`, `${x.j}.clear();\n`);
        if (r < 14 && x) { const v = N(int(env)); return both(`if (${x.p}.count > 0) ${x.p}[0] = ${v.p};\n`, `if (${x.j}.count > 0) ${x.j}.set(0, ${v.j});\n`); }
        if (r < 15 && x) { const v = made(env); return both(`${x.p} = ${v.p};\n`, `${x.j} = ${v.j};\n`); }
        if (r < 17 && f && depth < 2 && rnd(3) === 0) return through(env, depth, false);
        if (r < 17 && any && depth < 2) { // A loop over it, which may change another list; and with luck this one, and then it stops
            const [q, head] = over(any), own = { ...env, has: env.has.filter(v => mood > 1 || v.id !== any.p), makes: null }, body = [];
            const around = own.has.length;
            for (let k = rnd(3); k > 0; k--) body.push(stmt(own, depth + 1));
            body.push(read(own, around));
            const other = env.frozen ? null : list(own);
            if (other && rnd(2)) body.push(both(`${other.p}.Add(${q});\n`, `${other.j}.add({ ...${q} });\n`));
            if (!env.frozen && rnd(2) && risky("loop")) body.push(pick([both(`${any.p}.Add(${q});\nbreak;\n`, `${any.j}.add({ ...${q} });\nbreak;\n`),
                both(`${any.p} = [${q}];\n`, `${any.j} = new L([{ ...${q} }]);\n`)]));
            return both(`${head.p}\n{\nt = (t * 3 + ${q}.v) % 997;\n${body.map(b => b?.p ?? "").join("")}}\n`, `${head.j} {\nt = (t * 3 + ${q}.v) % 997;\n${body.map(b => b?.j ?? "").join("")}}\n`);
        }
        if (r < 18 && x) { // In order, by a comparison that may look at another list, and with luck at this one
            const k = rnd(4), y = k === 1 && risky("sort") ? pick(lists(env).filter(v => v.id !== x.p)) : null, by = y ? `${y.id}.count > 1` : k === 2 && risky("sort") ? `${x.p}.count > 2` : null;
            return both(`${x.p}.Sort(l, r) { return ${by ? `${by} ? l.v > r.v : ` : ""}l.v < r.v; }\n`, `${x.j}.sort((a, b) => ${by ? `${by} ? b.v - a.v : ` : ""}a.v - b.v);\n`);
        }
        if (r < 20 && depth < 2) {
            const a = block({ ...env, has: [...env.has] }, depth + 1), b = block({ ...env, has: [...env.has] }, depth + 1), n = rnd(2) ? int(env, 2) : both("t"), k = rnd(40);
            return both(`if (${n.p} > ${k})\n{\n${a.p}}\nelse\n{\n${b.p}}\n`, `if (${n.j} > ${k}) {\n${a.j}} else {\n${b.j}}\n`);
        }
        if (r < 21 && depth < 2) {
            const i = "i" + names++, a = block({ ...env, has: [...env.has] }, depth + 1);
            return both(`for (int ${i} = 0; ${i} < 2; ${i}++)\n{\n${a.p}}\n`, `for (let ${i} = 0; ${i} < 2; ${i}++) {\n${a.j}}\n`);
        }
        if (r < 23 && maps(env).length) {
            const m = pick(maps(env)).id, k = rnd(3), v = N(int(env)), q = "q" + names++;
            const ways = [both(`if (${m}.TryGet(${k}, out var ${q})) t = (t * 3 + ${q}.v) % 997;\n`, `if (${m}.has(${k})) t = (t * 3 + ${m}.at(${k}).v) % 997;\n`),
                both(`t += ${m}.count;\n`)];
            if (!env.frozen) ways.push(both(`if (${m}.Has(${k})) ${m}[${k}].v += 2;\n`, `if (${m}.has(${k})) ${m}.at(${k}).v += 2;\n`), both(`${m}[${k}] = ${v.p};\n`, `${m}.set(${k}, ${v.j});\n`), both(`${m}.Remove(${k});\n`, `${m}.remove(${k});\n`), both(`${m} = [${k}: ${v.p}];\n`, `${m} = new M([[${k}, ${v.j}]]);\n`));
            return pick(ways);
        }
        if (r < 25 && f) { // What the component has, at a place of it
            const calm = { ...env, simple: !risky("call") }, v = int(calm), w = made(calm); // (A call in a line with such a place puts its list in the store)
            return pick([both(`${f.p}.Add(${N(v).p});\n`, `${f.j}.add(${N(v).j});\n`), both(`${f.p} = ${w.p};\n`, `${f.j} = ${w.j};\n`), both(`if (${f.p}.count > 0) ${f.p}[0].v += 5;\n`, `if (${f.j}.count > 0) ${f.j}.at(0).v += 5;\n`),
                both(`c.rows.Add(${w.p});\n`, `c.rows.add(${w.j});\n`), set(both(`${f.p}.count`))]);
        }
        if (r > 24 && !env.frozen) {
            const s = risk(env, x, f);
            if (s) return changed(env, s, x);
        }
        return any && rnd(3) ? set(int(env)) : null;
    }
    // A loop over what the component has, which leaves that as it is: it changes the locals, their lists and numbers. Or it
    // changes the list, gives the component another one, or calls what may, and goes on over the one it began with
    function through(env, depth, far) {
        const on = pick([both("c.f"), both("c.g"), both("c.rows[0]", "c.rows.at(0)")]), [q, head] = over(on), row = /rows/.test(on.p);
        const own = { ...env, has: [...env.has], c: false, makes: null }, around = own.has.length, body = [], n = rnd(9), other = list(own);
        for (let k = rnd(3); k > 0; k--) body.push(stmt(own, depth + 1));
        body.push(read(own, around));
        if (other && rnd(2)) body.push(both(`${other.p}.Add(${q});\n`, `${other.j}.add({ ...${q} });\n`));
        if (rnd(2)) body.push(both(`c.n += ${q}.v;\n`));
        const fill = [1, 2].map(k => both(`${on.p}.Add(N_# { v = ${n + k} });\n`, `${on.j}.add({ v: ${n + k} });\n`)), set = both(`${on.p} = [${q}];\n`, `${row ? "c.rows.set(0, " : on.j + " = "}new L([{ ...${q} }])${row ? ")" : ""};\n`);
        const does = {
            add: both(`${on.p}.Add(${q});\nbreak;\n`, `${on.j}.add({ ...${q} });\nbreak;\n`), set, other: both(`c.g.Add(${q});\n`, `c.g.add({ ...${q} });\n`),
            rows: both(`c.rows.Insert(0, [N_# { v = ${n} }]);\n`, `c.rows.insert(0, new L([{ v: ${n} }]));\n`), touch: both(`Touch_#(${on.p}, ${n});\nbreak;\n`, `Touch(${on.j}, ${n});\nbreak;\n`),
            next: env.next ? both("t += Next_#(c);\n", "t += Next(c);\n") : set, gives: env.next ? both("t = (t * 3 + Next_#(c)) % 997;\n", "t = (t * 3 + Next(c)) % 997;\n") : set,
            keep: other ? both(`Keep_#(c, ${other.p});\n`, `c.g = same(${other.j});\n`) : set, put: other ? both(`c.f = ${other.p};\n`, `c.f = same(${other.j});\n`) : set,
        };
        if (far) body.push(does[mood === 1 ? from : pick(EACH)]);
        const text = k => `${far || n > 4 ? fill.map(one => one[k]).join("") : ""}${head[k]}${k === "p" ? "\n{" : " {"}\nt = (t * 3 + ${q}.v) % 997;\n${body.map(b => b?.[k] ?? "").join("")}}\n`;
        return row ? both(`if (c.rows.count > 0)\n{\n${text("p")}}\n`, `if (c.rows.count > 0) {\n${text("j")}}\n`) : both(text("p"), text("j"));
    }
    // ...and then what may have two names is changed by one of them, and by the other
    function changed(env, s, ...of) {
        const all = [...of, list(env), field(env), env.c && both("c.rows[0]", "c.rows.at(0)")].filter(Boolean), p = [s.p], j = [s.j];
        for (let k = 2 + rnd(2); k > 0; k--) {
            const x = k === 2 ? all[0] : pick(all), n = rnd(9), row = /rows/.test(x.p) ? "if (c.rows.count > 0) " : "";
            p.push(`${row}${x.p}.Add(N_# { v = ${n} });\n`);
            j.push(`${row}${x.j}.add({ v: ${n} });\n`);
        }
        return both(p.join(""), j.join(""));
    }
    // A line that gives a list a second name, or hands it to what might
    function risk(env, x, f) {
        const y = list(env), v = shared(env, way === "set" ? x?.p : null), n = rnd(9), ways = {};
        if (x) Object.assign(ways, {
            touch: both(`Touch_#(${x.p}, ${n});\n`, `Touch(same(${x.j}), ${n});\n`), fill: both(`Fill_#(out ${x.p}, ${n});\n`, `${x.j} = Fill(${n});\n`),
            renew: both(`Renew_#(${x.p});\n`, `${x.j} = new L([{ v: 6 }]);\n`),
            bump: both(`if (${x.p}.count > 0) Bump_#(${x.p}[0], ${x.p}.count);\n`, `if (${x.j}.count > 0) ${x.j}.at(0).v += ${x.j}.count;\n`),
            count: both(`t = (t * 3 + ${y.p}.Count(one) { return one.v > ${x.p}.count; }) % 997;\n`, `t = (t * 3 + ${y.j}.v.filter(one => one.v > ${x.j}.count).length) % 997;\n`),
        });
        if (x && env.c) Object.assign(ways, { kept: both(`FillKept_#(c, out ${x.p}, ${n});\n`, `${x.j} = same(FillKept(c, ${n}));\n`), keep: both(`Keep_#(c, ${x.p});\n`, `c.g = same(${x.j});\n`) });
        if (x && v) ways.set = both(`${x.p} = ${v.p};\n`, `${x.j} = ${v.j};\n`);
        if (f && v) Object.assign(ways, { field: both(`${f.p} = ${v.p};\n`, `${f.j} = ${v.j};\n`), add: both(`c.rows.Add(${v.p});\n`, `c.rows.add(${v.j});\n`) });
        if (f) ways.each = through(env, 1, true);
        const kind = mood === 1 ? way : pick(Object.keys(ways));
        return ways[kind] && risky(kind) ? ways[kind] : null;
    }
    function local(env) {
        const id = "x" + names++, r = rnd(10);
        if (r < 2) { const v = N(int(env)); env.has.push({ id, t: "M" }); return both(`mut Map<int, N_#> ${id} = [${rnd(1)}: ${v.p}];\n`, `let ${id} = new M([[0, ${v.j}]]);\n`); }
        const v = made(env), w = made(env), of = r > 4 ? shared(env) : null;
        if (of && risky("var")) { env.has.push({ id, t: "L" }); return changed(env, both(`mut var ${id} = ${of.p};\n`, `let ${id} = ${of.j};\n`), both(id)); }
        env.has.push({ id, t: "L" });
        if (r < 4) return both(`mut List<N_#> ${id};\nif (t > 30) ${id} = ${v.p};\nelse ${id} = ${w.p};\n`, `let ${id};\nif (t > 30) ${id} = ${v.j};\nelse ${id} = ${w.j};\n`);
        return both(`mut List<N_#> ${id} = ${v.p};\n`, `let ${id} = ${v.j};\n`);
    }
    // Every list declared since `from` is read: what it has is checked, and purrc warns of one that nothing reads
    const read = (env, from) => both(env.has.slice(from).map(v => `t = (t * 3 + ${v.id}.count) % 997;\n`).join(""));
    function block(env, depth, count = 1 + rnd(3)) {
        const before = env.has.length, p = [], j = [];
        for (; count > 0; count--) { const s = stmt(env, depth); if (s) { p.push(s.p); j.push(s.j); } }
        const last = read(env, before);
        p.push(last.p); j.push(last.j);
        if (env.gives && depth && !rnd(3)) {
            const own = lists(env), v = own.length && rnd(3) ? both(pick(own).id) : made(env);
            p.push(`return ${v.p};\n`); j.push(`return ${v.j};\n`);
        }
        return both(p.join(""), j.join(""));
    }
    const fns = [], makes = [];
    for (let k = rnd(2); k >= 0; k--) {
        const c = rnd(3) === 0, name = "Make" + k, env = { has: [], c, next: false, makes: [...makes], gives: true };
        const start = local({ ...env, has: env.has }), body = block(env, 0, 1 + rnd(4)), own = lists(env), v = own.length ? both(pick(own).id) : made(env);
        const last = read(env, 0).p + (c ? "c.n++;\n" : "");
        fns.push(both(`List<N_#> ${name}_#(${c ? "mut C_# c, " : ""}int a)\n{\nmut int t = a;\n${start.p}${body.p}${last}if (t == 500) return [];\nreturn ${v.p};\n}\n`, `function ${name}(${c ? "c, " : ""}a) {\nlet t = a;\n${start.j}${body.j}${last}if (t === 500) return new L([]);\nreturn ${v.j};\n}\n`));
        makes.push({ name, c });
    }
    const env = { has: [], c: true, next: true, makes }, start = local(env), body = block(env, 0, 5 + rnd(6));
    const shown = maps(env).map(v => both(`c.n += ${v.id}.count;\n`)).concat(lists(env).map(v => both(`c.n += t;\nfor (int i = 0; i < ${v.id}.count; i++) Said(#, "${v.id}", ${v.id}[i].v);\n`, `c.n += t;\nfor (let i = 0; i < ${v.id}.count; i++) said("${v.id}", ${v.id}.at(i).v);\n`)));
    const next = pick([both("c.n++;\n"), both("c.n++;\nc.f.Add(N_# { v = c.n });\n", "c.n++;\nc.f.add({ v: c.n });\n"), both("c.n++;\nc.f = [N_# { v = c.n }];\n", "c.n++;\nc.f = new L([{ v: c.n }]);\n")]);
    // What might keep the list it's handed, or change it: those that this program calls
    const all = [...fns, start, body].map(l => l.p).join(""), called = `int Look_#(List<N_#> x) { return x.count * 2; }
List<N_#> Back_#(List<N_#> x) { return x; }
List<N_#> Kept_#(C_# c) { return c.g; }
void Touch_#(mut List<N_#> x, int n) { x.Add(N_# { v = n }); }
void Fill_#(out List<N_#> x, int n) { x = [N_# { v = n }]; }
void FillKept_#(mut C_# c, out List<N_#> x, int n) { x = [N_# { v = n }]; c.g = x; }
void Keep_#(mut C_# c, List<N_#> x) { c.g = x; }
void Renew_#(mut List<N_#> x) { x = [N_# { v = 6 }]; }
void Bump_#(mut N_# x, int n) { x.v += n; }`.split("\n").filter(l => all.includes(/ (\w+_#)\(/.exec(l)[1]));
    const purr = `struct N_# { int v; }
component C_#
{
List<N_#> f; List<N_#> g; List<List<N_#>> rows; int n;
}
int Next_#(mut C_# c) { ${next.p}return c.n; }
${called.map(l => l + "\n").join("")}${fns.map(f => f.p).join("")}event(Spawned) Go_#(mut C_# c)
{
mut int t = 1;
${start.p}${body.p}${shown.map(s => s.p).join("")}Said(#, "t", t);
}
[Tick] system Ends_#(C_# c, Time time)
{
if (time.tick != 2) return;
Said(#, "n", c.n);
mut int n = c.f.count;
Said(#, "f", n);
for (int i = 0; i < c.f.count; i++) { n = c.f[i].v; Said(#, "v", n); }
n = c.g.count;
Said(#, "g", n);
for (int i = 0; i < c.g.count; i++) { n = c.g[i].v; Said(#, "v", n); }
for (int k = 0; k < c.rows.count; k++)
{
n = c.rows[k].count;
Said(#, "row", n);
for (int i = 0; i < c.rows[k].count; i++) { n = c.rows[k][i].v; Said(#, "v", n); }
}
}
`;
    const script = `function Next(c) { ${next.j}return c.n; }
const Look = x => x.count * 2, Back = x => x, Touch = (x, n) => x.add({ v: n }), Fill = n => new L([{ v: n }]), FillKept = (c, n) => (c.g = new L([{ v: n }]));
${fns.map(f => f.j).join("")}const c = { f: new L([]), g: new L([]), rows: new L([]), n: 0 };
let t = 1;
${start.j}${body.j}${shown.map(s => s.j).join("")}said("t", t);
said("n", c.n);
for (const [name, l] of [["f", c.f], ["g", c.g], ...c.rows.v.map(l => ["row", l])]) { said(name, l.count); for (const one of l.v) said("v", one.v); }
`;
    return mood && !risks ? {} : { purr: indented(purr.replaceAll("#", String(id))), script, risks };
}

function indented(text) {
    let deep = 0;
    return text.split("\n").map(line => {
        if (/^[}]/.test(line)) deep--;
        const at = "    ".repeat(Math.max(deep, 0)) + line;
        if (/[{]$/.test(line)) deep++;
        return line ? at : "";
    }).join("\n");
}

// Runs a program, with `same` for what hands on a list that has a name already: every word it says, or null where it breaks a rule of its language's (what isn't there, a list changed under
// the loop over it), which has no answer
function play(script, same = list => list) {
    class Stop extends Error {}
    let steps = 0;
    const step = () => { if (++steps > 4000) throw new Stop(); };
    class L {
        constructor(v) { this.v = v; this.turn = 0; step(); }
        get count() { return this.v.length; }
        at(i) { step(); if (!(i in this.v)) throw new Stop(); return this.v[i]; }
        set(i, x) { this.at(i); this.v[i] = x; this.turn++; }
        add(x) { step(); this.v.push(x); this.turn++; }
        insert(i, x) { step(); this.v.splice(i, 0, x); this.turn++; }
        removeAt(i) { this.at(i); this.v.splice(i, 1); this.turn++; }
        clear() { this.v.length = 0; this.turn++; }
        sort(by) { this.v.sort(by); this.turn++; }
        copy() { return new L(this.v.map(x => (x instanceof L ? x : { ...x }))); }
        *each() { const turn = this.turn; for (const x of this.v) { step(); yield { ...x }; if (this.turn !== turn) throw new Stop(); } }
    }
    class M {
        constructor(v) { this.v = new Map(v); }
        get count() { return this.v.size; }
        has(k) { return this.v.has(k); }
        at(k) { return this.v.get(k); }
        set(k, x) { this.v.set(k, x); }
        remove(k) { this.v.delete(k); }
    }
    const said = [];
    try { new Function("L", "M", "said", "same", script)(L, M, (word, n) => said.push(`${word} ${n}`), same); }
    catch (e) { if (e instanceof Stop) return null; throw Error(`${e.stack}\n${script}`); }
    return said.length > 90 ? null : said;
}

const all = [];
let turns = first; // Every way has its turn
for (let seed = first; all.length < COUNT; seed++) {
    const id = all.length + 1, mood = [0, 1, 1, 0, 1, 1, 1, 2][id % 8], { purr, script, risks } = make(seed, id, mood, WAYS[turns % WAYS.length]), said = script && play(script);
    if (!said) continue;
    if (mood === 1 && script.includes("same(") && !/same\(x\d+\.copy/.test(script) && String(play(script, list => list.copy())) === String(said)) continue; // (Two lists would say the same)
    turns += mood === 1;
    all.push({ id, seed, said, text: `// Seed ${seed}, ${risks} that may share\n${purr}` });
}
const checks = [];
for (let i = 0; i < all.length; i += 25) checks.push(all.slice(i, i + 25)); // (A function of thousands of lines is slow to compile)
mkdirSync(dirname(out), { recursive: true });
writeFileSync(out, `scene Main { }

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
${all.map(p => `    Spawn(C_${p.id} { });`).join("\n")}
}

${all.map(p => p.text).join("\n")}
${checks.map((part, i) => `void Checks${i}() given (mut AllSaid all)\n{\n${part.map(p => `    HasToSay(${p.id}, ${p.seed}, "${p.said.join(" ")}");`).join("\n")}\n}\n`).join("\n")}
[Tick] system Checks(mut AllSaid all, Time time)
{
    if (time.tick != 4) return;
    all.programs = ${all.length};
${checks.map((_, i) => `    Checks${i}();`).join("\n")}
}

// plain values: ${all.map(p => "N_" + p.id).join(",")}
`);
