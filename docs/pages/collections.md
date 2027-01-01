---
title: Lists, maps and sets in match state
features: [strings-collections]
---

Your simulated code keeps its state in the lists, maps and sets you already use. They are the match's state like any
other field: sent, rolled back, replayed and checked every tick, the same on every machine. You call the methods you
know. The few that can't mean the same thing in a match are refused on the line, with what to write instead.

```csharp unity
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

```gdscript godot file=scoreboard.gd
class_name Scoreboard
extends SimulatedIdentity

var recent: Array[int] = []
var names: Array[String] = ["zeta", "Alpha", "beta"]
var scores: Dictionary[int, int] = {}
var opened: Dictionary[int, bool] = {}          # a set: the keys are what it holds
var total := 0


#@command @sender
func score(sender: int) -> void:
	scores[sender] = scores.get(sender, 0) + 1
	recent.append(Match.tick)
	if recent.size() > 5:
		recent.remove_at(0)
	opened[scores[sender]] = true


#@simulate
func _tally(_delta: float) -> void:
	names.sort()                                # "Alpha", "beta", "zeta" on every machine
	total = 0
	for player in scores:                       # in the order the keys were added
		total += scores[player]
	if 3 in opened and not names.has("three"):
		names.append("three")
```

```csharp godot-csharp file=Scoreboard.cs
using System.Collections.Generic;

public partial class Scoreboard : SimulatedIdentity
{
    public List<int> Recent = new List<int>();
    public List<string> Names = new List<string> { "zeta", "Alpha", "beta" };
    public Dictionary<PlayerID, int> Scores = new Dictionary<PlayerID, int>();
    public HashSet<int> Opened = new HashSet<int>();
    public int Total;

    [Command]
    public void Score([Sender] PlayerID sender = default)
    {
        Scores[sender] = Scores.GetValueOrDefault(sender) + 1;
        Recent.Add(Match.Tick);
        if (Recent.Count > 5) Recent.RemoveAt(0);
        Opened.Add(Scores[sender]);
    }

    [Simulate]
    void Tally()
    {
        Names.Sort();                             // "Alpha", "beta", "zeta" on every machine
        Total = 0;
        foreach (var pair in Scores) Total += pair.Value;   // in the order the keys were added
        if (Opened.Contains(3) && !Names.Contains("three")) Names.Add("three");
    }
}
```

```ts web
import { command, Match, simulate, Simulated, type i32, type PlayerID, type Sender } from "@purrnet/cheetah";

export class Scoreboard extends Simulated {
    recent: i32[] = [];
    names: string[] = ["zeta", "Alpha", "beta"];
    scores = new Map<PlayerID, i32>();
    opened = new Set<i32>();
    total: i32 = 0;

    @command score(sender: Sender) {
        const now = (this.scores.get(sender) ?? 0) + 1;
        this.scores.set(sender, now);
        this.recent.push(Match.tick);
        if (this.recent.length > 5) this.recent.splice(0, 1);
        this.opened.add(now);
    }

    @simulate tally() {
        this.names.sort();                        // "Alpha", "beta", "zeta" on every machine
        this.total = 0;
        for (const [, n] of this.scores) this.total += n;   // in the order the keys were added
        if (this.opened.has(3) && !this.names.includes("three")) this.names.push("three");
    }
}
```

```cpp unreal
UCLASS()
class AScoreboard : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TArray<int32> Recent;
	UPROPERTY() TArray<FString> Names = { TEXT("zeta"), TEXT("Alpha"), TEXT("beta") };
	UPROPERTY() TMap<FPlayerID, int32> Scores;
	UPROPERTY() TSet<int32> Opened;
	UPROPERTY() int32 Total = 0;

	COMMAND(WithSender) void Score(FPlayerID Sender)
	{
		Scores.FindOrAdd(Sender)++;
		Recent.Add(Match::Tick());
		if (Recent.Num() > 5) Recent.RemoveAt(0);
		Opened.Add(Scores[Sender]);
	}

	SIMULATE() void Tally()
	{
		Names.Sort();                                            // "Alpha", "beta", "zeta" on every machine
		Total = 0;
		for (const auto& [Player, Points] : Scores) Total += Points;   // in the order the keys were added
		if (Opened.Contains(3) && !Names.Contains(TEXT("three"))) Names.Add(TEXT("three"));
	}
};
```

:::unity godot-csharp
## Reading a collection from a HUD

A HUD, a `[View]` method or any other plain C# reads the match's lists, arrays, dictionaries, sets, queues, stacks and
grids (`T[,]`, `T[,,]`) as they are now, with what is in them: numbers, text, simulated objects, your structs, and
[objects of your own classes](state-machines.md#showing-the-state).

- **Read the field each time you show it.** One you keep in a variable may be an older one, as the field can get
  another when the match changes it.
- **Changing one in plain C# is refused** (`PCS0506`): send a [command](commands.md).
- **Which method a field holds isn't shown**, as an `Action` in a struct or a class of yours: the build warns
  (`PCS0601`). Keep an enum beside it, and read that.
:::

## What you can call

:::unity godot-csharp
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

```csharp unity fragment
static void Restock(List<int> shelf) { shelf.Add(3); }
...
Restock(items);   // items has the 3
```

```csharp godot-csharp fragment
static void Restock(List<int> shelf) { shelf.Add(3); }
...
Restock(Items);   // Items has the 3
```

A property that hands on one of your class's collections as it is, to keep the field private, is that field wherever
it's used, by your class and by another through a reference:

```csharp unity fragment
List<ItemStack> slots = new List<ItemStack>();
public IReadOnlyList<ItemStack> Slots => slots;   // or IEnumerable<T>, IReadOnlyCollection<T>, the list's own type
...
if (inventory.Slots.Count > 0) first = inventory.Slots[0];
```

```csharp godot-csharp fragment
List<ItemStack> slots = new List<ItemStack>();
public IReadOnlyList<ItemStack> Slots => slots;   // or IEnumerable<T>, IReadOnlyCollection<T>, the list's own type
...
if (Inventory.Slots.Count > 0) First = Inventory.Slots[0];
```

It works for a `List`, a `Dictionary` (`IReadOnlyDictionary<K, V>`), a `HashSet` and an array, with an `=>` or a `get`
that only returns the field. A property whose code does more (`=> full ? slots : spare`) is refused where it's used,
with that said.

**A list of your own class** works as you'd write it: an element you loop over, index, sort out or look for is the one
in the list, and changing it changes the list's. An object is in one place at a time: to move it to another list, take it
out of the first and add it, in either order: `chest.Add(bag[0]); bag.RemoveAt(0);`, or `bag.Remove(item);` by its variable.

```csharp unity file=Threats.cs allow=PCS0916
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

```csharp godot-csharp file=Threats.cs allow=PCS0916
using System.Collections.Generic;
using System.Linq;

public class Threat
{
    public int Id;
    public float Anger;
}

public partial class Threats : SimulatedIdentity
{
    public List<Threat> All = new List<Threat>(), Left = new List<Threat>();
    public int Target;

    [Simulate]
    void Choose()
    {
        foreach (var threat in All.Where(t => t.Anger > 0)) threat.Anger -= 1f;

        Threat worst = null;
        foreach (var threat in All)
            if (worst == null || threat.Anger > worst.Anger) worst = threat;
        Target = worst != null ? worst.Id : 0;

        var calm = All.Find(t => t.Anger <= 0);
        if (calm != null)
        {
            All.Remove(calm);
            Left.Add(calm);
        }

        var top = All.OrderByDescending(t => t.Anger).Take(2).ToList();
        foreach (var threat in top) threat.Anger *= 0.5f;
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
:::

:::godot
**Data classes.** A `class` written in a simulated script groups values, and works in fields, arrays, dictionaries,
locals, parameters and returns:

```gdscript godot file=backpack.gd project=backpack
class_name Backpack
extends SimulatedIdentity

class Slot:
	var item := 0
	var count := 1

	func _init(id: int, amount := 1) -> void:
		item = id
		count = amount

	func use() -> void:
		count -= 1

var slots: Array[Slot] = []
var held: Slot          # null until something is picked

#@on(spawned)
func _fill() -> void:
	slots.append(Slot.new(1, 20))
	slots.append(Slot.new(2))

#@simulate
func _use(_delta: float) -> void:
	for slot in slots:
		if slot.count > 1:
			slot.use()              # the one in the array
	if held == null and not slots.is_empty():
		held = slots.pop_back()     # moved out of the array
```

`slots[i]`, a loop's variable and `var slot := slots[i]` are the object in the array, as in Godot, and `var tags := slot.tags` is
the object's own array. To get one from a dictionary or make it, put the new one there before anything else looks:
`var slot: Slot = by_id.get(id)`, `if slot == null:`, `slot = Slot.new()`, `by_id[id] = slot`. Another script writes
`Backpack.Slot`. `_process` and views read the same objects off the node, each with its fields and functions. A field can
keep a player, as a script's own does: `var player := 0` in a `class Row:` of a scoreboard.

Two names are one object, as in Godot. After `last = hand` both are the same array, `chest.append(slots[0])` puts the same
`Slot` in both arrays, and a change by either name shows in both. For an array of its own write `last = hand.duplicate()`: it
holds the same objects. `duplicate(true)` of an array or a dictionary of Packed arrays copies those too.
`hand += [card]` gives `hand` a new array, as in Godot, so `last` keeps the old one, where `hand.append(card)` adds to the one
both have. A Packed array made of an `Array[T]`, or handed to a parameter that takes one, is a copy, and so is an `Array[T]`
made of a Packed one. What a signal carries is a copy too: its handler gets the array as it was emitted, and adding to that
leaves the sender's as it is, where Godot's handler has the same array.
`==`, `has`, `find` and `erase` go by which object it is, not by what's in it. What your code never gives a second name is kept
right in the script's own state. The rest is kept beside it and looked up each time, which costs a little more.

What `_process` or a view keeps of such an object is still that object after the match corrects itself: one that the same line
makes again in the same tick, for the same player, is the same object with corrected values, as a node is.
:::

:::godot
`String`, `Array[T]`, `Dictionary[K, V]` and five of the Packed arrays: `PackedInt32Array`, `PackedFloat32Array`,
`PackedVector2Array`, `PackedVector3Array` and `PackedColorArray`. For another, write the `Array[T]`: `Array[String]` for a
`PackedStringArray`. A `Dictionary[K, bool]` is a set: what it holds is
its keys. An untyped `Array` or `Dictionary` is refused (`PGD0005`, `PGD0008`): write the typed one, `Array[int]`,
`Dictionary[int, String]`.

| Collection | What works |
|---|---|
| `Array[T]`, the Packed arrays above | `size`, `is_empty`, `append`, `append_array`, `push_back`, `push_front`, `insert`, `assign`, `fill`, `remove_at`, `erase`, `clear`, `has`, `find`, `rfind`, `count`, `front`, `back`, `pop_back`, `pop_front`, `pop_at`, `slice`, `resize`, `reverse`, `sort`, `max`, `min` and `bsearch` (of `int`, `float` and `String`), `sort_custom`, `filter`, `map`, `reduce`, `any`, `all`, `find_custom`, `pick_random`, `shuffle`, `duplicate`, `[i]`, `[-1]`, `in`, `for` |
| `Dictionary[K, V]` | `size`, `is_empty`, `has`, `has_all`, `get` (with a default too), `get_or_add`, `merge`, `merged`, `assign`, `erase`, `clear`, `keys`, `values`, `duplicate`, `[key]`, `in`, `for` |

The methods that take a function take one `return` written there, `items.filter(func(i: int) -> bool: return i > 3)`, or a
function of your script by name, `items.filter(is_heavy)`, or one a local keeps (below). `pick_random` and `shuffle`
give every machine the same.

What a dictionary's `get` and an array's `front`, `back`, `max`, `min`, `pick_random`, `pop_front`, `pop_back` and `pop_at`
give where there's nothing can be compared with `null`, as in Godot: `if bag.get(id) == null:`, or
`var next = line.pop_front()` and then `while next != null:`. Used as a value without asking, it's the type's zero
(`0`, `""`), and of a data class a new one: `hand.append(deck.pop_back())` of an empty `deck` adds a new `Card`, where
Godot adds `null`.

An array can be written right where it's read: `if hp in [1, 2]:`, `[10, 20, 30][level]`. As in Godot, an array tells an `int`
from a `float`, so `speed in [1, 2]` of a `float` is refused (`PGD0014`): write `speed in [1.0, 2.0]`. `level in range(1, 5)`
is asked without making an array.

A method of an `Array` or a `Dictionary` that isn't in the table is refused (`PGD0022`), with where to move it: a view
or `_process`, where all of Godot's work.

A local can keep a function, of one line or several, to call it or hand it to those methods:

```gdscript godot
class_name Bench
extends SimulatedIdentity

var weights: Array[int] = [1, 5, 9]
var total := 0


#@simulate
func _step(_delta: float) -> void:
	var limit := 4
	var heavy := func(w: int) -> bool: return w > limit
	var add := func(w: int, times := 1) -> void:
		if heavy.call(w):
			total += w * times
	add.call(9)
	add.call(5, 2)
	total += weights.filter(heavy).size()
```

As in Godot, it has a number, a vector or a node as it was where the function was written, and an array, a dictionary
or a data class's object as it is when it's called. Give each of its parameters a type. It can't be put in a field or
an array, passed to your own functions or changed for another (`PGD0127`).
:::

:::web
`T[]`, `Map<K, V>` and `Set<T>`, each with its element type written: `i32[]`, `new Map<PlayerID, i32>()`,
`new Set<i32>()`. A list that a method makes needs no type, as what is put in it says it: `const best = [0, 0]`,
`const free = []; free.push(cell);`. Nor does a map or a set that starts with something: `new Map([["sword", 10], ["bow", 5]])`,
`new Set(["a", "b"])`. Write `new Map<string, i32>([["sword", 10]])` where its numbers go into `i32`s. `readonly i32[]`, `ReadonlyMap` and `ReadonlySet` are the same to the
match. An untyped `new Map()` or `new Set()` and `any[]` are refused (`PTS0001`).

A list can hold lists: `grid: i32[][] = LEVEL.map(row => [...row])`, `Array.from({ length: 8 }, () => [0, 0, 0])`. Change
one through the field, `this.grid[y]![x] = 3`, or by a name, `const row = this.grid[y]!; row.push(4);`. Ask with
`this.grid[y]?.[x] ?? 0` where a place may be outside. Directions can be a constant, `const DIRS = [[1, 0], [0, 1]] as const;`
or `const DIRS: [i32, i32][] = ...`, read with `for (const [dx, dy] of DIRS)`.

An object's type needs no name: `spots: { x: i32; y: i32 }[] = []`, `const best = { id: -1, far: 99 }`, `return { min, max };`.
A number in one is whole where all that you give it is. Name the type where a field starts as `null` or `[]`, which don't say
what comes later: `const slot: Slot = { item: null, count: 0 };`. A list of objects without a named type starts empty when you
add a field to them while you play. With a named type it keeps its items.

| Collection | What works |
|---|---|
| `T[]` | `length`, `[i]`, `at(-1)`, `push`, `pop`, `shift`, `unshift`, `splice(i, 1)` (take one out), `splice(i, 0, x)` (put one in), `splice(i, n, ...)` of several, `const [card] = deck.splice(i, 1);`, `hand.push(...deck.splice(0, 3));`, `includes`, `indexOf`, `sort` (with a numeric comparison, or none for `string[]`), `reverse`, `fill`, `filter`, `map`, `some`, `every`, `find`, `findIndex`, `reduce`, `length = 0`, `slice(from, to)`, `join(", ")`, `flat()`, `flatMap`, `[...items]`, `[...items, 3, ...more]`, `for...of` |
| `Map<K, V>` | `size`, `get(k) ?? d`, `set`, `has`, `delete`, `clear`, `new Map([["a", 1]])`, `new Map(m)`, `for (const [k, v] of map)`, `keys()` and `values()` in a `for...of`, `for (const [k, v] of [...map])` where the loop takes some out or puts some in, `[...map.keys()]` and `[...map.values()]` |
| `Set<T>` | `size`, `add`, `has`, `delete`, `clear`, `new Set([1, 2])`, `new Set(s)`, `new Set(items)`, `for...of`, `[...set]` |

A map's and a set's keys are `i32`, `string`, `PlayerID` or a simulated object; a `number` key is refused (`PTS0001`,
naming `i32`). A list holds numbers, booleans, strings, `Vec2`s, `Vec3`s, `Quat`s, players, simulated objects, your own
objects or lists. The methods that take a function take it written there, `items.filter(x => x > 3)`, and none makes a call for each item.
`items.concat(more)`, `Array.from(items)`, `new Array(4).fill(0)` and `Array.from({ length: 4 }, (_, i) => i * 2)` give
a new list, and `for (const kind in STATS)`, `kind in STATS`, `Object.keys(STATS)` and `Object.values(STATS)` read a
constant object, as `for (const [kind, stat] of Object.entries(STATS))` does.

**A list, a map, a set or an object is in one place at a time.** A variable names the one that is there, as in TypeScript:
`const hand = this.hand; hand.push(card);`, `const slot = this.bag[0]!; slot.count += 1;`. Give a second place a new one (`[]`,
`new Map<K, V>()`), a copy (`[...this.items]`, `this.grid.map(row => [...row])`, `new Map(m)`, `{ ...slot }`), or the one that the first gives up before anything
changes it: `this.chest.push(slot); this.bag.splice(this.bag.indexOf(slot), 1);`. `for (const slot of [...this.bag])` can take out
the one it is at. What a list's `filter`, `sort`, `slice`, `find` or `reduce` picks is the list's own too, in a loop and in a variable for
one of them: `for (const slot of this.bag.filter(s => s.count < 1)) slot.count = 9;`, `const most = [...this.bag].sort((a, b) => b.count - a.count)[0]!;`.
So is the one that a `let most` has after a loop over the list. A list of them in a variable, `const few = this.bag.filter(...)`, is a copy to read.
One that nothing changes, like a price, can be in many. One handed to a method is read there, never changed.

To get one from a map or make it, put the new one there before anything else looks:
`let row = this.rows.get(id); if (!row) { row = []; this.rows.set(id, row); } row.push(1);`.
:::

:::unreal
`TArray<T>`, `TMap<K, V>` and `TSet<K>` by their own names, with `UPROPERTY`, and `Algo::` over them.

| Collection | What works |
|---|---|
| `TArray<T>` | `Num`, `IsEmpty`, `IsValidIndex`, `[I]`, `Last`, `Top`, `Add`, `AddUnique`, `AddDefaulted`, `Emplace`, `Push`, `Pop`, `Insert`, `Append`, `+=`, `Remove`, `RemoveSingle`, `RemoveAt`, `RemoveAtSwap`, `RemoveAll`, `Empty`, `Reset`, `Init`, `SetNum`, `Swap`, `Contains`, `Find`, `FindLast`, `FindByKey`, `FindByPredicate`, `IndexOfByPredicate`, `ContainsByPredicate`, `FilterByPredicate`, `Sort`, `StableSort`, `==`, `for (T& One : Items)` |
| `TMap<K, V>` | `Num`, `IsEmpty`, `Contains`, `Add`, `Emplace`, `[Key]`, `Find`, `FindRef`, `FindChecked`, `FindOrAdd`, `FindKey`, `Remove`, `RemoveAndCopyValue`, `Append`, `Empty`, `Reset`, `GetKeys`, `GenerateKeyArray`, `GenerateValueArray`, `KeySort`, `ValueSort`, `FilterByPredicate`, `CreateIterator`, `for (auto& [Key, Value] : Map)` |
| `TSet<K>` | `Num`, `IsEmpty`, `Contains`, `Add`, `Remove`, `Empty`, `Reset`, `Union`, `Intersect`, `Difference`, `SymmetricDifference`, `Includes`, `Append`, `Array`, `Sort`, `for (K One : Set)` |
| `Algo::` | `AllOf`, `AnyOf`, `NoneOf`, `CountIf`, `Find`, `FindBy`, `IndexOf`, `MinElementBy`, `MaxElementBy`, `Accumulate`, `TransformAccumulate`, `Transform`, `CopyIf`, `ForEach`, `Sort`, `SortBy`, `Reverse` and their like |

Those that take a lambda take one written there, a function or a field (`Algo::SortBy(Slots, &FSlot::Weight)`). `T&`, a pointer
from `Find` and a loop's `auto&` are the item itself, as in C++: what you change by one is changed in the array.

A key is a whole number, an `FString`, an enum, an `FPlayerID`, an `FIntPoint`, an `FIntVector` or a pointer to a simulated Actor.
A Blueprint's array, map and set nodes are the same functions.
:::

## Where it differs

Nothing a simulated game does can stop a tick with an exception, and nothing touches memory it shouldn't. Where the
language would throw or fail, the match goes on by one rule: a read past the end of a list, or of a key that isn't
there, gives the type's zero, and a write past the end does nothing.

:::unity godot-csharp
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
:::

:::web
In simulated code, `pop()` on an empty list gives the element type's zero. TypeScript still checks the standard
array signature, so `todo.pop()` on an `i32[]` can have type `i32 | undefined` (`PTS0010` when used as an `i32`).
Write `const at: i32 = todo.pop()!;` in simulated code. The `!` only affects type checking. Where the list may be
empty, ask as in JavaScript: `const at = todo.pop(); if (at === undefined) return;`. `shift()` works the same way.

An item that isn't there is `undefined` where you ask for it, compare it or show it, as in JavaScript:
`this.items[i] === undefined`, `this.items[i] ?? 0`, `` `${this.items[i]}` ``. Kept in a field or worked with, it is the
type's zero.

`charAt` past the end of a text gives `""`.

`items[items.length] = x` adds `x`, as `items.push(x)` does. A write further on does nothing, where JavaScript makes the
list longer and leaves holes in it.

An object you take from a list or a map (`[i]`, `find`, `get`, a loop's) is the one in it. Changing it after a line that may
have moved it, such as a `sort`, is an error (`PTS0002`): do that before the line, or look in the list again after it. An
`await` is such a line where any of your simulated code moves what is in the list, as that may run while the method waits.

A `filter`'s list, and what you give to a method, hold copies: read what you need of them before a line that changes the one
in the list, or it's an error too.
:::

:::unreal
- `Items[I]` past the end, `Map[Key]` of a key that isn't there and `Pop()` of an empty array are where Unreal's own checks stop the
  game: the match reads the type's zero.
- A `TMap`'s `FString` key is matched by its case, where Unreal's takes `"Ann"` and `"ann"` as one.
- `Reserve` and `Shrink` do nothing: the match keeps room by itself.
:::

**Order.** A map and a set go through their keys in the order they were added, always, on every machine.

:::unity godot-csharp
.NET does the same until something is removed, and then promises no order. If your code reads a dictionary's keys in
order, sort them:

```csharp unity fragment
var keys = new List<int>(prices.Keys);
keys.Sort();
```

```csharp godot-csharp fragment
var keys = new List<int>(Prices.Keys);
keys.Sort();
```
:::

:::unreal
Unreal's does the same until something is removed. `KeySort` puts a map in the order you want.
:::

**What is in a collection isn't blended between ticks.** A frame sees its latest tick, so a position kept in a list moves in
steps on screen. Make each thing that moves [a simulated object of its own](views.md#motion-between-ticks-is-drawn-for-you),
and it's drawn smoothly with no code of yours.

**Sorting** is stable: equal elements keep their order. Text is sorted ordinally, by each character's number in
Unicode, the same on every machine: every capital comes before every small letter, so `"Banana"` comes before
`"apple"`.

:::unity godot-csharp
.NET's `List.Sort` isn't stable, so a sort that was right in .NET is right here. .NET's `Sort()` of strings follows
the language the machine is set to; the simulation's is ordinal ([LINQ](linq.md), Text in order). `BinarySearch` finds
the same element .NET's does among equal ones.
:::

:::web
`localeCompare` is refused (`PTS0002`): compare with `<` and `>`, or `names.sort()`. A text's `length`, `indexOf`,
`slice`, `charAt` and `text[i]` count characters, where TypeScript counts UTF-16 units: the two differ only past U+FFFF (an
emoji is one character here, two units there).
:::

:::unreal
An `FString`'s own order ignores case, as in Unreal: `"apple"` comes before `"Banana"`. Unreal's `Sort` isn't stable, and the
match's is, so `Sort` and `StableSort` are the same there.
:::

## What is refused, and what to write

:::unity godot-csharp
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
| `Restock(new List<int>())` where `Restock` changes it | the change would have nowhere to go | `var made = new List<int>(); Restock(made);` |
| `rows[0].Others = rows;`, a property with a `set` of its own that can take the array or list its element is in | in C# `value` is that array and shows what the `set` changes; in the simulation it's a copy from before | give it only what it needs, such as `rows.Length`, or, where the element is a struct, set it on a copy: `var row = rows[0]; row.Others = (Row[])rows.Clone(); rows[0] = row;` |
| a comparer kept in a field or a local, or a collection made with one (`new HashSet<int>(comparer)`, PCS0143) | a comparer is .NET's own object | write it in the call, `list.Sort((a, b) => a.CompareTo(b));` or `list.Sort(new ByHealth())` ([LINQ](linq.md)); keys are compared by their value |
| `GetEnumerator()` | an enumerator is how `foreach` walks a collection | write the `foreach` |
| `LinkedList`, `SortedDictionary`, `SortedSet`, `PriorityQueue` | .NET's own | a `List`, `Dictionary` or `HashSet`, sorted where read in order |
| `IList<T>`, `IEnumerable<T>`, `IDictionary<K, V>` and the like, for a local, a parameter or a field | the simulation holds a collection it knows | the concrete one: `List<T>`, `Dictionary<K, V>` (a property that hands on your field as one of them works, above) |
| `count = set.RemoveWhere(...)` behind `&&`, `||` or `?:` | the loop runs before the line | `int removed = set.RemoveWhere(...);` on a line of its own, then the test |
:::

:::godot
| You write | Why | Write instead |
|---|---|---|
| `var items := []`, `var bag: Dictionary = {}` | the match holds a collection of one type | `var items: Array[int] = []`, `var bag: Dictionary[int, String] = {}` |
| a method not in the table above | it isn't the match's | a `for` loop, or the call in a view or `_process` |
| `tags.set(0, 3)`, `names.set(id, "Ada")` | it isn't the match's | `tags[0] = 3`, `names[id] = "Ada"` |
| `var path: PackedInt32Array = rows[0]` after `var rows := [steps, packed]`, an `Array[int]` and a Packed array (`PGD0139`) | Godot copies the one and not the other | two names, or two arrays |
| a function of several lines inside `items.filter(...)` and the like | the call becomes a loop around one value | a function of your script, by its name: `items.filter(is_heavy)`, or one a local keeps |
| `step = func(n: int) -> int: return n * 3` of a local that keeps another (`PGD0127`), `var step: Callable` in the script (`PGD0005`) | the match's state holds values, not functions | a local for each function, or a field that says which, and an `if` or a `match` where you call it |
| `sort()` of an `Array` that isn't of `int`, `float` or `String` | the match orders numbers and text by itself | `items.sort_custom(func(a: Item, b: Item) -> bool: return a.weight < b.weight)` |
| `slots[0] = null`, `slots.resize(4)` of a data class (`PGD0126`) | an element is always an object | take it out, `slots.remove_at(0)`, or keep a `var used := false` in the class |
| `seen.append(target)`, where `target` may be `null` (`PGD0126`) | an element is always an object | `if target != null:` on the line before |
| `bag == chest`, `bags.has(bag)` of arrays of a data class (`PGD0126`) | Godot compares them object by object | a `for` loop over what's in them |
| a data class that `extends` another, or has a `signal` or a `static` (`PGD0123`) | it holds values | a field of the other class, and the rest in the script around it |
| a command parameter that is an `Array[String]`, a `PackedStringArray`, a `Dictionary` or a nested `Array` (`PGD0055`) | a command carries plain values, `String`, nodes and `Array`s of plain values | send each text in a command of its own, or a number that stands for it |
:::

:::web
| You write | Why | Write instead |
|---|---|---|
| `const pick = c ? this.items : this.more; pick.push(2);` (`PTS0002`) | in TypeScript `pick` is one of the two lists; in the match it would be a copy | `if (c) this.items.push(2); else this.more.push(2);` |
| `this.last = this.hand; this.hand.push(3);` (`PTS0002`) | in TypeScript both fields hold one list; in the match each keeps its own | a copy, `this.last = [...this.hand];`, or a new one on the next line: `this.hand = [];` |
| `this.equipped = this.bag[0]!;` of an object the match changes, while it stays there (`PTS0002`) | the object would be in two places | its place or its id: `this.equippedAt = 0;`, then `this.bag[this.equippedAt]!` |
| `this.low = this.slots.filter(s => s.count < 2); this.slots[0]!.count++;`, or `[...this.slots]`, `{ ...bag }` with a list in it (`PTS0002`) | in TypeScript both hold the same objects; in the match each has its own | `this.slots = this.slots.filter(...)`, a variable you only read, a copy of each, `.map(s => ({ ...s }))`, their indexes, or a `Simulated` class, whose objects are the same ones everywhere |
| `const n = items.push(x)` | `push` gives nothing back | `items.push(x);`, then `const n = items.length;` |
| `items.sort()` of a list that isn't of text | it would sort numbers as text | `items.sort((a, b) => a - b)` |
| `a === b` of lists, maps or sets | it would ask whether they are one object | compare their sizes and elements in a loop |
| a list, a map or a set in an `Input` | an input is sent every tick, and holds plain values | a number for each, or a command |
| a `string[]`, a `Map` or a `Set` as a command's parameter | a command carries text and plain lists | send each text in a command of its own |
:::

:::unreal
| You write | Why | Write instead |
|---|---|---|
| `TMap<float, int32>`, a struct as a key | two machines must agree which keys are the same one | a key of the kinds above: `FMath::RoundToInt(X)`, an `FIntVector` |
| `const FSlot* Best` kept in a field | an item has no address the match could send | its index, or its key |
| `Items.GetData()`, `Heapify`, `SetNumUninitialized` | the match plans its own memory | `Items[I]`, `Sort`, `SetNum` |
| `TArray<TArray<int32>>` as a `UPROPERTY` | Unreal refuses it too | a `USTRUCT` with the inner array |
| a list changed in `Tick` or a widget | it would change this machine's copy | a [command](commands.md) |
:::

Every message names the line and says what to write.

:::web
## Reading them from the page

The page reads a list as a frozen array, a map as a `Map` and a set as a `Set`, in the order the match keeps, with
simulated objects as the live objects. Text is a plain string.
:::
