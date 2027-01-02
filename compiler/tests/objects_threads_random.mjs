// A game of random programs whose entities each have lists and objects of their own, for threads: in every system each row
// changes its entity's, itself and through functions that are handed the component, a list or an object. A program only
// changes what its entities have (mood 0), makes objects too (1), puts the ones it has in its other places (2), has
// entities that share some from the third tick on, and each its own again later (3), or only ever puts objects in places, those
// other entities lend it among them, which those give up as they like (4). In some, entities come with objects and go again, so
// a system has much to do in one tick and little in another.
//
// Each entity has objects with a text, a list of texts and a map of objects by text too, one of them often in both of the
// places it has for one. Its systems send events: a text, and objects, which a handler keeps for the whole match, or puts in
// the entity they're sent to. That's the one they are of, or the one beside it, which then share them.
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
class Named { // ...and its maps
    constructor(...of) { this.of = new Map(of); }
    get count() { return this.of.size; }
    Has(k) { return this.of.has(k); }
    at(k) { if (!this.of.has(k)) throw Error(`no entry ${k}`); return this.of.get(k); }
    set(k, v) { this.of.set(k, v); }
    Remove(k) { this.of.delete(k); }
    Clear() { this.of.clear(); }
}
const item = (v, log = new List()) => ({ v, log });
const word = (name = "", said = new List(), byName = new Named()) => ({ name, said, byName });

function make(seed, id) {
    let state = seed * 2654435761 >>> 0 || 1;
    const rnd = n => { state ^= state << 13; state >>>= 0; state ^= state >>> 17; state ^= state << 5; state >>>= 0; return state % n; };
    const pick = of => of[rnd(of.length)];
    const mood = rnd(5), lenders = 1 + rnd(5), eggs = mood > 0 && rnd(2) ? 1 + rnd(5) : 0, rows = rnd(8) === 0 ? 1100 : 12 + rnd(60);
    const sends = rnd(3) > 0, beside = sends && mood > 2 && rnd(2) > 0;
    let names = 0;
    const name = () => `x${names++}`;
    const both = (p, j = p) => ({ p, j });

    // Places that have a list, and ones that have an object; `env`: the component's name, or none, and what else there is
    const lists = env => [...(env.m ? ["m.a", "m.b", "m.one.log", "m.two.log"] : []), ...env.lists, ...env.items.map(i => `${i}.log`)];
    const items = env => [...(env.m ? ["m.one", "m.two"] : []), ...env.items];
    const words = env => [...(env.m ? ["m.w", "m.w2"] : []), ...env.words];

    function int(env, depth = 0) {
        const list = lists(env).length ? pick(lists(env)) : null, one = items(env).length ? pick(items(env)) : null, r = rnd(12);
        if (r < 2 || depth > 2) return both(String(rnd(40)));
        if (words(env).length && rnd(6) === 0) {
            const w = pick(words(env)), k = pick(["k0", "k1", "k2"]), other = rnd(9);
            return pick([both(`${w}.name.length`), both(`${w}.said.count`), both(`${w}.byName.count`),
                both(`(${w}.byName.Has("${k}") ? ${w}.byName["${k}"].v : ${other})`, `(${w}.byName.Has("${k}") ? ${w}.byName.at("${k}").v : ${other})`)]);
        }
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

    // A text, most made from a number, as what's written out is in no heap. And a map's key
    function text(env) {
        const w = pick(words(env)), e = int(env), r = rnd(9), i = rnd(2);
        if (r === 0) return both(pick(['""', '"a"', '"more than a few letters"']));
        if (r === 1) return both(`${w}.name`);
        if (r === 2) return both(`(${w}.said.count > ${i} ? ${w}.said[${i}] : "none")`, `(${w}.said.count > ${i} ? ${w}.said.at(${i}) : "none")`);
        if (r === 3 && env.m) return both("m.t");
        if (r === 4) return both(`$"{${e.p}} of {${w}.said.count} or so"`, `\`\${${e.j}} of \${${w}.said.count} or so\``);
        return both(`$"n{${e.p}}"`, `\`n\${${e.j}}\``);
    }
    const key = env => { const e = int(env); return rnd(2) ? both(pick(['"k0"', '"k1"', '"k2"'])) : both(`$"k{${e.p} % 4}"`, `\`k\${${e.j} % 4}\``); };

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

    function newWord(env) {
        const t = text(env), said = Array.from({ length: rnd(3) }, () => text(env)), k = key(env), i = newItem(env), r = rnd(4), e = small(env);
        if (r === 0) return both(`Worded_#(${e.p})`, `Worded(${e.j})`);
        if (r === 1) return both(`Word_# { name = ${t.p} }`, `word(${t.j})`);
        return both(`Word_# { name = ${t.p}, said = [${said.map(s => s.p).join(", ")}], byName = [${k.p}: ${i.p}] }`,
            `word(${t.j}, new List(${said.map(s => s.j).join(", ")}), new Named([${k.j}, ${i.j}]))`);
    }

    // What's sent: a text, or what a handler keeps, of the match or of the entity it is sent to
    function send(env, fresh) {
        const t = text(env), one = fresh && rnd(2) ? (mood < 4 ? newItem : putItem)(env) : both(pick(items(env))), w = fresh && rnd(3) === 0 ? (mood < 4 ? newWord : putWord)(env) : both(pick(words(env)));
        const to = !env.system ? "" : pick(env.mood > 2 && beside ? ["m.next", "m.next", "this", ""] : ["this", ""]);
        if (env.mood === 0 || rnd(3) === 0) return both(`Send(Told_# { from = m.id, text = ${t.p} });`, `told(m.id, ${t.j});`);
        if (!to) return both(`Send(Sent_# { text = ${t.p}, what = ${one.p}, word = ${w.p} });`, `sent(${t.j}, ${one.j}, ${w.j});`);
        return both(`${to}.Send(Given_# { from = m.id, what = ${one.p}, word = ${w.p} });`, `given(${to === "this" ? "m" : to}, m.id, ${one.j}, ${w.j});`);
    }

    // What's done to an object with texts
    function wordy(env, depth) {
        const w = pick(words(env)), one = items(env).length ? pick(items(env)) : null, r = rnd(env.mood > 1 ? 22 : env.mood > 0 ? 17 : 12), x = name(), e = int(env), t = text(env), k = key(env), i = rnd(3);
        if (r === 0) return both(`${w}.name = ${t.p};`, `${w}.name = ${t.j};`);
        if (r === 1) return both(`if (${w}.name.length < 24) ${w}.name += $"{${e.p}}"; else ${w}.name = "";`, `if (${w}.name.length < 24) ${w}.name += ${e.j}; else ${w}.name = "";`);
        if (r <= 3) return both(`if (${w}.said.count < 6) ${w}.said.Add(${t.p}); else ${w}.said.Clear();`, `if (${w}.said.count < 6) ${w}.said.Add(${t.j}); else ${w}.said.Clear();`);
        if (r === 4) return both(`if (${w}.said.count > ${i}) ${w}.said[${i}] = ${t.p};`, `if (${w}.said.count > ${i}) ${w}.said.set(${i}, ${t.j});`);
        if (r === 5) return both(`if (${w}.said.count > ${i}) ${w}.said.RemoveAt(${i});`);
        if (r === 6) return both(`${w}.byName.Remove(${k.p});`, `${w}.byName.Remove(${k.j});`);
        if (r === 7 && depth < 2) {
            const body = block({ ...env, items: [...env.items, x] }, depth, 2);
            return both(`if (${w}.byName.TryGet(${k.p}, out mut var ${x})) { ${x}.v += 1; ${body.p} }`, `{ const at = ${k.j}; if (${w}.byName.Has(at)) { let ${x} = ${w}.byName.at(at); ${x}.v += 1; ${body.j} } }`);
        }
        if (r === 8 && env.m) return pick([both(`foreach (var ${x} in ${w}.byName) m.n = (m.n * 3 + ${x}.value.v + ${x}.key.length) % 1009;`, `for (const [key, ${x}] of ${w}.byName.of) m.n = (m.n * 3 + ${x}.v + key.length) % 1009;`),
            both(`foreach (string ${x} in ${w}.said) m.n = (m.n * 3 + ${x}.length) % 1009;`, `for (const ${x} of ${w}.said.of) m.n = (m.n * 3 + ${x}.length) % 1009;`),
            both(`foreach (char ${x} in ${w}.name) m.n = (m.n * 3 + int(${x})) % 1009;`, `for (const ${x} of ${w}.name) m.n = (m.n * 3 + ${x}.charCodeAt(0)) % 1009;`)]);
        if (r === 9 && env.m) return both(`m.t = ${t.p};`, `m.t = ${t.j};`);
        if (r === 10 && env.m && sends) return send(env, env.mood > 0);
        if (r === 11) return both(`if (${w}.byName.Has(${k.p})) ${w}.name = ${t.p};`, `if (${w}.byName.Has(${k.j})) ${w}.name = ${t.j};`);
        if (env.mood > 0) {
            if (r <= 13) { const made = newItem(env); return both(`${w}.byName[${k.p}] = ${made.p};`, `${w}.byName.set(${k.j}, ${made.j});`); }
            if (r === 14 && env.m) { const made = newWord(env), to = pick(["w", "w2"]); return both(`m.${to} = ${made.p};`, `m.${to} = ${made.j};`); }
            if (r === 15 && depth < 2) { // One that goes as the row does, unless something keeps it
                const made = newWord(env), body = block({ ...env, words: [...env.words, x, x] }, depth);
                return both(`{ mut Word_# ${x} = ${made.p}; ${body.p} ${w}.name = ${x}.name; }`, `{ let ${x} = ${made.j}; ${body.j} ${w}.name = ${x}.name; }`);
            }
            if (r === 16) return both(`${w}.byName.Clear();`);
            if (r === 17 && env.m) return both(pick(["m.w = m.w2;", "m.w2 = m.w;"]));
            if (r === 18 && one) return both(`${w}.byName[${k.p}] = ${one};`, `${w}.byName.set(${k.j}, ${one});`);
            if (r === 19 && env.m) return both(`if (${w}.byName.TryGet(${k.p}, out var ${x})) m.one = ${x};`, `{ const at = ${k.j}; if (${w}.byName.Has(at)) m.one = ${w}.byName.at(at); }`);
            if (r === 20) return both(`${w}.said = ${pick(words(env))}.said;`);
            if (r === 21 && env.m) return both(`${pick(["m.w", "m.w2"])} = ${w};`);
        }
        return both(`if (${w}.said.count < 6) ${w}.said.Add(${t.p});`, `if (${w}.said.count < 6) ${w}.said.Add(${t.j});`);
    }

    const block = (env, depth, most = 3) => {
        const own = { ...env, lists: [...env.lists], items: [...env.items], ints: [...env.ints], words: [...env.words] };
        const all = Array.from({ length: 1 + rnd(most) }, () => stmt(own, depth + 1));
        return both(`{ ${all.map(s => s.p).join(" ")} }`, `{ ${all.map(s => s.j).join(" ")} }`);
    };

    function stmt(env, depth = 0) {
        if (words(env).length && rnd(4) === 0) return wordy(env, depth);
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
            const f = pick(env.calls.filter(f => f.mood <= env.mood && (f.takes !== "mob" || env.m) && (f.takes !== "item" || one) && (f.takes !== "word" || words(env).length)));
            if (f && r < 20) {
                const e = small(env), what = f.takes === "mob" ? "m" : f.takes === "item" ? one : f.takes === "word" ? `${pick(words(env))}, ${list}` : list;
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

    // Ones that put objects in places and change none: what's made is all there as it's made
    const putList = env => { const given = Array.from({ length: rnd(4) }, () => small(env)); return both(`[${given.map(e => e.p).join(", ")}]`, `new List(${given.map(e => e.j).join(", ")})`); };
    const putItem = env => { const e = small(env), list = putList(env); return rnd(2) ? both(`Item_# { v = ${e.p}, log = ${list.p} }`, `item(${e.j}, ${list.j})`) : both(`Item_# { v = ${e.p} }`, `item(${e.j})`); };
    const anyItem = env => rnd(2) ? both(pick(items(env))) : putItem(env);
    const putWord = env => {
        const t = text(env), said = Array.from({ length: rnd(3) }, () => text(env)), k = key(env), i = anyItem(env);
        return both(`Word_# { name = ${t.p}, said = [${said.map(s => s.p).join(", ")}], byName = [${k.p}: ${i.p}] }`, `word(${t.j}, new List(${said.map(s => s.j).join(", ")}), new Named([${k.j}, ${i.j}]))`);
    };
    function putWordy(env) {
        const r = rnd(sends ? 8 : 6), x = name(), to = pick(["w", "w2"]), made = putWord(env), t = text(env), k = key(env), w = pick(words(env));
        if (r < 2) return both(`m.${to} = ${made.p};`, `m.${to} = ${made.j};`);
        if (r === 2) return both(pick(["m.w = m.w2;", "m.w2 = m.w;"]));
        if (r === 3) return both(`m.t = ${t.p};`, `m.t = ${t.j};`);
        if (r === 4) return both(`if (${w}.byName.TryGet(${k.p}, out var ${x})) m.two = ${x};`, `{ const at = ${k.j}; if (${w}.byName.Has(at)) m.two = ${w}.byName.at(at); }`);
        if (r === 5) { const kept = pick(["", `m.w = ${x};`, `m.w2 = ${x}; m.w = ${x};`]); return both(`{ Word_# ${x} = ${made.p}; ${kept} m.t = ${x}.name; }`, `{ const ${x} = ${made.j}; ${kept} m.t = ${x}.name; }`); }
        return send(env, true);
    }
    function put(env, depth = 0) {
        if (rnd(4) === 0) return putWordy(env);
        const r = rnd(env.lent ? 16 : 12), e = int(env);
        if (r === 0) { const e = small(env); return both(`m.n = ${e.p};`, `m.n = ${e.j};`); }
        if (r === 1) { const x = name(), list = pick(lists(env)); return both(`foreach (int ${x} in ${list}) m.n = (m.n * 3 + ${x}) % 1009;`, `for (const ${x} of ${list}.of) m.n = (m.n * 3 + ${x}) % 1009;`); }
        if (r < 4) { const x = pick(["a", "b"]), made = rnd(3) ? putList(env) : both(pick(lists(env))); return both(`m.${x} = ${made.p};`, `m.${x} = ${made.j};`); }
        if (r < 6) { const x = pick(["one", "two"]), made = anyItem(env); return both(`m.${x} = ${made.p};`, `m.${x} = ${made.j};`); }
        if (r === 6) { const all = Array.from({ length: rnd(4) }, () => anyItem(env)); return both(`m.items = [${all.map(i => i.p).join(", ")}];`, `m.items = new List(${all.map(i => i.j).join(", ")});`); }
        if (r === 7) return both(`if (m.items.count > 0) m.one = m.items[${e.p} % m.items.count];`, `if (m.items.count > 0) m.one = m.items.at(${e.j} % m.items.count);`);
        if (r === 8 && depth < 2) { const yes = put(env, depth + 1), no = put(env, depth + 1); return both(`if (${e.p} % 3 == 0) { ${yes.p} } else { ${no.p} }`, `if (${e.j} % 3 === 0) { ${yes.j} } else { ${no.j} }`); }
        if (r === 9) { // One that goes as the row does, or is in two places
            const x = name(), made = anyItem(env), to = pick(["", "m.one = #;", "m.two = #; m.one = #;"]).replaceAll("#", x);
            return both(`{ Item_# ${x} = ${made.p}; ${to} m.n = (m.n + ${x}.v) % 1009; }`, `{ const ${x} = ${made.j}; ${to} m.n = (m.n + ${x}.v) % 1009; }`);
        }
        if (r === 10 && env.calls?.length) { const f = pick(env.calls), e = small(env); return both(`${f.name}_#(m, ${e.p});`, `${f.name}(m, ${e.j});`); }
        if (r < 12) return both("m.n = (m.n + 1) % 1009;");
        const x = name(), what = pick(["m.one = #.one;", "m.a = #.row;", "m.two = #.one; m.b = #.one.log;", "if (#.many.count > 1) m.two = #.many[1];", "m.items = #.many;", "m.w = #.word;", "m.w2 = #.word; m.t = #.word.name;"]);
        return both(`foreach (var ${x} in lends) if (${x}.l.id == ${e.p} % ${lenders}) { ${what.replaceAll("#", `${x}.l`)} }`,
            `for (const ${x} of lends) if (${x}.id === ${e.j} % ${lenders}) { ${what.replaceAll("#", x).replace("[1]", ".at(1)")} }`);
    }

    // Functions, each of one kind, which call those before them
    const calls = [];
    for (let k = 0; k < 2 && mood === 4; k++) {
        const env = { m: true, lists: [], items: [], words: [], ints: ["by"], mood, calls: [...calls] }, body = Array.from({ length: 1 + rnd(3) }, () => put(env, 1));
        calls.push({ name: `F${k}`, p: `void F${k}_#(mut Mob_# m, int by)\n{\n${body.map(s => `    ${s.p}\n`).join("")}}\n`, j: `function F${k}(m, by) { ${body.map(s => s.j).join(" ")} }` });
    }
    for (let k = 0; k < 5 && mood < 4; k++) {
        const takes = pick(["mob", "mob", "list", "item", "word"]), own = Math.min(mood, rnd(3)), f = { name: `F${k}`, takes, mood: own };
        const env = { m: takes === "mob", lists: takes === "list" || takes === "word" ? ["l"] : [], items: takes === "item" ? ["i"] : [], words: takes === "word" ? ["w"] : [], ints: ["by"], mood: own, calls: [...calls] };
        const body = Array.from({ length: 1 + rnd(4) }, () => takes === "word" && rnd(2) ? wordy(env, 1) : stmt(env, 1));
        const what = { mob: "mut Mob_# m", list: "mut List<int> l", item: "mut Item_# i", word: "mut Word_# w, mut List<int> l" }[takes];
        f.p = `void ${f.name}_#(${what}, int by)\n{\n${body.map(s => `    ${s.p}\n`).join("")}}\n`;
        f.j = `function ${f.name}(${{ mob: "m", list: "l", item: "i", word: "w, l" }[takes]}, by) { ${body.map(s => s.j).join(" ")} }`;
        calls.push(f);
    }
    // Systems: most only change what their entities have, whatever the program's mood, as those go on threads today
    const systems = Array.from({ length: 3 + rnd(3) }, () => {
        if (mood === 4) return Array.from({ length: 1 + rnd(4) }, () => put({ m: true, lists: [], items: [], words: [], ints: [], mood, lent: true, system: true, calls }));
        const own = rnd(3) ? 0 : mood, env = { m: true, lists: [], items: [], words: [], ints: [], mood: own, system: true, calls };
        return Array.from({ length: 2 + rnd(4) }, () => stmt(env));
    });
    for (let k = sends ? 1 + rnd(2) : 0; k > 0; k--) {
        const env = { m: true, lists: [], items: [], words: [], ints: [], mood, system: true }, e = int(env), some = 1 + rnd(4), what = send(env, true);
        pick(systems).push(both(`if (${e.p} % ${some} == 0) ${what.p}`, `if (${e.j} % ${some} === 0) ${what.j}`));
    }
    const share = mood === 3 ? { from: 3, until: 6, many: 1 + rnd(4) } : null;

    const of = text => text.replaceAll("#", id);
    let last = null;
    const after = () => (last ? `[After(${last})] ` : ""), lines = [];
    lines.push(`struct Item_# { int v; List<int> log; }`);
    lines.push(`struct Word_# { string name; List<string> said; Map<string, Item_#> byName; }`);
    lines.push(`component Mob_# { int id; int n; List<int> a; List<int> b; Item_# one; Item_# two; List<Item_#> items; Word_# w; Word_# w2; string t; Entity next; }`);
    lines.push(`singleton Pool_# { List<Item_#> items; List<int> row; List<Item_#> kept; List<Word_#> words; List<string> texts; int sum; }`);
    const hears = name => [...systems.flat(), ...calls].some(s => s.p.includes(`Send(${name}_# {`));
    if (hears("Told")) {
        lines.push(`event Told_# { int from; string text; }\nevent(Told_# e) Tells_#(mut Pool_# pool)\n{\n    if (pool.texts.count > 20) pool.texts.Clear();\n    pool.texts.Add($"{e.from} {e.text}");\n}`);
    }
    if (hears("Sent")) {
        lines.push(`event Sent_# { string text; Item_# what; Word_# word; }\nevent(Sent_# e) Keeps_#(mut Pool_# pool)\n{\n    if (pool.kept.count > 20) pool.kept.RemoveAt(0);\n    pool.kept.Add(e.what);\n`
            + `    if (pool.words.count > 9) pool.words.Clear();\n    if (e.text.length % 3 > 0) pool.words.Add(e.word);\n}`);
    }
    if (hears("Given")) {
        lines.push(`event Given_# { int from; Item_# what; Word_# word; }\nevent(Given_# e) Gets_#(mut Mob_# m)\n{\n    m.two = e.what;\n    m.w2 = e.word;\n    m.n = (m.n + e.from) % 1009;\n}`);
    }
    lines.push(`Word_# Worded_#(int v) { mut Word_# w = Word_# { name = $"worded {v}" }; w.said.Add(w.name); w.said.Add($"{v}"); w.byName[$"k{v % 4}"] = Made_#(v); return w; }`);
    lines.push(`List<int> Listed_#(int from) { mut List<int> l = []; for (int i = 0; i < 3; i++) l.Add((from + i * 7) % 1009); return l; }`);
    lines.push(`Item_# Made_#(int v) { mut Item_# i = Item_# { v = v }; i.log.Add(v); return i; }`);
    lines.push(...calls.map(f => f.p));
    if (share) {
        lines.push(`[Tick] system Shared_#(mut Pool_# pool, Time time)\n{\n    if (time.tick == ${share.from}) for (int i = 0; i < ${share.many}; i++) pool.items.Add(Item_# { v = i });\n`
            + `    if (time.tick == ${share.until}) pool.items.Clear();\n}`);
        lines.push(`[Tick] [After(Shared_#)] system Shares_#(mut Mob_# m, Pool_# pool, Time time)\n{\n    if (time.tick == ${share.from} && m.id % 3 == 0) m.one = pool.items[m.id % pool.items.count];\n`
            + `    if (time.tick == ${share.until} && m.id % 3 == 0) m.one = Item_# { v = m.id };\n}`);
        last = "Shares_#";
    }
    if (mood === 4) {
        lines.push(`component Lend_# { int id; int turn; Item_# one; List<int> row; List<Item_#> many; Word_# word; }`);
        lines.push(`[Tick] ${after()}system Lends_#(mut Lend_# l)\n{\n    l.turn++;\n    if ((l.turn + l.id) % 3 == 1) return;\n    l.one = Item_# { v = l.turn * 7 + l.id, log = [l.turn] };\n`
            + `    l.row = [l.id, l.turn];\n    l.many = [l.one, Item_# { v = l.turn }];\n    l.word = Word_# { name = $"turn {l.turn}", said = [$"{l.id}"], byName = ["k1": l.one] };\n}`);
        last = "Lends_#";
    }
    systems.forEach((body, k) => {
        lines.push(`[Tick] ${after()}system Step${k}_#(mut Mob_# m${body.some(s => s.p.includes("lends")) ? ", query (Lend_# l) lends" : ""})\n{\n${body.map(s => `    ${s.p}\n`).join("")}}`);
        last = `Step${k}_#`;
    });
    const laid = pick(["fresh", "m.one"]), kept = rnd(2), worded = rnd(2);
    const nests = eggs ? rnd(4) : 0; // Eggs of a prefab too, below its root or on it: of one the code names, or of one a value does
    if (nests) {
        lines.push(`component Shell_# { int n; }\nprefab Nest_# { Shell_#; entity Under { Egg_# { from = 5, left = 2, had = Item_# { v = 5, log = [1] }, row = [3], name = "nest", word = Word_# { name = "in a nest", said = ["a"] } }; } }\n`
            + `prefab Roost_# { Shell_# { n = 1 }; Egg_# { from = 6, left = 3, had = Item_# { v = 6 }, name = "roost", word = Word_# { name = "on a roost" } }; }`);
    }
    if (eggs) {
        lines.push(`component Egg_# { int from; int left; Item_# had; List<int> row; string name; Word_# word; }`);
        lines.push(`[Tick] ${after()}system Lays_#(${kept ? "mut " : ""}Mob_# m)\n{\n    if ((m.n + m.id) % ${eggs} != 0) return;\n${kept || laid === "fresh" ? "    Item_# fresh = Item_# { v = m.n };\n" : ""}`
            + `    Spawn(Egg_# { from = m.id, left = 1 + m.id % 3, had = ${laid}, row = [m.n, m.id], name = $"egg {m.n}", word = ${worded ? "m.w" : 'Word_# { name = $"of {m.id}", said = [m.t] }'} });\n${kept ? "    m.two = fresh;\n" : ""}${["", "    if (m.n % 2 == 0) Spawn(Nest_#);\n", "    if (m.n % 2 == 0) Spawn(Roost_#);\n", "    Prefab<Shell_#> which = m.n % 2 == 0 ? Nest_# : Roost_#;\n    Spawn(which);\n"][nests]}}`);
        last = "Lays_#";
        lines.push(`[Tick] [After(Sum_#)] system Hatches_#(mut Egg_# e)\n{\n    e.left--;\n    e.row = [e.left, e.from];\n    e.name = $"{e.name} {e.left}";\n`
            + `    if (e.left % 2 == 0) e.had = Item_# { v = e.from, log = [e.left] };\n    if (e.left <= 0) this.Destroy();\n}`);
    }
    lines.push(`int Spell_#(int from, string s)
{
    mut int d = (from * 31 + s.length) % 10007;
    foreach (char c in s) d = (d * 31 + int(c)) % 10007;
    return d;
}
int Read_#(int from, Item_# i)
{
    mut int d = (from * 31 + i.v) % 10007;
    foreach (int x in i.log) d = (d * 31 + x) % 10007;
    return d;
}
int Words_#(int from, Word_# w)
{
    mut int d = Spell_#(from, w.name);
    foreach (string s in w.said) d = Spell_#(d, s);
    foreach (var of in w.byName) d = Read_#(Spell_#(d, of.key), of.value);
    return d;
}
int Digest_#(Mob_# m)
{
    mut int d = m.n + m.id;
    foreach (int x in m.a) d = (d * 31 + x) % 10007;
    d = d * 31 % 10007 + 1;
    foreach (int x in m.b) d = (d * 31 + x) % 10007;
    d = Read_#(Read_#(d, m.one), m.two);
    foreach (var i in m.items) d = Read_#(d, i);
    return Spell_#(Words_#(Words_#(d, m.w), m.w2), m.t);
}
[Tick] ${after()}system Sum_#(mut Pool_# pool, query (Mob_# m) mobs${eggs ? ", query (Egg_# e) eggs" : ""})
{
    mut int sum = 0;
    foreach (var row in mobs) sum = (sum + Digest_#(row.m) * (row.m.id % 89 + 1)) % 1000003;
${eggs ? `    foreach (var row in eggs)
    {
        mut int d = row.e.had.v * 7 + row.e.had.log.count * 3 + row.e.left;
        foreach (int x in row.e.row) d = (d * 31 + x) % 10007;
        d = Words_#(Spell_#(d, row.e.name), row.e.word);
        sum = (sum + d * (row.e.from % 89 + 1)) % 1000003;
    }\n` : ""}    mut int d = 1;
    foreach (var i in pool.kept) d = Read_#(d, i);
    foreach (var w in pool.words) d = Words_#(d, w);
    foreach (string s in pool.texts) d = Spell_#(d, s);
    pool.sum = (sum + d) % 1000003;
}`);

    // The same in JavaScript, a tick after the other
    const play = new Function("List", "Named", "item", "word", "rows", "TICKS", `
        const Listed = from => new List(...[0, 1, 2].map(i => (from + i * 7) % 1009));
        const Made = v => item(v, new List(v));
        const Worded = v => word("worded " + v, new List("worded " + v, "" + v), new Named(["k" + v % 4, Made(v)]));
        // What's sent comes at the end of the tick, in the order it was sent in
        let heard = [], kept = [], words = [], texts = [];
        const told = (from, text) => heard.push(() => { if (texts.length > 20) texts = []; texts.push(from + " " + text); });
        const sent = (text, what, w) => heard.push(() => { if (kept.length > 20) kept.shift(); kept.push(what); if (words.length > 9) words = []; if (text.length % 3 > 0) words.push(w); });
        const given = (to, from, what, w) => heard.push(() => { if (to) { to.two = what; to.w2 = w; to.n = (to.n + from) % 1009; } });
        ${calls.map(f => f.j).join("\n")}
        const mobs = Array.from({ length: rows }, (_, id) => ({ id, n: id % 7, a: new List(id % 5, 2), b: new List(), one: item(id % 11), two: item(1), items: new List(),
            w: word("w" + id, new List("one", "" + id), new Named(["k1", item(id % 5)])), w2: word("apart"), t: "", next: null })), sums = [];
        for (const m of mobs) {
            for (let i = 0; i < m.id % 3; i++) m.items.Add(item(i));
            if (m.id % 3 === 0) m.w2 = m.w;
            if (m.id % 4 === 0) m.two = m.w.byName.at("k1");
            if (m.id > 0) m.next = mobs[m.id - 1];
        }
        let pool = [], eggs = [];
        const lends = Array.from({ length: ${mood === 4 ? lenders : 0} }, (_, id) => ({ id, turn: 0, one: item(id), row: new List(), many: new List(), word: word("none") }));
        const spell = (d, s) => { d = (d * 31 + s.length) % 10007; for (const c of s) d = (d * 31 + c.charCodeAt(0)) % 10007; return d; };
        const read = (d, i) => { d = (d * 31 + i.v) % 10007; for (const x of i.log.of) d = (d * 31 + x) % 10007; return d; };
        const reads = (d, w) => { d = spell(d, w.name); for (const s of w.said.of) d = spell(d, s); for (const [k, i] of w.byName.of) d = read(spell(d, k), i); return d; };
        for (let tick = 0; tick < TICKS; tick++) {
            heard = [];
            ${share ? `if (tick === ${share.from}) pool = Array.from({ length: ${share.many} }, (_, v) => item(v));
            if (tick === ${share.from}) for (const m of mobs) if (m.id % 3 === 0) m.one = pool[m.id % pool.length];
            if (tick === ${share.until}) for (const m of mobs) if (m.id % 3 === 0) m.one = item(m.id);` : ""}
            for (const l of lends) {
                if ((++l.turn + l.id) % 3 === 1) continue;
                l.one = item(l.turn * 7 + l.id, new List(l.turn));
                l.row = new List(l.id, l.turn);
                l.many = new List(l.one, item(l.turn));
                l.word = word("turn " + l.turn, new List("" + l.id), new Named(["k1", l.one]));
            }
            ${systems.map(body => `for (const m of mobs) { ${body.map(s => s.j).join(" ")} }`).join("\n            ")}
            const more = [];
            ${eggs ? `for (const m of mobs) if ((m.n + m.id) % ${eggs} === 0) {
                const fresh = item(m.n);
                more.push({ from: m.id, left: 1 + m.id % 3, had: ${laid}, row: new List(m.n, m.id), name: "egg " + m.n, word: ${worded ? "m.w" : 'word("of " + m.id, new List(m.t))'} });
                ${kept ? "m.two = fresh;" : ""}
                const nest = () => more.push({ from: 5, left: 2, had: item(5, new List(1)), row: new List(3), name: "nest", word: word("in a nest", new List("a")) });
                const roost = () => more.push({ from: 6, left: 3, had: item(6), row: new List(), name: "roost", word: word("on a roost") });
                ${["", "if (m.n % 2 === 0) nest();", "if (m.n % 2 === 0) roost();", "if (m.n % 2 === 0) nest(); else roost();"][nests]}
            }` : ""}
            let sum = 0;
            for (const m of mobs) {
                let d = m.n + m.id;
                for (const x of m.a.of) d = (d * 31 + x) % 10007;
                d = d * 31 % 10007 + 1;
                for (const x of m.b.of) d = (d * 31 + x) % 10007;
                for (const i of [m.one, m.two, ...m.items.of]) d = read(d, i);
                d = spell(reads(reads(d, m.w), m.w2), m.t);
                sum = (sum + d * (m.id % 89 + 1)) % 1000003;
            }
            for (const e of eggs) {
                let d = e.had.v * 7 + e.had.log.count * 3 + e.left;
                for (const x of e.row.of) d = (d * 31 + x) % 10007;
                d = reads(spell(d, e.name), e.word);
                sum = (sum + d * (e.from % 89 + 1)) % 1000003;
            }
            let d = 1;
            for (const i of kept) d = read(d, i);
            for (const w of words) d = reads(d, w);
            for (const s of texts) d = spell(d, s);
            sums.push((sum + d) % 1000003);
            for (const hears of heard) hears();
            for (const e of eggs) {
                e.name += " " + (e.left - 1);
                e.row = new List(--e.left, e.from);
                if (e.left % 2 === 0) e.had = item(e.from, new List(e.left));
            }
            eggs = [...eggs.filter(e => e.left > 0), ...more];
        }
        return sums;`);
    return { id, seed, mood, rows, lenders: mood === 4 ? lenders : 0, text: of(lines.join("\n")), sums: play(List, Named, item, word, rows, TICKS) };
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
    mut Entity last = default;
${all.map(p => `    last = default;
    for (int id = 0; id < ${p.rows}; id++)
    {
        mut Mob_${p.id} m = Mob_${p.id} { id = id, n = id % 7, a = [id % 5, 2], one = Item_${p.id} { v = id % 11 }, two = Item_${p.id} { v = 1 }, next = last };
        for (int i = 0; i < id % 3; i++) m.items.Add(Item_${p.id} { v = i });
        m.w = Word_${p.id} { name = $"w{id}", said = ["one", $"{id}"], byName = ["k1": Item_${p.id} { v = id % 5 }] };
        m.w2 = id % 3 == 0 ? m.w : Word_${p.id} { name = "apart" };
        if (id % 4 == 0) m.two = m.w.byName["k1"];
        last = Spawn(m);
    }${p.lenders ? `
    for (int id = 0; id < ${p.lenders}; id++) Spawn(Lend_${p.id} { id = id, one = Item_${p.id} { v = id }, word = Word_${p.id} { name = "none" } });` : ""}`).join("\n")}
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
