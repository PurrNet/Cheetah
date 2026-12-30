// LINQ over a list, an array, a set, a map or a query's rows. C# makes an object for each step of a chain and walks
// them one inside another; the simulation has no such objects, and needs none: a chain whose result is taken at once
// (`Count`, `Any`, `First`, `Sum`, a `foreach` over it) is one loop with its steps as the loop's first lines, as a
// person would write it, and no list is made. The loop is written before the statement that reads the result, into
// a local the statement then names (the declared local itself for `var n = xs.Count(...);`), or is the `foreach`
// itself. A search (`Any`, `All`, `First`, `Contains`) is the plain loop with a `break`, which purrc runs as a search;
// a count, a whole-number total, a least and a
// best row are the forms purrc runs at once over a query's rows ("What a step may change outside it").
//
// Only where moving the loop before its statement changes nothing: the chain's lambdas only work values out, the
// chain is sure to run whenever the statement does, and nothing the statement does before it changes anything.
// Anywhere else it is refused, with what to write. A list is made only where the code asks for one (`ToList`,
// `ToArray`, a sorted chain that is not read for its first): a hint says so there.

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
        // What a chain's lambda names: the element its loop is at
        readonly Dictionary<ISymbol, string> renamed = new Dictionary<ISymbol, string>(SymbolEqualityComparer.Default);
        // The lines the statement being lowered puts before itself, and the statement; null where it can put none
        List<string> ahead;
        SyntaxNode aheadIn;
        // The chains whose loops the statement being lowered has before it already (a call lowered twice is one loop)
        HashSet<SyntaxNode> aheadMade;
        // The names the chains of a member have taken, and the name each was given: a statement lowered twice
        // names its locals the same
        readonly Dictionary<SyntaxNode, HashSet<string>> chainTaken = new Dictionary<SyntaxNode, HashSet<string>>();
        readonly Dictionary<(SyntaxNode At, string Wanted), string> chainNames = new Dictionary<(SyntaxNode, string), string>();

        sealed class LinqChain
        {
            public ExpressionSyntax Source;
            // `Where`, `Select`, `OrderBy`, in the order they are written: each a call, or a query's clause
            // (Lowerer.Linq.Query.cs)
            public readonly List<SyntaxNode> Steps = new List<SyntaxNode>();
            // The call that takes the rows at once (`Count`, `Any`, `ToList`), or null: the chain itself
            public InvocationExpressionSyntax End;
            // `FindAll<T>().Count`, the property: a chain that ends in a count with no call (FoundCounted)
            public bool Counted;
            // The query whose clauses are steps of it, where one is
            public QueryExpressionSyntax Query;
            // A list a step before made, which the chain goes on from in a loop of its own (a sorted list), in place
            // of `Source`: the local's name and what it holds (Lowerer.Linq.Query.cs, `Staged`)
            public string Made;
            public ITypeSymbol MadeElement;
            // The groups a GroupBy before made, which the chain goes through in place of `Source` (Lowerer.Linq.Group.cs):
            // the lists of their keys and of their rows, the list of their places where they are sorted, what a group
            // is, and whether the chain's end is read for a group's key alone (`.First().Key`)
            public string GroupKeys, GroupRows, GroupOrder;
            public INamedTypeSymbol GroupType;
            public bool KeyRead;

            public void GroupFrom(LinqChain other)
            {
                GroupKeys = other.GroupKeys;
                GroupRows = other.GroupRows;
                GroupOrder = other.GroupOrder;
                GroupType = other.GroupType;
            }
        }

        // The element a chain's loop is at
        sealed class Element
        {
            public string Name;
            public bool Row;            // A row of a query of an identity's: its value is its entity
            public string Inline;       // What a Select at the end gives, where it is read once: with no local
            public string Value => Row ? Name + ".entity" : Inline ?? Name;
            public string Operand => Row ? Name + ".entity" : Name;
        }

        static readonly HashSet<string> ChainSteps = new HashSet<string>(StringComparer.Ordinal)
        {
            "Where", "Select", "OrderBy", "OrderByDescending", "AsEnumerable",
            // Lowerer.Linq.Steps.cs
            "ThenBy", "ThenByDescending", "Take", "Skip", "TakeWhile", "SkipWhile", "Distinct", "Reverse", "Concat",
            // Lowerer.Linq.Many.cs and Lowerer.Linq.Group.cs
            "Cast", "OfType", "SelectMany", "GroupBy", "Zip", "Union", "Except", "Intersect", "Append", "Prepend", "DefaultIfEmpty", "Join", "Chunk",
            // A step the simulation's loop is not written for: refused by name, with what to write
            "GroupJoin",
        };

        static bool IsLinq(IMethodSymbol method)
        {
            var owner = (method?.ReducedFrom ?? method)?.ContainingType;
            return owner != null && owner.Name == "Enumerable" && owner.ContainingNamespace?.ToDisplayString() == "System.Linq";
        }

        static string StepName(SyntaxNode step, CachedModel m) =>
            step is InvocationExpressionSyntax call ? (m.GetSymbolInfo(call).Symbol as IMethodSymbol)?.Name ?? "" : ClauseName(step);

        // A list's own searches, each a chain's end by another name.
        static bool IsListSearch(IMethodSymbol method) =>
            method != null && IsCollection(method.ContainingType, "List") && method.Name is "Find" or "FindLast" or "Exists" or "TrueForAll" or "FindAll" or "ConvertAll";

        // What goes through its rows by a lambda, which none of a chain's own lambdas has in it: a chain, a list's search
        static bool IsQuery(IMethodSymbol method) =>
            IsLinq(method) || IsListSearch(method) || method != null && IsCollection(method.ContainingType, "List") && method.Name is "FindIndex" or "FindLastIndex";

        // What a chain's end is, by LINQ's name for it.
        static string EndName(InvocationExpressionSyntax end, CachedModel m)
        {
            var method = m.GetSymbolInfo(end).Symbol as IMethodSymbol;
            if (!IsListSearch(method))
                return method?.Name ?? "";
            switch (method.Name)
            {
                case "Find": return "FirstOrDefault";
                case "FindLast": return "LastOrDefault";
                case "Exists": return "Any";
                case "TrueForAll": return "All";
                case "FindAll": return "ToList";
                default: return method.Name;
            }
        }

        // The chain an expression is the end of (or the whole of), read with `m`; null where it is none.
        static LinqChain ChainOf(ExpressionSyntax e, CachedModel m)
        {
            e = Strip(e);
            // A group of a GroupBy, gone through (Lowerer.Linq.Group.cs)
            if (e != null && !(e is InvocationExpressionSyntax) && !(e is QueryExpressionSyntax) && IsGroup(m.GetTypeInfo(e).Type))
                return new LinqChain { Source = e };
            // A query, read as the calls it is (Lowerer.Linq.Query.cs)
            if (e is QueryExpressionSyntax alone)
            {
                var query = new LinqChain();
                QueryInto(query, alone, m);
                return query;
            }
            // `Enumerable.Range(start, count)` alone: the source of a chain with no steps (Lowerer.Linq.Steps.cs)
            if (RangeCall(e, m) != null)
                return new LinqChain { Source = e };
            if (e is InvocationExpressionSyntax search && search.Expression is MemberAccessExpressionSyntax searched && IsListSearch(m.GetSymbolInfo(search).Symbol as IMethodSymbol))
                return new LinqChain { Source = Strip(searched.Expression), End = search };
            if (!(e is InvocationExpressionSyntax outer) || !(m.GetSymbolInfo(outer).Symbol is IMethodSymbol first) || !IsLinq(first) || first.ReducedFrom == null
                || !(outer.Expression is MemberAccessExpressionSyntax))
                return null;
            var chain = new LinqChain();
            ExpressionSyntax at = outer;
            while (Strip(at) is InvocationExpressionSyntax call && m.GetSymbolInfo(call).Symbol is IMethodSymbol method && IsLinq(method) && method.ReducedFrom != null
                   && call.Expression is MemberAccessExpressionSyntax on)
            {
                if (ChainSteps.Contains(method.Name))
                    chain.Steps.Insert(0, call);
                else if (call == outer)
                    chain.End = call;
                else
                    break;      // What another chain made (`xs.ToList().Where(...)`) is this one's source
                at = on.Expression;
            }
            chain.Source = Strip(at);
            // `(from ... select ...).Count()`: the query's clauses are the chain's first steps
            if (chain.Source is QueryExpressionSyntax under)
                QueryInto(chain, under, m);
            return chain;
        }

        // `FindAll<T>().Count`: how many entities have a T, as `FindAll<T>().Count()` counts them (a loop over the query,
        // Purr's query having no count of its own). Null for any other member.
        static LinqChain FoundCounted(MemberAccessExpressionSyntax m, CachedModel model)
        {
            if (m.Name.Identifier.ValueText != "Count" || !(model.GetSymbolInfo(m).Symbol is IPropertySymbol count) || !IsPurr(count.ContainingType, "Found"))
                return null;
            var source = Strip(m.Expression);
            if (!(source is InvocationExpressionSyntax call) || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method) || ApiOf(method) != Api.FindAll)
                return null;
            return new LinqChain { Source = source, Counted = true };
        }

        // The one lambda a step or an end is given, or null.
        static LambdaExpressionSyntax LambdaOf(InvocationExpressionSyntax call) =>
            call.ArgumentList.Arguments.Count == 1 ? Strip(call.ArgumentList.Arguments[0].Expression) as LambdaExpressionSyntax : null;

        static IParameterSymbol ParameterOf(LambdaExpressionSyntax lambda, CachedModel m) =>
            lambda != null && m.GetSymbolInfo(lambda).Symbol is IMethodSymbol symbol && symbol.Parameters.Length == 1 ? symbol.Parameters[0] : null;

        // Whether a lambda is one a chain, or a list's own search, is given: its parameter is an element.
        static bool IsChainLambda(IMethodSymbol lambda, CachedModel m)
        {
            var syntax = lambda.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax();
            if (!(syntax?.Parent is ArgumentSyntax argument) || !(argument.Parent?.Parent is InvocationExpressionSyntax call) || syntax.SyntaxTree != m.SyntaxTree)
                return false;
            return m.GetSymbolInfo(call).Symbol is IMethodSymbol method && (IsLinq(method) || IsCollection(method.ContainingType, "List"));
        }

        // ---- What the study learns: a chain over FindAll<T>() reads a query's rows ----

        void LearnChain(Facts f, InvocationExpressionSyntax call)
        {
            if (!(f.Model.GetSymbolInfo(call).Symbol is IMethodSymbol method) || !IsLinq(method) || method.ReducedFrom == null)
                return;
            // Once, at the chain's last call; a `foreach` over a chain is learned as the loop it is
            if (ChainSteps.Contains(method.Name) && call.Parent is MemberAccessExpressionSyntax up && up.Parent is InvocationExpressionSyntax next
                && f.Model.GetSymbolInfo(next).Symbol is IMethodSymbol more && IsLinq(more))
                return;
            if (call.Parent is ForEachStatementSyntax loop && loop.Expression == call)
                return;
            if (ChainOf(call, f.Model) is LinqChain chain)
                LearnRows(f, chain, null);
        }

        // ...and `FindAll<T>().Count` (FoundCounted)
        void LearnFoundCount(Facts f, MemberAccessExpressionSyntax m)
        {
            if (FoundCounted(m, f.Model) is LinqChain chain)
                LearnRows(f, chain, null);
        }

        void LearnRows(Facts f, LinqChain chain, FoundLoop found)
        {
            var source = FoundSource(chain.Source, f.Model, out _, out _);
            if (source == null || !(f.Model.GetSymbolInfo(source).Symbol is IMethodSymbol method) || !(method.TypeArguments[0] is INamedTypeSymbol type) || !IsIdentity(type) && !(type.IsValueType && IsComponent(type)))
                return;
            if (found == null)
            {
                found = new FoundLoop { Query = QueryOf(f, type, null, FindsInactive(source, f.Model)) };
            }
            var calls = chain.Steps.ToList();
            if (chain.End != null)
                calls.Add(chain.End);
            string end = chain.End == null ? "" : Written(StepName(chain.End, f.Model));
            bool best = end == "First" || end == "FirstOrDefault" || end == "Last" || end == "LastOrDefault";
            foreach (var call in calls)
            {
                // A sorted list holds the entities, and its keys are read through the World at each comparison
                if ((IsOrder(StepName(call, f.Model)) || IsThen(StepName(call, f.Model))) && !best)
                    continue;
                foreach (var row in ElementParameters(call, f.Model))
                {
                    f.Found[row] = found;
                    // A component struct's element is its value, read wherever the lambda names it
                    if (type.IsValueType && call.Under<IdentifierNameSyntax>().Any(id => id.Identifier.ValueText == row.Name && Same(f.Model.GetSymbolInfo(id).Symbol, row)))
                        found.Read = true;
                }
                // What a Select gives is no row (nor what SelectMany, Zip, Chunk, GroupBy and Join give)
                if (Changes(StepName(call, f.Model)))
                    break;
            }
        }

        // The name a row is written under: a chain's lambdas all name the loop's one row.
        string RowName(ISymbol variable) => renamed.TryGetValue(variable, out var name) ? name : variable.Name;

        // ---- Names ----

        // A name nothing the statement can name has, for a local the lowering writes.
        // `own`: the name is the code's own for what it names (a lambda's parameter), which is no other's
        string ChainName(string wanted, SyntaxNode at, bool own = false)
        {
            if (chainNames.TryGetValue((at, wanted), out var known))
                return known;
            string name = wanted;
            var member = (SyntaxNode)at.AncestorsAndSelf().OfType<MemberDeclarationSyntax>().FirstOrDefault() ?? at.SyntaxTree.GetRoot();
            if (!chainTaken.TryGetValue(member, out var taken))
                chainTaken[member] = taken = new HashSet<string>(StringComparer.Ordinal);
            // (one an element taken out has in the method's own lines: Lowerer.Data.Changed.cs, `Take`)
            dataNames.TryGetValue(member, out var kept);
            for (int n = 2; IsLanguages(name) || taken.Contains(name) || kept != null && kept.Contains(name) || code != null && code.Taken.Contains(name)
                 || !(own && name == wanted) && Declares(member, name) || model.LookupSymbols(at.SpanStart, name: name).Any(s => NamedBare(s)); n++)
                name = wanted + n;
            taken.Add(name);
            code?.Taken.Add(name);
            chainNames[(at, wanted)] = name;
            return name;
        }

        static bool Declares(SyntaxNode within, string name) => within.DescendantNodes().Any(n => DeclaresIt(n, name));

        static bool DeclaresIt(SyntaxNode n, string name) => n is VariableDeclaratorSyntax v && v.Identifier.ValueText == name || n is SingleVariableDesignationSyntax d && d.Identifier.ValueText == name
            || n is ForEachStatementSyntax f && f.Identifier.ValueText == name || n is ParameterSyntax p && p.Identifier.ValueText == name;

        // Whether a name alone reaches `symbol` in what is written: a field of an identity is its component's
        bool NamedBare(ISymbol symbol) =>
            !(symbol is IFieldSymbol || symbol is IPropertySymbol || symbol is IMethodSymbol) || symbol.IsStatic || code == null;

        // Whether the method's code is handed something under a name the C# doesn't have: its own component (`enemy` in
        // Enemy, where `FindAll<Enemy>().Count()` names no row), another of its entity's, its Transform, clock or World
        bool HandedAs(string name) => code != null
            && (code.Self != null && code.Self.Use != Access.None && code.Self.Name == name
                || code.Components.Any(b => b.Use != Access.None && b.Name == name)
                || code.Transform != Access.None && code.TransformName == name || code.Time && code.TimeName == name
                || code.World != Access.None && code.WorldName == name);

        // The loop's variable: the name the code gave the element (a lambda's parameter, the foreach's variable)
        // where nothing else the statement can name has it.
        string ElementName(string wanted, SyntaxNode at, IEnumerable<ISymbol> own, SyntaxNode body = null)
        {
            string name = wanted;
            for (int n = 2; IsLanguages(name) || HandedAs(name) || body != null && Declares(body, name)
                 || model.LookupSymbols(at.SpanStart, name: name).Any(s => NamedBare(s) && !own.Any(o => Same(o, s))); n++)
                name = wanted + n;
            return name;
        }

        // ---- Whether the loop may stand before its statement ----

        // Whether an assignment gives a new object one of its own fields, which changes nothing that was there:
        // `new Row { score = s }`, `new Dictionary<int, int> { [s] = 1 }` (and no property whose `set` runs code)
        bool SetsNew(AssignmentExpressionSyntax set) => set.Parent is InitializerExpressionSyntax { Parent: BaseObjectCreationExpressionSyntax _ }
            && model.GetSymbolInfo(set.Left).Symbol is ISymbol given && (given is IFieldSymbol || given is IPropertySymbol property && (IsAutoProperty(property) || property.DeclaringSyntaxReferences.Length == 0));

        // Whether a lambda only works a value out: no assignment, no call that changes or rolls, no lambda of its own.
        bool ChainQuiet(SyntaxNode body, bool lambdas = false)
        {
            foreach (var node in body.DescendantNodesAndSelf())
            {
                switch (node)
                {
                    case AnonymousFunctionExpressionSyntax _ when !lambdas:
                    case AssignmentExpressionSyntax set when !SetsNew(set):
                    case AwaitExpressionSyntax _:
                    case PrefixUnaryExpressionSyntax up when up.IsKind(SyntaxKind.PreIncrementExpression) || up.IsKind(SyntaxKind.PreDecrementExpression):
                    case PostfixUnaryExpressionSyntax down when down.IsKind(SyntaxKind.PostIncrementExpression) || down.IsKind(SyntaxKind.PostDecrementExpression):
                        return false;
                    // (`map.TryGetValue(x, out var has)` gives a local of the lambda's own a value)
                    case ArgumentSyntax argument when !argument.RefKindKeyword.IsKind(SyntaxKind.None) && !argument.RefKindKeyword.IsKind(SyntaxKind.InKeyword)
                        && !(argument.RefKindKeyword.IsKind(SyntaxKind.OutKeyword) && (argument.Expression is DeclarationExpressionSyntax || argument.Expression is IdentifierNameSyntax { Identifier: { ValueText: "_" } })):
                        return false;
                    case MemberAccessExpressionSyntax member when model.GetSymbolInfo(member).Symbol is IPropertySymbol rolled && rolled.IsStatic && rolled.ContainingType.Name == "Random":
                        return false;
                    case InvocationExpressionSyntax call:
                    {
                        if (!(model.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                            return false;
                        if (IsQuiet(method) || QuietLibrary(method) || ApiOf(method) is Api.FindAll or Api.TryGetComponent || SearchOf(method) == Search.All || IsPurr(method.ContainingType, "Found"))
                            break;
                        // A query of Unity's Physics asks the simulation's physics and changes nothing (one that
                        // writes a hit has an `out`, above): `Physics.OverlapSphere(...).Count(c => ...)`
                        if (IsUnityPhysics(method.ContainingType) && PhysicsQueries.Contains(method.Name) || IsUnityPhysics2D(method.ContainingType) && Physics2DQueries.Contains(method.Name))
                            break;
                        if (IsUnity(method.ContainingType) && method.ContainingType.Name == "Transform" && !TransformWrites.Contains(method.Name))
                            break;
                        var original = (method.ReducedFrom ?? method).OriginalDefinition;
                        if (original.DeclaringSyntaxReferences.Length == 0 || IsGenerated(original))
                            return false;
                        if (original.MethodKind == MethodKind.LocalFunction)
                        {
                            if (!LocalQuiet(original))
                                return false;
                            break;
                        }
                        if (Known(original) is Facts callee)
                        {
                            if (callee.World == Access.Write || callee.Transform == Access.Write || callee.Self != null && callee.Self.Use == Access.Write
                                || callee.Components.Any(b => b.Use == Access.Write) || callee.Entity || callee.Looks)
                                return false;
                            break;
                        }
                        // A function of plain values: what it is handed are copies, and it has no World to change
                        if (!original.IsStatic || !original.Parameters.All(p => (p.RefKind == RefKind.None || p.RefKind == RefKind.In)
                                && (p.Type.IsValueType && !IsPurr(p.Type, "World") && !IsPurr(p.Type, "Random") || p.Type.SpecialType == SpecialType.System_String)))
                            return false;
                        break;
                    }
                }
            }
            return true;
        }

        // A local function that writes nothing but its own locals, and calls only what changes nothing.
        readonly HashSet<ISymbol> quietAsked = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
        bool LocalQuiet(IMethodSymbol local)
        {
            if (!(local.DeclaringSyntaxReferences[0].GetSyntax() is LocalFunctionStatementSyntax lf) || lf.SyntaxTree != model.SyntaxTree || local.Parameters.Any(p => p.RefKind is RefKind.Ref or RefKind.Out))
                return false;
            if (!quietAsked.Add(local))
                return true; // (one that calls itself: what else it does is what is asked)
            try
            {
                return Writes(lf).All(w => model.GetSymbolInfo(Root(w)).Symbol is ISymbol s && s is ILocalSymbol && Inside(s, lf))
                    && lf.Under<InvocationExpressionSyntax>().All(c => ChainQuiet(c));
            }
            finally
            {
                quietAsked.Remove(local);
            }
        }

        // .NET's own that only work a value out: text's methods, a collection's searches, comparisons, a chain.
        static bool QuietLibrary(IMethodSymbol method)
        {
            var owner = (method.ReducedFrom ?? method).ContainingType;
            if (owner == null)
                return false;
            if (owner.SpecialType == SpecialType.System_String || IsLinq(method) || owner.SpecialType == SpecialType.System_Enum && method.IsStatic)
                return true;
            // The simulation's own math and what asks the World
            if (IsPurrApi(method))
                return method.IsStatic && (owner.Name == "Math" || owner.Name.EndsWith("Extensions", StringComparison.Ordinal))
                    || owner.Name == "World" && method.Name is "Has" or "Get" or "TryGet" or "HasPrevious" or "GetPrevious" or "Exists" or "Parent";
            if (owner.ContainingNamespace?.ToDisplayString() == "System.Collections.Generic")
                return method.Name is "Contains" or "IndexOf" or "LastIndexOf" or "ContainsKey" or "ContainsValue" or "Peek" or "TryPeek" or "TryGetValue" or "GetValueOrDefault"
                    or "Find" or "FindLast" or "FindIndex" or "FindLastIndex" or "FindAll" or "Exists" or "TrueForAll" or "BinarySearch" or "GetRange";
            if (owner.OriginalDefinition.SpecialType == SpecialType.System_Nullable_T)
                return true;
            return method.Name is "CompareTo" or "Equals" or "ToString" or "GetHashCode" && method.DeclaringSyntaxReferences.Length == 0
                || method.IsStatic && method.Name is "Parse" or "TryParse" && owner.ContainingNamespace?.ToDisplayString() == "System";
        }

        // The tests that stand before a chain on its line, which C# asks before it runs it: each with whether it
        // must hold. Null where the chain stands under what no loop can be written under.
        static List<(ExpressionSyntax Test, bool Holds)> Guards(SyntaxNode read, SyntaxNode within)
        {
            var guards = new List<(ExpressionSyntax, bool)>();
            for (var at = read; at != null && at != within; at = at.Parent)
            {
                switch (at.Parent)
                {
                    case BinaryExpressionSyntax both when both.Right == at && both.IsKind(SyntaxKind.LogicalAndExpression):
                        guards.Insert(0, (both.Left, true));
                        break;
                    case BinaryExpressionSyntax either when either.Right == at && either.IsKind(SyntaxKind.LogicalOrExpression):
                        guards.Insert(0, (either.Left, false));
                        break;
                    case ConditionalExpressionSyntax c when c.WhenTrue == at:
                        guards.Insert(0, (c.Condition, true));
                        break;
                    case ConditionalExpressionSyntax c when c.WhenFalse == at:
                        guards.Insert(0, (c.Condition, false));
                        break;
                    case BinaryExpressionSyntax b when b.Right == at && b.IsKind(SyntaxKind.CoalesceExpression):
                    case ConditionalAccessExpressionSyntax maybe when maybe.WhenNotNull == at:
                    case AnonymousFunctionExpressionSyntax _:
                    case SwitchExpressionArmSyntax _:
                        return null;
                }
            }
            return guards;
        }

        // Whether a line changes nothing but at its top (what it assigns, the call it makes): what it tests may
        // then be tested before it too.
        bool LineQuiet(SyntaxNode root) => root.ChildNodes().All(child => ChainQuiet(child, lambdas: true));

        // Whether an expression holds a chain that is a loop (not what a list says of itself).
        bool HoldsLoop(SyntaxNode e) =>
            e.DescendantNodesAndSelf().OfType<InvocationExpressionSyntax>().Any(call => model.GetSymbolInfo(call).Symbol is IMethodSymbol method && IsLinq(method)
                && ChainOf(call, model) is LinqChain chain && chain.End == call && ChainDirect(chain, peek: true) == null)
            || e.DescendantNodesAndSelf().OfType<MemberAccessExpressionSyntax>().Any(m => FoundCounted(m, model) != null);

        // `if (ready && items.Any(...)) ...` with no `else`: the loop under the test that stands before it, as a
        // person nests them, so that it runs only when C# runs it. False where the `if` is no such one.
        bool ChainIf(IfStatementSyntax i, int depth)
        {
            if (i.Else != null)
                return false;
            var tests = new List<ExpressionSyntax>();
            void flatten(ExpressionSyntax e)
            {
                if (Strip(e) is BinaryExpressionSyntax both && both.IsKind(SyntaxKind.LogicalAndExpression))
                {
                    flatten(both.Left);
                    flatten(both.Right);
                }
                else
                    tests.Add(e);
            }
            flatten(i.Condition);
            int first = tests.FindIndex(HoldsLoop);
            if (first <= 0 && tests.FindLastIndex(HoldsLoop) <= 0)
                return false;
            ChainIf(tests, i.Statement, depth);
            return true;
        }

        void ChainIf(List<ExpressionSyntax> tests, StatementSyntax body, int depth)
        {
            // The tests that stand before the first loop, then the loop's own test, then what stands after it
            int loop = tests.FindIndex(HoldsLoop);
            int count = loop < 0 ? tests.Count : loop == 0 ? (tests.Skip(1).Any(HoldsLoop) ? 1 : tests.Count) : loop;
            var before = new List<string>();
            var parts = new List<string>();
            for (int t = 0; t < count; t++)
            {
                var test = tests[t];
                string text = t == 0 ? WithAhead(test, before, () => Condition(test)) : Condition(test);
                bool whole = Strip(test) is BinaryExpressionSyntax either && (either.IsKind(SyntaxKind.LogicalOrExpression) || either.IsKind(SyntaxKind.CoalesceExpression))
                    || Strip(test) is ConditionalExpressionSyntax || Strip(test) is AssignmentExpressionSyntax;
                parts.Add(whole && count > 1 && !(test is ParenthesizedExpressionSyntax) ? "(" + text + ")" : text);
            }
            foreach (var line in before)
                Line(depth, line);
            string head = "if (" + string.Join(" && ", parts) + ")";
            if (count == tests.Count)
            {
                Embedded(head, body, depth);
                return;
            }
            Line(depth, head);
            Line(depth, "{");
            ChainIf(tests.Skip(count).ToList(), body, depth + 1);
            Line(depth, "}");
        }

        // What the statement does before `at` that could change what a chain reads, or be changed by it: null where
        // there is nothing.
        SyntaxNode ChangedBefore(SyntaxNode at, SyntaxNode within)
        {
            foreach (var node in within.DescendantNodesAndSelf())
            {
                if (node.SpanStart >= at.SpanStart || node.Span.Contains(at.Span))
                    continue;
                // What another chain reads is weighed where that chain is
                if (node.Ancestors().TakeWhile(a => a != within).Any(a => a is AnonymousFunctionExpressionSyntax))
                    continue;
                switch (node)
                {
                    case AssignmentExpressionSyntax set when !SetsNew(set):
                    case AwaitExpressionSyntax _:
                    case PrefixUnaryExpressionSyntax up when up.IsKind(SyntaxKind.PreIncrementExpression) || up.IsKind(SyntaxKind.PreDecrementExpression):
                    case PostfixUnaryExpressionSyntax down when down.IsKind(SyntaxKind.PostIncrementExpression) || down.IsKind(SyntaxKind.PostDecrementExpression):
                    case ArgumentSyntax argument when !argument.RefKindKeyword.IsKind(SyntaxKind.None) && !argument.RefKindKeyword.IsKind(SyntaxKind.InKeyword):
                    case ExpressionSyntax e when (e is InvocationExpressionSyntax || e is MemberAccessExpressionSyntax) && !ChainQuiet(e, lambdas: true) && !(e is MemberAccessExpressionSyntax held && held.Parent is InvocationExpressionSyntax):
                        return node;
                }
            }
            return null;
        }

        // ---- A chain where a value is read ----

        string ChainCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!IsLinq(method) && !IsListSearch(method))
                return null;
            if (method.ReducedFrom == null && IsLinq(method) && method.Name == "Range")
                return RefuseAt(call, "PCS0550", QueryUnread(call));
            if (method.ReducedFrom == null && IsLinq(method) && (method.Name == "Repeat" || method.Name == "Empty"))
                return RefuseAt(call, "PCS0550", method.Name == "Empty"
                    ? "`Enumerable.Empty<T>()` isn't supported in simulated code. Use `new List<T>()`."
                    : "`Enumerable.Repeat` isn't supported in simulated code. Use a loop: `for (int i = 0; i < count; i++) list.Add(value);`");
            if (method.ReducedFrom == null && IsLinq(method))
                return RefuseAt(call, "PCS0550", $"Call `{method.Name}` on the collection: `items.{method.Name}(...)`.");
            var chain = ChainOf(call, model);
            if (chain == null)
                return null;
            // A step the simulation writes no loop for is said first: taking the chain at once would not help it
            if (chain.Steps.FirstOrDefault(step => !(StepName(step, model) is "Where" or "Select" or "AsEnumerable") && !IsOrder(StepName(step, model))
                    && !WrittenSteps.Contains(StepName(step, model))) is SyntaxNode unwritten)
                return RefuseAt(unwritten, "PCS0550", NoLoopFor(unwritten));
            // `foreach (var (name, points) in score.OrderBy(...))`: a loop over a query takes its item whole
            if (call.Parent is ForEachVariableStatementSyntax apart && apart.Expression == call && ChainLooped(chain))
            {
                // (A dictionary's entries can't be kept in a list, as a sort needs them)
                if ((chain.End != null || chain.Steps.Any(step => IsOrder(StepName(step, model)))) && EntryRefused(model.GetForEachStatementInfo(apart).ElementType, call) is string entry)
                    return RefuseAt(call, "PCS0300", entry);
                var part = (model.GetForEachStatementInfo(apart).ElementType as INamedTypeSymbol) is not INamedTypeSymbol item ? null
                    : item.IsTupleType ? item.TupleElements[0].Name : item.Name == "KeyValuePair" ? "Key" : null;
                return RefuseAt(apart.Variable, "PCS0550", $"A loop over a query can't take each item apart with `{Short(apart.Variable)}` in simulated code. "
                    + $"Name the item: `foreach (var item in {Short(call)})`, and read its parts" + (part == null ? "." : $", like `item.{part}`."));
            }
            if (chain.End == null)
                return RefuseAt(call, "PCS0550", QueryUnread(call));
            // (What a group keeps in place of its rows, Lowerer.Linq.Group.Kept.cs)
            if (GroupRead(chain, call) is string kept)
                return kept;
            // What a list says of itself, with no loop
            if (ChainDirect(chain) is string direct)
                return direct;
            // (A chain over a group inside the groups' loop is a loop inside it, Lowerer.Linq.Group.cs)
            if (GroupCall(chain, call) is string grouped)
                return grouped;
            return ChainAhead(chain, call);
        }

        // `FindAll<T>().Count`, written as the count of its rows (FoundCounted). Null for any other member.
        string FoundCount(MemberAccessExpressionSyntax m) =>
            FoundCounted(m, model) is LinqChain chain ? ChainAhead(chain, m) : null;

        // A chain whose loop goes before the line (`ahead`), and the name of what it works out, which the line reads.
        // `call` is the chain's end: its call, or `FindAll<T>().Count`. A chain with no end is taken as a list of its rows.
        string ChainAhead(LinqChain chain, ExpressionSyntax call)
        {
            // (One that is all a lambda gives, `lines => lines.Sum(l => l.count)`, is the whole of what is written here)
            if (call.AncestorsAndSelf().TakeWhile(a => a != aheadIn).Any(a => a is AnonymousFunctionExpressionSyntax || a is QueryBodySyntax))
                return RefuseAt(call, "PCS0550", $"`{Short(call)}` is a query inside another query. Use two nested `foreach` loops, or move it to a method.");
            if (ahead == null)
                return RefuseAt(call, "PCS0550", $"`{Short(call)}` can't run here. Store it on the line before: `var found = {Short(call)};`. For a loop condition, compute it inside the loop and `break`.");
            var guards = Guards(call, aheadIn);
            if (guards == null)
                return RefuseAt(call, "PCS0550", $"`{Short(call)}` can't run under `??`, `?.` or a `switch` expression. Use an `if` and store the result in a local on the line before.");
            if (guards.Count > 0 && !LineQuiet(aheadIn))
                return RefuseAt(call, "PCS0550", $"`{Short(call)}` runs only sometimes, and this line also changes something. Use an `if` and store the result in a local on the line before.");
            if (ChangedBefore(call, aheadIn) is SyntaxNode changed)
                return RefuseAt(call, "PCS0550", $"`{Short(changed)}` may change what `{Short(call)}` reads. Store one of them in a local on the line before.");
            // What the chain reads is read before the line: it may change nothing the line reads before it (its source,
            // and what its steps and its end are handed: `Take(n)`, `Concat(other)`, `Contains(x)`)
            var unquiet = new[] { chain.Source }.Concat(chain.Steps.OfType<InvocationExpressionSyntax>().Append(chain.End).Where(c => c != null).SelectMany(c => c.ArgumentList.Arguments).Select(a => a.Expression)
                    .Where(a => !(Strip(a) is LambdaExpressionSyntax) && !SortComparer(a)))
                .FirstOrDefault(part => !ChainQuiet(part, lambdas: true));
            if (unquiet != null)
                return RefuseAt(unquiet, "PCS0550", $"`{Short(unquiet)}` may change something, so it can't run inside a query. Store it in a local on the line before.");
            string into = ChainName(IntoName(chain.Counted ? "Count" : chain.End == null ? "ToList" : EndName(chain.End, model)), call);
            if (aheadMade.Contains(call))
                return into;
            bool taken = chain.End == null && !chain.Counted, wasQuiet = quietList;
            quietList |= taken;
            var lines = ChainLines(chain, into, null, call, list: taken);
            quietList = wasQuiet;
            if (lines == null)
                return "default";
            // What may be missing and was kept before the statement so far stays before the loop
            if (keptFirst != null && keptFirst.Count > 0)
            {
                ahead.AddRange(keptFirst);
                keptFirst.Clear();
            }
            aheadMade.Add(call);
            if (guards.Count == 0)
            {
                ahead.AddRange(lines);
                return into;
            }
            // Under the tests that stand before it: what the loop works out starts as nothing found, and the loop
            // runs where C# runs it. The line then asks the tests again, which change nothing
            var tests = new List<string>();
            foreach (var (test, holds) in guards)
            {
                string text = Condition(test);
                bool whole = Strip(test) is BinaryExpressionSyntax || Strip(test) is ConditionalExpressionSyntax || Strip(test) is IsPatternExpressionSyntax;
                tests.Add(holds ? (whole && guards.Count > 1 && !(test is ParenthesizedExpressionSyntax) ? "(" + text + ")" : text) : Not(text));
            }
            int loop = lines.FindIndex(line => line.StartsWith("foreach ", StringComparison.Ordinal) || line.StartsWith("for ", StringComparison.Ordinal));
            bool starts(string line, int at) => at < loop && line.StartsWith("mut ", StringComparison.Ordinal);
            ahead.AddRange(lines.Where(starts));
            ahead.Add("if (" + string.Join(" && ", tests) + ")");
            ahead.Add("{");
            ahead.AddRange(lines.Where((line, at) => !starts(line, at)).Select(line => "    " + line));
            ahead.Add("}");
            return into;
        }

        static string Short(SyntaxNode node) => Short(node.ToString());

        static string Short(string code)
        {
            string text = string.Join(" ", code.Split(new[] { ' ', '\t', '\r', '\n' }, StringSplitOptions.RemoveEmptyEntries));
            return text.Length > 60 ? text.Substring(0, 57) + "..." : text;
        }

        static string IntoName(string end)
        {
            switch (end)
            {
                case "Count": case "LongCount": return "count";
                case "Average": return "average";
                case "Single": case "SingleOrDefault": return "single";
                case "ElementAt": case "ElementAtOrDefault": return "element";
                case "ToDictionary": return "byKey";
                case "ToHashSet": return "unique";
                case "Aggregate": return "result";
                case "Any": return "any";
                case "All": return "all";
                case "Sum": return "sum";
                case "Min": case "MinBy": return "least";
                case "Max": case "MaxBy": return "greatest";
                case "First": case "FirstOrDefault": return "first";
                case "Last": case "LastOrDefault": return "last";
                case "Contains": return "has";
                case "SequenceEqual": return "same";
                default: return "list";
            }
        }

        // `var n = xs.Count(...);`: the declared local is what the loop counts into. False where the statement is
        // no such declaration.
        bool ChainDeclared(LocalDeclarationStatementSyntax d, int depth)
        {
            if (d.Declaration.Variables.Count != 1 || d.Declaration.Variables[0].Initializer == null)
                return false;
            var v = d.Declaration.Variables[0];
            if (!(ChainOf(v.Initializer.Value, model) is LinqChain chain) || chain.End == null || ChainDirect(chain, peek: true) != null
                || !(model.GetDeclaredSymbol(v) is ILocalSymbol local) || !Same(local.Type, model.GetTypeInfo(chain.End).Type)
                || IsLanguages(local.Name) || code != null && (code.Aliases.ContainsKey(local) || code.Lookups.ContainsKey(local)))
                return false;
            From(d);
            var lines = ChainLinesFirst(chain, v.Identifier.ValueText, chain.End, declared: local);
            foreach (var line in lines ?? Enumerable.Empty<string>())
                Line(depth, line);
            return true;
        }

        // ---- A chain a `foreach` goes through: the loop is the chain's ----

        // Whether a `foreach` over a chain is written here: over the chain itself, or over the list it is made into.
        bool ChainLooped(LinqChain chain) =>
            chain.End == null || (EndName(chain.End, model) == "ToList" || EndName(chain.End, model) == "ToArray") && LambdaOf(chain.End) == null;

        // `each` and `first`: the element's name and what the body begins with, of `foreach (var (a, b) in ...)`
        void ChainForeach(CommonForEachStatementSyntax fe, LinqChain chain, int depth, string each = null, Action<int> first = null)
        {
            var lines = new List<string>();
            var one = fe as ForEachStatementSyntax;
            string wanted = one?.Identifier.ValueText ?? each;
            // A list the code asks for (the loop's body may change what the chain reads), and a sorted chain, are a
            // list first, which the loop then goes through
            bool sorted = chain.Steps.Any(step => IsOrder(StepName(step, model)));
            // (and one that joins two sources, whose loop is written twice: Lowerer.Linq.Steps.cs; or whose loop's lines
            // are run once more, Lowerer.Linq.Many.cs. A loop inside the chain's is the `foreach`'s too, where its body
            // has no `break` of its own)
            bool joined = chain.Steps.Any(step => Spread(StepName(step, model))) && !Nested(chain, fe);
            // (The groups of a GroupBy: the grouping, then the loop over them, Lowerer.Linq.Group.cs)
            if (GroupForeach(fe, chain, depth, each, first))
                return;
            // (a sort with steps after it, the sorted list first and the loop over it with them: Lowerer.Linq.Query.cs)
            var (head, tail) = chain.End == null && sorted ? Staged(chain, true) : default;
            if (head != null)
            {
                string sortedList = ChainName(wanted + "Sorted", fe);
                var made = ChainLines(head, sortedList, null, fe.Expression, list: true);
                if (made == null)
                    return;
                foreach (var line in made)
                    Line(depth, line);
                tail.Made = sortedList;
                chain = tail;
            }
            else if (chain.End != null || sorted || joined)
            {
                string list = ChainName(wanted + (sorted ? "Sorted" : "Items"), fe);
                var sourceType = chain.Source == null ? null : HandedType(chain.Source) ?? model.GetTypeInfo(chain.Source).Type;
                // A list read as a list is one copy
                var made = chain.Steps.Count == 0 && (IsCollection(sourceType, "List") || sourceType is IArrayTypeSymbol) && FoundSource(chain.Source, model, out _, out _) == null
                    ? new List<string> { "var " + list + " = " + Expression(chain.Source) + ";" }
                    : ChainLinesFirst(chain, list, fe.Expression, list: chain.End == null);
                if (made == null)
                    return;
                foreach (var line in made)
                    Line(depth, line);
                if (first == null)
                {
                    Embedded("foreach (var " + wanted + " in " + list + ")", fe.Statement, depth);
                    return;
                }
                Line(depth, "foreach (var " + wanted + " in " + list + ")");
                Line(depth, "{");
                Body(depth + 1);
                Line(depth, "}");
                return;
            }
            var element = ChainOpen(chain, lines, wanted, fe.Expression, one == null ? null : model.GetDeclaredSymbol(one), fe.Statement);
            if (element == null)
                return;
            // The loops inside the chain's, each closed after the body (Lowerer.Linq.Many.cs)
            int inner = Opened(lines, opened);
            // (The groups' loop's lines are written: a chain over a group in the body is the body's own)
            groupLines = null;
            foreach (var line in lines)
                Line(depth, line);
            Body(depth + 1 + inner);
            for (int i = inner; i > 0; i--)
                Line(depth + i, "}");
            Line(depth, "}");

            void Body(int inside)
            {
                first?.Invoke(inside);
                if (fe.Statement is BlockSyntax block)
                    Statements(block.Statements, inside);
                else
                    Statement(fe.Statement, inside);
            }
        }

        // A chain's lines where they stand alone, with those of a list one of its sources is made into before them
        // (`a.Concat(b.Where(...).ToList())`). Null where it is refused.
        List<string> ChainLinesFirst(LinqChain chain, string into, ExpressionSyntax at, bool list = false, ILocalSymbol declared = null)
        {
            var first = new List<string>();
            List<string> lines = null;
            WithAhead(at, first, () =>
            {
                lines = ChainLines(chain, into, declared, at, list);
                return "";
            });
            return lines == null ? null : first.Concat(lines).ToList();
        }

        static bool IsOrder(string step) => step == "OrderBy" || step == "OrderByDescending";

        // ---- What a list says of itself: no loop ----

        string ChainDirect(LinqChain chain, bool peek = false)
        {
            // LINQ's `Contains` on a property that hands on a set or a list: the collection's own, which C# runs in its
            // place (a set's looks the value up; Identity.Properties)
            if (chain.Steps.Count == 0 && chain.End?.ArgumentList.Arguments.Count == 1 && StepName(chain.End, model) == "Contains"
                && HandedType(chain.Source) is ITypeSymbol handed && (IsCollection(handed, "HashSet") || IsCollection(handed, "List")))
                return peek ? "" : Expression(chain.Source) + (IsCollection(handed, "HashSet") ? ".Has(" : ".Contains(") + Expression(chain.End.ArgumentList.Arguments[0].Expression) + ")";
            if (chain.Steps.Count > 0 || chain.End == null || chain.End.ArgumentList.Arguments.Count > 0 && !(StepName(chain.End, model) is "ElementAt" or "ElementAtOrDefault"))
                return null;
            // What Unity's spelling of every one of an identity hands back is an array to C#, and none here: a loop
            if (FoundSource(chain.Source, model, out _, out _) != null)
                return null;
            var type = HandedType(chain.Source) ?? model.GetTypeInfo(chain.Source).Type;
            // (A group of a GroupBy is its rows' list: Lowerer.Linq.Group.cs)
            bool list = IsCollection(type, "List") || IsGroup(type), counted = list || type is IArrayTypeSymbol || IsCollection(type, "HashSet") || IsCollection(type, "Dictionary");
            string name = StepName(chain.End, model);
            string source() => peek ? "" : Expression(chain.Source);
            if (MoreDirect(chain, name, list || type is IArrayTypeSymbol, counted, peek) is string more)
                return more;
            switch (name)
            {
                case "Count" when IsQueue(type) || IsStack(type): return source() + ".Count()";
                case "Any" when IsQueue(type) || IsStack(type): return "(" + source() + ".Count() > 0)";
                case "Count" when counted: return source() + ".count";
                case "Any" when counted: return "(" + source() + ".count > 0)";
                case "First" when (list || type is IArrayTypeSymbol) && IsPlace(chain.Source) && Calm(chain.Source):
                case "FirstOrDefault" when (list || type is IArrayTypeSymbol) && IsPlace(chain.Source) && Calm(chain.Source):
                    return source() + "[0]";
                case "Last" when (list || type is IArrayTypeSymbol) && IsPlace(chain.Source) && Calm(chain.Source):
                case "LastOrDefault" when (list || type is IArrayTypeSymbol) && IsPlace(chain.Source) && Calm(chain.Source):
                    return peek ? "" : source() + "[" + source() + ".count - 1]";
                // A list read as a list is a copy where it is kept: the simulation's lists are values
                case "ToList" when list && !(chain.End.Parent is CommonForEachStatementSyntax): return source();
                // (An array with no length said is a list too: `text.Split(',').ToList()`)
                case "ToList" when type is IArrayTypeSymbol { Rank: 1 } && !IsFixedArray(chain.Source) && !(chain.End.Parent is CommonForEachStatementSyntax): return source();
            }
            return null;
        }

        // ---- The loop ----

        // Opens a chain's loop: its `foreach` line, `{`, and each step's lines. Gives the element that reaches the
        // end of the steps (the sorted key, where there is one, is the caller's), or null where it is refused.
        // `key`: the local a sort's key is worked out into for each row, where the chain is read for its first
        // (its best row); with none, a sort stands last, and the caller sorts the list the loop makes.
        Element ChainOpen(LinqChain chain, List<string> lines, string wanted, SyntaxNode at, ISymbol variable = null, SyntaxNode body = null, string key = null)
        {
            var steps = chain.Steps.Where(step => StepName(step, model) != "AsEnumerable").ToList();
            var loop = new OpenLoop();
            foreach (var step in chain.Steps)
            {
                string name = StepName(step, model);
                if (name != "Where" && name != "Select" && name != "AsEnumerable" && !IsOrder(name))
                {
                    // SelectMany, Zip, Chunk, Append, Except and the rest (Lowerer.Linq.Many.cs)
                    if (ManyStep(chain, step, name, chain.Steps.IndexOf(step)) is bool many)
                    {
                        if (!many)
                            return null;
                        continue;
                    }
                    // Take, Skip, Distinct, Reverse, ThenBy, Concat and the rest (Lowerer.Linq.Steps.cs)
                    if (!MoreStep(chain, step, name))
                        return null;
                    continue;
                }
                if (IsOrder(name) && chain.Steps.Count(other => IsOrder(StepName(other, model))) > 1)
                {
                    RefuseAt(step, "PCS0550", "A query can only be sorted once in simulated code. Use `.ToList()` and `Sort` with a comparison that checks both keys.");
                    return null;
                }
                if (IsOrder(name) && key == null && chain.Steps.Skip(chain.Steps.IndexOf(step) + 1).Any(later => !IsThen(StepName(later, model))))
                {
                    RefuseAt(step, "PCS0550", $"Move `{name}` to the end of the query, or use `.ToList()` and `Sort`.");
                    return null;
                }
            }
            foreach (var step in steps)
                if (TakesLambda(StepName(step, model)) && !StepValid(step))
                    return null;
            // A local each of two lambdas has one of its own of (`out var has`): the loop has both
            foreach (var single in steps.Select(StepBody).Append(chain.End == null ? null : LambdaOf(chain.End)?.Body).Where(n => n != null).SelectMany(n => n.DescendantNodesAndSelf()).OfType<SingleVariableDesignationSyntax>())
            {
                string declared = single.Identifier.ValueText;
                if (model.GetDeclaredSymbol(single) is ILocalSymbol local && !renamed.ContainsKey(local)
                    && single.FirstAncestorOrSelf<MemberDeclarationSyntax>() is MemberDeclarationSyntax member && member.DescendantNodes().Any(n => n != single && DeclaresIt(n, declared)))
                    renamed[local] = ChainName(declared, single);
            }

            var element = new Element();
            var sourceType = chain.Made != null || chain.Source == null ? null : HandedType(chain.Source) ?? model.GetTypeInfo(chain.Source).Type;
            string source, each = null, group = null;
            bool parallel = false, indexed = false;
            var rows = code != null && chain.Made == null && chain.Source != null ? FoundSource(chain.Source, model, out parallel, out indexed) : null;
            var parameters = new List<ISymbol>();
            // The lambdas before a Select name the source's own elements; the end's lambda too, where no Select stands
            // (nor another step that makes the element another: SelectMany, Zip, Chunk)
            int selects = steps.FindIndex(step => Changes(StepName(step, model)));
            if (variable != null && selects < 0)
                parameters.Add(variable);
            for (int i = 0; i < steps.Count && (selects < 0 || i <= selects); i++)
                if (StepParameter(steps[i]) is ISymbol named && !parameters.Contains(named, SymbolEqualityComparer.Default))
                    parameters.Add(named);
            if (selects < 0 && chain.End != null && LambdaOf(chain.End) is LambdaExpressionSyntax last && ParameterOf(last, model) is IParameterSymbol ended)
                parameters.Add(ended);
            string first = parameters.FirstOrDefault(p => !(p is ILocalSymbol))?.Name;
            // The source's own element, by the first lambda's name. Where a Select after it gives what `wanted` names,
            // and each before that a value of its own, one name is one local (`all.Select(p => p % 2).GroupBy(p => p)`)
            var held = new HashSet<string>(StringComparer.Ordinal);
            if (selects >= 0 && wanted != null)
                held.Add(wanted);
            string sourced(string other)
            {
                string name = ElementName(selects < 0 && wanted != null ? wanted : first ?? other, at, parameters, body);
                name = held.Contains(name) ? ChainName(name, at) : name;
                held.Add(name);
                return name;
            }
            if (chain.GroupRows != null)
            {
                // The groups a GroupBy made, each by its place: its rows' list there, its key there (Lowerer.Linq.Group.cs)
                source = null;
                group = sourced("group");
                element.Name = chain.GroupRows + "[" + group + "]";
                groupKeyText[element.Name] = chain.GroupKeys + "[" + group + "]";
            }
            else if (chain.Made != null)
            {
                // The sorted list a step before made (Lowerer.Linq.Query.cs, `Staged`)
                source = chain.Made;
                element.Name = sourced("item");
            }
            else if (rows != null)
            {
                var type = (model.GetSymbolInfo(rows).Symbol as IMethodSymbol)?.TypeArguments[0] as INamedTypeSymbol;
                var query = type == null ? null : code.Queries.FirstOrDefault(q => q.Tag == null && Same(q.Type, type) && q.Inactive == FindsInactive(rows, model) && !q.Owned);
                if (query == null)
                {
                    RefuseAt(rows, "PCS0525", $"`FindAll<{type?.Name}>()` needs a class that derives from SimulatedIdentity, and `{type?.Name}` doesn't.");
                    return null;
                }
                if (parallel || indexed)
                {
                    RefuseAt(chain.Source, "PCS0550", "`Parallel()` and `Indexed()` only work directly in a `foreach`. Remove them from this query.");
                    return null;
                }
                // Unity's own search costs here what it costs in a loop, and says so (Identity.Tags, `SearchCost`)
                if (model.GetSymbolInfo(rows).Symbol is IMethodSymbol searched && SearchOf(searched) == Search.All)
                    SearchCost(rows, searched, false, type.Name, chained: true);
                string camelName = char.ToLowerInvariant(type.Name[0]) + type.Name.Substring(1);
                element.Name = sourced(camelName);
                // A `foreach` over the chain that waits goes over the entities kept as it starts (Identity.Entities,
                // `KeptLoop`); its steps are still each row's own, tested when the loop comes to it, as LINQ's are
                if (body != null && WaitsInside(body))
                {
                    source = ChainName(element.Name + "Kept", at);
                    Report(rows, "PCS0917", KeptHint("`" + type.Name + "`s"));
                    lines.Add("mut List<" + TypeName(type, at) + "> " + source + " = [];");
                    lines.Add("foreach (var " + element.Name + " in " + query.Name + ") " + source + ".Add(" + element.Name + ".entity);");
                }
                else
                {
                    source = query.Name;
                    element.Row = true;
                }
            }
            else if (Strip(chain.Source) is MemberAccessExpressionSyntax part && model.GetSymbolInfo(part).Symbol is IPropertySymbol view && IsCollection(view.ContainingType, "Dictionary")
                && (view.Name == "Keys" || view.Name == "Values"))
            {
                // A dictionary's keys or values: its entries, each read for the one
                source = Expression(part.Expression);
                each = ChainName("entry", at);
                element.Name = each + (view.Name == "Keys" ? ".key" : ".value");
            }
            else
            {
                if (!ChainSource(chain.Source, sourceType))
                    return null;
                // (`Enumerable.Range(a, n)` is a `for` of its own, ChainHeader)
                source = RangeOf(chain.Source) != null ? null : Listed(chain.Source);
                element.Name = sourced("item");
            }
            foreach (var parameter in parameters)
                renamed[parameter] = element.Name;

            // `foreach (var item in source)`, or a `for` over a queue, a stack, a list from its end, a range; the groups'
            // places
            if (group != null)
                GroupHeader(chain, lines, group, body, loop);
            else
                ChainHeader(chain, chain.Source, lines, source, each ?? element.Name, each != null || element.Row, body, loop);
            for (int i = 0; i < steps.Count; i++)
            {
                var step = steps[i];
                var parameter = StepParameter(step);
                // A sorted list's key is the caller's, of what the list holds
                if (IsOrder(StepName(step, model)) && key == null)
                    continue;
                if (parameter != null && !renamed.ContainsKey(parameter))
                    renamed[parameter] = element.Name;
                // A query's `let`: a local of the loop, where what the loop works out after it names it
                if (step is LetClauseSyntax let)
                {
                    var later = steps.Skip(i + 1).Where(s => key != null || !(IsOrder(StepName(s, model)) || IsThen(StepName(s, model)))).Select(StepBody)
                        .Concat(chain.End?.ArgumentList.Arguments.Select(a => a.Expression) ?? Enumerable.Empty<ExpressionSyntax>());
                    if (Names(model.GetDeclaredSymbol(let), later))
                        LetLine(let, lines);
                    continue;
                }
                // SelectMany, Zip, Chunk, Append, Union, Except and the rest (Lowerer.Linq.Many.cs)
                if (ManyLines(chain, steps, i, ref element, lines, loop, wanted))
                    continue;
                // Take, Skip, TakeWhile, SkipWhile, Distinct, ThenBy's key (Lowerer.Linq.Steps.cs)
                if (MoreStepLines(step, StepName(step, model), element, lines, key, loop))
                    continue;
                string value = Expression(StepBody(step));
                if (IsOrder(StepName(step, model)))
                {
                    lines.Add("    var " + key + " = " + Keyed(step, value) + ";");
                    continue;
                }
                if (StepName(step, model) == "Where")
                {
                    lines.Add("    if (" + Not(value) + ") continue;");
                    continue;
                }
                // What a Select gives is the element from here on: named as the code names it next
                bool lastSelect = !steps.Skip(i + 1).Any(later => Changes(StepName(later, model)));
                if (i == steps.Count - 1 && wanted == null && (chain.End == null || LambdaOf(chain.End) == null))
                {
                    element = new Element { Name = Simple(value) ? value : "(" + value + ")", Inline = value };
                    continue;
                }
                var next = steps.Skip(i + 1).Select(later => StepParameter(later)).FirstOrDefault(p => p != null)
                    ?? (lastSelect && chain.End != null && LambdaOf(chain.End) is LambdaExpressionSyntax endLambda ? ParameterOf(endLambda, model) : null);
                string after = next?.Name ?? LastName(StepBody(step)) ?? "value";
                string selected = lastSelect && wanted != null ? wanted : ChainName(after, step, own: next != null && !held.Contains(after));
                held.Add(selected);
                // (a new collection, `[s: s * 2]`, doesn't say what it is)
                lines.Add("    " + (value.StartsWith("[", StringComparison.Ordinal) ? TypeName(model.GetTypeInfo(StepBody(step)).Type, step) : "var") + " " + selected + " = " + value + ";");
                element = new Element { Name = selected };
            }
            opened = loop;
            return element;
        }

        static ExpressionSyntax LambdaBody(LambdaExpressionSyntax lambda) =>
            lambda.Body is ExpressionSyntax e ? e
            : lambda.Body is BlockSyntax block && block.Statements.Count == 1 && block.Statements[0] is ReturnStatementSyntax only ? only.Expression : null;

        static bool Simple(string text) => text.All(c => char.IsLetterOrDigit(c) || c == '_' || c == '.');

        // `!(test)`, as a person writes it.
        static string Not(string test)
        {
            bool whole = test.Length > 1 && test[0] == '(' && Closes(test, 0) == test.Length - 1;
            // A name, or a call on one: nothing at its top to bind looser than `!`
            bool name = test.Length > 0 && (char.IsLetter(test[0]) || test[0] == '_') && test.IndexOf('"') < 0 && Top(test);
            if (test.StartsWith("!", StringComparison.Ordinal) && (test.Substring(1).All(c => char.IsLetterOrDigit(c) || c == '_' || c == '.') || test[1] == '(' && Closes(test, 1) == test.Length - 1))
                return test.Substring(1);
            return whole || name ? "!" + test : "!(" + test + ")";
        }

        // Whether `text` has no space outside its brackets: one operand.
        static bool Top(string text)
        {
            int depth = 0;
            foreach (char c in text)
            {
                if (c == '(' || c == '[') depth++;
                else if (c == ')' || c == ']') depth--;
                else if (c == ' ' && depth == 0) return false;
            }
            return true;
        }

        static int Closes(string text, int open)
        {
            int depth = 0;
            for (int i = open; i < text.Length; i++)
            {
                if (text[i] == '(') depth++;
                else if (text[i] == ')' && --depth == 0) return i;
            }
            return -1;
        }

        bool ChainLambda(InvocationExpressionSyntax step, LambdaExpressionSyntax lambda)
        {
            string name = StepName(step, model);
            if (lambda == null && step.ArgumentList.Arguments.Count == 2 && IsComparer(model.GetTypeInfo(step.ArgumentList.Arguments[1].Expression).Type))
            {
                RefuseAt(step.ArgumentList.Arguments[1], "PCS0550", name is "OrderBy" or "OrderByDescending" or "ThenBy" or "ThenByDescending" ? ChainComparerRefused(step, name)
                    : $"`{name}` can't take this comparer in simulated code. Remove it and sort by a field: `{name}(x => x.hp)`.");
                return false;
            }
            if (lambda == null || ParameterOf(lambda, model) == null)
            {
                RefuseAt(step, "PCS0550", step.ArgumentList.Arguments.Count == 1 && !(Strip(step.ArgumentList.Arguments[0].Expression) is LambdaExpressionSyntax)
                    ? $"`{name}` needs a lambda: `{name}(item => {step.ArgumentList.Arguments[0].Expression}(item))`."
                    : $"`{name}` needs a lambda with one parameter: `{name}(item => ...)`. If you need the index, use a `for` loop.");
                return false;
            }
            if (LambdaBody(lambda) == null)
            {
                RefuseAt(lambda, "PCS0550", $"`{name}` needs a single-expression lambda. Move the block to a method and write `item => ...`.");
                return false;
            }
            // A chain in a chain's lambda: a loop for each row of another
            var inner = lambda.Body.DescendantNodesAndSelf().OfType<InvocationExpressionSyntax>()
                .FirstOrDefault(c => model.GetSymbolInfo(c).Symbol is IMethodSymbol m && IsQuery(m) && !OverGroup(c));
            if (inner != null)
            {
                RefuseAt(inner, "PCS0550", $"`{Short(inner)}` is a query inside `{name}`. Use two nested `foreach` loops, or move it to a method.");
                return false;
            }
            if (!ChainQuiet(lambda.Body, lambdas: GroupsIn(lambda.Body)))
            {
                // A sort by a roll is a shuffle (Linq.Compare)
                if (ShuffleRefused(step, name, lambda) is string shuffle)
                {
                    RefuseAt(lambda, "PCS0550", shuffle);
                    return false;
                }
                RefuseAt(lambda, "PCS0550", DevicesInChain(lambda.Body, $"`{name}`'s lambda") ?? $"The lambda in `{name}` changes something, which a query can't do in simulated code. Use a loop: `foreach (var item in ...) {{ ... }}`");
                return false;
            }
            return true;
        }

        static string StepAdvice(string step)
        {
            switch (step)
            {
                case "GroupJoin": return "Use two nested `foreach` loops.";
                case "TakeLast": return "Use `var found = ... .ToList();` and `for (int i = Math.Max(0, found.Count - n); i < found.Count; i++)`.";
                case "SkipLast": return "Use `var found = ... .ToList();` and `for (int i = 0; i < found.Count - n; i++)`.";
                default: return "Use a loop: `foreach (var item in ...) { ... }`.";
            }
        }

        // Whether a chain can go through `source`: said where it can't.
        bool ChainSource(ExpressionSyntax source, ITypeSymbol type)
        {
            // A property that hands on a field of the class is the field (Identity.Properties)
            type = HandedType(source) ?? type;
            if (IsCollection(type, "List") || type is IArrayTypeSymbol || IsCollection(type, "HashSet") || IsCollection(type, "Dictionary") || type?.SpecialType == SpecialType.System_String
                || type is INamedTypeSymbol query && IsPurr(query, "Query") || IsGroup(type))
                return true;
            // A queue from its first element, a stack from its top, as a `foreach` over one goes (ChainHeader)
            if (IsQueue(type) || IsStack(type))
            {
                if (IsPlace(source) && Calm(source))
                    return true;
                RefuseAt(source, "PCS0550", $"Store this {type.Name} in a local before running a query on it.");
                return false;
            }
            // (Its numbers are worked out once, before its loop, as C# works them out where the chain is made)
            if (RangeOf(source) != null)
                return true;
            // `Enum.GetValues(typeof(Kind))`, cast to the enum by the step after it (Lowerer.Arrays.Whole.cs)
            if (EveryValue(source, model) != null)
                return true;
            // Enumerable's own makers (`Repeat`, `Empty`) say what to write in their place (ChainCall)
            if (Strip(source) is InvocationExpressionSyntax made && model.GetSymbolInfo(made).Symbol is IMethodSymbol maker && IsLinq(maker) && maker.ReducedFrom == null)
            {
                ChainCall(made, maker);
                return false;
            }
            // (A property that does more than hand on a field: said of it, Identity.Properties)
            if (PropertyRefused(source))
                return false;
            // A step of LINQ's the simulation writes no loop for, by its name
            if (Strip(source) is InvocationExpressionSyntax unbuilt && model.GetSymbolInfo(unbuilt).Symbol is IMethodSymbol step && IsLinq(step) && step.ReducedFrom != null)
            {
                RefuseAt(unbuilt, "PCS0550", NoLoopFor(unbuilt));
                return false;
            }
            RefuseAt(source, "PCS0550", $"A query can't read `{Short(source)}`, which is {(type == null ? "an unknown type" : An(type.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat)))}. Copy it into a List first, or use a loop.");
            return false;
        }

        // The lines that work a chain's result out into `into`, a local they declare: its type's start, the loop,
        // and what follows the loop. `declared` is the local the code itself declares for it, where it does. Null
        // where the chain is refused.
        List<string> ChainLines(LinqChain chain, string into, ILocalSymbol declared, SyntaxNode at, bool list = false)
        {
            // The groups of a GroupBy, then the chain after it over them (Lowerer.Linq.Group.cs). The lines a chain over
            // a group goes into are the groups' loop's while it is written, and no other's after
            var (saved, made) = (groupLines, groupMade);
            try
            {
                if (chain.Steps.Any(step => StepName(step, model) == "GroupBy"))
                    return GroupWrite(chain, at, list, tail => ChainLines(tail, into, declared, at, list));
                return ChainWritten(chain, into, declared, at, list);
            }
            finally
            {
                (groupLines, groupMade) = (saved, made);
            }
        }

        List<string> ChainWritten(LinqChain chain, string into, ILocalSymbol declared, SyntaxNode at, bool list)
        {
            var before = new List<string>();
            var lines = new List<string>();
            var after = new List<string>();
            string said = list ? "ToList" : chain.Counted ? "Count" : EndName(chain.End, model), end = Written(said);
            var endCall = list ? null : chain.End;
            var endLambda = endCall == null ? null : LambdaOf(endCall);
            var order = chain.Steps.FirstOrDefault(step => IsOrder(StepName(step, model)));
            bool best = end == "First" || end == "FirstOrDefault" || end == "Last" || end == "LastOrDefault";
            // (A group read for its key alone gives the key: Lowerer.Linq.Group.cs)
            var resultType = endCall == null ? null : chain.KeyRead ? chain.GroupType.TypeArguments[0] : model.GetTypeInfo(endCall).Type;
            // `MinBy(f)` and `MaxBy(f)`: the best row by `f`, the first of equal keys (Lowerer.Linq.Query.cs)
            bool by = end == "MinBy" || end == "MaxBy";
            // A sort with more steps after it than its loop takes: the sorted list, then those steps over it
            var (head, tail) = Staged(chain, end == "ToList" || end == "ToArray", end);
            if (head != null)
            {
                string sorted = ChainName("sorted", at);
                var made = ChainLines(head, sorted, null, at, list: true);
                if (made == null)
                    return null;
                tail.Made = sorted;
                bool wasQuiet = quietList;
                quietList = true;
                var rest = ChainLines(tail, into, declared, at, list);
                quietList = wasQuiet;
                if (rest == null)
                    return null;
                made.AddRange(rest);
                return made;
            }

            switch (end)
            {
                case "Count": case "Any": case "First": case "FirstOrDefault": case "Last": case "LastOrDefault":
                case "All": case "Sum": case "Min": case "Max": case "LongCount": case "Average":
                    if (endCall == null) // (`FindAll<T>().Count`)
                        break;
                    if (endCall.ArgumentList.Arguments.Count > 1 || end == "All" && endCall.ArgumentList.Arguments.Count == 0)
                        return Unwritten(endCall, said);
                    if (endCall.ArgumentList.Arguments.Count == 1 && !ChainLambda(endCall, endLambda))
                        return null;
                    break;
                case "Contains":
                    if (endCall.ArgumentList.Arguments.Count != 1)
                        return Unwritten(endCall, end);
                    break;
                case "MinBy": case "MaxBy":
                    if (!ByValid(endCall, end, order))
                        return null;
                    break;
                case "ToList": case "ToArray": case "ConvertAll":
                    if (endCall != null && endCall.ArgumentList.Arguments.Count == 1 && !ChainLambda(endCall, endLambda))
                        return null;
                    break;
                // A place, a dictionary, a set, a total of each in turn (Lowerer.Linq.Steps.cs)
                case "ElementAt": case "ElementAtOrDefault": case "ToDictionary": case "ToHashSet": case "Aggregate":
                    if (!MoreEndValid(endCall, end, resultType))
                        return null;
                    break;
                // Whether two hold the same, in the same order (Lowerer.Linq.Many.cs)
                case "SequenceEqual":
                    if (!SequenceValid(endCall))
                        return null;
                    break;
                // .NET's lookup is a value kept and read by key, where a group is read in the loop over the groups
                case "ToLookup":
                    RefuseAt(endCall, "PCS0550", "`ToLookup` isn't supported in simulated code. Use `foreach (var g in items.GroupBy(x => x.team))`, or fill a `Dictionary<key, List<T>>`.");
                    return null;
                default:
                    RefuseAt(endCall, "PCS0550", $"`{end}` isn't supported in simulated code. Use a loop: `foreach (var item in ...) {{ ... }}`.");
                    return null;
            }
            if (order != null && !(end == "First" || end == "FirstOrDefault" || end == "Last" || end == "LastOrDefault" || end == "ToList" || end == "ToArray") )
            {
                string sorted = StepName(order, model);
                RefuseAt(order, "PCS0550", EndInTurn(end)
                    ? $"`{said}` can't follow `{sorted}`. Store the sorted list with `.{sorted}(...).ToList()`, then read it {(end == "Aggregate" ? "in a loop" : "by index: `list[2]`")}."
                        : $"Remove `{sorted}`. The order doesn't matter to `{said}`.");
                return null;
            }
            if (order != null && !StepValid(order))
                return null;

            string rowKey = order != null && best || by ? ChainName("key", at) : null;
            bool wasApart = loopApart;
            loopApart = true;
            var element = ChainOpen(chain, lines, null, at, key: by ? null : rowKey);
            loopApart = wasApart;
            if (element == null)
                return null;
            var loop = opened;
            // `MinBy`'s key, worked out for each row as a sort's is
            if (by)
            {
                var keyLambda = SortLambda(endCall);
                var keyed = ParameterOf(keyLambda, model);
                if (!renamed.ContainsKey(keyed))
                    renamed[keyed] = element.Name;
                lines.Add("    var " + rowKey + " = " + Keyed(endCall, Expression(LambdaBody(keyLambda))) + ";");
            }
            // The end's own lambda is the loop's last step (an Aggregate's and a ToDictionary's are its own)
            string tested = null, given = null;
            if (endLambda != null && !MoreEnd(end) && !by)
            {
                var parameter = ParameterOf(endLambda, model);
                if (!renamed.ContainsKey(parameter))
                    renamed[parameter] = element.Name;
                string value = Expression(LambdaBody(endLambda));
                if (end == "Sum" || end == "Min" || end == "Max" || end == "ConvertAll" || end == "Average")
                    given = value;
                else
                    tested = value;
            }
            if (chain.KeyRead && groupKeyText.TryGetValue(element.Name, out var groupKey))
                element = new Element { Name = groupKey };
            string type = resultType == null || end == "ToList" || end == "ToArray" ? null : TypeName(resultType, at);
            switch (end)
            {
                case "Count": case "LongCount":
                    before.Add("mut " + (end == "LongCount" ? "long" : "int") + " " + into + " = 0;");
                    if (tested != null)
                        lines.Add("    if (" + tested + ") " + into + " += 1;");
                    else
                        lines.Add("    " + into + " += 1;");
                    break;
                case "Any":
                    before.Add("mut bool " + into + " = false;");
                    Found(lines, tested, into + " = true;");
                    break;
                case "All":
                    before.Add("mut bool " + into + " = true;");
                    Found(lines, Not(tested), into + " = false;");
                    break;
                case "Contains":
                {
                    string sought = ChainName("sought", at);
                    before.Add("var " + sought + " = " + Expression(endCall.ArgumentList.Arguments[0].Expression) + ";");
                    before.Add("mut bool " + into + " = false;");
                    Found(lines, element.Operand + " == " + sought, into + " = true;");
                    break;
                }
                case "Sum":
                    if (!Totalled(resultType))
                        return Unwritten(endCall, end);
                    if (resultType.SpecialType == SpecialType.System_Single)
                    {
                        // C# adds floats up in a double, and gives the float nearest the total
                        string total = ChainName(into + "Total", at);
                        before.Add("mut double " + total + " = 0;");
                        before.Add("mut float " + into + " = 0;");
                        lines.Add("    " + total + " += double(" + (given ?? element.Value) + ");");
                        after.Add(into + " = float(" + total + ");");
                        break;
                    }
                    before.Add("mut " + type + " " + into + " = 0;");
                    lines.Add("    " + into + " += " + (given ?? element.Value) + ";");
                    break;
                case "Average":
                    if (!AverageLines(endCall, said, given, element, into, type, before, lines, after, at))
                        return null;
                    break;
                case "ElementAt": case "ElementAtOrDefault": case "ToDictionary": case "ToHashSet": case "Aggregate":
                    if (!MoreEndLines(end, endCall, element, into, type, before, lines, after, at))
                        return null;
                    break;
                case "SequenceEqual":
                    SequenceLines(endCall, element, into, before, lines, after, at);
                    break;
                case "Min" when IsText(resultType): case "Max" when IsText(resultType):
                    // Text in its ordinal order, kept where it comes before (after) the one so far (Lowerer.Linq.Order.cs)
                    TextExtreme(end == "Max", given ?? element.Value, into, before, lines, at);
                    break;
                case "Min": case "Max":
                {
                    string start = Extreme(resultType, end == "Min");
                    if (start == null)
                        return Unwritten(endCall, end);
                    before.Add("mut " + type + " " + into + " = " + start + ";");
                    lines.Add("    " + into + " = Math." + end + "(" + into + ", " + (given ?? element.Value) + ");");
                    break;
                }
                case "First": case "FirstOrDefault": case "Last": case "LastOrDefault": case "MinBy": case "MaxBy":
                {
                    // (`MinBy` and `MaxBy` take the first of equal keys, as `First` after a sort does)
                    bool firstOne = end.StartsWith("First", StringComparison.Ordinal) || by;
                    before.Add("mut " + type + " " + into + " = default;");
                    if (by)
                        order = endCall;
                    if (order != null)
                    {
                        // The first of a sorted chain is its best row: the least key's, and of equal keys the first
                        // (the last, for `Last`), with no list and no sort. Whether a row was taken yet is kept
                        // beside the key, as no number is under every key: one of rows whose keys are all the
                        // largest float (what `Mathf.Infinity` is here: a way that cannot be walked, say) is
                        // still the first of them
                        var keyType = model.GetTypeInfo(StepBody(order)).Type;
                        bool least = by ? end == "MinBy" : (StepName(order, model) == "OrderBy") == firstOne;
                        // Each key: the row's, the best's so far, and whether the least of it comes first
                        var keys = new List<(string Row, string Best, bool Least, ITypeSymbol Type, SyntaxNode Step)>
                            { (rowKey, ChainName(into + "Key", at), least, keyType, order) };
                        foreach (var then in loop.Then)
                            keys.Add((then.Name, ChainName(into + "Key" + (keys.Count + 1), at), !then.Down == firstOne, then.Type, then.Step));
                        foreach (var k in keys)
                            if (!SortKey(k.Step, k.Type))
                                return null;
                        string taken = ChainName(into + "Taken", at);
                        for (int k = keys.Count - 1; k >= 0; k--)
                            before.Insert(0, "mut " + TypeName(keys[k].Type, at) + " " + keys[k].Best + " = default;");
                        before.Insert(0, "mut bool " + taken + " = false;");
                        // The end's test, where the sort is the last step, before the keys are worked out
                        if (tested != null)
                        {
                            string test = "    if (" + Not(tested) + ") continue;";
                            if (chain.Steps.SkipWhile(step => step != order).Skip(1).All(step => IsThen(StepName(step, model))))
                                lines.Insert(lines.Count - keys.Count, test);
                            else
                                lines.Add(test);
                        }
                        // Better than the best so far: by the first key, and where the keys are equal by the next; the
                        // last of equals, for `Last`
                        string better(int k) => Precedes(keys[k].Row, keys[k].Best, keys[k].Type, down: !keys[k].Least, orSame: k == keys.Count - 1 && !firstOne)
                            + (k == keys.Count - 1 ? "" : " || " + keys[k].Row + " == " + keys[k].Best + " && " + (k + 1 == keys.Count - 1 ? better(k + 1) : "(" + better(k + 1) + ")"));
                        lines.Add("    if (!" + taken + " || " + better(0) + ")");
                        lines.Add("    {");
                        lines.Add("        " + taken + " = true;");
                        foreach (var k in keys)
                            lines.Add("        " + k.Best + " = " + k.Row + ";");
                        lines.Add("        " + into + " = " + element.Value + ";");
                        lines.Add("    }");
                    }
                    else if (firstOne)
                    {
                        Found(lines, tested, into + " = " + element.Value + ";");
                    }
                    else if (tested != null)
                    {
                        lines.Add("    if (" + tested + ") " + into + " = " + element.Value + ";");
                    }
                    else
                    {
                        lines.Add("    " + into + " = " + element.Value + ";");
                    }
                    break;
                }
                default:        // ToList, ToArray, a list's ConvertAll
                    string elementType = end == "ConvertAll" ? TypeName(((INamedTypeSymbol)resultType).TypeArguments[0], at) : ElementType(chain, at);
                    if (elementType == null)
                        return null;
                    if (order != null && chain.Steps.All(step => IsOrder(StepName(step, model)) || IsThen(StepName(step, model))) && !element.Row && chain.Source != null && (IsCollection(model.GetTypeInfo(chain.Source).Type, "List") || model.GetTypeInfo(chain.Source).Type is IArrayTypeSymbol))
                    {
                        // A whole list sorted is one copy of it, sorted
                        before.Add("mut List<" + elementType + "> " + into + " = " + Expression(chain.Source) + ";");
                        lines.Clear();
                    }
                    else
                    {
                        before.Add("mut List<" + elementType + "> " + into + " = [];");
                        if (tested != null)
                            lines.Add("    if (" + Not(tested) + ") continue;");
                        lines.Add("    " + into + ".Add(" + (given ?? element.Value) + ");");
                    }
                    if (order != null)
                    {
                        // Sorted as C#'s OrderBy sorts: equal keys keep their order, and ThenBy's keys order them first
                        string a = ChainName("a", at), b = ChainName("b", at);
                        var sorts = chain.Steps.Where(step => IsOrder(StepName(step, model)) || IsThen(StepName(step, model))).ToList();
                        after.Add(into + ".Sort(" + a + ", " + b + ")");
                        after.Add("{");
                        for (int k = 0; k < sorts.Count; k++)
                        {
                            var keyed = StepParameter(sorts[k]);
                            var keyType = model.GetTypeInfo(StepBody(sorts[k])).Type;
                            if (!SortKey(sorts[k], keyType))
                                return null;
                            string left = SortSide(chain, sorts[k], keyed, a), right = SortSide(chain, sorts[k], keyed, b);
                            string less = Precedes(left, right, keyType, down: StepName(sorts[k], model).EndsWith("Descending", StringComparison.Ordinal));
                            after.Add(k == sorts.Count - 1 ? "    return " + less + ";" : "    if (" + left + " != " + right + ") return " + less + ";");
                        }
                        after.Add("}");
                    }
                    if (!quietList)
                        Report(endCall ?? order ?? at, "PCS0916", endCall == null && chain.Steps.Any(step => StepName(step, model) == "Concat")
                            ? $"`{Short(at)}` is copied into a list each time this line runs. Use one `foreach` for each source, with the shared code in a method, to avoid the copy."
                            : endCall == null && SpreadHint(chain, at) is string spread
                            ? spread
                            : order != null
                            ? $"{Shown(order)} builds and sorts a list each time this line runs. If you only need the first item, use {(order is InvocationExpressionSyntax ? $"`.{StepName(order, model)}(...).First()`" : "`(from ... orderby ... select ...).First()`")}."
                            : endCall == null
                            ? $"`{Short(at)}` is copied into a list each time this line runs, because the loop changes its source. Loop over a different list to avoid the copy."
                            : OfListed(endCall) ? "`[..]` builds a list each time this line runs. If you don't need the list, loop over each part with `foreach` instead."
                            : $"`{StepName(endCall, model)}` builds a list each time this line runs. If you don't need the list, use `foreach`, `Count`, `Any` or `First` instead.");
                    break;
            }
            if (lines.Count > 0)
            {
                lines.Add("}");
                // The loops inside the chain's closed, and a value run through its lines once more (Lowerer.Linq.Many.cs)
                lines = Finished(lines, loop, at);
            }
            // `a.Concat(b)`, `a.Union(b)`: the loop again, over `b` (Lowerer.Linq.Steps.cs)
            if (lines.Count > 0 && chain.Steps.Count > 0 && StepName(chain.Steps[0], model) is "Concat" or "Union")
                lines = Joined(chain, lines, loop, at);
            // (What a step declares and nothing reads: Lowerer.Linq.Many.cs)
            before.AddRange(Unread(lines));
            before.AddRange(after);
            return before;
        }

        // A search's step: the loop ends at the first row that passes.
        static void Found(List<string> lines, string test, string set)
        {
            if (test == null)
            {
                lines.Add("    " + set);
                lines.Add("    break;");
                return;
            }
            lines.Add("    if (" + test + ")");
            lines.Add("    {");
            lines.Add("        " + set);
            lines.Add("        break;");
            lines.Add("    }");
        }

        List<string> Unwritten(InvocationExpressionSyntax end, string name)
        {
            RefuseAt(end, "PCS0550", $"`{Short(end)}` isn't supported in simulated code. Use `{name}` on numbers{(name is "Min" or "Max" ? " or text" : "")}, or a loop.");
            return null;
        }

        static bool Totalled(ITypeSymbol type) =>
            type != null && (type.SpecialType == SpecialType.System_Int32 || type.SpecialType == SpecialType.System_Int64 || type.SpecialType == SpecialType.System_Single || type.SpecialType == SpecialType.System_Double);

        // The value no number of a type is under (over): where a least (a greatest) starts.
        static string Extreme(ITypeSymbol type, bool least)
        {
            switch (type?.SpecialType)
            {
                case SpecialType.System_Int32: return least ? "2147483647" : "-2147483647 - 1";
                case SpecialType.System_Int64: return least ? "9223372036854775807" : "-9223372036854775807 - 1";
                case SpecialType.System_Single: return least ? "3.4028235E+38" : "-3.4028235E+38";
                case SpecialType.System_Double: return least ? "1.7976931348623157E+308d" : "-1.7976931348623157E+308d";
            }
            return null;
        }

        // The type of the elements a chain gives, as the simulation names it.
        string ElementType(LinqChain chain, SyntaxNode at)
        {
            var element = ElementAfter(chain);
            if (element == null)
            {
                RefuseAt(at, "PCS0550", $"The item type of `{Short(at)}` is unknown.");
                return null;
            }
            return TypeName(element, at);
        }
    }
}
