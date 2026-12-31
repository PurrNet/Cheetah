// An enum whose value is several of its members at once: C#'s [Flags], and any enum of the game's that its code
// works on with `|`, `&`, `^`, `~` or `HasFlag`, marked or not (C# takes the operators on every enum). It is Purr's
// `flags enum`, each member written with the number C# gives it: Purr numbers a member with no value as the next free
// bit, C# as one more than the member before. The operators are written as they are; `a.HasFlag(b)` is `a.Has(b)`;
// C#'s 0 where an enum goes is `default` beside `==` and `!=` and the enum's `Sides(0)` anywhere else (Purr's
// `default` is only compared); `(Sides)n` is `Sides(n)`, through `int(...)` from what isn't an int or a byte.
//
// Not C#'s in one way: a flags value in Purr holds the bits its members have and no other. `~a` is the other
// members, where C#'s has every other bit of the number too, and `(Sides)n` drops what no member names. `a & ~b`,
// the form `~` is written in, is the same either way; a cast of a constant with a bit no member has is refused
// (PCS0153), every bit together aside (`(Sides)(-1)`, `(Sides)~0`: every member).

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
        // The game's enums with no [Flags] that its code works on as flags, each with the first place that does. Looked
        // for once, when the first enum without the mark is declared: every file of the game is gone through, since
        // an enum is declared when the first code that names it is reached, and code reached later may join it.
        Dictionary<INamedTypeSymbol, SyntaxNode> joined;

        static bool MarkedFlags(INamedTypeSymbol type) =>
            type.GetAttributes().Any(a => a.AttributeClass?.Name == "FlagsAttribute" && a.AttributeClass.ContainingNamespace?.ToDisplayString() == "System");

        // An enum the game's C# declares
        static bool IsGameEnum(ITypeSymbol type) =>
            type is INamedTypeSymbol named && named.TypeKind == TypeKind.Enum && named.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(named);

        // An enum that is a `flags enum` in Purr: the game's with [Flags] or joined by its code, and one the game's
        // own Purr declares so (whose generated C# is marked)
        bool IsFlags(ITypeSymbol type) =>
            type is INamedTypeSymbol named && named.TypeKind == TypeKind.Enum
            && (IsGameEnum(named) ? MarkedFlags(named) || Joined().ContainsKey(named) : IsGenerated(named) && MarkedFlags(named));

        // An enum whose bit operators are written as they are: one the game's C# declares, which is declared `flags`
        // by being used so, and one the game's own Purr declares, of which purrc says what it has to (in the words
        // of the file that declares it)
        static bool TakesBits(INamedTypeSymbol type) => IsGameEnum(type) || IsGenerated(type) || IsRigidbodyConstraints2D(type) || IsRigidbodyConstraints(type) || IsCollisionFlags(type) || IsTileNumber(type);

        Dictionary<INamedTypeSymbol, SyntaxNode> Joined()
        {
            if (joined != null)
                return joined;
            joined = new Dictionary<INamedTypeSymbol, SyntaxNode>(SymbolEqualityComparer.Default);
            foreach (var tree in GameTrees())
            {
                foreach (var node in tree.AllOf<BinaryExpressionSyntax, AssignmentExpressionSyntax, PrefixUnaryExpressionSyntax, InvocationExpressionSyntax>())
                {
                    ExpressionSyntax of;
                    switch (node)
                    {
                        case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.BitwiseAndExpression) || b.IsKind(SyntaxKind.BitwiseOrExpression) || b.IsKind(SyntaxKind.ExclusiveOrExpression):
                            of = b;
                            break;
                        case AssignmentExpressionSyntax a when a.IsKind(SyntaxKind.AndAssignmentExpression) || a.IsKind(SyntaxKind.OrAssignmentExpression) || a.IsKind(SyntaxKind.ExclusiveOrAssignmentExpression):
                            of = a.Left;
                            break;
                        case PrefixUnaryExpressionSyntax u when u.IsKind(SyntaxKind.BitwiseNotExpression):
                            of = u;
                            break;
                        case InvocationExpressionSyntax call when call.Expression is MemberAccessExpressionSyntax has && has.Name.Identifier.ValueText == "HasFlag":
                            of = has.Expression;
                            break;
                        default:
                            continue;
                    }
                    if (ModelOf(tree).GetTypeInfo(of).Type is INamedTypeSymbol type && IsGameEnum(type) && !MarkedFlags(type) && !joined.ContainsKey(type))
                        joined[type] = node;
                }
            }
            return joined;
        }

        static long NumberOf(object constant) =>
            constant is ulong big ? unchecked((long)big) : Convert.ToInt64(constant, CultureInfo.InvariantCulture);

        static IEnumerable<IFieldSymbol> MembersOf(INamedTypeSymbol type) => type.GetMembers().OfType<IFieldSymbol>().Where(f => f.HasConstantValue);

        // Every bit a member has
        static long UnionOf(INamedTypeSymbol flags) => MembersOf(flags).Aggregate(0L, (bits, f) => bits | NumberOf(f.ConstantValue));

        static bool OneBit(long value) => value > 0 && (value & (value - 1)) == 0;

        // What an enum stored as an sbyte, a short, a uint, a long or a ulong is told (PCS0023): Purr stores one as an
        // int, a byte or a ushort.
        static string StoredRefused(INamedTypeSymbol symbol, bool flags)
        {
            string stored = symbol.EnumUnderlyingType?.ToDisplayString() ?? "number";
            string said = $"`{symbol.Name}` can't be stored as a `{stored}` in simulated code. ";
            IFieldSymbol past = null;
            foreach (var member in MembersOf(symbol))
            {
                bool fits = member.ConstantValue is ulong big ? big <= int.MaxValue : NumberOf(member.ConstantValue) >= int.MinValue && NumberOf(member.ConstantValue) <= int.MaxValue;
                if (!fits && past == null)
                    past = member;
            }
            if (past == null)
                return said + $"Its members fit an `int`, so use `enum {symbol.Name} : int`.";
            string number = Convert.ToString(past.ConstantValue, CultureInfo.InvariantCulture);
            return said + (flags
                ? $"`{past.Name}` ({number}) doesn't fit an `int`, which holds 31 flags. Move the extra flags to a second enum."
                : $"`{past.Name}` ({number}) doesn't fit an `int`. Use smaller values and `enum {symbol.Name} : int`.");
        }

        // A flags enum's member, as its number. A negative one (C#'s `All = -1`, `= ~0`) has the sign's bit, which
        // Purr's flags have not: purrc says so of the Purr, and the C# is told first what to write.
        string FlagsMember(EnumMemberDeclarationSyntax member, INamedTypeSymbol flags)
        {
            if (!(model.GetDeclaredSymbol(member) is IFieldSymbol declared) || !declared.HasConstantValue)
                return "0";
            long number = NumberOf(declared.ConstantValue);
            if (number < 0 && !(declared.ConstantValue is ulong))
            {
                var bits = MembersOf(flags).Where(f => OneBit(NumberOf(f.ConstantValue))).Select(f => f.Name).ToList();
                string every = bits.Count > 0 ? $"`{declared.Name} = {string.Join(" | ", bits)}`" : "the members joined with `|`";
                // The sign's bit alone (`1 << 31`) is a flag too many; anything else negative is every flag
                Report(member.Identifier, "PCS0152", number == int.MinValue
                    ? $"`{declared.Name}` uses bit 32, and an enum can only have 31 flags in simulated code. Move it to a second enum."
                    : $"`{declared.Name}` is negative ({number.ToString(CultureInfo.InvariantCulture)}), which isn't supported for flags in simulated code. For every flag, write {every}.");
                return "0";
            }
            return number.ToString(CultureInfo.InvariantCulture);
        }

        // What is said where a flags enum is declared: that it has no [Flags] and is worked on as one (PCS0913), and
        // that a member with no value is numbered by C# into other members' bits (PCS0914). Both are hints: the enum
        // is declared with C#'s numbers either way.
        void FlagsDeclared(EnumDeclarationSyntax syntax, INamedTypeSymbol flags)
        {
            if (!MarkedFlags(flags) && Joined().TryGetValue(flags, out var at))
            {
                string what = at switch
                {
                    BinaryExpressionSyntax b => b.OperatorToken.Text,
                    AssignmentExpressionSyntax a => a.OperatorToken.Text,
                    PrefixUnaryExpressionSyntax _ => "~",
                    _ => "HasFlag",
                };
                var span = at.GetLocation().GetLineSpan();
                Report(syntax.Identifier, "PCS0913", $"`{flags.Name}` is used as flags ({System.IO.Path.GetFileName(span.Path)} line {span.StartLinePosition.Line + 1}: `{what}`) but has no [Flags]. Add it: `[System.Flags] enum {flags.Name}`.");
            }
            IFieldSymbol before = null;
            foreach (var member in syntax.Members)
            {
                if (!(model.GetDeclaredSymbol(member) is IFieldSymbol declared) || !declared.HasConstantValue)
                    continue;
                long number = NumberOf(declared.ConstantValue);
                if (member.EqualsValue == null && number > 0 && !OneBit(number))
                {
                    var parts = new List<string>();
                    for (long bit = 1; bit <= number; bit <<= 1)
                        if ((number & bit) != 0)
                            parts.Add(MembersOf(flags).FirstOrDefault(f => NumberOf(f.ConstantValue) == bit)?.Name);
                    string made = parts.All(p => p != null) ? $"`{string.Join(" | ", parts)}` together" : "more than one bit";
                    Report(member.Identifier, "PCS0914", $"`{declared.Name}` has no value, so C# gives it {number.ToString(CultureInfo.InvariantCulture)}, which is {made} and not its own flag. Give each member its own bit: `{Numbered(syntax)}`.");
                    break;
                }
                before = declared;
            }
        }

        // The enum's members each with a bit of its own, for PCS0914: a written value stays, a member with none takes
        // the next bit above every one before it, and a first member named None is 0.
        string Numbered(EnumDeclarationSyntax syntax)
        {
            var said = new List<string>();
            long bits = 0;
            foreach (var member in syntax.Members)
            {
                if (said.Count == 8)
                {
                    said.Add("...");
                    break;
                }
                string name = member.Identifier.ValueText;
                if (member.EqualsValue != null)
                {
                    said.Add(name + " = " + member.EqualsValue.Value);
                    if (model.GetDeclaredSymbol(member) is IFieldSymbol declared && declared.HasConstantValue)
                        bits |= NumberOf(declared.ConstantValue);
                    continue;
                }
                if (said.Count == 0 && string.Equals(name, "None", StringComparison.OrdinalIgnoreCase))
                {
                    said.Add(name + " = 0");
                    continue;
                }
                long next = 1;
                while (next <= bits)
                    next <<= 1;
                bits |= next;
                said.Add(name + " = " + next.ToString(CultureInfo.InvariantCulture));
            }
            return string.Join(", ", said);
        }

        // C#'s 0 where an enum goes (`sides == 0`, `Sides none = 0;`, `Take(0)`) is the enum's value with no member:
        // `default` beside `==` and `!=`, where Purr takes the other side's type for it, and `Sides(0)` anywhere else
        // (Purr's `default` is only compared with an operator, and `var none = ...` has no type to give it).
        string ZeroOfEnum(ExpressionSyntax e, TypeInfo info)
        {
            if (!(info.ConvertedType is INamedTypeSymbol to) || to.TypeKind != TypeKind.Enum || info.Type == null || info.Type.TypeKind == TypeKind.Enum
                || !(IsGameEnum(to) || IsGenerated(to)) || !model.GetConstantValue(e).HasValue)
                return null;
            SyntaxNode parent = e.Parent;
            while (parent is ParenthesizedExpressionSyntax)
                parent = parent.Parent;
            if (parent is BinaryExpressionSyntax b && (b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression)))
                return "default";
            Reach(to);
            return Reference(to) + "(0)";
        }

        // `value.HasFlag(members)`: Purr's `value.Has(members)`, every one of them.
        string FlagsHas(InvocationExpressionSyntax call, MemberAccessExpressionSyntax has, INamedTypeSymbol flags)
        {
            var asked = call.ArgumentList.Arguments.Count == 1 ? call.ArgumentList.Arguments[0].Expression : null;
            if (asked == null || !Same(model.GetTypeInfo(asked).Type, flags))
            {
                string member = flags.Name + "." + (MembersOf(flags).FirstOrDefault(f => NumberOf(f.ConstantValue) != 0)?.Name ?? "Member");
                return RefuseAt(call, "PCS0151", $"`HasFlag` on a `{flags.Name}` needs a `{flags.Name}` value: `value.HasFlag({member})`.");
            }
            if (IsTileNumber(flags)) // (a number: Unity.Tilemaps)
                return "((" + Expression(has.Expression) + " & " + OperandText(Expression(asked)) + ") == " + OperandText(Expression(asked)) + ")";
            return Expression(has.Expression) + ".Has(" + Expression(asked) + ")";
        }

        // A bit operator on an enum that isn't the game's own: its values are not the simulation's to keep.
        string FlagsRefused(SyntaxNode at, string what, INamedTypeSymbol flags) =>
            RefuseAt(at, "PCS0151", $"`{what}` can't be used on `{flags.Name}`, because it isn't one of your enums. Declare your own enum with the members you need, and convert to it in plain C#.");

        // A cast to or from an enum that Purr writes another way than `Type(value)`, or null. `Sides(n)` takes an int
        // or a byte, and anything else through `int(...)`; an enum's number is `int(...)`, `long(...)` or
        // `byte(...)`, and any other number of it through `int(...)`. A constant with a bit no member has is refused
        // where the enum is flags: C# keeps the bit and Purr drops it.
        string EnumCast(CastExpressionSyntax cast, ITypeSymbol from, ITypeSymbol to, string held)
        {
            if (from == null)
                return null;
            if (to is INamedTypeSymbol made && made.TypeKind == TypeKind.Enum && (IsGameEnum(made) || IsGenerated(made)))
            {
                if (IsFlags(made) && model.GetConstantValue(cast.Expression) is var constant && constant.HasValue && constant.Value != null && from.TypeKind != TypeKind.Enum
                    && IsWholeNumber(from))
                {
                    long number = NumberOf(constant.Value), union = UnionOf(made);
                    long every = made.EnumUnderlyingType?.SpecialType == SpecialType.System_Byte ? 0xFF : made.EnumUnderlyingType?.SpecialType == SpecialType.System_UInt16 ? 0xFFFF : -1;
                    long stray = number & ~union;
                    if (stray != 0 && number != every)
                    {
                        long lowest = stray & -stray;
                        return RefuseAt(cast, "PCS0153", $"`{cast}` has a bit ({lowest.ToString(CultureInfo.InvariantCulture)}) that no member of `{made.Name}` has, so it would be lost. Add a member (`{Spare(made)} = {lowest.ToString(CultureInfo.InvariantCulture)}`), or store the number in an `int`.");
                    }
                }
                if (from.SpecialType != SpecialType.System_Int32 && from.SpecialType != SpecialType.System_Byte)
                    return TypeName(to, cast) + "(int(" + held + "))";
                return null;
            }
            if (from.TypeKind == TypeKind.Enum && (IsGameEnum(from) || IsGenerated(from)) && to.TypeKind != TypeKind.Enum
                && to.SpecialType != SpecialType.System_Int32 && to.SpecialType != SpecialType.System_Int64 && to.SpecialType != SpecialType.System_Byte
                && IsNumber(to))
                return TypeName(to, cast) + "(int(" + held + "))";
            return null;
        }

        static bool IsWholeNumber(ITypeSymbol type)
        {
            switch (type.SpecialType)
            {
                case SpecialType.System_SByte:
                case SpecialType.System_Byte:
                case SpecialType.System_Int16:
                case SpecialType.System_UInt16:
                case SpecialType.System_Int32:
                case SpecialType.System_UInt32:
                case SpecialType.System_Int64:
                case SpecialType.System_UInt64:
                    return true;
            }
            return false;
        }

        static bool IsNumber(ITypeSymbol type) =>
            IsWholeNumber(type) || type.SpecialType == SpecialType.System_Single || type.SpecialType == SpecialType.System_Double;

        // A name for a member the enum hasn't, for PCS0153's advice
        static string Spare(INamedTypeSymbol flags)
        {
            foreach (var name in new[] { "Other", "Extra", "Spare" })
                if (!flags.GetMembers(name).Any())
                    return name;
            return "Another";
        }
    }
}
