// Unity.Mathematics' vectors of bools (bool2, bool3, bool4). A comparison of two vectors gives one there, a part
// each (`a < b` is a bool3), and math.any, math.all and math.select take them. Purr has no vector of bools: two
// vectors compare whole (`a == b` is one bool, every part equal; `a != b`, any part different) and `<` of two vectors
// is an error. So each form is written as what Purr has:
//   - math.all(a == b) is `a == b` and math.any(a != b) is `a != b`: Purr's own compare, the same answer;
//   - math.any or math.all of one other comparison is a function written once, which compares part by part
//     (`UnityAllLessFloat3(a, b)`: `a.x < b.x && a.y < b.y && a.z < b.z`), its operands worked out once, as C#'s are;
//   - math.all(x & y) is all of x and all of y, math.any(x | y) any of either, math.any(!x) is not all of x, and
//     math.all(!x) not any;
//   - math.select(a, b, test) is `test ? b : a`, by a function where an arm is more than a value (C# works out both);
//   - everywhere else a vector of bools is a vector of ints, 1 for true and 0 for false: a comparison kept in a
//     local (`bool3 less = a < b;` is `int3 less = UnityMaskLessFloat3(a, b);`), `&`, `|`, `^` and `!` of them,
//     `new bool3(...)`, a part (`less.x` is `less.x != 0`), math.select part by part.
// A field of such a type is still refused (PCS0300, Lowerer.Types.cs): Unity saves three bools there, which the bake
// would have to read as an int3.

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // A field's type is being named: a vector of bools is refused there
        bool namingField;

        // How many parts one of Unity.Mathematics' vectors of bools has; 0 for any other type.
        static int MaskSize(ITypeSymbol type) =>
            type is INamedTypeSymbol named && IsMathematics(named) && (named.Name == "bool2" || named.Name == "bool3" || named.Name == "bool4") ? named.Name[4] - '0' : 0;

        static readonly string[] MaskParts = { "x", "y", "z", "w" };

        // The Purr type of a vector a comparison takes: its own, and intN for a vector of bools.
        static string ComparedType(ITypeSymbol type)
        {
            if (MaskSize(type) is int n && n > 0)
                return "int" + n;
            if (!(type is INamedTypeSymbol named) || !IsMathematics(named))
                return null;
            foreach (var of in new[] { "float", "int", "double" })
                if (named.Name.Length == of.Length + 1 && named.Name.StartsWith(of, StringComparison.Ordinal) && "234".IndexOf(named.Name[of.Length]) >= 0)
                    return named.Name;
            return null;
        }

        static string CompareName(SyntaxKind kind)
        {
            switch (kind)
            {
                case SyntaxKind.EqualsExpression: return "Equal";
                case SyntaxKind.NotEqualsExpression: return "NotEqual";
                case SyntaxKind.LessThanExpression: return "Less";
                case SyntaxKind.LessThanOrEqualExpression: return "LessOrEqual";
                case SyntaxKind.GreaterThanExpression: return "Greater";
                case SyntaxKind.GreaterThanOrEqualExpression: return "GreaterOrEqual";
            }
            return null;
        }

        static string Capital(string name) => char.ToUpperInvariant(name[0]) + name.Substring(1);

        // A comparison of two vectors, a part each (Unity.Mathematics' `a < b`): the vectors' Purr type, and each side
        // as one of that type (a number beside a vector is a vector of it).
        bool Compared(BinaryExpressionSyntax b, out string type, out string left, out string right)
        {
            type = left = right = null;
            if (CompareName(b.Kind()) == null || !(model.GetSymbolInfo(b).Symbol is IMethodSymbol op) || op.Parameters.Length != 2 || MaskSize(op.ReturnType) == 0)
                return false;
            type = ComparedType(op.Parameters[0].Type) ?? ComparedType(op.Parameters[1].Type);
            if (type == null)
                return false;
            left = ComparedSide(b.Left, op.Parameters[0].Type, type);
            right = ComparedSide(b.Right, op.Parameters[1].Type, type);
            return true;
        }

        string ComparedSide(ExpressionSyntax e, ITypeSymbol parameter, string type)
        {
            string text = Expression(e);
            if (ComparedType(parameter) != null)
                return text;
            return parameter.SpecialType == SpecialType.System_Boolean ? type + "(" + OneOrZero(e, text) + ")" : type + "(" + text + ")";
        }

        // A bool as a part of a vector of 1s and 0s.
        string OneOrZero(ExpressionSyntax e, string text) =>
            text == "true" ? "1" : text == "false" ? "0" : Operand(e, text) + " ? 1 : 0";

        // The function, written once, that compares two vectors part by part: `kind` is Mask for the vector of 1s and
        // 0s, All and Any for the one answer math.all and math.any give of it.
        string CompareFunction(string kind, SyntaxKind compare, string symbol, string type)
        {
            int n = type[type.Length - 1] - '0';
            string name = "Unity" + kind + CompareName(compare) + Capital(type);
            if (helpers.ContainsKey(name))
                return name;
            var parts = MaskParts.Take(n).Select(p => "a." + p + " " + symbol + " b." + p).ToList();
            if (kind == "Mask")
                return Use(name,
                    "// Unity.Mathematics' `a " + symbol + " b` of two " + type + "s, a part each: 1 where it holds, 0 where it doesn't.\n" +
                    "int" + n + " " + name + "(" + type + " a, " + type + " b)\n" +
                    "{\n" +
                    "    return int" + n + "(" + string.Join(", ", parts.Select(p => p + " ? 1 : 0")) + ");\n" +
                    "}\n");
            return Use(name,
                "// Unity.Mathematics' math." + kind.ToLowerInvariant() + "(a " + symbol + " b) of two " + type + "s: whether " + (kind == "All" ? "every" : "any") + " part does.\n" +
                "bool " + name + "(" + type + " a, " + type + " b)\n" +
                "{\n" +
                "    return " + string.Join(kind == "All" ? " && " : " || ", parts) + ";\n" +
                "}\n");
        }

        // `&`, `|` and `^` of two vectors of bools, as vectors of 1s and 0s.
        string JoinFunction(SyntaxKind join, string symbol, int n)
        {
            string name = "UnityMask" + (join == SyntaxKind.BitwiseAndExpression ? "And" : join == SyntaxKind.BitwiseOrExpression ? "Or" : "Xor") + n;
            if (helpers.ContainsKey(name))
                return name;
            return Use(name,
                "// Unity.Mathematics' `a " + symbol + " b` of two bool" + n + "s, each a vector of 1s and 0s.\n" +
                "int" + n + " " + name + "(int" + n + " a, int" + n + " b)\n" +
                "{\n" +
                "    return int" + n + "(" + string.Join(", ", MaskParts.Take(n).Select(p => "a." + p + " " + symbol + " b." + p)) + ");\n" +
                "}\n");
        }

        // An expression that is a vector of bools in C#, as the vector of 1s and 0s it is in Purr; null where it is
        // written as any expression is (a local, a parameter, what a method of the game's gives, `c ? x : y`).
        string Mask(ExpressionSyntax e)
        {
            int n = MaskSize(model.GetTypeInfo(e).Type);
            if (n == 0)
                return null;
            switch (e)
            {
                case BinaryExpressionSyntax b when Compared(b, out string type, out string left, out string right):
                    return CompareFunction("Mask", b.Kind(), b.OperatorToken.Text, type) + "(" + left + ", " + right + ")";
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.BitwiseAndExpression) || b.IsKind(SyntaxKind.BitwiseOrExpression) || b.IsKind(SyntaxKind.ExclusiveOrExpression):
                    return JoinFunction(b.Kind(), b.OperatorToken.Text, n) + "(" + Expression(b.Left) + ", " + Expression(b.Right) + ")";
                case PrefixUnaryExpressionSyntax u when u.IsKind(SyntaxKind.LogicalNotExpression):
                    return "(int" + n + "(1) - " + Operand(u.Operand, Expression(u.Operand)) + ")";
                case BaseObjectCreationExpressionSyntax creation:
                    return MaskMade(n, creation.ArgumentList?.Arguments ?? default);
                case InvocationExpressionSyntax call when model.GetSymbolInfo(call).Symbol is IMethodSymbol made && IsMathematics(made.ContainingType)
                    && made.ContainingType.Name == "math" && made.Name.StartsWith("bool", StringComparison.Ordinal):
                    return MaskMade(n, call.ArgumentList.Arguments);
            }
            return null;
        }

        // `new bool3(hit, false, near)`, and one made of a smaller one and a bool.
        string MaskMade(int n, SeparatedSyntaxList<ArgumentSyntax> args)
        {
            if (args.Count == 0)
                return "int" + n + "(0)";
            return "int" + n + "(" + string.Join(", ", args.Select(a => MaskSize(model.GetTypeInfo(a.Expression).Type) > 0
                ? Expression(a.Expression) : OneOrZero(a.Expression, Expression(a.Expression)))) + ")";
        }

        // A bool where C# takes a vector of bools (`bool3 all = hit;`, `mask & hit`): every part of it.
        string MaskOfBool(string text, ExpressionSyntax e, ITypeSymbol from, ITypeSymbol to)
        {
            int n = MaskSize(to);
            return n > 0 && from?.SpecialType == SpecialType.System_Boolean ? "int" + n + "(" + OneOrZero(e, text) + ")" : null;
        }

        // math.any, math.all and math.select; null for any other of math's.
        string MaskCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var args = call.ArgumentList.Arguments;
            if ((method.Name == "any" || method.Name == "all") && args.Count == 1)
                return MaskTest(args[0].Expression, method.Name == "all");
            if (method.Name == "select" && args.Count == 3)
                return MaskSelect(call, method);
            return null;
        }

        // math.all(x) or math.any(x): one bool.
        string MaskTest(ExpressionSyntax x, bool all)
        {
            var e = Strip(x);
            var type = model.GetTypeInfo(e).Type;
            int n = MaskSize(type);
            // Of a vector of numbers, Unity.Mathematics asks whether each part is other than zero
            if (n == 0 && ComparedType(type) is string numbers)
            {
                string zero = numbers + "(0)", value = Expression(e);
                return all ? CompareFunction("All", SyntaxKind.NotEqualsExpression, "!=", numbers) + "(" + value + ", " + zero + ")" : "(" + value + " != " + zero + ")";
            }
            switch (e)
            {
                case BinaryExpressionSyntax b when Compared(b, out string of, out string left, out string right):
                    // Purr's own compare of two vectors: every part equal, any part different
                    if (all && b.IsKind(SyntaxKind.EqualsExpression) || !all && b.IsKind(SyntaxKind.NotEqualsExpression))
                        return "(" + left + " " + b.OperatorToken.Text + " " + right + ")";
                    return CompareFunction(all ? "All" : "Any", b.Kind(), b.OperatorToken.Text, of) + "(" + left + ", " + right + ")";
                // Every part of both, any part of either: C# works out both sides, so only where the second does
                // nothing but give a value
                case BinaryExpressionSyntax b when (all ? b.IsKind(SyntaxKind.BitwiseAndExpression) : b.IsKind(SyntaxKind.BitwiseOrExpression))
                    && MaskSize(model.GetTypeInfo(b.Left).Type) == n && MaskSize(model.GetTypeInfo(b.Right).Type) == n && !RepeatsWork(b.Right):
                    return "(" + MaskTest(b.Left, all) + (all ? " && " : " || ") + MaskTest(b.Right, all) + ")";
                case PrefixUnaryExpressionSyntax u when u.IsKind(SyntaxKind.LogicalNotExpression):
                    return "!" + MaskTest(u.Operand, !all);
            }
            // A comparison, a join and a `!` are a call or in brackets already (Mask); `c ? x : y` is not
            string mask = e is BinaryExpressionSyntax || e is PrefixUnaryExpressionSyntax ? Expression(e) : Operand(e, Expression(e));
            return "(" + mask + (all ? " == int" + n + "(1))" : " != int" + n + "(0))");
        }

        // math.select(a, b, test): b where the test holds, a where it doesn't; part by part where the test is a
        // vector of bools.
        string MaskSelect(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var args = call.ArgumentList.Arguments;
            string type = TypeName(method.ReturnType, call);
            // A number where a vector is chosen from is a vector of it
            bool vector = ComparedType(method.ReturnType) != null;
            string Arm(ExpressionSyntax e) =>
                vector && ComparedType(model.GetTypeInfo(e).Type) == null ? type + "(" + Expression(e) + ")" : Expression(e);
            string a = Arm(args[0].Expression), b = Arm(args[1].Expression), test = Expression(args[2].Expression);
            int n = MaskSize(method.Parameters[2].Type);
            if (n == 0)
            {
                // C# works out both arms: where one is more than a value, a function takes them
                if (!RepeatsWork(args[0].Expression) && !RepeatsWork(args[1].Expression))
                    return "(" + Operand(args[2].Expression, test) + " ? " + b + " : " + a + ")";
                string pick = "UnitySelect" + Capital(type);
                if (!helpers.ContainsKey(pick))
                    Use(pick,
                        "// Unity.Mathematics' math.select: b where the test holds, a where it doesn't.\n" +
                        type + " " + pick + "(" + type + " a, " + type + " b, bool test)\n" +
                        "{\n" +
                        "    return test ? b : a;\n" +
                        "}\n");
                return pick + "(" + a + ", " + b + ", " + test + ")";
            }
            string name = "UnitySelectParts" + Capital(type);
            if (!helpers.ContainsKey(name))
                Use(name,
                    "// Unity.Mathematics' math.select by a vector of bools: each part b's where the test's is 1, a's where it is 0.\n" +
                    type + " " + name + "(" + type + " a, " + type + " b, int" + n + " test)\n" +
                    "{\n" +
                    "    return " + type + "(" + string.Join(", ", MaskParts.Take(n).Select(p => "test." + p + " != 0 ? b." + p + " : a." + p)) + ");\n" +
                    "}\n");
            return name + "(" + a + ", " + b + ", " + test + ")";
        }

        // A part of a vector of bools: `mask.x` is a bool in C#, and the part of a vector of 1s and 0s here.
        string MaskPart(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            if (MaskSize(symbol.ContainingType) == 0 || symbol.IsStatic)
                return null;
            string part = Operand(m.Expression, Expression(m.Expression)) + "." + symbol.Name;
            return symbol.Name.Length == 1 ? "(" + part + " != 0)" : part;
        }

        // `mask &= other;` of two vectors of bools: Purr's ints have `&`, `|` and `^`, its vectors of ints don't, so it
        // is `mask = UnityMaskAnd3(mask, other);`. Null for any other assignment, and where naming what is assigned
        // twice would do something twice.
        string MaskJoined(AssignmentExpressionSyntax a)
        {
            SyntaxKind join = a.IsKind(SyntaxKind.AndAssignmentExpression) ? SyntaxKind.BitwiseAndExpression
                : a.IsKind(SyntaxKind.OrAssignmentExpression) ? SyntaxKind.BitwiseOrExpression
                : a.IsKind(SyntaxKind.ExclusiveOrAssignmentExpression) ? SyntaxKind.ExclusiveOrExpression : SyntaxKind.None;
            int n = MaskSize(model.GetTypeInfo(a.Left).Type);
            if (join == SyntaxKind.None || n == 0 || RepeatsWork(a.Left))
                return null;
            string target = Expression(a.Left);
            return target + " = " + JoinFunction(join, a.OperatorToken.Text.Substring(0, 1), n) + "(" + target + ", " + Expression(a.Right) + ")";
        }

        // `area.position = corner;`, `Area.Size += step;`: a Rect's numbers are its x, y, width and height, so a part of it that
        // is two of them is written by a function. Null for any other assignment
        string RectPartSet(AssignmentExpressionSyntax a)
        {
            if (!(Strip(a.Left) is MemberAccessExpressionSyntax part) || !(model.GetTypeInfo(part.Expression).Type is INamedTypeSymbol type)
                || !(IsUnity(type) && type.Name == "Rect" || IsGodot(type) && type.Name == "Rect2"))
                return null;
            string name = part.Name.Identifier.ValueText.ToLowerInvariant(), set = name switch
            {
                "position" => "rect.x = to.x; rect.y = to.y;",
                "size" => "rect.width = to.x; rect.height = to.y;",
                "center" => "rect.x = to.x - rect.width * 0.5; rect.y = to.y - rect.height * 0.5;",
                "end" => "rect.width = to.x - rect.x; rect.height = to.y - rect.y;",
                _ => null,
            };
            if (set == null)
                return null;
            if (!AsStatement(a))
                return Refused(a, $"Set `{part}` on its own line, then read it.");
            bool whole = a.IsKind(SyntaxKind.SimpleAssignmentExpression);
            if (!whole && !Calm(part.Expression))
                return RefuseAt(part.Expression, "PCS0551", $"Store `{Short(part.Expression)}` in a local before changing its `{part.Name}`.");
            // An array's element is put back whole, so it's written twice, and read before the value is worked out
            bool element = part.Expression.DescendantNodesAndSelf().Any(at => at is ElementAccessExpressionSyntax);
            if (element && !Calm(part.Expression))
                return RefuseAt(part.Expression, "PCS0551", $"Store `{Short(part.Expression)}` in a local before changing its `{part.Name}`.");
            if (element && !Calm(a.Right))
                return RefuseAt(a.Right, "PCS0551", $"Store `{Short(a.Right)}` in a local before setting `{Short(part)}` to it.");
            string rect = Expression(part.Expression), to = Expression(a.Right);
            if (!whole)
                to = Expression(part) + " " + a.OperatorToken.Text.TrimEnd('=') + " " + Operand(a.Right, to);
            if (element)
            {
                string with = "RectWith" + Capitalize(name);
                return rect + " = " + Use(with, $"Rect {with}(Rect was, float2 to) {{ mut var rect = was; {set} return rect; }}\n") + "(" + rect + ", " + to + ")";
            }
            string helper = "RectSet" + Capitalize(name);
            return Use(helper, $"void {helper}(mut Rect rect, float2 to) {{ {set} }}\n") + "(" + rect + ", " + to + ")";
        }

        // `mask.x = hit;`: a part set, 1 or 0. `&=`, `|=` and `^=` of a part are the ints'.
        string MaskPartSet(AssignmentExpressionSyntax a)
        {
            if (!(Strip(a.Left) is MemberAccessExpressionSyntax part) || MaskSize(model.GetTypeInfo(part.Expression).Type) == 0
                || model.GetTypeInfo(part).Type?.SpecialType != SpecialType.System_Boolean)
                return null;
            string target = Operand(part.Expression, Expression(part.Expression)) + "." + part.Name.Identifier.ValueText;
            return target + " " + a.OperatorToken.Text + " (" + Operand(a.Right, Expression(a.Right)) + " ? 1 : 0)";
        }
    }
}
