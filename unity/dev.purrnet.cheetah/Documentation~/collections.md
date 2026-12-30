<!-- Written by the framework's docs tool from its shared page collections.md: edit that page and write it again, not this file. -->

# Lists, maps and sets in match state

Your simulated code keeps its state in the lists, maps and sets you already use. They are the match's state like any
other field: sent, rolled back, replayed and checked every tick, the same on every machine. You call the methods you
know. The few that can't mean the same thing in a match are refused on the line, with what to write instead.

```csharp
using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;

public class Scoreboard : SimulatedIdentity
{
    public List<int> recent = new List<int>();
    public List<string> names = new List<string> { "zeta", "Alpha", "beta" };
    public Dictionary<PlayerID, int> scores = new Dictionary<PlayerID, int>();
    public HashSet<int> opened = new HashSet<int>();
    public int total;

    [Command]
    public void Score([Sender] PlayerID sender = default)
    {
        scores[sender] = scores.GetValueOrDefault(sender) + 1;
        recent.Add(Match.tick);
        if (recent.Count > 5) recent.RemoveAt(0);
        opened.Add(scores[sender]);
    }

    [Simulate]
    void Tally()
    {
        names.Sort();                             // "Alpha", "beta", "zeta" on every machine
        total = 0;
        foreach (var pair in scores) total += pair.Value;   // in the order the keys were added
        if (opened.Contains(3) && !names.Contains("three")) names.Add("three");
    }
}
```

## Reading a collection from a HUD

The scoreboard's `recent` list shows the latest match values in plain C#. An array field works inside
the simulation, but plain C# sees only its starting value. This applies to every script reading the
field, even when warning `PCS0601` points to just one of them.

For example, if a HUD needs the current sequence of simulated lighthouses, declare
`public List<Lighthouse> lights;` on the simulated script and assign the scene objects in the Inspector.
Read `line.lights.Count` and `line.lights[i]` in the HUD. If the HUD only needs a count, keep the array
and update an `int` field in simulation instead.

## What you can call

`List<T>`, `Dictionary<K, V>`, `HashSet<T>`, `Queue<T>` and `Stack<T>`, and arrays. [LINQ](linq.md) has LINQ on
them, each chain one loop.

| Collection | What works |
|---|---|
| `List<T>` | `Add`, `AddRange`, `Insert`, `InsertRange`, `Remove`, `RemoveAt`, `RemoveAll`, `RemoveRange`, `Clear`, `Contains`, `IndexOf` and `LastIndexOf` (of a part too), `Find`, `FindLast`, `FindAll`, `FindIndex`, `FindLastIndex`, `Exists`, `TrueForAll`, `ForEach`, `ConvertAll`, `Sort` (and with a comparison), `BinarySearch` (numbers and enums), `Reverse` (of a part too), `GetRange`, `Slice`, `CopyTo`, `ToArray`, `Count`, the indexer, LINQ |
| `Dictionary<K, V>` | `Add`, `TryAdd`, `Remove` (with the value too), `ContainsKey`, `ContainsValue`, `TryGetValue`, `GetValueOrDefault`, `Clear`, `Count`, the indexer, `Keys` and `Values` (looped over, counted, asked, made a list), LINQ |
| `HashSet<T>` | `Add`, `Remove`, `RemoveWhere`, `Contains`, `TryGetValue`, `Clear`, `Count`, `UnionWith`, `ExceptWith`, `IntersectWith`, `SymmetricExceptWith`, `Overlaps`, `SetEquals`, `IsSubsetOf`, `IsSupersetOf` and the proper ones, LINQ |
| `Queue<T>` | `Enqueue`, `Dequeue`, `TryDequeue`, `Peek`, `TryPeek`, `Contains`, `Clear`, `Count`, `ToArray`, `foreach`, LINQ |
| `Stack<T>` | `Push`, `Pop`, `TryPop`, `Peek`, `TryPeek`, `Contains`, `Clear`, `Count`, `ToArray`, `foreach`, LINQ |
| `T[]` | `Length`, the indexer, `foreach`, `Clone`, `Array.IndexOf`, `Resize`, `Clear`, `Fill`, `Reverse`, `Copy`, `Sort`, `Empty`, LINQ |
| `T[,]` and `T[,,]` | `Length`, `GetLength`, `GetUpperBound`, `Rank`, the indexer, `foreach`, `Clone`, `Array.Clear` |

A collection is made from another as in C#: `new List<int>(set)`, `new List<int>(map.Keys)`, `new HashSet<int>(list)`,
`new Queue<int>(list)`. Where your C# has them (C# 12, as in Godot with .NET 8), `[]`, `[1, 2]` and `[..items, 3]` make
the list, array or set they go into. Setting a capacity, `EnsureCapacity` and `TrimExcess` as statements do nothing: the
simulation plans its own memory.

A method that changes a list it is handed changes your list, as in C#:

```csharp
static void Restock(List<int> shelf) { shelf.Add(3); }
...
Restock(items);   // items has the 3
```

A property that hands on one of your class's collections as it is, to keep the field private, is that field wherever
it's used, by your class and by another through a reference:

```csharp
List<ItemStack> slots = new List<ItemStack>();
public IReadOnlyList<ItemStack> Slots => slots;   // or IEnumerable<T>, IReadOnlyCollection<T>, the list's own type
...
if (inventory.Slots.Count > 0) first = inventory.Slots[0];
```

It works for a `List`, a `Dictionary` (`IReadOnlyDictionary<K, V>`), a `HashSet` and an array, with an `=>` or a `get`
that only returns the field. A property whose code does more (`=> full ? slots : spare`) is refused where it's used,
with that said.

**A list of your own class** works as you'd write it: an element you loop over, index, sort out or look for is the one
in the list, and changing it changes the list's. An object is in one place at a time: to move it to another list, take it
out of the first and add it, in either order: `chest.Add(bag[0]); bag.RemoveAt(0);`, or `bag.Remove(item);` by its variable.

```csharp
using System;
using System.Collections.Generic;
using System.Linq;

[Serializable]
public class Threat
{
    public int id;
    public float anger;
}

public class Threats : SimulatedIdentity
{
    public List<Threat> threats = new List<Threat>(), left = new List<Threat>();
    public int target;

    [Simulate]
    void Choose()
    {
        foreach (var threat in threats.Where(t => t.anger > 0)) threat.anger -= 1f;

        Threat worst = null;
        foreach (var threat in threats)
            if (worst == null || threat.anger > worst.anger) worst = threat;
        target = worst != null ? worst.id : 0;

        var calm = threats.Find(t => t.anger <= 0);
        if (calm != null)
        {
            threats.Remove(calm);
            left.Add(calm);
        }

        var top = threats.OrderByDescending(t => t.anger).Take(2).ToList();
        foreach (var threat in top) threat.anger *= 0.5f;
    }
}
```

A dictionary's values work the same way: `foreach (var pair in stocks) pair.Value.count--;`, a loop over `stocks.Values`,
and `if (stocks.TryGetValue(id, out var stock)) stock.count--;` change the one in the dictionary. To make one that is missing,
put it there before anything else looks: `if (!stocks.TryGetValue(id, out var stock)) { stock = new Stock(); stocks[id] = stock; }`.

So do `All.Find(...)?.Anger ?? 0`, `if (All.Find(...) is { } threat)`, and a method of yours that returns one of a list's
objects or `null`.

A list you pick from another like `top` holds the same objects, as in C#. Finish with it before you remove from or sort
the one it came from. `buffs = buffs.Where(b => b.left > 0).ToList();` keeps those that are left, and
`foreach (var buff in new List<Buff>(buffs))` can take out the one it is at: `buffs.Remove(buff);`.

A method of yours may keep what it's handed (`void Take(Item item) { items.Add(item); }`, `bag.Take(new Item())`), where the
caller made it or takes it out of the list it was in.

The object is kept in the list, not shared: one stored in two places, of a class the match changes, is refused, and so is a
field that is `null` until it's given one, each with what to write.

## Where it differs

Nothing a simulated game does can stop a tick with an exception, and nothing touches memory it shouldn't. Where the
language would throw or fail, the match goes on by one rule: a read past the end of a list, or of a key that isn't
there, gives the type's zero, and a write past the end does nothing.

Where that can matter the compiler shows a hint on the line:

| You write | .NET | The simulation |
|---|---|---|
| `map[key]` of a key that isn't there | throws `KeyNotFoundException` | gives the value's zero (hint: ask with `TryGetValue`) |
| `queue.Dequeue()`, `stack.Pop()`, `Peek()` of an empty one | throws `InvalidOperationException` | gives the type's zero (hint: use `TryDequeue`) |
| `map.Add(key, value)` of a key that is there | throws `ArgumentException` | replaces the value (hint: use `TryAdd`) |
| a collection changed inside a `foreach` over it | throws `InvalidOperationException` | goes on: a list's loop reaches what was added (hint: loop over a copy) |
| `list[i]` past the end | throws `ArgumentOutOfRangeException` | reads the type's zero; a write does nothing |
| `GetRange`, `RemoveRange`, `IndexOf(x, start, count)` past the end | throws | takes the part inside the list |

No hint appears where your code asks first (`Count`, `ContainsKey`, `TryGetValue` on the same collection before the
line).

**Order.** A map and a set go through their keys in the order they were added, always, on every machine.

.NET does the same until something is removed, and then promises no order. If your code reads a dictionary's keys in
order, sort them:

```csharp
var keys = new List<int>(prices.Keys);
keys.Sort();
```

**What is in a collection isn't blended between ticks.** A frame sees its latest tick, so a position kept in a list moves in
steps on screen. Make each thing that moves [a simulated object of its own](views.md#motion-between-ticks-is-drawn-for-you),
and it's drawn smoothly with no code of yours.

**Sorting** is stable: equal elements keep their order. Text is sorted ordinally, by each character's number in
Unicode, the same on every machine: every capital comes before every small letter, so `"Banana"` comes before
`"apple"`.

.NET's `List.Sort` isn't stable, so a sort that was right in .NET is right here. .NET's `Sort()` of strings follows
the language the machine is set to; the simulation's is ordinal ([LINQ](linq.md), Text in order). `BinarySearch` finds
the same element .NET's does among equal ones.

## What is refused, and what to write

| You write | Why | Write instead |
|---|---|---|
| `var pick = c ? xs : ys; pick.Add(2);` | in C# `pick` is one of the two lists; in the simulation a local is a copy | `if (c) xs.Add(2); else ys.Add(2);` |
| `team.items = items; items.Add(3);` (PCS0402) | in C# both fields hold one list; in the simulation each keeps its own | `team.items = new List<int>(items);` for a copy, or give the first a new one on the next line: `items = new List<int>();` |
| `equipped = bag[0];`, `openShop = shops[1];` while it stays in the list (PCS0534, PCS0536) | in C# one object is in both; in the simulation each place has its own | its index or its id: `equippedAt = 0;`, then `bag[equippedAt]` |
| `item.count++` after `bag.RemoveAt(0)` or `bag.Sort(...)`, where `var item = bag[1]` (PCS0536) | another item may be there by then | change it before that line, or read `bag[i]` again after it |
| `kept = new List<Bag>(bags); bags[0].items.Add(3);` of a struct with a list in it, or `bags.Where(...).ToList()`, `kept.AddRange(bags)` (PCS0401) | in C# the bags of both lists hold the same `items`; in the simulation each bag keeps its own | a copy of each with its list, `foreach (var bag in bags) kept.Add(new Bag { n = bag.n, items = new List<int>(bag.items) });`, or their indexes |
| `static void Polish(Bag bag) { bag.items[0] = 9; }` of a struct with a list in it (PCS0401) | in C# the copy it gets holds the caller's own list; in the simulation it holds a list of its own | `static void Polish(ref Bag bag)`, or hand over the list: `Polish(bag.items)` |
| `StartCoroutine(Volley(targets));`, or a call of an `async PurrTask` method, where the list changes while it runs (PCS0402) | in C# the coroutine has your list; in the simulation it has a copy from when it starts | use the field in `Volley`, or `Volley(new List<int>(targets))` for a copy that stays as it is |
| `items == other` of two lists or arrays (PCS0155) | in C# it asks whether both are the same object, and a list in the simulation is a value | compare what they hold: `items.SequenceEqual(other)` |
| `points.Contains(p)`, `IndexOf`, `Remove` of a struct of yours (PCS0156) | the simulation has no comparison of its own for your struct | `points.Any(one => one.id == p.id)`, `FindIndex`, `RemoveAll` |
| `Take(ref row[0])` where `Take`, or the rest of the line, uses `row` too (PCS0158) | the element is lent as a value and put back after the call | `var one = row[0]; Take(ref one); row[0] = one;` |
| `Restock(new List<int>())` where `Restock` changes it | the change would have nowhere to go | `var made = new List<int>(); Restock(made);` |
| `Restock(byKey[1])`, `Restock(slots[0].items)` | an element is kept as a value, changed by taking it out and putting it back | `var list = new List<int>(byKey[1]); Restock(list); byKey[1] = list;` |
| a comparer kept in a field or a local, or a collection made with one (`new HashSet<int>(comparer)`, PCS0143) | a comparer is .NET's own object | write it in the call, `list.Sort((a, b) => a.CompareTo(b));` or `list.Sort(new ByHealth())` ([LINQ](linq.md)); keys are compared by their value |
| `GetEnumerator()` | an enumerator is how `foreach` walks a collection | write the `foreach` |
| `LinkedList`, `SortedDictionary`, `SortedSet`, `PriorityQueue` | .NET's own | a `List`, `Dictionary` or `HashSet`, sorted where read in order |
| `IList<T>`, `IEnumerable<T>`, `IDictionary<K, V>` and the like, for a local, a parameter or a field | the simulation holds a collection it knows | the concrete one: `List<T>`, `Dictionary<K, V>` (a property that hands on your field as one of them works, above) |
| `count = set.RemoveWhere(...)` behind `&&`, `||` or `?:` | the loop runs before the line | `int removed = set.RemoveWhere(...);` on a line of its own, then the test |

Every message names the line and says what to write.

## Reading collections from plain C# (HUD / views)

A simulated array such as `int[] switches` works inside the simulation. Plain C# sees only its starting value
(`PCS0601`), including in a PlayMode test. Use `public List<int> switches = new List<int>();` for live reads,
or expose just the count or value the HUD needs in a simulated field.

Plain C# (`MonoBehaviour` HUDs, `[View]` methods) can read simulated lists of numbers, booleans, enums, vectors,
`Entity`, simulated class references, `PurrRigidbody`, `PurrRigidbody2D` and `PurrWheelCollider` references,
`ScriptableObject` assets, and structs of them. A HUD can also read a
`List<string>` event log, `Dictionary<int, int>` resource counts or `HashSet<int>` of discovered IDs directly.
The same collection object is filled from the frame, so a HUD that keeps a reference sees changes and clears.
To change the match from the HUD, send a [command](commands.md). Editing a displayed collection only changes
this machine's copy.
