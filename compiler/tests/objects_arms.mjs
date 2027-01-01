// Every place where two or more values meet in one: `? :`, a switch of two and of three arms, `??`, one of these in another, a
// call of a generic function, and a list written where it's read. Each arm is an object another place has too, a copy of one, a new one, `default`, `[]` or nothing, in every order;
// what comes out is the arm's own object, so a change through it shows in the place that has that one and in no other.
// `node objects_arms.mjs <where the game goes>`. objects_arms_test.c runs it.
import { writeFileSync } from 'node:fs';

// What each kind of object is: how one with a number is made, changed, and read
const kinds = [
    { name: 'Cards', type: 'List<Card>', made: n => `[Card { worth = ${n} }]`, change: 'x.Add(Card { worth = 1000 });',
        changed: 'x.count > 1 || (x.count == 1 && x[0].worth == 1000)', number: 'x.count == 0 || x[0].worth == 1000 ? 0 : x[0].worth', lists: true, all: true, json: '[{"worth":6}]' },
    { name: 'Numbers', type: 'List<int>', made: n => `[${n}]`, change: 'x.Add(1000);',
        changed: 'x.count > 1 || (x.count == 1 && x[0] == 1000)', number: 'x.count == 0 || x[0] == 1000 ? 0 : x[0]', lists: true, json: '[6]' },
    { name: 'Places', type: 'Map<int, Card>', made: null, change: 'x[1000] = Card { worth = 1000 };',
        changed: 'x.Has(1000)', number: 'Numbered(x)', lists: false },
    { name: 'Rows', type: 'List<List<Card>>', made: n => `[[Card { worth = ${n} }]]`, change: 'x.Add([]);',
        changed: 'x.count > 1 || (x.count == 1 && x[0].count == 0)', number: 'x.count == 0 || x[0].count == 0 ? 0 : x[0][0].worth', lists: true, json: '[[{"worth":6}]]' },
    { name: 'Card', type: 'Card', made: n => `Card { worth = ${n} }`, change: 'x.worth += 1000;', changed: 'x.worth >= 1000', number: 'x.worth % 1000', lists: false, all: true, json: '{"worth":6}' },
    { name: 'Box', type: 'Box', made: n => `Box { card = Card { worth = 7 }, worth = ${n} }`, change: 'x.worth += 1000;',
        changed: 'x.worth >= 1000', number: 'x.worth % 1000', lists: false },
];

// Arms: `code`, the place that has the object it is (1: a, 2: b, 4: some), and the number that has. `maybe`: it's a T?
const arms = k => [
    { code: 't.a', is: 1, number: 1 }, { code: 't.b', is: 2, number: 2 },
    { code: 't.a.Copy()', is: 0, number: 1 }, { code: 'New(4)', is: 0, number: 4 }, { code: 'Same(t.b)', is: 2, number: 2 },
    ...(k.made ? [{ code: k.made(5), is: 0, number: 5, list: k.lists }] : []),
    ...(k.lists ? [{ code: '[]', is: 0, number: 0, bare: true, list: true }] : []),
    { code: 'default', is: 0, number: 0, bare: true },
    { code: 't.some', is: 4, number: 3, maybe: true }, { code: 't.none', maybe: true, none: true },
    { code: 'null', maybe: true, none: true, bare: true },
];

function game(k) {
    const T = k.type, all = arms(k), plain = all.filter(a => !a.maybe);
    const cases = [];
    // `values`: what each `n` gives. `out`: the T it is, or the T?
    const add = (code, values, maybe = false) => cases.push({ code, values, maybe });
    const typed = list => list.some(a => !a.bare && !(a.list && k.lists));
    const maybes = list => list.some(a => a.maybe);
    const two = [];
    for (const x of all) for (const y of all) {
        if (!typed([x, y]) || (maybes([x, y]) && [x, y].some(a => a.code === 'default'))) continue;
        if (maybes([x, y]) && !typed([x, y].filter(a => a.code !== 'null'))) continue;
        two.push([x, y]);
    }
    for (const [x, y] of two) {
        const maybe = maybes([x, y]);
        if (!maybe) add(`n == 0 ? ${x.code} : ${y.code}`, [x, y]); // (Purr has no T? there)
        add(`n switch { 0 => ${x.code}, _ => ${y.code} }`, [x, y], maybe);
    }
    for (const [x, y] of two.filter(p => !maybes(p) && !p.some(a => a.bare || a.list))) {
        add(`Pick(n == 0, ${x.code}, ${y.code})`, [x, y]);
        add(`[${x.code}, ${y.code}][n]`, [x, y]);
        add([x.code, y.code], [x, y]);
    }
    const some = plain.filter(a => a.code !== 't.a' && a.code !== 'default' && !a.code.startsWith('New'));
    let at = 0;
    for (const x of some) for (const y of some) for (const z of some) {
        if (!typed([x, y, z]) || at++ % (k.all ? 3 : 12) !== 0) continue;
        add(`n switch { 0 => ${x.code}, 1 => ${y.code}, _ => ${z.code} }`, [x, y, z]);
        if (typed([y, z])) add(`n == 0 ? ${x.code} : (n == 1 ? ${y.code} : ${z.code})`, [x, y, z]);
        if (typed([x, y])) add(`n == 2 ? ${z.code} : (n switch { 0 => ${x.code}, _ => ${y.code} })`, [x, y, z]);
    }
    for (const y of plain) {
        add(`t.some ?? ${y.code}`, [all.find(a => a.code === 't.some')]);
        add(`t.none ?? ${y.code}`, [y]);
        if (k.json) add(`Json.Read<${T}>(n == 0 ? ${JSON.stringify(k.json)} : "?") ?? ${y.code}`, [{ is: 0, number: 6 }, y]);
        for (const x of plain.filter(a => !a.bare && !a.list)) add(`There(n == 0, ${x.code}) ?? ${y.code}`, [x, y]);
        if (typed([y])) add(`t.none ?? (n == 0 ? t.a.Copy() : ${y.code})`, [plain[2], y]);
    }
    // Where it goes: a name, a name with a type, a call's argument, a field
    const uses = [
        (c, i) => `    mut ${c.maybe ? `${T}?` : 'var'} r${i} = ${c.code};\n    return Said${c.maybe ? 'Maybe' : ''}(t, r${i});\n`,
        (c, i) => `    mut ${T}${c.maybe ? '?' : ''} r${i} = ${c.code};\n    return Said${c.maybe ? 'Maybe' : ''}(t, r${i});\n`,
        c => `    return Said${c.maybe ? 'Maybe' : ''}(t, ${c.code});\n`,
        c => c.maybe ? `    t.kept = ${c.code};\n    return SaidMaybe(t, t.kept);\n` : `    t.out = ${c.code};\n    return Said(t, t.out);\n`,
    ];
    let text = '', calls = '', count = 0;
    cases.forEach((c, i) => {
        const each = ([x, y], i) => `    mut int at = 0;\n    foreach (var e${i} in [${x}, ${y}]) if (at++ == n) return Said(t, e${i});\n    return 0;\n`;
        const use = Array.isArray(c.code) ? (c, i) => each(c.code, i) : uses[c.maybe ? i % 2 * 2 + 1 : i % uses.length];
        text += `int ${k.name}Case${i}(mut ${k.name}Table t, int n)\n{\n${use(c, i)}}\n`;
        c.values.forEach((v, n) => {
            const want = v.none ? -1 : v.is * 100 + v.number;
            calls += `    ${k.name}Reset(t);\n    ${k.name}Check(t, ${i}, ${n}, ${k.name}Case${i}(t, ${n}), ${want < 0 ? '0 - 1' : want});\n`;
            count++;
        });
    });
    return { text, calls, count };
}

const out = [`// Written by objects_arms.mjs
struct Card { int worth; }
struct Box { Card card; int worth; }
scene Main { }

T Pick<T>(bool first, T x, T y)
{
    return first ? x : y;
}
int Numbered(Map<int, Card> x)
{
    mut int n = 0;
    foreach (var e in x) if (e.key < 1000) n = e.key;
    return n;
}
`];
let parts = 0;
for (const k of kinds) {
    const { text, calls, count } = game(k);
    const T = k.type, N = k.name;
    const made = k.made ? `    return ${k.made('n')};` : `    mut ${T} x = default;\n    x[n] = Card { worth = n };\n    return x;`;
    const lines = calls.split(/(?<=;\n)(?=    \w+Reset)/);
    const steps = [];
    for (let i = 0; i < lines.length; i += 200) steps.push(lines.slice(i, i + 200).join(''));
    out.push(`
singleton ${N}Table
{
    ${T} a;
    ${T} b;
    ${T} out;
    ${T}? some;
    ${T}? none;
    ${T}? kept;
    // The second places those are in
    ${T} aToo;
    ${T} bToo;
    ${T} someToo;
    int right;
    int wrong;
    int first; // ...the first of them: the case, its arm, what came out and what should have
    int arm;
    int got;
    int expected;
}
${T} New(int n, ${N}Table t)
{
${made}
}
${T}? There(bool there, ${T} x)
{
    if (there) return x;
    return null;
}
${T} Same(${T} x)
{
    return x;
}
bool Changed(${T} x)
{
    return ${k.changed};
}
void ${N}Reset(mut ${N}Table t)
{
    t.a = New(1, t);
    t.b = New(2, t);
    t.aToo = t.a;
    t.bToo = t.b;
    t.someToo = New(3, t);
    t.some = t.someToo;
    t.none = null;
}
int Said(${N}Table t, ${T} given)
{
    mut var x = given;
    int number = ${k.number};
    ${k.change}
    return (Changed(t.aToo) ? 100 : 0) + (Changed(t.bToo) ? 200 : 0) + (Changed(t.someToo) ? 400 : 0) + number;
}
int SaidMaybe(${N}Table t, ${T}? x)
{
    if (x is ${T} y) return Said(t, y);
    return 0 - 1;
}
void ${N}Check(mut ${N}Table t, int number, int arm, int got, int expected)
{
    if (got == expected)
    {
        t.right++;
        return;
    }
    if (t.wrong++ != 0) return;
    t.first = number;
    t.arm = arm;
    t.got = got;
    t.expected = expected;
}
${text.replaceAll(/New\((\d)\)/g, 'New($1, t)')}`);
    steps.forEach((s, i) => out.push(`void ${N}Run${i}(mut ${N}Table t)\n{\n${s}}\n`));
    out.push(`[Tick]\nsystem ${N}Runs(mut ${N}Table t, Time time)\n{\n    if (time.tick != 0) return;\n${steps.map((_, i) => `    ${N}Run${i}(t);\n`).join('')}}\n`);
    parts += count;
}
out.push('// plain values:\n');
writeFileSync(process.argv[2], out.join(''));
console.log(`${parts} arms`);
