// A method that asks whether it was handed an object at all:
//
//     void Hit(Unit unit) { if (unit == null) return; unit.hp--; }
//     Hit(units.Find(u => u.hp > 3));
//
// A value is always there, so what C# asks of the reference is handed over beside it, where a caller may have none:
//
//     void Hit(Unit unit, bool unit_There) { if (unit == null) return; unit.hp--; }       (the test reads `unit_There`)
//     var found = units.Find(u => u.hp > 3); Hit(found, found != null);
//
// Where every caller hands one over the test is a constant and the method is as it was written. A place that can be
// `null` in C# and can't here (a field given nothing, an array's slot) is refused where it is handed over: read as one
// that is there, the method would do what C# doesn't.
//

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
        // A search handed to such a method in a local first, then what is asked of each beside it
        static SentMessages SearchesHanded(Reading reading) =>
            DataPass(reading, n => n is InvocationExpressionSyntax, (planner, member, change) => planner.HandedSearches(member, change), changed: false);

        static SentMessages NoneHanded(Reading reading) =>
            DataPass(reading, n => n is IdentifierNameSyntax, (planner, member, change) => planner.HandedThere(member, change), changed: false);

        const string ThereSuffix = "_There";

        // What a caller hands over: one that is there; one that may not be, by a name or `null`; one whose value is
        // worked out on the line; or a place where C# may have `null` and the simulation can't.
        enum There { Always, Maybe, Search, Unsaid }

        sealed class TestedParameter
        {
            public bool Fixed;      // Its method is written as it is: another may override it, or it is handed on as a value
            public bool Maybe;      // A caller may have none
            public readonly List<(ArgumentSyntax At, There Is, IParameterSymbol From)> Given = new List<(ArgumentSyntax, There, IParameterSymbol)>();
        }

        Dictionary<ISymbol, TestedParameter> askedParameters;

        // The parameters of a data class the game's methods test for `null`, or hand on to one that does.
        Dictionary<ISymbol, TestedParameter> AskedParameters()
        {
            if (askedParameters != null)
                return askedParameters;
            var asked = askedParameters = new Dictionary<ISymbol, TestedParameter>(SymbolEqualityComparer.Default);
            if (SayCopies) // (One that may be none is handed over as that: Lowerer.Nulls.cs)
                return asked;
            var saved = model;
            try
            {
                // A method is asked what it takes, which binds none of its lines, before what it tests: `named` has every
                // method that takes a data class, and no other name is looked at after
                var named = new HashSet<string>(StringComparer.Ordinal);
                var tested = new List<IdentifierNameSyntax>();
                foreach (var (d, method) in DataTakers())
                {
                    var takes = method.Parameters.Where(p => p.RefKind == RefKind.None && !p.IsParams && IsDataClass(p.Type)).Select(p => p.Name).ToList();
                    if (takes.Count == 0)
                        continue;
                    named.Add(method.Name);
                    tested.AddRange(d.Under<IdentifierNameSyntax>().Where(id => takes.Contains(id.Identifier.ValueText) && TestedForNone(id)));
                }
                BindAhead(tested.Select(id => id.FirstAncestorOrSelf<MemberDeclarationSyntax>()));
                foreach (var at in tested.GroupBy(id => id.SyntaxTree))
                {
                    model = ModelOf(at.Key);
                    foreach (var id in at)
                        if (model.GetSymbolInfo(id).Symbol is IParameterSymbol p && IsAskable(p))
                            asked[p.OriginalDefinition] = new TestedParameter();
                }
                if (asked.Count == 0)
                    return asked;
                // ...and those handed on, until there are no more
                var calls = new List<(ArgumentSyntax At, IParameterSymbol To)>();
                var names = new List<(SimpleNameSyntax At, IMethodSymbol Method)>();
                foreach (var tree in GameTrees(named))
                {
                    model = ModelOf(tree);
                    foreach (var node in tree.AllOf<ArgumentSyntax, SimpleNameSyntax>())
                    {
                        if (node is ArgumentSyntax { Parent: ArgumentListSyntax { Parent: InvocationExpressionSyntax call } } argument)
                        {
                            if (CalledName(call) is string called && named.Contains(called) && ParameterOf(argument) is IParameterSymbol to && IsAskable(to))
                                calls.Add((argument, to.OriginalDefinition));
                        }
                        else if (node is SimpleNameSyntax name && named.Contains(name.Identifier.ValueText) && model.GetSymbolInfo(name).Symbol is IMethodSymbol method)
                            names.Add((name, (method.ReducedFrom ?? method).OriginalDefinition));
                    }
                }
                for (bool more = true; more;)
                {
                    more = false;
                    foreach (var call in calls)
                    {
                        model = ModelOf(call.At.SyntaxTree);
                        if (asked.ContainsKey(call.To) && Strip(call.At.Expression) is IdentifierNameSyntax id && model.GetSymbolInfo(id).Symbol is IParameterSymbol from && IsAskable(from) && !asked.ContainsKey(from.OriginalDefinition))
                        {
                            asked[from.OriginalDefinition] = new TestedParameter();
                            more = true;
                        }
                    }
                }
                foreach (var call in calls)
                    if (asked.TryGetValue(call.To, out var of))
                    {
                        model = ModelOf(call.At.SyntaxTree);
                        var from = Strip(call.At.Expression) is IdentifierNameSyntax id ? model.GetSymbolInfo(id).Symbol as IParameterSymbol : null;
                        from = from != null && asked.ContainsKey(from.OriginalDefinition) ? from.OriginalDefinition : null;
                        of.Given.Add((call.At, from != null ? There.Always : IsThere(call.At.Expression, 0), from));
                        // (Written by the pass only where a method of the simulation is)
                        if (!(call.At.Ancestors().OfType<MemberDeclarationSyntax>().First() is MethodDeclarationSyntax caller) || !SimulationMay(caller.Body ?? (SyntaxNode)caller.ExpressionBody ?? caller))
                            of.Fixed = true;
                    }
                foreach (var pair in asked)
                {
                    var method = (IMethodSymbol)pair.Key.ContainingSymbol;
                    var syntax = (MethodDeclarationSyntax)method.DeclaringSyntaxReferences[0].GetSyntax();
                    pair.Value.Fixed |= method.IsGenericMethod || method.ContainingType.GetMembers(method.Name).Length > 1 || ((IParameterSymbol)pair.Key).HasExplicitDefaultValue || method.IsExtensionMethod
                        || syntax.AttributeLists.Count > 0 || !SimulationMay(syntax.Body ?? (SyntaxNode)syntax.ExpressionBody ?? syntax)
                        || names.Any(n => Same(n.Method, method) && !(((n.At.Parent is MemberAccessExpressionSyntax on && on.Name == n.At ? on : (SyntaxNode)n.At).Parent as InvocationExpressionSyntax)?.Expression is ExpressionSyntax called && called.Span.End == n.At.Span.End));
                    pair.Value.Maybe = pair.Value.Given.Any(g => g.Is == There.Maybe || g.Is == There.Search);
                }
                for (bool more = true; more;)
                {
                    more = false;
                    foreach (var of in asked.Values)
                        if (!of.Maybe && of.Given.Any(g => g.From != null && asked[g.From].Maybe))
                            of.Maybe = more = true;
                }
                // One handed on from a method that can't be told is told nothing either
                for (bool more = true; more;)
                {
                    more = false;
                    foreach (var of in asked.Values)
                        if (!of.Fixed && of.Maybe && of.Given.Any(g => g.From != null && asked[g.From].Fixed && asked[g.From].Maybe))
                            of.Fixed = more = true;
                }
                return asked;
            }
            finally
            {
                model = saved;
            }
        }

        // A parameter a test for `null` of can be told: of a method that only this one is, that doesn't store it.
        bool IsAskable(IParameterSymbol p) =>
            p.RefKind == RefKind.None && !p.IsParams && IsDataClass(p.Type) && p.ContainingSymbol is IMethodSymbol { MethodKind: MethodKind.Ordinary } method && !method.IsVirtual && !method.IsOverride && !method.IsAbstract
            && method.DeclaringSyntaxReferences.Length == 1 && method.DeclaringSyntaxReferences[0].GetSyntax() is MethodDeclarationSyntax && !IsGenerated(method)
            && !method.ContainingType.AllInterfaces.Any(i => i.GetMembers(method.Name).Any(m => Same(method.ContainingType.FindImplementationForInterfaceMember(m), method))) && ParameterStored(p) == null
            && !method.DeclaringSyntaxReferences[0].GetSyntax().Under<AssignmentExpressionSyntax>().Any(set => set.Left is IdentifierNameSyntax to && to.Identifier.ValueText == p.Name);

        // The name a call's method is called by: null for one that has none (a value called).
        static string CalledName(InvocationExpressionSyntax call) => call.Expression switch
        {
            SimpleNameSyntax name => name.Identifier.ValueText,
            MemberAccessExpressionSyntax on => on.Name.Identifier.ValueText,
            MemberBindingExpressionSyntax maybe => maybe.Name.Identifier.ValueText,
            _ => null,
        };

        static bool TestedForNone(IdentifierNameSyntax id)
        {
            if (NoneTested(id, out _))
                return true;
            SyntaxNode at = id;
            while (at.Parent is ParenthesizedExpressionSyntax)
                at = at.Parent;
            return at.Parent is ConditionalAccessExpressionSyntax may && may.Expression == at || at.Parent is IsPatternExpressionSyntax
                || at.Parent is BinaryExpressionSyntax { RawKind: (int)SyntaxKind.CoalesceExpression } either && either.Left == at;
        }

        There IsThere(ExpressionSyntax e, int depth)
        {
            e = Strip(e);
            if (IsNull(e) || e.IsKind(SyntaxKind.DefaultLiteralExpression) || e is DefaultExpressionSyntax)
                return There.Maybe;
            if (depth > 8)
                return There.Unsaid;
            if (IsMade(e))
                return There.Always;
            if (e is ConditionalExpressionSyntax either)
            {
                var (a, b) = (IsThere(either.WhenTrue, depth + 1), IsThere(either.WhenFalse, depth + 1));
                return a == There.Unsaid || b == There.Unsaid ? There.Unsaid : a == There.Always && b == There.Always ? There.Always : There.Search;
            }
            if (FoundCall(e) != null || e is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "GetValueOrDefault" } } } kept } && MapValue(kept.Expression) != null)
                return There.Search;
            if (e is ElementAccessExpressionSyntax element)
                return IsArray(element.Expression) ? ArrayFilled(element.Expression) : There.Always;
            switch (model.GetSymbolInfo(e).Symbol)
            {
                case ILocalSymbol local:
                    return LocalThere(local, e, depth);
                case IFieldSymbol field when field.DeclaringSyntaxReferences.Length > 0:
                    return field.DeclaringSyntaxReferences[0].GetSyntax() is VariableDeclaratorSyntax { Initializer: { Value: var given } } && !IsNull(given) ? There.Always : There.Unsaid;
                case IPropertySymbol property when property.DeclaringSyntaxReferences.Length > 0 && IsAutoProperty(property):
                    return property.DeclaringSyntaxReferences[0].GetSyntax() is PropertyDeclarationSyntax { Initializer: { Value: var set } } && !IsNull(set) ? There.Always : There.Unsaid;
                case IPropertySymbol { DeclaringSyntaxReferences: { Length: 0 } } value when value.Name is "Value" or "Current":
                case IParameterSymbol _:
                    return There.Always;
            }
            return There.Unsaid;
        }

        // `Unit[] guards = { new Unit(), new Unit() };`: one in each place. Any other array starts with none in them.
        There ArrayFilled(ExpressionSyntax array)
        {
            var given = (model.GetSymbolInfo(Strip(array)).Symbol?.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() as VariableDeclaratorSyntax)?.Initializer?.Value;
            var listed = given as InitializerExpressionSyntax ?? (given as ArrayCreationExpressionSyntax)?.Initializer ?? (given as ImplicitArrayCreationExpressionSyntax)?.Initializer;
            return listed != null && listed.Expressions.Count > 0 && listed.Expressions.All(e => Strip(e) is BaseObjectCreationExpressionSyntax) ? There.Always : There.Unsaid;
        }

        There LocalThere(ILocalSymbol local, ExpressionSyntax use, int depth)
        {
            var declared = local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax();
            if (declared is ForEachStatementSyntax loop)
                return IsArray(loop.Expression) ? ArrayFilled(loop.Expression) : There.Always;
            // `if (byId.TryGetValue(id, out var unit)) Hit(unit);`
            if (declared is SingleVariableDesignationSyntax named)
                return named.Ancestors().OfType<IfStatementSyntax>().FirstOrDefault() is IfStatementSyntax test && test.Condition.Span.Contains(named.Span)
                    && (test.Statement.Span.Contains(use.Span) && !Negated(named, test.Condition)
                        || Negated(named, test.Condition) && !test.Span.Contains(use.Span) && (test.Statement is BlockSyntax block ? block.Statements.LastOrDefault() : test.Statement) is ReturnStatementSyntax or ContinueStatementSyntax or BreakStatementSyntax or ThrowStatementSyntax)
                    ? There.Always : There.Maybe;
            if (!(declared is VariableDeclaratorSyntax v))
                return There.Unsaid;
            var all = v.Initializer == null ? There.Maybe : IsThere(v.Initializer.Value, depth + 1);
            foreach (var id in NamesOf(local, v))
                if (id.Parent is AssignmentExpressionSyntax set && set.Left == id)
                {
                    var given = IsThere(set.Right, depth + 1);
                    all = all == There.Unsaid || given == There.Unsaid ? There.Unsaid : all == There.Always && given == There.Always ? There.Always : There.Maybe;
                }
            return all == There.Search ? There.Maybe : all;
        }

        static bool Negated(SyntaxNode named, ExpressionSyntax condition) =>
            named.Ancestors().TakeWhile(a => a != condition.Parent).Any(a => a is PrefixUnaryExpressionSyntax { RawKind: (int)SyntaxKind.LogicalNotExpression });

        // `Hit(units.Find(...))`: the search in a local before the line, a line at a time.
        void HandedSearches(MethodDeclarationSyntax member, System.Action<Rewrite> change)
        {
            var asked = AskedParameters();
            if (asked.Count == 0)
                return;
            var done = new HashSet<SyntaxNode>();
            foreach (var argument in member.Under<ArgumentSyntax>())
            {
                if (argument.FirstAncestorOrSelf<StatementSyntax>() is not StatementSyntax s || done.Contains(s) || argument.Ancestors().TakeWhile(a => a != s).Any(a => a is AnonymousFunctionExpressionSyntax)
                    || !(argument.Parent is ArgumentListSyntax { Parent: InvocationExpressionSyntax _ }) || ParameterOf(argument) is not IParameterSymbol p || !asked.TryGetValue(p, out var of) || of.Fixed || IsThere(argument.Expression, 0) != There.Search)
                    continue;
                var changes = new List<Rewrite>();
                if (!Kept(argument.Expression, s, null, changes))
                    continue;
                done.Add(s);
                foreach (var r in changes)
                    change(r);
            }
        }

        // Whether what a method asks of a parameter is handed over beside it.
        bool IsTold(IParameterSymbol p) =>
            AskedParameters().TryGetValue(p.OriginalDefinition, out var of) && !of.Fixed && of.Maybe && of.Given.All(g => g.Is != There.Search); // (one it can't be said of is refused at the call)

        void HandedThere(MethodDeclarationSyntax member, System.Action<Rewrite> change)
        {
            if (AskedParameters().Count == 0)
                return;
            foreach (var parameter in member.ParameterList.Parameters)
                if (model.GetDeclaredSymbol(parameter) is IParameterSymbol p && IsTold(p))
                    change(new Rewrite(new TextSpan(parameter.Span.End, 0)).Write(", bool ").Write(p.Name + ThereSuffix, parameter.Identifier.Span));
            foreach (var argument in member.Under<ArgumentSyntax>())
            {
                if (!(argument.Parent is ArgumentListSyntax { Parent: InvocationExpressionSyntax _ }) || ParameterOf(argument) is not IParameterSymbol p || !AskedParameters().TryGetValue(p, out var of) || !IsTold(p))
                    continue;
                var given = of.Given.First(g => g.At == argument);
                string beside = argument.NameColon != null ? ", " + p.Name + ThereSuffix + ": " : ", ";
                var value = Strip(argument.Expression);
                if (given.Is == There.Maybe && !(value is IdentifierNameSyntax))
                    change(new Rewrite(argument.Expression.Span).Write("new " + p.Type.ToMinimalDisplayString((SemanticModel)model, argument.SpanStart) + "()", argument.Expression.Span).Write(beside + "false"));
                else
                    change(new Rewrite(new TextSpan(argument.Span.End, 0)).Write(beside).Write(given.Is == There.Maybe || given.From != null && AskedParameters()[given.From].Maybe ? value + " != null" : "true", argument.Expression.Span));
            }
        }

        // What a test of such a parameter reads: what was handed over beside it, or what holds of every caller. Null
        // for one that is neither.
        string AskedOfThere(ExpressionSyntax e)
        {
            if (!(Strip(e) is IdentifierNameSyntax id) || !(model.GetSymbolInfo(id).Symbol is IParameterSymbol p) || !NoneTested(e, out bool holds))
                return null;
            var method = p.ContainingSymbol as IMethodSymbol;
            if (method?.Parameters.FirstOrDefault(q => q.Name == p.Name + ThereSuffix && q.Ordinal == p.Ordinal + 1) is IParameterSymbol told)
                return (holds ? "" : "!") + told.Name;
            return AskedParameters().TryGetValue(p.OriginalDefinition, out var of) && !of.Maybe ? holds ? "true" : "false" : null;
        }

        // What says beside an argument whether it's there. Null where nothing does, or where it always is.
        ExpressionSyntax ToldBeside(ArgumentSyntax argument) =>
            argument.Parent is ArgumentListSyntax { Parent: InvocationExpressionSyntax _ } all && all.Arguments.IndexOf(argument) is int i && i + 1 < all.Arguments.Count
            && ParameterOf(argument) is IParameterSymbol p && ParameterOf(all.Arguments[i + 1])?.Name == p.Name + ThereSuffix && !all.Arguments[i + 1].Expression.IsKind(SyntaxKind.TrueLiteralExpression)
                ? all.Arguments[i + 1].Expression : null;

        // Whether an argument is a dictionary's entry that may not be there: handed where it is, its key would be added.
        bool MayAddKey(ArgumentSyntax argument)
        {
            if (AskedParameters().Count == 0 || ToldBeside(argument) == null)
                return false;
            var place = Strip(argument.Expression);
            if (place is IdentifierNameSyntax id && model.GetSymbolInfo(id).Symbol is ILocalSymbol local && dataAliases.TryGetValue(local, out var of))
                place = Strip(of);
            return !(place is ElementAccessExpressionSyntax element && MapValue(element.Expression) == null);
        }

        // `Hit(unit, unitIs)` of a dictionary's entry that may not be there: what is put back after it would add the key.
        // (A list's place outside it takes nothing.)
        string KeyHeld(SyntaxNode at, ExpressionSyntax element, ISymbol named)
        {
            if (AskedParameters().Count == 0 || !(element is ElementAccessExpressionSyntax || element is InvocationExpressionSyntax || named != null))
                return null;
            foreach (var argument in at.DescendantNodesAndSelf().OfType<ArgumentSyntax>())
                if ((Strip(argument.Expression) == element || named != null && Strip(argument.Expression) is IdentifierNameSyntax id && Same(model.GetSymbolInfo(id).Symbol, named))
                    && ToldBeside(argument) is ExpressionSyntax told && !(element is ElementAccessExpressionSyntax of && MapValue(of.Expression) == null))
                    return "if (" + Expression(told) + ") ";
            return null;
        }

        // What can't be told of an argument is said where it is handed over.
        string AskedArgument(ArgumentSyntax argument)
        {
            if (!(argument.Parent is ArgumentListSyntax { Parent: InvocationExpressionSyntax _ }) || ParameterOf(argument) is not IParameterSymbol p || !AskedParameters().TryGetValue(p, out var of)
                || of.Given.FirstOrDefault(g => g.At == argument) is not { At: not null } given)
                return null;
            string method = p.ContainingSymbol.Name, type = p.Type.Name, value = Brief(argument.Expression);
            if (given.Is == There.Search)
                return RefuseAt(argument, "PCS0535", $"`{method}` tests `{p.Name}` for `null`, so store `{value}` in a local first: `var found = {value};`");
            if (given.Is == There.Unsaid)
                return RefuseAt(argument, "PCS0535", Strip(argument.Expression) is ElementAccessExpressionSyntax || model.GetSymbolInfo(argument.Expression).Symbol is ILocalSymbol
                    ? $"`{method}` tests `{p.Name}` for `null`, and `{value}` comes from an array, whose empty places can't be `null` in simulated code. Use a `List<{type}>`, or add `public bool has{type};`."
                    : $"`{method}` tests `{p.Name}` for `null`, and `{value}` can't be `null` in simulated code. Give it a value where it's declared: `{type} {Brief(argument.Expression)} = new {type}();`.");
            return null;
        }
    }
}
