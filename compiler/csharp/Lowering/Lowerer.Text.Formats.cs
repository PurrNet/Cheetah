// A number's format in the simulation's text: C#'s standard `F`, `N`, `P`, `D` and `X` with a
// precision, and a pattern of `0`, `#`, `.` and `,` ("00.000", "#,##0"), handed to purr as they are written. purr
// writes them as Unity's class library does with the invariant culture, rounding as it does (engine/src/text.c, by
// purr_str_compare), the same characters on every machine. What is left is refused by name, with what to write:
// `E`, `G` with a precision, `C`, a culture, and a pattern with text, a percent or sections in it.

using System;
using System.Linq;
using Microsoft.CodeAnalysis;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // A C# format as the simulation's text has it, for a value of `type`: "" for the default, null where it is
        // refused (said at `at`).
        string NumberFormat(string format, ITypeSymbol type, SyntaxNode at)
        {
            if (string.IsNullOrEmpty(format))
                return "";
            bool whole = IsWhole(type);
            if (!whole && !IsFraction(type))
                return FormatRefused(at, $"The format `{format}` only works on numbers, not a {type?.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat) ?? "value of unknown type"}. Remove it.");
            if (format.All(c => c == '0' || c == '#' || c == '.' || c == ','))
                return Pattern(format, whole, at);
            char letter = char.ToUpperInvariant(format[0]);
            string digits = format.Substring(1);
            if (!digits.All(char.IsDigit))
                return PatternRefused(format, at);
            int precision = digits.Length == 0 ? -1 : digits.Length > 3 ? 1000 : int.Parse(digits);
            // The most decimals purr writes: every digit a double has past its point that tells it from the next
            int most = type.SpecialType == SpecialType.System_Double ? 17 : 9;
            switch (letter)
            {
                case 'F':
                case 'N':
                case 'P':
                    if (precision > most)
                        return FormatRefused(at, $"The format `{format}` has too many decimals. Use `{letter}{most}` or fewer.");
                    // As C#'s, `F` and `N` alone have two decimals, `P` alone two of the percent
                    return letter.ToString() + (precision < 0 ? 2 : precision);
                case 'D':
                    if (!whole)
                        return FormatRefused(at, $"The format `{format}` only works on whole numbers. Use `F0`, or convert first: `((int)value).ToString(\"{format}\")`.");
                    if (precision > 32)
                        return FormatRefused(at, $"The format `{format}` has too many digits. Use `D32` or fewer.");
                    return precision <= 1 ? "" : "D" + precision;
                case 'X':
                    int bits = type.SpecialType == SpecialType.System_Int64 ? 16 : 8;
                    if (!whole)
                        return FormatRefused(at, $"The format `{format}` only works on whole numbers. Convert first: `((int)value).ToString(\"{format}\")`.");
                    if (precision > bits)
                        return FormatRefused(at, $"The format `{format}` has too many digits. Use `{format[0]}{bits}` or fewer.");
                    return format[0] + (precision <= 0 ? "" : precision.ToString());
                case 'G':
                case 'R':
                    // As the number's own ToString(): the fewest digits that read back as it
                    if (precision < 0)
                        return "";
                    return FormatRefused(at, $"The format `{format}` isn't supported in simulated code. Use `F2` or a pattern like `0.###`.");
                case 'E':
                    return FormatRefused(at, $"The format `{format}` isn't supported in simulated code. Use `F2` or a pattern like `0.###`.");
                case 'C':
                    return FormatRefused(at, $"The format `{format}` isn't supported in simulated code, because it depends on the machine's language. Use `N2` with the currency sign as text: `$\"${{price:N2}}\"`.");
                default:
                    return PatternRefused(format, at);
            }
        }

        // A pattern of `0`, `#`, `.` and `,`, as purr reads it: the digits it writes at least and at most, and the
        // thousands it divides by, within what purr writes (PURR_PATTERN in purr/text.h).
        string Pattern(string format, bool whole, SyntaxNode at)
        {
            int digits = 0, point = -1, first = -1, last = 0, comma = -1, commas = 0;
            foreach (char c in format)
            {
                if (c == '#' || c == '0')
                {
                    if (c == '0' && first < 0)
                        first = digits;
                    digits++;
                    if (c == '0')
                        last = digits;
                }
                else if (c == '.' && point < 0)
                {
                    point = digits;
                }
                else if (c == ',' && digits > 0 && point < 0)
                {
                    commas = comma == digits ? commas + 1 : 1;
                    comma = digits;
                }
            }
            if (digits == 0)
                return FormatRefused(at, $"The format `{format}` has no digits. Use `0` or `#`, like `#,##0.00`.");
            if (point < 0)
                point = digits;
            int least = first >= 0 && first < point ? point - first : 0, decimals = digits - point;
            if (least > 63 || decimals > 63)
                return FormatRefused(at, $"The format `{format}` has too many digits. Use at most 63 {(least > 63 ? "before" : "after")} the point.");
            if (comma == point && commas > 3)
                return FormatRefused(at, $"The format `{format}` has too many commas before the point. Use at most 3, or divide the number first.");
            // A whole number's zeros alone are its digits at least, as `D` writes them
            if (whole && format.All(c => c == '0'))
                return format.Length == 1 ? "" : format.Length <= 32 ? "D" + format.Length : format;
            return format;
        }

        // A format with something in it the simulation's text hasn't got, named
        string PatternRefused(string format, SyntaxNode at)
        {
            string digits = new string(format.Where(c => c == '0' || c == '#' || c == '.' || c == ',').ToArray());
            string rest = new string(format.Where(c => !(c == '0' || c == '#' || c == '.' || c == ',' || c == '\'' || c == '"' || c == '\\')).ToArray());
            string why = format.IndexOf(';') >= 0
                    ? "isn't supported in simulated code, because it has sections (`;`). Use `value < 0 ? ... : ...`"
                : format.IndexOf('%') >= 0 || format.IndexOf('\u2030') >= 0
                    ? "isn't supported in simulated code, because it has a percent sign. Use `P0`, or `$\"{value * 100:0}%\"`"
                : digits.Length > 0 && System.Text.RegularExpressions.Regex.IsMatch(format, "[0#.,][eE][+-]?0")
                    ? "isn't supported in simulated code, because it has an exponent. Use `F2` or a pattern like `0.###`"
                : digits.Length > 0
                    ? $"isn't supported in simulated code, because it has text (`{rest}`). Move the text out: `$\"{{value:{digits}}}{rest}\"`"
                    : "isn't supported in simulated code. Use `F`, `N`, `P`, `D` or `X` (like `F2`), or a pattern of `0`, `#`, `.` and `,` (like `#,##0`)";
            return FormatRefused(at, $"The format `{format}` {why}.");
        }

        string FormatRefused(SyntaxNode at, string message)
        {
            RefuseAt(at, "PCS0552", message);
            return null;
        }
    }
}
