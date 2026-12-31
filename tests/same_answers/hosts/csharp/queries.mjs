// C# programs of LINQ. In half of the queries the lambdas change what the code around them reads: `Note` counts each time one
// runs and keeps in what order, `Hit` changes `hp`. Those are of the steps and ends that run each lambda once for each row
// that comes that far, in every .NET (compiler/csharp/Lowering/Lowerer.Linq.Changing.cs); any other is refused, and the ones
// here only read (`Look`, `hp`). A query runs where it stands in its line, and not at all where the line doesn't get to it.
import { randomOf } from "../../generate.mjs";

export function source({ xs, ys, lines }) {
    return `public class It
{
    public List<int> xs = new List<int> { ${xs.join(", ")} }, ys = new List<int> { ${ys.join(", ")} };
    public int hp = 5, calls, order, acc;
    int Note(int tag, int v) { order = (order * 31 + tag * 7 + v) % 99991; calls++; return v; }
    static int Look(int tag, int v) => (v * 5 + tag * 7) % 13;
    int Hit(int by) { hp = (hp + by) % 97; return hp; }
    List<int> Made(int n) { calls++; return new List<int> { n, hp, n + 2 }; }
    static int Join(int a, int b, int c) => a * 100 + b * 10 + c;
    void Run()
    {
        int r = 0;
${lines.map(l => [...l, 'Say($"{r} {hp} {calls} {order} {acc}");'].map(t => "        " + t).join("\n")).join("\n")}
    }
}
`;
}

// Less of a program: without some of its lines
export function smaller(body) {
    const { lines } = body, out = [];
    for (let size = lines.length >> 1; size >= 1; size >>= 1)
        for (let from = 0; from < lines.length; from += size) out.push({ ...body, lines: [...lines.slice(0, from), ...lines.slice(from + size)] });
    for (const which of ["xs", "ys"])
        for (let i = 0; i < body[which].length && body[which].length > 1; i++) out.push({ ...body, [which]: body[which].filter((_, k) => k !== i) });
    return out.filter(b => b.lines.length);
}

export function queries(seed, count) {
    return Array.from({ length: count }, (_, i) => ({ name: "Q" + i, seed: seed + i, body: program(randomOf(seed + i)) }));
}

function program(pick) {
    const chance = p => pick(100) < p, one = list => list[pick(list.length)];
    let names = 0;
    // Whether the lambdas of the query being written may change something. One in the lambda of one that may not, may not either
    let loud = true;
    const query = (depth, write) => { const was = loud; loud = (depth === 0 || loud) && chance(50); const text = write(); loud = was; return text; };
    const order = depth => `.${one(["OrderBy", "OrderByDescending"])}(${lambda(depth, e => `${chance(50) ? `${loud ? "Note" : "Look"}(8, ${e})` : e} * 7 % ${3 + pick(5)}`)})${!loud && chance(30) ? `.ThenBy(${lambda(depth, e => `${e} % 4`)})` : ""}`;
    const small = () => String(1 + pick(9));

    // A number worked out of `e`, a row
    function number(e, depth) {
        const which = pick(depth > 1 ? 8 : 10);
        if (which < 3) return `${loud ? "Note" : "Look"}(${1 + pick(5)}, ${e})`;
        if (which < 4) return loud ? `Hit(${e})` : `${e} - hp`;
        if (which < 5) return `${e} * ${small()}`;
        if (which < 6) return `${e} + hp`;
        if (which < 7) return `${e} % ${2 + pick(3)}`;
        if (which < 8) return e;
        return `${e} + ${value(depth + 1)}`;
    }
    const test = (e, depth) => (depth < 2 && chance(12) ? truth(depth + 1) : `${number(e, depth)} ${one([">", "<", "!=", ">="])} ${chance(70) ? small() : "hp"}`);
    const lambda = (depth, body) => { const e = "abcdefgh"[names++ % 8] + (names > 8 ? Math.floor((names - 1) / 8) : ""); return `${e} => ${body(e, depth)}`; };

    const spread = text => /\.(Append|Prepend|SelectMany|Concat|Union|DefaultIfEmpty|Chunk|Join)\([^]*$/.test(text);
    // (A list some code makes is a change too, where a lambda that may not has a query of it)
    const other = depth => one(["ys", depth && !loud ? "xs" : `Made(${small()})`]);

    // A sequence of numbers
    function sequence(depth) {
        let text = one(["xs", "xs", "ys", "xs", depth ? "ys" : `Made(${small()})`]);
        for (let i = pick(depth ? 2 : 4); i > 0; i--) {
            const step = one(loud ? ["Where", "Where", "Select", "Select", "Take", "TakeWhile", "SkipWhile"] : ["Where", "Where", "Select", "Select", "Take", "Skip", "TakeWhile", "SkipWhile", "Distinct", "Append", "Prepend", "SelectMany", "Zip", "Concat", "Union", "Except", "Intersect", "DefaultIfEmpty", "Chunk", "Join", "GroupBy", "Reverse"]);
            // (Two of these in one query are refused)
            if (["Append", "Prepend", "SelectMany", "Concat", "Union", "DefaultIfEmpty", "Chunk", "Join"].includes(step) && spread(text)) continue;
            if (step === "Where" || step === "TakeWhile" || step === "SkipWhile") text += `.${step}(${lambda(depth, test)})`;
            else if (step === "Select") text += `.Select(${lambda(depth, number)})`;
            else if (step === "Take" || step === "Skip") text += `.${step}(${1 + pick(4)})`;
            else if (step === "Append" || step === "Prepend") text += `.${step}(${small()})`;
            else if (step === "Distinct") text += ".Distinct()";
            else if (step === "Zip") text += `.Zip(ys, (m, n) => Look(6, m) + n)`;
            else if (step === "SelectMany") text += ".SelectMany(o => ys, (o, y) => o * 3 + Look(7, y))";
            else if ((step === "Concat" || step === "Union") && /^\w+$/.test(text)) text += `.${step}(${other(depth)})`;
            else if (step === "Reverse" && /^\w+$/.test(text)) text += ".AsEnumerable().Reverse()";
            else if (step === "Except" || step === "Intersect") text += `.${step}(${other(depth)})`;
            else if (step === "DefaultIfEmpty") text += `.DefaultIfEmpty(${small()})`;
            else if (step === "Chunk") text += `.Chunk(${1 + pick(3)}).Select(c => c.Length * 5 + c[0])`;
            else if (step === "Join") text += `.Join(ys, l => Look(3, l) % 3, r => r % 3, (l, r) => l * 2 + r)`;
            else if (step === "GroupBy") text += `.GroupBy(k => Look(2, k) % 3).Select(g => g.Key * 20 + ${one(["g.Count()", "g.Sum()", "g.Sum(w => Look(4, w))", "g.First()"])})`;
        }
        return text;
    }
    // A number of a query
    const value = depth => query(depth, () => {
        const from = sequence(depth), one_ = f => `${from}.${f}(${lambda(depth, number)})`;
        switch (pick(12)) {
        case 0: return `${from}.Count(${lambda(depth, test)})`;
        case 1: case 2: return one_("Sum");
        case 3: return `${from}.FirstOrDefault(${lambda(depth, test)})`;
        case 4: return loud ? `${one(["xs", "ys"])}.Select(${lambda(depth, number)}).${one(["Max", "Min"])}(${lambda(depth, number)})` : `${from}.LastOrDefault(${lambda(depth, test)})`;
        case 5: return loud || spread(from) ? one_("Sum") : `${from}.Append(${small()}).${one(["Max", "Min"])}(${lambda(depth, number)})`;
        case 6: return `${from}.ToList().Count`;
        case 7: return `${from}.Aggregate(${small()}, (t, v) => (t * 3 + ${number("v", depth + 1)}) % 1000)`;
        case 8: return loud ? `${from}.FirstOrDefault()` : `${from}.ElementAtOrDefault(${pick(4)})`;
        case 9: return `${from}.Count()`;
        case 10: return loud ? one_("Sum") : `${one(["xs", "ys"])}${order(depth)}.${one(["First()", "Last()", "ToList()[1]"])}`;
        default: return one_("Sum");
        }
    });
    const truth = depth => query(depth, () => {
        const from = sequence(depth);
        return one([`${from}.Any(${lambda(depth, test)})`, `${from}.All(${lambda(depth, test)})`, loud ? `${from}.Where(${lambda(depth, test)}).Any()` : `${from}.Any()`, `${from}.Contains(${chance(50) || depth && !loud ? small() : `Note(9, ${small()})`})`]);
    });

    function line() {
        switch (pick(15)) {
        case 0: case 1: return [`r = ${value(0)};`];
        case 2: return [`r = hp + ${value(0)} + hp;`];
        case 3: return [`r = Hit(1) + ${value(0)};`];
        case 4: return [`r = Join(hp, ${value(0)}, Hit(2));`];
        case 5: return [`r = hp % 2 == 0 && ${truth(0)} ? 1 : 0;`];
        case 6: return [`r = hp % 3 == 0 ? ${value(0)} : ${value(0)};`];
        case 7: return [`r = (hp % 3) switch { 0 => ${value(0)}, 1 => 7, _ => ${value(0)} };`];
        case 8: { const n = "n" + names++; return [`var ${n} = ${value(0)};`, `r = ${n};`]; }
        case 9: return [`if (${truth(0)} || ${truth(0)}) r = 3;`, `else if (${truth(0)}) r = 4;`, `else r = 5;`];
        case 10: { const n = "turns" + names++; return [`int ${n} = 0;`, `while (${n}++ < 3 && ${truth(0)}) r += ${n};`]; }
        case 11: case 12: { const n = "v" + names++; return [`acc = 0;`, `foreach (var ${n} in ${query(0, () => sequence(0) + (chance(25) ? order(0) : ""))})`, `{`, `    acc = (acc * 3 + ${n} + hp) % 1000;`, ...(chance(30) ? [`    if (acc % 5 == 0) break;`] : []), ...(chance(30) ? [`    Hit(${n});`] : []), `}`]; }
        case 13: return [`acc += ${value(0)};`];
        default: { const n = "l" + names++; return [`var ${n} = ${query(0, () => sequence(0) + (chance(25) ? order(0) : ""))}.ToList();`, `r = ${n}.Count * 10 + (${n}.Count > 1 ? ${n}[1] : 0);`]; }
        }
    }
    const list = n => Array.from({ length: n }, () => 1 + pick(12));
    return { xs: list(4 + pick(3)), ys: list(2 + pick(3)), lines: Array.from({ length: 2 + pick(4) }, line) };
}
