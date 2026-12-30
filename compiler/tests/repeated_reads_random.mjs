// Writes a random game for purrc_repeated_reads_random_same: systems that read others through references, change what
// those references may name, and test them, in loops, guards, switches and calls. A reference can be the entity's own,
// two names can be one entity's, and one can name nothing. The game is built with what it reads and changes more than
// once made one (repeats.h, edits.h) and with all of it as it's written (purrc --no-call-merging): the worlds must be
// the same tick by tick, on one thread and on a pool. L holds lists: what a system keeps of one, whole, a list or an
// element, by Get or TryGet, is read before and after changes of it, and has the world's lists only where that can't be
// told (looked.h); the build as it's written copies each.
//
// node repeated_reads_random.mjs <game.purr> <seed> [systems] [entities]
//
// Then it runs what purrc and a C compiler made of the seed's game, one build after the other, and compares their worlds.
// Nobody has read such a game, so each gets 20 seconds here and 1 GB of memory (repeated_reads_random_test.c), and one
// that goes over is a failure like any other:
//
// node repeated_reads_random.mjs run <seed> <program> <the program as it's written> [what this platform runs one with]

import {spawnSync} from "node:child_process";
import {writeFileSync} from "node:fs";

const LONGEST_RUN = 20; // Seconds: a run takes under one
if (process.argv[2] === "run") {
    const [seed, merged, plain, ...runner] = process.argv.slice(3);
    if (!seed || !merged || !plain) {
        console.error("usage: node repeated_reads_random.mjs run <seed> <program> <the program as it's written> [what this platform runs one with]");
        process.exit(2);
    }
    const fail = why => {
        console.error(`seed ${seed}: ${why}\n'node repeated_reads_random.mjs game.purr ${seed}' writes its game`);
        process.exit(1);
    };
    const [ours, theirs] = [merged, plain].map(program => {
        const [command, ...args] = [...runner, program];
        const ran = spawnSync(command, args, {encoding: "utf8", timeout: LONGEST_RUN * 1000, killSignal: "SIGKILL"});
        const said = `:\n${ran.stdout ?? ""}\n${ran.stderr ?? ""}`;
        if (ran.error?.code === "ETIMEDOUT") fail(`${program} was stopped, as it went on for over ${LONGEST_RUN} seconds${said}`);
        if (ran.error) fail(`${program} didn't run: ${ran.error.message}`);
        if (ran.status !== 0) fail(`${program} failed (${ran.signal ?? ran.status})${said}`);
        const ticks = ran.stdout.match(/^randomreads .*$/gm) ?? [];
        if (ticks.length < 8) fail(`${program} printed ${ticks.length} ticks${said}`);
        return ticks.map(tick => tick.trim());
    });
    const at = ours.findIndex((tick, i) => tick !== theirs[i]);
    if (at >= 0 || ours.length !== theirs.length) fail(`the worlds differ:\n  made one:        ${ours[at]}\n  as it's written: ${theirs[at]}`);
    console.log(`seed ${seed}: ${ours.length} ticks the same`);
    process.exit(0);
}

const [out, seedText, systemsText = "60", entitiesText = "1200"] = process.argv.slice(2);
if (!out || !seedText) {
    console.error("usage: node repeated_reads_random.mjs <game.purr> <seed> [systems] [entities]");
    process.exit(2);
}
let state = Number(seedText) >>> 0;
function random() {
    state = (state + 0x6d2b79f5) >>> 0;
    let t = state;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
}
const upTo = (from, to) => from + Math.floor(random() * (to - from + 1));
const pick = (...of) => of[Math.floor(random() * of.length)];
const chance = p => random() < p;
let named = 0;
const name = word => `${word}${++named}`;
const pad = depth => "    ".repeat(depth);
const inside = (scope, more = {}) => ({...scope, ints: [...scope.ints], changing: [...scope.changing], entities: [...scope.entities], moving: [...scope.moving], looks: [...scope.looks], ...more});
const fields = component => component === "A" ? ["a", "b"] : ["p", "q"];
const has = (lines, word) => new RegExp(`\\b${word}\\b`).test(lines.join("\n"));
const written = (lines, of) => new RegExp(`\\b${of}\\.\\w+(\\[.*?\\])? [-+]?= `).test(lines.join("\n"));

// A block's lines, and a use of each local of it that changes or that nothing read: purrc warns of one that's never used
function used(scope, outer, lines, depth) {
    const uses = [];
    for (const it of scope.ints.slice(outer.ints.length)) {
        if (scope.changing.includes(it) || !has(lines.filter(line => !line.includes(`int ${it} = `)), it)) uses.push(scope.own ? told(scope, it, depth) : `${pad(depth)}_ = ${it};`);
    }
    for (const it of scope.entities.slice(outer.entities.length)) {
        if (scope.moving.includes(it) || !has(lines.filter(line => !line.includes(`Entity<A> ${it} = `)), it)) uses.push(scope.own ? told(scope, `(HasA(world, ${it}) ? 1 : 0)`, depth) : `${pad(depth)}_ = HasA(world, ${it});`);
    }
    for (const look of scope.looks.slice(outer.looks.length)) {
        if (chance(0.5) || !has(lines.filter(line => !line.includes(` ${look.name} = `)), look.name)) uses.push(scope.own ? told(scope, ofLook(look), depth) : `${pad(depth)}_ = ${ofLook(look)};`);
    }
    return [...lines, ...uses];
}
const nothing = {ints: [], changing: [], entities: [], moving: [], looks: []};

// ---- What holds lists ----

// Nothing makes a list longer than this: a loop over one that adds to it at each round, tick after tick, would double it
// each time, and the build that copies each look's lists take all the memory there is
const LONGEST = 6;
const add = (of, what) => `if (${of}.count < ${LONGEST}) ${of}.Add(${what});`;

// A number out of an L, one of its lists or one of its rows, `of` being how the code says it
function ofLists(kind, of) {
    if (kind === "ys") return pick(`${of}.count`, `${of}[${upTo(0, 3)}]`, `Total(${of})`);
    if (kind === "two") return ofLists("row", `${of}[${upTo(0, 1)}]`);
    if (kind === "maybe") return ofLists("row", `(${of} ?? default)`);
    if (kind === "row") return pick(`${of}.k`, `${of}.ks.count`, `${of}.ks[${upTo(0, 2)}]`, `Total(${of}.ks)`, `${of}.Size`);
    return pick(`${of}.c`, `${of}.c`, ofLists("ys", `${of}.ys`), ofLists("ys", `${of}.ys`), ofLists("row", `${of}.rs[${upTo(0, 1)}]`), ofLists("two", `${of}.two`), `Whole(${of})`, `${of}.Size`);
}
const ofLook = look => ofLists(look.kind, look.name);

// A local of one, or of a part of another such local: most can't change, and one that can is changed at once
function keepLook(scope, depth) {
    const it = {name: name("l"), kind: pick("L", "L", "L", "ys", "row", "two", "maybe")};
    const row = pick(`.rs[${upTo(0, 1)}]`, `.two[${upTo(0, 1)}]`), part = {L: "", ys: ".ys", row, two: ".two", maybe: row}[it.kind];
    const from = scope.looks.filter(look => look.kind === "L"), mut = it.kind !== "maybe" && chance(0.12) ? "mut " : "";
    const of = from.length && chance(0.4) ? pick(...from).name : `world.Get${chance(0.08) ? "Previous" : ""}<L>(${entity(scope)})`;
    scope.looks.push(it);
    const lines = [`${pad(depth)}${mut}${it.kind === "maybe" ? "Row?" : "var"} ${it.name} = ${of}${part};`];
    if (mut) lines.push(pad(depth) + add(it.name + {L: pick(".ys", ".two[1].ks"), ys: "", row: ".ks", two: `[${upTo(0, 1)}].ks`}[it.kind], "1"));
    return lines;
}

// What an Edit does to the L it names `it`
function changeLists(scope, it) {
    const of = pick(`${it}.ys`, `${it}.ys`, `${it}.rs[${upTo(0, 1)}].ks`, `${it}.two[${upTo(0, 1)}].ks`), from = scope.looks.filter(look => look.kind === "L");
    if (from.length && chance(0.15)) return pick(`${it}.ys = ${pick(...from).name}.ys;`, `${it}.rs = ${pick(...from).name}.rs;`, `${it}.two = ${pick(...from).name}.two;`);
    if (chance(0.06)) return pick(`${it}.two = [${it}.two[1], ${it}.two[0]];`, `${it}.two[${upTo(0, 1)}] = ${it}.rs[${upTo(0, 1)}];`);
    return pick(add(of, value(scope, 2)), add(of, value(scope, 2)), `${of}[${upTo(0, 1)}] = ${value(scope, 2)};`, `if (${of}.count > 3) ${of}.RemoveAt(${upTo(0, 1)});`,
        `${it}.c += ${value(scope, 2)};`, `if (${of}.count > 4) ${of}.Clear();`, `${it}.rs[${upTo(0, 1)}].k = ${value(scope, 2)};`);
}

// ---- Systems that change their own component and any other ----

// The entity an Edit is of is refused by its own name inside it, and `this` by any: a call gives the same one
function said(scope, entity) {
    if (entity === scope.edited || entity === "this") return `Same(${entity})`;
    return scope.edited ? entity.replaceAll(`(${scope.edited})`, `(Same(${scope.edited}))`) : entity;
}

// ...and mostly one the system has named already, so what it read is often read again, or changed on some way between
let recent = [];
const inScope = (scope, of) => (of.match(/\b[evxi]\d+\b/g) ?? []).every(it => it === scope.own || scope.entities.includes(it) || scope.ints.includes(it));

function entity(scope, depth = 0) {
    const again = recent.filter(of => inScope(scope, of));
    if (again.length && chance(0.6)) return said(scope, pick(...again));
    const k = random();
    let of;
    if (scope.own && k < 0.55) of = `${scope.own}.${pick("t", "u")}`;
    else if (k < 0.8 && scope.entities.length) of = pick(...scope.entities);
    else if (depth < 2 && k < 0.93) of = `world.Get<A>(${entity(scope, depth + 1)}).${pick("t", "u")}`;
    else of = scope.isA ? "this" : `${scope.row}.t`;
    recent = [...recent.slice(-2), of];
    return said(scope, of);
}

function value(scope, depth = 0) {
    const k = random(), more = () => value(scope, depth + 1);
    if (depth > 3 || k < 0.12) return String(upTo(-3, 9));
    if (chance(0.12) && scope.looks.length) return ofLook(pick(...scope.looks));
    if (chance(0.1)) return ofLists("L", `world.Get${chance(0.1) ? "Previous" : ""}<L>(${entity(scope)})`);
    if (chance(0.03) && scope.writes && !scope.edited) return `Put(world, ${entity(scope)}, ${upTo(1, 9)})`;
    if (k < 0.3 && scope.ints.length) return pick(...scope.ints);
    if (k < 0.4 && scope.own) return `${scope.own}.${pick("a", "b")}`;
    if (k < 0.58) return `world.Get<A>(${entity(scope)}).${pick("a", "b")}`;
    if (k < 0.64) return `world.Get<B>(${entity(scope)}).${pick("p", "q")}`;
    if (k < 0.67) return `world.GetPrevious<A>(${entity(scope)}).${pick("a", "b")}`;
    if (k < 0.69) return `int(world.LocalToWorld(${entity(scope)}).c3.${pick("x", "y")})`;
    if (k < 0.71) {
        const by = [0, 1].map(() => `world.Get<Transform>(${entity(scope)}).localRotation`);
        return chance(0.5) ? `Turned(Math.Mul(${by.join(", ")}))` : `Turned(${by.join(" * ")})`;
    }
    if (k < 0.74) return `Sum(world, ${entity(scope)})`;
    if (k < 0.77) return `Mix(${more()}, ${more()})`;
    if (k < 0.8) return `(Has${pick("A", "B")}(world, ${entity(scope)}) ? ${more()} : ${more()})`;
    if (k < 0.83 && scope.writes && !scope.edited) return `Hit(world, ${entity(scope)}, ${more()})`;
    if (k < 0.86) return `(Seen(${more()}) at ${entity(scope)})`;
    if (k < 0.89) return `(${test(scope, depth + 1)} ? ${more()} : ${more()})`;
    if (k < 0.91 && scope.own) return `${scope.own}.xs[${upTo(0, 2)}]`;
    if (k < 0.93) return `world.Get<A>(${entity(scope)}).xs[${upTo(0, 2)}]`;
    return `(${more()} ${pick("+", "-", "*")} ${more()})`;
}

function test(scope, depth = 0) {
    const k = random();
    if (depth > 3 || k < 0.2) return `world.Has<${pick("A", "A", "B")}>(${entity(scope)})`;
    if (k < 0.35) return `${value(scope, 3)} % 2 == 0`; // As often one as the other
    if (k < 0.5) return `${value(scope, depth + 1)} ${pick("<", ">", "==", "!=")} ${value(scope, depth + 1)}`;
    if (k < 0.62) return `!(${test(scope, depth + 1)})`;
    if (k < 0.66) return `${pick("", "!")}world.HasPrevious<A>(${entity(scope)})`;
    if (k < 0.84) return guarded(pick("A", "A", "B"), entity(scope), value(scope, depth + 1));
    return `(${test(scope, depth + 1)} ${pick("&&", "||")} ${test(scope, depth + 1)})`;
}

// A test and the read it guards
function guarded(component, of, than) {
    const field = pick(...fields(component)), was = component !== "D" && chance(0.15) ? "Previous" : "";
    return pick(`(world.Has${was}<${component}>(${of}) && world.Get${was}<${component}>(${of}).${field} ${pick("<", ">")} ${than})`,
        `(!world.Has${was}<${component}>(${of}) || world.Get${was}<${component}>(${of}).${field} > ${than})`);
}

function body(scope, depth, nested, branch = false) {
    for (let i = 0; i < 8 && chance(0.35); i++) { // One statement with no braces
        const one = statement(inside(scope), depth + 1, 9);
        if (one.length === 1) return one;
    }
    const block = inside(scope), lines = [];
    for (let i = upTo(1, 4); i > 0; i--) lines.push(...statement(block, depth + 1, nested));
    const its = used(block, scope, lines, depth + 1);
    if (branch && scope.leaves.length && chance(0.4)) its.push(pad(depth + 1) + pick(...scope.leaves)); // What it did still counts after
    return [pad(depth) + "{", ...its, pad(depth) + "}"];
}

// What was read, into a field that nothing else writes over: a wrong one is seen at the end
const told = (scope, read, depth) => `${pad(depth)}${scope.own}.told = ${scope.own}.told * 31 + ${read};`;

// A statement, and where others are in it, often the same read before it and after: what it changed on any way through
// it, one that leaves early too, the second must see
function statement(scope, depth, nested = 0) {
    const turn = () => `world.Get<Transform>(${of}).localRotation`;
    const read = () => chance(0.3) ? ofLists("L", `world.Get<L>(${of})`) : pick(`Turned(Math.Mul(${turn()}, ${turn()}))`, `world.Get<A>(${of}).${pick("a", "b")}`, `Sum(world, ${of})`, `(${guarded("A", of, value(scope, 3))} ? 1 : 2)`);
    const of = entity(scope), within = nested < 9 && scope.own && chance(0.5), before = within ? read() : "", after = within ? read() : "";
    const lines = statementOf(scope, depth, nested);
    if (!within || !lines.some(line => line.trim() === "{") || !inScope(scope, of)) return lines;
    return [told(scope, before, depth), ...lines, told(scope, after, depth)];
}

function statementOf(scope, depth, nested) {
    const p = pad(depth), k = random();
    if (nested < 9 && chance(0.1)) return keepLook(scope, depth);
    if (nested < 3 && chance(0.04)) { // A TryGet, whose local the branch reads
        const it = {name: name("l"), kind: "L"}, within = inside(scope, {looks: [...scope.looks, it]});
        const lines = [`${p}if (world.TryGet<L>(${entity(scope)}, out var ${it.name})${chance(0.4) ? ` && ${ofLook(it)} > ${upTo(-2, 9)}` : ""})`, ...body(within, depth, nested + 1)];
        if (!has(lines.slice(1), it.name)) lines.splice(2, 0, scope.own ? told(scope, ofLook(it), depth + 1) : `${pad(depth + 1)}_ = ${ofLook(it)};`);
        return lines[1].trim() === "{" ? lines : [];
    }
    if (nested < 3 && !scope.edited && !scope.along && chance(0.05)) { // A loop over the world's own list, which its body may change
        const it = {name: name("l"), kind: pick("row", "int")}, within = inside(scope, {leaves: inLoop(scope), along: true});
        if (it.kind === "row") within.looks.push(it);
        else within.ints.push(it.name);
        const lines = [`${p}foreach (var ${it.name} in world.Get<L>(${entity(scope)}).${it.kind === "row" ? "rs" : "ys"})`, ...body(within, depth, nested + 1)];
        if (!has(lines.slice(1), it.name)) lines.splice(2, 0, scope.own ? told(scope, it.kind === "row" ? ofLook(it) : it.name, depth + 1) : `${pad(depth + 1)}_ = ${it.kind === "row" ? ofLook(it) : it.name};`);
        return lines[1].trim() === "{" ? lines : [];
    }
    if (k < 0.2 && scope.own) return [`${p}${scope.own}.${pick("a", "b")} ${pick("=", "+=", "-=", "=")} ${value(scope)};`];
    if (k < 0.25 && scope.own) return [`${p}${scope.own}.${pick("t", "u")} = ${entity(scope)};`];
    if (k < 0.28 && scope.own) return [`${p}${scope.own}.xs[${pick(String(upTo(0, 2)), `Math.Abs(${value(scope, 2)}) % 3`)}] = ${value(scope)};`];
    if (k < 0.38 && nested < 9) {
        const it = name("v"), is = value(scope), mut = chance(0.4);
        scope.ints.push(it);
        if (mut) scope.changing.push(it);
        return mut ? [`${p}mut int ${it} = ${is};`, `${p}${it} += 1;`] : [`${p}int ${it} = ${is};`];
    }
    if (k < 0.43 && nested < 9) {
        const it = name("e"), is = entity(scope), mut = chance(0.3);
        scope.entities.push(it);
        if (mut) scope.moving.push(it);
        return mut ? [`${p}mut Entity<A> ${it} = ${is};`, `${p}${it} = ${entity(scope)};`] : [`${p}Entity<A> ${it} = ${is};`];
    }
    if (k < 0.48 && scope.changing.length) return [`${p}${pick(...scope.changing)} ${pick("=", "+=")} ${value(scope)};`];
    if (k < 0.5 && scope.moving.length) return [`${p}${pick(...scope.moving)} = ${entity(scope)};`];
    if (k < 0.66 && scope.writes && !scope.edited) return changeOf(scope, depth, nested);
    if (nested > 2) return [scope.own ? `${p}${scope.own}.${pick("a", "b")} += ${value(scope)};` : `${p}_ = ${value(scope)};`];
    if (k < 0.78) {
        const lines = [`${p}if (${test(scope)})`, ...body(scope, depth, nested + 1, true)];
        if (chance(0.35)) lines.push(p + "else", ...body(scope, depth, nested + 1, true));
        return lines;
    }
    if (k < 0.82) {
        return [`${p}if (${test(scope)}) ${scope.leaves.length ? pick(...scope.leaves) : "{ }"}`];
    }
    if (k < 0.89) {
        const i = name("i"), within = inside(scope, {leaves: inLoop(scope)});
        within.ints.push(i);
        return [`${p}for (int ${i} = 0; ${i} < ${upTo(1, 3)}; ${i}++)`, ...body(within, depth, nested + 1)];
    }
    if (k < 0.92 && !scope.edited) {
        const i = name("x"), within = inside(scope, {leaves: inLoop(scope)});
        within.ints.push(i);
        return [`${p}foreach (var ${i} in ${scope.row}.xs)`, ...body(within, depth, nested + 1)];
    }
    const lines = [`${p}switch (Math.Abs(${value(scope)}) % 3)`, p + "{"];
    for (const label of ["case 0:", "case 1:", "default:"]) {
        const section = inside(scope, {leaves: [...scope.leaves.filter(leave => leave !== "break;"), "break;"]}), its = [];
        for (let i = upTo(1, 3); i > 0; i--) its.push(...statement(section, depth + 2, nested + 1));
        lines.push(`${p}    ${label}`, ...used(section, scope, its, depth + 2), p + "        break;");
    }
    return [...lines, p + "}"];
}

// What ends one round of a loop, or all of it: an Edit's block can't return
const inLoop = scope => ["continue;", "break;", ...(scope.edited ? [] : ["return;"])];

// A change of another entity, which may be the system's own or one read under another name
function changeOf(scope, depth, nested) {
    const p = pad(depth), of = entity(scope), k = random();
    if (k < 0.12) return [`${p}Hit(world, ${of}, ${value(scope)});`];
    if (k < 0.24) return [`${p}Hurt(${value(scope)}) at ${of};`];
    const it = name("x");
    if (chance(0.3)) { // Its lists
        const block = inside(scope, {edited: of, leaves: []}), lines = [];
        for (let i = upTo(1, 3); i > 0; i--) lines.push(chance(0.25) ? told(block, value(block, 1), depth + 1) : `${p}    ${changeLists(block, it)}`);
        lines.push(`${p}    ${it}.c += 1;`);
        return [`${p}world.Edit<L>(${of}, ${it})`, p + "{", ...lines, p + "}"];
    }
    if (k < 0.32) return [`${p}world.Edit<Transform>(${of}, ${it})`, p + "{", chance(0.5) ? `${p}    ${it}.localPosition.${pick("x", "y")} += ${value(scope)} % 7;`
        : `${p}    ${it}.localRotation = Math.Mul(${it}.localRotation, world.Get<Transform>(${entity({...scope, edited: of})}).localRotation);`, p + "}"];
    const component = pick("A", "A", "A", "B"), block = inside(scope, {edited: of, own: component === "A" ? it : scope.own, leaves: []});
    const lines = [], change = () => `${p}    ${it}.${pick(...fields(component))} ${pick("=", "+=")} ${value(block, 1)};`;
    for (let i = upTo(1, 3); i > 0; i--) {
        if (component === "B" || nested > 1 || chance(0.75)) lines.push(change());
        else lines.push(...statement(block, depth + 1, 2));
    }
    if (!written(lines, it)) lines.push(change());
    return [`${p}world.Edit<${component}>(${of}, ${it})`, p + "{", ...used(block, scope, lines, depth + 1), p + "}"];
}

function anySystem(at) {
    recent = [];
    // (A system that changes its own A reads another's as it was before the system: a C's sees each change)
    const component = pick("A", "C", "C"), writes = chance(0.8), row = chance(0.5) ? component.toLowerCase() : "row";
    const scope = {ints: [], changing: [], entities: [], moving: [], looks: [], writes, own: row, row, isA: component === "A", leaves: ["return;"]};
    const lines = [];
    for (let i = upTo(3, 8); i > 0; i--) lines.push(...statement(scope, 1));
    if (writes && chance(0.08)) lines.push(`    if (${row}.a % 97 == 5) ${row}.u.Destroy();`);
    return system(at, component, row, used(scope, nothing, lines, 1));
}

// `mut` where the code changes it: purrc warns of one that nothing changes
function system(at, component, row, lines) {
    const changes = /world\.(Edit|Set)<|\b(Hit|Hurt|Put)\(/.test(lines.join("\n"));
    const world = !has(lines, "world") && !changes ? "" : `, ${changes ? "mut " : ""}World world`;
    return [`system S${at}(${written(lines, row) ? "mut " : ""}${component} ${has(lines, row) ? row : "_"}${world})`, "{", ...lines, "}", ""];
}

// ---- Systems whose rows are worth threads, which change others alone: put off until the rows are done ----

// `any`: it may read what the system changes, which only what's put off can
function farEntity(scope, depth = 0) {
    const k = random();
    if (k < 0.2 && scope.entities.length) return said(scope, pick(...scope.entities));
    if (depth < 2 && k < 0.4) return said(scope, `world.Get<D>(${farEntity(scope, depth + 1)}).t`);
    return said(scope, `row.${pick("t", "u")}`);
}

function farValue(scope, any, depth = 0) {
    const k = random(), more = () => farValue(scope, any, depth + 1), of = () => farEntity(scope);
    if (depth > 3 || k < 0.15) return String(upTo(-3, 9));
    if (k < 0.3) return pick(...scope.ints);
    if (k < 0.4) return `row.${pick("n", "a", "b")}`;
    if (k < 0.55) return `world.Get<D>(${of()}).${pick("p", "q")}`;
    if (chance(0.1)) return ofLists("L", `world.Get<L>(${of()})`); // (No system like this one changes an L)
    if (any && k < 0.75) {
        return pick(`world.Get<A>(${of()}).${pick("a", "b")}`, `world.Get<B>(${of()}).${pick("p", "q")}`, `Sum(world, ${of()})`, `world.GetPrevious<A>(${of()}).a`);
    }
    if (any && k < 0.8 && scope.edited) return `${scope.name}.${pick(...scope.fields)}`;
    if (k < 0.86) return `(${farTest(scope, any, depth + 1)} ? ${more()} : ${more()})`;
    if (k < 0.9) return `Mix(${more()}, ${more()})`;
    return `(${more()} ${pick("+", "-", "*")} ${more()})`;
}

function farTest(scope, any, depth = 0) {
    const k = random(), components = any ? ["D", "A", "B"] : ["D"];
    if (depth > 3 || k < 0.25) return `world.Has<${pick(...components)}>(${farEntity(scope)})`;
    if (k < 0.55) return `${farValue(scope, any, depth + 1)} ${pick("<", ">", "==", "!=")} ${farValue(scope, any, depth + 1)}`;
    if (k < 0.65) return `!(${farTest(scope, any, depth + 1)})`;
    if (k < 0.85) return guarded(pick(...components), farEntity(scope), farValue(scope, any, depth + 1));
    return `(${farTest(scope, any, depth + 1)} ${pick("&&", "||")} ${farTest(scope, any, depth + 1)})`;
}

function farChanges(scope, depth, count) {
    const p = pad(depth), lines = [];
    for (let i = 0; i < count; i++) {
        const component = pick("A", "A", "B"), of = farEntity(scope), it = name("x"), its = fields(component);
        if (component === "B" && chance(0.15)) {
            lines.push(`${p}world.Set<B>(${of}, B { p = ${farValue(scope, true)}, q = ${farValue(scope, true)} });`);
            continue;
        }
        if (chance(0.12)) {
            lines.push(`${p}Hurt(${farValue(scope, false)}) at ${of};`);
            continue;
        }
        const block = inside(scope, {edited: of, name: it, fields: its});
        lines.push(`${p}world.Edit<${component}>(${of}, ${it})`, p + "{");
        for (let k = upTo(1, 3); k > 0; k--) {
            let line = `${it}.${pick(...its)} ${pick("=", "+=")} ${farValue(block, true)};`;
            if (chance(0.2)) {
                const kept = name("v");
                lines.push(`${p}    int ${kept} = ${farValue(block, true)};`);
                line = `${it}.${pick(...its)} += ${kept} + ${kept} * 3;`;
            }
            lines.push(`${p}    ${chance(0.25) ? `if (${farTest(block, true)}) ` : ""}${line}`);
        }
        lines.push(p + "}");
    }
    return lines;
}

function farSystem(at) {
    const scope = {ints: ["heat"], changing: [], entities: [], moving: [], looks: []};
    const lines = ["    mut var y = float(row.n) * 0.011;",
        "    for (int i = 0; i < 48; i++) y = Math.Sin(y * 1.3 + 0.7) + Math.Cos(y * 0.9);", "    int heat = int(y * 10);"];
    for (let i = upTo(2, 6); i > 0; i--) {
        const k = random();
        if (k < 0.35) lines.push(...farChanges(scope, 1, upTo(1, 3)));
        else if (k < 0.5) {
            lines.push(`    if (${farTest(scope, true)})`, "    {", ...farChanges(scope, 2, upTo(1, 2)), ...(chance(0.3) ? ["        return;"] : []), "    }");
            if (chance(0.4)) lines.push("    else", "    {", ...farChanges(scope, 2, 1), "    }");
        } else if (k < 0.6) {
            lines.push(`    if (${farTest(scope, false)})`, "    {", `        row.${pick("a", "b")} += ${farValue(scope, false)};`, ...farChanges(scope, 2, 1), "    }");
        } else if (k < 0.72) lines.push(`    row.${pick("a", "b", "n")} = ${farValue(scope, false)};`);
        else if (k < 0.82) {
            const it = name("v");
            lines.push(`    int ${it} = ${farValue(scope, false)};`);
            scope.ints.push(it);
        } else if (k < 0.9) {
            const it = name("e");
            lines.push(`    Entity<A> ${it} = ${farEntity(scope)};`);
            scope.entities.push(it);
        } else lines.push(`    if (${farTest(scope, chance(0.4))}) return;`);
    }
    lines.push(...farChanges(scope, 1, 1));
    return system(at, "C", "row", used({...scope, own: "row"}, nothing, lines, 1));
}

// ---- The game ----

const entities = Number(entitiesText);
const lines = [`// Random, of seed ${seedText}: repeated_reads_random.mjs

component A { int a; int b; Entity<A> t; Entity<A> u; int[3] xs; int id; int told; }
component B { int p; int q; }
component C { int n; Entity<A> t; Entity<A> u; int a; int b; int[3] xs; int told; }
component D { int p; int q; Entity<A> t; } // Nothing changes it once it's linked
struct Row { List<int> ks; int k; int Size { get { return ks.count + k; } } }
component L { List<int> ys; List<Row> rs; Row[2] two; int c; int Size { get { return ys.count * 7 + c; } } }
singleton All { List<Entity<A>> all; }
scene Main { }

event(EarlySpawned) Setup(with Main, mut All keep)
{
    mut List<Entity<A>> all = [];
    for (int i = 0; i < ${entities}; i++)
    {
        var at = Transform { localPosition = float3(i * 3 % 50, i * 7 % 5, 0), localRotation = quaternion.AxisAngle(float3(0, 0, 1), i % 7 * 0.3) };
        if (i % 3 == 0) all.Add(Spawn(A { a = i % 40, b = i * 5 % 7, id = i }, D { p = i % 5, q = i % 3 }, at));
        else all.Add(Spawn(A { a = i * 3 % 11, b = i % 40, id = i }, B { p = i % 40, q = 9 - i % 20 }, D { p = i % 7, q = 2 }, at));
    }
    for (int i = 0; i < ${entities} / 4; i++) Spawn(C { t = all[i * 4], u = all[i * 3 + 1], n = i });
    for (int i = 0; i < ${entities}; i++) if (i % 7 != 3) all[i].Add(L { c = i % 30 });
    keep.all = all;
}
// Some name themselves, some what others do, and some nothing
system Lists(mut L l, Time time)
{
    if (time.tick > 1) return;
    l.ys = [l.c, 2, 3];
    l.rs = [Row { ks = [l.c % 5, 1], k = 4 }, Row { ks = [7], k = l.c }];
    l.two = [Row { ks = [3, l.c % 7], k = l.c }, Row { ks = [l.c % 3], k = 2 }];
}
system Link(mut A a, mut D d, All all, Time time)
{
    if (time.tick > 1) return;
    int i = a.id;
    a.t = i % 4 == 0 ? all.all[i] : all.all[i * 5 % ${entities}];
    a.u = i % 5 == 2 ? default : all.all[(i * 3 + 1) % ${entities}];
    a.xs[0] = i % 40;
    a.xs[1] = 2 - i % 40;
    a.xs[2] = i % 9 * 3;
    d.t = all.all[i * 11 % ${entities}];
}
int Mix(int a, int b) { return a * 31 + b; }
int Turned(quaternion by) { return int(by.value.z * 100); }
Entity<A> Same(Entity<A> e) { return e; }
int Sum(World world, Entity<A> e) { return world.Has<A>(e) ? world.Get<A>(e).a + world.Get<A>(e).b * 3 : -7; }
bool HasA(World world, Entity<A> e) { return world.Has<A>(e); }
bool HasB(World world, Entity<A> e) { return world.Has<B>(e); }
int Hit(mut World world, Entity<A> e, int by) { world.Edit<A>(e, a) { a.a += by; } return world.Get<A>(e).a; }
int Put(mut World world, Entity<A> e, int by) { world.Edit<L>(e, l) { ${add("l.ys", "by")} l.ys[0] = by; ${add("l.rs[0].ks", "by")} l.c += 1; } return world.Get<L>(e).ys.count; }
int Total(List<int> all) { mut int sum = 0; foreach (var one in all) sum = sum * 3 + one; return sum; }
int Whole(L l) { return l.ys.count * 100 + l.rs[0].ks.count * 10 + l.two[1].ks.count * 5 + l.c; }
int Seen(int by) given (A a) { return a.a + by * a.b; }
void Hurt(int by) given (mut A a) { a.b -= by; a.a += a.b; }
`];
for (let i = 0; i < Number(systemsText); i++) lines.push(...(chance(0.4) ? farSystem(i) : anySystem(i)));
writeFileSync(out, lines.join("\n"));
