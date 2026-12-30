// An object or a list taken from its place, changed, and put back there, the new one made where there was none:
//
//     var stock = stocks[id]; stock.count++; stocks[id] = stock;
//     var stock = stocks.ContainsKey(id) ? stocks[id] : new Stock(); stock.count++; stocks[id] = stock;
//
// In C# `stock` is the one that is there already, or will be. They are read as
//
//     var stock = stocks[id]; stock.count++;
//     if (!stocks.ContainsKey(id)) stocks[id] = new Stock(); var stock = stocks[id]; stock.count++;
//
// The new one is then there from the start, so nothing between the two lines may look at the dictionary, or leave.

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;
using Microsoft.CodeAnalysis.Text;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        static SentMessages PutBackInPlace(Reading reading) =>
            DataPass(reading, n => n is AssignmentExpressionSyntax { Right: IdentifierNameSyntax, Parent: ExpressionStatementSyntax }, (planner, member, change) => planner.PutsBack(member, change), data: false, either: true);

        void PutsBack(MethodDeclarationSyntax member, Action<Rewrite> change)
        {
            var made = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            foreach (var line in member.Under<ExpressionStatementSyntax>())
            {
                if (!(line.Expression is AssignmentExpressionSyntax set) || !set.IsKind(SyntaxKind.SimpleAssignmentExpression) || !(set.Right is IdentifierNameSyntax put) || !(model.GetSymbolInfo(put).Symbol is ILocalSymbol local)
                    || !IsDataClass(local.Type) && !IsShared(local.Type) || !(BoundTo(local) is ExpressionSyntax bound) || Reassigned(local))
                    continue;
                var declared = local.DeclaringSyntaxReferences[0].GetSyntax();
                var place = Strip(set.Left);
                if (IsPlace(bound))
                {
                    if (SamePlace(bound, place) && Stays(bound))
                        change(new Rewrite(line.Span, ";"));
                    continue;
                }
                if (!(PickedOrMade(bound) is (ExpressionSyntax map, ExpressionSyntax key, ExpressionSyntax fresh)) || !IsAt(place, map, key) || made.Contains(local) || !Stays(place)
                    || !(declared.Parent?.Parent is LocalDeclarationStatementSyntax { Declaration: { Variables: { Count: 1 } }, Parent: BlockSyntax block } start) || line.Parent != block
                    || Looks(block.Statements.Skip(block.Statements.IndexOf(start) + 1).TakeWhile(s => s != line), map))
                    continue;
                made.Add(local);
                string kept = map + "[" + key + "]";
                change(new Rewrite(new TextSpan(start.SpanStart, 0)).Write("if (!" + map + ".ContainsKey(" + key + ")) " + kept + " = ").Copy(fresh.Span).Write("; "));
                change(new Rewrite(bound.Span).Write(kept, bound.Span));
                change(new Rewrite(line.Span, ";"));

                bool Stays(ExpressionSyntax at) => Calm(at) && IsPlainIndex(at) && Unsteady("it", "", new List<IdentifierNameSyntax> { put }, declared, at, DataEvents(member)) == null;
            }
        }

        // `stocks.ContainsKey(id) ? stocks[id] : new Stock()`, `stocks.TryGetValue(id, out var kept) ? kept : new Stock()`,
        // `stocks.GetValueOrDefault(id) ?? new Stock()`: the dictionary, the key, and what is made where nothing is there.
        (ExpressionSyntax Map, ExpressionSyntax Key, ExpressionSyntax Fresh)? PickedOrMade(ExpressionSyntax e)
        {
            e = Strip(e);
            if (e is BinaryExpressionSyntax either && either.IsKind(SyntaxKind.CoalesceExpression))
                return Strip(either.Left) is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "GetValueOrDefault" } } } from, ArgumentList: { Arguments: { Count: 1 } } } asked
                    ? Of(from.Expression, asked.ArgumentList.Arguments[0].Expression, either.Right) : null;
            if (!(e is ConditionalExpressionSyntax picked))
                return null;
            var (test, there, none) = (Strip(picked.Condition), Strip(picked.WhenTrue), picked.WhenFalse);
            if (test is PrefixUnaryExpressionSyntax not && not.IsKind(SyntaxKind.LogicalNotExpression))
                (test, there, none) = (Strip(not.Operand), Strip(picked.WhenFalse), picked.WhenTrue);
            if (!(test is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax on } call))
                return null;
            var given = call.ArgumentList.Arguments;
            if (on.Name.Identifier.ValueText == "ContainsKey" && given.Count == 1 && IsAt(there, Strip(on.Expression), given[0].Expression))
                return Of(on.Expression, given[0].Expression, none);
            return on.Name.Identifier.ValueText == "TryGetValue" && given.Count == 2 && given[1].Expression is DeclarationExpressionSyntax { Designation: SingleVariableDesignationSyntax named } && model.GetDeclaredSymbol(named) is ILocalSymbol found
                && there is IdentifierNameSyntax read && Same(model.GetSymbolInfo(read).Symbol, found) && NamesOf(found, named).Count == 1 ? Of(on.Expression, given[0].Expression, none) : null;

            (ExpressionSyntax, ExpressionSyntax, ExpressionSyntax)? Of(ExpressionSyntax map, ExpressionSyntax key, ExpressionSyntax fresh)
            {
                map = Strip(map);
                return !IsCollection(model.GetTypeInfo(map).Type, "Dictionary") || !IsNamedMap(map) || !IsMade(fresh) || Names(fresh, model.GetSymbolInfo(map).Symbol) ? null : (map, key, fresh);
            }
        }

        // What to write where such a line can't be read so. Null for any other expression.
        string PutThereFirst(ExpressionSyntax e, string name) =>
            PickedOrMade(e) is (ExpressionSyntax map, ExpressionSyntax key, ExpressionSyntax fresh) ? $"Put a new one there first: `if (!{map}.ContainsKey({key})) {map}[{key}] = {Short(fresh)}; var {name} = {map}[{key}];`" : null;

        bool Names(SyntaxNode n, ISymbol what) => n.DescendantNodesAndSelf().OfType<SimpleNameSyntax>().Any(name => Same(model.GetSymbolInfo(name).Symbol, what));

        // Whether lines may look at a dictionary, themselves or by what they call, or may not all run.
        bool Looks(IEnumerable<StatementSyntax> lines, ExpressionSyntax map)
        {
            var kept = model.GetSymbolInfo(map).Symbol;
            bool names(SyntaxNode n) => n is SimpleNameSyntax && Same(model.GetSymbolInfo(n).Symbol, kept);
            return lines.Any(line => line.DescendantNodesAndSelf().Any(n => n is ReturnStatementSyntax || n is BreakStatementSyntax || n is ContinueStatementSyntax || n is ThrowStatementSyntax || n is ThrowExpressionSyntax || n is GotoStatementSyntax
                || n is YieldStatementSyntax || n is AwaitExpressionSyntax || names(n)
                || n is ExpressionSyntax && (model.GetSymbolInfo(n).Symbol is ISymbol ran && (ran as IMethodSymbol ?? (ran as IPropertySymbol)?.GetMethod) is IMethodSymbol method) && method.DeclaringSyntaxReferences.Length > 0 && RunsThrough(method, names, n) != null));
        }
    }
}
