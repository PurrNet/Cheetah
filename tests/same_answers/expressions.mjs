// Each kind of expression in each place of a line: `a ? b : c`, `a || b`, `x = 1`, `-x` and `await` as a pattern's default,
// before a `.name` and an `[i]`, in a condition, given to a function, put in a field or a setter. A front end writes much of a
// line anew, and what it writes beside a part of the developer's has to leave that part whole, in its turn and run once: most of
// the expressions count how often they ran, and each line says the count and all that it could have changed.
//
// TypeScript's alone, for hosts/typescript.mjs. A line that the front end refuses is left out, as it said so; every
// other must answer as JavaScript does. There are some thousand lines, forty to a program, so a seed changes nothing here.

const NUMBERS = ["2", "-2", "this.c()", "-this.c()", "+this.c()", "~this.c()", "this.c() + 1", "this.c() - this.c()", "this.c() * 2", "this.c() | 4", "this.c() << 1", "this.t() ? this.c() : 1",
    "this.t() ? this.f() ? 1 : this.c() : 2", "this.z() || this.c()", "this.z() && this.c()", "this.u() ?? this.c()", "this.h = this.c()", "this.h += this.c()", "this.h ||= 3", "this.h &&= this.c()", "this.h ??= 2",
    "this.h++", "--this.h", "this.c() as i32", "this.q?.n ?? this.c()", "this.o.twice", "this.items[this.c() % 2]!", "this.items.length", "Math.max(this.c(), 2)", "this.map.get(\"a\") ?? this.c()", "await this.wait()"];
const LISTS = ["this.a", "this.items", "this.o.list", "this.t() ? this.a : this.b", "this.no() ?? this.a", "this.no() || this.a", "this.a.filter(x => x > 1)", "this.a.map(x => x + this.h)", "[...this.a, this.c()]", "[this.c(), 2]",
    "this.a.slice(0)", "this.objs[this.c() % 2]!.list", "this.a as i32[]", "await this.waitList()"];
const OBJECTS = ["this.o", "this.one", "this.r!", "this.t() ? this.o : this.p", "this.q ?? this.o", "this.q || this.o", "this.objs.find(x => x.n > 1)!", "this.objs[this.c() % 2]!", "new ItThing(this.c(), 2)", "this.o as ItThing"];
const TESTS = ["this.on", "!this.t()", "this.t() && this.f()", "this.f() || this.t()", "this.t() && this.t() || this.f()", "this.on = this.f()", "this.on ||= this.t()", "this.c() > 2", "this.t() ? this.f() : this.t()", "this.q", "this.c()",
    "this.z()", "this.q?.n", "this.u()", "this.no()", "this.name", "this.q ?? this.o", "this.h = this.c()", "await this.waitTest()"];

// `{E}` is the expression, and `v` what the line shows
const PLACES = [
    [NUMBERS, ["const { hp = {E} } = this.opt, v = hp;", "const { hp: v = {E}, name } = this.opt; this.out.push(name);", "const { hp: v = {E} } = this.full;", "let v: i32 = 0; ({ hp: v = {E} } = this.opt);", "({ hp: this.h = {E} } = this.opt); const v = this.h;",
        "({ hp: this.h = {E} } = this.full); const v = this.h;", "[this.h = {E}] = this.none; const v = this.h;", "[this.h = {E}] = this.a; const v = this.h;", "const [v = {E}] = this.none;", "const [x, v = {E}] = this.a; this.out.push(`${x}`);",
        "const d = (x: i32 = {E}) => x; const v = d();", "const f = () => {E}; const v = f();", "const f = () => ({E}); this.h = 9; const v = f() + f();", "const f = (x: i32) => x * 2 + this.h; const v = f({E});", "const f = (): i32 => { if (this.on) return {E}; return 0; }; const v = f();",
        "const v = this.two({E}, this.c());", "const v = this.two(this.c(), {E});", "this.hp = {E}; const v = this.hp;", "this.hp += {E}; const v = this.hp;", "this.o.both = {E}; const v = this.o.n;", "this.o.both -= {E}; const v = this.o.n;",
        "this.h = {E}; const v = this.h;", "this.h -= {E}; const v = this.h;", "this.h *= {E}; const v = this.h;", "this.a[0] = {E}; const v = this.a[0]!;", "this.a[this.c() % 2]! += {E}; const v = this.a[1]!;", "let v = {E}; v += 1;", "const v: i32 | null = {E};",
        "const k = -3; const v = ({E}) - k;", "const k = -3; const v = k - ({E}) * k;", "const v = `${{E}}!`;", "const v = \"a\" + ({E});", "const v = ({E}) + ({E});", "const v = -({E});", "const v = 10 - ({E});", "const v = ({E}).toFixed(1);", "const v = String({E});",
        "const v = ({E}) > 1 ? \"y\" : \"n\";", "const v = typeof ({E}) === \"undefined\";", "const v = [1, {E}][1]!;", "this.a.push({E}); const v = this.a.join();", "const v = this.a.map(x => {E}).join();", "const v = this.a.map(x => ({E}) + x).join();",
        "const v = this.objs.map(({ n }) => {E}).join();", "const v = this.objs.map(({ n, k }) => n + k * ({E})).join();", "const v = this.a.reduce((s, x) => s + x, {E});", "const v = this.a.includes({E});", "this.map.set(\"b\", {E}); const v = this.map.get(\"b\") ?? -5;",
        "const v = new ItThing({E}, this.c()).n;", "const o: ItOpt = { name: \"z\", hp: {E} }; const v = o.hp ?? -1;", "const v = { ...this.full, hp: {E} }.hp ?? -1;",
        "let v = 0; switch ({E}) { case 1: v = 1; break; case this.c(): v = 2; break; default: v = 3; }", "let v = 0; for (let i = {E}; i < 4; i++) v += i;", "let v = 0; for (let i = 0; i < 3; i += Math.abs({E}) + 1) v += 1;", "let v = 0; while (({E}) < 2) { v++; if (v > 6) break; }",
        "const v = ({E}) ? 1 : 2;", "const v = ({E}) || 7;", "const v = ({E}) && 7;", "const v = this.items[Math.abs({E}) % 2]!;", "let v = 0; [v, this.h] = [{E}, this.c()];", "let v = 0; [this.h, v] = [this.c(), {E}];", "const at = {E}, v = at + this.c();",
        "const v = ({E}) / 2;", "const v = ({E}) ** 2;", "const v = this.objs.filter(({ n }) => n > ({E})).length;", "const v = this.on && ({E}) > 1;", "const v = this.u() ?? ({E});", "const v = Math.min({E}, this.c());"]],
    [LISTS, ["const [x] = {E}; const v = x;", "const [x = 7, y = this.c(), z = 5] = {E}; const v = `${x} ${y} ${z}`;", "[this.h] = {E}; const v = this.h;", "[this.h = 3, this.wide = 4] = {E}; const v = this.h + this.wide;", "let v = 0; for (const x of {E}) v += x;",
        "let v = 0; for (const [i, x] of ({E}).entries()) v += i * x;", "let v = \"\"; for (const x of [...{E}, 9]) v += x;", "const v = [...({E}), 1].join();", "const v = ({E}).length;", "const v = ({E})[0]!;", "const v = ({E})[this.c() % 2] ?? -1;", "const v = ({E}).map(x => x * 2).join();",
        "const v = ({E}).some(x => x > 1);", "const v = ({E}).find(x => x > 1) ?? -1;", "let v = 0; ({E}).forEach((x, i) => { v += x * i; });", "const f = (l: i32[]) => l.length; const v = f({E});", "this.a.push(...({E})); const v = this.a.join();", "const v = `${({E}).join()}`;",
        "const v = ({E}).includes(this.c());", "const v = ({E}) ? 1 : 2;", "const { length: v } = {E};", "const v = ({E}).reduce((s, x) => s * 2 + x, this.c());", "const v = ({E}).indexOf(this.c());", "const c = [...({E})]; c.push(1); const v = c.length;", "const v = this.c() + ({E}).length;"]],
    [OBJECTS, ["const { n, k } = {E}; const v = `${n} ${k}`;", "const { n: v } = {E};", "const { twice, k } = {E}; const v = twice + k;", "const { twice: v } = {E};", "const { list: [x, y] } = {E}; const v = `${x} ${y}`;", "({ n: this.h, k: this.wide } = {E}); const v = this.h + this.wide;",
        "({ twice: this.h } = {E}); const v = this.h;", "const v = ({E}).n;", "const v = ({E}).twice;", "const v = ({E}).items.length;", "({E}).both = 4; const v = `${this.o.n} ${this.p.n}`;", "({E}).both++; const v = `${this.o.n} ${this.p.n}`;", "({E}).n += 4; const v = `${this.o.n} ${this.p.n}`;",
        "({E}).up(); const v = `${this.o.n} ${this.p.n}`;", "({E}).items.push(3); const v = `${this.o.list.length} ${this.p.list.length}`;", "const v = ({E}) ? 1 : 2;", "const v = ({E}) instanceof ItThing;", "const v = this.sum({E});", "const f = (o: ItThing) => o.n * 2; const v = f({E});",
        "const v = (({E}) || this.p).n;", "const v = (({E}) && this.p).n;", "const v = ({E}).list[0]!;"]],
    [TESTS, ["let v = 0; if ({E}) v = 1; else v = 2;", "let v = 0; if (!({E})) v = 1;", "let v = 0; if (this.on && ({E})) v = 1;", "let v = 0; if (({E}) || this.f()) v = 1;", "const v = ({E}) ? this.c() : -1;", "let v = 0; while ({E}) { v++; if (v > 0) break; }", "let v = 0; for (; {E};) { v++; if (v > 0) break; }",
        "const v = !!({E});", "let v = 0; ({E}) && this.c(); v = this.h;", "let v = 0; ({E}) || this.c(); v = this.h;", "const v = this.a.filter(x => {E}).length;", "const v = this.a.some(x => ({E}) && x > 1);", "const f = () => !!({E}); const v = f();", "const v = (({E}) ? this.o : this.p).n;"]],
];

const TYPES = `interface ItOpt { hp?: i32; name: string }
class ItThing {
    list: i32[] = [1, 2];
    constructor(public n: i32, public k: i32) {}
    get twice(): i32 { return this.n * 2; }
    get both(): i32 { return this.n + this.k; }
    set both(v: i32) { this.n = v; this.k = v + 1; }
    get items(): i32[] { return this.list; }
    up() { this.n += 1; }
}
`, MEMBERS = `    out: string[] = []; m: i32 = 0; h: i32 = 0; wide: f32 = 0; on = true; name = "n"; a: i32[] = []; b: i32[] = []; none: i32[] = [];
    o = new ItThing(1, 2); p = new ItThing(3, 4); q: ItThing | null = null; r: ItThing | null = null; objs: ItThing[] = [];
    opt: ItOpt = { name: "o" }; full: ItOpt = { name: "f", hp: 6 }; map: Map<string, i32> = new Map<string, i32>(); #hp: i32 = 0; #items: i32[] = [];
    get hp(): i32 { return this.#hp; }
    set hp(v: i32) { this.#hp = v; this.m += 100; }
    get items(): i32[] { return this.#items; }
    get one(): ItThing { return this.p; }
    c(): i32 { this.m += 1; return this.m; }
    t(): boolean { this.m += 10; return true; }
    f(): boolean { this.m += 10; return false; }
    z(): i32 { this.m += 10; return 0; }
    u(): i32 | undefined { this.m += 10; return undefined; }
    no(): i32[] | null { this.m += 10; return null; }
    async wait(): Promise<i32> { this.m += 1; await Match.nextTick(); return this.m; }
    async waitList(): Promise<i32[]> { this.m += 1; await Match.nextTick(); return [this.m, 2]; }
    async waitTest(): Promise<boolean> { this.m += 1; await Match.nextTick(); return this.m > 0; }
    two(x: i32, y: i32): i32 { return x * 10 + y; }
    sum(o: ItThing): i32 { return o.n + o.k; }
    reset() {
        this.m = 0; this.h = 1; this.wide = 0; this.on = true; this.a = [1, 2]; this.b = [5]; this.none = []; this.o = new ItThing(1, 2); this.p = new ItThing(3, 4); this.q = null; this.r = new ItThing(8, 9);
        this.objs = [new ItThing(1, 5), new ItThing(2, 6)]; this.map.clear(); this.map.set("a", 3); this.#hp = 2; this.#items = [3, 4];
    }
    say(i: i32) { this.out.push(\`\${i}: \${this.m} \${this.h} \${this.#hp} \${this.wide} \${this.on} \${this.a.join()} \${this.o.n} \${this.o.k} \${this.p.n} \${this.#items.length}\`); }
`;

const waits = line => line.includes("await ");

/** Lines as a program: each in a method of its own, after all is as it was at first. */
export function source(lines) {
    const own = lines.map((line, i) => `    ${waits(line) ? "async " : ""}l${i}() { this.reset(); ${line} this.say(${i}); this.out.push(\`\${v}\`); }\n`).join("");
    return `${TYPES}export class It extends Simulated {\n${MEMBERS}${own}    @on(Events.Spawned) run() { ${lines.map((_, i) => `this.l${i}();`).join(" ")} }\n}\n`;
}

/** The line of `source` that the first of its lines is on, from 0. */
const FIRST = source([]).split("\n").length - 3;

/** The programs, of the lines that the language and the front end take. `parses(line)`, and `refused(source)`: the lines of it, from 0, that it refuses. */
export function made(parses, refused) {
    const lines = PLACES.flatMap(([kinds, places]) => places.flatMap(place => kinds.map(kind => place.replaceAll("{E}", kind)))).filter(parses), left = [];
    for (let i = 0; i < lines.length; i += 700) {
        let some = lines.slice(i, i + 700);
        for (let no; (no = refused(source(some))).size;) some = some.filter((_, at) => !no.has(at + FIRST));
        left.push(...some);
    }
    const still = left.filter(l => !waits(l)), programs = left.filter(waits).map(l => [l]); // (One waits for the next, and a program has two ticks)
    for (let i = 0; i < still.length; i += 40) programs.push(still.slice(i, i + 40));
    return programs.map((body, i) => ({ name: `X${i}`, body }));
}

export function smaller(lines) {
    const half = lines.length >> 1;
    return half ? [lines.slice(0, half), lines.slice(half)] : [];
}
