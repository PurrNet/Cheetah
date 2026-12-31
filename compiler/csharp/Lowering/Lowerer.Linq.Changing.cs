// A query's lambda that changes something (`foes.Where(foe => foe.Hit(5)).ToList()`). The query is one loop here, which
// runs each lambda once for each element that comes to it. .NET does the same with only some queries: it runs no lambda at
// all where it can count without (`Select(...).Any()`), leaves out those of the elements nothing reads (`Skip`, `Last`),
// and runs them all before the first item for a sort or a `Reverse`, each differently in one version and another. So a
// lambda that changes something is only taken in the queries below, where every version runs what the loop does, and said
// to be one a query can't have in any other.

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
        // The steps that hand one element on before they ask for the next. All of a query's have to be of these
        static readonly HashSet<string> StepsInTurn = new HashSet<string>(StringComparer.Ordinal)
            { "Where", "Select", "Let", "AsEnumerable", "Take", "TakeWhile", "SkipWhile" };

        // The ends that ask for every element, or for each until one is what they look for
        static readonly HashSet<string> EndsInTurn = new HashSet<string>(StringComparer.Ordinal)
            { "ToList", "ToArray", "ToHashSet", "ToDictionary", "Count", "LongCount", "Sum", "Average", "Min", "Max", "MinBy", "MaxBy", "Aggregate", "All", "Any", "First", "FirstOrDefault", "Contains" };

        // Whether what `step` works out for each element, `body`, only works a value out, or may change something there: said
        // where it may not. `what`: the step, as the message names it.
        bool ChangesAllowed(SyntaxNode step, SyntaxNode body, string what, string instead = "Use a loop: `foreach (var item in ...) { ... }`")
        {
            if (body == null || ChainQuiet(body, lambdas: true))
                return true;
            bool lambda = body.Parent is LambdaExpressionSyntax;
            if (InTurnWhole(step))
                return true;
            string said = lambda && step is InvocationExpressionSyntax sort ? ShuffleRefused(sort, StepName(sort, model), (LambdaExpressionSyntax)body.Parent) : null;
            RefuseAt(lambda ? body.Parent : body, "PCS0550", said ?? $"{(lambda ? "The lambda in " : "")}{what} changes something, which a query can't do in simulated code. {instead}");
            return false;
        }

        bool ClauseAllowed(SyntaxNode clause, ExpressionSyntax body) => ChangesAllowed(clause, body, $"The query's `{ClauseWord(clause)}`");

        // Whether the query `step` is part of is one of those, from its source to its end.
        bool InTurnWhole(SyntaxNode step)
        {
            // A list's own searches, `RemoveAll` and the like go through its elements themselves
            if (step is InvocationExpressionSyntax own && model.GetSymbolInfo(own).Symbol is IMethodSymbol method && !IsLinq(method))
                return true;
            var whole = step as ExpressionSyntax ?? step.FirstAncestorOrSelf<QueryExpressionSyntax>();
            InvocationExpressionSyntax end = null;
            while (whole != null && end == null)
            {
                while (whole.Parent is ParenthesizedExpressionSyntax around)
                    whole = around;
                if (whole.Parent is MemberAccessExpressionSyntax on && on.Expression == whole && on.Parent is InvocationExpressionSyntax next && model.GetSymbolInfo(next).Symbol is IMethodSymbol linq && IsLinq(linq))
                {
                    whole = next;
                    end = ChainSteps.Contains(linq.Name) ? null : next;
                }
                // `from foe in foes.Where(...)`: that one's elements are the query's own
                else if (whole.Parent is FromClauseSyntax { Parent: QueryExpressionSyntax query } from && from.Expression == whole)
                    whole = query;
                else
                    break;
            }
            // (A step that is the query's end is its own)
            if (end == null && step is InvocationExpressionSyntax last && !ChainSteps.Contains(StepName(last, model)))
                whole = end = last;
            if (!(ChainOf(whole, model) is LinqChain chain) || chain.Steps.Count == 0 && chain.End == null)
                return false;
            // A sort that ends the query takes every element, then works each one's key out, in turn: `OrderBy(foe => Random.value)`
            if (chain.Steps.Count > 0 && IsOrder(StepName(chain.Steps[chain.Steps.Count - 1], model)))
                return chain.Steps.Take(chain.Steps.Count - 1).All(s => StepsInTurn.Contains(StepName(s, model)))
                    && (chain.End == null ? whole.Parent is CommonForEachStatementSyntax sorted && sorted.Expression == whole : StepName(chain.End, model) is "ToList" or "ToArray");
            if (!chain.Steps.All(s => StepsInTurn.Contains(StepName(s, model))))
                return false;
            if (chain.End == null)
                return whole.Parent is CommonForEachStatementSyntax each && each.Expression == whole || whole.Parent is ArgumentSyntax { Parent: { Parent: SyntaxNode taken } }
                    && model.GetSymbolInfo(taken).Symbol is IMethodSymbol taker && IsCollection(taker.ContainingType, "List") && taker.Name == "AddRange";
            string name = StepName(chain.End, model);
            bool tested = LambdaOf(chain.End) != null;
            var given = model.GetTypeInfo(chain.End).Type;
            return EndsInTurn.Contains(name)
                // .NET asks a `Select` how many it has, where nothing tests its items
                && !(name == "Any" && !tested && !(chain.Steps.Count > 0 && StepName(chain.Steps[chain.Steps.Count - 1], model) == "Where"))
                // (...and stops at the first NaN for the least)
                && !(name == "Min" && (IsNullable(given) ? ((INamedTypeSymbol)given).TypeArguments[0] : given)?.SpecialType is SpecialType.System_Single or SpecialType.System_Double);
        }

        // ---- A `Reverse` in a loop that changes what it goes through ----

        // .NET's `Reverse` takes every item before it gives the last one. The loop goes through the source from its end, which
        // is the same but where the loop's body changes what is still to come.

        // Whether `body`, or the game's own code it calls, changes a collection of `source`'s type: that one, or another name of it.
        bool ChangesSource(SyntaxNode body, ExpressionSyntax source)
        {
            var type = model.GetTypeInfo(source).Type;
            return type != null && MayRead(body, (at, m) => m.GetTypeInfo(at).Type is ITypeSymbol one && Same(one, type) && Changed(at, m), model);
        }

        // Whether `at` is written where it stands: given a value, or one of its own, or changed by a call.
        bool Changed(ExpressionSyntax at, CachedModel m)
        {
            while (at.Parent is ParenthesizedExpressionSyntax || at.Parent is ElementAccessExpressionSyntax place && place.Expression == at || at.Parent is MemberAccessExpressionSyntax part && part.Expression == at)
            {
                at = (ExpressionSyntax)at.Parent;
                if (at.Parent is InvocationExpressionSyntax call && call.Expression == at)
                    return !(m.GetSymbolInfo(call).Symbol is IMethodSymbol method) || Changes(method, ((MemberAccessExpressionSyntax)at).Expression, m);
            }
            return at.Parent is AssignmentExpressionSyntax set && set.Left == at || at.Parent is PostfixUnaryExpressionSyntax || at.Parent is ArgumentSyntax argument && (!argument.RefKindKeyword.IsKind(SyntaxKind.None)
                    || !(m.GetSymbolInfo(argument.Parent.Parent).Symbol is IMethodSymbol { DeclaringSyntaxReferences: { Length: > 0 } }))
                || at.Parent is PrefixUnaryExpressionSyntax up && (up.IsKind(SyntaxKind.PreIncrementExpression) || up.IsKind(SyntaxKind.PreDecrementExpression));
        }

        // The steps before a `Reverse` in the `foreach` over `chain`, where its body changes what they read: a list of what they
        // give comes first, as .NET's `Reverse` has it, and the loop goes over that. 0 where the loop can be one. (Entities a
        // query finds are read by their row, which a list doesn't have; an object of the game's in a list is that list's own)
        int StepsFirst(LinqChain chain, SyntaxNode body)
        {
            int back = chain.End == null && chain.Made == null && chain.Source != null ? chain.Steps.FindIndex(step => StepName(step, model) == "Reverse") : -1;
            if (back <= 0 || chain.Steps.Any(step => step is LetClauseSyntax) || code != null && FoundSource(chain.Source, model, out _, out _) != null || !ChangesRead(body, chain.Steps.Take(back)))
                return 0;
            var given = ElementAfter(Parted(chain, back).Head);
            return given != null && (SayCopies || !IsDataClass(given as INamedTypeSymbol)) ? back : 0;
        }

        // Whether `body`, or what it calls, changes a field or a local that `steps` read for each item.
        bool ChangesRead(SyntaxNode body, IEnumerable<SyntaxNode> steps)
        {
            var changed = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            bool unknown = MayRead(body, (at, m) =>
            {
                if (at is IdentifierNameSyntax && m.GetSymbolInfo(at).Symbol is ISymbol named && (named is IFieldSymbol || named is ILocalSymbol || named is IPropertySymbol || named is IParameterSymbol)
                    && (at.Parent is MemberAccessExpressionSyntax of && of.Name == at ? of : at) is var whole
                    && (Changed(whole, m) || whole.Parent is ArgumentSyntax && m.GetTypeInfo(whole).Type?.IsReferenceType == true))
                    changed.Add(named.OriginalDefinition);
                return false;
            }, model);
            return steps.SelectMany(EachTime).Any(each => unknown && !Calm(each) || MayRead(each, (at, m) => m.GetSymbolInfo(at).Symbol is ISymbol read && changed.Contains(read.OriginalDefinition), model));
        }
    }
}
