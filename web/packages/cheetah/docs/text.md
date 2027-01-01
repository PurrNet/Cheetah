<!-- Written by the framework's docs tool from its shared page text.md: edit that page and write it again, not this file. -->

# Text and numbers in a simulated game

Text your simulated code keeps (a lap's time, a name, a log) is part of the match: the same characters on every
machine, checked every tick. You write it as you do in your language. This page says how numbers are written into
it, and what is refused.

```ts
import { Match, simulate, Simulated, type i32 } from "@purrnet/cheetah";

export class Lap extends Simulated {
    seconds = 0;
    laps: i32 = 0;
    points: i32 = 0;
    time = "";
    board = "";

    @simulate write() {
        this.seconds += Match.deltaTime;
        this.time = `${this.seconds.toFixed(3)} s`;                       // "67.250 s"
        this.board = `Lap ${this.laps}, ${this.points * 1000} points`;    // "Lap 3, 12000 points"
    }
}
```

**The point is always `.`**, on every machine, whatever language the machine is set to, so every player's match has
the same text. **A number with no format** is written with the fewest digits that read back as the same number:
`0.1`, `2.5`, `3`.

**A half rounds away from zero** where a format cuts decimals: `0.125` with two decimals is `0.13`. What rounds to zero
has no minus sign: `-0.001` with two decimals is `0.00`.

## Numbers in TypeScript

`${x}`, `String(n)`, `n.toString()` and `+` of text write a number with its fewest digits. `x.toFixed(n)` writes `n`
decimals, up to 9, with `n` written there: `(1.005).toFixed(2)` is `1.01`.

**A half rounds away from zero** in the match, by the digits a 32-bit float shows: `toFixed(1)` of an `f32` of 1.45 is
`1.5`, where JavaScript writes `1.4`. A very small or very large number has a capital `E`: `5E-8`, where JavaScript
writes `5e-8`. `trim` takes off spaces, tabs and line ends, and leaves the rarer spaces JavaScript also takes off (a
no-break space, `\u00a0`).

What a `string` can do in the match: `length`, `includes`, `startsWith`, `endsWith`, `indexOf`, `slice`, `charAt`,
`text[i]`, `for (const c of text)`, `split`, `replaceAll`, `repeat`, `padStart`, `padEnd`, `trim`, `+`, and `<`, `<=`,
`>`, `>=` (ordinal, by each character's number in Unicode). `names.join(", ")` makes one text of a list's texts, numbers
or booleans. Another method (`toUpperCase`, `replace`) is refused (`PTS0002`): call it in a `@view`.

`split` takes a text, and not a `RegExp` or a limit: `line.split(",").slice(0, 2)`. `split("")` gives each character, as
`for ... of` does.

## What is refused, and what to write

| You write | Why | Write instead |
|---|---|---|
| `x.toFixed(12)`, `x.toFixed(n)` | a float has 9 decimals that mean something, and the count is a constant | `toFixed(9)` or fewer, written there |
| `` `at ${this.position}` `` | a template shows text, numbers and booleans | its parts: `` `at ${p.x}, ${p.y}, ${p.z}` `` |
| `a.localeCompare(b)` | the order of the machine's language differs between machines | `a < b`, or `names.sort()` |
| a control character but `\n`, `\r`, `\t` in text | it isn't the same text everywhere | leave it out |
| `text.replaceAll("-", "[$&]")` | the match can't put what was found in the new text | the text itself, or `$$&` for the characters `$&` |

Every message names the line and says what to write.

Text you only show (a label set in a `@view` method, or in a view lambda from what the text is made of) is your
engine's own, with every format it has:

```ts
@view show(model: Object3D) {
    label.textContent = this.speed.toExponential(2);          // fine: the page's
}
```
