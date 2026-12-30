// Whether a node that code makes is added to the scene on every way through the code, or freed instead. The match has it from
// its Spawn on, and Godot from its `AddChild`, so a way that does neither has a node in the match that Godot never adds
// (GodotGoesOn, in Godot.Prefabs, says whether there is any way that does).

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
        // Where a node may be at a line, by the ways that lead there: left as it was made, and in the scene or freed
        [Flags]
        enum GodotAt { Nowhere = 0, Left = 1, Placed = 2 }

        sealed class GodotWays
        {
            public bool Placed;            // A way adds the node, or frees it
            public bool Left;              // A way doesn't, or only once the code has waited, or a loop adds it each time it runs
            public IParameterSymbol By;    // The parameter of a method that is given the node, whose own ways are why
        }

        // `other?.AddChild(node);` of a node by this name, which adds nothing where `other` is null, in a line or anywhere in one.
        // null for none
        static ConditionalAccessExpressionSyntax GodotMayAdd(SyntaxNode line, ISymbol name, CachedModel m) =>
            line.DescendantNodesAndSelf().OfType<ConditionalAccessExpressionSyntax>().FirstOrDefault(maybe => maybe.WhenNotNull is InvocationExpressionSyntax call
                && !GodotSure(call, m) && m.GetSymbolInfo(call).Symbol is IMethodSymbol method && GodotAddedNode(call, method) is ExpressionSyntax node && Same(Definition(m.GetSymbolInfo(Uncast(node)).Symbol), Definition(name)));

        void GodotSayMayAdd(ConditionalAccessExpressionSyntax maybe, string node)
        {
            var line = maybe.Ancestors().TakeWhile(at => at is ConditionalAccessExpressionSyntax).LastOrDefault() ?? maybe; // (`a?.b?.AddChild(node)`)
            string of = line.ToString().Substring(0, maybe.Expression.Span.End - line.SpanStart);
            RefuseAt(line, "PGC0003", $"`{Short(line)}` adds nothing where `{of}` is null, and `{node}` is in the match already. Ask first: `if ({of} != null)`, with the `{CalledName((InvocationExpressionSyntax)maybe.WhenNotNull)}` in it, and `{node}.QueueFree();` in its `else`.");
        }

        // The ways out of a loop or a switch
        sealed class GodotOut
        {
            public GodotAt Breaks, Continues;
            public bool Switch;
            public GodotOut Around;
        }

        // Every way through these lines, from one where the node is as it was made
        GodotWays GodotWaysOf(IReadOnlyList<StatementSyntax> lines, ISymbol name, CachedModel m)
        {
            var ways = new GodotWays();
            // What a line does, or a part of one that has others in it
            GodotAt run(SyntaxNode node, GodotAt at, bool again)
            {
                if (node == null || at == GodotAt.Nowhere)
                    return at;
                var does = GodotPlaces(node, name, m, out var by, out bool adds);
                if (does != GodotAt.Left)
                {
                    ways.Placed = true;
                    ways.Left |= adds && again && (at & GodotAt.Placed) != 0;
                    ways.By ??= by;
                    at = (at & GodotAt.Placed) | ((at & GodotAt.Left) == 0 ? GodotAt.Nowhere : does);
                }
                // (given another, it is no name of this one)
                bool other = node is ExpressionStatementSyntax { Expression: AssignmentExpressionSyntax set } && set.IsKind(SyntaxKind.SimpleAssignmentExpression) && Same(m.GetSymbolInfo(Strip(set.Left)).Symbol, name);
                ways.Left |= (at & GodotAt.Left) != 0 && (other || GodotWaits(node));
                return at;
            }
            GodotAt leave(GodotAt at)
            {
                ways.Left |= (at & GodotAt.Left) != 0;
                return GodotAt.Nowhere;
            }
            GodotAt loop(SyntaxNode test, IEnumerable<SyntaxNode> steps, StatementSyntax body, bool first, bool ends, GodotAt at, bool again, GodotOut around)
            {
                var past = first ? GodotAt.Nowhere : run(test, at, again);
                var head = first ? at : past;
                if (!ends)
                    past = GodotAt.Nowhere;
                for (int turn = 0; turn < 2; turn++) // (what the second one starts from is all that any later one does)
                {
                    var here = new GodotOut { Around = around };
                    var end = walk(StatementsOf(body), head, turn > 0 || again, here) | here.Continues;
                    foreach (var step in steps)
                        end = run(step, end, turn > 0 || again);
                    end = run(test, end, turn > 0 || again);
                    past |= here.Breaks | (ends ? end : GodotAt.Nowhere);
                    head |= end;
                }
                return past;
            }
            GodotAt walk(IReadOnlyList<StatementSyntax> of, GodotAt at, bool again, GodotOut around)
            {
                foreach (var line in of)
                {
                    if (at == GodotAt.Nowhere)
                        return at;
                    switch (line)
                    {
                        case BlockSyntax block:
                            at = walk(block.Statements, at, again, around);
                            break;
                        case IfStatementSyntax test:
                        {
                            at = run(test.Condition, at, again);
                            bool? there = GodotAsksThere(test.Condition, name, m, out bool tree);
                            var then = there == false ? GodotAt.Nowhere : walk(StatementsOf(test.Statement), at, again, around);
                            var otherwise = there == true ? GodotAt.Nowhere : test.Else == null ? at : walk(StatementsOf(test.Else.Statement), at, again, around);
                            at = then | otherwise;
                            // (`if (node.GetParent() == null) node.QueueFree();`: the code itself asks which way it came)
                            if (tree && ((then & GodotAt.Left) == 0 || (otherwise & GodotAt.Left) == 0))
                                at = GodotAt.Placed;
                            break;
                        }
                        case SwitchStatementSyntax by:
                        {
                            at = run(by.Expression, at, again);
                            var here = new GodotOut { Switch = true, Around = around };
                            var past = by.Sections.Any(section => section.Labels.Any(label => label is DefaultSwitchLabelSyntax)) ? GodotAt.Nowhere : at;
                            foreach (var section in by.Sections)
                                past |= walk(section.Statements, at, again, here);
                            at = past | here.Breaks;
                            break;
                        }
                        case WhileStatementSyntax turns:
                            at = loop(turns.Condition, Array.Empty<SyntaxNode>(), turns.Statement, false, !turns.Condition.IsKind(SyntaxKind.TrueLiteralExpression), at, again, around);
                            break;
                        case DoStatementSyntax turns:
                            at = loop(turns.Condition, Array.Empty<SyntaxNode>(), turns.Statement, true, !turns.Condition.IsKind(SyntaxKind.TrueLiteralExpression), at, again, around);
                            break;
                        case ForStatementSyntax turns:
                            at = run(turns.Declaration, at, again);
                            foreach (var start in turns.Initializers)
                                at = run(start, at, again);
                            at = loop(turns.Condition, turns.Incrementors, turns.Statement, false, turns.Condition != null, at, again, around);
                            break;
                        case CommonForEachStatementSyntax each:
                            at = loop(null, Array.Empty<SyntaxNode>(), each.Statement, false, true, run(each.Expression, at, again), again, around);
                            break;
                        case BreakStatementSyntax _ when around != null:
                            around.Breaks |= at;
                            return GodotAt.Nowhere;
                        case ContinueStatementSyntax _:
                            for (; around != null && around.Switch; around = around.Around) { }
                            if (around == null)
                                return leave(at);
                            around.Continues |= at;
                            return GodotAt.Nowhere;
                        case ReturnStatementSyntax _:
                            return leave(run(line, at, again));
                        case BreakStatementSyntax _:
                        case GotoStatementSyntax _:
                        case ThrowStatementSyntax _:
                            return leave(at);
                        case LocalFunctionStatementSyntax _:
                            break;
                        case LabeledStatementSyntax said:
                            at = walk(new[] { said.Statement }, at, again, around);
                            break;
                        case CheckedStatementSyntax inside:
                            at = walk(inside.Block.Statements, at, again, around);
                            break;
                        case UsingStatementSyntax inside:
                            at = walk(StatementsOf(inside.Statement), run((SyntaxNode)inside.Declaration ?? inside.Expression, at, again), again, around);
                            break;
                        case TryStatementSyntax tried:
                        {
                            var past = walk(tried.Block.Statements, at, again, around);
                            foreach (var caught in tried.Catches)
                                past |= walk(caught.Block.Statements, at, again, around);
                            at = tried.Finally == null ? past : walk(tried.Finally.Block.Statements, past, again, around);
                            break;
                        }
                        default:
                            at = run(line, at, again);
                            break;
                    }
                }
                return at;
            }
            leave(walk(lines, GodotAt.Left, false, null));
            return ways;
        }

        // `node != null`, `node is not null`, `IsInstanceValid(node)`: true of a node code has just made, and false for the reverse.
        // null for any other test. `tree`: it asks if the node is in the scene, `node.IsInsideTree()`
        static bool? GodotAsksThere(ExpressionSyntax test, ISymbol name, CachedModel m, out bool tree)
        {
            bool of(ExpressionSyntax e) => e != null && Same(m.GetSymbolInfo(Uncast(e)).Symbol, name);
            test = Strip(test);
            tree = test.DescendantNodesAndSelf().OfType<InvocationExpressionSyntax>().Any(call => CalledName(call) is "IsInsideTree" or "GetParent" or "GetParentOrNull" && of(ReceiverOf(call)));
            switch (test)
            {
                case PrefixUnaryExpressionSyntax not when not.IsKind(SyntaxKind.LogicalNotExpression):
                    return !GodotAsksThere(not.Operand, name, m, out _);
                case BinaryExpressionSyntax b when (b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression)) && (IsNull(b.Left) ? of(b.Right) : IsNull(b.Right) && of(b.Left)):
                    return b.IsKind(SyntaxKind.NotEqualsExpression);
                case IsPatternExpressionSyntax { Pattern: ConstantPatternSyntax none } asked when IsNull(none.Expression) && of(asked.Expression):
                    return false;
                case IsPatternExpressionSyntax { Pattern: UnaryPatternSyntax { Pattern: ConstantPatternSyntax none } } asked when IsNull(none.Expression) && of(asked.Expression):
                    return true;
                case InvocationExpressionSyntax call when CalledName(call) == "IsInstanceValid" && call.ArgumentList.Arguments.Count == 1 && of(call.ArgumentList.Arguments[0].Expression):
                    return true;
            }
            return null;
        }

        // What a line does with a node by its name: adds or frees it (Placed), may (both), or neither (Left). `by`: the parameter of a
        // method it's given, which adds it on some ways and not on others. `adds`: by an `AddChild` of the line's own
        GodotAt GodotPlaces(SyntaxNode line, ISymbol name, CachedModel m, out IParameterSymbol by, out bool adds)
        {
            by = null;
            adds = false;
            var does = GodotAt.Left;
            bool own = name is ILocalSymbol || name is IParameterSymbol;
            foreach (var id in line.DescendantNodesAndSelf().OfType<SimpleNameSyntax>())
            {
                var one = GodotAt.Left;
                IParameterSymbol its = null;
                bool adding = false;
                if (id.Identifier.ValueText == name.Name && Same(Definition(m.GetSymbolInfo(id).Symbol), Definition(name)))
                    one = GodotPlacesHere(WithReceiver(id), line, m, out its, out adding);
                else if (!own && CallOf(id) != null && Definition(m.GetSymbolInfo(id).Symbol) is IMethodSymbol called
                    && called.DeclaringSyntaxReferences.Any(r => GodotGoesOn(name, r.GetSyntax(), 0, ModelOf(r.SyntaxTree), new Dictionary<(SyntaxNode, int, string), bool>())))
                    one = GodotAt.Placed; // (a method of the game's adds what a field has)
                adds |= adding;
                if (one == GodotAt.Placed)
                {
                    by = null;
                    return one;
                }
                does |= one;
                by ??= its;
            }
            return does;
        }

        // ...with the one use of it
        GodotAt GodotPlacesHere(ExpressionSyntax use, SyntaxNode line, CachedModel m, out IParameterSymbol by, out bool adds)
        {
            by = null;
            adds = false;
            var value = GodotWhole(use);
            if (value.Ancestors().TakeWhile(at => at != line).Any(at => at is AnonymousFunctionExpressionSyntax))
                return GodotAt.Placed; // (code that runs whenever: it says no way)
            switch (value.Parent)
            {
                case ArgumentSyntax { Parent: { Parent: InvocationExpressionSyntax call } } argument when m.GetSymbolInfo(call).Symbol is IMethodSymbol method:
                    if (GodotAddedNode(call, method) is ExpressionSyntax added)
                    {
                        adds = added == argument.Expression;
                        return !adds ? GodotAt.Left : GodotSure(call, m) ? GodotAt.Placed : GodotAt.Left | GodotAt.Placed; // (`other?.AddChild(node);`)
                    }
                    if (method.DeclaringSyntaxReferences.Length == 0)
                        break;
                    if (!(ParameterOf(argument, method) is IParameterSymbol parameter) || parameter.RefKind != RefKind.None || parameter.IsParams)
                        return GodotAt.Placed;
                    var does = GodotHanded(parameter, out by);
                    // (one that says whether it did is asked: `if (!TryPlace(node)) node.QueueFree();`)
                    return does == (GodotAt.Left | GodotAt.Placed) && !method.ReturnsVoid && !(call.Parent is ExpressionStatementSyntax) ? GodotAt.Placed : does;
                case MemberAccessExpressionSyntax of when of.Expression == value:
                    return of.Parent is InvocationExpressionSyntax on && m.GetSymbolInfo(on).Symbol is IMethodSymbol its && GodotPlacesItself(its) ? GodotAt.Placed : GodotAt.Left;
                case ConditionalAccessExpressionSyntax maybe when maybe.Expression == value:
                    return maybe.WhenNotNull is InvocationExpressionSyntax asked && m.GetSymbolInfo(asked).Symbol is IMethodSymbol called && GodotPlacesItself(called) ? GodotAt.Placed : GodotAt.Left;
                case ReturnStatementSyntax _:
                case ArrowExpressionClauseSyntax _:
                    return GodotAt.Placed; // (what calls it has it)
            }
            return GodotGoesOn(value, m) ? GodotAt.Placed : GodotAt.Left;
        }

        // `node.QueueFree()`, or a method of its own that adds it or frees it: `other.AddChild(this);`
        static bool GodotPlacesItself(IMethodSymbol method) =>
            method.Name is "QueueFree" or "Free" && IsGodot(method.ContainingType)
            || method.DeclaringSyntaxReferences.Any(r => r.GetSyntax().DescendantNodes().OfType<InvocationExpressionSyntax>().Any(call =>
                CalledName(call) is "AddChild" or "AddSibling" && call.ArgumentList.Arguments.Any(one => one.Expression is ThisExpressionSyntax)
                || CalledName(call) is "QueueFree" or "Free" && (ReceiverOf(call) == null || ReceiverOf(call) is ThisExpressionSyntax)));

        readonly Dictionary<IParameterSymbol, (GodotAt Does, IParameterSymbol By)> godotHanded = new Dictionary<IParameterSymbol, (GodotAt, IParameterSymbol)>(SymbolEqualityComparer.Default);

        // What a method of the game's does with a node it's given
        GodotAt GodotHanded(IParameterSymbol parameter, out IParameterSymbol by)
        {
            by = null;
            parameter = (IParameterSymbol)parameter.OriginalDefinition;
            if (godotHanded.TryGetValue(parameter, out var known))
            {
                by = known.By;
                return known.Does;
            }
            godotHanded[parameter] = (GodotAt.Placed, null); // (one that calls itself: the other ways say)
            var does = GodotAt.Placed;
            if (parameter.ContainingSymbol is IMethodSymbol { IsAbstract: false, IsVirtual: false, IsOverride: false } method && method.DeclaringSyntaxReferences.Length == 1
                && method.DeclaringSyntaxReferences[0].GetSyntax() is var of && ModelOf(of.SyntaxTree) is CachedModel m)
            {
                var (body, arrow) = of switch
                {
                    BaseMethodDeclarationSyntax said => (said.Body, said.ExpressionBody),
                    LocalFunctionStatementSyntax said => (said.Body, said.ExpressionBody),
                    _ => (null, null),
                };
                if (body != null)
                {
                    var ways = GodotWaysOf(body.Statements, parameter, m);
                    does = !ways.Placed ? GodotAt.Left : ways.Left ? GodotAt.Left | GodotAt.Placed : GodotAt.Placed;
                    by = does == (GodotAt.Left | GodotAt.Placed) ? ways.By ?? parameter : null;
                }
                else if (arrow != null)
                {
                    does = GodotPlaces(arrow.Expression, parameter, m, out by, out _);
                }
            }
            godotHanded[parameter] = (does, by);
            return does;
        }

        // Each node that code makes and hands on: to a method of the game's, or back to what called it
        void GodotLearnHanded()
        {
            if (!IsGodotHost)
                return;
            var seen = new HashSet<SyntaxNode>();
            // (a method that returns one gives it to each line that calls it)
            void callers(SyntaxNode body, CachedModel m)
            {
                foreach (var (call, its) in GodotCallsOf(body == null ? null : m.GetDeclaredSymbol(body) as IMethodSymbol))
                    follow(call, its, true);
            }
            bool returns(SyntaxNode body, ISymbol name, CachedModel m) => (name is ILocalSymbol || name is IParameterSymbol) && body != null
                && body.DescendantNodes().OfType<IdentifierNameSyntax>().Any(id => id.Identifier.ValueText == name.Name && Same(m.GetSymbolInfo(id).Symbol, name) && BodyAround(id) == body
                    && GodotWhole(id).Parent is ReturnStatementSyntax or ArrowExpressionClauseSyntax);
            void follow(ExpressionSyntax made, CachedModel m, bool back)
            {
                var value = GodotWhole(made);
                if (!seen.Add(value) || !GodotGoesOn(value, m)) // (one that no way adds is said where it's made)
                    return;
                switch (value.Parent)
                {
                    case ArgumentSyntax { Parent: { Parent: InvocationExpressionSyntax call } } argument when m.GetSymbolInfo(call).Symbol is IMethodSymbol { DeclaringSyntaxReferences: { Length: > 0 } } method:
                        if (ParameterOf(argument, method) is IParameterSymbol parameter && GodotHanded(parameter, out var by) == (GodotAt.Left | GodotAt.Placed) && by != null)
                            GodotSayHanded(by);
                        if (method.DeclaringSyntaxReferences[0].GetSyntax() is var of && returns(of, ParameterOf(argument, method), ModelOf(of.SyntaxTree)))
                            follow(call, m, true);
                        break;
                    case ReturnStatementSyntax _:
                    case ArrowExpressionClauseSyntax _:
                        callers(BodyAround(value), m);
                        break;
                    case EqualsValueClauseSyntax { Parent: VariableDeclaratorSyntax { Parent: { Parent: LocalDeclarationStatementSyntax line } } declared }:
                        given(m.GetDeclaredSymbol(declared), line);
                        break;
                    case AssignmentExpressionSyntax { Parent: ExpressionStatementSyntax line } set:
                        given(m.GetSymbolInfo(Uncast(set.Left)).Symbol, line);
                        break;
                }
                void given(ISymbol name, StatementSyntax line)
                {
                    // (one that this very line makes is said as that is written: GodotSpawnLine, GodotMadeValue)
                    if ((!back || !GodotSayLeft(value, name, line, m)) && returns(BodyAround(line), name, m))
                        callers(BodyAround(line), m);
                }
            }
            foreach (var one in godotInstantiations)
                follow(one.Call, ModelOf(one.Call.SyntaxTree), false);
        }

        // A value, with the casts around it, the `?:` it is a side of and the `??`
        static ExpressionSyntax GodotWhole(ExpressionSyntax value)
        {
            value = WithCasts(value);
            while (value.Parent is ConditionalExpressionSyntax either && either.Condition != value || value.Parent is BinaryExpressionSyntax b && b.IsKind(SyntaxKind.CoalesceExpression))
                value = WithCasts((ExpressionSyntax)value.Parent);
            return value;
        }

        // A name given a node that is in the match from there on, where a way on from there leaves it out. Whether there is one
        bool GodotSayLeft(ExpressionSyntax made, ISymbol name, StatementSyntax line, CachedModel m)
        {
            if (name == null)
                return false;
            var ways = GodotWaysOf(GodotRest(line), name, m);
            if (!ways.Placed || !ways.Left)
                return false;
            if (ways.By != null)
                GodotSayHanded(ways.By);
            else if (GodotRest(line).Select(after => GodotMayAdd(after, name, m)).FirstOrDefault(maybe => maybe != null) is ConditionalAccessExpressionSyntax maybe)
                GodotSayMayAdd(maybe, name.Name);
            else
                RefuseAt(made, "PGC0003", $"`{name.Name}` is in the match from this line on, and not every way on from here adds it to the scene. Have each way call `AddChild({name.Name})` or `{name.Name}.QueueFree()`, with no return or wait before that.");
            return true;
        }

        void GodotSayHanded(IParameterSymbol by)
        {
            string node = by.Name;
            var at = by.DeclaringSyntaxReferences[0].GetSyntax();
            if (BodyAround(at) is SyntaxNode of && GodotMayAdd(of, by, ModelOf(at.SyntaxTree)) is ConditionalAccessExpressionSyntax maybe)
                GodotSayMayAdd(maybe, node);
            else
                RefuseAt(at, "PGC0003", $"`{by.ContainingSymbol.Name}` is given a node that is in the match already, and not every way through it adds `{node}` to the scene. Have each way call `AddChild({node})` or `{node}.QueueFree()`, with no return or wait before that.");
        }

        static bool GodotWaits(SyntaxNode node) =>
            node.DescendantNodesAndSelf(at => !(at is AnonymousFunctionExpressionSyntax || at is LocalFunctionStatementSyntax)).Any(at => at is AwaitExpressionSyntax or YieldStatementSyntax);
    }
}
