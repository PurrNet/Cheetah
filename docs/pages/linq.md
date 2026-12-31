---
title: LINQ in a simulated game
features: [strings-collections]
engines: [unity, godot-csharp]
---

Your simulated code uses LINQ on its collections as you write it in C#: `Where`, `Select`, `OrderBy`, `First`,
`Count`, `Sum` and the rest. Each chain becomes one loop, the one you would write by hand, and no list is made unless
your code asks for one. `enemies.OrderBy(e => e.distance).First()` is a search for the nearest, not a sort.

```csharp unity
using System.Collections.Generic;
using System.Linq;

public struct Unit
{
    public int team, hp;
    public float distance;
}

public class Squad : SimulatedIdentity
{
    public List<Unit> units = new List<Unit>();
    public List<string> names = new List<string>();
    public int alive, health, nearestTeam;
    public string first = "";

    [Simulate]
    void Tally()
    {
        alive = units.Count(u => u.hp > 0);                                   // one loop that counts
        health = units.Where(u => u.team == 1).Sum(u => u.hp);                // one loop that adds
        nearestTeam = units.OrderBy(u => u.distance).FirstOrDefault().team;   // the nearest: no list, no sort
        first = names.OrderBy(n => n).FirstOrDefault() ?? "";                 // "Banana" before "apple", everywhere
    }
}
```

```csharp godot-csharp file=Squad.cs
using System.Collections.Generic;
using System.Linq;

public struct Unit
{
    public int Team, Hp;
    public float Distance;
}

public partial class Squad : SimulatedIdentity
{
    public List<Unit> Units = new List<Unit>();
    public List<string> Names = new List<string>();
    public int Living, Health, NearestTeam;
    public string First = "";

    [Simulate]
    void Tally()
    {
        Living = Units.Count(u => u.Hp > 0);                                  // one loop that counts
        Health = Units.Where(u => u.Team == 1).Sum(u => u.Hp);                // one loop that adds
        NearestTeam = Units.OrderBy(u => u.Distance).FirstOrDefault().Team;   // the nearest: no list, no sort
        First = Names.OrderBy(n => n).FirstOrDefault();                       // "Banana" before "apple", everywhere
    }
}
```

This page says what is taken, where it behaves differently from .NET, and what is refused.
[Collections](collections.md) has the collections themselves.

## What you can use

| | |
|---|---|
| Sources | `List<T>`, arrays, `HashSet<T>`, `Dictionary<K, V>` (`Keys`, `Values`, and its entries, which can be read but [not kept](#what-is-refused-and-what-to-write)), `Queue<T>` (first to last), `Stack<T>` (top to bottom), text (its chars), `Enumerable.Range(start, count)`, what `FindAll<T>()` finds and a `Query<Row>` |
| Steps | `Where`, `Select`, `OrderBy`, `OrderByDescending`, `ThenBy`, `ThenByDescending`, `Take`, `Skip`, `TakeWhile`, `SkipWhile`, `Distinct`, `Reverse`, `Concat`, `AsEnumerable`, `SelectMany`, `Zip`, `Chunk`, `Append`, `Prepend`, `DefaultIfEmpty`, `Union`, `Except`, `Intersect`, `Cast`, `OfType`, `GroupBy`, `Join` |
| Ends | `Count`, `LongCount`, `Any`, `All`, `Contains`, `Sum`, `Average`, `Min`, `Max`, `MinBy`, `MaxBy`, `First`, `FirstOrDefault`, `Last`, `LastOrDefault`, `Single`, `SingleOrDefault`, `ElementAt`, `ElementAtOrDefault`, `Aggregate`, `SequenceEqual`, `ToList`, `ToArray`, `ToDictionary`, `ToHashSet` |
| Queries | `from x in source`, `where`, `orderby` (with more keys, `descending`), `select`, `let`, `select ... into`, a second `from`, `join ... on ... equals`, `group ... by` (and `into`), `from T x in` of the type the source holds |
| Groups | `g.Key`, and over a group's rows `Count`, `Sum`, `Min`, `Max`, `Average`, `Any`, `All`, `Where`, `Select`, `OrderBy`, `First`, `Last` and a `foreach`; over the groups `Where`, `Select`, `OrderBy(g => g.Key)`, `ToDictionary`, `Count`, `First().Key`, `MaxBy(...).Key` and a `foreach` |

A `foreach` over a chain is that chain's loop, with your body in it, and `list.AddRange(chain)` adds what the loop
finds. A list's own `Find`, `FindLast`, `FindAll`, `FindIndex`, `Exists` and `TrueForAll` are the same loops.

A method by its name does for a lambda: `log.Count(char.IsDigit)` is `log.Count(c => char.IsDigit(c))`.

A chain can stand anywhere in a line: in an `if` or a `while`, under `?:` or `??`, in another chain's lambda. It runs
when .NET runs it, and so do its lambdas, once for each element they reach.

A lambda can change something where each element goes through in turn: after `Where`, `Select`, `Take`, `TakeWhile` and
`SkipWhile` alone, to an end that takes them all or stops at the one it looks for (`foes.Where(f => f.Hit(5)).ToList()`,
`foes.All(f => f.Hit(5))`), and in a sort with nothing after it: `units.OrderBy(u => Random.value).ToList()` is a shuffle.
It can't change the list it goes through: `foreach (var foe in foes.ToList())` can.

## What each one is

| You write | It is |
|---|---|
| `enemies.Count(e => e.hp > 0)` | one loop that counts |
| `scores.Where(s => s > 2).Sum()` | one loop that adds |
| `units.OrderBy(u => u.distance).First()` | one loop that keeps the nearest so far: no list, no sort |
| `units.OrderBy(u => u.team).ThenBy(u => u.hp).First()` | the same, with ties broken by the second key |
| `items.OrderBy(i => i.name).First()`, `names.Min()` | the same by text, in its order (below) |
| `units.OrderBy(u => u.distance).First(u => u.ready)` | the nearest of the ready ones, in the same loop |
| `units.MinBy(u => u.distance)`, `MaxBy(...)` | the same loop: the nearest (the farthest), the first of them where two are as near |
| `from u in units where u.hp > 0 orderby u.distance select u.name` | the calls it is, `units.Where(...).OrderBy(...).Select(...)`, and the same loop; a `let` is a local in the loop |
| `scores.Take(3)`, `Skip(2)`, `TakeWhile(...)`, `SkipWhile(...)` | a count or a test in the loop, which ends it or goes on to the next |
| `scores.Distinct()` | a set of what the loop has met |
| `list.AsEnumerable().Reverse()`, `queue.Reverse()` | the loop going from the end |
| `a.Concat(b).Count(...)` | the loop over `a`, then the same loop over `b`, and over each one joined after it |
| `Enumerable.Range(0, n)` | a `for` loop |
| `scores.Average()` | one loop that adds and counts |
| `scores.Aggregate(0, (total, s) => total + s)` | one loop that keeps the total |
| `ToList()`, `ToArray()`, a sorted chain you keep or loop over | one list made, with a hint on the line that says what it costs |
| `units.OrderBy(u => u.hp).Take(3)`, `.OrderBy(...).Where(...).Select(...).ToList()`, `.OrderBy(...).ElementAt(2)` | the sorted list, then a loop over it with the steps after the sort (a hint on the line) |
| `ToDictionary(...)`, `ToHashSet()` | one dictionary (set) made, filled in the chain's loop |
| `bins.SelectMany(b => b.items)`, `from b in bins from i in b.items` | the loop over `bins`, with a loop over each one's items inside it |
| `a.Zip(b, (x, y) => x + y)`, `a.Zip(b)` | the loop over `a`, reading `b` by place: it ends where the shorter does |
| `items.Chunk(3)` | a list of three filled in the loop and handed on when it is full; the last, shorter, after the loop |
| `ids.Append(9)`, `Prepend(0)`, `DefaultIfEmpty(-1)` | the loop, and what comes after the step run once more for that one value: after the loop (before it, for `Prepend`; only where nothing came, for `DefaultIfEmpty`) |
| `a.Union(b)`, `a.Except(b)`, `a.Intersect(b)` | `Concat`'s two loops with a set of what has been met; a set of `b` made before the loop, and each of `a` once where it is not in it (where it is) |
| `units.OfType<Unit>()`, `Cast<Unit>()` of a `List<Unit>` | the list as it is: `OfType` passes over a missing one, as .NET's does |
| `a.SequenceEqual(b)` | one loop that compares by place, and the counts |
| `items.GroupBy(i => i.kind)` | the loop puts each row in its key's list, the keys in the order they first come; then a loop over the groups, where `g.Key`, `g.Count()` and `g.Sum(...)` read that group's list, and a chain over `g` is a loop over it. Where the groups are read only for their key, `Count`, `Sum`, `Min` and `Max` of the row's own fields, each keeps those numbers and no list |
| `orders.Join(units, o => o.unit, u => u.id, (o, u) => ...)` | a dictionary of `units`' rows by key made before the loop over `orders`, and for each order a loop over the units with its key |

:::unity
`objects.OfType<GameObject>()` is the list as it is too.
:::

## Where it differs from .NET

Nothing a simulated game does can stop a tick with an exception. Where .NET throws, the simulation goes on by one rule:

| You write | .NET | The simulation |
|---|---|---|
| `First()`, `Last()`, `Single()`, `ElementAt(i)`, `Aggregate(f)`, `MinBy(f)`, `MaxBy(f)` of nothing | throws `InvalidOperationException` (`MinBy` and `MaxBy` of a class give `null`) | the type's zero, as the `...OrDefault` forms give |
| `Min()`, `Max()`, `Average()` of nothing | throws | the type's greatest, its least, and 0 |
| `Min()`, `Max()` of no text | `null` | `""` |
| `OrderBy(i => i.name)`, `names.Sort()`, `a.CompareTo(b)`, `string.Compare(a, b)` | the order of the language the machine is set to | ordinal, the same on every machine (below) |
| `Single(...)` where more than one matches | throws | the first that matches |
| `ToDictionary(...)` where two have the same key | throws `ArgumentException` | the later one's value |
| `Sum()` of ints past the int range | throws `OverflowException` | wraps, as int arithmetic does |
| a sort key that is NaN | sorted first | not chosen, unless it is the first row's, which is kept: no comparison with a NaN holds |

A float `Sum` and `Average` are added up in a double, as .NET's are, and come out the same to the bit. `OrderBy` is
stable, as .NET's is: of equal keys, `First` takes the one that came first and `Last` the one that came last, and
`MinBy` and `MaxBy` the one that came first. The steps of more than one source keep .NET's order too: `GroupBy` gives
its groups in the order their first rows come, each with its rows in the order they came; `Join` gives each row of the
first with its matches in the second's order; `SelectMany` each row's items after the row; `Union`, `Except`,
`Intersect` and `Distinct` each value once, the first of it, in the first's order (then the second's, for `Union`);
`Zip` stops at the shorter; `Chunk`'s last part is the shorter. What `FindAll<T>()` finds comes in the simulation's
order, the same on every machine.

:::unity
Unity's `FindObjectsByType` promises no order either.
:::

## Text in order

`OrderBy` and `ThenBy` by a name, `Min` and `Max` of text, `names.Sort()`, `a.CompareTo(b)`, `string.Compare` and
`string.CompareOrdinal` put text in one order, the same on every machine: **ordinal**, character by character by its
number in Unicode, and a word that starts another comes before it (`"app"` before `"apple"`). .NET's `CompareTo`,
`string.Compare`, `List.Sort` and `OrderBy` of text follow the language the machine is set to, so two players would
sort the same names two ways; the simulation can't. The two orders agree on words of small letters alone. They part
where capitals, accents or signs meet: every capital comes before every small letter here, so `"Banana"` comes before
`"apple"`, and `"é"` after `"z"`. It is .NET's `StringComparer.Ordinal` but for one thing: characters past U+FFFF
(emoji) come after U+E000 to U+FFFF here, and before them in .NET.

To ignore case, say so as in .NET: `string.Compare(a, b, StringComparison.OrdinalIgnoreCase)`, `string.Compare(a, b,
true)`, or `OrderBy(n => n, StringComparer.OrdinalIgnoreCase)`. The texts are compared in capitals, as .NET's
`OrdinalIgnoreCase` does, ASCII's letters alone. A sort that names a culture (`StringComparison.CurrentCulture`,
`StringComparer.InvariantCulture`) is the same ordinal order, and a hint on its line says so: write `Ordinal`
(`OrdinalIgnoreCase`), which says what it does.

## A sort in an order of your own

A list or an array sorts in the order you say, in each of the ways C# hands one:

| You write | The simulation |
|---|---|
| `units.Sort((a, b) => a.hp.CompareTo(b.hp))`, `units.Sort(delegate (Unit a, Unit b) { ... })` | the comparison, written into the sort |
| `units.Sort(ByHealth)`, a static method of yours by its name | the sort calls it |
| `units.Sort(new ByHealth())`, a class of yours that is an `IComparer<Unit>` and keeps nothing | its `Compare`, written into the sort |
| `units.Sort(Comparer<Unit>.Create((a, b) => ...))` | the comparison it is made of |
| `scores.Sort(Comparer<int>.Default)`, `names.Sort(StringComparer.Ordinal)`, `StringComparer.OrdinalIgnoreCase` | the order numbers, enums and text have (text ordinally, above) |
| `Array.Sort(scores)`, `Array.Sort(units, ...)` with any of the above | the same: an array is a list in the simulation |
| `units.OrderBy(u => u.hp, Comparer<int>.Default)`, `MaxBy(..., Comparer<int>.Default)` | the key's own order, as with no comparer |

**Equal ones stay in the order they came.** The simulation's sort is stable: of two that compare equal, the first
stays first, as `OrderBy` keeps them in .NET. .NET's `List.Sort` and `Array.Sort` promise no order of equal ones: past
16 elements they can move them around (an introsort), so the same list of equal ones can come out of .NET in another
order than out of the simulation, which gives the same order on every machine. Where your comparison leaves ties and
the order of them matters, break the tie (`a.hp != b.hp ? a.hp.CompareTo(b.hp) : a.id.CompareTo(b.id)`), and the two
agree.

## What is refused, and what to write

| You write | Why | Write instead |
|---|---|---|
| `scores.OrderByDescending(e => e.Value).First()`, `MaxBy(e => e.Value)`, `Take(3)` or `ToList()` of a dictionary's entries | an entry (`KeyValuePair`) is no value the simulation keeps | go through the keys: `scores.Keys.OrderByDescending(id => scores[id])`, then `First()`, `Take(3)` or `ToList()` |
| `units.OrderBy(u => u.hp).Reverse()` | the sorted order turned round | sort the other way, `OrderByDescending` |
| `units.OrderBy(u => u.team).MinBy(u => u.hp)` | the first of the least in the sort's order | one sort read for its first, `MinBy`'s key first: `.OrderBy(u => u.hp).ThenBy(u => u.team).First()` |
| `OrderBy(...)` before `Sum`, `Count`, `ToHashSet`, `ToDictionary` | they don't need the order | take the sort off |
| `FindAll<T>().OrderBy(...)` before `Take`, `Skip`, `ElementAt`, `Aggregate` | the sorted order of what `FindAll` finds is in a list alone | `.OrderBy(...).ToList()`, and read it by place |
| `reaches.Distinct()`, a `ToHashSet()` or `ToDictionary(...)` keyed by a float, a bool or a struct | sets and dictionaries are keyed by whole numbers, chars, enums, text, entities, `PlayerID`s and whole-number vectors | `.Select(x => (int)(x * 100))`, or key by a field |
| `set.Reverse()`, `FindAll<T>().Reverse()` | they come in no order to turn round | `.ToList()`, and loop from its end |
| `a.Where(...).Concat(b)`, `a.Concat(b.Where(...))` | `Concat` is written first, over sources the loop is written for | make that part a list where it is joined: `a.Concat(b.Where(...).ToList())` |
| a lambda that changes something in any other chain: `foes.Select(f => f.Hit(5)).Last()`, `.Any()`, `.Skip(1)`, `.Reverse()`, a sort's `.First()` | .NET leaves some elements' lambdas out there, or runs them all first, and not the same in each version | `.ToList()` right after the lambda, and the rest on that list; or a loop |
| a lambda that adds to the list it goes through, takes from it or gives it another: `foes.Sum(f => Split(f))`, where `Split` does `foes.Add(...)` | .NET throws there in one version and not in another, and goes on over the old list | go through a copy: `foes.ToList().Sum(f => Split(f))` |
| `units.Sort((a, b) => Order(a, b))`, where `Order` changes something | how often a sort compares is not the same in each version | change it before or after the sort |
| a block `{ ... }` lambda, a function kept in a field | a lambda is written into the chain's loop as one expression | an expression; the method by its name |
| a comparer (`Distinct(comparer)`, `ToHashSet(comparer)`, `GroupBy`, `Join`, `Except`, `SequenceEqual`) | a comparer is .NET's own | take it off: values are compared as they are. For text, `StringComparer.Ordinal` and `StringComparer.OrdinalIgnoreCase` are taken |
| `OrderBy(u => u, new ByHealth())`, `OrderBy(u => u.hp, Comparer<int>.Create(...))` | a sort step orders its keys by their own order | sort a copy in that order: `var sorted = units.ToList(); sorted.Sort(new ByHealth());` (or `sorted.Sort((a, b) => ...)`) |
| `Comparison<Unit> by = ...; units.Sort(by);`, a comparer kept in a field or a local, .NET's own (`Comparer<Unit>.Default` of a struct) | the order is written into the sort where the sort is | the comparison in the call, `units.Sort((a, b) => ...)`, or `new ByHealth()` there |
| `units.Sort(Weigh)`, where `Weigh` is no `static` method | the sort is handed an order of two elements alone | make it `static`, or `units.Sort((a, b) => Weigh(a, b))` |
| `units.Sort(new ByHealth())`, where `ByHealth` keeps a field, is made from arguments, comes from another class, or its `Compare` calls its own methods | its `Compare` is written into the sort with no object | the order in the call, `(a, b) => ...`, with what `Compare` works out |
| `units.Sort(new ByHealth())`, where a local of `Compare` has a name the method has too | its `Compare` is written into the sort, where both names would be seen | rename the local in `Compare` |
| `units.Sort(0, 5, ...)`, `Array.Sort(a, 0, 5)`, `Array.Sort(keys, items)` | the simulation sorts a whole list, one list | sort the whole list, or copy the part into a list of its own; a list of pairs, sorted by the key |
| `OrderBy(u => u.alive)`, a key that is a bool or a struct | the simulation orders numbers, enums, chars and text | `OrderBy(u => u.alive ? 1 : 0)`, or by one of its numbers |
| `string.Compare(a, b, ignore)`, `string.Compare(a, b, culture, options)`, `string.Compare(a, i, b, j, n)` | how to compare is a constant; a culture is .NET's own; pieces are written | `ignore ? string.Compare(a, b, true) : string.Compare(a, b)`; take the culture off; `a.Substring(i, n).CompareTo(b.Substring(j, n))` |
| a query that sorts after its second `from` | the sorted order of what a query gives is in a list alone | `var found = (from ... select ...).ToList();` and sort that list, or read the query's `.First()` |
| `var near = from u in units where ... select u;` | a query is worked out where it is read, each time | take it at once (`(from ...).ToList()`, `.Count()`), or loop over it |
| `items.GroupBy(...).ToList()`, `.First()` of the groups, `.Distinct()` of them | a group is its key and its list of rows in the loop over the groups, not a value kept | read what you need of each in a `Select` (`.Select(g => (g.Key, g.Count()))`), or `.First().Key` |
| `GroupBy(x => x.team, (team, rows) => ...)` | what each group gives is a `Select` after it | `.GroupBy(x => x.team).Select(g => (g.Key, g.Count()))` |
| `.GroupBy(...).OrderBy(g => g.Sum(...))` kept or looped over | the loop over a group would run at each comparison | `.Select(g => (g.Key, total: g.Sum(...)))`, then `.OrderBy(t => t.total)` |
| `FindAll<T>().GroupBy(...)`, `Zip` or `Except` of what `FindAll` finds, `SelectMany(f, (t, x) => ...)` of it | its rows are read through their entities, not kept as values | `.Select(e => e.team)` first; `SelectMany` with one lambda; or a `foreach` |
| `a.Zip(b, c)` | three are two `Zip`s | `a.Zip(b, (x, y) => (x, y)).Zip(c, (xy, z) => ...)` |
| `a.Zip(set)`, `a.Except(b.Where(...))` | `Zip` reads the other by place, and the sets take the other before the loop | make it a list or a set in a local first, and use the local |
| `a.Append(1).Prepend(0)`, two of `Append`, `Prepend`, `DefaultIfEmpty` and `Chunk`, or one with `SelectMany`, `Join`, `Concat` or `Union` | each runs the rest of the chain once more | make the part up to one of them a list (`.ToList()`), and write the rest on it |
| `scores.Cast<long>()`, `OfType<T>()` of another type | a list holds one type | `.Select(x => (long)x)` |
| `ToLookup(...)`, `GroupJoin(...)`, `TakeLast(n)`, `SkipLast(n)` | no loop is written for them | `foreach (var g in items.GroupBy(...))`, or a `Dictionary<key, List<T>>` filled in a loop; the two loops; `.ToList()` and a `for` by place |
| `Enumerable.Repeat(...)`, `Enumerable.Empty<T>()` | each is a list made whole, where a chain is a loop | make the list (`new List<T>()`, with a `for` that adds), or loop where it is gone through |

:::unity
| You write | Why | Write instead |
|---|---|---|
| `Array.Sort(lanes)` of a `[Length(n)]` array | it is kept at its length | take `[Length]` off: it is then a list, set in the Inspector as before |
| `objects.OfType<Enemy>()`, `Cast<Enemy>()` of GameObjects or Transforms | an object is never a component, so .NET gives none (`Cast` throws) | `objects.Select(o => o.GetComponent<Enemy>()).Where(e => e != null)` |
:::

Every message names the line and says what to write.
