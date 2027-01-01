// A table of GDScript programs that give an array to a place: every source an array can come from, every place one can be
// given to, and the types of both. An `Array[int]` given to a `PackedInt32Array` place, or a Packed one to a parameter that
// takes an `Array[int]`, is a copy in Godot, and one of the place's own type is the same array under a second name. Both
// sides are changed after, so one that is copied and shouldn't be, or isn't and should be, says something else.
//
// The table is finite. A run takes some of it by its seed, and `--count 3000` takes all of it.
import { randomOf } from "../../generate.mjs";

const TYPES = { P: "PackedInt32Array", I: "Array[int]", N: "" };
// The types of the source and the place. N is a place with no type. Between two of one type a row and a column are enough.
const PAIRS = ["IP", "PI", "II", "PP", "IN", "PN"];

// name: [the expression, fields it needs, what goes before it]. `S` is its type, and `a` the array every program has.
const LISTED = ["var rows: Array[S] = []", "rows.append(a)"], CHOICE = "var yes := true\nvar b: S = [5]", ROW = "class Row:\n\tvar xs: S\n\tvar n := 0";
const KEPT = ["var by: Dictionary[int, S] = {}", "by[0] = a"], KEPT_NONE = "var by: Dictionary[int, S] = {}";
const SOURCES = {
    member: ["a"],
    local: ["s", "", "var s: S = a"],
    infer: ["s", "", "var s := a"],
    loose: ["s", "", "var s = a"],
    item: ["[a][0]"],
    front: ["[a].front()"],
    back: ["[a].back()"],
    popped: ["[a].pop_back()"],
    got: ["[a].get(0)"],
    rowsAt: ["rows[0]", ...LISTED],
    rowsFront: ["rows.front()", ...LISTED],
    rowsGet: ["rows.get(0)", ...LISTED],
    rowsPop: ["rows.pop_back()", ...LISTED],
    listAt: ["list[0]", "", "var list := [a]"],
    dictAt: ["{0: a}[0]"],
    dictGet: ["{0: a}.get(0)"],
    byAt: ["by[0]", ...KEPT],
    byGet: ["by.get(0)", ...KEPT],
    byValues: ["by.values()[0]", ...KEPT],
    byGetOr: ["by.get(1, a)", KEPT_NONE],
    map: ["rows.map(func(x): return x)[0]", ...LISTED],
    filter: ["rows.filter(func(x): return x.size() > 0)[0]", ...LISTED],
    slice: ["rows.slice(0, 1)[0]", ...LISTED],
    dup: ["rows.duplicate()[0]", ...LISTED],
    mapLit: ["[a].map(func(x): return x)[0]"],
    filterLit: ["[a].filter(func(x): return x.size() > 0)[0]"],
    sliceLit: ["[a].slice(0, 1)[0]"],
    mapTo: ["[1].map(func(x): return a)[0]"],
    either: ["(a if yes else b)", CHOICE],
    either2: ["(b if not yes else a)", CHOICE],
    eitherItem: ["([a][0] if yes else [b][0])", CHOICE],
    mine: ["mine()", "func mine() -> S:\n\treturn a"],
    mineItem: ["mine()", "func mine() -> S:\n\treturn [a][0]"],
    getter: ["got", "var got: S:\n\tget:\n\t\treturn a"],
    of: ["row.xs", ROW, "var row := Row.new()\nrow.xs = a"],
    ofItem: ["rows[0].xs", ROW + "\nvar rows: Array[Row] = []", "rows.append(Row.new())\nrows[0].xs = a"],
    as: ["(a as S)"],
    lambda: ["f.call()", "", "var f := func() -> S: return a"],
    lambdaAny: ["f.call()", "", "var f := func(): return a"],
    reduce: ["rows.reduce(func(x, y): return x)", ...LISTED],
    plus: ["(a + a)"],
    twice: ["a.duplicate()"],
    sum: ["(rows + rows)[0]", ...LISTED],
    nested: ["[[a]][0][0]"],
    orElse: ["by.get_or_add(0, a)", KEPT_NONE],
    // By a name of the place's own function: a parameter, a loop's and a pattern's
    param: ["p"],
    loop: ["r"],
    bound: ["q"],
};

// name: [the lines that give SRC, how the place is read after, fields it needs]. `T` is the place's type.
const LIST = "var ts: Array[T] = []", MAP = "var tm: Dictionary[int, T] = {}", BOX = "class Box:\n\tvar xs: T\n\tvar n := 0";
const PLACES = {
    var: ["var v: T = SRC", "v"],
    set: ["t = SRC", "t", "var t: T"],
    local: ["var v: T\nv = SRC", "v"],
    back: ["var v := given()", "v", "func given() -> T:\n\treturn SRC"],
    arg: ["keep(SRC)", "t", "var t: T\nfunc keep(p: T) -> void:\n\tt = p"],
    argSame: ["var v := same(SRC)", "v", "func same(p: T) -> T:\n\treturn p"],
    lit: ["var v: Array[T] = [SRC]", "v[0]"],
    litSet: ["ts = [SRC]", "ts[0]", LIST],
    litTwo: ["ts = [SRC, SRC]", "ts[1]", LIST],
    litBack: ["var v := given()", "v[0]", "func given() -> Array[T]:\n\treturn [SRC]"],
    litArg: ["keep([SRC])", "ts[0]", LIST + "\nfunc keep(p: Array[T]) -> void:\n\tts = p"],
    append: ["ts.append(SRC)", "ts[0]", LIST],
    pushBack: ["ts.push_back(SRC)", "ts[0]", LIST],
    pushFront: ["ts.push_front(SRC)", "ts[0]", LIST],
    insert: ["ts.insert(0, SRC)", "ts[0]", LIST],
    at: ["ts.append([3])\nts[0] = SRC", "ts[0]", LIST],
    setAt: ["ts.append([3])\nts.set(0, SRC)", "ts[0]", LIST],
    fill: ["ts.resize(2)\nts.fill(SRC)", "ts[0]", LIST],
    plusSet: ["ts += [SRC]", "ts[0]", LIST],
    plusTwo: ["ts += [SRC, SRC]", "ts[1]", LIST],
    assign: ["ts.assign([SRC])", "ts[0]", LIST],
    appendAll: ["ts.append_array([SRC])", "ts[0]", LIST],
    assignOther: ["var o: Array[S] = [SRC]\nts.assign(o)", "ts[0]", LIST],
    appendOther: ["var o: Array[S] = [SRC]\nts.append_array(o)", "ts[0]", LIST],
    plusOther: ["var o: Array[S] = [SRC]\nts += o", "ts[0]", LIST],
    assignLoose: ["var o := [SRC]\nts.assign(o)", "ts[0]", LIST],
    appendLoose: ["var o := [SRC]\nts.append_array(o)", "ts[0]", LIST],
    key: ["tm[0] = SRC", "tm[0]", MAP],
    dictSet: ["tm.set(0, SRC)", "tm[0]", MAP],
    dictLit: ["tm = {0: SRC}", "tm[0]", MAP],
    dictVar: ["var v: Dictionary[int, T] = {0: SRC}", "v[0]"],
    merge: ["tm.merge({0: SRC})", "tm[0]", MAP],
    merged: ["tm = tm.merged({0: SRC})", "tm[0]", MAP],
    dictAssign: ["tm.assign({0: SRC})", "tm[0]", MAP],
    getOrAdd: ["tm.get_or_add(0, SRC)", "tm[0]", MAP],
    getOrAddGives: ["var v: T = tm.get_or_add(0, SRC)", "v", MAP],
    mergeOther: ["var o: Dictionary[int, S] = {0: SRC}\ntm.merge(o)", "tm[0]", MAP],
    dictAssignOther: ["var o: Dictionary[int, S] = {0: SRC}\ntm.assign(o)", "tm[0]", MAP],
    getElse: ["var v: T = tm.get(1, SRC)", "v", MAP],
    field: ["var box := Box.new()\nbox.xs = SRC", "box.xs", BOX],
    init: ["var box := Box.new(SRC)", "box.xs", BOX + "\n\tfunc _init(p: T) -> void:\n\t\txs = p"],
    made: ["var v := T(SRC)", "v"],
    as: ["var v := SRC as T", "v"],
    loop: ["for each: T in [SRC]:\n\tt = each", "t", "var t: T"],
    lambdaArg: ["var g := func(p: T) -> void: print(p.size()); p.append(6)\ng.call(SRC)", "a"],
    lambdaGives: ["var g := func() -> T: return SRC\nvar v: T = g.call()", "v"],
    setter: ["look = SRC", "look", "var look: T:\n\tset(value):\n\t\tlook = value"],
    either: ["var v: T = SRC if a.size() > 0 else []", "v"],
    nested: ["tts = [[SRC]]", "tts[0][0]", "var tts: Array = []"],
};

// Whether a program of it is GDScript: `Array[Array[int]]` is no type, a Packed array becomes an `Array[int]` only as an
// argument, and a function doesn't see another's local
function legal(from, to, source, place) {
    const inList = /\[S\]|: S\]|, S\]/, types = SOURCES[source].join("\n") + PLACES[place][0];
    if (from === "I" && inList.test(types)) return false;
    if (to === "I" && /\[(int, )?T\]/.test(PLACES[place][0] + PLACES[place][2])) return false;
    if (from + to === "PI" && !["arg", "argSame", "init", "lambdaArg"].includes(place)) return false;
    if (from + to === "II" && place === "made") return false;
    if (to === "N" && !["var", "loop", "either", "nested", "assignLoose"].includes(place)) return false;
    const unseen = ["param", "loop", "bound"].includes(source) || /^(s$|f\.|list|row\.)/.test(SOURCES[source][0]);
    return !(unseen && ["back", "litBack"].includes(place));
}
const wanted = (from, to, source, place) => from + to === "IP" || from + to === "PI" || ["var", "append", "plusSet", "field"].includes(place)
    || ["member", "item", "rowsAt", "dictAt"].includes(source);

const TABLE = PAIRS.flatMap(([from, to]) => Object.keys(SOURCES).flatMap(source => Object.keys(PLACES)
    .filter(place => legal(from, to, source, place) && wanted(from, to, source, place)).map(place => ({ from, to, source, place }))));

export function given(seed, count) {
    const pick = randomOf(seed), left = TABLE.map(body => ({ name: `Give${body.from}${body.to}_${body.source}_${body.place}`, seed, body }));
    if (count >= left.length) return left;
    return Array.from({ length: count }, () => left.splice(pick(left.length), 1)[0]);
}

const tabs = (text, by) => text.replace(/^(?=.)/gm, "\t".repeat(by));

export function source({ from, to, source: name, place }) {
    const [expression, fields = "", before = ""] = SOURCES[name], [gives, read, needs = ""] = PLACES[place];
    const typed = text => (TYPES[to] ? text.replace(/\bT\b/g, TYPES[to]) : text.replace(/Array\[T\]/g, "Array").replace(/Dictionary\[int, T\]/g, "Dictionary").replace(/(: | -> )T\b/g, ""))
        .replace(/\bS\b/g, TYPES[from]);
    const put = text => typed(text.replaceAll("SRC", expression));
    const after = `${put(gives)}\na.append(9)\nprint(${read}.size(), " ", a.size())\n${read}.append(8)\n${read}.append(7)\nprint(${read}.size(), " ", a.size())`;
    const go = {
        param: () => `func go() -> void:\n\ton(a)\nfunc on(p: S) -> void:\n${tabs(after, 1)}`,
        loop: () => (from === "I" ? `func go() -> void:\n\tfor r in [a]:\n${tabs(after, 2)}` : `var rows: Array[S] = []\nfunc go() -> void:\n\trows.append(a)\n\tfor r in rows:\n${tabs(after, 2)}`),
        bound: () => `func go() -> void:\n\tmatch a:\n\t\tvar q:\n${tabs(after, 3)}`,
    }[name] ?? (() => `func go() -> void:\n${before && tabs(before, 1) + "\n"}${tabs(after, 1)}`);
    const members = [fields, put(needs)].filter(Boolean).flatMap(f => f.split(/\n(?=\S)/)); // (The source and the place can need the same one)
    return typed([`var a: S = [1, 2]`, ...new Set(members), go(), ""].join("\n"));
}
