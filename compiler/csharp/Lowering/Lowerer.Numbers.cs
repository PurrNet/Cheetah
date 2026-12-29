// The numbers C# has and the simulation hasn't: an unsigned one, which a literal is by its size alone (`0xFFFFFFFF`,
// `3000000000`). What it is where it goes is Roslyn's to say: a long's or a float's value there is written as that,
// a sum that is known whole as its value, and one that stays unsigned is refused as a `uint` written out is (PCS0300).
// And the steps of what is a number only in C#: `phase++` of an enum, `letter += (char)2`.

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
            TypeRefused(info.Type, literal, value <= int.MaxValue ? $"Write it as an `int`: `{text}`."
                : value <= long.MaxValue ? $"Write it as a `long`: `{text}L`." : "Use a `long`, which goes up to 9223372036854775807.");
            return "0";
        }

        // `default(int)`: its zero, which says its type where nothing else does (`var x = default(int);`)
        string DefaultOf(DefaultExpressionSyntax e)
        {
            var type = model.GetTypeInfo(e.Type).Type;
            switch (type?.SpecialType)
            {
                case SpecialType.System_Int32: return "0";
                case SpecialType.System_Int64: return "0L";
                case SpecialType.System_Single: return "0.0";
                case SpecialType.System_Double: return "0.0d";
                case SpecialType.System_Boolean: return "false";
                case SpecialType.System_Byte: return "byte(0)";
                case SpecialType.System_Char: return "char(0)";
            }
            // (`default(Foo).Sum()`: nothing but the expression says the type of what the member is read from)
            ExpressionSyntax whole = e;
            while (whole.Parent is ParenthesizedExpressionSyntax around)
                whole = around;
            return ZeroOf(type, e) ?? (whole.Parent is MemberAccessExpressionSyntax read && read.Expression == whole && StartsInConstructor(type as INamedTypeSymbol) ? TypeName(type, e) + " { }" : "default");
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
