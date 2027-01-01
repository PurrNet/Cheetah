---
title: Text and numbers in a simulated game
features: [strings-collections]
---

Text your simulated code keeps (a lap's time, a name, a log) is part of the match: the same characters on every
machine, checked every tick. You write it as you do in your language. This page says how numbers are written into
it, and what is refused.

```csharp unity
public class Lap : SimulatedIdentity
{
    public float seconds;
    public int laps, points;
    public string time = "", board = "";

    [Simulate]
    void Write()
    {
        seconds += Match.deltaTime;
        int minutes = (int)(seconds / 60f);
        time = minutes.ToString("00") + ":" + (seconds - minutes * 60).ToString("00.000");   // "01:07.250"
        board = $"Lap {laps:D2}, {points * 1000:N0} points, {seconds / 90f:P1} of par";  // "Lap 03, 12,000 points, 74.7 % of par"
    }
}
```

```gdscript godot file=lap.gd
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

```csharp godot-csharp file=Lap.cs
public partial class Lap : SimulatedIdentity
{
    public float Seconds;
    public int Laps, Points;
    public string Time = "", Board = "";

    [Simulate]
    void Write()
    {
        Seconds += Match.DeltaTime;
        int minutes = (int)(Seconds / 60f);
        Time = minutes.ToString("00") + ":" + (Seconds - minutes * 60).ToString("00.000");   // "01:07.250"
        Board = $"Lap {Laps:D2}, {Points * 1000:N0} points, {Seconds / 90f:P1} of par";  // "Lap 03, 12,000 points, 74.7 % of par"
    }
}
```

```ts web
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

```cpp unreal
UCLASS()
class ALap : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() float Seconds = 0;
	UPROPERTY() int32 Laps = 0;
	UPROPERTY() int32 Points = 0;
	UPROPERTY() FString Time;
	UPROPERTY() FString Board;

	SIMULATE() void Write()
	{
		Seconds += Match::DeltaTime();
		const int32 Minutes = FMath::FloorToInt(Seconds / 60);
		Time = FString::Printf(TEXT("%02d:%06.3f"), Minutes, Seconds - Minutes * 60);    // "01:07.250"
		Board = FString::Printf(TEXT("Lap %02d, %s points, %.1f%% of par"),              // "Lap 03, 12,000 points, 74.7% of par"
			Laps, *FString::FormatAsNumber(Points * 1000), Seconds / 90 * 100);
	}
};
```

**The point is always `.`**, on every machine, whatever language the machine is set to, so every player's match has
the same text. **A number with no format** is written with the fewest digits that read back as the same number:
`0.1`, `2.5`, `3`.

**A half rounds away from zero** where a format cuts decimals: `0.125` with two decimals is `0.13`. What rounds to zero
has no minus sign: `-0.001` with two decimals is `0.00`.

:::unity godot-csharp
## Number formats

You write it as in C#: `$"..."`, `string.Format`, `ToString("F2")`, `+` and a `StringBuilder`.
A method can append to a `StringBuilder` it is given: its caller has the text too, as in C#.

| Format | Writes | Example |
|---|---|---|
| `F` and decimals | fixed decimals (`F` alone is `F2`) | `3.14159f.ToString("F2")` is `3.14` |
| `N` and decimals | `,` between thousands | `1234567.ToString("N0")` is `1,234,567` |
| `P` and decimals | a percent, with a space | `0.125f.ToString("P1")` is `12.5 %` |
| `D` and digits | a whole number with zeros in front | `7.ToString("D3")` is `007` |
| `X`, `x` and digits | a whole number in hex | `255.ToString("X4")` is `00FF` |
| a pattern of `0`, `#`, `.` and `,` | `0` a digit always, `#` one where the number has it, `,` thousands | `lapTime.ToString("00.000")` is `07.250`; `"#,##0"` |

They work in `ToString`, in `$"{x:F2}"`, in `string.Format`, `StringBuilder.AppendFormat` and `Debug.LogFormat`.

Thousands are always parted by `,`. Passing `CultureInfo.InvariantCulture` is allowed and changes nothing. A bool is
written `true` and `false`, where C#'s text of one is `True` and `False`: text compared with `"True"` is never equal.
A zero is written `0`, where .NET writes `-0` for the one that `-x` gives, and a big number is written in full:
`1e20f` is `100000000000000000000`, where .NET writes `1E+20`.
`AppendLine` adds `"\n"` on every machine.

A value of your own struct or data class is written by its own `ToString()`, as in C#. With none, the match writes its
fields, `Price { coins = 5 }`, where C# writes the type's name. It does so for classes that derive from one another too,
and in a generic method or type for a value of its `T`. An event, an input and a scene have no `ToString()` of their own
in the match. A tuple and a dictionary's entry are written with the names of their parts: write the parts yourself,
`$"{pair.Key}: {pair.Value}"`.

Some `ToString()`s can't run in the match. A warning says so (PCS0946), and all the match's text of such a value is its
fields. It's one that:

- uses what the match doesn't have, such as a `TimeSpan`
- reads a `static readonly` that isn't written out as plain values: `{ 10, 50 }` and `new Item("Sword", 3)` are,
  `MakeSteps()` isn't, nor is an `Item` whose constructor does more than set its fields, join text with `+` and add
  numbers, nor one of classes that derive from one another
- reads a `static readonly` list of texts or dictionary of its own struct: keep those in a static class
- reads another object, input, a static that changes or a static class's table, where a property, an operator or a
  `string.Join` makes the text
- reads another object or input, where a `[Local]` method makes the text
- reads input, where code that an event calls makes the text

What a field starts with runs no `ToString()` either. `public string label = "Costs " + new Price(5);` has the fields of
the price, as `new Price(5).ToString()` does there, and the same warning says so.

## What text can do

| You write | What it does |
|---|---|
| `Contains`, `StartsWith`, `EndsWith`, `IndexOf`, `LastIndexOf`, `Replace`, `Substring`, `Trim` | as in C#, by each character's number (ordinal) |
| `PadLeft`, `PadRight`, `Insert`, `Remove`, `TrimStart`, `TrimEnd`, `Split`, `ToCharArray` | as in C#; a `Split` takes no count |
| `string.Join(", ", names)`, `string.Concat(...)` | of an array, a list, a LINQ chain, or values |
| `text[0]`, `text[1..4]`, `text[..^1]`, `new string('-', 5)` | as in C#; past an end it gives what is there, where C# throws |
| `Equals`, `string.Compare`, and a `StringComparison` | use `Ordinal` or `OrdinalIgnoreCase` |
| `char.IsDigit`, `IsLetter`, `IsLetterOrDigit`, `IsUpper`, `IsLower`, `IsWhiteSpace` | as .NET 8 answers, for every character |
| `ToUpper`, `ToLower`, of text or a character | letters A to Z only: `"é".ToUpper()` stays `"é"`, where C# gives `"É"` |
| `int.TryParse`, `float.TryParse` | read a number, with spaces around it or a `+` before it as in C#; `int.Parse` is refused, as nothing is thrown in a match |
| `Enum.TryParse`, `IsDefined`, `GetName`, `GetNames`, `GetValues` | as in C#, of an enum you name; `GetName` of a number with no name is `""`, where C# gives null; `Enum.Parse` is refused, as it throws |
:::

:::unity
**Rounding is Unity's.** A number is written as Unity's C# writes it: a double's first 15 digits (a float's 7), then
a half rounds away from zero. `0.125f.ToString("F2")` is `0.13`, as in the Editor (a .NET 8 program writes `0.12`).
C# in Unity writes a number in the machine's language where none is given: in Unity set to German,
`0.125.ToString("F2")` is `0,13`. A simulated game's text is `0.13` everywhere.

A color is written `RGBA(0.25, 0.5, 1, 1)`, where Unity writes three decimals: `RGBA(0.250, 0.500, 1.000, 1.000)`.
:::

:::godot-csharp
**Rounding is the match's own**: a double's first 15 digits (a float's 7), then a half rounds away from zero.
`0.125f.ToString("F2")` is `0.13` in the match, where .NET 8 writes `0.12`. .NET writes a number in the machine's
language where none is given (`0,13` on a machine set to German); the match writes `0.13` everywhere.

A color is written `RGBA(0.25, 0.5, 1, 1)`, where Godot writes `(0.25, 0.5, 1, 1)`.
:::

:::godot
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
:::

:::godot
**Rounding is the match's own**: a float's first 7 digits, then a half rounds away from zero. `"%.2f" % 1.005` is
`1.01` in the match, where Godot, which keeps a float in 64 bits, writes `1.00`; `"%.2f" % -0.001` is `0.00`, where
Godot writes `-0.00`.

What a `String` can do in the match: `length`, `is_empty`, `contains`, `begins_with`, `ends_with`, `find`, `substr`,
`to_upper`, `to_lower`, `strip_edges`, `replace`, `split`, `casecmp_to`, `nocasecmp_to`, `to_int`, `to_float`, `+`,
`in`, and `<`, `>` (ordinal, by each character's number in Unicode). `to_upper` and `to_lower` change the letters A to Z
only: `"José".to_upper()` is `JOSé`, where Godot gives `JOSÉ`. Another `String` method (`pad_decimals`,
`num_scientific`) is refused (`PGD0022`), with where to move it.
:::

:::web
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
:::

:::unreal
## Number formats

You write it as in Unreal: `FString::Printf`, `FString::FromInt`, `FString::SanitizeFloat`, `+` and `Appendf`.

| Format | Writes | Example |
|---|---|---|
| `%d`, `%i`, `%u` | a whole number | `Printf(TEXT("%d"), 7)` is `7` |
| `%f`, `%.2f` | fixed decimals (`%f` alone is six) | `Printf(TEXT("%.2f"), 3.14159f)` is `3.14` |
| `%x`, `%X` | a whole number in hex | `Printf(TEXT("%X"), 255)` is `FF` |
| `%s`, `%c` | a text, given as `*Name`; one character | `Printf(TEXT("%s"), *Name)` |
| a width, `0`, `-`, `+` | spaces (or zeros after the sign) to the width, on the right with `-`; `+` before a positive | `Printf(TEXT("%05.1f"), -2.25f)` is `-02.3` |
| `%%` | a `%` | `Printf(TEXT("%d%%"), 40)` is `40%` |

`SanitizeFloat` writes the fewest digits (`0.1`, `3.0`), and `FormatAsNumber` puts a `,` between thousands.

**A half rounds away from zero** in the match (`%.1f` of `0.25` is `0.3`), where Unreal's `Printf` writes `0.2`, and what rounds
to zero has no minus sign: `%.2f` of `-0.001` is `0.00`, where Unreal writes `-0.00`.

What an `FString` can do in the match is Unreal's: `Len`, `Contains`, `StartsWith`, `EndsWith`, `Find`, `Left`, `Right`, `Mid`,
`Replace`, `TrimStartAndEnd`, `ToUpper`, `ToLower`, `Split`, `ParseIntoArray`, `Join`, `IsNumeric`, `FCString::Atoi` and the rest. As in
Unreal, `==` and what looks for text ignore case unless you say `ESearchCase::CaseSensitive`. `Len` counts characters, so an
emoji is one, where Unreal counts two.

An `FName` is a name to compare: `UPROPERTY() FName Clan = TEXT("Wild");`, `Clan == TEXT("wild")`, `Clan.ToString()`, `FName(*Text)`,
`IsNone()`, a `TMap`'s key, a command's argument. The match compares its text, so a field that holds one of a few choices is
better an enum. One read back from a map's keys or a set is in small letters: `Wild` comes back as `wild`.
:::

## What is refused, and what to write

:::unity godot-csharp
| You write | Why | Write instead |
|---|---|---|
| `price.ToString("C")` | money is written in the machine's country's way | `$"${price:N2}"` |
| `x.ToString("E2")`, `x.ToString("G3")` | the simulation's text has no exponents | `F2`, or a pattern such as `0.###` |
| `x.ToString("0.0 m")`, `x.ToString("0%")` | text or a percent sign inside the pattern | `$"{x:0.0} m"`, `P0` or `$"{x * 100:0}%"` |
| `x.ToString("#;(#)")` | sections for negatives | `x < 0 ? ... : ...` |
| `x.ToString("F12")` of a float | a float has 9 decimals that mean something | `F9` or fewer |
| `x.ToString("N0", new CultureInfo("de-DE"))`, `CultureInfo.CurrentCulture` | another machine would write other text | no culture, or `CultureInfo.InvariantCulture` |
:::

:::godot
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
:::

:::web
| You write | Why | Write instead |
|---|---|---|
| `x.toFixed(12)`, `x.toFixed(n)` | a float has 9 decimals that mean something, and the count is a constant | `toFixed(9)` or fewer, written there |
| `` `at ${this.position}` `` | a template shows text, numbers and booleans | its parts: `` `at ${p.x}, ${p.y}, ${p.z}` `` |
| `a.localeCompare(b)` | the order of the machine's language differs between machines | `a < b`, or `names.sort()` |
| a control character but `\n`, `\r`, `\t` in text | it isn't the same text everywhere | leave it out |
| `text.replaceAll("-", "[$&]")` | the match can't put what was found in the new text | the text itself, or `$$&` for the characters `$&` |
:::

:::unreal
| You write | Why | Write instead |
|---|---|---|
| `FString::Printf(*Format, X)` | its places must be known when the game is built | the format written there: `TEXT("%.2f")` |
| `%e`, `%g`, `%*d` | the match's text has no exponents, and a width is a number in the format | `%.2f`, `%5d`, `LeftPad(Width)` |
| `%d` of a `float`, `%f` of an `int32` | a place takes a value of its kind | `FMath::RoundToInt(X)`, or `%.1f` |
| `FText::AsNumber(X)`, `FText::AsPercent(X)` | they write in the machine's own language | `FString::FormatAsNumber(X)`, `Printf(TEXT("%.0f%%"), X * 100)` |
| `Text[0] = 'x'` | a text isn't changed one character at a time | `Text = TEXT("x") + Text.Mid(1)` |
:::

Every message names the line and says what to write.

Text you only show (a label set in a {{view-method}}, or in a view lambda from what the text is made of) is your
engine's own, with every format it has:

```csharp unity fragment
[View] void Show() => label.text = speed.ToString("E2");      // fine: plain C#
```

```gdscript godot fragment
func _process(_delta: float) -> void:
	$Label.text = String.num_scientific(speed)               # fine: this machine's
```

```csharp godot-csharp fragment
[View] void ShowSpeed() => Label.Text = Speed.ToString("E2"); // fine: plain C#
```

```ts web fragment
@view show(model: Object3D) {
    label.textContent = this.speed.toExponential(2);          // fine: the page's
}
```

```cpp unreal fragment
void ACar::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Label->SetText(FText::AsNumber(Speed));   // fine: this machine's, in its own language
}
```
