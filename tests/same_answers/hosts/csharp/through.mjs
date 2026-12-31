// A table of C# programs whose code changes a collection while something goes through it: who goes through it (a
// `foreach`, a step or an end of a query, a list's own method), what is done to it, and by which name. .NET goes on over
// the first collection where a field is given another one, throws where most change the size, and sees an item that is set.
// The match says the same, or refuses the program. (What .NET throws at, a match may go on after.)
//
// The table is finite. A run takes some of it by its seed, and `--count 5000` takes all of it.
import { randomOf } from "../../generate.mjs";

// What can be done to each, where X is a name of it
const KINDS = {
    List: { type: "List<int>", size: "Count", first: "new List<int> { 1, 2, 3 }", does: { replace: "X = new List<int> { 7, 8, 9, 10 };", replaceShort: "X = new List<int> { 7 };",
        grow: "X.Add(9);", shrink: "X.RemoveAt(X.Count - 1);", clear: "X.Clear();", set: "X[2] = 50;", insert: "if (X.Count < 5) X.Insert(0, 6);" } },
    Array: { type: "int[]", size: "Length", first: "new int[] { 1, 2, 3 }", does: { replace: "X = new int[] { 7, 8, 9, 10 };", replaceShort: "X = new int[] { 7 };",
        set: "X[2] = 50;", turn: "System.Array.Reverse(X);" } },
    Dict: { type: "Dictionary<int, int>", size: "Count", first: "new Dictionary<int, int> { [1] = 1, [2] = 2, [3] = 3 }", does: { replace: "X = new Dictionary<int, int> { [7] = 7, [8] = 8 };",
        grow: "X[9] = 9;", shrink: "X.Remove(3);", clear: "X.Clear();", set: "X[3] = 50;" } },
    Set: { type: "HashSet<int>", size: "Count", first: "new HashSet<int> { 1, 2, 3 }", does: { replace: "X = new HashSet<int> { 7, 8 };", grow: "X.Add(9);", shrink: "X.Remove(3);", clear: "X.Clear();" } },
};

// Who goes through `xs`. DO(e) is the code that changes it, where e is 1, or 2 or 3 of DO2 and DO3: a statement in LOOPS,
// and the number e as well elsewhere. V is the number of the item x, and W that of y
const LOOPS = {
    each: "foreach (var x in xs) { DO(V) sum = sum * 10 + V; }",
    eachAfter: "foreach (var x in xs) { sum = sum * 10 + V; DO(V) }",
    eachBreak: "foreach (var x in xs) { sum = sum * 10 + V; if (V == 1) { DO(V) break; } }",
    eachWhere: "foreach (var x in xs.Where(y => W > 0)) { DO(V) sum = sum * 10 + V; }",
    eachSelect: "foreach (var z in xs.Select(y => W + 1)) { DO(sum + 1) sum = sum * 10 + z; }",
    eachReverse: "foreach (var x in REVERSED) { DO3(V) sum = sum * 10 + V; }",
    eachSkip: "foreach (var x in xs.Skip(1)) { DO2(V) sum = sum * 10 + V; }",
    eachTake: "foreach (var x in xs.Take(2)) { DO(V) sum = sum * 10 + V; }",
    eachOrder: "foreach (var x in xs.OrderBy(y => W)) { DO(V) sum = sum * 10 + V; }",
    eachList: "foreach (var x in xs.ToList()) { DO(V) sum = sum * 10 + V; }",
    eachArray: "foreach (var x in xs.ToArray()) { DO(V) sum = sum * 10 + V; }",
    eachConcat: "foreach (var x in xs.Concat(xs)) { DO(V) sum = sum * 10 + V; }",
    eachDistinct: "foreach (var x in xs.Distinct()) { DO(V) sum = sum * 10 + V; }",
    eachFrom: "foreach (var z in from y in xs where W > 0 select W) { DO(sum + 1) sum = sum * 10 + z; }",
    eachMany: "foreach (var z in xs.SelectMany(y => new[] { W, W + 1 })) { DO(sum + 1) sum = sum * 10 + z; }",
    eachTwo: "foreach (var x in xs) foreach (var y in xs) { DO(V * W) sum = (sum * 10 + V + W) % 100003; }",
    eachZip: "foreach (var z in xs.Zip(xs, (x, y) => V * 10 + W)) { DO(sum + 1) sum = (sum * 10 + z) % 100003; }",
};
const LIST_LOOPS = { forEach: "xs.ForEach(x => { DO(V) sum = sum * 10 + V; });" };
const DICT_LOOPS = {
    keys: "foreach (var x in xs.Keys) { DO(x) sum = sum * 10 + x; }",
    values: "foreach (var x in xs.Values) { DO(x) sum = sum * 10 + x; }",
    keysCopy: "foreach (var x in xs.Keys.ToList()) { DO(x) sum = sum * 10 + x; }",
    valuesCopy: "foreach (var x in xs.Values.ToArray()) { DO(x) sum = sum * 10 + x; }",
};

const told = (sequences, as = q => `foreach (var z in ${q}) sum = (sum * 10 + z) % 100003;`) => Object.fromEntries(Object.entries(sequences).map(([name, q]) => [name, as(q)]));
const number = q => `sum = ${q};`;
const QUERIES = {
    ...told({
        selectList: "xs.Select(x => DO(V)).ToList()",
        selectArray: "xs.Select(x => DO(V)).ToArray()",
        whereList: "xs.Where(x => DO(V) > 0).Select(x => V).ToList()",
        takeWhile: "xs.TakeWhile(x => DO(V) > 0).Select(x => V).ToList()",
        skipWhile: "xs.SkipWhile(x => DO(V) > 1).Select(x => V).ToList()",
        takeSelect: "xs.Take(3).Select(x => DO(V)).ToList()",
        selectTake: "xs.Select(x => DO(V)).Take(2).ToList()",
        selectWhere: "xs.Select(x => DO(V)).Where(y => y > 1).ToList()",
        from: "(from x in xs let y = DO(V) where y > 0 select y).ToList()",
        fromLet: "(from x in xs let y = DO(V) select V).ToList()",
        toSet: "xs.Select(x => DO(V)).ToHashSet()",
        eachOfSelect: "xs.Select(x => DO(V))",
        orderEnd: "xs.OrderBy(x => DO(V)).Select(x => V).ToList()",
        skipSelect: "xs.Skip(1).Select(x => DO2(V)).ToList()",
        reverseSelect: "REVERSED.Select(x => DO3(V)).ToList()",
        concat: "xs.Concat(xs).Select(x => DO(V)).ToList()",
        many: "xs.SelectMany(x => new[] { DO(V), 1 }).ToList()",
    }),
    ...told({
        sum: "xs.Sum(x => DO(V))",
        count: "xs.Count(x => DO(V) > 0)",
        any: "xs.Any(x => DO(V) > 2) ? 1 : 0",
        all: "xs.All(x => DO(V) > 0) ? 1 : 0",
        min: "xs.Min(x => DO(V))",
        max: "xs.Max(x => DO(V))",
        first: "xs.Select(x => DO(V)).First(y => y > 1)",
        firstOr: "xs.Select(x => DO(V)).FirstOrDefault(y => y > 1)",
        firstIn: "xs.Where(x => DO(V) > 1).Select(x => V).First()",
        aggregate: "xs.Aggregate(0, (t, x) => t * 10 + DO(V))",
        average: "(int)(xs.Average(x => DO(V)) * 100)",
        selectSum: "xs.Select(x => DO(V)).Sum()",
        selectCount: "xs.Where(x => DO(V) > 0).Count()",
        contains: "xs.Select(x => DO(V)).Contains(3) ? 1 : 0",
        toDict: "xs.ToDictionary(x => V, x => DO(V)).Count",
        last: "xs.Select(x => DO(V)).Last()",
    }, number),
};
const LIST_METHODS = {
    ...told({ findAll: "xs.FindAll(x => DO(V) > 0)", convertAll: "xs.ConvertAll(x => DO(V))" }),
    ...told({
        exists: "xs.Exists(x => DO(V) > 2) ? 1 : 0",
        find: "xs.Find(x => DO(V) > 1)",
        findIndex: "xs.FindIndex(x => DO(V) > 2)",
        findLast: "xs.FindLast(x => DO3(V) > 0)",
        lastIndex: "xs.FindLastIndex(x => DO3(V) > 0)",
        removeAll: "xs.RemoveAll(x => DO(V) == 2)",
        trueForAll: "xs.TrueForAll(x => DO(V) > 0) ? 1 : 0",
    }, number),
    sort: "xs.Sort((x, y) => DO(V) - DO(W));",
};
const SET_METHODS = told({ removeWhere: "xs.RemoveWhere(x => DO(V) == 2)" }, number);
const DICT_QUERIES = { ...told({ keysList: "xs.Keys.Select(x => DO(x)).ToList()" }), ...told({ valuesSum: "xs.Values.Sum(x => DO(x))" }, number) };

const WHO = {
    List: [{ ...LOOPS, ...LIST_LOOPS }, { ...QUERIES, ...LIST_METHODS }],
    Array: [LOOPS, QUERIES],
    Dict: [{ ...LOOPS, ...DICT_LOOPS }, { ...QUERIES, ...DICT_QUERIES }],
    Set: [LOOPS, { ...QUERIES, ...SET_METHODS }],
};

// By which name the code changes it: `xs` where it stands, or in a lambda's block (here); a local; `xs` in a method; a
// local handed to a method; another field; or it changes another collection of that type (apart)
const NAMES = { here: "xs", local: "b", method: "xs", handed: "b", field: "b", apart: "c" };

function made(kind, who, does, by) {
    const loop = who in WHO[kind][0];
    if (by === "local" && !loop) return false; // (a method sees no local, and a lambda's block is `here`)
    if (by === "here" && !loop && (/^from/.test(who) || who === "sort")) return false; // (no lambda to write a block in)
    // Where the other name is given another collection, nothing here is touched: one of each is enough
    if ((by === "apart" || /^replace/.test(does) && NAMES[by] === "b") && !["each", "selectList"].includes(who)) return false;
    return !(/^remove/.test(who) && /grow|insert/.test(does));
}

const TABLE = Object.keys(KINDS).flatMap(kind => WHO[kind].flatMap(Object.keys).flatMap(who => Object.keys(KINDS[kind].does)
    .flatMap(does => Object.keys(NAMES).filter(by => made(kind, who, does, by)).map(by => ({ kind, who, does, by })))));

export function through(seed, count) {
    const pick = randomOf(seed), left = TABLE.map(body => ({ name: `Thru_${body.kind}_${body.who}_${body.does}_${body.by}`, seed, body }));
    if (count >= left.length) return left;
    return Array.from({ length: count }, () => left.splice(pick(left.length), 1)[0]);
}

// `x => DO(V) > 0` as a block: `x => { if (V == 1) { xs.Add(9); } return V > 0; }`
function asBlock(text, change) {
    const at = text.lastIndexOf("=> ", text.search(/DO\d?\(/)) + 3;
    let end = at;
    for (let deep = 0; end < text.length; end++) {
        if ("([{".includes(text[end])) deep++;
        else if (deep === 0 && ")],".includes(text[end])) break;
        else if (")]}".includes(text[end])) deep--;
    }
    const body = text.slice(at, end), [, turn, item] = /DO(\d?)\((\w+)\)/.exec(body);
    return `${text.slice(0, at)}{ if (${item} == ${turn || 1}) { ${change} } return ${body.replace(/DO\d?\((\w+)\)/g, "$1")}; }${text.slice(end)}`;
}

export function source({ kind, who, does, by }) {
    const { type, size, first, does: ways } = KINDS[kind], loop = who in WHO[kind][0], item = kind === "Dict" ? ".Key" : "";
    const change = ways[does].replaceAll("X", NAMES[by]), handed = by === "handed", turns = new Set();
    let text = (WHO[kind][0][who] ?? WHO[kind][1][who]).replace("REVERSED", kind === "List" ? "xs.AsEnumerable().Reverse()" : "xs.Reverse()");
    if (by === "here" && !loop) text = asBlock(text, change);
    text = text.replace(/\bV\b/g, "x" + item).replace(/\bW\b/g, "y" + item);
    if (loop && (by === "here" || by === "local")) text = text.replace(/DO(\d?)\((.*?)\)/g, (_, turn, e) => `if (${e} == ${turn || 1}) { ${change} }`);
    else text = text.replace(/DO(\d?)\((.*?)\)/g, (_, turn, e) => (turns.add(turn || "1"), `Do${turn}(${e}${handed ? ", b" : ""})${loop ? ";" : ""}`));
    const lines = [
        `public ${type} xs = ${first};`,
        ...(by === "apart" ? [`public ${type} c = ${first};`] : by === "field" ? [`public ${type} b;`] : []),
        "int sum;",
        ...[...turns].map(turn => `int Do${turn === "1" ? "" : turn}(int x${handed ? `, ${type} b` : ""}) { if (x == ${turn}) { ${change} } return x; }`),
        "void Run()",
        "{",
        ...(by === "local" || handed ? ["    var b = xs;"] : by === "field" ? ["    b = xs;"] : []),
        "    " + text,
        `    Say($"{sum} {xs.${size}}");`,
        "}",
    ];
    return `public class It\n{\n${lines.map(l => "    " + l).join("\n")}\n}\n`;
}
