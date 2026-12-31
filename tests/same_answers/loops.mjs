// Loops over a list, an array, a map or a set that change what they go through as they do: set an item, add or remove one,
// give the field another, by a line of the loop's or by a method it calls. Each is written by the object's own name for it
// or through a field that names the object, `other`, which is what another object's is reached by.
//
// A program is { go }: statements as trees, which `writers` below writes. Each is run once here as the language would, and left
// out where that says nothing certain: a loop that .NET stops, one with no end, an item past a list's end.
//
// What a language has (`has`):
//   over      the fields its loops go through: all and few (lists), three (an array of a fixed length), by (a map), tags (a set)
//   sized     what a list's or a set's loop does once it's longer or shorter: "live" goes on, "stops" is an error of the
//             language's, unless the loop is left
//   mapSized  ...and a map's
//   setStops  whether an item set in a list stops its loop too, as .NET's List does
//   given     what \`all = [...]\` does: "another" list, or "same", the one it was, with other items
//   ordered   whether a map or a set that lost one and got another says its order
//   dropsGoOn whether its loop goes on past one taken out, where `mapSized` or `sized` says "stops"
//   arrays    the lists that are arrays: no item added or taken out
//   emptyMaps whether the only new map a program can write is an empty one
//   keysOnly  whether a map's loop has the key alone, and reads its value from the map the field has by then
//   apart     whether the front end refuses a loop that gives a field another list and changes that one too: few of those
import { randomOf } from "./generate.mjs";

const START = { all: [1, 2, 3], few: [4, 5, 6], three: [7, 8, 9], by: [[1, 10], [2, 20], [3, 30]], tags: [1, 2, 3] };
const isList = what => what === "all" || what === "few" || what === "three";

function program(pick, has) {
    const one = list => list[pick(list.length)], chance = percent => pick(100) < percent;
    let names = 0, stops = 0;
    const who = () => (chance(70) ? "other" : "own");
    const value = at => (at.length && chance(40) ? { of: one(at).v, plus: 10 * (1 + pick(5)) } : { n: 10 + pick(80) });

    // A line that changes `what`
    function change(what, at) {
        const by = chance(35) ? "method" : "line", on = { who: who(), what, by };
        if (isList(what)) {
            const which = what === "three" ? 0 : has.arrays?.includes(what) ? pick(2) * 99 : pick(100);
            if (which < 45) return { k: "set", ...on, i: pick(3), value: value(at) };
            if (which < 65) return { k: "add", ...on, value: value(at) };
            if (which < 78) return { k: "cut", ...on };
            if (which < 85) return { k: "clear", ...on };
            return { k: "give", ...on, items: [10 + pick(80), 10 + pick(80), 10 + pick(80)] };
        }
        const which = pick(100), key = 1 + pick(4);
        if (which < (what === "by" ? 55 : 25)) return what === "by" ? { k: "put", ...on, key, value: value(at) } : { k: "tag", ...on, key };
        if (which < 75) return { k: "drop", ...on, key };
        if (which < 82 || has.given === "same") return { k: "clear", ...on };
        return { k: "give", ...on, items: what === "by" ? (has.emptyMaps ? [] : [[1 + pick(3), 10 + pick(80)], [5, 10 + pick(80)]]) : [1 + pick(3), 5] };
    }

    function loop(at, depth) {
        const v = "x" + ++names, what = one(has.over), inside = [...at, { v, what }], body = [];
        for (let left = 1 + pick(3); left > 0; left--) {
            const which = pick(100), it = change(chance(80) ? what : one(has.over), inside);
            if (which < 45) body.push(it);
            else if (which < 85) body.push({ k: "if", of: v, map: what === "by", is: one(what === "by" ? [1, 2] : what === "three" ? [7, 8] : what === "few" ? [4, 5] : [1, 2]), body: chance(25) ? [it, { k: "stop" }] : [it] });
            else if (depth < 1) body.push(loop(inside, depth + 1));
        }
        const say = { k: "say", v, map: what === "by" };
        chance(70) ? body.push(say) : body.unshift(say);
        return { k: "loop", who: who(), what, v, body };
    }
    const go = [loop([], 0)];
    if (chance(35)) go.push(loop([], 0));
    return { go };
}

/** The programs with one statement less, or with a block's own in its place. */
export function smaller(body, has) {
    const less = list => list.flatMap((s, i) => {
        const instead = (...by) => [...list.slice(0, i), ...by, ...list.slice(i + 1)];
        return [instead(), ...(s.k === "if" ? [instead(...s.body)] : []), ...(s.body ? less(s.body).map(b => instead({ ...s, body: b })) : []),
            ...(s.by === "method" ? [instead({ ...s, by: "line" })] : []), ...(s.who === "other" ? [instead({ ...s, who: "own" })] : [])];
    });
    return less(body.go).map(go => ({ go })).filter(b => runs(b, has));
}

export function loops(seed, count, has) {
    const made = [];
    for (let i = 0; made.length < count; i++) {
        const at = (Math.imul(seed, 0x9E3779B1) ^ Math.imul(i + 1, 0x27D4EB2F)) >>> 0, body = program(randomOf(at), has);
        if (has.apart && at % 6 && mixed(body.go)) continue;
        if (runs(body, has)) made.push({ name: "L" + made.length, seed: at, body });
    }
    return made;
}

const mixed = go => ["all", "few", "by", "tags"].some(what => {
    const kinds = JSON.stringify(go).match(new RegExp(`"k":"\\w+","who":"\\w+","what":"${what}","by"`, "g")) ?? [];
    return kinds.some(k => k.includes('"give"')) && kinds.some(k => !k.includes('"give"'));
});

/** Whether the language says what it gives, and that it ends. */
function runs({ go }, has) {
    const no = () => { throw NO; }, it = {};
    for (const [what, items] of Object.entries(START)) it[what] = what === "by" ? new Map(items) : what === "tags" ? new Set(items) : [...items];
    const moved = new Map(), lost = new Set(), move = of => moved.set(of, (moved.get(of) ?? 0) + 1);
    let turns = 0;
    const lines = (list, at) => list.every(s => line(s, at));
    function line(s, at) { // False where the loop is left
        const of = it[s.what], worth = () => (s.value.of ? (at[s.value.of] ?? no()) + s.value.plus : s.value.n);
        switch (s.k) {
        case "set":
            if (s.i >= of.length) no();
            of[s.i] = worth();
            if (has.setStops && s.what !== "three" && !has.arrays?.includes(s.what)) move(of);
            return true;
        case "add": of.push(worth()); move(of); return true;
        case "cut": if (!of.length) no(); of.pop(); move(of); return true;
        case "clear": if (Array.isArray(of)) of.length = 0; else { if (of.size) lost.add(of); of.clear(); } move(of); return true;
        case "give":
            if (has.given === "same") {
                if (Array.isArray(of)) { if (of.length !== s.items.length) move(of); of.splice(0, of.length, ...s.items); }
                else no();
            } else it[s.what] = s.what === "by" ? new Map(s.items) : s.what === "tags" ? new Set(s.items) : [...s.items];
            return true;
        case "put": case "tag":
            if (!of.has(s.key)) { if (!has.ordered && lost.has(of)) no(); move(of); }
            s.k === "put" ? of.set(s.key, worth()) : of.add(s.key);
            return true;
        case "drop": if (of.delete(s.key)) { lost.add(of); if (!has.dropsGoOn) move(of); } return true;
        case "if": return (at[s.of + (s.map ? "key" : "")] ?? at[s.of]) !== s.is || lines(s.body, at);
        case "stop": return false;
        case "say": return true;
        case "loop": {
            const stops = (s.what === "by" ? has.mapSized : has.sized) !== "live", before = moved.get(of);
            for (const one of of) {
                if (++turns > 40 || (has.keysOnly && s.what === "by" && !it.by.has(one[0]))) no();
                if (!lines(s.body, s.what === "by" ? { ...at, [s.v]: has.keysOnly ? it.by.get(one[0]) : one[1], [s.v + "key"]: one[0] } : { ...at, [s.v]: one })) break;
                if (stops && moved.get(of) !== before) no();
            }
            return true;
        }
        }
        throw Error(s.k);
    }
    try {
        lines(go, {});
        return true;
    } catch (e) {
        if (e !== NO) throw e;
        return false;
    }
}
const NO = Symbol("it says nothing certain");

// ---- Each language's writer ----

const written = (go, pad, step, table) => {
    const lines = (list, pad) => list.flatMap(s => {
        const deeper = body => (body.length ? lines(body, pad + step) : table.empty ? [pad + step + table.empty] : []);
        const on = s.who === "other" ? table.other : table.own, worth = s.value && (s.value.of ? `${table.name(s.value.of)} + ${s.value.plus}` : String(s.value.n));
        switch (s.k) {
        case "if": return [pad + table.if(s.map ? table.key(s.of) : table.name(s.of), s.is), ...deeper(s.body), ...table.end(pad)];
        case "stop": return [pad + table.stop];
        case "say": return [pad + table.say(s.v, s.map)];
        case "loop": return [...table.loop(s.v, on, s.what).map((l, i) => (i ? pad + step : pad) + l), ...deeper(s.body), ...table.end(pad)];
        }
        const args = { set: () => [s.i, worth], add: () => [worth], put: () => [s.key, worth], tag: () => [s.key], drop: () => [s.key], cut: () => [], clear: () => [], give: () => [] }[s.k]();
        if (s.by === "method" && s.k !== "give") return [pad + table.call(on, table.method(s.k, s.what), args)];
        return [pad + table.change(s.k, on, s.what, args, s.items)];
    });
    return lines(go, pad).join("\n");
};

const METHODS = [["set", "all"], ["set", "few"], ["set", "three"], ["add", "all"], ["add", "few"], ["cut", "all"], ["cut", "few"], ["clear", "all"], ["clear", "few"], ["clear", "by"], ["clear", "tags"],
    ["put", "by"], ["tag", "tags"], ["drop", "by"], ["drop", "tags"]];
const mapsOf = list => new Set(list.flatMap(s => [...(s.k === "loop" && s.what === "by" ? [s.v] : []), ...(s.body ? mapsOf(s.body) : [])]));
const upper = name => name[0].toUpperCase() + name.slice(1);
const PARAMS = { set: ["i", "v"], add: ["v"], put: ["k", "v"], tag: ["k"], drop: ["k"], cut: [], clear: [] };
const used = (go, k, what) => JSON.stringify(go).includes(`"what":"${what}","by":"method"`) && new RegExp(`"k":"${k}","who":"\\w+","what":"${what}","by":"method"`).test(JSON.stringify(go));

/** C#: `few` is an array there, and `three` one of a fixed length. */
export function csharp({ go }) {
    const maps = mapsOf(go);
    const change = (k, on, what, args, items) => ({
        set: () => `${on}${what}[${args[0]}] = ${args[1]};`,
        add: () => `${on}${what}.Add(${args[0]});`,
        cut: () => `${on}${what}.RemoveAt(${on}${what}.Count - 1);`,
        clear: () => `${on}${what}.Clear();`,
        put: () => `${on}by[${args[0]}] = ${args[1]};`,
        tag: () => `${on}tags.Add(${args[0]});`,
        drop: () => `${on}${what}.Remove(${args[0]});`,
        give: () => `${on}${what} = ${{ all: () => `new List<int> { ${items.join(", ")} }`, few: () => `new int[] { ${items.join(", ")} }`,
            by: () => `new Dictionary<int, int> { ${items.map(([k, v]) => `[${k}] = ${v}`).join(", ")} }`, tags: () => `new HashSet<int> { ${items.join(", ")} }` }[what]()};`,
    })[k]();
    const text = written(go, "        ", "    ", {
        own: "", other: "other.", name: v => (maps.has(v) ? `${v}.Value` : v), key: v => `${v}.Key`, end: pad => [pad + "}"], stop: "break;",
        if: (a, b) => `if (${a} == ${b}) {`, say: (v, map) => `Say($"${v} ${map ? `{${v}.Key} {${v}.Value}` : `{${v}}`}");`,
        loop: (v, on, what) => [`foreach (var ${v} in ${on}${what}) {`], call: (on, name, args) => `${on}${name}(${args.join(", ")});`, method: (k, what) => upper(k) + upper(what), change,
    });
    return `public class It
{
    public List<int> all = new List<int> { 1, 2, 3 };
    public int[] few = new int[] { 4, 5, 6 };
    [Length(3)] public int[] three = new int[] { 7, 8, 9 };
    public Dictionary<int, int> by = new Dictionary<int, int> { [1] = 10, [2] = 20, [3] = 30 };
    public HashSet<int> tags = new HashSet<int> { 1, 2, 3 };
    It other;
${METHODS.filter(([k, what]) => used(go, k, what)).map(([k, what]) => `    public void ${upper(k)}${upper(what)}(${PARAMS[k].map(p => "int " + p).join(", ")}) { ${change(k, "", what, PARAMS[k])} }\n`).join("")}    void Run()
    {
        other = this;
${text}
        foreach (var x in all) Say($"all {x}");
        foreach (var x in few) Say($"few {x}");
        foreach (var x in three) Say($"three {x}");
        foreach (var x in by) Say($"by {x.Key} {x.Value}");
        foreach (var x in tags) Say($"tags {x}");
    }
}
`;
}

/** GDScript, with no `three` and no `tags`. */
export function gdscript({ go }) {
    const change = (k, on, what, args, items) => ({
        set: () => `${on}${what}[${args[0]}] = ${args[1]}`,
        add: () => `${on}${what}.append(${args[0]})`,
        cut: () => `${on}${what}.pop_back()`,
        clear: () => `${on}${what}.clear()`,
        put: () => `${on}by[${args[0]}] = ${args[1]}`,
        drop: () => `${on}by.erase(${args[0]})`,
        give: () => `${on}${what} = ${what === "by" ? `{${items.map(([k, v]) => `${k}: ${v}`).join(", ")}}` : `[${items.join(", ")}]`}`,
    })[k]();
    const text = written(go, "\t", "\t", {
        own: "", other: "other.", name: v => v, key: v => `${v}key`, end: () => [], stop: "break", empty: "pass",
        if: (a, b) => `if ${a} == ${b}:`, say: (v, map) => `print("${v} ", ${map ? `${v}key, " ", ` : ""}${v})`,
        loop: (v, on, what) => (what === "by" ? [`for ${v}key: int in ${on}by:`, `var ${v}: int = ${on}by[${v}key]`] : [`for ${v}: int in ${on}${what}:`]),
        call: (on, name, args) => `${on}${name}(${args.join(", ")})`, method: (k, what) => `${k}_${what}`, change,
    });
    return `var all: Array[int] = [1, 2, 3]
var few: Array[int] = [4, 5, 6]
var by: Dictionary[int, int] = {1: 10, 2: 20, 3: 30}
var other: It
${METHODS.filter(([k, what]) => used(go, k, what)).map(([k, what]) => `func ${k}_${what}(${PARAMS[k].map(p => p + ": int").join(", ")}) -> void:\n\t${change(k, "", what, PARAMS[k])}\n`).join("")}func go() -> void:
	other = self
${text}
	for x in all:
		print("all ", x)
	for x in few:
		print("few ", x)
	for x in by:
		print("by ", x, " ", by[x])
`;
}

/** TypeScript, with no `three`. */
export function typescript({ go }) {
    const change = (k, on, what, args, items) => ({
        set: () => `${on}${what}[${args[0]}] = ${args[1]};`,
        add: () => `${on}${what}.push(${args[0]});`,
        cut: () => `${on}${what}.pop();`,
        clear: () => (what === "by" || what === "tags" ? `${on}${what}.clear();` : `${on}${what}.length = 0;`),
        put: () => `${on}by.set(${args.join(", ")});`,
        tag: () => `${on}tags.add(${args[0]});`,
        drop: () => `${on}${what}.delete(${args[0]});`,
        give: () => `${on}${what} = ${what === "by" ? `new Map([${items.map(([k, v]) => `[${k}, ${v}]`).join(", ")}])` : what === "tags" ? `new Set([${items.join(", ")}])` : `[${items.join(", ")}]`};`,
    })[k]();
    const text = written(go, "        ", "    ", {
        own: "this.", other: "other.", name: v => v, key: v => `${v}key`, end: pad => [pad + "}"], stop: "break;",
        if: (a, b) => `if (${a} === ${b}) {`, say: (v, map) => `this.out.push(\`${v} ${map ? `\${${v}key} ` : ""}\${${v}}\`);`,
        loop: (v, on, what) => [`for (const ${what === "by" ? `[${v}key, ${v}]` : v} of ${on}${what}) {`], call: (on, name, args) => `${on}${name}(${args.join(", ")});`, method: (k, what) => k + upper(what), change,
    });
    return `export class It extends Simulated {
    out: string[] = []; other: It | null = null;
    all: i32[] = [1, 2, 3]; few: i32[] = [4, 5, 6]; by: Map<i32, i32> = new Map(); tags: Set<i32> = new Set([1, 2, 3]);
${METHODS.filter(([k, what]) => used(go, k, what)).map(([k, what]) => `    ${k}${upper(what)}(${PARAMS[k].map(p => p + ": i32").join(", ")}) { ${change(k, "this.", what, PARAMS[k])} }\n`).join("")}    @on(Events.Spawned) run() {
        this.other = this;
        this.by.set(1, 10); this.by.set(2, 20); this.by.set(3, 30);
        const other = this.other;
${text}
        for (const x of this.all) this.out.push(\`all \${x}\`);
        for (const x of this.few) this.out.push(\`few \${x}\`);
        for (const [k, x] of this.by) this.out.push(\`by \${k} \${x}\`);
        for (const x of this.tags) this.out.push(\`tags \${x}\`);
    }
}
`;
}

/** Unreal's C++, whose array stays the same one, whatever it's given. */
export function unreal({ go }) {
    const maps = mapsOf(go), field = what => (what === "tags" ? "Marks" : upper(what)); // (An Actor has Tags of its own)
    const change = (k, on, what, args, items) => ({
        set: () => `${on}${field(what)}[${args[0]}] = ${args[1]};`,
        add: () => `${on}${field(what)}.Add(${args[0]});`,
        cut: () => `${on}${field(what)}.RemoveAt(${on}${field(what)}.Num() - 1);`,
        clear: () => `${on}${field(what)}.Empty();`,
        put: () => `${on}By.Add(${args.join(", ")});`,
        tag: () => `${on}Marks.Add(${args[0]});`,
        drop: () => `${on}${field(what)}.Remove(${args[0]});`,
        give: () => `${on}${field(what)} = {${items.join(", ")}};`,
    })[k]();
    const text = written(go, "", "\t", {
        own: "", other: "Other->", name: v => (maps.has(v) ? `${upper(v)}.Value` : upper(v)), key: v => `${upper(v)}.Key`, end: pad => [pad + "}"], stop: "break;",
        if: (a, b) => `if (${a} == ${b}) {`, say: (v, map) => (map ? `Say(${upper(v)}.Key); Say(${upper(v)}.Value);` : `Say(${upper(v)});`),
        loop: (v, on, what) => [`for (${what === "by" ? "auto" : "int32"} ${upper(v)} : ${on}${field(what)}) {`], call: (on, name, args) => `${on}${name}(${args.join(", ")});`, method: (k, what) => upper(k) + upper(what), change,
    });
    return `// class
UPROPERTY() AIt* Other = nullptr;
UPROPERTY() TArray<int32> All = {1, 2, 3};
UPROPERTY() TArray<int32> Few = {4, 5, 6};
UPROPERTY() TMap<int32, int32> By;
UPROPERTY() TSet<int32> Marks;
${METHODS.filter(([k, what]) => used(go, k, what)).map(([k, what]) => `void ${upper(k)}${upper(what)}(${PARAMS[k].map(p => "int32 " + upper(p)).join(", ")}) { ${change(k, "", what, PARAMS[k].map(upper))} }\n`).join("")}// run
Other = this;
By.Add(1, 10); By.Add(2, 20); By.Add(3, 30);
Marks.Add(1); Marks.Add(2); Marks.Add(3);
${text}
Say(1000);
for (int32 X : All) Say(X);
for (int32 X : Few) Say(X);
for (const auto& P : By) { Say(P.Key); Say(P.Value); }
for (int32 X : Marks) Say(X);
`;
}
