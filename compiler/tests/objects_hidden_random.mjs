// A game of random programs that make objects wherever an expression can stand, each with calls in between that make objects
// only a hidden entity has: Dig(dens, n) gives `n`, and makes as many of those as the test says. Two matches that differ in
// how many are the same to a player who may not see that entity (e2e/objects_hidden_places_test.c), so nothing an object
// says of itself may come of what ran before it.
//
//   node compiler/tests/objects_hidden_random.mjs <game.purr> <seed>
import { mkdirSync, writeFileSync } from "node:fs";
import { dirname } from "node:path";

const [, , out, seedText] = process.argv, first = Number(seedText);
if (!out || !(first > 0)) throw Error("needs the file to write and a seed: see the top of this file");
const PROGRAMS = 40;

function program(seed, index) {
    let state = seed * 2654435761 >>> 0 || 1, names = 0;
    const rnd = n => { state ^= state << 13; state >>>= 0; state ^= state >>> 17; state ^= state << 5; state >>>= 0; return state % n; };
    const pick = list => list[rnd(list.length)], pickOf = list => pick(list)();
    // What's in reach by name: locals of the program, by their type
    let vars = [];
    const local = t => { const all = vars.filter(v => v.t === t); return all.length ? pick(all).id : null; };
    const inBlock = write => { const were = vars; vars = [...vars]; const text = write(); vars = were; return text; };
    const n = () => String(rnd(9)), dig = () => `Dig(dens, ${n()})`;
    const text = d => pickOf([() => `"t${rnd(9)}"`, () => `$"n{${int(d + 1)}}"`, () => `${item(d + 1)}.name`]);

    function int(d = 0) {
        if (d > 3) return rnd(3) ? n() : dig();
        return pickOf([
            n, dig, dig, dig,
            () => "open.n % 7",
            () => `(${int(d + 1)} + ${int(d + 1)})`,
            () => `(${yes(d + 1)} ? ${int(d + 1)} : ${int(d + 1)})`,
            () => `${item(d + 1)}.hp`,
            () => `${box(d + 1)}.of`,
            () => `Total(${list(d + 1)})`,
            () => "open.sum.Last",
            () => `((${int(d + 1)} % 3) switch { 0 => ${int(d + 1)}, 1 => ${int(d + 1)}, _ => ${int(d + 1)} })`,
        ]);
    }
    function yes(d = 0) {
        if (d > 3) return rnd(2) ? "Dig(dens, 1) == 1" : "open.n % 2 == 0";
        return pickOf([
            () => "Dig(dens, 1) == 1", () => "Dig(dens, 0) == 1",
            () => "open.n % 2 == 0", () => "open.maybe != null",
            () => `${int(d + 1)} < ${int(d + 1)}`,
            () => `(${yes(d + 1)} && ${yes(d + 1)})`,
            () => `(${yes(d + 1)} || ${yes(d + 1)})`,
            () => `!(${yes(d + 1)})`,
            () => `Same(${item(d + 1)}, ${item(d + 1)})`,
        ]);
    }
    const made = d => {
        const said = [`hp = ${int(d + 1)}`];
        if (rnd(2)) said.push(`name = ${text(d + 1)}`);
        if (!rnd(3)) said.push(`log = [${Array.from({ length: rnd(3) }, () => int(d + 2)).join(", ")}]`);
        return `Item { ${said.join(", ")} }`;
    };
    function item(d = 0) {
        if (d > 3) return rnd(2) ? `Item { hp = ${n()} }` : "open.item";
        return pickOf([
            () => made(d), () => made(d), () => made(d),
            () => local("Item") ?? "open.item", () => "open.item", () => `open.pair[${rnd(2)}]`,
            () => `Fresh(${int(d + 1)}, ${text(d + 1)})`,
            () => `Late(dens, ${int(d + 1)})`,
            () => `Past(dens, ${item(d + 1)})`,
            () => `(${yes(d + 1)} ? ${item(d + 1)} : ${item(d + 1)})`,
            () => `(open.maybe ?? ${item(d + 1)})`,
            () => `(Maybe(${yes(d + 1)}, ${item(d + 1)}) ?? ${item(d + 1)})`,
            () => `Maybe(${yes(d + 1)}, ${item(d + 1)})!`,
            () => `(${box(d + 1)}.item ?? ${item(d + 1)})`,
            () => `First(${list(d + 1)}, ${item(d + 1)})`,
            () => { const id = `t${names++}`; return `(open.by.TryGet(${int(d + 1)}, out var ${id}) ? ${id} : ${item(d + 1)})`; },
            () => "open.sum.Fresh",
            () => `((${int(d + 1)} % 2) switch { 0 => ${item(d + 1)}, _ => ${item(d + 1)} })`,
        ]);
    }
    function box(d = 0) {
        if (d > 3) return rnd(2) ? "Box { }" : "open.box";
        return pickOf([
            () => "Box { }", () => `Box { of = ${int(d + 1)} }`, () => `Box { of = ${int(d + 1)}, item = ${item(d + 1)} }`,
            () => local("Box") ?? "open.box", () => "open.box",
            () => `Boxed(${item(d + 1)})`,
            () => `(${yes(d + 1)} ? ${box(d + 1)} : ${box(d + 1)})`,
        ]);
    }
    function sum(d = 0) {
        if (d > 2) return `Sum { of = ${n()} }`;
        return pickOf([
            () => `Sum { of = ${int(d + 1)} }`, () => `Sum { of = ${int(d + 1)}, item = ${item(d + 1)} }`,
            () => "open.sum", () => `(${sum(d + 1)} + ${sum(d + 1)})`,
        ]);
    }
    function list(d = 0) {
        if (d > 3) return rnd(2) ? "open.items" : `[Item { hp = ${n()} }]`;
        return pickOf([
            () => `[${Array.from({ length: 1 + rnd(3) }, () => item(d + 1)).join(", ")}]`,
            () => `[${Array.from({ length: 1 + rnd(3) }, () => item(d + 1)).join(", ")}]`,
            () => "open.items", () => local("List<Item>") ?? "open.items",
            () => `Both(${item(d + 1)}, ${item(d + 1)})`,
        ]);
    }

    const pad = depth => "    ".repeat(depth + 1);
    const block = (depth, most = 2) => inBlock(() => `{\n${lines(depth + 1, 1 + rnd(most))}${pad(depth)}}`);
    function lines(depth, count) {
        let text = "";
        for (let i = 0; i < count; i++) text += `${pad(depth)}${line(depth)}\n`;
        return text;
    }
    // A local's declaration, once its value is written: nothing in that names it. And a read of it, as nothing else may
    const READS = { Item: "hp", Box: "of", "List<Item>": "count" };
    const declare = (t, value) => { const id = `v${names++}`; vars.push({ id, t }); return `mut ${t} ${id} = ${value}; open.n += ${id}.${READS[t]} % 5;`; };
    function line(depth) {
        const simple = [
            () => `open.item = ${item()};`, () => `open.item = ${item()};`,
            () => `open.item.hp = ${int()};`,
            () => `open.item.log.Add(${int()});`,
            () => `open.box = ${box()};`, () => `open.box.item = ${item()};`,
            () => `open.maybe = ${rnd(3) ? item() : "null"};`,
            () => `open.pair[${rnd(2)}] = ${item()};`,
            () => `open.items = ${list()};`, () => `open.items.Add(${item()});`, () => `open.items.Insert(0, ${item()});`,
            () => `open.items.Resize(${1 + rnd(3)} + Dig(dens, ${rnd(2)}));`,
            () => `open.boxes.Add(${box()});`, () => `open.boxes.Resize(${1 + rnd(2)} + Dig(dens, ${rnd(2)}));`,
            () => `open.by[${int(2)}] = ${item()};`, () => `open.by[${10 + rnd(9)} + ${dig()}].hp = ${int()};`,
            () => `open.sum = ${sum()};`, () => `open.sum += ${sum(1)};`,
            () => `open.sum.Last = ${int()};`, () => `open.sum.Last += ${int()};`,
            () => `open.n += ${int()};`,
            () => declare("Item", item()), () => declare("Box", box()), () => declare("List<Item>", list()),
            () => `Keep(open, ${item()}, ${int()});`,
            () => `open.items.Sort(a, b) { return Fresh(a.hp, "sorted").hp < Fresh(b.hp, "sorted").hp; }`,
            () => `this.Send(Ping { n = ${int()}, item = ${item()} });`, () => `this.Send(Ping { n = ${int()} });`,
            () => `Spawn(Seen { n = ${int()}, item = ${item()} });`, () => `Spawn(Seen { n = ${int()} });`, () => "Spawn(Seen);",
            () => `Spawn(Case, Seen { n = ${int()} });`, () => `Spawn(Case, Seen { item = ${item()} });`, () => "Spawn(Case);",
            () => { const id = `p${names++}`; return `Prefab ${id} = ${yes(2)} ? Case : Crate;\n${pad(depth)}Spawn(${id}, Seen { n = ${int()} });`; },
            () => `Later(open, ${item()}, ${int()});`,
        ];
        if (depth > 2) return pickOf(simple);
        return pickOf([
            ...simple,
            () => `if (${yes()}) ${block(depth)}`, () => `if (${yes()}) ${block(depth)} else ${block(depth)}`,
            () => { const i = `i${names++}`; return `for (int ${i} = 0; ${i} < ${1 + rnd(2)} + Dig(dens, ${rnd(2)}); ${i}++) ${block(depth)}`; },
            () => { const i = `i${names++}`; return `for (int ${i} = 0; ${i} < 2 && Total(${list(1)}) >= 0; ${i} += Dig(dens, 1)) ${block(depth)}`; },
            () => {
                const i = `i${names++}`, body = inBlock(() => lines(depth + 1, 1 + rnd(2)));
                return `mut int ${i} = 0;\n${pad(depth)}while (On(${i}, open, ${item(1)}))\n${pad(depth)}{\n${pad(depth + 1)}${i} += 1;\n${body}${pad(depth)}}`;
            },
            () => {
                const one = `x${names++}`, of = list(1);
                return `foreach (var ${one} in ${of.startsWith("open") ? `Both(${item(1)}, open.item)` : of}) ${inBlock(() => { vars.push({ id: one, t: "Item" }); return block(depth); })}`;
            },
            () => `switch (${int(1)} % 3)\n${pad(depth)}{\n${pad(depth + 1)}case 0:\n${inBlock(() => lines(depth + 2, 1))}${pad(depth + 2)}break;\n${pad(depth + 1)}default:\n${inBlock(() => lines(depth + 2, 1))}${pad(depth + 2)}break;\n${pad(depth)}}`,
        ]);
    }
    const body = lines(0, 3 + rnd(6));
    return `system Program${index}(Time time, mut Open open, query (Den den, Digs digs) dens)
{
    if (open.kind != ${index} || time.tick < 2) return;
    open.n = time.tick + Dig(dens, 0);
${body}    if (open.items.count > 6) open.items.Clear();
    if (open.boxes.count > 6) open.boxes.Clear();
    if (open.by.count > 6) open.by.Clear();
    if (open.item.log.count > 6) open.item.log.Clear();
}
`;
}

const programs = Array.from({ length: PROGRAMS }, (_, i) => program(first * 1000 + i, i));
const game = `// Written by compiler/tests/objects_hidden_random.mjs (seed ${first}): programs that make objects between hidden ones.

settings { maxPlayers = 3; }

struct Item { int hp; string name; List<int> log; }
struct Box { int of; Item? item = Item { hp = 7, name = "box" }; }
struct Sum
{
    int of;
    Item item;
    Sum operator +(Sum a, Sum b) { return Sum { of = a.of + b.of, item = Item { hp = b.of, name = "added" } }; }
    int Last
    {
        get { return item.hp; }
        set { item = Item { hp = value, name = "set" }; }
    }
    Item Fresh { get { return Item { hp = of, name = "got" }; } }
}

component Open { int kind; int n; Item item; Box box; Item? maybe; Item[2] pair; List<Item> items; List<Box> boxes; Map<int, Item> by; Sum sum; }
component Seen { int n; Item item; Box box; int age; }
component Den { int n; List<Item> more; }
component Digs { int makes; }
event Ping { int n; Item item; }

prefab Case
{
    Seen { item = Item { hp = 10, name = "case" } };
    entity Lid { Seen { n = 2 }; }
}
prefab Crate { Seen { n = 3 }; }

scene Main { }

event(EarlySpawned) Setup(with Main)
{
    var second = Visibility.CreateGroup(Audience.Only(PlayerID(1)));
    Spawn(Den { }, Digs { }, Visibility { group = second });
    for (int i = 0; i < ${PROGRAMS}; i++) Spawn(Open { kind = i });
}

// Makes what only the second player has, as much of it as the test says, and gives \`gives\`
int Dig(query (Den den, Digs digs) dens, int gives)
{
    mut List<Item> hidden = [];
    foreach (var row in dens)
    {
        for (int i = 0; i < row.digs.makes; i++)
        {
            hidden.Add(Fresh(i, "hidden"));
            hidden.Add(Item { hp = hidden[0].hp + row.den.n, name = "hidden-too" });
        }
    }
    return gives;
}

Item Fresh(int hp, string name)
{
    mut Item one = Item { hp = hp, name = name };
    one.log.Add(hp);
    return one;
}

Item Late(query (Den den, Digs digs) dens, int hp)
{
    int after = Dig(dens, hp);
    Item one = Item { hp = after, name = "late" };
    return Dig(dens, 1) == 1 ? one : Item { };
}

Item Past(query (Den den, Digs digs) dens, Item one)
{
    _ = Dig(dens, 0);
    return one;
}

Item? Maybe(bool yes, Item one)
{
    if (yes) return one;
    return null;
}

Item First(List<Item> all, Item other)
{
    return all.count > 0 ? all[0] : other;
}

List<Item> Both(Item a, Item b)
{
    return [a, Item { hp = 1, name = "both" }, b];
}

Box Boxed(Item one)
{
    return Box { of = one.hp, item = one };
}

bool Same(Item a, Item b)
{
    return a.hp == b.hp;
}

int Total(List<Item> all)
{
    mut int total = 0;
    foreach (var one in all) total += one.hp % 10;
    return total;
}

bool On(int step, mut Open open, Item one)
{
    open.pair[step % 2] = one;
    return step < 2;
}

void Keep(mut Open open, Item one, int n)
{
    open.n = n % 100;
    open.items.Add(one);
}

async void Later(mut Open open, Item one, int n)
{
    await Wait.Ticks(1);
    open.maybe = one;
    open.box = Box { of = n % 100 };
}

// ...and so do its own rows, before the others
[Before(Age)]
system Stash(mut Den den, Digs digs)
{
    for (int i = 0; i < digs.makes; i++) den.more.Add(Fresh(i, "stashed"));
    if (den.more.count > 9) den.more.Clear();
    den.n = den.more.count;
}

[Before(Program0)]
system Age(mut Seen seen)
{
    seen.age++;
    if (seen.age > 2) this.Destroy();
}

event(Ping ping) Heard(mut Open open)
{
    open.pair[ping.n % 2 == 0 ? 0 : 1] = ping.item;
    open.box = Box { };
}

${programs.join("\n")}// plain values: Box,Sum
`;
mkdirSync(dirname(out), { recursive: true });
writeFileSync(out, game);
