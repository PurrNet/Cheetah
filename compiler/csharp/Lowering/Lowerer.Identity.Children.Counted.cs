// A loop that asks for each child by its number, `for (int i = 0; i < transform.childCount; i++)` over
// `transform.GetChild(i)`: written as it stands each turn counts the children and walks to the one asked for, the
// children squared in all. The links change only as the tick ends, so a loop that doesn't wait follows them from one
// child to the next, as the `foreach` does (Identity.Children), and gives the same children for the same numbers.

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
        // The `GetChild(i)` calls such a loop follows, and the local that holds the child each gives
        readonly Dictionary<InvocationExpressionSyntax, string> followed = new Dictionary<InvocationExpressionSyntax, string>();

        // Where the count is the children's own, the children are the loop, and `i` is counted beside them where the
        // body reads it for anything else:
        //     { mut int i = -1; for (var child = world.FirstChild(e); child != default; child = world.NextSibling(child)) { i++; ... } }
        // Under any other test (`i < points.Length`) the loop stays, and follows the children as it turns:
        //     { mut Entity child = default; for (int i = 0; i < n; i++) { child = i == 0 ? world.FirstChild(e) : world.NextSibling(child); ... } }
        // False for any other loop.
        bool ChildrenCounted(ForStatementSyntax f, int depth)
        {
            if (code == null || !CountsUp(f, out var index) || WaitsInside(f) || AssignedIn(f.Statement, index, model))
                return false;
            var asked = InLoop(f.Statement).OfType<InvocationExpressionSyntax>().Where(c => ChildAt(c, index)).ToList();
            if (asked.Count == 0)
                return false;
            var of = ReceiverOf(asked[0]);
            if (!Steady(of, f.Statement))
                return false;
            asked = asked.Where(c => SameTransform(ReceiverOf(c), of)).ToList();
            var body = f.Statement is BlockSyntax block ? block.Statements : SyntaxFactory.SingletonList(f.Statement);
            bool all = f.Condition is BinaryExpressionSyntax less && less.IsKind(SyntaxKind.LessThanExpression)
                && Same(model.GetSymbolInfo(Strip(less.Left)).Symbol, index) && Strip(less.Right) is ExpressionSyntax count
                && model.GetSymbolInfo(count).Symbol is IPropertySymbol { Name: "childCount" } number && IsTransformType(number.ContainingType)
                && SameTransform(ReceiverOf(count), of);
            // Under another test, only where each turn asks: a loop that seldom does would follow children for nothing
            if (!all && (f.Condition == null || !asked.Any(c => EachTurn(c, body))))
                return false;

            NoteUnder(of);
            string parent = AboveOf(f, of), world = TheWorld(f), child = ChainName("purrChild", f);
            string from = world + ".FirstChild(" + parent + ")", next = world + ".NextSibling(" + child + ")";
            bool counts = !all || f.Statement.Under<IdentifierNameSyntax>().Any(id =>
                id.Identifier.ValueText == index.Name && Same(model.GetSymbolInfo(id).Symbol, index)
                && !asked.Any(c => Strip(c.ArgumentList.Arguments[0].Expression) == id));
            foreach (var call in asked)
                followed[call] = child;
            string walk = "for (var " + child + " = " + from + "; " + child + " != default; " + child + " = " + next + ")";
            if (!counts)
            {
                Embedded(walk, f.Statement, depth);
                return true;
            }
            string named = f.Declaration.Variables[0].Identifier.Text;
            Line(depth, "{");
            Line(depth + 1, all ? "mut int " + named + " = -1;" : "mut Entity " + child + " = default;");
            Line(depth + 1, all ? walk : "for (int " + named + " = 0; " + Condition(f.Condition) + "; " + named + "++)");
            Line(depth + 1, "{");
            Line(depth + 2, all ? named + "++;" : child + " = " + named + " == 0 ? " + from + " : " + next + ";");
            Statements(body, depth + 2, "continue");
            Line(depth + 1, "}");
            Line(depth, "}");
            return true;
        }

        // `for (int i = 0; ...; i++)`
        bool CountsUp(ForStatementSyntax f, out ILocalSymbol index)
        {
            index = null;
            if (f.Declaration == null || f.Declaration.Variables.Count != 1 || f.Incrementors.Count != 1
                || !(model.GetDeclaredSymbol(f.Declaration.Variables[0]) is ILocalSymbol i) || i.Type.SpecialType != SpecialType.System_Int32
                || !(f.Declaration.Variables[0].Initializer?.Value is ExpressionSyntax start) || !(model.GetConstantValue(start) is { HasValue: true, Value: 0 }))
                return false;
            index = i;
            var step = f.Incrementors[0] switch
            {
                PostfixUnaryExpressionSyntax post when post.IsKind(SyntaxKind.PostIncrementExpression) => post.Operand,
                PrefixUnaryExpressionSyntax pre when pre.IsKind(SyntaxKind.PreIncrementExpression) => pre.Operand,
                _ => null,
            };
            return step != null && Same(model.GetSymbolInfo(Strip(step)).Symbol, i);
        }

        // What the loop's own turns run: nothing inside a lambda or a local function, which run when they are called
        static IEnumerable<SyntaxNode> InLoop(SyntaxNode body) =>
            body.DescendantNodesAndSelf(n => !(n is AnonymousFunctionExpressionSyntax) && !(n is LocalFunctionStatementSyntax));

        bool ChildAt(InvocationExpressionSyntax call, ILocalSymbol index) =>
            call.ArgumentList.Arguments.Count == 1 && call.ArgumentList.Arguments[0].NameColon == null
            && Same(model.GetSymbolInfo(Strip(call.ArgumentList.Arguments[0].Expression)).Symbol, index)
            && model.GetSymbolInfo(call).Symbol is IMethodSymbol { Name: "GetChild" } method && IsTransformType(method.ContainingType);

        // A Transform that is the same one at every turn: the code's own, a local or a parameter the body doesn't set, a
        // field where the body neither sets one of that name nor calls the game's code, which could, and what is
        // reached from one (`rack.transform`, `transform.GetChild(row)`)
        bool Steady(ExpressionSyntax e, SyntaxNode body)
        {
            if (e == null || IsSelfTransform(e, code))
                return true;
            e = Strip(e);
            if (e is ThisExpressionSyntax)
                return true;
            var symbol = model.GetSymbolInfo(e).Symbol;
            if (symbol is ILocalSymbol || symbol is IParameterSymbol)
                return !DeclaredIn(symbol, body) && !AssignedIn(body, symbol, model);
            var on = e is MemberAccessExpressionSyntax || e is InvocationExpressionSyntax ? ReceiverOf(e) : null;
            if (symbol is IFieldSymbol field && !field.IsStatic)
                return e is IdentifierNameSyntax or MemberAccessExpressionSyntax && Steady(on, body) && !SetOrCalls(field, body);
            if (symbol is IPropertySymbol { Name: "transform" or "gameObject" } property && IsUnity(property.ContainingType))
                return Steady(on, body);
            return e is InvocationExpressionSyntax call && symbol is IMethodSymbol { Name: "GetChild" } method && IsTransformType(method.ContainingType)
                && call.ArgumentList.Arguments.Count == 1 && call.ArgumentList.Arguments[0].Expression is ExpressionSyntax place
                && (model.GetConstantValue(place).HasValue || model.GetSymbolInfo(Strip(place)).Symbol is ILocalSymbol && Steady(place, body))
                && Steady(on, body);
        }

        static bool DeclaredIn(ISymbol symbol, SyntaxNode body) =>
            symbol.DeclaringSyntaxReferences.Any(r => r.SyntaxTree == body.SyntaxTree && body.Span.Contains(r.Span));

        // Whether the body sets the field, of any object, or runs code of the game's that could
        bool SetOrCalls(IFieldSymbol field, SyntaxNode body)
        {
            foreach (var node in body.DescendantNodesAndSelf())
            {
                if (node is IdentifierNameSyntax name && name.Identifier.ValueText == field.Name)
                {
                    var whole = name.Parent is MemberAccessExpressionSyntax member && member.Name == name ? member : (ExpressionSyntax)name;
                    if (IsWritten(whole))
                        return true;
                }
                if (node is ExpressionSyntax && model.GetSymbolInfo(node).Symbol is ISymbol used
                    && (used is IMethodSymbol { MethodKind: not MethodKind.Constructor } or IPropertySymbol)
                    && (used.DeclaringSyntaxReferences.Length > 0 || used is IMethodSymbol { MethodKind: MethodKind.DelegateInvoke }))
                    return true;
            }
            return false;
        }

        bool SameTransform(ExpressionSyntax a, ExpressionSyntax b)
        {
            bool own(ExpressionSyntax e) => e == null || IsSelfTransform(e, code);
            if (own(a) || own(b))
                return own(a) && own(b);
            a = Strip(a);
            b = Strip(b);
            if (!SyntaxFactory.AreEquivalent(a, b))
                return false;
            // The same words, of the same things: a local of the body may have a field's name
            return a.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>().Zip(b.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>(),
                (x, y) => Same(model.GetSymbolInfo(x).Symbol, model.GetSymbolInfo(y).Symbol)).All(same => same);
        }

        // Whether every turn of the loop comes to `call`: it is in one of the body's own statements, under no test, no
        // lambda and no other loop, and nothing before it leaves the turn
        static bool EachTurn(SyntaxNode call, SyntaxList<StatementSyntax> body)
        {
            foreach (var s in body)
            {
                if (s.Span.Contains(call.Span))
                    return (s is ExpressionStatementSyntax || s is LocalDeclarationStatementSyntax || s is IfStatementSyntax test && test.Condition.Span.Contains(call.Span))
                        && !call.Ancestors().TakeWhile(a => a != s).Any(a => a is ConditionalExpressionSyntax || a is ConditionalAccessExpressionSyntax || a is SwitchExpressionSyntax
                            || a is BinaryExpressionSyntax b && (b.IsKind(SyntaxKind.LogicalAndExpression) || b.IsKind(SyntaxKind.LogicalOrExpression) || b.IsKind(SyntaxKind.CoalesceExpression)));
                if (InLoop(s).Any(n => n is ContinueStatementSyntax || n is BreakStatementSyntax || n is ReturnStatementSyntax || n is GotoStatementSyntax || n is ThrowStatementSyntax))
                    return false;
            }
            return false;
        }
    }
}
