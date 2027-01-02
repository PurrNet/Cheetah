// The numbers C# has and the simulation hasn't: an unsigned one, which a literal is by its size alone (`0xFFFFFFFF`,
// `3000000000`). What it is where it goes is Roslyn's to say: a long's or a float's value there is written as that,
// a sum that is known whole as its value, and one that stays unsigned is refused as a `uint` written out is (PCS0300).
// And the steps of what is a number only in C#: `phase++` of an enum, `letter += (char)2`.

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
        static bool IsUnsigned(ITypeSymbol type) => type?.SpecialType is SpecialType.System_UInt32 or SpecialType.System_UInt64;

        // `unchecked((int)0xFFFFFFFF)`, `2 * 3000000000`: a value known when the game is compiled, worked out of numbers
        // the simulation hasn't. Null for any other.
        string KnownOfUnsigned(ExpressionSyntax e, TypeInfo info)
        {
            if (e is LiteralExpressionSyntax || e is ParenthesizedExpressionSyntax || !(info.Type is ITypeSymbol type) || IsUnsigned(type) || type.TypeKind == TypeKind.Enum)
                return null;
            if (!e.DescendantNodes().OfType<LiteralExpressionSyntax>().Any(l => l.IsKind(SyntaxKind.NumericLiteralExpression) && l.Token.Value is uint or ulong))
                return null;
            if (!(model.GetConstantValue(e) is { HasValue: true, Value: object known }))
                return null;
            return known switch
            {
                int i => WholeNumber(i),
                long l => LongNumber(l),
                float f => Fractional(Number(f, true)),
                double d => Fractional(Number(d, false)) + "d",
                _ => null,
            };
        }

        // A long in the int range says so, as C#'s `5L` does; past it, Purr's literal is a long by itself
        static string LongNumber(long value) => WholeNumber(value) + (value >= int.MinValue && value <= int.MaxValue ? "L" : "");

        // A literal C# reads as unsigned, as the type its place takes it as
        string UnsignedLiteral(LiteralExpressionSyntax literal, ulong value)
        {
            var info = model.GetTypeInfo(literal);
            string text = literal.Token.Text.TrimEnd('u', 'U', 'l', 'L');
            switch (info.ConvertedType?.SpecialType)
            {
                case SpecialType.System_Int64:
                    return text + "L";
                case SpecialType.System_Single:
                    return Fractional(Number((float)value, true));
                case SpecialType.System_Double:
                    return Fractional(Number(value, false)) + "d";
            }
            // The bits of Godot's layers, which are an int's (GodotOwnProperty), and what goes with a hash, a long's (Lowerer.Hashes.cs)
            foreach (var around in literal.Ancestors().OfType<ExpressionSyntax>().TakeWhile(a => a is not InvocationExpressionSyntax && a is not AnonymousFunctionExpressionSyntax))
            {
                if (IsGodotHost && around.DescendantNodesAndSelf().OfType<ExpressionSyntax>().Any(IsGodotLayerBits))
                    return text;
                if (around is BinaryExpressionSyntax && around.DescendantNodes().OfType<ExpressionSyntax>().Any(IsMathHash))
                    return text;
            }
            if (IsGodotHost && literal.Ancestors().OfType<ArgumentSyntax>().FirstOrDefault()?.Parent?.Parent is ExpressionSyntax call && IsGodot(model.GetSymbolInfo(call).Symbol?.ContainingType))
                return text;
            // (a `1UL` is a long's however small: `1 << 40` is an int's 256)
            TypeRefused(info.Type, literal, value <= int.MaxValue && info.Type.SpecialType != SpecialType.System_UInt64 ? $"Write it as an `int`: `{text}`."
                : value <= long.MaxValue ? $"Write it as a `long`: `{text}L`." : "Use a `long`, which goes up to 9223372036854775807.");
            return "0";
        }

        // `default(int)`: its zero, which says its type where nothing else does (`var x = default(int);`)
        string DefaultOf(DefaultExpressionSyntax e)
        {
            var type = model.GetTypeInfo(e.Type).Type;
            if (ZeroNumber(type) is string number)
                return number;
            // (`test ? n : default` is 0 where an `int?` goes, in C# as in Purr, and `test ? n : default(int?)` is none)
            if (IsNullable(type))
                return "null";
            // (`default(Foo).Sum()`, `a + default(Foo)`, `-default(Foo)`: nothing but the expression says the type of what the member is read from, or added)
            ExpressionSyntax whole = e;
            while (whole.Parent is ParenthesizedExpressionSyntax around)
                whole = around;
            bool says = whole.Parent is MemberAccessExpressionSyntax read ? read.Expression == whole
                : whole.Parent is PrefixUnaryExpressionSyntax || whole.Parent is BinaryExpressionSyntax sum && !sum.IsKind(SyntaxKind.EqualsExpression) && !sum.IsKind(SyntaxKind.NotEqualsExpression) && !sum.IsKind(SyntaxKind.CoalesceExpression);
            return ZeroOf(type, e) ?? (says && StartsInConstructor(type as INamedTypeSymbol) ? TypeName(type, e) + " { }" : "default");
        }

        static string ZeroNumber(ITypeSymbol type) => type?.SpecialType switch
        {
            SpecialType.System_Int32 => "0",
            SpecialType.System_Int64 => "0L",
            SpecialType.System_Single => "0.0",
            SpecialType.System_Double => "0.0d",
            SpecialType.System_Boolean => "false",
            SpecialType.System_Byte => "byte(0)",
            SpecialType.System_Char => "char(0)",
            _ => null,
        };

        // How many numbers each type of several is made of, by the name Purr makes one with
        static readonly Dictionary<string, int> NumbersOf = new Dictionary<string, int>
        {
            ["float2"] = 2, ["float3"] = 3, ["float4"] = 4, ["int2"] = 2, ["int3"] = 3, ["int4"] = 4, ["double2"] = 2, ["double3"] = 3, ["double4"] = 4,
            ["quaternion"] = 4, ["Color"] = 4, ["Rect"] = 4, ["float2x2"] = 4, ["float3x3"] = 9, ["float4x4"] = 16, ["double2x2"] = 4, ["double3x3"] = 9, ["double4x4"] = 16,
        };

        // `new Vector3()`, `new int()`: zeros, with their type, which a `default` in the middle of a sum has none of
        // (`new Vector3() + step`). Null for any other type: a struct of the game's is made by its fields.
        string MadeOfNothing(INamedTypeSymbol type, SyntaxNode at)
        {
            if (ZeroNumber(type) is string number)
                return number;
            if (IsRigidbodyType2D(type))
                return NoType2D;
            if (type.TypeKind == TypeKind.Enum)
                return TypeName(type, at) + "(0)";
            // (Godot's quaternion is written as no turn: GodotCreation)
            string name = IsMathematics(type) ? type.Name : null;
            if (IsUnity(type) && UnityTypes.TryGetValue(type.Name, out var unity) || IsGodot(type) && type.Name != "Quaternion" && GodotValueTypes.TryGetValue(type.Name, out unity))
                name = unity;
            return name != null && NumbersOf.TryGetValue(name, out int count) ? name + "(" + string.Join(", ", Enumerable.Repeat("0", count)) + ")" : null;
        }

        // The `default` that a constructor is handed, with its type: `at.x` and `"Costs " + price` say none
        string TypedDefault(ITypeSymbol type, SyntaxNode at) =>
            type.SpecialType == SpecialType.System_String ? "\"\"" : !(type is INamedTypeSymbol { IsGenericType: false } named) ? "default"
            : MadeOfNothing(named, at) ?? ZeroOf(named, at) ?? (StartsInConstructor(named) ? TypeName(named, at) + " { }" : IsGodot(named) && named.Name == "Quaternion" ? "quaternion(0, 0, 0, 0)" : "default");

        // The line that keeps `e`, written as `text`, in `name`. A `default` says its type, which no var can take from it
        string KeptIn(string name, ExpressionSyntax e, string text) =>
            (text == "default" && (model.GetTypeInfo(e).Type ?? model.GetTypeInfo(e).ConvertedType) is ITypeSymbol type ? TypeName(type, e) : "var") + " " + name + " = " + text + ";";

        // Whether a name is part of a longer expression, and not all that a field is set to or a method is handed
        static bool StandsInMore(ExpressionSyntax name)
        {
            var around = name.Parent;
            while (around is ParenthesizedExpressionSyntax)
                around = around.Parent;
            return around is ExpressionSyntax && !(around is AssignmentExpressionSyntax) && !(around is InitializerExpressionSyntax);
        }

        // `phase++`, `phase += 2` of an enum, and any sum a char is given: Purr's only takes an int's, so it is the int it is
        // worked out as, made one again. Null for any other step.
        string StepOf(ExpressionSyntax step)
        {
            var (place, op, by) = step switch
            {
                AssignmentExpressionSyntax a when !a.IsKind(SyntaxKind.SimpleAssignmentExpression) && !a.IsKind(SyntaxKind.CoalesceAssignmentExpression) => (a.Left, a.OperatorToken.Text.TrimEnd('='), a.Right),
                PrefixUnaryExpressionSyntax u when u.IsKind(SyntaxKind.PreIncrementExpression) || u.IsKind(SyntaxKind.PreDecrementExpression) => (u.Operand, u.OperatorToken.Text.Substring(1), null),
                PostfixUnaryExpressionSyntax u when u.IsKind(SyntaxKind.PostIncrementExpression) || u.IsKind(SyntaxKind.PostDecrementExpression) => (u.Operand, u.OperatorToken.Text.Substring(1), null),
                _ => default((ExpressionSyntax, string, ExpressionSyntax)),
            };
            if (place == null)
                return null;
            var type = model.GetTypeInfo(place).Type;
            bool letter = type?.SpecialType == SpecialType.System_Char, member = type?.TypeKind == TypeKind.Enum && (IsGameEnum((INamedTypeSymbol)type) || IsGenerated(type));
            if (!letter && !(member && op is "+" or "-"))
                return null;
            string way = $"{place} = ({type.Name.Replace("Char", "char")})({(letter ? "" : "(int)")}{place} {op} {(by == null ? "1" : by.ToString())})";
            if (!(step.Parent is ExpressionStatementSyntax || step.Parent is ForStatementSyntax))
                return RefuseAt(step, "PCS0133", $"`{step}` can't be used as a value in simulated code. Put it on its own line, as `{way};`, then use `{place}`.");
            if (!Calm(place))
                return RefuseAt(step, "PCS0133", $"`{place}` would be found twice here. Store its index in a local on the line before.");
            string on = Expression(place), given = by == null ? "1" : Expression(by);
            if (by != null && Loosest(given) <= Binds.Product)
                given = "(" + given + ")";
            if (by != null && model.GetTypeInfo(by).Type?.SpecialType is SpecialType.System_Int64 or SpecialType.System_Single or SpecialType.System_Double)
                given = "int(" + given + ")";
            string sum = (letter ? on : "int(" + on + ")") + " " + op + " " + given;
            return on + " = " + (letter ? "char((" + sum + ") & 65535)" : TypeName(type, step) + "(" + sum + ")");
        }
    }
}
