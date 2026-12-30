// Writes a random game for purrc_e2e_kept_values_random: values with lists in them (in structs, arrays, lists, maps and
// what may be missing), kept in locals, taken apart, handed to functions and to a task over its waits, among changes of
// what they were read from, by the system, by functions it hands its component to and through the World. The game's
// script is run here too, on values copied at every read, so each check in the game says what it must find.
//
// node kept_values_random.mjs <game.purr> <seed> [statements]

import {writeFileSync} from "node:fs";

const [out, seedText, sizeText = "90"] = process.argv.slice(2);
if (!out || !seedText) {
    console.error("usage: node kept_values_random.mjs <game.purr> <seed> [statements]");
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
const some = (from, to, make) => Array.from({length: upTo(from, to)}, (_, i) => make(i));
let named = 0;
const name = word => `${word}${++named}`;

// ---- The types, how the game writes each and what's in it. Here a list or an array is an array, a map is a Map ----

const TYPES = {
    Int: {text: "int"}, Text: {text: "string"}, List: {text: "List<int>"},
    Bag: {text: "Bag", fields: {cards: "List", n: "Int", s: "Text"}},
    Hand: {text: "Hand", fields: {one: "Bag", piles: "Lists2", rows: "Bags", maybe: "MaybeList", n: "Int"}},
    Lists2: {text: "List<int>[2]", array: "List"}, Bags2: {text: "Bag[2]", array: "Bag"},
    MaybeList: {text: "List<int>?", maybe: "List"}, MaybeBag: {text: "Bag?", maybe: "Bag"},
    MaybeBags2: {text: "Bag[2]?", maybe: "Bags2"}, MaybeLists2: {text: "List<int>[2]?", maybe: "Lists2"},
    Bags: {text: "List<Bag>", list: "Bag"}, Lists: {text: "List<List<int>>", list: "List"}, ListOfBags2: {text: "List<Bag[2]>", list: "Bags2"},
    MapOfBag: {text: "Map<int, Bag>", map: "Bag"}, MapOfList: {text: "Map<int, List<int>>", map: "List"}, MapOfBags2: {text: "Map<int, Bag[2]>", map: "Bags2"},
};
const KINDS = Object.keys(TYPES).filter(type => type !== "Int" && type !== "Text");
const textOf = type => TYPES[type].text;
const isMaybe = type => !!TYPES[type].maybe;

function copy(value) {
    if (value === null || typeof value !== "object") return value;
    if (Array.isArray(value)) return value.map(copy);
    if (value instanceof Map) return new Map([...value].map(([key, of]) => [key, copy(of)]));
    return Object.fromEntries(Object.entries(value).map(([key, of]) => [key, copy(of)]));
}

// A number that tells one value from another, worked out here and by the game's Sum functions the same way
const mix = (sum, more) => (Math.imul(sum, 31) + more) | 0;
function sumOf(type, value) {
    const {fields, array, list, map, maybe} = TYPES[type];
    if (type === "Int") return value;
    if (type === "Text") return value.length;
    if (type === "List") return value.reduce(mix, 7 + value.length);
    if (fields) return Object.entries(fields).reduce((sum, [field, of]) => mix(sum, sumOf(of, value[field])), 5);
    if (array) return value.reduce((sum, one) => mix(sum, sumOf(array, one)), 3);
    if (list) return value.reduce((sum, one) => mix(sum, sumOf(list, one)), 11 + value.length);
    if (map) return [...value].reduce((sum, [key, one]) => mix(mix(sum, key), sumOf(map, one)), 13);
    return value === null ? -1 : sumOf(maybe, value);
}
const summed = (type, of) => type === "Int" ? of : type === "Text" ? `${of}.length` : `Sum${type}(${of})`;
const sums = KINDS.map(type => {
    const {text, fields, array, list, map, maybe} = TYPES[type];
    const each = (from, more) => `mut int sum = ${from}; foreach (var one in v) sum = ${more}; return sum;`;
    const body = type === "List" ? each("7 + v.count", "sum * 31 + one")
        : fields ? `mut int sum = 5; ${Object.entries(fields).map(([field, of]) => `sum = sum * 31 + ${summed(of, `v.${field}`)};`).join(" ")} return sum;`
        : array ? `return (3 * 31 + ${summed(array, "v[0]")}) * 31 + ${summed(array, "v[1]")};`
        : list ? each("11 + v.count", `sum * 31 + ${summed(list, "one")}`)
        : map ? each("13", `(sum * 31 + one.key) * 31 + ${summed(map, "one.value")}`)
        : `if (v is ${textOf(maybe)} it) return ${summed(maybe, "it")}; return -1;`;
    return `int Sum${type}(${text} v) { ${body} }`;
});

// ---- Values: each is the text of an expression and what it's worth, a copy ----

function literal(type, within = false) {
    const {text, fields, array, list, map, maybe} = TYPES[type];
    const listed = values => [`[${values.map(([of]) => of).join(", ")}]`, values.map(([, value]) => value)];
    const word = () => chance(0.5) ? "ab" : `a text that is too long for its own value ${upTo(1, 99)}`;
    if (type === "Int") return (n => [`${n}`, n])(upTo(1, 99));
    if (type === "Text") return (s => [JSON.stringify(s), s])(word());
    if (type === "List") return listed(some(within ? 1 : 0, 4, () => literal("Int")));
    if (fields) {
        const values = Object.entries(fields).map(([field, of]) => [field, literal(of, true)]);
        return made(text, values);
    }
    if (array) return listed([literal(array, true), literal(array, true)]);
    if (list) return listed(some(1, 3, () => literal(list, true)));
    if (map) {
        const values = some(1, 2, i => [i + 1, literal(map, true)]);
        return [`[${values.map(([key, [of]]) => `${key}: ${of}`).join(", ")}]`, new Map(values.map(([key, [, value]]) => [key, value]))];
    }
    return chance(0.2) ? ["null", null] : literal(maybe, true);
}
const made = (text, values) => [`${text} { ${values.map(([field, [of]]) => `${field} = ${of}`).join(", ")} }`, Object.fromEntries(values.map(([field, [, value]]) => [field, value]))];

// ---- Places: what the code can name, with what it holds now. One with no `set` can't be changed ----

const tableFields = {};
for (const type of KINDS) {
    tableFields[`a${type}`] = type;
    if (chance(0.4)) tableFields[`b${type}`] = type;
}
const fieldsOf = (text, table) => Object.entries(tableFields).map(([field, type]) => ({text: `${text}.${field}`, type, get: () => table[field], set: value => { table[field] = value; }}));

// A part of a place: a field, an element, a map's value
function part(of, text, type, key) {
    const get = () => { const whole = of.get(); return whole instanceof Map ? whole.get(key) : whole?.[key]; };
    const set = of.set && (value => {
        const whole = of.get();
        if (whole instanceof Map) whole.set(key, value);
        else if (whole && (!Array.isArray(whole) || key < whole.length)) whole[key] = value;
    });
    return {text: of.text + text, type, get, set, local: of.local};
}

// A place or, as chance has it, one a few steps into it
function inside(place) {
    for (let step = 0; step < 4; step++) {
        const {fields, array, list, map} = TYPES[place.type], value = place.get();
        if (chance(0.25) || value === null || value === undefined) return place;
        if (fields) {
            const field = pick(...Object.keys(fields));
            place = part(place, `.${field}`, fields[field], field);
        } else if (array || (list && value.length)) {
            const at = upTo(0, value.length - 1);
            place = part(place, `[${at}]`, array ?? list, at);
        } else if (map && value.size) {
            const key = pick(...value.keys());
            place = part(place, `[${key}]`, map, key);
        } else return place;
    }
    return place;
}

// Some places the code can name here, of one type or any
function places(scope, type, changing = false) {
    const roots = scope.places.filter(place => !changing || place.set);
    if (!roots.length) return [];
    return some(14, 14, () => inside(pick(...roots))).filter(place => (!type || place.type === type) && place.get() !== undefined);
}

function value(scope, type, depth = 0) {
    const {text, fields, array, list, maybe} = TYPES[type];
    const plain = ([of]) => of !== "null" && of[0] !== "["; // It has a type of its own
    for (let tries = 0; tries < 3; tries++) {
        const k = random();
        if (k < 0.62) {
            const from = places(scope, type);
            if (from.length) return (place => [place.text, copy(place.get())])(pick(...from));
        } else if (k < 0.7 && depth < 2) {
            const [of, worth] = value(scope, type, depth + 1);
            return [maybe ? `Same${type}(${of})` : `Same<${text}>(${of})`, worth];
        } else if (k < 0.76 && depth < 2 && !maybe) {
            const a = value(scope, type, depth + 1), b = value(scope, type, depth + 1), first = chance(0.5);
            if (plain(a) && plain(b)) return [`(${first ? "yes" : "no"} ? ${a[0]} : ${b[0]})`, first ? a[1] : b[1]];
        } else if (k < 0.82 && scope.table && depth === 0 && functions.length < 30 && type !== "Text" && type !== "Int") {
            return call(scope, type);
        } else if (k < 0.86) {
            const whole = KINDS.find(of => TYPES[of].maybe === type), from = whole ? places(scope, whole) : [];
            if (!from.length) continue;
            const place = pick(...from), [other, worth] = literal(type, true);
            return [`(${place.text} ?? ${other})`, place.get() === null ? worth : copy(place.get())];
        } else if (k < 0.93 && array && depth < 2) {
            const a = value(scope, array, depth + 1), b = value(scope, array, depth + 1);
            return [`[${a[0]}, ${b[0]}]`, [a[1], b[1]]];
        } else if (k < 0.93 && list && depth < 2) {
            const [of, worth] = value(scope, list, depth + 1);
            return [`[${of}]`, [worth]];
        } else if (k < 0.96 && fields && depth < 2) {
            return made(text, Object.entries(fields).map(([field, of]) => [field, value(scope, of, depth + 1)]));
        } else if (maybe && depth < 2) {
            const it = value(scope, maybe, depth + 1);
            if (it[0][0] !== "[" && it[0][0] !== "(") return it;
        }
    }
    return literal(type);
}

// ---- Functions, each called once: it's handed some values, and the table to change ----

const functions = [];
function call(scope, type) {
    const it = name("Change"), params = [], args = [], given = [];
    for (let i = upTo(0, 2); i > 0; i--) {
        const of = pick(type, ...KINDS), [arg, worth] = value({...scope, table: null}, of, 1);
        if (arg === "null") continue;
        const param = name("p");
        params.push(`${textOf(of)} ${param}`);
        args.push(arg);
        given.push({text: param, type: of, get: () => worth, set: null});
    }
    const at = functions.push("") - 1, own = {value: scope.table.value, text: "own"};
    const body = {places: [...given, ...fieldsOf("own", own.value)], table: own, other: null, depth: 1, runs: scope.runs};
    const lines = block(body, upTo(1, 5)), [back, worth] = value({...body, table: null}, type, 1);
    functions[at] = `${textOf(type)} ${it}(${[...params, "mut Table own", "bool yes", "bool no", "mut Said said"].join(", ")})\n{\n${lines}    return ${back};\n}\n`;
    return [`${it}(${[...args, scope.table.text, "yes", "no", "said"].join(", ")})`, worth];
}

// ---- Statements ----

let checks = 0, met = 0; // All there are, and those that run
function check(scope, pad) {
    const kept = scope.places.filter(place => place.local || !place.set);
    const place = kept.length && chance(0.75) ? inside(pick(...kept)) : null;
    let type = pick(...KINDS), of, worth;
    if (place && place.get() !== undefined && KINDS.includes(place.type)) [type, of, worth] = [place.type, place.text, place.get()];
    else [of, worth] = value({...scope, table: null}, type);
    return checked(scope, pad, type, of, worth);
}
function checked(scope, pad, type, of, worth) {
    if (scope.runs) met++;
    return `${pad}Check(said, ${++checks}, ${sumOf(type, worth)}, Sum${type}(${of}));\n`;
}

function keep(scope, pad) {
    const type = pick(...KINDS), it = name("v"), [of, worth] = value(scope, type), mut = chance(0.35);
    let now = worth;
    const place = {text: it, type, get: () => now, set: mut ? to => { now = to; } : null, local: true};
    scope.places.push(place, place); // Twice, to be picked more
    const typed = of === "null" || of[0] === "[" || isMaybe(type) || chance(0.3);
    return `${pad}${mut ? "mut " : ""}${typed ? textOf(type) : "var"} ${it} = ${of};\n`;
}

function assign(scope, pad) {
    const to = places(scope, null, true).filter(place => KINDS.includes(place.type));
    if (!to.length) return "";
    const place = pick(...to), [of, worth] = value(scope, place.type);
    place.set(worth);
    return `${pad}${place.text} = ${of};\n`;
}

function changeList(scope, pad) {
    const lists = ["List", "Bags", "Lists"].flatMap(type => places(scope, type, true));
    if (!lists.length) return "";
    const {text, type, get} = pick(...lists), list = get(), k = random();
    if (k < 0.33 && list.length && type === "List") {
        const at = upTo(0, list.length - 1), to = upTo(1, 99);
        list[at] = to;
        return `${pad}${text}[${at}] = ${to};\n`;
    }
    if (k > 0.83) {
        list.length = 0;
        return `${pad}${text}.Clear();\n`;
    }
    if (k > 0.66 && list.length) {
        list.shift();
        return `${pad}${text}.RemoveAt(0);\n`;
    }
    const [of, worth] = type === "List" ? literal("Int") : value({...scope, table: null}, TYPES[type].list, 1);
    list.push(worth);
    return `${pad}${text}.Add(${of});\n`;
}

const deeper = (scope, more = []) => ({...scope, places: [...scope.places, ...more], depth: scope.depth + 1});
const braced = (pad, lines) => `${pad}{\n${lines}${pad}}\n`;

// One way or the other: what's in a block that never runs is worked out on copies, and changes nothing here
function branch(scope, pad) {
    const runs = chance(0.6), within = deeper(scope);
    if (!runs) {
        within.places = scope.places.map(place => { let now = copy(place.get()); return {...place, get: () => now, set: place.set && (to => { now = to; })}; });
        Object.assign(within, {table: null, other: null, runs: false});
    }
    return `${pad}if (${runs ? "yes" : "no"})\n${braced(pad, block(within, upTo(1, 3), pad + "    "))}`;
}

// The first round of a loop, which reads its element after changes of what it goes over
function loop(scope, pad) {
    const from = ["Lists2", "Bags2", "Bags", "Lists", "ListOfBags2"].flatMap(type => places(scope, type)).filter(place => place.get().length);
    if (!from.length) return "";
    const place = pick(...from), {array, list} = TYPES[place.type], it = name("each"), first = copy(place.get()[0]);
    const each = {text: it, type: array ?? list, get: () => first, set: null};
    return `${pad}foreach (var ${it} in ${place.text})\n${braced(pad, `${block(deeper(scope, [each, each]), upTo(1, 4), pad + "    ")}${pad}    break;\n`)}`;
}

function edit(scope, pad) { // The other entity's table, which can't be read by the World meanwhile
    const it = name("held"), held = fieldsOf(it, scope.other), within = deeper(scope, [...held, ...held]);
    Object.assign(within, {places: within.places.filter(place => !place.text.startsWith("world.")), table: null, other: null});
    const lines = block(within, upTo(1, 4), pad + "    "), [of, worth] = value(within, "List", 1);
    scope.other.aList = worth;
    return `${pad}world.Edit<Table>(whom, ${it})\n${braced(pad, `${lines}${pad}    ${it}.aList = ${of};\n`)}`; // One that changes nothing gets a warning
}

function statement(scope, pad) {
    const k = random();
    if (k < 0.26) return keep(scope, pad);
    if (k < 0.42) return assign(scope, pad);
    if (k < 0.66) return changeList(scope, pad);
    if (k < 0.86) return check(scope, pad);
    if (k < 0.9 && scope.depth < 3) return branch(scope, pad);
    if (k < 0.95 && scope.depth < 3) return loop(scope, pad);
    return scope.other ? edit(scope, pad) : check(scope, pad);
}

function block(scope, count, pad = "    ") {
    let lines = "";
    const before = scope.places.length;
    for (let i = 0; i < count; i++) lines += statement(scope, pad);
    for (const {text, type, get, set} of new Set(scope.places.slice(before))) { // One that nothing reads gets a warning
        const reads = lines.split(new RegExp(`\\b${text}\\b`)).length - 2;
        if (set || !reads || chance(0.5)) lines += checked(scope, pad, type, text, get());
    }
    return lines;
}

// ---- The game: a system that has one table and reads the other's through the World, then starts a task ----

const table = () => made("Table", Object.entries(tableFields).map(([field, type]) => [field, literal(type)]));
const [mineText, mine] = table(), [otherText, other] = table();
const looks = fieldsOf("world.Get<Table>(whom)", other).map(place => ({...place, set: null}));
const main = {places: [...fieldsOf("t", mine), ...looks], table: {value: mine, text: "t"}, other, depth: 0, runs: true};
const before = block(main, Number(sizeText));

// The task has copies of what it's handed, whatever its waits see changed
const handed = [];
while (handed.length < 3) {
    const type = pick(...KINDS), [arg, worth] = value({places: fieldsOf("t", mine), table: null}, type, 1);
    if (arg !== "null") handed.push({text: name("p"), type, arg, get: () => worth, set: null, local: true});
}
const later = {places: [...handed], table: null, other: null, depth: 0, runs: true};
const task = some(3, 3, () => `${block(later, upTo(2, 5))}    await Wait.Ticks(1);\n`).join("") + block(later, 4);
const after = block({...main, places: fieldsOf("t", mine)}, 6);

writeFileSync(out, `// Made by kept_values_random.mjs with seed ${seedText}
scene Main { }
struct Bag { List<int> cards; int n; string s; }
struct Hand { Bag one; List<int>[2] piles; List<Bag> rows; List<int>? maybe; int n; }
component Table { ${Object.entries(tableFields).map(([field, type]) => `${textOf(type)} ${field};`).join(" ")} }
component Mine { Entity other; }
singleton Said { int left = ${met}; int wrong; }
void Check(mut Said said, int n, int want, int got)
{
    said.left--;
    if (got == want) return;
    said.wrong++;
    Debug.Log($"check {n} found {got}, not {want}");
}
T Same<T>(T v) { return v; }
${KINDS.filter(isMaybe).map(type => `${textOf(type)} Same${type}(${textOf(type)} v) { return v; }`).join("\n")}
${sums.join("\n")}
event(EarlySpawned) Start(with Main)
{
    var other = Spawn(${otherText});
    Spawn(${mineText}, Mine { other = other });
}
${functions.join("\n")}
async void Later(${[...handed.map(({type, text}) => `${textOf(type)} ${text}`), "bool yes", "bool no"].join(", ")}) given (mut Said said)
{
${task}}
[Tick] system Run(mut Table t, Mine mine, mut World world, mut Said said, Time time)
{
    if (time.tick != 1) return;
    var whom = mine.other;
    var yes = time.tick == 1;
    var no = !yes;
${before}    Later(${[...handed.map(({arg}) => arg), "yes", "no"].join(", ")});
${after}}
`);
