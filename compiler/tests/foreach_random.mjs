// Random loops over lists, whose bodies change those lists, the ones beside them and what has them, each in many ways: a
// place, a method, a property, a function handed one or two of them, World.Edit. A foreach finds a list's items once where
// its body leaves the list as it is (foreach_stays, compiler/src/codegen.c), and asks for each otherwise. Every function is
// written twice: with foreach, and with a for that asks for the count and the item each round, which both have to end alike.
//
//   node compiler/tests/foreach_random.mjs <game.purr> <seed> [<functions>]
//   node compiler/tests/foreach_random.mjs --once <purrc> <game.purr> <folder>     that it's done for most that can be
import { spawnSync } from "node:child_process";
import { mkdirSync, readdirSync, readFileSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";

if (process.argv[2] === "--once") {
    const [, , , purrc, game, folder] = process.argv;
    mkdirSync(folder, { recursive: true });
    const said = spawnSync(purrc, [game, "-o", folder, "--name", "game"], { encoding: "utf8" });
    if (said.status !== 0) throw Error(said.stdout + said.stderr);
    const code = readdirSync(folder).filter(f => /^game.*\.c$/.test(f)).map(f => readFileSync(join(folder, f), "utf8")).join("");
    const loops = readFileSync(game, "utf8").split("foreach (").length - 1, once = (code.match(/^ *for \(; \w+ < \(int32_t\)\w+\.count;/gm) ?? []).length;
    console.log(`${once} of ${loops} loops find their list once`);
    if (once < loops * 0.35 || once > loops * 0.9) throw Error("so few are left alone, or so many, that something's wrong");
    process.exit(0);
}
const [, , out, seedText, countText] = process.argv, seed = Number(seedText), COUNT = Number(countText ?? 24);
if (!out || !(seed > 0)) throw Error("needs the file to write and a seed: see the top of this file");

let state, names, asks;
const rnd = n => { state ^= state << 13; state >>>= 0; state ^= state >>> 17; state ^= state << 5; state >>>= 0; return state % n; };
const pick = list => list[rnd(list.length)];

// Places of lists of numbers and of rows, and of what has one of each
const NUMBERS = ["bag.items", "bag.more", "bag.box.items", "bag.three[1].items", "bag.three[bag.at & 1].items", "bag.boxes[0].items", "bag.boxes[bag.at & 1].items", "said.items", "said.box.items", "mine", "own.items"];
const ROWS = ["bag.rows", "bag.box.rows", "bag.three[1].rows", "bag.boxes[0].rows", "bag.boxes[bag.at & 1].rows", "said.box.rows", "own.rows"];
const BOXES = ["bag.box", "bag.three[1]", "bag.three[bag.at & 1]", "bag.boxes[0]", "bag.boxes[bag.at & 1]", "said.box", "own"], NAMED = ["bag.box", "said.box", "own"];

function value(has, depth = 0) {
    const n = has.length ? pick(has) : "3";
    switch (rnd(depth > 1 ? 5 : 12)) {
    case 0: return String(rnd(9));
    case 1: case 2: return n;
    case 3: return "bag.total";
    case 4: return `${pick(NUMBERS)}.count`;
    case 5: return `(${value(has, depth + 1)} + ${value(has, depth + 1)} & 255)`;
    case 6: return `Mixed(${value(has, depth + 1)}, ${value(has, depth + 1)}) % 97`;
    case 7: return `SumOf(${pick(NUMBERS)}) % 91`;
    case 8: return `(${n} > 3 ? ${value(has, depth + 1)} : ${value(has, depth + 1)})`;
    case 9: return `${pick(BOXES)}.Sum() % 89`;
    case 10: return `SumRows(${pick(ROWS)}) % 83`;
    default: return `${pick(BOXES)}.n % 79`;
    }
}
// A line that changes a list, or what has one
function change(has) {
    const v = value(has), l = pick(NUMBERS), w = pick(ROWS), b = pick(BOXES), m = pick(NAMED);
    return pick([`${l}.Add(${v});`, `${l}.Add(${v});`, `if (${l}.count > 1) ${l}.RemoveAt(${rnd(2)});`, `if (${l}.count > 0) ${l}[0] = ${v};`, `${l}.Clear();`, `${l} = [${v}, 2, 5];`,
        `${l}.Sort(a, b) { return a < b; }`, `mine = ${l};`, `${w}.Add(Row { a = ${v}, b = ${rnd(9)} });`, `if (${w}.count > 0) ${w}[0].a += ${v};`, `if (${w}.count > 0) t += SetRow(${w}[${w}.count - 1], ${v});`,
        `${b} = Box { items = [1, ${v}], rows = [Row { a = 4 }] };`, `bag.boxes.Insert(0, Box { items = [7, ${v}], rows = [Row { a = 2 }] });`, `bag.at++;`, `bag.next = ${v};`, `bag.next++;`,
        `${m}.Push(${v});`, `t += ${m}.Swell() & 255;`, `t += ${m}.Into(${rnd(2) ? m : b});`, `t += Put(bag, ${v});`, `t += PutBox(${b}, ${v});`, `t += PutList(${l}, ${v});`, `t += SetLast(${l}, ${v});`,
        `t += Cut(${l});`, `world.Edit<Other>(bag.other, it) { it.items.Add(${v}); }`]);
}
// ...and one that leaves every list a loop can be over as it is
function calm(has) {
    const v = value(has);
    return pick([`t = t * 5 + ${v};`, `t ^= ${v};`, `bag.total = (bag.total + ${v}) & 1023;`, `said.seen ^= ${v};`, `beside.Add(${v} & 127);`, `own.n += ${v};`, `bag.box.n += 1;`, `if (beside.count > 40) beside.Clear();`, `if (t % 7 == 3) continue;`]);
}
const line = (has, wild) => wild && rnd(5) < 2 ? `if (left > 0) { left--; ${change(has)} }` : calm(has);
function body(depth, has, wild) {
    let text = "";
    for (let n = 1 + rnd(3); n > 0; n--) {
        const r = rnd(10), i = "i" + names++;
        if (r < 2 && depth < 3) text += loop(depth + 1, has, wild);
        else if (r < 4) text += ` if (${value(has)} % 3 == ${rnd(3)}) {${body(depth + 1, has, wild)} }`;
        else if (r < 5) text += ` switch (${value(has)} % 3) { case 0: ${line(has, wild)} break; case 1: ${line(has, wild)} break; default: t++; break; }`;
        else if (r < 6 && depth < 3) text += ` for (mut int ${i} = 0; ${i} < 2; ${i}++) { ${line(has, wild)} }`;
        else text += " " + line(has, wild);
    }
    return text;
}
function loop(depth, has, wild) {
    const x = "x" + names++, rows = rnd(3) === 0, own = !rows && rnd(12) === 0, list = pick(rows ? ROWS : NUMBERS);
    const inner = ` t += ${x}${rows ? ".a" : ""};${body(depth, [...has, ...(rows ? [`${x}.a`, `${x}.b`] : [x])], wild)}`; // (purrc warns of a name that nothing reads)
    if (!asks) return ` foreach (var ${x} in ${own ? `Same(${list})` : list}) {${inner} }`;
    const at = list.replace("bag.at & 1", `k${x}`), from = own ? `o${x}` : at;
    return ` { ${at === list ? "" : `var k${x} = bag.at & 1; `}${own ? `var o${x} = Same(${at}); ` : ""}for (mut int n${x} = 0; n${x} < Count${rows ? "Rows" : ""}(${from}); n${x}++) { var ${x} = ${rows ? "RowOf" : "ItemOf"}(${from}, n${x});${inner} } }`;
}
function routine(f, twice) {
    state = (seed * 2654435761 + f * 40503) >>> 0 || 1;
    for (let i = 0; i < 4; i++) rnd(2);
    names = 0;
    asks = twice;
    const wild = rnd(3) > 0, last = rnd(9);
    return `int ${twice ? "G" : "F"}${f}(mut Bag bag, mut Said said, mut World world)
{
    mut int t = ${f};
    mut int left = 12;
    mut List<int> mine = [3, ${last}, 8];
    mut List<int> beside = [];
    mut Box own = Box { items = [1, 2, ${last}], rows = [Row { a = 1 }, Row { b = 2 }] };
   ${loop(0, [], wild)}
   ${loop(0, [], wild)}
   ${loop(0, [], wild)}
    left--;
    return t * 31 + left + SumOf(mine) + SumOf(beside) * 3 + own.Sum() * 7 + own.Tally();
}
`;
}

const all = Array.from({ length: COUNT }, (_, f) => f);
mkdirSync(dirname(out), { recursive: true });
writeFileSync(out, `// Seed ${seed} (compiler/tests/foreach_random.mjs)
scene Main { }

struct Row { int a; float3 at; int b; }

struct Box
{
    List<int> items;
    List<Row> rows;
    int n;

    mut void Push(int v) { items.Add(v); rows.Add(Row { a = v }); }
    mut int Swell() { mut int t = 0; foreach (var x in items) { t += x; if (items.count < 9) Push(x + 1); } return t; }
    mut int Tally() { mut int t = 0; foreach (var x in items) { t += x; n += x; } foreach (var y in rows) { t += y.a; n ^= y.b; } return t; }
    mut int Into(mut Box other) { mut int t = 0; foreach (var x in items) { t += x; if (other.items.count < 9) other.items.Add(x); } return t; }
    int Sum() { mut int t = n; foreach (var x in items) t += x; foreach (var y in rows) t += y.a * 3; return t; }
}

component Bag
{
    List<int> items;
    List<int> more;
    List<Row> rows;
    Box box;
    Box[3] three;
    List<Box> boxes;
    int total;
    int at;
    Entity<Other> other;
    int next { get { return total; } set { total = value; items.Add(value); box.items.Add(value); } }
}

component Other { List<int> items; }

singleton Said { int seen; List<int> items; Box box; int ran; int wrong; int first; }

int Count(List<int> l) { return l.count; }
int CountRows(List<Row> l) { return l.count; }
int ItemOf(List<int> l, int i) { return l[i]; }
Row RowOf(List<Row> l, int i) { return l[i]; }
List<int> Same(List<int> l) { return l; }
int Mixed(int a, int b) { return a * 3 ^ b; }
int SumOf(List<int> l) { mut int t = 0; for (mut int i = 0; i < l.count; i++) t = t * 3 + l[i]; return t; }
int SumRows(List<Row> l) { mut int t = 0; for (mut int i = 0; i < l.count; i++) t = t * 3 + l[i].a + l[i].b; return t; }
int Put(mut Bag b, int v) { b.items.Add(v); return v & 3; }
int PutBox(mut Box b, int v) { b.items.Add(v); b.rows.Add(Row { a = v }); return v & 3; }
int PutList(mut List<int> l, int v) { if (l.count < 30) l.Add(v); return v & 7; }
int SetLast(mut List<int> l, int v) { if (l.count > 0) l[l.count - 1] = v; return v & 7; }
int SetRow(mut Row w, int v) { w.a = v; w.b += v; return v & 7; }
int Cut(mut List<int> l) { if (l.count > 1) l.RemoveAt(0); return l.count; }

// Two places a caller hands over, which may be one, or one in the other
int Two(mut List<int> a, mut List<int> b, int v) { mut int t = 0; foreach (var x in a) { t += x; if (b.count < 30) b.Add(v); } return t; }
int TwoAsked(mut List<int> a, mut List<int> b, int v) { mut int t = 0; for (mut int i = 0; i < Count(a); i++) { t += ItemOf(a, i); if (b.count < 30) b.Add(v); } return t; }
int In(mut Box a, mut List<int> l, int v) { mut int t = 0; foreach (var x in l) { t += x; if (a.items.count < 30) a.items.Add(v); } return t; }
int InAsked(mut Box a, mut List<int> l, int v) { mut int t = 0; for (mut int i = 0; i < Count(l); i++) { t += ItemOf(l, i); if (a.items.count < 30) a.items.Add(v); } return t; }

${all.map(f => routine(f, false) + routine(f, true)).join("")}
void Start(mut Bag bag, mut Said said)
{
    bag.items = [1, 2, 3, 4];
    bag.more = [5, 6];
    bag.rows = [Row { a = 1 }, Row { a = 2, b = 7 }];
    bag.box = Box { items = [9, 8, 7], rows = [Row { a = 3 }] };
    bag.three[0] = Box { items = [2] };
    bag.three[1] = Box { items = [4, 4, 1], rows = [Row { b = 3 }] };
    bag.boxes = [Box { items = [6, 1], rows = [Row { a = 8 }] }, Box { items = [5, 5, 5], rows = [Row { a = 1 }] }];
    bag.total = 1;
    bag.at = 0;
    said.items = [3, 1, 2];
    said.box = Box { items = [1, 9], rows = [Row { a = 6 }] };
    said.seen = 0;
}

int All(Bag bag, Said said)
{
    mut int h = bag.total + bag.at + said.seen;
    h = h * 7 + SumOf(bag.items);
    h = h * 7 + SumOf(bag.more);
    h = h * 7 + SumRows(bag.rows);
    h = h * 7 + bag.box.Sum();
    for (mut int i = 0; i < 3; i++) h = h * 7 + bag.three[i].Sum();
    for (mut int i = 0; i < bag.boxes.count; i++) h = h * 7 + bag.boxes[i].Sum();
    return h * 7 + SumOf(said.items) + said.box.Sum();
}

void Ended(mut Said said, int which, int one, int other)
{
    said.ran++;
    if (one == other) return;
    if (said.wrong == 0) said.first = which;
    said.wrong++;
}

event(EarlySpawned) Setup(with Main) { Spawn(Bag { other = Spawn(Other { }) }); }

system Go(mut Bag bag, mut Said said, mut World world)
{
    mut int a = 0;
    mut int b = 0;
${all.map(f => `    Start(bag, said);\n    a = F${f}(bag, said, world) * 31 + All(bag, said);\n    Start(bag, said);\n    b = G${f}(bag, said, world) * 31 + All(bag, said);\n    Ended(said, ${f}, a, b);\n`).join("")}
${["Two(bag.items, bag.items, 4)", "Two(bag.items, bag.more, 4)", "Two(bag.box.items, bag.box.items, 3)", "In(bag.box, bag.box.items, 2)", "In(bag.box, bag.items, 2)", "In(bag.three[1], bag.three[1].items, 5)"]
        .map((c, i) => `    Start(bag, said);\n    a = ${c} * 31 + All(bag, said);\n    Start(bag, said);\n    b = ${c.replace("(", "Asked(")} * 31 + All(bag, said);\n    Ended(said, ${1000 + i}, a, b);\n`).join("")}}
`);
