// An element removed from its list and used after, or removed from the list while a copy of it is looped over, read as
// lines that say when it leaves:
//
//     var it = items.Find(i => i.count == 2);  if (it != null) { items.Remove(it); spare.Add(it); }
//     foreach (var i in items.ToList()) if (i.count > 3) items.Remove(i);
//
// are read as
//
//     ... { var itOut = it; items.Remove(it); spare.Add(itOut); }
//     for (int iAt = 0; iAt < items.Count; iAt++) { var i = items[iAt]; if (i.count > 3) { items.RemoveAt(iAt); iAt--; } }
//
// `itOut` is then a value of the code's own (Lowerer.Data.Moved.cs).

using System;
using System.Collections.Generic;
using System.Linq;
using System.Threading;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;
using Microsoft.CodeAnalysis.Text;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        static SentMessages TakenOutOfLists(Reading reading) =>
            DataPass(reading, n => n is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Remove" or "RemoveAt" or "RemoveAll" or "Find" or "First" or "FirstOrDefault" } } }
                || n is AssignmentExpressionSyntax { Left: ElementAccessExpressionSyntax, Right: BaseObjectCreationExpressionSyntax }, (planner, member, change) => planner.TakenOut(member, change), changed: false);

        void TakenOut(MethodDeclarationSyntax member, Action<Rewrite> change)
        {
            var done = new HashSet<SyntaxNode>();
            foreach (var loop in member.Under<ForEachStatementSyntax>())
                done.UnionWith(CopyLoop(loop, change));
            foreach (var s in member.Under<ExpressionStatementSyntax>())
                if (!done.Contains(s))
                    TakenAt(member, s, change);
        }

        // `items.Remove(it);`, `items.RemoveAt(i);`, `items[i] = other;`: the list, where it is one of a data class.
        ExpressionSyntax RemovedFrom(ExpressionStatementSyntax s, out ExpressionSyntax argument)
        {
            argument = null;
            if (s.Expression is AssignmentExpressionSyntax set && set.IsKind(SyntaxKind.SimpleAssignmentExpression) && Strip(set.Left) is ElementAccessExpressionSyntax put && put.ArgumentList.Arguments.Count == 1
                && IsCollection(model.GetTypeInfo(put.Expression).Type, "List") && IsDataClass(model.GetTypeInfo(put).Type) && Strip(set.Right) is BaseObjectCreationExpressionSyntax)
            {
                argument = Strip(put.ArgumentList.Arguments[0].Expression);
                return Strip(put.Expression);
            }
            if (!(s.Expression is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Remove" or "RemoveAt" } } } on } call) || call.ArgumentList.Arguments.Count != 1
                || !IsCollection(model.GetTypeInfo(on.Expression).Type, "List") || !IsDataClass(((INamedTypeSymbol)model.GetTypeInfo(on.Expression).Type).TypeArguments[0]))
                return null;
            argument = Strip(call.ArgumentList.Arguments[0].Expression);
            return Strip(on.Expression);
        }

        void TakenAt(MethodDeclarationSyntax member, ExpressionStatementSyntax s, Action<Rewrite> change)
        {
            var list = RemovedFrom(s, out var argument);
            var named = list != null ? null : member.Under<VariableDeclaratorSyntax>().Where(v => v.Span.End < s.SpanStart).Select(v => model.GetDeclaredSymbol(v) as ILocalSymbol).FirstOrDefault(found => RemovedByTest(found, s));
            string says = null;
            if (list == null)
            {
                if (named == null)
                    return;
            }
            else if (argument is IdentifierNameSyntax id && !(s.Expression is AssignmentExpressionSyntax) && model.GetSymbolInfo(id).Symbol is ILocalSymbol local && IsDataClass(local.Type))
            {
                named = local;
                if (BoundTo(local) is ElementAccessExpressionSyntax place && !Reassigned(local) && FoundList(local, model) == null)
                {
                    var from = local.DeclaringSyntaxReferences[0].GetSyntax();
                    if (!SamePlace(place.Expression, list) || !IsPlainIndex(place.ArgumentList.Arguments[0].Expression) || Unsteady("it", "", new List<IdentifierNameSyntax> { id }, from, place, DataEvents(member)) != null)
                        return;
                    says = list + ".RemoveAt(" + place.ArgumentList.Arguments[0] + ");";
                }
                else if (!(FoundList(local, model) is ExpressionSyntax of && SamePlace(of, list)) && !(local.DeclaringSyntaxReferences[0].GetSyntax() is ForEachStatementSyntax around && SamePlace(LoopedPlace(around, model), list)))
                {
                    return;
                }
            }
            else if (s.Expression is AssignmentExpressionSyntax || s.Expression is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "RemoveAt" } } } })
            {
                // The local that names the element at that number
                named = member.Under<VariableDeclaratorSyntax>().Where(v => v.SpanStart < s.SpanStart).Select(v => model.GetDeclaredSymbol(v) as ILocalSymbol).LastOrDefault(l => l != null && IsDataClass(l.Type) && !Reassigned(l)
                    && BoundTo(l) is ElementAccessExpressionSyntax place && place.ArgumentList.Arguments.Count == 1 && SamePlace(place.Expression, list) && SamePlace(place.ArgumentList.Arguments[0].Expression, argument));
                if (named == null || !IsChanged(named.Type))
                    return;
                // (`var it = items[at]; at++; items.RemoveAt(at);`: another one)
                var names = Strip(list) is MemberAccessExpressionSyntax through ? through.Name as IdentifierNameSyntax : list as IdentifierNameSyntax ?? list.Under<IdentifierNameSyntax>().FirstOrDefault();
                if (names == null || Unsteady("it", "", new List<IdentifierNameSyntax> { names }, named.DeclaringSyntaxReferences[0].GetSyntax(), BoundTo(named), DataEvents(member)) != null)
                    return;
            }
            if (named == null)
                return;
            var changes = new List<Rewrite>();
            if (!TakenAfter(named, s, says, null, changes))
                return;
            foreach (var r in changes)
                change(r);
        }

        // `var it = items.Find(i => i.id == id); if (it != null) { items.RemoveAll(i => i.id == id); spare.Add(it); }`, or
        // `items = items.Where(i => i.id != id).ToList();`: whether a local names one the line takes out, found by the same test.
        bool RemovedByTest(ILocalSymbol local, ExpressionStatementSyntax s)
        {
            if (local == null || !IsDataClass(local.Type) || !(s.Expression is InvocationExpressionSyntax || s.Expression is AssignmentExpressionSyntax) || Reassigned(local) || !(local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax v)
                || !(Strip(v.Initializer?.Value) is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Find" or "First" or "FirstOrDefault" } } } } call) || !(LambdaOf(call) is LambdaExpressionSyntax { ExpressionBody: { } asked } found))
                return false;
            ExpressionSyntax list = null;
            LambdaExpressionSyntax test = null;
            bool rest = s.Expression is AssignmentExpressionSyntax;
            if (s.Expression is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "RemoveAll" } } } on } removes)
                (list, test) = (Strip(on.Expression), LambdaOf(removes) as LambdaExpressionSyntax);
            else if (s.Expression is AssignmentExpressionSyntax set && set.IsKind(SyntaxKind.SimpleAssignmentExpression)
                && (CopiedList(Strip(set.Right)) ?? Strip(set.Right)) is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Where" or "FindAll" } } } from } kept && SamePlace(from.Expression, set.Left))
                (list, test) = (Strip(set.Left), LambdaOf(kept) as LambdaExpressionSyntax);
            if (test?.ExpressionBody == null || !IsCollection(model.GetTypeInfo(list).Type, "List") || PickedOf(model.GetTypeInfo(list).Type) is not INamedTypeSymbol type
                || !(FoundList(local, model) is ExpressionSyntax of) || !SamePlace(of, list) || !SameTest(asked, found, test.ExpressionBody, test, rest))
                return false;
            // (Nothing in between makes the test say another thing of it)
            var events = DataEvents(s.Ancestors().OfType<MemberDeclarationSyntax>().First()).Where(e => e.Node.SpanStart > v.Span.End && e.Node.SpanStart < s.SpanStart).ToList();
            var tests = new PutObject();
            Asks(tests, found);
            return !events.Any(e => MayChange(e, type)) && tests.Tests.All(t => Holds(t, new List<StatementSyntax>(), events));
        }

        // The removal of a named element, with the names after it one of its own. False where that can't be said, or there
        // is nothing to say.
        bool TakenAfter(ILocalSymbol named, ExpressionStatementSyntax s, string says, string number, List<Rewrite> changes)
        {
            var declared = named.DeclaringSyntaxReferences[0].GetSyntax();
            var after = NamesOf(named, declared).Where(use => use.SpanStart > s.Span.End && !NeverAfter(use, s, declared)).ToList();
            string before = "";
            // (Taken out as it is named, `var it = items[0]; items.RemoveAt(0);`: its own already)
            bool own = number == null && IsTakenOut(named) && NextLine(declared) == s;
            if (after.Count > 0 && !own)
            {
                if (!(s.Parent is BlockSyntax block) || after.Any(use => !block.Span.Contains(use.Span) || use.Parent is AssignmentExpressionSyntax set && set.Left == use))
                    return false;
                string taken = FoundName(s, named.Name + "Out");
                before = "var " + taken + " = " + named.Name + "; ";
                foreach (var use in after)
                    changes.Add(new Rewrite(use.Span).Write(taken, use.Span));
            }
            if (before == "" && says == null)
                return false;
            var by = new Rewrite(s.Span);
            bool line = s.Parent is BlockSyntax || s.Parent is SwitchSectionSyntax;
            by.Write(line ? before : "{ " + before);
            if (says == null)
                by.Copy(s.Span);
            else
                by.Write(says, s.Span);
            changes.Add(by.Write((number == null ? "" : " " + number + "--;") + (line ? "" : " }")));
            return true;
        }

        // `foreach (var i in items.ToList())`, or over a local made so on the line before, that removes the one it is at: a
        // loop by number that goes back one where it does. The removals, of which one runs, where it is read so.
        IEnumerable<SyntaxNode> CopyLoop(ForEachStatementSyntax loop, Action<Rewrite> change)
        {
            var none = Enumerable.Empty<SyntaxNode>();
            if (!(model.GetDeclaredSymbol(loop) is ILocalSymbol each) || !IsDataClass(each.Type))
                return none;
            var over = Strip(loop.Expression);
            StatementSyntax made = null;
            if (over is IdentifierNameSyntax copy && model.GetSymbolInfo(copy).Symbol is ILocalSymbol kept && BoundTo(kept) is ExpressionSyntax bound && kept.DeclaringSyntaxReferences[0].GetSyntax() is var declared
                && declared.Parent?.Parent is LocalDeclarationStatementSyntax { Declaration: { Variables: { Count: 1 } } } line && NextLine(line) == loop && NamesOf(kept, declared).Count == 1)
            {
                over = bound;
                made = line;
            }
            // The list, and the tests its elements are looped over by
            var tests = new List<LambdaExpressionSyntax>();
            bool copied = false;
            while (true)
            {
                if (over is BaseObjectCreationExpressionSyntax { Initializer: null, ArgumentList: { Arguments: { Count: 1 } } } created && IsCollection(model.GetTypeInfo(created).Type, "List"))
                    over = Strip(created.ArgumentList.Arguments[0].Expression);
                else if (over is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax on } call && on.Name.Identifier.ValueText is "ToList" or "ToArray" && call.ArgumentList.Arguments.Count == 0)
                    over = Strip(on.Expression);
                else if (over is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Where" or "FindAll" } } } from } where && LambdaOf(where) is LambdaExpressionSyntax { ExpressionBody: not null } test && ParameterOf(test, model) != null)
                {
                    tests.Insert(0, test);
                    if (from.Name.Identifier.ValueText == "Where")
                    {
                        over = Strip(from.Expression);
                        continue;
                    }
                    over = Strip(from.Expression);
                }
                else
                    break;
                copied = true;
            }
            if (!copied || !IsPlace(over) || !Calm(over) || !IsPlainIndex(over) || !IsCollection(model.GetTypeInfo(over).Type, "List"))
                return none;
            var removals = loop.Statement.DescendantNodesAndSelf().OfType<ExpressionStatementSyntax>().Where(s => RemovedFrom(s, out var what) is ExpressionSyntax list && SamePlace(list, over) && what is IdentifierNameSyntax id && Same(model.GetSymbolInfo(id).Symbol, each)).ToList();
            if (removals.Count == 0 || removals.Any(r => r.Ancestors().TakeWhile(a => a != loop).Any(a => IsLoop(a) || a is AnonymousFunctionExpressionSyntax)) || removals.Where((r, i) => removals.Take(i).Any(before => !NeverAfter(r, before, loop))).Any())
                return none;
            // Nothing else in the loop moves the list, or changes what a test reads
            var holders = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            ArgumentSyntax worked = null;
            PlaceSymbols(over, holders, holders, ref worked);
            StudyData();
            var data = ((INamedTypeSymbol)each.Type).OriginalDefinition;
            var events = DataEvents(loop.Statement).Where(e => !removals.Any(r => e.Node == r.Expression)).ToList();
            if (worked != null || events.Any(e => MayMove(e, holders, holders, holders, true)))
                return none;
            var read = new HashSet<ISymbol>(tests.SelectMany(t => t.ExpressionBody.DescendantNodesAndSelf().OfType<SimpleNameSyntax>().Where(n => !(Chain(n.Parent is MemberAccessExpressionSyntax m && m.Name == n ? m : n).Last() is IdentifierNameSyntax first && Same(model.GetSymbolInfo(first).Symbol, ParameterOf(t, model)))).Select(n => model.GetSymbolInfo(n).Symbol)).Where(s => s != null), SymbolEqualityComparer.Default);
            if (tests.Count > 0 && (tests.Any(t => !Calm(t.ExpressionBody) && !ChainQuiet(t.ExpressionBody, lambdas: true)) || events.Any(e => e.Of.Any(o => WithinData(data, o)) && !e.Through.Contains(each, SymbolEqualityComparer.Default))
                || Writes(loop.Statement).Any(w => Chain(w).Any(part => read.Contains(model.GetSymbolInfo(part).Symbol)))))
                return none;
            string number = FoundName(loop, each.Name + "At"), list = over.ToString();
            var changes = new List<Rewrite>();
            if (!removals.All(r => TakenAfter(each, r, list + ".RemoveAt(" + number + ");", number, changes)))
                return none;
            if (made != null)
                changes.Add(new Rewrite(made.Span));
            changes.Add(new Rewrite(TextSpan.FromBounds(loop.ForEachKeyword.SpanStart, loop.CloseParenToken.Span.End)).Write("for (int " + number + " = 0; " + number + " < " + list + ".Count; " + number + "++)", TextSpan.FromBounds(loop.ForEachKeyword.SpanStart, loop.CloseParenToken.Span.End)));
            var asked = string.Concat(tests.Select(t => " if (!(" + TestOf(t, each.Name) + ")) continue;"));
            NameEach(loop, "var " + each.Name + " = " + list + "[" + number + "];" + asked, changes);
            foreach (var r in changes)
                change(r);
            return removals;
        }

        // A test's text, of the element by another name.
        string TestOf(LambdaExpressionSyntax test, string name)
        {
            var parameter = ParameterOf(test, model);
            return test.ExpressionBody.ReplaceNodes(test.ExpressionBody.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>().Where(id => Same(model.GetSymbolInfo(id).Symbol, parameter)),
                (id, _) => SyntaxFactory.IdentifierName(name).WithTriviaFrom(id)).ToString();
        }
    }
}
