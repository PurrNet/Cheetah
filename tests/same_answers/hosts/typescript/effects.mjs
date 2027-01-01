// Where a call can stand in TypeScript, for effects.mjs.
import { effects } from "../../effects.mjs";

const source = places => `enum ItKind { None, One, Two, Three }
type ItPair = { a: i32; b: i32 };
// loud runs something as it's read and set, and twice only works out
class ItCell {
    a: i32 = 0; b: i32 = 0; of: It | null = null;
    sum(more: i32): i32 { return this.a + this.b * 2 + more; }
    grow(by: i32) { this.a += by; }
    get twice(): i32 { return this.a * 2 + this.b; }
    set twice(to: i32) { this.a = to; this.b += 1; }
    get loud(): i32 { return this.of!.bump(6) + this.a; }
    set loud(to: i32) { this.of!.bump(7); this.a = to; }
}
class ItBase extends Simulated {
    low: i32 = 0; ups: i32 = 0;
    get high(): i32 { this.ups = this.ups * 3 + 1; return this.low; }
    set high(to: i32) { this.ups = this.ups * 3 + 2; this.low = to; }
}
export class It extends ItBase {
    out: string[] = [];
    trace: i32 = 0; n: i32 = 0; r: i32 = 0;
    s = ""; b = false; f: f32 = 0; kind: ItKind = ItKind.None;
    pair: ItPair = { a: 0, b: 0 }; at = new Vec3(0, 0, 0); cell = new ItCell();
    list: i32[] = []; map = new Map<i32, i32>(); set = new Set<i32>();
    age: i32 = 0; shots: i32 = 0; open = false; marks: i32[] = []; rows: i32[][] = []; other: It | null = null; near: It | null = null;
    bump(k: i32): i32 { this.trace = this.trace % 10000000 * 10 + k; this.n += 1; return k; }
    fire(k: i32): boolean { this.bump(k); return k % 2 === 1; }
    text(k: i32): string { this.bump(k); return "n" + k; }
    which(k: i32): ItKind { this.bump(k); return (k % 4) as ItKind; }
    half(k: i32): f32 { this.bump(k); return k * 0.5; }
    two(k: i32): ItPair { this.bump(k); return { a: k, b: k + 1 }; }
    place(k: i32): Vec3 { this.bump(k); return new Vec3(k, k + 1, 0); }
    pick(k: i32): It { this.bump(k); return this; }
    found(k: i32): It | null { this.bump(k); return k % 2 === 1 ? this : null; }
    mix(x: i32, y: i32, z: i32): i32 { return x * 100 + y * 10 + z; }
    raise(by: i32): i32 { this.age += by; return this.age; }
    is(size: i32): boolean { return this.shots === size; }
    #left: i32 = 0;
    get hp(): i32 { this.bump(8); return this.#left; }
    set hp(to: i32) { this.bump(9); this.#left = to; }
    get calm(): i32 { return this.trace % 100 + this.#left; }
    get ready(): boolean { return this.bump(4) + this.n > 9; }
    set ready(to: boolean) { this.bump(to ? 3 : 2); }
    get high(): i32 { this.bump(5); return super.high + 1; }
    set high(to: i32) { this.bump(6); super.high = to; }
    get label(): string { this.bump(7); return "l" + this.n; }
    get duo(): ItPair { this.bump(1); return { a: this.n, b: 3 }; }
    get spot(): Vec3 { this.bump(2); return new Vec3(this.n, 1, 0); }
    get next(): It | null { this.bump(3); return this.near; }
    get tops(): i32[] { this.bump(4); return [this.n, 8, 9]; }
${places.map(({ name, members, lines }) => `${members && members.replace(/^(?=.)/gm, "    ") + "\n"}    go${name}(): i32 {\n${lines.replace(/^(?=.)/gm, "        ")}\n        return this.r;\n    }`).join("\n")}
    reset() {
        this.trace = 0; this.n = 0; this.r = 0;
        this.s = ""; this.b = false; this.f = 0; this.kind = ItKind.None;
        this.pair = { a: 0, b: 0 }; this.at = new Vec3(0, 0, 0); this.cell.a = 0; this.cell.b = 0;
        this.list = [5, 6, 7]; this.map.clear(); this.map.set(1, 10); this.map.set(2, 20); this.map.set(3, 30); this.set.clear(); this.set.add(1); this.set.add(2);
        this.age = 2; this.shots = 3; this.open = false; this.marks = [6, 5, 4]; this.rows = [[5, 6, 7], [8, 9], [3, 4]]; this.other = null; this.near = this;
        this.low = 4; this.ups = 0; this.#left = 3; this.cell.of = this;
    }
    tell(name: string, got: i32) {
        this.out.push(\`\${name} \${this.trace} \${this.n} \${got} \${this.r} [\${this.s}] \${this.b} \${this.f * 8} \${this.kind as i32} \${this.pair.a} \${this.pair.b} \${this.at.x * 8} \${this.at.y * 8}\`);
        this.out.push(\`\${name} \${this.cell.a} \${this.cell.b} \${this.age} \${this.shots} \${this.open} \${this.other === null}\`);
        let all: i32 = this.list.length, some: i32 = this.marks.length, pairs: i32 = this.map.size * 10 + this.set.size;
        for (const x of this.list) all = (all * 11 + x) % 99991;
        for (const x of this.marks) some = (some * 11 + x) % 99991;
        for (const row of this.rows) { some = (some * 11 + row.length) % 99991; for (const x of row) some = (some * 11 + x) % 99991; }
        for (let i: i32 = 0; i < 20; i++) pairs = (pairs * 11 + (this.map.get(i) ?? 0) * 2 + (this.set.has(i) ? 1 : 0)) % 99991;
        this.out.push(\`\${name} \${all} \${some} \${pairs} \${this.low} \${this.ups} \${this.#left}\`);
    }
    @on(Events.Spawned) run() {
${places.map(({ name }) => `        this.reset(); this.tell("${name}", this.go${name}());`).join("\n")}
    }
}
`;

const calls = {
    int: ["this.bump(@)", "this.n", "this.trace", "this.hp", "this.calm", "this.high", "this.cell.loud", "this.cell.twice"],
    plain: ["this.n"],
    bool: ["this.fire(@)", "this.n > 1", "this.ready"],
    text: ["this.text(@)", "this.s", "this.label"],
    kind: ["this.which(@)"],
    float: ["this.half(@)", "this.f"],
    pair: ["this.two(@)", "this.duo"],
    vector: ["this.place(@)", "this.at", "this.spot"],
    gate: ["this.pick(@)", "this"],
    found: ["this.found(@)", "this.next"],
    maybe: ["this.found(@)?.age", "this.found(@)?.hp"],
    line: ["this.bump(@);", "this.n++;", "this.r = this.bump(@);", "this.hp += this.bump(@);"],
};

// What the calls change, and an object that no call gives
const reads = { int: ["this.trace", "1", "this.hp", "this.calm", "this.cell.loud"], plain: ["this.trace", "this.list[this.n % 3]", "this.near!.age", "this.near!.marks[this.n % 3]", "this.pair.a", "this.cell.a", "this.calm"], bool: ["(this.trace !== 1)", "this.ready"], text: ["`n${this.trace}`"], float: ["(this.trace * 0.5)"], pair: ["{ a: this.trace, b: this.n }"], vector: ["new Vec3(this.trace, this.n, 0)"], gate: ["this.near!", "(this.n === 0 ? this.near! : this)"], found: ["this.near"], maybe: ["this.near?.trace"] };

const nothing = { found: "this.found(@ * 2)" };

const shows = {
    int: "this.r = #int;",
    plain: "this.r = #plain;",
    bool: "this.b = #bool;",
    text: "this.s = #text;",
    kind: "this.kind = #kind;",
    float: "this.f = #float;",
    pair: "this.pair = #pair;",
    vector: "this.at = #vector;",
    gate: "this.r = #gate.age;",
    found: "this.r = #found === null ? 1 : 2;",
    maybe: "this.r = #maybe ?? 77;",
};

const places = {
    int: [
        "#gate.hp", "#gate.calm", "#gate.high", "super.high", "#gate.cell.loud", "#gate.cell.twice", "(#found?.hp ?? #int)", "(#found?.calm ?? #int)", "(#found?.cell.loud ?? #int)", "(#found?.cell.twice ?? #int)", "(this.other?.hp ?? #int)",
        "(super.high + #int + super.high)", "(this.calm + #int + this.calm)", "(this.hp + this.calm + this.hp)", "(this.n * 10 + this.hp + this.n)", "(this.n * 10 + this.cell.loud + this.n)", "(this.cell.twice + this.cell.loud + this.cell.twice)",
        "this.mix(this.hp, #int, this.calm)", "this.mix(this.calm, #int, this.hp)", "this.list.map(x => x + this.hp)[1]!", "this.list.filter(x => x > this.cell.loud).length", "this.list[(this.hp & 3) % 3]!", "this.tops[(#int & 3) % 3]!", "#gate.tops.length",
        "#gate.next!.hp", "#gate.duo.a", "?(this.hp = #int)", "?(this.hp += #int)", "?this.hp++", "?(#gate.cell.loud = #int)", "?(#gate.hp ||= #int)", "Math.max(this.hp, #int, this.cell.loud)", "Math.trunc(#gate.spot.x)",
        "#int + #int", "#int - #int * #int", "-#int", "~#int", "Math.trunc(#int / (#int | 1))", "(#int << (#int % 4))", "(#int)", "Math.trunc(#int * 0.5)", "?(#int, #int)", "+#int",
        "(#bool ? #int : #int)", "this.mix(#int, #int, #int)", "this.list[(#int & 3) % 3]!", "(this.list[#int] ?? #int)", "(this.list.splice((#int & 3) % 3, 1)[0] ?? #int)", "?this.list.at(-#int)!", "this.map.get((#int & 3) % 3 + 1)!", "(this.map.get(#int) ?? #int)",
        "(this.r = #int)", "(this.r += #int)", "(this.list[(#int & 3) % 3] = #int)", "this.list[(#int & 3) % 3]!++", "?#gate.age++", "?--#gate.age", "(#gate.age += #int)",
        "#gate.age", "#gate.raise(#int)", "#gate.marks[(#int & 3) % 3]!", "#gate.marks.length", "#gate.cell.a", "this.cell.sum(#int)", "#gate.cell.sum(#int)", "#gate.pair.a",
        "#pair.a", "({ a: #int, b: #int }).b", "({ ...#gate.pair, a: #int }).a", "Math.trunc(#vector.x)", "Math.trunc(new Vec3(#int, #int, #int).y)", "Math.trunc(#vector.add(#vector).x)", "Math.trunc(#vector.scale(#float).x)",
        "(#found?.age ?? #int)", "(#found?.raise(#int) ?? #int)", "(#found ?? #gate).age", "?(#found?.marks[(#int & 3) % 3] ?? 1)", "(#found?.pair.a ?? 1)", "(#found?.marks.length ?? 1)", "(#found?.cell.sum(#int) ?? #int)", "(#found ?? this).age",
        "#text.length", "#text.indexOf(#text)", "?Number.parseInt(\"4\" + #int)", "(#kind as i32)", "Math.max(#int, #int)", "Math.min(#int, #int, #int)", "Math.abs(#int)", "Math.sign(#int)", "Math.round(#float)", "Math.floor(#float)", "(#float | 0)", "~~#float", "(#float >> 0)", "(Math.floor(#float) & 3)", "(#int / (#int | 1) | 0)", "?Math.imul(#int, #int)",
        "[#int, #int].length", "[#int, #int][1]!", "?new Array<i32>(#int & 7).length", "this.list.indexOf(#int)", "?this.list.indexOf(#int, #int % 2)", "this.list.filter(x => x > #int).length", "this.list.map(x => x + #int)[0]!", "this.list.reduce((x, y) => x + y, #int)", "this.list.reduce((x, y) => x + y * #int, 0)", "this.list.findIndex(x => x > #int)", "(this.list.find(x => x > #int) ?? 1)", "this.list.slice(#int % 3).length", "?this.list.push(#int)", "(this.list.pop() ?? #int)", "((this.list.shift() ?? 0) + #int)", "?this.list.unshift(#int)", "this.list.splice(#int % 3, #int).length",
        "[...#gate.marks, #int].length", "(#int as i32)", "?(void #int, 3)", "?\"abc\".charCodeAt((#int & 3) % 3)", "(this.map.size + #int)", "?((x: i32): i32 => x + #int)(#int)",
        "(this.map.delete(#int) ? 1 : 2)", "(this.set.delete(#int) ? 1 : 2)", "(this.n * 10 + this.list.map(x => #int)[0]! + this.n)",
        "(this.other?.map.get(#int) ?? -1)", "(this.near?.map.get(#int) ?? -1)", "(#found?.map.get(#int) ?? #int)",
        "(this.n++ + #int)", "(this.age = this.shots = #int)", "(#gate.cell.b += #int)", "?#gate.cell.a++", "(this.age ||= #int)", "(this.list[(#int & 3) % 3] ??= #int)", "(#int || #int)", "(#int && #int)", "?(this.n, #int)", "Math.max(...this.list, #int)",
        "Math.min(9, ...[#int, #int])", "Math.max(0, ...#gate.marks)", "[#int, ...#gate.marks, #int][1]!", "(#bool && #bool ? #int : #int)", "[#gate.pair, #gate.pair].map(({ a, b }) => a * b + #int)[1]!", "this.list.map((x, i) => x * i + #int)[1]!",
        // A list of lists
        "this.rows[#int & 1]![#int & 1]!", "#gate.rows[#int & 1]![#int & 1]!", "(this.rows[#int & 3]?.[#int & 3] ?? #int)", "this.rows[#int & 1]!.length", "(this.rows[#int & 3]?.length ?? #int)",
        "this.rows.map(r => r[#int & 1] ?? 0)[1]!", "this.rows.map(r => r.length + #int)[1]!", "?(this.rows[#int & 1]![#int & 1]! += #int)", "?(this.rows[#int & 1]![#int & 1] = #int)", "this.rows[#int & 1]![#int & 1]!++",
        "this.rows[#int & 1]!.indexOf(#int)", "this.rows.flat()[#int & 3]!", "this.rows.flatMap(r => [...r, #int]).length", "[...this.rows[#int & 1]!, #int][2]!", "Math.max(...this.rows[#int & 1]!, #int)",
        "[[#int, #int], [#int]][#int & 1]![0]!", "this.rows.findIndex(r => r.length === #int)", "this.rows.reduce((n, r) => n + r.length * #int, #int)", "this.rows[this.n++ & 1]![this.n++ & 1]!", "this.rows[this.n & 1]![this.n++ & 1]!",
    ],
    bool: [
        "#gate.ready", "(#found?.ready ?? #bool)", "#found?.hp === #int", "#found?.next === null", "(this.ready && #bool)", "(#bool || this.ready)", "!this.ready",
        "(#bool && #bool)", "(#bool || #bool)", "!#bool", "#int > #int", "#int === #int", "#int !== #int", "(#bool ? #bool : #bool)", "#bool === #bool", "#found === null", "#found !== null", "#found == null", "#gate === this", "#gate.is(#int)", "#found instanceof It",
        "#found?.open === true", "(#found?.is(#int) ?? #bool)", "#found?.raise(#int) === undefined", "#found?.raise(#int) === 3", "#found?.raise(#int) !== undefined", "#found?.age === #int", "#found?.age == null", "!!#found", "#text === #text", "#text.includes(#text)", "(#text + #int).includes(#text)", "(this.bump(#int) ?? #int) > 1", "(this.text(#int) ?? #text) === \"n1\"", "(#text + #text).length > #int", "#text.startsWith(\"n\")", "#text === \"\"", "#kind === ItKind.Two",
        "this.list.includes(#int)", "this.map.has(#int)", "this.map.delete(#int)", "this.set.has(#int)", "this.set.delete(#int)", "this.list.some(x => x === #int)", "this.list.every(x => x > #int)", "#gate.marks.includes(#int)", "#vector.equals(#vector)", "?Number.isInteger(#float)", "Boolean(#int)", "?#int === 1 && 1 in this.list",
        "this.list.includes(this.map.delete(#int) ? 5 : 6)", "this.other?.map.get(#int) === undefined", "this.other?.age === this.near?.bump(#int)", "this.near?.bump(#int) === this.other?.age", "this.other?.map.get(#int) === #int", "#int === this.other?.map.get(#int)", "this.other?.pick(#int) == null", "this.near?.pick(#int) == null",
        "(this.b = #bool)", "(this.b ||= #bool)", "(this.b &&= #bool)", "!(this.n++ > #int)", "(#int && #bool ? true : false)",
        // A list of lists
        "this.rows[#int & 1]!.includes(#int)", "this.rows.some(r => r.includes(#int))", "this.rows[#int & 3]?.[#int & 3] === undefined",
    ],
    text: [
        "(#text + #text)", "(#text + #int)", "`${#int}-${#text}`", "`${#bool ? #int : 2}`", "(#int).toString()", "String(#int)", "(#int).toFixed(1)", "#text.slice(#int % 2)", "?#text.substring(#int % 2)", "?#text.toUpperCase()", "?#text.replace(\"n\", #text)", "[#text, #text].join(\",\")", "[#int, #int].join(\"-\")", "(#bool ? #text : #text)", "(this.s = #text)", "(this.s += #text)", "#text.trim()", "#text.charAt(#int % 2)", "#text[#int % 2]!", "#text.padStart(#int, #text)", "#text.padStart(#int % 5, \"0\")", "#text.padEnd(#int % 5)", "#text.repeat(#int % 4)", "#text.split(#text).join(\"|\")", "`${#text.split(\"\").length}`", "(#text.split(\"1\")[#int & 1] ?? #text)", "?#text.concat(#text)", "?ItKind[#kind]!",
        "(#text || #text)", "(#text && #text)", "[...#gate.marks, #int].join(\"-\")",
        // A list of lists
        "this.rows[#int & 1]!.join(#text)", "this.rows.map(r => r.join(#text)).join(\"|\")", "`${this.rows[#int & 3]?.[#int & 3]}`",
    ],
    kind: ["((#int % 4) as ItKind)", "(#bool ? #kind : #kind)"],
    float: ["(#float + #float)", "#float * #int", "-#float", "Math.sqrt(#float * 0)", "#vector.y", "Math.max(#float, #float)", "#int / 4", "Math.min(#float, #float)", "?Math.fround(#float)"],
    pair: ["{ a: #int, b: #int }", "{ b: #int, a: #int }", "{ ...#pair }", "{ ...#pair, b: #int }", "(#bool ? #pair : #pair)", "#gate.pair", "?(this.pair = #pair)", "(#found?.pair ?? #pair)", "{ ...#pair, ...#pair }"],
    vector: ["new Vec3(#float, #float, #float)", "#vector.add(#vector)", "#vector.sub(#vector)", "#vector.scale(#float)", "(#bool ? #vector : #vector)", "#gate.at", "new Vec3(#int, 0, 0)", "(#found?.at ?? #vector)"],
    gate: ["(#bool ? #gate : #gate)", "(#found ?? #gate)", "#gate.pick(#int)"],
    found: ["(#bool ? #found : null)", "#gate.other", "(#found?.other ?? null)", "?(this.other ??= #found)", "(#found || #found)", "(#found && #found)"],
    maybe: ["#found?.age", "#found?.raise(#int)", "#found?.other?.age", "?#found?.marks[(#int & 3) % 3]", "#found?.other?.raise(#int)", "this.map.get(#int)", "this.list.find(x => x === #int)", "this.list[#int]"],
    line: [
        "this.hp;", "#gate.hp;", "this.calm;", "#gate.calm;", "super.high;", "this.cell.loud;", "#gate.cell.loud;", "?this.cell.twice;", "#found?.hp;", "#found?.cell.loud;", "this.hp = #int;", "this.hp += #int;", "this.hp -= #int;", "this.hp++;", "--this.hp;",
        "#gate.hp = #int;", "#gate.hp += #int;", "#gate.hp++;", "--#gate.hp;", "this.hp = this.hp;", "this.hp += this.hp;", "#gate.hp = this.hp + #int;", "this.high = #int;", "this.high += #int;", "this.high++;", "super.high = #int;", "super.high += #int;", "super.high--;",
        "this.cell.twice = #int;", "this.cell.twice += #int;", "#gate.cell.twice++;", "#gate.cell.twice = #int;", "this.cell.loud = #int;", "this.cell.loud += #int;", "this.cell.loud++;", "#gate.cell.loud = #int;", "#gate.cell.loud += #int;", "--#gate.cell.loud;",
        "#gate.cell.grow(#int);", "#gate.cell.grow(#gate.cell.sum(#int));", "this.near!.cell.grow(this.near!.cell.a);", "const c = #gate.cell; c.grow(c.sum(#int)); this.r = c.a;", "const c = this.near!.cell; c.twice = c.a + #int; c.loud += c.b;",
        "this.hp ||= #int;", "this.hp &&= #int;", "this.high ||= #int;", "this.cell.twice ||= #int;", "this.cell.loud &&= #int;", "#gate.hp ||= #int;", "this.ready = #bool;", "#gate.ready = #bool;", "this.ready ||= #bool;", "this.ready &&= #bool;",
        "const { hp } = this; this.r = hp;", "const { hp } = #gate;", "const { hp, calm } = #gate; this.r = hp * 10 + calm;", "const { calm, hp } = this; this.r = calm * 10 + hp;", "const { hp: was = #int, age } = #gate; this.r = was + age;", "const { loud } = this.cell; this.r = loud;",
        "const { twice, loud } = #gate.cell; this.r = twice + loud;", "const { cell: { loud }, hp } = #gate; this.r = loud + hp;", "const { duo: { a, b } } = #gate; this.r = a * 10 + b;", "[this.hp, this.r] = [this.r + #int, this.hp];", "[this.hp, this.high] = [this.high, this.hp];",
        "({ a: this.hp, b: this.r } = #pair);", "if (this.hp > #int) this.r = 1; else #line", "if (this.ready) { }", "if (this.ready) #line else this.hp = #int;", "while (this.hp > #int && this.n < 9) this.r++;", "for (let i: i32 = 0; i < this.hp % 4; i++) this.r += #int;",
        "for (const x of this.tops) this.r += x;", "for (const x of #gate.tops) this.hp += x;", "switch (this.hp) { case this.calm: this.r = 1; break; case #int: this.r = 2; break; default: this.r = this.hp; }", "return this.hp;", "this.marks.forEach(x => { this.hp += x; });",
        "this.marks.forEach(x => this.hp = x);", "this.ready && this.bump(#int);", "this.ready ? this.hp : this.cell.loud;", "this.n > 1 || this.hp;", "this.hp, this.r = #int;", "this.r = this.bump(this.hp) + this.bump(this.cell.loud);", "this.next!.hp = #int;", "#found?.next?.raise(this.hp);",
        "this.#left = #int;", "this.#left += this.hp;", "this.r = this.#left + this.hp + this.#left;", "#gate.#left += #int;", "this.pair = this.duo;", "this.at = this.spot;", "this.s += this.label;", "this.list.push(this.hp);", "this.map.set(this.hp, this.cell.loud);",
        "this.list[(this.hp & 3) % 3]! += this.hp;", "for (let i: i32 = 0; i < 3; i++) { if (this.ready) continue; this.r += this.hp; }",
        "this.bump(#int);", "void this.bump(#int);", "#gate;", "#int;", "#pair;", "{ #line #line }", "const x: i32 = #int, y: i32 = #int; this.r = x * 10 + y;", "const x = #pair; this.r = x.b;", "const c = 4; this.r = c + #int;", "this.r = this.n + #int + this.n;", "this.r = this.r = #int;",
        "this.r -= #int;", "this.r *= #int;", "this.r <<= #int % 3;", "this.s += #int;", "this.n += #int;", "this.b ||= #bool;", "this.b &&= #bool;", "this.f += #float;", "this.at = #vector;", "this.at = this.at.add(#vector);",
        "this.list[(#int & 3) % 3] = #int;", "this.list[(#int & 3) % 3]! += #int;", "this.list[(#int & 3) % 3]!--;", "this.map.set(#int, #int);", "this.map.set(#int, (this.map.get(1) ?? 0) + #int);", "this.map.delete(#int);", "this.set.add(#int);", "this.set.delete(#int);", "#gate.map.set(#int, #int);", "#gate.set.clear();", "?this.map.set(#int, #int).set(#int, #int);", "?this.set.add(#int).add(#int);",
        "#gate.age = #int;", "#gate.age = this.r = #int;", "#gate.age += this.r = #int;", "#gate.pair.a = #gate.age = #int;", "[#gate.age, this.r] = [#int, #int];", "#gate.age += #int;", "#gate.age++;", "--#gate.shots;", "#gate.pair.a = #int;", "#gate.pair = #pair;", "#gate.marks[(#int & 3) % 3] = #int;", "#gate.marks[this.n % 3] = #int;", "let at: i32 = 1; #gate.marks[at] = at++ + #int; this.r = at;", "this.marks[this.n % 3] = #found?.raise(#int) ?? 0;", "#gate.marks.push(#int);", "#gate.raise(#int);", "#gate.other = #found;", "#gate.open = #bool;", "#gate.cell.a = #int;", "this.cell.a = #int;", "this.cell.b += #int;",
        "this.age += this.raise(#int);", "#gate.age += #gate.raise(#int);", "this.age = this.age * 10 + this.raise(#int);", "this.r = this.age + this.raise(#int) + this.age;", "this.list[this.n % 3] = #int;", "this.list[this.n % 3]! += #int;", "(this.n === 0 ? this : this.other!).age += #int;", "(this.n === 0 ? this : this.other!).age = #int;",
        "#found?.raise(#int);", "#found?.marks.push(#int);", "if (#found?.raise(#int) === undefined) this.r = 1;", "if (#found?.raise(#int) !== undefined) this.r = 1; else this.r = #int;", "if (#found?.age === undefined) this.r = #int;", "const f = #found; f?.raise(#int); this.r = f?.age ?? #int;", "const f = #found ?? #gate; this.r = f.age;", "if (#found?.raise(#int)) this.r = 1;", "const f = #found; if (f) f.raise(#int); else #line",
        "this.pair = #pair;", "this.pair.a = #int;", "[this.pair.a, this.pair.b] = [#int, #int];", "const [x, y] = [#int, #int]; this.r = x! - y!;", "const { a, b } = #pair; this.r = a * 10 + b;", "const { a } = #pair; this.r = a;", "[this.list[0], this.list[1]] = [#int, #int];", "const { age, shots = #int } = #gate; this.r = age + shots;",
        "if (#bool) this.r = 1; else this.r = 2;", "if (#bool) { }", "if (#bool) { } else { }", "if (#bool) { } else this.r = #int;", "if (#bool) #line else #line", "if (#bool) this.r = 1; else if (#bool) this.r = 2; else #line", "#bool && this.bump(#int);", "#bool || this.bump(#int);", "#bool ? this.bump(#int) : this.bump(#int);", "if (#int) this.r = 1;",
        "while (this.n < 4 && #bool) this.n++;", "while (#bool) { this.r++; this.n++; if (this.r > 1 || this.n > 20) break; }", "do { this.n++; } while (this.n < 3 && #bool);", "do #line while (this.n++ < 4);", "while (this.n++ < 3) #line",
        "for (let i: i32 = #int % 5; i < #int % 4 + 5; i += Math.max(1, #int)) this.r += i;", "for (let i: i32 = 0; i < 2; i++) this.r += #int;", "for (; this.n < 3; this.bump(#int)) this.r++;", "for (let i: i32 = 0; i < 3; i++) { if (#bool) continue; #line }", "for (let i: i32 = 0, j: i32 = #int % 9; i < j; i++, j--) this.r += j;",
        "for (const x of #gate.marks) this.r += x;", "for (const x of #gate.marks) { }", "{ const top = [...#gate.marks].sort((a, b) => a - b); this.r = top[0]! + #int; }", "{ const top = this.list.filter(x => x > #plain).sort((a, b) => b - a); this.r = #int; }", "{ const top = [...this.marks].sort((a, b) => a - b); }", "for (const x of [#int, #int]) this.r = this.r * 2 + x;", "for (const x of this.marks) this.r += x * #int;", "for (const x of this.list.filter(x => x > #int)) this.r += x;", "for (const [k, v] of this.map) this.r += k * v + #int;", "?for (const i in this.list) #line", "for (const x of #gate.set) this.r += x;", "for (const c of #text) this.r += c.length;", "this.list.forEach(x => { this.r += x + #int; });", "for (const [i, x] of this.marks.entries()) this.r += i * x + #int;",
        "switch (#int) { case 1: this.r = #int; break; default: this.r = #int; break; }", "switch (#int) { }", "switch (#int) { default: break; }", "switch (#plain) { case #int: this.r = 5; break; case #int: this.r = 6; break; default: this.r = #int; }", "switch (true) { case #bool: this.r = 1; break; case #bool: this.r = 2; break; }", "switch (#kind) { case ItKind.One: case ItKind.Two: #line break; }", "switch (#text) { case \"n1\": this.r = 1; break; case \"n2\": this.r = 2; break; }", "?switch (this.n) { case 0: #line case 1: #line break; default: this.r = 9; }", "switch (#plain) { case 0: #line break; case 1: this.r = 5; break; default: this.r = 9; }", "const g = #gate; switch (g.age) { case g.raise(#int) - 1: this.r = 5; break; case 2: this.r = 6; break; default: this.r = g.age; }", "switch (#plain) { case #int - 1: this.r = 5; break; case 0: this.r = 6; break; default: this.r = 7; }",
        "return #int;", "if (#bool) return #int; return #int;", "if (#bool) return #int; else return #int;", "for (let i: i32 = 0; i < 3; i++) if (#bool) return #int;",
        "this.list.push(#int);", "this.list.push(#int, #int);", "this.list.unshift(#int);", "this.list.unshift(...#gate.marks, #int);", "this.list.splice(#int % 3, #int % 2, ...#gate.marks, #int);", "{ const [one] = this.list.splice(#int % 3 - 1, 1); this.r = one ?? #int; }", "{ const cut = this.list.splice(#int % 3 - 1, #int % 3, #int); this.r = cut.length * 10 + (cut[0] ?? 3); }", "this.list.splice(#int % 3, #int % 2);", "this.list.splice(#int % 3, #int % 2, #int);", "?this.list.length = #int % 3;", "?#gate.marks.length = 1;", "#gate.marks.sort((x, y) => x - y);", "#gate.marks.reverse();", "#gate.marks.pop();", "this.list.fill(#int);", "this.list = [#int, #int];", "this.list = [...#gate.marks, #int];", "this.list = #gate.marks.slice();", "this.list = this.list.concat([#int]);", "this.list = this.list.filter(x => x !== #int);", "this.list.sort((x, y) => y - x);", "this.list = Array.from({ length: #int }, () => #int);", "?this.list = new Array<i32>(#int).fill(#int);",
        "const made: i32[] = [#int, #int]; this.r = made[1]!;", "const made = new Map<i32, i32>([[#int, #int], [#int, #int]]); this.r = made.size * 100 + [...made.values()][0]!;", "this.map = new Map([[#int, #int], [2, #int]]); this.r = this.map.get(2)!;", "const made = new Map([[1, #int], [2, 7]]); this.r = Math.trunc(made.get(1)!);", "const made = new Set<i32>([#int, #int]); this.r = made.size;", "const made: ItPair = { a: #int, b: #int }; this.r = made.b;", "const made = new ItCell(); made.a = #int; this.r = made.a;", "const made: ItPair[] = [{ a: #int, b: #int }]; this.r = made[0]!.b;", "const made = new Vec3(#int, #int, #int); this.r = Math.trunc(made.z);",
        "const made = [#int, #int];", "const made: i32[] = [#int, #int];", "const made = new Set<i32>([#int, #int]);", "const made: ItPair = { a: #int, b: #int };", "const made = new Vec3(#int, #int, 0);", "?[#int, #int];", "?new Vec3(#int, #int, 0);", "const gone = this.map.delete(#int);", "const gone = this.set.delete(#int);",
        "this.s = \"a\uFDD0\uE0001\uFDD1b\" + #text;", "this.s = \"a\\uFDD0\\uE000b\" + #text;", "?this.s = \"a\\u00021\\u0003b\" + #text;",
        ";", "let late: i32; late = #int; this.r = late;", "const never = #int;", "const kept = #bool; if (kept) this.r = 1;", "this.bump(#int); this.bump(#int);", "{ const x = #int; this.r = x; } { const x = #int; this.r += x; }", "(#int);", "#bool;", "#text;",
        "const f = (x: i32): i32 => x + #int; this.r = f(#int) + f(2);", "const f = (): i32 => #int; this.r = f() + f();", "?const f = (): i32 => #int; this.list.length = f() % 3;", "const f = () => { this.bump(#int); }; f(); f();", "const f = (x: i32) => { this.r += x; #line }; f(#int);", "const f = (x: i32): i32 => { if (#bool) return #int; return x; }; this.r = f(#int);", "const f = (): i32 => #int; this.r = this.n * 10 + f() + this.n;",
        "?this.list.filter(x => #bool);", "?this.list.map(x => #int);", "?this.list.some(x => #bool);", "?this.list.every(x => #bool);", "?this.list.findIndex(x => #bool);", "const some = this.list.some(x => #bool);",
        "if (this.r > 1) #line", "this.r = this.trace, this.bump(#int);", "outer: for (let i: i32 = 0; i < 2; i++) { while (true) { #line break outer; } }", "?try { #line } finally { #line }",
        ["?held~(k: i32): i32[] { this.bump(k); return [...this.list]; }", "this.held~(#int)[(#int & 3) % 3]! += #int;"], ["?held~(k: i32): i32[] { this.bump(k); return [...this.list]; }", "this.held~(#int)[(#int & 3) % 3] = #int;"], ["?held~(k: i32): i32[] { this.bump(k); return [...this.list]; }", "this.held~(#int)[(#int & 3) % 3]!++;"], ["held~(k: i32): i32[] { this.bump(k); return [...this.list]; }", "this.r = this.held~(#int)[(#int & 3) % 3]! + this.held~(#int).length;"], ["?held~(k: i32): i32[] { this.bump(k); return [...this.list]; }", "this.held~(#int).push(#int);"], ["?held~(k: i32): Map<i32, i32> { this.bump(k); return new Map(this.map); }", "this.held~(#int).set(#int, #int);"],
        ["named~(k: i32): string { this.s = \"n\" + k; return this.s; }", "this.r = this.s.indexOf(this.named~(#int));"], ["named~(k: i32): string { this.s = \"n\" + k; return this.s; }", "this.s += this.named~(#int);"], ["move~(k: i32): Vec3 { this.at = new Vec3(k, 1, 0); return this.at; }", "this.r = Math.trunc(this.at.dot(this.move~(#int)));"], ["move~(k: i32): Vec3 { this.at = new Vec3(k, 1, 0); return this.at; }", "this.at = this.at.add(this.move~(#int));"],
        ["get half~(): i32 { return #int; }", "this.r = this.half~ + this.half~;"], ["set half~(value: i32) { this.r = value + #int; }", "this.half~ = #int;"], ["once~(x: i32): i32 { return x * #int; }", "this.r = this.once~(#int) + this.once~(#int);"], ["do~() { if (#bool) return; #line }", "this.do~(); this.do~();"], ["ask~(): boolean { return #bool && #bool; }", "while (this.n < 5 && this.ask~()) this.n++;"],
        ["opt~(x: i32, y: i32 = this.bump(7)): i32 { return x - y; }", "this.r = this.opt~(#int) + this.opt~(#int, #int);"], ["deep~(x: i32): i32 { if (x === 0) return #int; return this.deep~(x - 1) + #int; }", "this.r = this.deep~(2);"], ["sum~(of: It): i32 { const marks = of.marks, { pair } = of; let all: i32 = #int; for (const x of marks) all += x; return all + pair.a; }", "this.r = this.sum~(#gate);"], ["both~(): ItPair { return { a: #int, b: #int }; }", "this.r = this.both~().b;"], ["none~(): void { return void this.bump(#int); }", "this.none~();"], ["static twice~(x: i32): i32 { return x + x; }", "this.r = It.twice~(#int);"], ["some~(): i32[] { return [#int, #int]; }", "this.r = this.some~()[1]!;"], ["none~(x: i32) { }", "this.none~(#int);"], ["many~(...of: i32[]): i32 { return of.length; }", "this.r = this.many~(#int, #int);"], ["take~({ a, b }: ItPair): i32 { return a * 10 + b; }", "this.r = this.take~({ a: #int, b: #int });"], ["say~(what: string) { this.s = what; }", "this.say~(`${#int}${#text}`);"],
        "#bool ? this.bump(#int) : this.pick(#int);", "#bool && #bool && this.bump(#int);", "#bool || #bool && this.bump(#int);", "this.n > 1 && (this.r = #int);", "#bool && (this.r = #int, this.bump(#int));", "(this.r = #int) || this.bump(#int);",
        "#int && this.bump(#int);", "#found && this.bump(#int);", "#text && this.bump(#int);", "this.bump(#int), this.bump(#int), this.r = #int;", "this.r++, this.n++, this.bump(#int);", "#bool ? (this.r = #int) : this.r++;",
        "#bool ? #found?.raise(#int) : #gate.age++;", "if (#bool) #bool && this.bump(#int); else #bool ? this.bump(#int) : this.r++;", "const { a: up, b: down } = #pair; this.r = up + down * 10;",
        "const { pair: { a, b } } = #gate; this.r = a + b * 10;", "const { pair: { a }, marks: [first] } = #gate; this.r = a + first!;", "const [x, , z] = #gate.marks; this.r = x! + z! * 10;", "const [x = #int] = #gate.marks; this.r = x;",
        "const [x = #int] = this.list.filter(x => x > 90); this.r = x;", "let { a } = #gate.pair; a += #int; this.r = a;", "const { x, y } = #vector; this.f = x + y * 2;", "const { a, b } = #gate.pair, more: i32 = #int; this.r = a * b + more;",
        "const { a } = #pair;", "const [x] = #gate.marks;", "[this.list[(#int & 3) % 3], this.r] = [#int, this.list[(#int & 3) % 3]!];", "({ a: this.r, b: this.age } = #pair);", "[this.r, this.age] = #gate.marks;", "[#gate.age, this.r] = [#int, #int];",
        "let a: i32 = 1, b: i32 = 2; [a, b] = [b + #int, a]; this.r = a * 10 + b;", "let a: i32 = 1, b: i32 = 2; ({ a, b } = #pair); this.r = a * 10 + b;", "if (#bool) [this.age, this.shots] = [this.shots, this.age + #int]; else #line",
        "#gate.marks.forEach(x => { this.r += x + #int; });", "#gate.marks.forEach((x, i) => { this.r += x * i + #int; });", "this.marks.forEach(x => { if (#bool) return; this.r += x; });", "this.marks.forEach(x => this.bump(#int));",
        "this.marks.forEach(x => { if (x > 4) return this.bump(#int); this.r += x; });", "this.map.forEach((v, k) => { this.r += v * k + #int; });", "this.map.forEach(v => { this.r += v + #int; });",
        "this.set.forEach(v => { this.r += v + #int; });", "#found?.marks.forEach(x => { this.r += x; #line });", "this.near?.marks.forEach(x => { this.r += x; #line });", "this.other?.marks.forEach(x => { this.r += #int; });",
        "this.marks.forEach(x => { });", "#gate.marks.forEach(x => { });", "if (#bool) this.marks.forEach(x => { this.r += x; }); else #line", "[#gate.pair, #gate.pair].forEach(({ a, b }) => { this.r += a * b; });",
        "this.marks.forEach(x => { this.list.push(x + #int); });", "this.list.forEach(x => { if (this.list.length < 9) this.list.push(x + #int); });", "for (const { a, b } of [#gate.pair, #gate.pair]) this.r += a * b;",
        "for (const [i, x] of #gate.marks.entries()) this.r += i * x;", "for (const [, x] of this.marks.entries()) this.r += x * #int;", "for (const [i] of this.marks.entries()) this.r += i * #int;",
        "for (const [i, x] of this.marks.entries()) { if (i === 1) continue; #line }", "for (let i: i32 = 0, j: i32 = 3; i < j; i++, j--, this.bump(#int)) this.r++;",
        "switch (#text) { case #text: this.r = 1; break; case this.s: this.r = #int; break; default: #line }", "switch (#float) { case 0.5: this.r = 1; break; case #float: this.r = 2; break; default: this.r = #int; }",
        "switch (#int) { case this.n: this.r = 1; break; case #int: this.r = 2; break; default: this.r = #int; }", "switch (#bool) { case true: #line break; case false: this.r = #int; }",
        "switch (#found) { case null: this.r = #int; break; default: #line }", "?switch (#found?.age) { case undefined: this.r = 1; break; case 2: this.r = #int; break; }", "switch (this.n++) { case 0: this.r = #int; break; default: this.r = 9; }",
        "?switch (true) { case #int > 1: this.r = 1; break; case #found?.age === 2: #line break; default: this.r = #int; }", "switch (this.r + #int) { case 1: { #line break; } case 2: return #int; default: #line }", "this.age ||= #int;",
        "this.shots &&= #int;", "#gate.age ||= #int;", "#gate.open &&= #bool;", "this.list[(#int & 3) % 3] ||= #int;", "this.list[(#int & 3) % 3] ??= #int;", "this.other ??= #found;", "this.near ??= #found;", "#gate.other ??= #found;", "this.s ||= #text;",
        "this.list ??= [#int];", "this.f = 3; this.f **= #int % 3 + 3;", "#gate.f **= #int % 3 + 3;", "this.r = this.age++ + #int + this.age;", "this.r = (this.age += #int) + (this.age -= #int);", "this.list[this.n++ % 3] = #int;",
        "this.list[this.n++ % 3]! += #int;", "if ((this.r = #int) > 1) #line", "while ((this.r = #int) < 9 && this.n++ < 6) #line", "return this.r = #int;", "this.r = #bool ? this.age++ : --this.shots;",
        "?const kept = this.other ??= #found; this.r = kept ? 1 : 2;", "const f = ({ a, b }: ItPair): i32 => a + b * 2; this.r = f(#pair);", "const { age: was } = this; this.r = this.raise(#int) + was;",
        "const { age } = this; this.age = #int; this.r = age;",
        ["def~({ a, b }: ItPair = { a: this.bump(7), b: 2 }): i32 { return a * 10 + b; }", "this.r = this.def~() + this.def~(#pair);"], ["with~(x: i32, { a, b }: ItPair): i32 { return x + a * b; }", "this.r = this.with~(#int, #pair);"], ["first~([x, y]: i32[]): i32 { return x! * 10 + y!; }", "this.r = this.first~([#int, #int]);"], ["fall~({ b, a = this.bump(3) }: ItPair): i32 { return a * 10 + b; }", "this.r = this.fall~(#pair);"], ["last~(x: i32, y: i32 = this.raise(x), z: i32 = this.bump(y)): i32 { return x + y * z; }", "this.r = this.last~(#int); this.r += this.last~(#int, #int);"],
        // Objects whose type has no name
        "const o = { x: #int, y: #int }; this.r = o.x * 10 + o.y;", "const o = { y: #int, x: #text }; this.r = o.y; this.s = o.x;", "const o = { ok: #bool, s: #text, k: #kind }; if (o.ok) this.s = o.s; else this.kind = o.k;",
        "const p = { a: #int, b: 4 }, q = { ...p, b: #int, c: #int }; this.r = q.a + q.b * q.c;", "const q = { ...#pair, c: #int }; this.r = q.a + q.b * q.c;", "const q = { c: #int, ...#pair }; this.r = q.a + q.b * q.c;",
        "const q = { ...#pair, a: #int, c: #bool }; this.r = q.a; this.b = q.c;", "const o = { t: #float, n: #int }; o.t += #float; o.n += #int; this.f = o.t; this.r = o.n;", "const o = { v: #vector, n: #int / 2 }; this.at = o.v; this.f = o.n;",
        "let o = { x: #int }; o = { x: o.x + #int }; this.r = o.x;", "const o = #bool ? { x: #int } : { x: #int }; this.r = o.x;", "let o: { x: i32 } | null = null; if (#bool) o = { x: #int }; this.r = o ? o.x : #int;",
        "const o = { at: { x: #int }, y: #int }; o.at.x += #int; this.r = o.at.x * o.y;", "const all = [{ x: #int, y: #int }, { y: #int, x: #int }]; for (const e of all) this.r = this.r * 10 + e.x - e.y;",
        "const all = #gate.marks.map(x => ({ x, y: #int })); this.r = all.length + all[0]!.y;", "this.r = #gate.marks.map((x, i) => ({ x, i })).filter(e => e.x > #int).length;", "const o = { who: #found, n: #int }; this.r = o.who?.age ?? o.n;",
        "const o = { l: [...#gate.marks], n: #int }; o.l.push(#int); this.r = o.l.length + o.n;", "const f = (x: i32) => ({ x, y: x + #int }); const o = f(#int); this.r = o.x + o.y;", "const { x, y } = { x: #int, y: #int }; this.r = x - y;",
        "const p = { b: #int, a: #int }; this.pair = p;", "const p = { b: #int, a: #int }; this.pair = { ...p, a: #int };", "const o = { n: #int & 7 }; o.n++; o.n *= 2; this.r = this.list[o.n % 3]!;",
        ["boxed~(on: boolean) { return on ? { v: #int } : null; }", "const o = this.boxed~(#bool); this.r = o ? o.v : #int;"], ["duo~() { return { v: #int, w: #int }; }", "const { w, v } = this.duo~(); this.r = v * 10 + w;"],
        ["at~(p: { x: i32; y?: i32 }): i32 { return p.x * 10 + (p.y ?? #int); }", "this.r = this.at~({ x: #int }) + this.at~({ y: #int, x: #int });"], ["box~ = { v: 1, w: 2 };", "this.box~.v = #int; this.box~.w += #int; this.r = this.box~.v * this.box~.w;"],
        ["last~: { by: i32; text: string } | undefined;", "this.last~ = { text: #text, by: #int }; this.r = this.last~.by; this.s = this.last~.text;"],
        // A list of lists
        "this.rows[#int & 1]![#int & 1] = #int;", "this.rows[#int & 1]![#int & 1]! += #int;", "this.rows[#int & 1]![#int & 1]!--;", "this.rows[this.n & 1]![this.n & 1] = #int;", "this.rows[this.n & 1]![this.n & 1]! += #int;",
        "#gate.rows[#int & 1]![#int & 1] = #int;", "#gate.rows[#int & 1]!.push(#int);", "this.rows[#int & 1]!.push(#int, #int);", "this.rows[this.n & 1]!.push(#int);", "this.rows.push([#int, #int]);",
        "this.rows[#int & 1] = [#int];", "this.rows[#int & 1] = [...this.rows[#int & 1]!, #int];", "this.rows[#int & 1]!.unshift(#int);", "this.rows[#int & 1]!.splice(#int & 1, 1, #int);", "this.rows.splice(#int & 1, 1, [#int]);",
        "{ const [one] = this.rows[#int & 1]!.splice(#int & 1, 1); this.r = one ?? #int; }", "{ const [row] = this.rows.splice(#int & 1, 1); this.r = row?.length ?? #int; }", "{ const cut = this.rows.splice(#int & 1, #int & 1); cut[0]?.push(#int); this.r = cut[0]?.length ?? #int; }", "for (const r of this.rows) for (const x of r) this.r += x * #int;", "for (const r of this.rows) r.push(#int);",
        "for (const r of this.rows) r[#int & 1] = #int;", "for (const x of this.rows[#int & 1]!) this.r += x;", "for (const [a, b] of this.rows) this.r += a! + (b ?? #int);", "{ const row = this.rows[#int & 1]!; row.push(#int); row[#int & 1] = #int; this.r = row.length; }", "{ const row = [...this.rows[#int & 1]!]; row.push(#int); this.r = row.length; }",
        "this.rows[#int & 1]!.fill(#int);", "this.rows[#int & 1]!.pop();", "this.rows[#int & 1]!.length = 0;", "this.rows.forEach(r => { r.push(#int); });", "this.rows = this.rows.map(r => r.map(x => x + #int));",
        "this.rows = #gate.rows.map(r => [...r, #int]);", "[this.rows[0]![0], this.rows[1]![0]] = [#int, #int];", "this.rows[#int & 1]![#int & 1] ??= #int;", "this.rows[#int & 1]![#int & 1] ||= #int;", "this.rows[#int & 1]!.sort((a, b) => b - a);",
        "this.rows.sort((a, b) => a.length - b.length);", "{ const grid: i32[][] = [[#int], []]; grid[1]!.push(#int); this.r = grid.flat().length; }", "{ const grid = Array.from({ length: 2 }, () => [#int, 1]); grid[#int & 1]![0]! += #int; this.r = grid[1]![0]!; }", "{ const row = this.rows[#int & 3]; this.r = row ? row[#int & 1] ?? #int : 0; }", "this.near?.rows[#int & 1]!.push(#int);",
        "#found?.rows[#int & 1]?.push(#int);",
        // What a splice gives, in the middle of a line, and what is asked of one in a list that only the line has
        "this.r = this.rows.filter(r => r.length > #int % 3)[#int & 1]?.length ?? #int;", "?this.r = #gate.rows.filter(r => r.length > 1)[#int & 1]?.[#int & 1] ?? #int;", "if ([...this.rows].sort((a, b) => a.length - b.length)[#int & 3]?.length === #int) this.r = 1; else this.r = #int;",
        ["rows~(k: i32): i32[][] { this.bump(k); return [[k], [k, 2]]; }", "this.r = this.rows~(#int)[#int & 3]?.length ?? #int;"], "this.r = #found?.rows.filter(r => r.length > 1)[#int & 1]?.length ?? #int;",
        "this.list.push(...this.rows[#int & 1]!.splice(#int & 1, #int & 1));", "this.list = this.list.splice(#int % 3 - 1, #int % 3);", "this.r = this.list.splice(#int % 3, 1, #int)[0] ?? #int;", "for (const x of this.list.splice(#int % 3, #int)) this.r += x * #int;",
        "for (const r of this.rows.splice(#int & 1, 1)) { r.push(#int); this.r += r.length; }", "this.rows.splice(#int & 1).forEach(r => { r.push(#int); this.r += r[0] ?? 7; });", "return this.list.splice(#int % 3, #int).length;", "if (this.list.splice(#int % 3, 1)[0] === #int) this.r = 1; else this.r = #int;",
        "while (this.list.splice(0, 1).length > 0 && #bool) this.r++;", "this.r = this.list.length + this.list.splice(#int % 3, #int % 3).length * 10 + this.list.length;", "?this.list = [...this.list, ...this.rows[#int & 1]!.splice(#int & 1, 1), #int];", "this.list = [...this.list, ...this.rows[1]!.splice(#int & 1, 1), #int];", "#bool && this.list.push(...this.rows[#int & 1]!.splice(0, 1));",
        "?this.rows[#int & 1]!.push(...this.rows[#int & 1]!.splice(#int & 1, 1));", "?this.rows[this.n & 1]!.push(...this.rows[#int & 1]!.splice(#int & 1, 1));", "this.rows[#int & 1]!.push(...this.list.splice(#int & 1, 1));", "this.marks[this.list.splice(0, #int & 1).length] = #int;", "this.r = this.rows.splice(#int & 1, 1)[0]?.length ?? #int;", "this.r = this.rows.splice(#int, 1)[0]?.length ?? #int;", "if (this.rows.splice(#int & 1, 1)[#int & 1]?.length === #int) this.r = 1; else this.r = #int;", "this.rows.push(this.rows.splice(#int & 1, 1)[0]!);",
        "this.list.unshift(...this.list.splice(#int % 3), #int);", "this.r = [...this.list].splice(#int % 3 - 1, #int % 3).length * 10 + this.list.length;", "this.r = this.list[0]! + (this.list.splice(0, 1)[0] ?? 3) * 10 + this.list[0]!;", "this.r = this.mix(this.list.length, this.list.splice(#int & 1, 1)[0] ?? 3, this.list.length);", "?this.list.push(...#gate.marks.splice(#int & 1, 1));",
        "this.rows[#int & 1]!.push(5, 6);", "this.list.push(5, this.n, 6);", "{ const [one] = #gate.rows[#int & 1]!.splice(#int & 1, 1); this.r = one ?? #int; }", "{ const best = [...this.rows].sort((a, b) => a.length - b.length)[0]!; this.r = best.length + #int; }",
        "{ const open = [[#int, 1]]; const [x, y] = open.pop()!; open.push([x! + #int, y!]); this.r = open[0]![0]! * 10 + open[0]![1]!; }", "for (const [x, y] of [[1, 0], [0, 1]] as const) this.r += x * #int + y;",
        "{ const [x, y] = ([[1, 0], [0, 1]] as const)[#int & 1]!; this.r = x * 10 + y + #int; }", "{ const at = [3, 4][#int & 3]; if (at !== undefined) this.r = at + #int; }",
    ],
};

export default effects({ places, calls, reads, nothing, shows, source, declares: /^(?:const|let|class|function) / });
