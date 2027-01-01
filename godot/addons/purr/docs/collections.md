<!-- Written by the framework's docs tool from its shared page collections.md: edit that page and write it again, not this file. -->

# Lists, maps and sets in match state

Your simulated code keeps its state in the lists, maps and sets you already use. They are the match's state like any
other field: sent, rolled back, replayed and checked every tick, the same on every machine. You call the methods you
know. The few that can't mean the same thing in a match are refused on the line, with what to write instead.

```gdscript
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

## What you can call

**Data classes.** A `class` written in a simulated script groups values, and works in fields, arrays, dictionaries,
locals, parameters and returns:

```gdscript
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

```gdscript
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

## Where it differs

Nothing a simulated game does can stop a tick with an exception, and nothing touches memory it shouldn't. Where the
language would throw or fail, the match goes on by one rule: a read past the end of a list, or of a key that isn't
there, gives the type's zero, and a write past the end does nothing.

**Order.** A map and a set go through their keys in the order they were added, always, on every machine.

**What is in a collection isn't blended between ticks.** A frame sees its latest tick, so a position kept in a list moves in
steps on screen. Make each thing that moves [a simulated object of its own](views.md#motion-between-ticks-is-drawn-for-you),
and it's drawn smoothly with no code of yours.

**Sorting** is stable: equal elements keep their order. Text is sorted ordinally, by each character's number in
Unicode, the same on every machine: every capital comes before every small letter, so `"Banana"` comes before
`"apple"`.

## What is refused, and what to write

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

Every message names the line and says what to write.
