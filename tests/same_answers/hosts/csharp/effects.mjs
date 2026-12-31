// Where a call can stand in C#, for effects.mjs. In both of C#'s front ends.
import { effects } from "../../effects.mjs";

const source = places => `public enum ItKind { None, One, Two, Three }
public struct ItPair
{
    public int a, b;
    public ItPair(int a, int b) { this.a = a; this.b = b; }
    public int Sum(int more) => a + b * 2 + more;
    public void Raise(int by) { a += by; }
    public static ItPair operator +(ItPair x, ItPair y) => new ItPair(x.a + y.a, x.b + y.b);
    public static ItPair operator -(ItPair x) => new ItPair(-x.a, -x.b);
}
public class ItGate
{
    public int age, shots;
    public bool open;
    public ItPair pair;
    public ItGate other;
    public List<int> marks = new List<int>();
    public int? may;
    public int Size { get => shots; set { shots = value + 1; } }
    public int Raise(int by, int more = 2) { age += by; return age + more; }
    public bool Is(int size) => shots == size;
    public void Reset() { age = 2; Size = 2; open = false; pair = default; other = null; may = 3; marks = new List<int> { 6, 5, 4 }; }
}
public class It
{
    public int trace, n, r;
    public string s;
    public bool b;
    public ItKind kind;
    public ItPair pair;
    public int[] array = { 7, 8, 9 };
    public List<int> list = new List<int>();
    public Dictionary<int, int> map = new Dictionary<int, int>();
    public HashSet<int> set = new HashSet<int>();
    public Queue<int> queue = new Queue<int>();
    public Stack<int> stack = new Stack<int>();
    public ItGate gate, near;
    int Bump(int k) { trace = trace % 10000000 * 10 + k; n++; return k; }
    bool Fire(int k) { Bump(k); return k % 2 == 1; }
    string Name(int k) { Bump(k); return "n" + k; }
    ItKind Kind(int k) { Bump(k); return (ItKind)(k % 4); }
    ItPair Two(int k) { Bump(k); return new ItPair(k, k + 1); }
    int? Maybe(int k) { Bump(k); return k % 2 == 1 ? k : null; }
    ItGate Pick(int k) { Bump(k); return gate; }
    ItGate Found(int k) { Bump(k); return k % 2 == 1 ? gate : null; }
    int Mix(int a, int b, int c = 3) => a * 100 + b * 10 + c;
    void Take(int from, out int to) { to = from + 1; }
    void Grow(ref int what, int by) { what += by; }
${places.map(({ name, members, lines }) => `${members && members + "\n"}    int Go${name}()\n    {\n${lines.replace(/^(?=.)/gm, "        ")}\n        return r;\n    }`).join("\n")}
    void Reset()
    {
        trace = n = r = 0;
        s = "";
        b = false;
        kind = ItKind.None;
        pair = default;
        array = new int[] { 7, 8, 9 };
        list = new List<int> { 5, 6, 7 };
        map = new Dictionary<int, int> { [1] = 10, [2] = 20, [3] = 30 };
        set = new HashSet<int> { 1, 2 };
        queue.Clear();
        queue.Enqueue(1);
        queue.Enqueue(2);
        stack.Clear();
        stack.Push(3);
        stack.Push(4);
        gate.Reset();
    }
    void Tell(string name, int got)
    {
        Say($"{name} {trace} {n} {got} {r} [{s}] {(b ? 1 : 0)} {(int)kind} {pair.a} {pair.b}");
        Say($"{name} {array[0]} {array[1]} {array[2]} {gate.age} {gate.shots} {(gate.open ? 1 : 0)} {gate.pair.a} {gate.pair.b} {(gate.other == null ? 0 : 1)} {gate.may ?? -1}");
        int all = list.Count, marks = gate.marks.Count, some = map.Count, items = set.Count * 100 + queue.Count * 10 + stack.Count;
        foreach (var x in list) all = (all * 11 + x) % 99991;
        foreach (var x in gate.marks) marks = (marks * 11 + x) % 99991;
        for (int i = 0; i < 20; i++) some = (some * 11 + (map.ContainsKey(i) ? map[i] : 0)) % 99991;
        for (int i = 0; i < 20; i++) items = (items * 3 + (set.Contains(i) ? 1 : 0)) % 99991;
        Say($"{name} {all} {marks} {some} {items}");
    }
    void Run()
    {
        gate = near = GetComponent<ItGate>();
${places.map(({ name }) => `        Reset();\n        Tell("${name}", Go${name}());`).join("\n")}
    }
}
`;

const calls = {
    int: ["Bump(@)", "n", "trace", "(r = Bump(@))", "(r += Bump(@))", "n++", "gate.age"],
    plain: ["n"],
    bool: ["Fire(@)", "n > 1", "(b = Fire(@))"],
    text: ["Name(@)", "s"],
    kind: ["Kind(@)"],
    pair: ["Two(@)", "pair"],
    maybe: ["Maybe(@)"],
    gate: ["Pick(@)", "gate"],
    found: ["Found(@)"],
    line: ["Bump(@);", "n++;", "r = Bump(@);"],
};

// What the calls change, and an object that no call gives
const reads = { int: ["trace", "1"], plain: ["this.trace", "list[n % 3]", "this.array[n % 3]", "near.age", "near.marks[n % 3]", "this.pair.a"], bool: ["(trace != 1)"], text: ["$\"n{trace}\""], pair: ["new ItPair(trace, n)"], maybe: ["near.may"], gate: ["near", "(n == 0 ? near : near.other)"], found: ["near"] };

const nothing = { found: "Found(@ * 2)" };

const shows = {
    int: "r = #int;",
    plain: "r = #plain;",
    bool: "b = #bool;",
    text: "s = #text;",
    kind: "kind = #kind;",
    pair: "pair = #pair;",
    maybe: "r = #maybe ?? 77;",
    gate: "r = #gate.age;",
    found: "r = #found == null ? 1 : 2;",
};

const places = {
    int: [
        "#int + #int", "#int - #int * #int", "-#int", "~#int", "#int / #int", "#int << #int % 4", "(#int)", "(int)(#int * 0.5f)",
        "#bool ? #int : #int", "Mix(#int, #int)", "Mix(#int, #int, #int)", "Mix(b: #int, a: #int)", "Mix(c: #int, b: #int, a: 4)",
        "array[#int % 3]", "list[#int % 3]", "map[#int % 3 + 1]", "array[^(#int % 3 + 1)]", "list[^(#int % 3 + 1)]",
        "(r = #int)", "(r += #int)", "(array[#int % 3] = #int)", "array[#int % 3]++", "++list[#int % 3]", "list[#int % 3] += #int", "?#gate.age++",
        "#gate.age", "#gate.Raise(#int)", "#gate.Raise(#int, #int)", "#gate.Raise(more: #int, by: #int)", "#gate.Size", "#gate.marks[#int % 3]", "#gate.marks.Count", "#gate.pair.a",
        "#pair.a", "#pair.Sum(#int)", "new ItPair(#int, #int).Sum(#int)", "new ItPair { a = #int, b = #int }.b", "(#pair + #pair).a", "(-#pair).b",
        "(#found?.age ?? #int)", "(#found?.may ?? #int)", "?((int?)#int).Value", "?++#gate.age", "(#found?.Raise(#int) ?? #int)", "(#maybe ?? #int)", "#maybe.GetValueOrDefault(#int)", "#maybe.GetValueOrDefault()", "(#found ?? #gate).age",
        "(#found?.marks[#int % 3] ?? 1)", "(#found?.pair.a ?? 1)", "(#found?.marks.Count ?? 1)",
        "#int switch { 1 => #int, 2 => #int, _ => #int }", "?#int switch { > 1 when #bool => #int, _ => #int }", "?#pair switch { { a: 1 } => #int, _ => 4 }", "?#pair switch { var x => x.a }",
        "?(#int, #int) switch { (1, 2) => #int, _ => 4 }", "#kind switch { ItKind.One => #int, _ => #int }", "(#int is var y ? y : 3)", "(#int is int z && #bool ? z : 3)", "(n is int z && n > #int ? z : 3)",
        "#text.Length", "#text.IndexOf(#text)", "?int.Parse(\"4\" + #int)", "(int)#kind", "(#int, #int).Item2",
        "System.Math.Max(#int, #int)", "System.Math.Min(#int, #int)", "System.Math.Abs(#int)", "System.Math.Clamp(#int, #int, #int + 9)", "System.Math.Sign(#int)",
        "new List<int> { #int, #int }.Count", "new List<int>(#int).Count", "new int[#int].Length", "new[] { #int, #int }[1]", "new int[] { #int, #int }.Length",
        "list.IndexOf(#int)", "?list.Count(x => x > #int)", "?list.Sum(x => x + #int)", "?list.Where(x => x > #int).Count()", "?list.FirstOrDefault(x => x == #int)", "?list.Select(x => x * #int).Sum()", "?list.Take(#int).Sum()", "?list.Skip(#int).Count()", "list.ElementAt(#int % 3)", "?list.Max(x => x - #int)",
        "?list.FindIndex(x => x > #int)", "?list.Find(x => x > #int)", "Array.IndexOf(array, #int)", "queue.Peek() + #int", "stack.Pop() + #int", "queue.Dequeue()", "map.GetValueOrDefault(#int, #int)",
        "checked(#int + #int)", "unchecked(#int + #int)", "(#int > 3 ? n : r)", "(int)MathF.Round(#int * 1.5f)", "?BitConverter.SingleToInt32Bits(#int)", "?HashCode.Combine(#int) * 0",
        "#plain switch { 0 when !#bool => 5, 0 => #int, _ => 9 }", "#plain switch { var x => #int + x }", "#plain switch { var x when !#bool => x, var x => #int * 10 + x }", "?#int switch { 0 when !#bool => 5, 0 => #int, _ => 9 }", "#plain switch { 0 when !#bool => 5, 0 => #int, _ => 9 }", "?(#plain, #int) switch { (0, 1) when #bool => 5, (0, 1) => #int, _ => 9 }",
        "?s.IndexOf((s = #text))", "$\"{n}{trace}\".IndexOf(#text)", "(map.Remove(#int) ? 1 : 2)",
        "(n++ + #int)", "(gate.age = gate.shots = #int)", "?(#gate.pair.a += #int)", "?(#bool ? gate.age++ : --gate.shots)",
    ],
    bool: [
        "#bool && #bool", "#bool || #bool", "!#bool", "#bool & #bool", "#bool | #bool", "#bool ^ #bool", "#int > #int", "#int == #int", "#bool ? #bool : #bool", "#bool == #bool",
        "#int is 1", "#int is 1 or 2", "#int is > 1 and < 4", "#int is not 3", "#pair is { a: 1, b: 2 }", "?#gate is { age: > 1 }", "#found is null", "#found is not null", "#found is { } q && q.age == #int", "?#maybe is int v && v == #int", "#maybe is null",
        "#maybe.HasValue", "?#maybe == #int", "#found == null", "#found?.may == null", "#found?.may is not null", "?((int?)#int).HasValue", "#gate == gate", "#found?.open == true", "#found?.Is(#int) ?? #bool", "#text == #text", "#text.Contains(#text)", "#text.StartsWith(\"n\")", "string.IsNullOrEmpty(#text)", "string.IsNullOrEmpty(#text + #int)", "string.IsNullOrWhiteSpace(#text + #text)", "string.IsNullOrEmpty(#bool ? #text : s)", "(#text + #int).Contains(#text)", "(#text + #text).Length > #int",
        "#kind == ItKind.Two", "#kind.HasFlag(#kind)", "list.Contains(#int)", "map.ContainsKey(#int)", "set.Contains(#int)", "set.Add(#int)", "set.Remove(#int)", "list.Remove(#int)", "map.Remove(#int)", "map.TryAdd(#int, #int)", "map.TryGetValue(#int, out r)", "map.TryGetValue(#int, out _)", "queue.Contains(#int)",
        "?list.Any(x => x == #int)", "?list.All(x => x > #int)", "?list.Exists(x => x == #int)", "list.Any()", "(#int, #int) == (1, 2)", "queue.TryDequeue(out r) && #bool", "#gate.marks.Contains(#int)", "#gate.Is(#int)", "int.TryParse(\"4\" + #int, out r)", "#int is var w && w > #int",
    ],
    text: [
        "#text + #text", "#text + #int", "$\"{#int}-{#text}\"", "$\"{#int:D3}\"", "?$\"{#int,5}\"", "$\"{(#bool ? 1 : 2)}\"", "#int.ToString()", "#int.ToString(\"D2\")", "#text.Substring(#int % 2)", "#text.ToUpper()", "#text.Replace(\"n\", #text)",
        "string.Join(\",\", new[] { #int, #int })", "string.Concat(#text, #text)", "string.Format(\"{0} {1}\", #int, #int)", "(#bool ? #text : #text)", "(s = #text)", "(s += #text)", "#text.Trim()", "#kind.ToString()", "?(#found == null ? null : #text) ?? #text", "#text[#int % 2].ToString()", "#text.PadLeft(#int)",
    ],
    kind: ["(ItKind)#int", "#bool ? #kind : #kind", "#kind | #kind", "(kind = #kind)"],
    pair: [
        "new ItPair(#int, #int)", "new ItPair { a = #int, b = #int }", "new ItPair { b = #int, a = #int }", "?new ItPair(#int, #int) { a = #int }", "?#pair with { b = #int }", "#pair + #pair", "-#pair", "#bool ? #pair : #pair", "(pair = #pair)", "#gate.pair", "(#found?.pair ?? #pair)", "default(ItPair)",
    ],
    maybe: ["#found?.age", "#found?.Raise(#int)", "?#bool ? #int : (int?)null", "#found?.other?.age", "(int?)#int", "#found?.marks[#int % 3]", "#found?.pair.Sum(#int)", "#found?.other?.Raise(#int)", "?#maybe + #int"],
    gate: ["(#bool ? #gate : #gate)", "(#found ?? #gate)", "GetComponent<ItGate>()"],
    found: ["(#bool ? #found : null)", "#gate.other", "#found?.other"],
    line: [
        "Bump(#int);", "_ = #int;", "_ = #gate;", "_ = #pair;", "{ #line #line }", "int x = #int, y = #int; r = x * 10 + y;", "var x = #pair; r = x.b;", "const int c = 4; r = c + #int;", "?ref int at = ref array[#int % 3]; at += #int;",
        "r = r = #int;", "r = n + #int + n;", "r -= #int;", "r *= #int;", "r <<= #int % 3;", "b &= #bool;", "b |= #bool;", "s += #int;", "n += #int;", "r += #int;",
        "array[#int % 3] = #int;", "array[#int % 3] += #int;", "array[#int % 3]--;", "list[#int % 3] = #int;", "list[#int % 3] += #int;", "map[#int] = #int;", "map[#int % 3 + 1] += #int;", "map[#int % 3 + 1]++;",
        "#gate.age = #int;", "#gate.age = r = #int;", "#gate.age += r = #int;", "#gate.pair.a = #gate.shots = #int;", "?(#gate.age, r) = (#int, #int);", "#gate.age += #int;", "#gate.age++;", "--#gate.shots;", "#gate.Size = #int;", "#gate.Size += #int;", "#gate.pair.a = #int;", "#gate.pair = #pair;", "#gate.pair.Raise(#int);", "#gate.marks[#int % 3] = #int;", "#gate.marks[n % 3] = #int;", "int at = 1; #gate.marks[at] = at++ + #int; r = at;", "#gate.marks.Add(#int);", "#gate.Raise(#int);", "#gate.other = #found;", "#gate.open = #bool;",
        "#gate.age += #gate.Raise(#int);", "#gate.age = #gate.age * 10 + #gate.Raise(#int);", "r = gate.age + gate.Raise(#int) + gate.age;", "array[n % 3] = #int;", "array[n % 3] += #int;", "array[n++ % 3] += n * 10 + #int;", "list[n % 3] += #int;", "map[n + 1] = #int;", "(n == 0 ? gate : gate.other).age += #int;",
        "#found?.Raise(#int);", "?#found?.marks.Add(#int);", "if (#found?.Raise(#int) == null) r = 1;", "if (#found?.Raise(#int) != null) r = 1; else r = #int;", "var f = #found; f?.Raise(#int); r = f?.age ?? #int;", "int? m = #maybe; m ??= #int; r = m.Value;", "var f = #found; f ??= #gate; r = f.age;",
        "pair = #pair;", "pair.a = #int;", "pair.Raise(#int);", "(pair.a, pair.b) = (#int, #int);", "(array[#int % 3], array[#int % 3]) = (#int, #int);", "var (x, y) = (#int, #int); r = x - y;", "(int x, _) = (#int, #int); r = x;", "(int a, int b) t = (#int, #int); r = t.a - t.b;",
        "if (#bool) r = 1; else r = 2;", "if (#bool) { }", "if (#bool) { } else { }", "if (#bool) { } else r = #int;", "if (#bool) #line else #line", "if (#bool) r = 1; else if (#bool) r = 2; else #line",
        "if (#int is var q && q > #int) r = q;", "if (#found is { } g) g.Raise(#int); else #line", "if (#maybe is int m) r = m + #int; else r = #int;", "?if (!(#maybe is int m)) return #int; r = m;",
        "while (n < 4 && #bool) n++;", "while (#bool) { r++; n++; if (r > 1 || n > 20) break; }", "do { n++; } while (n < 3 && #bool);", "do #line while (n++ < 4);", "while (n++ < 3) #line",
        "for (int i = #int % 5; i < #int % 4 + 5; i += System.Math.Max(1, #int)) r += i;", "for (int i = 0; i < 2; i++) r += #int;", "for (; n < 3; Bump(#int)) r++;", "for (int i = 0; i < 3; i++) { if (#bool) continue; #line }", "for (int i = 0, j = #int % 9; i < j; i++, j--) r += j;",
        "foreach (var x in #gate.marks) r += x;", "foreach (var x in #gate.marks) { }", "foreach (var x in new[] { #int, #int }) r = r * 2 + x;", "foreach (var x in gate.marks) r += x * #int;", "?foreach (var x in list.Where(x => x > #int)) r += x;", "foreach (var x in new List<int> { #int }) #line", "foreach (var x in Enumerable.Range(#int, #int % 5)) r += x;", "foreach (var c in #text) r += c;", "foreach (var (k, v) in map) r += k * v + #int;",
        "switch (#int) { case 1: r = #int; break; default: r = #int; break; }", "switch (#int) { }", "switch (#int) { default: break; }", "switch (#plain) { case 0 when #bool: r = 5; break; default: r = 6; break; }",
        "switch (#plain) { case 1 when #bool: case var _: r = #int; break; }", "switch (#plain) { case var _ when #bool: r = 1; break; case 0: r = 2; break; }", "switch (#plain) { case 0 when #bool: case 1 when #bool: r = 3; break; default: #line break; }", "switch (#plain) { case 1 when #bool: r = 4; break; case var _: r = #int; break; }",
        "switch (#plain) { case var _: #line break; default: break; }", "switch (default(ItPair)) { case { a: 1 }: #line break; case var q when q.b >= #int: r = 2; break; }", "r = default(ItPair) switch { var x => x.a + #int };", "(pair, n) = (default(ItPair), #int);", "r = (default(ItPair), #plain) switch { ({ a: 0 }, 1) => 2, _ => 3 };", "switch (#kind) { case ItKind.One: case ItKind.Two: #line break; }", "switch (#text) { case \"n1\": r = 1; break; case \"n2\": r = 2; break; }", "switch (#pair) { case { a: 1 }: #line break; case var q when q.b > #int: r = 2; break; }", "?switch (#gate) { case { age: 2 } g when #bool: r = g.age; break; case null: r = 1; break; }", "switch (#plain) { case > 5 when #bool: r = 1; break; case < 0: r = 3; break; }",
        "switch (#plain) { case 0 when !#bool: r = 5; break; case 0: r = #int; break; default: r = 9; break; }", "switch (#plain) { case var x when !#bool: r = x; break; case var y: r = y * 10 + #int; break; }", "switch ((#plain, #int)) { case (0, 1) when #bool: r = 5; break; case (0, 1): r = 6; break; default: r = 7; break; }", "switch (#plain) { default: r = 5; break; case 0 when !#bool: r = 6; break; }",
        "switch (#gate.age) { case 2 when #gate.Raise(#int) > 99: r = 5; break; case 2: r = 6; break; case var x: r = x; break; }", "var g = #gate; switch (g.age) { case 2 when g.Raise(#int) > 99: r = 5; break; case 2: r = 6; break; case var x: r = x; break; }", "var g = #gate; r = g.age switch { 2 when g.Raise(#int) > 99 => 5, 2 => 6, var x => x };", "switch (#gate.age) { case var x when #gate.Raise(#int) > 99: r = 5; break; case var x: r = x * 10 + #gate.age; break; }", "Func<bool> f = () => #bool; switch (#plain) { case 0 when !f(): r = 5; break; case 0: r = 6; break; default: r = 7; break; }",
        "return #int;", "if (#bool) return #int; return #int;", "if (#bool) return #int; else return #int;", "for (int i = 0; i < 3; i++) if (#bool) return #int;",
        "Take(#int, out r);", "Take(#int, out var x); r = x + #int;", "Take(#int, out _);", "Grow(ref r, #int);", "?Grow(ref array[#int % 3], #int);", "Grow(ref pair.a, #int);", "?Grow(ref #gate.age, #int);", "Grow(by: #int, what: ref r);",
        "list.Add(#int);", "list.Insert(#int % 3, #int);", "list.RemoveAt(#int % 3);", "list.Remove(#int);", "list.AddRange(#gate.marks);", "list.AddRange(new[] { #int, #int });", "list.RemoveRange(#int % 2, #int % 2);", "?list.RemoveAll(x => x > #int + 4);", "list.Capacity = 10 + #int;", "#gate.marks.Capacity = 10;", "#gate.marks.Clear();", "?#gate.marks.TrimExcess();", "list.EnsureCapacity(#int);", "list.TrimExcess();", "list.Sort((x, y) => y - x);", "list.Reverse();", "list.ForEach(x => r += x + #int);", "?#gate.marks.Sort();", "?#gate.marks.Reverse();", "list.InsertRange(#int % 3, #gate.marks);",
        "map.Add(10 + #int, #int);", "map.Remove(#int);", "map.TryAdd(#int, #int);", "if (map.TryGetValue(#int, out var x)) r = x; else #line", "if (map.Remove(#int, out var x)) r = x;", "set.Add(#int);", "set.Remove(#int);", "set.UnionWith(new[] { #int, #int });", "queue.Enqueue(#int);", "stack.Push(#int);", "map.EnsureCapacity(#int);", "queue.EnsureCapacity(#int);", "Array.Fill(array, #int);", "Array.Resize(ref array, 3 + #int);", "Array.Clear(array, #int % 2, #int % 2);",
        "var made = new List<int>(#int); r = made.Count;", "var made = new List<int>(#int) { #int }; r = made[0];", "var made = new Queue<int>(#int); r = made.Count;", "var made = new Stack<int>(#int); r = made.Count;", "var made = new HashSet<int>(#int); r = made.Count;", "var made = new Dictionary<int, int>(#int); r = made.Count;", "var made = new List<int>(#gate.marks); r = made.Count;", "var made = new Dictionary<int, int> { [#int] = #int }; r = made.Count;", "var made = new Dictionary<int, int> { { #int, #int } }; r = made.Count;", "var made = new int[#int]; r = made.Length;", "int[] made = { #int, #int }; r = made[1];", "List<int> made = [#int, #int]; r = made[1];", "var made = new int[2, 3]; made[#int % 2, #int % 3] = #int; r = made[1, 2];", "var made = new ItPair[2]; made[#int % 2].a = #int; r = made[1].a;", "var made = new HashSet<int> { #int, #int }; r = made.Count;", "list = new List<int>(#int);", "list = new List<int> { #int };",
        "var made = new List<int> { #int, #int };", "var made = new int[] { #int, #int };", "var made = new int[#int];", "var made = new HashSet<int> { #int };", "var made = new Dictionary<int, int> { [#int] = #int };", "var made = new Queue<int>(new[] { #int });", "var made = new ItPair { a = #int, b = #int };", "new List<int> { #int, #int };", "new ItPair(#int, #int);", "_ = new List<int> { #int };", "_ = new ItPair(#int, #int);",
        "s = (\"a\uFDD0\uE0001\uFDD1b\" + #text).Replace(\"\\uFDD1\", \"z\").Replace(\"\\uFDD0\", \"x\").Replace(\"\\uE000\", \"y\");", "s = (\"a\\uFDD0\\uE000b\" + #text).Replace(\"\\uFDD0\", \"x\").Replace(\"\\uE000\", \"y\");", "?s = \"a\\u0002\\uE000\\uE000b\" + #text;",
        "checked { r = #int; }", "unchecked { r = #int; }", ";", "int late; late = #int; r = late;", "int never = #int;", "bool kept = #bool; if (kept) r = 1;", "Bump(#int); Bump(#int);", "{ int x = #int; r = x; } { int x = #int; r += x; }",
        "int F(int x) => x + #int; r = F(#int) + F(1);", "int F(int x) { r += x; return #int; } F(#int); F(1);", "Func<int, int> f = x => x + #int; r = f(#int) + f(2);", "Func<int> f = () => #int; r = f() + f();", "Func<int> f = () => #int; list = new List<int>(f());", "Func<int> f = () => #gate.Raise(more: #int, by: #int); r = f();", "int F(int x) => System.Math.Max(val2: x, val1: #int); r = F(#int);", "Action f = () => Bump(#int); f(); f();", "Action<int> f = x => { r += x; #line }; f(#int);", "Func<int, int> f = Bump; r = f(#int);", "Func<int> f = () => #int; r = n * 10 + f() + n;", "?list.Exists(x => #bool);", "?list.FindAll(x => #bool);", "?list.RemoveAll(x => #bool);",
        "?if (#bool) goto done; r = 5; done: n++;", "r = 0; if (r > 1) #line", "var t = (first: #int, second: #int); r = t.second;", "?using (null) #line",
        ["?List<int> Held~(int k) { Bump(k); return list; }", "Held~(#int)[#int % 3] += #int;"], ["?List<int> Held~(int k) { Bump(k); return list; }", "Held~(#int)[#int % 3] = #int;"], ["?List<int> Held~(int k) { Bump(k); return list; }", "Held~(#int)[#int % 3]++;"], ["List<int> Held~(int k) { Bump(k); return list; }", "r = Held~(#int)[#int % 3] + Held~(#int).Count;"], ["?List<int> Held~(int k) { Bump(k); return list; }", "Held~(#int).Add(#int);"],
        ["?int[] Row~(int k) { Bump(k); return array; }", "Row~(#int)[#int % 3] += #int;"], ["?Dictionary<int, int> Map~(int k) { Bump(k); return map; }", "Map~(#int)[#int % 3 + 1] += #int;"], ["?Dictionary<int, int> Map~(int k) { Bump(k); return map; }", "Map~(#int)[#int] = #int;"],
        ["?int Half~ => #int;", "r = Half~ + Half~;"], ["?int Half~ { get { n++; return #int; } set { r = value + #int; } }", "Half~ = #int; Half~ += #int;"], ["int Once~(int x) => x * #int;", "r = Once~(#int) + Once~(#int);"], ["void Do~() => Bump(#int);", "Do~(); Do~();"], ["void Do~() { if (#bool) return; #line }", "Do~(); Do~();"],
        ["bool Ask~() => #bool && #bool;", "while (n < 5 && Ask~()) n++;"], ["int Many~(params int[] of) => of.Length;", "r = Many~(#int, #int);"], ["int Deep~(int x) { if (x == 0) return #int; return Deep~(x - 1) + #int; }", "r = Deep~(2);"], ["ItPair Both~() => new ItPair(#int, #int);", "r = Both~().a;"], ["void Tell~(string what) { s = what; }", "Tell~($\"{#int}{#text}\");"], ["static int Twice~(int x) => x + x;", "r = Twice~(#int);"], ["T Same~<T>(T x) => x;", "r = Same~(#int);"], ["?IEnumerable<int> Each~() { yield return #int; yield return #int; }", "foreach (var x in Each~()) r += x;"], ["?int this[int x] => x + #int;", "r = this[#int];"], ["int Opt~(int x, int y = 5) => x - y;", "r = Opt~(y: #int, x: #int) + Opt~(#int);"],
        "(array[0], array[1]) = (array[1] + #int, array[0]);", "int x = 1, y = 2; (x, y) = (y + #int, x); r = x * 10 + y;", "var (x, y) = (#int, #int); r = x * 10 + y;", "gate.other ??= #found;", "#gate.other ??= #found;", "?switch (n) { case 0: r = list.Select((x, i) => x * i + n).ToList()[1]; break; default: r = #int; break; }", "array[n++ % 3] = #int;", "r = n++ + #int + n;",
    ],
};

export default effects({ places, calls, reads, nothing, shows, source, declares: /^(?:const |using |var |ref |\([^()]*\) \w+ = |(?:[A-Z]\w*(?:<[^>]*>)?|int|bool)(?:\[,?\]|\?)? \w+(?: =|;|\())/ });
