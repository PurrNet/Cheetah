<!-- Written by the framework's docs tool from its shared page text.md: edit that page and write it again, not this file. -->

# Text and numbers in a simulated game

Text your simulated code keeps (a lap's time, a name, a log) is part of the match: the same characters on every
machine, checked every tick. You write it as you do in your language. This page says how numbers are written into
it, and what is refused.

```csharp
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

**The point is always `.`**, on every machine, whatever language the machine is set to, so every player's match has
the same text. **A number with no format** is written with the fewest digits that read back as the same number:
`0.1`, `2.5`, `3`.

**A half rounds away from zero** where a format cuts decimals: `0.125` with two decimals is `0.13`. What rounds to zero
has no minus sign: `-0.001` with two decimals is `0.00`.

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

**Rounding is Unity's.** A number is written as Unity's C# writes it: a double's first 15 digits (a float's 7), then
a half rounds away from zero. `0.125f.ToString("F2")` is `0.13`, as in the Editor (a .NET 8 program writes `0.12`).
C# in Unity writes a number in the machine's language where none is given: in Unity set to German,
`0.125.ToString("F2")` is `0,13`. A simulated game's text is `0.13` everywhere.

A color is written `RGBA(0.25, 0.5, 1, 1)`, where Unity writes three decimals: `RGBA(0.250, 0.500, 1.000, 1.000)`.

## What is refused, and what to write

| You write | Why | Write instead |
|---|---|---|
| `price.ToString("C")` | money is written in the machine's country's way | `$"${price:N2}"` |
| `x.ToString("E2")`, `x.ToString("G3")` | the simulation's text has no exponents | `F2`, or a pattern such as `0.###` |
| `x.ToString("0.0 m")`, `x.ToString("0%")` | text or a percent sign inside the pattern | `$"{x:0.0} m"`, `P0` or `$"{x * 100:0}%"` |
| `x.ToString("#;(#)")` | sections for negatives | `x < 0 ? ... : ...` |
| `x.ToString("F12")` of a float | a float has 9 decimals that mean something | `F9` or fewer |
| `x.ToString("N0", new CultureInfo("de-DE"))`, `CultureInfo.CurrentCulture` | another machine would write other text | no culture, or `CultureInfo.InvariantCulture` |

Every message names the line and says what to write.

Text you only show (a label set in a `[View]` method, or in a view lambda from what the text is made of) is your
engine's own, with every format it has:

```csharp
[View] void Show() => label.text = speed.ToString("E2");      // fine: plain C#
```
