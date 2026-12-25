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

What a `string` can do in the match: `length`, `includes`, `startsWith`, `endsWith`, `indexOf`, `slice`, `charAt`,
`replaceAll`, `trim`, `+`, and `<`, `<=`, `>`, `>=` (ordinal, by each character's number in Unicode). Another method
(`toUpperCase`, `split`, `padStart`) is refused (`PTS0002`): call it in a `@view`.

## What is refused, and what to write

| You write | Why | Write instead |
|---|---|---|
| `x.toFixed(12)`, `x.toFixed(n)` | a float has 9 decimals that mean something, and the count is a constant | `toFixed(9)` or fewer, written there |
| `` `at ${this.position}` `` | a template shows text, numbers and booleans | its parts: `` `at ${p.x}, ${p.y}, ${p.z}` `` |
| `a.localeCompare(b)` | the order of the machine's language differs between machines | `a < b`, or `names.sort()` |
| a control character but `\n`, `\r`, `\t` in text | it isn't the same text everywhere | leave it out |

Every message names the line and says what to write.

Text you only show (a label set in a `@view` method, or in a view lambda from what the text is made of) is your
engine's own, with every format it has:

```ts
@view show(model: Object3D) {
    label.textContent = this.speed.toExponential(2);          // fine: the page's
}
```
