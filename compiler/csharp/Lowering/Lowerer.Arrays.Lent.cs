// `Add(ref row[i], 5);`, `Swap(ref row[a], ref row[b]);`, `if (Find(out row[0]))`: an element of an array handed out by
// reference. Purr's `mut` takes a local or a field, so the element is lent: copied to a local before the statement, and
// put back after it. Where that could be told from C#'s one element, it is refused (PCS0158).

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        readonly HashSet<StatementSyntax> lending = new HashSet<StatementSyntax>();

        // The element a `ref` or `out` argument is, or is in: `row[i]`, `points[i]` of `ref points[i].x`. Null where it is in none
        static ElementAccessExpressionSyntax LentOf(ArgumentSyntax arg)
        {
            if (!arg.RefKindKeyword.IsKind(SyntaxKind.RefKeyword) && !arg.RefKindKeyword.IsKind(SyntaxKind.OutKeyword))
                return null;
            for (var e = Strip(arg.Expression); ;)
            {
                if (e is ElementAccessExpressionSyntax element)
                    return element;
                if (!(e is MemberAccessExpressionSyntax m))
                    return null;
                e = Strip(m.Expression);
            }
        }

        // The error of an element that is lent where no statement is written around it. Null for any other argument
        string LentRefused(ArgumentSyntax arg) =>
            LentOf(arg) is ElementAccessExpressionSyntax element && !dataTaken.ContainsKey(element) ? RefuseAt(arg, "PCS0158", LentWords(arg, "")) : null;

        string LentWords(ArgumentSyntax arg, string why)
        {
            string by = arg.RefKindKeyword.ValueText, place = Short(Strip(arg.Expression));
            var call = arg.FirstAncestorOrSelf<InvocationExpressionSyntax>();
            string called = call == null ? "..." : (call.Expression is MemberAccessExpressionSyntax m ? m.Name : call.Expression) + "(" + string.Join(", ", call.ArgumentList.Arguments.Select(a => a == arg ? by + " one" : Short(a))) + ")";
            return $"`{by} {place}` can't hand out an array's element here{why}. Copy it to a local, hand out that, and put it back: `var one = {place}; {called}; {place} = one;`.";
        }

        // The arguments of a statement that hand out an element, and are not lent yet
        List<ArgumentSyntax> LentIn(StatementSyntax s) => lending.Contains(s) || !(TakenIn(s) is ExpressionSyntax within) ? new List<ArgumentSyntax>()
            : within.Under<ArgumentSyntax>().Where(a => LentOf(a) is ElementAccessExpressionSyntax e && !dataTaken.ContainsKey(e)).ToList();

        bool LentStatement(StatementSyntax s, int depth)
        {
            var lent = LentIn(s);
            if (lent.Count == 0)
                return false;
            var within = TakenIn(s);
            if (LentWhy(s, within, lent, out var at) is string why)
            {
                RefuseAt(at, "PCS0158", LentWords(at, why));
                return true;
            }
            var taken = new List<SyntaxNode>();
            var back = new List<string>();
            bool block = !(s is LocalDeclarationStatementSyntax);
            int inner = block ? depth + 1 : depth;
            lending.Add(s);
            if (block)
                Line(depth, "{");
            foreach (var arg in lent)
            {
                var element = LentOf(arg);
                foreach (var index in PlaceIndexes(element).Where(i => !model.GetConstantValue(i).HasValue))
                {
                    string kept = FormLocal(index, "at");
                    LineOf(inner, index, () => "var " + kept + " = " + Expression(index) + ";");
                    dataTaken[index] = kept;
                    taken.Add(index);
                }
                string place = Expression(element), name = FormLocal(arg, "one");
                Line(inner, "mut var " + name + " = " + place + ";");
                back.Insert(0, place + " = " + name + ";");
                dataTaken[element] = name;
                taken.Add(element);
            }
            // What is tested or returned is worked out first, and the element is back before anything else runs
            if (s is IfStatementSyntax || s is ReturnStatementSyntax)
            {
                string value = FormLocal(s, s is IfStatementSyntax ? "tested" : "given");
                LineOf(inner, within, () => "var " + value + " = " + Expression(within) + ";");
                PutBack();
                dataTaken[within] = value;
                Statement(s, inner);
                dataTaken.Remove(within);
            }
            else
            {
                Statement(s, inner);
                PutBack();
            }
            if (block)
                Line(depth, "}");
            lending.Remove(s);
            return true;

            void PutBack()
            {
                foreach (var line in back)
                    Line(inner, line);
                foreach (var node in taken)
                    dataTaken.Remove(node);
            }
        }

        // Why the copy could be told from the element, and at which argument. Null where it can't
        string LentWhy(StatementSyntax s, ExpressionSyntax within, List<ArgumentSyntax> lent, out ArgumentSyntax at)
        {
            at = lent[0];
            if (s is WhileStatementSyntax || s is ForStatementSyntax || s is IfStatementSyntax && s.Parent is ElseClauseSyntax)
                return ", in a condition that is worked out later";
            var call = at.Parent?.Parent as InvocationExpressionSyntax;
            if (call == null)
                return "";
            for (SyntaxNode node = call; node != within; node = node.Parent)
                if (node.Parent is ConditionalExpressionSyntax || node.Parent is LambdaExpressionSyntax || node.Parent is SwitchExpressionArmSyntax
                    || node.Parent is BinaryExpressionSyntax b && (b.IsKind(SyntaxKind.LogicalAndExpression) || b.IsKind(SyntaxKind.LogicalOrExpression) || b.IsKind(SyntaxKind.CoalesceExpression)))
                    return ", in a call that may not run";
            // (`ref row[Next()]` alone finds its element first, as here)
            if (call.ArgumentList.Arguments.FirstOrDefault(a => (lent.Count > 1 || !lent.Contains(a)) && !Calm(a.Expression)) is ArgumentSyntax moves)
                return $", because `{Short(moves.Expression)}` may change it first";
            // (...but what is written before it, which C# reads before it)
            if (!Calm(at.Expression) && call.ArgumentList.Arguments.TakeWhile(a => a != lent[0]).FirstOrDefault(a => !model.GetConstantValue(a.Expression).HasValue
                    && !(model.GetSymbolInfo(Strip(a.Expression)).Symbol is ILocalSymbol or IParameterSymbol)) is ArgumentSyntax read)
                return $", because finding it may change `{Short(read.Expression)}`, which is read first";
            foreach (var arg in lent)
            {
                at = arg;
                var element = LentOf(arg);
                if (arg.Parent.Parent != call)
                    return ", beside another call that is handed one";
                if (element.ArgumentList.Arguments.Count != 1 || ThroughIdentity(element))
                    return "";
                if (!(PlaceRoot(element) is ISymbol root))
                    return "";
                var one = new HashSet<ISymbol>(SymbolEqualityComparer.Default) { root };
                if (within.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>().Any(id => !call.Span.Contains(id.Span) && Same(model.GetSymbolInfo(id).Symbol, root)))
                    return $", because the line also uses `{root.Name}`";
                if (call.ArgumentList.Arguments.Any(a => !lent.Contains(a) && model.GetTypeInfo(a.Expression).Type is ITypeSymbol t && !t.IsValueType && t.SpecialType != SpecialType.System_String && Mentions(a, one)))
                    return $", because `{Short(call)}` is handed `{root.Name}` too";
                if (model.GetSymbolInfo(call).Symbol is IMethodSymbol method && ReachesField(method, root, new HashSet<ISymbol>(SymbolEqualityComparer.Default)))
                    return $", because `{method.Name}` uses `{root.Name}` itself";
            }
            return null;
        }

        // Whether a method of the game's, or one it calls, names a field
        bool ReachesField(IMethodSymbol method, ISymbol field, HashSet<ISymbol> asked)
        {
            method = (method.ReducedFrom ?? method).OriginalDefinition;
            if (field is ILocalSymbol || field is IParameterSymbol || !asked.Add(method))
                return false;
            foreach (var reference in method.DeclaringSyntaxReferences)
            {
                var syntax = reference.GetSyntax();
                var its = ModelOf(syntax.SyntaxTree);
                foreach (var name in syntax.DescendantNodes().OfType<SimpleNameSyntax>())
                {
                    var symbol = its.GetSymbolInfo(name).Symbol;
                    if (Same(symbol, field) || symbol is IMethodSymbol called && ReachesField(called, field, asked)
                        || symbol is IPropertySymbol { GetMethod: IMethodSymbol got } && ReachesField(got, field, asked) || symbol is IPropertySymbol { SetMethod: IMethodSymbol set } && ReachesField(set, field, asked))
                        return true;
                }
            }
            return false;
        }
    }
}
