<!-- Written by the framework's docs tool from its shared page collections.md: edit that page and write it again, not this file. -->

# Lists, maps and sets in match state

Your simulated code keeps its state in the lists, maps and sets you already use. They are the match's state like any
other field: sent, rolled back, replayed and checked every tick, the same on every machine. You call the methods you
know. The few that can't mean the same thing in a match are refused on the line, with what to write instead.

```ts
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

## What you can call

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

## Where it differs

Nothing a simulated game does can stop a tick with an exception, and nothing touches memory it shouldn't. Where the
language would throw or fail, the match goes on by one rule: a read past the end of a list, or of a key that isn't
there, gives the type's zero, and a write past the end does nothing.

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

**Order.** A map and a set go through their keys in the order they were added, always, on every machine.

**What is in a collection isn't blended between ticks.** A frame sees its latest tick, so a position kept in a list moves in
steps on screen. Make each thing that moves [a simulated object of its own](views.md#motion-between-ticks-is-drawn-for-you),
and it's drawn smoothly with no code of yours.

**Sorting** is stable: equal elements keep their order. Text is sorted ordinally, by each character's number in
Unicode, the same on every machine: every capital comes before every small letter, so `"Banana"` comes before
`"apple"`.

`localeCompare` is refused (`PTS0002`): compare with `<` and `>`, or `names.sort()`. A text's `length`, `indexOf`,
`slice`, `charAt` and `text[i]` count characters, where TypeScript counts UTF-16 units: the two differ only past U+FFFF (an
emoji is one character here, two units there).

## What is refused, and what to write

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

Every message names the line and says what to write.

## Reading them from the page

The page reads a list as a frozen array, a map as a `Map` and a set as a `Set`, in the order the match keeps, with
simulated objects as the live objects. Text is a plain string.
