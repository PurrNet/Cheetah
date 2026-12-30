// Every way to give an object a second name, beside every way to write it by the one and read it by the other, for the proof
// of which places keep objects nobody else keeps (compiler/src/sharing.h). The kinds of expressions, statements, calls and
// types, and the methods of lists, maps and grids, are read out of the compiler's own source: one that nothing here makes,
// and that isn't said below to have no object in it, fails. So does a program where purrc met an expression that the proof
// doesn't know (`missed`), and one where two names see two objects and it says that nothing is kept twice.
//
//   node compiler/tests/sharing_kinds.mjs --purrc <purrc> --src <compiler/src> --work <folder> [--under <program>] [--games <file>]
//
// --under  runs each purrc: `<program> 1000 20 <purrc> ...`, which ends it over 1000 MB or 20 seconds
// --sanitized  purrc is built with a sanitizer
// --games  writes the programs there, each with what it has to say, `@<its number> <expected>`, to be played
import { spawn } from "node:child_process";
import { existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { join } from "node:path";

const option = name => { const at = process.argv.indexOf("--" + name); return at < 0 ? undefined : process.argv[at + 1] ?? ""; };
const [purrc, src, work, only] = ["purrc", "src", "work", "only"].map(option);
if (!purrc || !src || !work) throw Error("--purrc, --src and --work are needed: see the top of this file");

// ---- What the compiler has ----

const source = name => readFileSync(join(src, name), "utf8").replace(/\r/g, "");
const kinds = name => {
    const text = source("ast.h"), end = text.indexOf(`} ${name};`), body = text.slice(text.lastIndexOf("typedef enum", end), end);
    return [...body.replace(/\/\/.*/g, "").matchAll(/^\s*([A-Z][A-Z0-9_]*)\b/gm)].map(m => m[1]);
};
const rows = (file, start) => {
    const text = source(file), at = text.indexOf(start);
    if (at < 0) throw Error(`${file} has no '${start}' any more`);
    return [...text.slice(at, text.indexOf("\n};", at) + 1 || undefined).split("\n}")[0].matchAll(/^    \{"(\w+)"/gm)].map(m => m[1]);
};
const compilers = {
    expression: kinds("expr_kind"), statement: kinds("stmt_kind"), call: kinds("builtin_call"), type: kinds("type_kind"),
    "list method": rows("builtins.c", "const list_method list_methods[]"), "map method": rows("builtins.c", "const map_method map_methods[]"),
    "grid method": rows("builtins.c", "const grid_method grid_methods[]"), "list block": rows("list_blocks.inc", "} list_forms[] = {"),
    // (Those of the engine's that write by address)
    "out argument": [...source("builtins.c").matchAll(/add_written\("(\w+)", "(\w+)"[^;]*?\bout \w+ \w+"/g)].map(m => m[1] + "." + m[2]),
};

// Those that have no object in them, or none that anything else could have
const none = {
    expression: {
        E_INT: "a number", E_FLOAT: "a number", E_BOOL: "a truth", E_STRING: "text", E_THIS: "an entity", E_HAS: "a truth",
        E_INTERP: "text", E_NULL: "nothing yet", E_DEFAULT: "nothing yet",
    },
    statement: { S_BREAK: "goes on elsewhere", S_CONTINUE: "goes on elsewhere", S_PARALLEL: "its variable is a cell's place", S_FAIL: "an error is an enum's or text" },
    call: Object.fromEntries(("CALL_CONSTRUCT CALL_ENUM_COUNT CALL_ENUM_VALUES CALL_TEXT CALL_JSON CALL_GRID_BYTES CALL_NEW_GRID CALL_NEW_MESH CALL_MESH_DECODE CALL_ROLL "
        + "CALL_TRANSFORM CALL_EXISTS CALL_IS_PREPARED CALL_SCENE_OF CALL_PLAYER_CAMERA CALL_EXPECTED CALL_REMOVE CALL_DESTROY CALL_PARENT CALL_UNLOAD CALL_FINISH CALL_JOIN_AGAIN "
        + "CALL_KEEP CALL_MOVE_SCENE CALL_SESSION CALL_CLIPBOARD CALL_QUIT CALL_SNAP CALL_TASK CALL_TASKS CALL_RANDOM CALL_SKINNED CALL_VISIBILITY CALL_BUILTIN").split(" ")
        .map(name => [name, "the engine's: it keeps nothing it's handed, and gives what nobody else has"])),
    type: Object.fromEntries(compilers.type.filter(t => /^TY_(ERROR|VOID|BOOL|BYTE|CHAR|INT\d?|LONG|FLOAT\d?(X\d)?|DOUBLE\d?(X\d)?|QUATERNION|ENTITY|LOCAL_ENTITY|PLAYER|COLOR|STRING|RECT|ENUM|RESIDENT|MESH|RECORD|UNITY_\w+)$/.test(t))
        .map(name => [name, "a value in every language, or only C's"])),
    "list method": { Contains: "reads", IndexOf: "reads" },
    "map method": { Has: "reads" },
    "grid method": { Copy: "makes another" },
    "list block": { Any: "reads", All: "reads", Count: "reads", FindIndex: "reads", FindLastIndex: "reads" },
    "out argument": {},
};
none.call.CALL_NONE = "no call";
none.type.TY_FAILABLE = "of a function's result alone";

// ---- What an object is ----
//
// `writes`: what is done to `X`, what shows it, and what that is after; [the kinds it is of]. `other`: another object, put
// where the first was, what shows it, what that is then, and what the first still says to who has it

const TYPES = {
    List: { type: "List<int>", make: "[2, 1, 3]", other: ["[7]", "X.count", 1, 3], is: ["TY_LIST"], writes: [
        ["X.Add(9);", "X.count", 4, "Add", "CALL_LIST"], ["X.Insert(0, 9);", "X[0]", 9, "Insert"], ["X.RemoveAt(0);", "X.count", 2, "RemoveAt"], ["X.Remove(1);", "X.count", 2, "Remove"],
        ["X.Clear();", "X.count", 0, "Clear"], ["X.Resize(5);", "X.count", 5, "Resize"], ["X[0] = 9;", "X[0]", 9, "S_ASSIGN"], ["X[0] += 7;", "X[0]", 9], ["X[0]++;", "X[0]", 3, "E_STEP"], ["int k = X[0]++ + 1;", "X[0]", 3], ["--X[0];", "X[0]", 1],
        ["X.Sort(u, v) { return u < v; }", "X[0]", 1], ["X.RemoveAll(u) { return u > 1; };", "X.count", 1, "RemoveAll"], ["Grow(X);", "X.count", 4, "CALL_FUNCTION"],
        ["for (int i = 0; i < 2; i++) X.Add(i);", "X.count", 5, "S_FOR"], ["mut int k = 0; while (k < 2) { X.Add(k); k++; }", "X.count", 5, "S_WHILE"], ["if (X.count > 1) X.Add(1);", "X.count", 4, "S_IF"],
        ["switch (X.count) { case 3: X.Add(1); break; default: break; }", "X.count", 4, "S_SWITCH"], ["foreach (int k in [4, 5]) X.Add(k);", "X.count", 5, "S_FOREACH"], ["Twice() { X.Add(9); }", "X.count", 5, "CALL_ACTION", "TY_ACTION"],
        ["int sum = Grown(X) + Grown(X);", "X.count", 5, "E_BINARY"], ["Debug.Log($\"n{Grown(X)}\");", "X.count", 4],
    ] },
    Slot: { type: "Slot", make: "Slot { n = 1, xs = [1] }", other: ["Slot { n = 5 }", "X.n", 5, 1], is: ["TY_STRUCT"], writes: [
        ["X.n = 9;", "X.n", 9], ["X.n += 8;", "X.n", 9], ["X.n++;", "X.n", 2], ["int k = X.n++ + 1;", "X.n", 2], ["X.xs.Add(9);", "X.xs.count", 2], ["X.xs = [1, 2, 3];", "X.xs.count", 3], ["X.Bump();", "X.n", 2, "CALL_METHOD", "E_METHOD"], ["Hit(X);", "X.n", 2],
        ["if (int.TryParse(\"9\", out X.n)) { }", "X.n", 9, "int.TryParse"], ["if (long.TryParse(\"9\", out X.l)) { }", "X.l", 9, "long.TryParse"], ["if (float.TryParse(\"9\", out X.f)) { }", "X.f", 9, "float.TryParse"],
        ["if (double.TryParse(\"9\", out X.d)) { }", "X.d", 9, "double.TryParse"], ["if (c.nums.TryGet(7, out X.n)) { }", "X.n", 77, "CALL_MAP"], ["Raise(X.n);", "X.n", 9], ["X.nest.k = 4;", "X.nest.k", 4],
    ] },
    Pack: { type: "Pack", make: "Pack { n = 1, xs = [1] }", plain: true, writes: [["X.xs.Add(9);", "X.xs.count", 2], ["X.xs[0] = 9;", "X.xs[0]", 9]] },
    Map: { type: "Map<int, int>", make: "[1: 1, 2: 2]", other: ["[5: 5]", "X.count", 1, 2], is: ["TY_MAP"], writes: [["X[5] = 1;", "X.count", 3], ["X[1] += 8;", "X[1]", 9], ["X.Remove(1);", "X.count", 1, "map.Remove"], ["X.Clear();", "X.count", 0, "map.Clear"]] },
    Set: { type: "Set<int>", make: "[1, 2]", other: ["[5]", "X.count", 1, 2], is: ["TY_SET"], writes: [["X.Add(5);", "X.count", 3, "map.Add"], ["X.Remove(1);", "X.count", 1], ["X.Clear();", "X.count", 0]] },
    Array: { type: "int[3]", make: "[2, 1, 3]", other: ["[5, 6, 7]", "X[0]", 5, 2], is: ["TY_ARRAY"], writes: [["X[0] = 9;", "X[0]", 9], ["X[1] += 8;", "X[1]", 9]] },
    Grid: { type: "Grid2<int>", make: "Grid2(4, 4)", is: ["TY_GRID"], writes: [["X[int2(1, 1)] = 9;", "X[int2(1, 1)]", 9], ["X[int2(1, 1)] = 9; X.Clear(); X[int2(2, 2)] = 5;", "X[int2(2, 2)]", 5, "CALL_GRID", "grid.Clear"]] },
    Slots: { type: "List<Slot>", make: "[Slot { n = 1, xs = [1] }]", other: ["[Slot { n = 5 }]", "X[0].n", 5, 1], writes: [["X[0].n = 9;", "X[0].n", 9], ["X[0].xs.Add(9);", "X[0].xs.count", 2], ["X.Add(Slot { });", "X.count", 2], ["X[0].Bump();", "X[0].n", 2]] },
    Lists: { type: "List<List<int>>", make: "[[1], [2]]", other: ["[[7, 8, 9]]", "X[0].count", 3, 1], writes: [["X[0].Add(9);", "X[0].count", 2], ["X[0] = [1, 2, 3];", "X[0].count", 3]] },
    Named: { type: "Map<int, Slot>", make: "[1: Slot { n = 1 }]", other: ["[1: Slot { n = 5 }]", "X[1].n", 5, 1], writes: [["X[1].n = 9;", "X[1].n", 9], ["X[2] = Slot { };", "X.count", 2]] },
};
for (const t of Object.values(TYPES)) if (t.other) t.writes.push([`X = ${t.other[0]};`, ...t.other.slice(1, 3)]);
const HELPERS = { // Of an object of type T, by what a program says of them
    Grow: "void Grow(mut List<int> x) { x.Add(9); }", Grown: "int Grown(mut List<int> x) { x.Add(9); return x.count; }", Hit: "void Hit(mut Slot x) { x.n += 1; }", Raise: "void Raise(mut int x) { x = 9; }",
    Twice: "void Twice(Action run) { run(); run(); }", Once: "void Once(Action run) { run(); }", Same: "T Same(T x) { return x; }", Maybe: "T? Maybe(T x) { return x; }", Sure: "T Sure(T x) fails Oops { if (Flag() == 9) fail Oops.No; return x; }",
    Flag: "int Flag() { return 1; }", Late: "async T Late(T x) { await Wait.Ticks(1); return x; }", Keep: "void Keep(mut C c, T x) { c.b = x; }", Keeps: "async void Keeps(T x) given (mut C c) { c.b = x; }",
    Both: "void Both(mut List<int> x, int n) { x.Add(n); }", Reach: "void Reach(mut Slot x, int n) { x.n += n; }", Drop: "int Drop(mut C c, mut One s) { PLACE = OTHER; return 1; }",
    Fill: "void Fill(out T x) given (C c) { x = c.a; }",
};

// ---- Where the object is ----

const PLACES = {
    field: { at: "c.a", set: "c.a = MAKE;", key: "C.a", is: ["TY_COMPONENT", "E_MEMBER"] },
    inner: { at: "c.box.a", set: "c.box.a = MAKE;", key: "Box.a" },
    listed: { at: "c.l[0]", set: "c.l.Add(MAKE);", key: "C.l[]" },
    mapped: { at: "c.m[1]", set: "c.m[1] = MAKE;", key: "C.m[]" },
    maybe: { at: "c.o!", set: "c.o = MAKE;", key: "C.o", is: ["TY_OPTIONAL", "E_DEFAULTED"] },
    local: { at: "x0", set: "mut T x0 = MAKE;", own: true, is: ["S_VAR", "E_NAME"] },
    given: { at: "x0", set: "mut T x0 = Same(MAKE);", own: true },
    handed: { at: "x0", set: "", own: true, handed: "c.a" }, // What the function the lines are in was given
    handedNew: { at: "x0", set: "", own: true, handed: "MAKE", read: true },
    nothing: { at: "x0", set: "mut T? n0 = null;\nmut T x0 = n0!;", own: true },
    failed: { at: "x0", set: "mut T x0 = Fails()!;", own: true, decls: "T Fails() fails Oops { if (Flag() == 1) fail Oops.No; return MAKE; }" },
    single: { at: "s.a", set: "s.a = MAKE;", key: "One.a", is: ["TY_SINGLETON"] },
    constant: { at: "Stock", set: "", key: "Stock.Stock", decls: "const T Stock = MAKE;", read: true },
};

// ---- Ways to say it ----
//
// `of(p)`: an expression that has the very object that is at `p`

const SAYS = {
    itself: { of: p => p },
    call: { of: p => `Same(${p})`, is: ["E_CALL"] },
    method: { of: p => `Holds { a = ${p} }.Mine()`, decls: "struct Holds { T a; T Mine() { return a; } }", is: ["E_LITERAL"] },
    property: { of: p => `Has { a = ${p} }.One`, decls: "struct Has { T a; T One { get { return a; } } }" },
    literal: { of: p => `Box { a = ${p} }.a` },
    list: { of: p => `[${p}][0]`, is: ["E_LIST", "E_INDEX"] },
    choice: { of: p => `(Flag() == 1 ? ${p} : c.other)`, is: ["E_CONDITIONAL"] },
    elseIt: { of: p => `(Flag() == 2 ? MAKE : ${p})` },
    chosenElse: { of: p => `(Flag() switch { 2 => MAKE, _ => ${p} })` },
    otherwise: { of: p => `(Flag() == 2 ? c.other : ${p})` },
    chosen: { of: p => `(Flag() switch { 1 => ${p}, _ => c.other })`, is: ["E_SWITCH"] },
    made: { of: p => `(Flag() == 1 ? ${p} : MAKE)` },
    orElse: { of: p => `(c.nothing ?? ${p})`, is: ["E_COALESCE"] },
    first: { of: p => `(Maybe(${p}) ?? c.other)` },
    sure: { of: p => `Maybe(${p})!` },
    tried: { of: p => `Sure(${p})!` },
    tries: { of: p => `Trying(${p})!`, decls: "T Trying(T x) fails Oops { return try Sure(x); }", is: ["E_TRY"] },
    waited: { of: p => `await Late(${p})`, waits: true, is: ["E_AWAIT", "CALL_WAIT"] },
    block: { of: p => `[${p}].First(u) { return true; }!`, is: ["E_BLOCK", "First"] },
    where: { of: p => `[${p}].Where(u) { return true; }[0]`, is: ["Where"] },
    select: { of: p => `[1].Select<T>(u) { return ${p}; }[0]`, is: ["Select"] },
    fold: { of: p => `[1].Fold(c.other, had, u) { return ${p}; }`, is: ["Fold"] },
    reduce: { of: p => `[${p}, c.other].Reduce(had, u) { return had; }`, is: ["Reduce"] },
    got: { of: () => "c.m.Get(1)!", at: ["mapped"], is: ["Get"] },
    world: { of: () => "w.Get<C>(this).a", at: ["field"], is: ["CALL_WORLD", "TY_WORLD"] },
    operator: { of: p => `(Holds { a = ${p} } + Holds { }).a`, decls: "struct Holds { T a; Holds operator +(Holds x, Holds y) { return x; } }" },
    given: { of: () => "Boxed(c).a", at: ["inner"], decls: "Box Boxed(C c) { return c.box; }" },
    // (`.Copy()` is another list, with the same objects in it)
    copied: { of: p => `${p}.Copy()`, inside: true },
    minus: { of: p => `(-Holds { a = ${p} }).a`, decls: "struct Holds { T a; Holds operator -(Holds x) { return x; } }", is: ["E_UNARY"] },
};

// ---- Where a second name can be ----
//
// `go(e, then)`: the lines that give `e` a name, with `then(name, can it be written)` where that is one. `then` writes and
// tells. A name another function has is told of there: `decls(then)`

const NAMES = {
    local: { go: (e, then) => `mut var q = ${e};\n${then("q", true)}`, is: ["S_BLOCK", "S_EXPR"] },
    assigned: { go: (e, then) => `mut T q = MAKE;\nq = ${e};\n${then("q", true)}` },
    field: { go: (e, then) => `c.b = ${e};\n${then("c.b", true)}` },
    inner: { go: (e, then) => `c.box2.a = ${e};\n${then("c.box2.a", true)}` },
    literal: { go: (e, then) => `c.box2 = Box { a = ${e} };\n${then("c.box2.a", true)}` },
    list: { go: (e, then) => `c.l2 = [${e}];\n${then("c.l2[0]", true)}` },
    map: { go: (e, then) => `c.m2 = [1: ${e}];\n${then("c.m2[1]", true)}` },
    added: { go: (e, then) => `c.l2.Add(${e});\n${then("c.l2[0]", true)}` },
    inserted: { go: (e, then) => `c.l2.Insert(0, ${e});\n${then("c.l2[0]", true)}` },
    put: { go: (e, then) => `c.l2 = [MAKE];\nc.l2[0] = ${e};\n${then("c.l2[0]", true)}` },
    keyed: { go: (e, then) => `c.m2[1] = ${e};\n${then("c.m2[1]", true)}` },
    maybe: { go: (e, then) => `c.o2 = ${e};\n${then("c.o2!", true)}` },
    single: { go: (e, then) => `s.b = ${e};\n${then("s.b", true)}` },
    whole: { go: (e, then) => `mut Box q = Box { a = ${e} };\nc.box2 = q;\n${then("c.box2.a", true)}` },
    kept: { go: (e, then) => `Keep(c, ${e});\n${then("c.b", true)}` },
    keptLater: { go: (e, then) => `Keeps(${e});\n${then("c.b", true)}` },
    is: { go: (e, then) => `T? t = ${e};\nif (t is T q)\n{\n${then("q", false)}\n}`, is: ["E_IS"] },
    each: { go: (e, then) => `foreach (var q in [${e}])\n{\n${then("q", false)}\n}` },
    out: { go: (e, then) => `if (c.m.TryGet(1, out var q))\n{\n${then("q", false)}\n}`, at: ["mapped"], says: ["itself"], is: ["TryGet"] },
    outField: { go: (e, then) => `if (c.m.TryGet(1, out c.b))\n{\n${then("c.b", true)}\n}`, at: ["mapped"], says: ["itself"] },
    filled: { go: (e, then) => `Fill(out var q);\n${then("q", true)}`, at: ["field"], says: ["itself"] },
    sent: { go: (e, then, tell) => `this.Send(Told { a = ${e} });\n${then("", false)}`, decls: tell => `event Told { T a; }\nevent(Told told) Heard(mut C c)\n{\n    ${tell("told.a")}\n}`, elsewhere: true, is: ["CALL_SEND", "TY_EVENT"] },
    spawned: { go: (e, then) => `Spawn(D { a = ${e} });\n${then("", false)}`, decls: tell => `component D { T a; }\nevent(Spawned) Made(D d)\n{\n    ${tell("d.a")}\n}`, elsewhere: true, is: ["CALL_SPAWN"] },
    loaded: { go: (e, then) => `Scene.Load(Room { a = ${e} });\n${then("", false)}`, decls: tell => `scene Room { T a; }\nevent(Spawned) Made(Room d)\n{\n    ${tell("d.a")}\n}`, elsewhere: true, is: ["CALL_LOAD"] },
    edited: { go: (e, then) => `T e0 = ${e};\nw.Edit<D>(this, t) { t.a = e0; }\n${then("w.Get<D>(this).a", false)}`, decls: () => "component D { T a; }", with: "D" },
    setWorld: { go: (e, then) => `w.Set<E>(this, E { a = ${e} });\n${then("w.Get<E>(this).a", false)}`, decls: () => "component E { T a; }", with: "E" },
    added2: { go: (e, then) => `this.Add(D { a = ${e} });\n${then("", false)}`, decls: tell => `component D { T a; }\nsystem Made(D d)\n{\n    ${tell("d.a")}\n}`, elsewhere: true, is: ["CALL_ADD"] },
    handed: { go: (e, then) => `Use(${e}, c, s);`, decls: (tell, then) => `void Use(T q, mut C c, mut One s)\n{\n${then("q", false)}\n}`, param: true },
    handedMut: { go: (e, then) => `mut var h = ${e};\nUse(h, c, s);`, decls: (tell, then) => `void Use(mut T q, mut C c, mut One s)\n{\n${then("q", true)}\n}`, param: true },
    returned: { go: (e, then) => `c.b = Give(c, s);\n${then("c.b", true)}`, decls: () => "T Give(C c, One s) { return PLACE; }", says: ["itself"], notLocal: true, is: ["S_RETURN"] },
    handedDeep: { go: (e, then) => `Use(${e}, c, s);`, decls: (tell, then, does) => `void Deep(mut C c, mut One s) { ${does} }\nvoid Use(T q, mut C c, mut One s)\n{\nDeep(c, s);\n${tell("q")}\n}`, param: true, first: true },
    handedBlock: { go: (e, then) => `Use(${e}) { DOES }`, decls: tell => `void Use(T q, Action run)\n{\nrun();\n${tell("q")}\n}`, first: true },
    beside: { go: (e, then) => `Use(${e}, Does(c, s));`, decls: tell => `int Does(mut C c, mut One s)\n{\nDOES\nreturn 1;\n}\nvoid Use(T q, int k)\n{\n${tell("q")}\n}`, first: true, param: true },
    besideMut: { go: (e, then) => `Use(PLACE, Does(c, s));`, decls: tell => `int Does(mut C c, mut One s)\n{\nDOES\nreturn 1;\n}\nvoid Use(mut T q, int k)\n{\n${tell("q")}\n}`, first: true, param: true, says: ["itself"], notMade: true },
    besideFirst: { go: (e, then) => `Use(Does(c, s), ${e});`, decls: tell => `int Does(mut C c, mut One s)\n{\nDOES\nreturn 1;\n}\nvoid Use(int k, T q)\n{\n${tell("q")}\n}`, first: true, param: true, after: true },
    handedLoop: { go: (e, then) => `Use(${e}, c, s);`, decls: (tell, then) => `void Use(T q, mut C c, mut One s)\n{\nfor (int i = 0; i < 2; i++)\n{\nif (i == 1)\n{\n${tell("q")}\nreturn;\n}\nDOES\n}\n}`, param: true, first: true },
    handedGiven: { go: (e, then) => `Use(${e});`, decls: (tell, then) => `void Use(T q) given (mut C c)\n{\n${then("q", false)}\n}`, param: true, notSingle: true },
    handedTwice: { go: (e, then) => `Use(${e}, c, s);`, decls: tell => `void Use(T q, mut C c, mut One s)\n{\nmut int k = 0;\nTwice()\n{\nif (k == 1)\n{\n${tell("q")}\n}\nelse\n{\nDOES\n}\nk++;\n}\n}`, param: true, first: true },
    handedPair: { go: () => "Pair(c.box, c.box);", at: ["inner"], says: ["itself"], decls: tell => `void Put(mut T x) { DOESX }\nvoid Low(T q, mut Box o)\n{\nPut(o.a);\n${tell("q")}\n}\nvoid Pair(mut Box x, mut Box y) { Low(x.a, y); }`, param: true, first: true },
    handedWorld: { go: (e, then) => `Use(${e}, this);`, at: ["field"], decls: tell => `void Far(Entity who) given (mut World w) { w.Edit<C>(who, t) { DOEST } }\nvoid Use(T q, Entity who)\n{\nFar(who);\n${tell("q")}\n}`, param: true, first: true },
    handedOne: { go: (e, then) => `Use(${e});`, at: ["single"], decls: tell => `void Far() given (mut One s) { DOES }\nvoid Use(T q)\n{\nFar();\n${tell("q")}\n}`, param: true, first: true },
    handedLater: { go: (e, then) => `Use(${e});\n${then("", false)}`, decls: tell => `async void Use(T q)\n{\nawait Wait.Ticks(1);\n${tell("q")}\n}`, elsewhere: true },
    handedBoth: { go: (e, then) => `mut var h = ${e};\nUse(h, PLACE);`, decls: tell => `void Use(mut T q, mut T x)\n{\nDOESX\n${tell("q")}\n}`, first: true, notMade: true },
    handedOn: { go: (e, then) => `Use(${e}, c, s);`, decls: (tell, then) => `void Rest(T q, mut C c, mut One s)\n{\n${then("q", false)}\n}\nvoid Use(T q, mut C c, mut One s) { Rest(q, c, s); }`, param: true },
    either: { go: (e, then) => `mut T q = MAKE;\nif (Flag() == 1) q = ${e};\n${then("q", true)}` },
    round: { go: (e, then) => `mut T q = MAKE;\nfor (int i = 0; i < 2; i++)\n{\nif (i == 1)\n{\n${then("q", true)}\n}\nq = ${e};\n}` },
    roundField: { go: (e, then) => `for (int i = 0; i < 2; i++)\n{\nif (i == 1)\n{\n${then("c.b", true)}\n}\nc.b = ${e};\n}` },
    roundBlock: { go: (e, then) => `mut int t0 = 0;\nTwice()\n{\nif (t0 == 1)\n{\n${then("c.b", true)}\n}\nc.b = ${e};\nt0++;\n}` },
    case: { go: (e, then) => `mut T q = MAKE;\nswitch (Flag())\n{\n    case 1: q = ${e}; break;\n    default: break;\n}\n${then("q", true)}` },
    early: { go: (e, then) => `mut T q = ${e};\nif (Flag() == 2) return;\nwhile (true)\n{\nif (Flag() == 1) break;\nq = MAKE;\n}\n${then("q", true)}` },
    twoOn: { go: (e, then) => `mut var h = ${e};\nmut var q = h;\n${then("q", true)}` },
    captured: { go: (e, then) => `mut T q = MAKE;\nOnce() { q = ${e}; }\n${then("q", true)}` },
    query: { go: (e, then) => `foreach (var row in all)\n{\n${then("row.c.a", false)}\n}`, at: ["field"], says: ["itself"], query: true, same: true, is: ["TY_QUERY"] },
};

// ---- One object that only a local has, and what gives it two names ----
//
// `go`: the lines, with `h0` the local; `a` and `b`: the names it has after them

const DUO = { // (Only what a program calls: a function that is there and keeps an object twice does so for all)
    Take: " mut void Take(T x, T y) { a = x; b = y; }", With: " Duo With(T y) { return Duo { a = a, b = y }; }", Duos: "\nDuo Duos(T x, T y) { return Duo { a = x, b = y }; }",
};
const PAIRS = {
    handed: { go: "mut Duo d0 = Duos(h0, h0);" },
    handedInto: { go: "mut Duo d0 = Duo { };\nInto(d0, h0, h0);", decls: "void Into(mut Duo d, T x, T y) { d.a = x; d.b = y; }" },
    handedOut: { go: "mut Duo d0 = Duo { };\nSplit(h0, h0, out d0);", decls: "void Split(T x, T y, out Duo d) { d = Duo { a = x, b = y }; }" },
    handedOn: { go: "mut Duo d0 = On(h0, h0);", decls: "Duo On(T x, T y) { return Duos(y, x); }" },
    handedOne: { go: "mut Duo d0 = On(h0);", decls: "Duo On(T x) { return Duos(x, x); }" },
    handedPart: { go: "mut Duo e0 = Duo { a = h0 };\nmut Duo d0 = Duos(e0.a, e0.a);" },
    handedCall: { go: "mut Duo d0 = Duos(Same(h0), h0);" },
    handedCall2: { go: "mut Duo d0 = Duos(h0, Same(h0));" },
    handedCalls: { go: "mut Duo d0 = Duos(Same(h0), Same(h0));" },
    handedDeep: { go: "mut Duo d0 = Duos(h0, Duos(h0, MAKE).a);" },
    handedChoice: { go: "mut Duo d0 = Duos(h0, Flag() == 1 ? h0 : MAKE);" },
    handedWorld: { go: "Keep2(c, h0, h0);", a: "c.a", b: "c.b", decls: "void Keep2(mut C c, T x, T y) { c.a = x; c.b = y; }" },
    handedLater: { go: "mut Duo d0 = await Late2(h0, h0);", waits: true, decls: "async Duo Late2(T x, T y) { await Wait.Ticks(1); return Duo { a = x, b = y }; }" },
    awaitedTwice: { go: "var t0 = Late(h0);\nmut Duo d0 = Duos(await t0, await t0);", waits: true },
    method: { go: "mut Duo d0 = Duo { };\nd0.Take(h0, h0);" },
    methodOf: { go: "mut Duo d0 = Duo { a = h0 }.With(h0);" },
    literal: { go: "mut Duo d0 = Duo { a = h0, b = h0 };" },
    lines: { go: "mut Duo d0 = Duo { };\nd0.a = h0;\nd0.b = h0;" },
    list: { go: "mut List<T> d0 = [h0, h0];", list: true },
    adds: { go: "mut List<T> d0 = [];\nd0.Add(h0);\nd0.Add(h0);", list: true },
    addsFor: { go: "mut List<T> d0 = [];\nfor (int i = 0; i < 2; i++) d0.Add(h0);", list: true },
    addsEach: { go: "mut List<T> d0 = [];\nforeach (int k in [1, 2]) d0.Add(h0);", list: true },
    addsBlock: { go: "mut List<T> d0 = [];\nTwice() { d0.Add(h0); }", list: true },
    select: { go: "mut List<T> d0 = [1, 2].Select<T>(u) { return h0; };", list: true },
    selectCall: { go: "mut List<T> d0 = [1, 2].Select<T>(u) { return Same(h0); };", list: true },
    map: { go: "mut Map<int, T> d0 = [0: h0, 1: h0];", list: true },
    twoSends: { go: "c.a = h0;\nthis.Send(Told { a = h0 });", a: "c.a", b: "c.b", decls: "event Told { T a; }\nevent(Told told) Heard(mut C c) { c.b = told.a; WRITES }", elsewhere: true },
};

// Those a game has one of, or that are no line of code
const ALONE = [
    { name: "an input's", is: ["TY_INPUT"], text: `input Hand { int[3] dials; }
component C { int[3] a; int[3] b; }
system Go(mut C c, Hand hand) { c.a = hand.dials; c.b = hand.dials; c.a[0] = 9; Debug.Log($"@ID 9 {c.b[0]}"); }`, expected: "9 9" },
    { name: "a prefab's, of a constant", text: `component C { List<int> a; List<int> b; }
const List<int> Stock = [1];
prefab Kit { C { a = Stock, b = Stock }; }
event(Spawned) Go(mut C c) { c.a.Add(1); Debug.Log($"@ID {c.a.count} {c.b.count}"); }`, spawn: "Kit", expected: "2 2" },
    { name: "what two fields start as", text: `component C { List<int> a = Stock; List<int> b = Stock; }
const List<int> Stock = [1];
event(Spawned) Go(mut C c) { c.a.Add(1); Debug.Log($"@ID {c.a.count} {c.b.count}"); }`, expected: "2 2" },
    { name: "a data row's", text: `data Item { string name; List<int> tags; }
data Item Wood { name = "Wood", tags = [1] }
component C { List<int> a; List<int> b; }
event(Spawned) Go(mut C c) { c.a = Item.Wood.tags; c.b = Item.Wood.tags; c.a.Add(1); Debug.Log($"@ID {c.a.count} {c.b.count}"); }`, expected: "2 2" },
];

// ---- One line that uses a place and gives it another object meanwhile ----
//
// `X` is worked out, then `Drop(c, s)`, which puts another object there, and then it's used: the first is, and the other has
// nothing of it. What the other says after is what it was made with

const LINES = {
    List: ["X.Add(Drop(c, s));", "X.Insert(0, Drop(c, s));", "X.Resize(Drop(c, s) + 6);", "X[Drop(c, s)] = 5;", "X[0] = Drop(c, s) + 8;", "X[0] += Drop(c, s) + 8;", "if (X.Remove(Drop(c, s) + 6)) { }", "X.RemoveAt(Drop(c, s) - 1);",
        "foreach (int k in X) if (k == 2) X.Add(Drop(c, s));", "Both(X, Drop(c, s));", "X.RemoveAll(u) { return Drop(c, s) > 0; };", "int k = X.Reduce(had, u) { return had + Drop(c, s); };", "int k = X.FindIndex(u) { return Drop(c, s) > 3; };", "int k = X.FindLastIndex(u) { return Drop(c, s) > 3; };",
        "int k = X.Count(u) { return Drop(c, s) > 0; };", "int k = X.Fold(0, had, u) { return had + Drop(c, s); };", "List<int> k = X.Where(u) { return Drop(c, s) > 0; };"],
    Slot: ["X.n = Drop(c, s) + 8;", "X.n += Drop(c, s);", "X.xs.Add(Drop(c, s));", "X.Gain(Drop(c, s));", "Reach(X, Drop(c, s));", "X.nest.k = Drop(c, s);"],
    Map: ["X[Drop(c, s)] = 5;", "X[5] = Drop(c, s) + 8;", "if (X.Remove(Drop(c, s) + 4)) { }"],
    Set: ["if (X.Add(Drop(c, s))) { }"],
    Array: ["X[Drop(c, s) - 1] = 9;", "X[0] = Drop(c, s);"],
    Slots: ["X[0].n = Drop(c, s) + 8;", "X[Drop(c, s) - 1].n += 4;", "X.Add(Slot { n = Drop(c, s) });", "X[0] = Slot { n = Drop(c, s) };", "X[0].xs.Add(Drop(c, s));"],
    Lists: ["X[0].Add(Drop(c, s));", "X[0][Drop(c, s) - 1] = 5;", "X.Add([Drop(c, s)]);"],
    Named: ["X[1].n = Drop(c, s) + 8;", "X[Drop(c, s)].n += 4;"],
};

// ---- The programs ----

const fits = (list, name) => !list || list.includes(name);
function program(id, { type, place, says, names, write, by }) {
    const t = TYPES[type], at = PLACES[place], say = SAYS[says], name = NAMES[names], [done, shows, after] = t.writes[write];
    if (!fits(say.at, place) || !fits(name.at, place) || !fits(name.says, says) || (by === "second" && name.first) || (by === "first" && at.read) || (name.notSingle && place === "single")) return null;
    if (at.handed && (say.waits || name.query || name.elsewhere)) return null; // (An async function's are its own)
    if (at.own && (name.param || name.notLocal || name.elsewhere || name.decls?.toString().includes("tell") && !name.first)) return null;
    const other = t.other && write === t.writes.length - 1, was = other && !name.same && !name.after ? t.other[3] : after, says2 = by === "second" ? `${was} ${after}` : `${after} ${was}`;
    if (say.inside && !/^X(\[[01]\]\.|\.xs\.Add)/.test(done)) return null;
    const p = at.at, on = (text, x) => text.replace(/\bX\b/g, x), log = (a, b) => `Debug.Log($"@${id} {${a}} {${b}}");`;
    const first = at.own && name.first || name.elsewhere || name.decls ? `${after}` : on(shows, p); // (Where the first name isn't seen it's told as it is)
    const tell = q => log(on(shows, p), on(shows, q)), far = q => log(first, on(shows, q));
    let could = true;
    const then = (q, able) => {
        if (by === "second" && !able) could = false;
        const did = on(done, by === "second" ? q : p);
        return name.elsewhere ? did : `${did}\n${tell(q)}`;
    };
    const does = on(done, p), put = text => text.replaceAll("DOESX", on(done, "x")).replaceAll("DOEST", on(done, "t.a")).replaceAll("DOES", does);
    const body = `${at.set}\n${name.go(say.of(p), then)}`, decls = [at.decls, say.decls, name.decls?.(far, then, does)].filter(Boolean).map(put).join("\n");
    if (!could) return null;
    const args = `c${/\bs\./.test(body) || /\bs\)/.test(body) ? ", s" : ""}${/\bw\./.test(body) ? ", w" : ""}`;
    if (at.handed) return finish(id, type, p, `${decls}\nvoid In(${at.read ? "" : "mut "}T x0, mut C c${args.includes("s") ? ", mut One s" : ""}${args.includes("w") ? ", mut World w" : ""})\n{\n${put(body)}\n}`,
        `event(Spawned) Go(mut C c, mut One s, mut World w${name.with ? ", with " + name.with : ""})\n{\nc.nums[7] = 77;\nc.a = MAKE;\nIn(${at.handed}, ${args});\n}`,
        { expected: says2, key: t.plain ? "Pack.xs" : "x0", spawn: name.with, of: { type, place, says, names, write: done, by }, same: name.same });
    return finish(id, type, p, decls, `${say.waits ? `async void Later() given (mut C c)\n{\n${put(body)}\n}\nevent(Spawned) Go(mut C c) { c.nums[7] = 77; Later(); }`
        : `event(Spawned) Go(mut C c, mut One s, mut World w${name.query ? ", query (C c) all" : ""}${name.with ? ", with " + name.with : ""})\n{\nc.nums[7] = 77;\n${put(body)}\n}`}`,
        { expected: says2, key: t.plain ? "Pack.xs" : say.inside ? (type === "Slot" ? "Slot.xs" : at.key + "[]") : at.key ?? "x0", spawn: name.with, of: { type, place, says, names, write: done, by }, same: name.same });
}

function line(id, type, place, text) {
    const t = TYPES[type], at = PLACES[place], X = what => what.replace(/\bX\b/g, at.at);
    return finish(id, type, at.at, "", `event(Spawned) Go(mut C c, mut One s)\n{\n${at.set}\n${X(text)}\nDebug.Log($"@${id} {${X(t.other[1])}}");\n}`,
        { expected: `${t.other[2]}`, key: at.key, of: { type, place, line: text }, line: true });
}

function pair(id, { type, names, write, by }) {
    const t = TYPES[type], two = PAIRS[names], [done, shows, after] = t.writes[write], other = t.other && write === t.writes.length - 1, on = (text, x) => text.replace(/\bX\b/g, x);
    const a = two.a ?? (two.list ? "d0[0]" : "d0.a"), b = two.b ?? (two.list ? "d0[1]" : "d0.b"), first = by === "first", told = other ? t.other[3] : after;
    const says = `${on(done, first ? a : b)}\nDebug.Log($"@${id} {${on(shows, a)}} {${on(shows, b)}}");`, body = `mut T h0 = MAKE;\n${two.go}\n${two.elsewhere ? "" : says}`;
    const own = two.decls?.replace("WRITES", says) ?? "", uses = name => new RegExp(`\\b${name}\\(`).test(two.go + own) ? DUO[name] : "", decls = `struct Duo { T a; T b;${uses("Take")}${uses("With")} }${uses("Duos")}\n${own}`;
    return finish(id, type, a, decls, two.waits ? `async void Later() given (mut C c)\n{\nc.nums[7] = 77;\n${body}\n}\nevent(Spawned) Go(mut C c) { Later(); }`
        : `event(Spawned) Go(mut C c)\n{\nc.nums[7] = 77;\n${body}\n}`, { expected: first ? `${after} ${told}` : `${told} ${after}`, key: "Duo.a", keys: ["Duo.b", "Go.d0[]", "Later.d0[]", "C.a", "C.b", "Pack.xs"], of: { pair: names, type, write: done, by } });
}

// Only what it says: the helpers, and then what those say
function finish(id, type, place, decls, code, { spawn, ...more }) {
    const t = TYPES[type], grid = type === "Grid", plain = grid || type === "Array"; // (Neither can be a `T?`, and no list has grids)
    let text = `${decls}\n${code}`;
    for (let had = ""; had !== text;) { had = text; for (const [h, helper] of Object.entries(HELPERS)) if (new RegExp(`\\b${h}\\(`).test(text) && !text.includes(helper)) text = helper + "\n" + text; }
    if (!/\bw\./.test(text)) text = text.replace(", mut World w", "");
    if (!/\bs[.,)]/.test(text.slice(text.indexOf("Go(")).replace("mut One s", ""))) text = text.replace("Go(mut C c, mut One s", "Go(mut C c");
    text = `enum Oops { No }\nstruct Nest { int k; }\nstruct Slot { int n; long l; float f; double d; Nest nest; List<int> xs; mut void Bump() { n++; } mut void Gain(int k) { n += k; } }\nstruct Pack { int n; List<int> xs; }\n${grid ? "" : "struct Box { T a; }"}\n`
        + `component C { T a; T b; T other; ${plain ? "" : "T? nothing; T? o; T? o2; "}${grid ? "" : "Box box; Box box2; List<T> l; List<T> l2; Map<int, T> m; Map<int, T> m2; "}Map<int, int> nums; }\nsingleton One { T a; T b; }\n` + text;
    text = text.replaceAll("MAKE", t.make).replaceAll("PLACE", place).replaceAll("OTHER", t.other?.[0]).replace(/\bT\b/g, t.type);
    text = text.replace(new RegExp(`\\b(Oops|Nest|Slot|Pack|Box|C|D|E|One|Go|Later|Holds|Has|Duo|Duos|Into|Split|On|Keep2|Late2|Trying|Fails|Use|Does|Give|Told|Heard|Made|Room|Stock|In|Deep|Rest|Far|Low|Pair|Put|Boxed|${Object.keys(HELPERS).join("|")})\\b`, "g"), `$1_${id}`);
    return { id, text, spawn: `C_${id}${spawn ? `, ${spawn}_${id}` : ""}`, ...more };
}

const programs = [], seen = new Set();
const add = of => {
    const key = JSON.stringify(of);
    if (seen.has(key)) return;
    seen.add(key);
    const p = program(programs.length + 1, of);
    if (p) programs.push(p);
};
const all = Object.keys;
// Each way to say one, beside each place it can be in, each name it can get, and each kind of object
for (const says of all(SAYS)) for (const names of all(NAMES)) add({ type: "List", place: NAMES[names].at?.[0] ?? SAYS[says].at?.[0] ?? "field", says, names, write: 0, by: "first" });
for (const says of all(SAYS)) for (const place of all(PLACES)) add({ type: PLACES[place].read ? "List" : "Slot", place, says, names: "field", write: 0, by: PLACES[place].read ? "second" : "first" });
for (const names of all(NAMES)) for (const place of all(PLACES)) for (const by of ["first", "second"]) add({ type: PLACES[place].read ? "List" : "Slot", place, says: "itself", names, write: 0, by });
for (const type of all(TYPES)) for (const says of all(SAYS)) add({ type, place: SAYS[says].at?.[0] ?? "field", says, names: "field", write: 0, by: "first" });
// Each way to write, beside each name it can be written by, or read by
for (const type of all(TYPES)) for (const names of all(NAMES)) for (let write = 0; write < TYPES[type].writes.length; write++) for (const by of ["first", "second"]) {
    if (type === "List" || type === "Slot" || write < 1) add({ type, place: NAMES[names].at?.[0] ?? "field", says: "itself", names, write, by });
}
for (const type of ["List", "Slot"]) for (const place of all(PLACES)) for (const names of ["handedBlock", "handedBoth"]) for (let write = 0; write < TYPES[type].writes.length; write++) if (type === "List" || !PLACES[place].read) add({ type, place, says: "itself", names, write, by: "first" });
for (const type of ["Slot", "Slots", "Lists", "Named"]) for (const names of all(NAMES)) for (let write = 0; write < TYPES[type].writes.length; write++) for (const by of ["first", "second"]) add({ type, place: "field", says: "copied", names, write, by });
for (const type of all(TYPES)) for (const place of all(PLACES)) for (let write = 0; write < TYPES[type].writes.length; write++) if (type === "List" || !PLACES[place].read) add({ type, place, says: "itself", names: "field", write, by: "second" });

for (const type of all(LINES)) for (const place of all(PLACES)) for (const text of LINES[type]) if (PLACES[place].key && !PLACES[place].read && !(place === "maybe")) programs.push(line(programs.length + 1, type, place, text));
for (const type of all(TYPES)) for (const names of all(PAIRS)) for (let write = 0; write < TYPES[type].writes.length; write++) for (const by of ["first", "second"]) programs.push(pair(programs.length + 1, { type, names, write, by }));
for (const one of ALONE) {
    const id = programs.length + 1;
    programs.push({ id, text: one.text.replace("@ID", "@" + id), expected: one.expected, spawn: one.spawn ?? "C", of: { alone: one.name }, alone: true });
}

// ---- Whether that is all there is ----

const made = new Set([...all(TYPES).flatMap(t => [...TYPES[t].is ?? [], ...TYPES[t].writes.flatMap(w => w.slice(3))]), ...[PLACES, SAYS, NAMES, ALONE].flatMap(l => Object.values(l).flatMap(x => x.is ?? []))]);
const short = { "map method": "map.", "grid method": "grid." };
let failed = false;
const fail = text => { console.log(text); failed = true; };
for (const [of, names] of Object.entries(compilers)) {
    if (names.length < 1) fail(`the compiler's source says no ${of}: it's written another way now`);
    for (const name of names) {
        const is = made.has(name) || made.has((short[of] ?? "") + name), not = none[of]?.[name];
        if (!is && !not) fail(`${of} ${name}: nothing here makes one. Add a way to give an object a second name by it, or say in \`none\` why there is no object in it`);
        if (is && not) fail(`${of} ${name}: a program has one, and \`none\` says there is no object in it`);
    }
}

// ---- What the proof says of each ----

const sanitized = process.argv.includes("--sanitized"); // (Its own memory is far more than the program's, so it's told the limit)
const env = !sanitized ? process.env : { ...process.env, ...Object.fromEntries(["ASAN_OPTIONS", "TSAN_OPTIONS"].map(n => [n, [process.env[n], "hard_rss_limit_mb=1000"].filter(Boolean).join(":")])) };
const limited = (program, args) => (option("under") ? [option("under"), ["1000", "20", program, ...args]]
    : process.platform === "win32" || sanitized ? [program, args] : ["sh", ["-c", 'ulimit -v 1000000; exec "$@"', "sh", program, ...args]]);
const setup = list => `scene Main { }\nevent(EarlySpawned) Setup(with Main)\n{\n${list.map(p => `    Spawn(${p.spawn});`).join("\n")}\n}\n`;
const plains = list => `// plain values: ${list.map(p => "Pack_" + p.id).join(",")}\n`;
const prove = list => new Promise(done => {
    const at = join(work, "k" + list[0].id), json = join(at, "sharing.json"), file = join(at, "game.purr");
    mkdirSync(at, { recursive: true });
    rmSync(json, { force: true });
    writeFileSync(file, setup(list) + list.map(p => p.text).join("\n") + "\n" + plains(list));
    const run = spawn(...limited(purrc, [file, "-o", at, "--sharing", json]), { windowsHide: true, timeout: 20000, env });
    let said = "";
    for (const stream of [run.stdout, run.stderr]) stream.setEncoding("utf8").on("data", text => { said += text; });
    run.on("error", e => done({ failed: String(e) }));
    run.on("close", (code, killed) => {
        // (Over 20 seconds or 1000 MB: said, and nothing more is tried. The next ones may well do the same)
        if (killed || code === 125 || code === 124) { console.log(`purrc went over ${code === 124 ? "1000 MB" : "20 seconds"} in ${file}`); process.exit(1); }
        done(code === 0 && existsSync(json) ? { found: JSON.parse(readFileSync(json, "utf8")) } : { failed: said, file });
    });
});
mkdirSync(work, { recursive: true });
const refused = [], good = [];
async function settle(list) { // All at once, and by halves where one is refused
    const r = await prove(list);
    if (r.failed) {
        if (list.length === 1) { refused.push({ p: list[0], why: /error: (.*)/.exec(r.failed)?.[1] ?? r.failed.slice(0, 200) }); return; }
        // (The errors say which: each has its number on its names' line)
        const text = readFileSync(r.file, "utf8").split("\n"), bad = new Set();
        for (const m of r.failed.matchAll(/game\.purr:(\d+):\d+: error/g)) { let n = +m[1] - 1; while (n < text.length && !/_(\d+)\b/.test(text[n])) n--; const id = /_(\d+)\b/.exec(text[n] ?? "")?.[1]; if (id) bad.add(+id); }
        const [no, yes] = [list.filter(p => bad.has(p.id)), list.filter(p => !bad.has(p.id))];
        if (!no.length || !yes.length) { const half = list.length >> 1; await settle(list.slice(0, half)); await settle(list.slice(half)); return; }
        for (const p of no) await settle([p]);
        await settle(yes);
        return;
    }
    if (r.found.missed) fail(`${r.found.missed} expressions no code of the proof's went to, in one of ${list[0].id} to ${list.at(-1).id}`);
    const kept = new Set();
    for (const q of [...r.found.places, ...r.found.locals, ...r.found.params, ...r.found.fixed]) if (q.twice) kept.add(/_(\d+)$/.exec(q.of)?.[1] + " " + `${q.of.replace(/_\d+$/, "")}.${q.name.replace(/_\d+$/, "")}${q.path}`), kept.add(/_(\d+)$/.exec(q.of)?.[1] + " " + q.name);
    // (A program that stands alone has its names as they are. The place it names is what counts, not whatever else. In a line
    // it's the object there that is changed: the list, the element in it, or what that has)
    for (const p of list) { p.twice = p.alone ? kept.size > 0 : [p.key, ...p.keys ?? [], ...(p.line ? [p.key + "[]", "Slot.xs", "Slot.nest"] : [])].some(k => kept.has(p.id + " " + k)); good.push(p); }
}
const groups = [];
const chosen = only ? programs.filter(p => p.id === +only) : programs;
const together = (list, go) => {
    const many = list.filter(p => !p.alone);
    for (let i = 0; i < many.length; i += 100) go(many.slice(i, i + 100));
    for (const p of list) if (p.alone) go([p]);
};
together(chosen, list => groups.push(list));
await Promise.all([0, 1].map(async () => { while (groups.length) await settle(groups.shift()); }));

const say = p => `${p.id}: ${Object.values(p.of).join(" / ")}`;
const wrong = good.filter(p => !p.twice && !p.same); // (`same`: two names of the component, and none of what is in it)
for (const p of wrong.slice(0, 30)) fail(`nothing is kept twice in ${say(p)}`);
if (wrong.length) console.log(`${wrong.length} wrong; the first:\n${wrong[0].text}`);
console.log(`${programs.length} programs: ${good.length} go through, ${refused.length} are refused, ${wrong.length} wrong`);
const why = {};
for (const { p, why: w } of refused) (why[w.replace(/_\d+/g, "").replace(/'[^']*'/g, "'_'")] ??= []).push(p);
for (const [w, list] of Object.entries(why).sort((a, b) => b[1].length - a[1].length)) console.log(`  ${list.length} ${w} (${say(list[0])})`);
for (const type of all(LINES)) for (const text of LINES[type]) if (!only && !good.some(p => p.of.type === type && p.of.line === text)) fail(`the line \`${text}\` of a ${type} doesn't compile`);
for (const [part, names] of [["type", TYPES], ["place", PLACES], ["says", SAYS], ["names", NAMES], ["pair", PAIRS]]) for (const n of all(names)) if (!only && !good.some(p => p.of[part] === n)) fail(`no program with the ${part} '${n}' compiles`);
for (const { p } of refused) if (p.alone) fail(`${say(p)} doesn't compile`);
if (option("games")) writeFileSync(option("games"), JSON.stringify(good.map(p => ({ id: p.id, of: say(p), text: p.text, spawn: p.spawn, alone: !!p.alone, expected: p.expected, twice: p.twice }))));
process.exit(failed ? 1 : 0);
