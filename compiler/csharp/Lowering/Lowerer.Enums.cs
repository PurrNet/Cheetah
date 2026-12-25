// .NET's functions of an enum's names: `Enum.TryParse`, `IsDefined`, `GetName` and `GetNames`. The enum's members are
// known as the game is compiled, so each is a small function of that enum's, written into the game where it is asked.
// `Enum.GetValues` is in Lowerer.Arrays.Whole.cs.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // A static of `System.Enum` but GetValues. Null for any other call.
        string EnumCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (method.ContainingType?.SpecialType != SpecialType.System_Enum || !method.IsStatic)
                return null;
            var args = call.ArgumentList.Arguments.Select(a => a.Expression).ToList();
            ITypeSymbol named = null;
            if (method.IsGenericMethod)
                named = method.TypeArguments[0];
            else if (args.Count > 0 && Strip(args[0]) is TypeOfExpressionSyntax of)
            {
                named = model.GetTypeInfo(of.Type).Type;
                args.RemoveAt(0);
            }
            if (!(named is INamedTypeSymbol { TypeKind: TypeKind.Enum } type))
                return Refused(call, $"`Enum.{method.Name}` needs to know the enum here. Write it out: `Enum.{method.Name}(typeof(Kind), ...)`.");
            switch (method.Name)
            {
                case "GetNames" when args.Count == 0:
                {
                    string list = EnumPrefix(type, call) + "_Names";
                    return Use(list, "// .NET's Enum.GetNames of " + type.Name + "\nList<string> " + list + "() { return [" + string.Join(", ", EnumMembers(type).Select(f => "\"" + f.Name + "\"")) + "]; }\n") + "()";
                }
                case "GetName" when args.Count == 1:
                    if (!Same(model.GetTypeInfo(args[0]).Type, type))
                        return Refused(call, $"`Enum.GetName` takes a `{type.Name}` in simulated code: `Enum.GetName(typeof({type.Name}), ({type.Name}){Short(args[0])})`.");
                    return EnumName(type, call) + "(" + Expression(args[0]) + ")";
                case "IsDefined" when args.Count == 1:
                {
                    var asked = model.GetTypeInfo(args[0]).Type;
                    if (IsText(asked))
                        return EnumHasName(type, call) + "(" + Expression(args[0]) + ")";
                    if (Same(asked, type))
                        return EnumHas(type, call) + "(int(" + Expression(args[0]) + "))";
                    if (asked?.SpecialType == SpecialType.System_Int32 || asked?.SpecialType == SpecialType.System_Byte && type.EnumUnderlyingType?.SpecialType == SpecialType.System_Byte)
                        return EnumHas(type, call) + "(" + Expression(args[0]) + ")";
                    return Refused(call, $"`Enum.IsDefined` takes a `{type.Name}`, an `int` or a name in simulated code.");
                }
                case "TryParse" when method.IsGenericMethod && IsText(model.GetTypeInfo(args[0]).Type) && (args.Count == 2 || args.Count == 3):
                {
                    var given = call.ArgumentList.Arguments;
                    if (given.Where((a, i) => a.NameColon != null && a.NameColon.Name.Identifier.ValueText != method.Parameters[i].Name).Any())
                        return Refused(call, $"Write `Enum.TryParse`'s arguments in order: `Enum.TryParse(text, ignoreCase, out var value)`.");
                    // C# with no number after `text` minds the case
                    return EnumParse(type, call) + "(" + Expression(given[0].Expression) + ", " + (given.Count == 3 ? Expression(given[1].Expression) : "false") + ", " + "out " + Expression(given.Last().Expression) + ")";
                }
                case "TryParse":
                    return Refused(call, $"Write the enum's own `TryParse`: `Enum.TryParse<{type.Name}>(text, out var value)`.");
                case "Parse":
                    return Refused(call, $"`Enum.Parse` throws where the text names none, and simulated code can't. Use `Enum.TryParse<{type.Name}>({(args.Count > 0 ? Short(args[0]) : "text")}, out var value)`.");
            }
            return Refused(call, $"`Enum.{method.Name}` has no simulated version. Use GetValues, GetNames, GetName, IsDefined or TryParse.");
        }

        // The enum's members as .NET gives them: by their numbers, a negative one after the others.
        static List<IFieldSymbol> EnumMembers(INamedTypeSymbol type) =>
            type.GetMembers().OfType<IFieldSymbol>().Where(f => f.HasConstantValue).OrderBy(f => unchecked((ulong)EnumNumber(f))).ToList();

        static long EnumNumber(IFieldSymbol member) => Convert.ToInt64(member.ConstantValue, CultureInfo.InvariantCulture);

        string EnumPrefix(INamedTypeSymbol type, SyntaxNode at) => TypeName(type, at).Replace(".", "_");

        string EnumHas(INamedTypeSymbol type, SyntaxNode at)
        {
            var numbers = EnumMembers(type).Select(EnumNumber).Distinct().OrderBy(n => n).ToList();
            // Runs of numbers, each one test
            var runs = new List<string>();
            for (int i = 0; i < numbers.Count;)
            {
                int end = i;
                while (end + 1 < numbers.Count && numbers[end + 1] == numbers[end] + 1)
                    end++;
                runs.Add(end == i ? "number == " + Number(numbers[i]) : "number >= " + Number(numbers[i]) + " && number <= " + Number(numbers[end]));
                i = end + 1;
            }
            string name = EnumPrefix(type, at) + "_IsDefined";
            return Use(name, "// .NET's Enum.IsDefined of a " + type.Name + "\nbool " + name + "(int number) { return " + (runs.Count == 0 ? "false" : string.Join(" || ", runs)) + "; }\n");

            string Number(long n) => n.ToString(CultureInfo.InvariantCulture);
        }

        string EnumHasName(INamedTypeSymbol type, SyntaxNode at)
        {
            string name = EnumPrefix(type, at) + "_HasName";
            return Use(name, "// .NET's Enum.IsDefined of a name of " + type.Name + "'s\nbool " + name + "(string name)\n{\n" +
                string.Concat(EnumMembers(type).Select(f => "    if (name == \"" + f.Name + "\") return true;\n")) + "    return false;\n}\n");
        }

        // The first name of the number, and nothing where it has none (C#'s null, which is "" of a text here)
        string EnumName(INamedTypeSymbol type, SyntaxNode at)
        {
            string name = EnumPrefix(type, at) + "_GetName", of = TypeName(type, at);
            return Use(name, "// .NET's Enum.GetName of a " + type.Name + "\nstring " + name + "(" + of + " value)\n{\n" +
                string.Concat(EnumMembers(type).GroupBy(EnumNumber).Select(g => "    if (value == " + of + "." + g.First().Name + ") return \"" + g.First().Name + "\";\n")) + "    return \"\";\n}\n");
        }

        // A number in the enum's range, or its names with commas between, each with spaces around it or not: .NET's rule
        // for every enum, [Flags] or not.
        string EnumParse(INamedTypeSymbol type, SyntaxNode at)
        {
            string name = EnumPrefix(type, at) + "_TryParse", of = TypeName(type, at);
            string range = type.EnumUnderlyingType?.SpecialType == SpecialType.System_Byte ? " && number >= 0 && number <= 255"
                : type.EnumUnderlyingType?.SpecialType == SpecialType.System_UInt16 ? " && number >= 0 && number <= 65535" : "";
            string names(string piece, string indent, Func<IFieldSymbol, string> written) => string.Concat(EnumMembers(type).Select((f, i) =>
                indent + (i > 0 ? "else " : "") + "if (" + piece + " == \"" + written(f) + "\") number |= " + EnumNumber(f).ToString(CultureInfo.InvariantCulture) + ";\n"));
            var members = EnumMembers(type);
            return Use(name,
                "// .NET's Enum.TryParse of a " + type.Name + ": a number, or names with commas between.\n" +
                "bool " + name + "(string text, bool ignoreCase, out " + of + " value)\n" +
                "{\n" +
                "    value = " + of + "(0);\n" +
                "    string trimmed = text.Trim();\n" +
                "    if (trimmed.length == 0) return false;\n" +
                "    mut int number = 0;\n" +
                "    char first = trimmed[0];\n" +
                "    if (first >= '0' && first <= '9' || first == '-' || first == '+')\n" +
                "    {\n" +
                "        if (!(" + NumberParse("int") + "(trimmed, out int parsed)" + range.Replace("number", "parsed") + ")) return false;\n" +
                "        value = " + of + "(parsed);\n" +
                "        return true;\n" +
                "    }\n" +
                "    foreach (var part in trimmed.Split(','))\n" +
                "    {\n" +
                "        string name = part.Trim();\n" +
                (members.Count == 0 ? "        return false;\n" :
                "        if (ignoreCase)\n" +
                "        {\n" +
                "            string lower = name.ToLower();\n" +
                names("lower", "            ", f => AsciiLower(f.Name)) +
                "            else return false;\n" +
                "        }\n" +
                names("name", "        ", f => f.Name).Insert(8, "else ") +
                "        else return false;\n") +
                "    }\n" +
                "    value = " + of + "(number);\n" +
                "    return true;\n" +
                "}\n");
        }

        // `int.TryParse(text, out n)` as .NET has it: spaces around the number and a `+` before it are allowed, which the
        // simulation's own, asked first, refuses.
        string NumberParse(string of)
        {
            string name = "DotNet" + char.ToUpperInvariant(of[0]) + of.Substring(1) + "TryParse";
            return Use(name,
                "// .NET's " + of + ".TryParse, which allows spaces around the number and a `+` before it.\n" +
                "bool " + name + "(string s, out " + of + " result)\n" +
                "{\n" +
                "    if (" + of + ".TryParse(s, out result)) return true;\n" +
                "    string text = s.Trim();\n" +
                "    if (text.length > 1 && text[0] == '+' && text[1] != '-') return " + of + ".TryParse(text.Substring(1), out result);\n" +
                "    return text.length != s.length && " + of + ".TryParse(text, out result);\n" +
                "}\n");
        }

        // As the simulation's `ToLower` has it: ASCII's letters
        static string AsciiLower(string text) => new string(text.Select(c => c >= 'A' && c <= 'Z' ? (char)(c + 32) : c).ToArray());
    }
}
