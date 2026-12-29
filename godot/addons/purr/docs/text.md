<!-- Written by the framework's docs tool from its shared page text.md: edit that page and write it again, not this file. -->

# Text and numbers in a simulated game

Text your simulated code keeps (a lap's time, a name, a log) is part of the match: the same characters on every
machine, checked every tick. You write it as you do in your language. This page says how numbers are written into
it, and what is refused.

```gdscript
class_name Lap
extends SimulatedIdentity

var seconds := 0.0
var laps := 0
var points := 0
var time := ""
var board := ""


#@simulate
func _write(delta: float) -> void:
	seconds += delta
	var minutes := int(seconds / 60.0)
	time = "%02d:%06.3f" % [minutes, seconds - minutes * 60]                                 # "01:07.250"
	board = "Lap %02d, %d points, %.1f %% of par" % [laps, points * 1000, seconds / 90.0 * 100.0]  # "Lap 03, 12000 points, 74.7 % of par"
```

**The point is always `.`**, on every machine, whatever language the machine is set to, so every player's match has
the same text. **A number with no format** is written with the fewest digits that read back as the same number:
`0.1`, `2.5`, `3`.

**A half rounds away from zero** where a format cuts decimals: `0.125` with two decimals is `0.13`. What rounds to zero
has no minus sign: `-0.001` with two decimals is `0.00`.

## Number formats

You write it as in GDScript: `str()`, `+` and a `%` format, `"%.2f s" % seconds` or `"%d / %d" % [hp, most]`.

| Format | Writes | Example |
|---|---|---|
| `%s` | the value as `str()` writes it | `"%s" % name` |
| `%d` | a whole number; a float's is cut toward zero | `"%d" % 7.9` is `7` |
| `%f`, `%.2f` | fixed decimals (`%f` alone is six) | `"%.2f" % 3.14159` is `3.14` |
| `%x`, `%X` | a whole number in hex, `-` before a negative's | `"%X" % 255` is `FF` |
| `%v`, `%.1v` | a vector's parts as `%f` writes them | `"%.1v" % Vector2(1, 2.5)` is `(1.0, 2.5)` |
| a width, `0`, `-`, `+` | spaces (or zeros after the sign) to the width, on the right with `-`; `+` before a positive | `"%05.1f" % -2.25` is `-02.3`; `"%+d" % 3` is `+3` |
| `%%` | a `%` | `"%d%%" % 40` is `40%` |

The format is written right before `%`, so its places are known when the game is built. A whole float is written
without `.0`: `str(3.0)` and `"%s" % 3.0` are `3` in the match, where Godot writes `3.0`. So are the parts of
a vector, a color and a rect, and an array's floats: `(1, 2.5)`, `[1, 2.5]`, `[P: (1, 2), S: (3, 4)]`. A float is written with the digits 32 bits have, `0.33333334`, and a very small
one with an exponent: `1E-7`.

**Rounding is the match's own**: a float's first 7 digits, then a half rounds away from zero. `"%.2f" % 1.005` is
`1.01` in the match, where Godot, which keeps a float in 64 bits, writes `1.00`; `"%.2f" % -0.001` is `0.00`, where
Godot writes `-0.00`.

What a `String` can do in the match: `length`, `is_empty`, `contains`, `begins_with`, `ends_with`, `find`, `substr`,
`to_upper`, `to_lower`, `strip_edges`, `replace`, `split`, `casecmp_to`, `nocasecmp_to`, `to_int`, `to_float`, `+`,
`in`, and `<`, `>` (ordinal, by each character's number in Unicode). `to_upper` and `to_lower` change the letters A to Z
only: `"José".to_upper()` is `JOSé`, where Godot gives `JOSÉ`. Another `String` method (`pad_decimals`,
`num_scientific`) is refused (`PGD0022`), with where to move it.

## What is refused, and what to write

| You write | Why | Write instead |
|---|---|---|
| `fmt % x`, with the format in a variable; `text %= x` | its places must be known when the game is built | the format written there: `"%.2f" % x` |
| `"%.12f" % x` | a float has 9 decimals that mean something | `%.9f` or fewer |
| `"%*d" % [width, x]`, `"%.*f" % [n, x]` | a width or precision given as a value | the number in the format: `%5d`, `%.2f` |
| `"%c" % code`, `"%o" % x` | the match writes no character from its number, and no octal | the character in the format; `%d` or `%x` |
| `"%8v" % v` | a width on a whole vector | each part: `"(%6.2f, %6.2f)" % [v.x, v.y]` |
| `"%d %d" % hp`, `"%d" % "hp"` | a place with no value, a value with no place, a number's place given text | one value for each place, of its kind |
| `"%s" % cards` of an array | Godot takes its items as the values, one for each place | `"%s" % [cards]` for the array itself |
| a control character but `\n`, `\r`, `\t` in text (`PGD0029`) | it isn't the same text everywhere | leave it out |

Every message names the line and says what to write.

Text you only show (a label set in a `_process`, or in a view lambda from what the text is made of) is your
engine's own, with every format it has:

```gdscript
func _process(_delta: float) -> void:
	$Label.text = String.num_scientific(speed)               # fine: this machine's
```
