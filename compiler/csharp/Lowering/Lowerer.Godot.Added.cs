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
        // Where a node may be at a line, by the ways that lead there
        [Flags]
        enum GodotAt
        {
            Nowhere = 0,   // (no way leads there)
            Left = 1,      // As it was made
            Under = 2,     // In the scene, under a node of the match
            Top = 4,       // In the scene, under nothing the match has: `AddSibling`, and any body
            Gone = 8,      // Freed, or kept by what adds it where these lines don't say
        }

        static readonly GodotAt[] GodotPlaces = { GodotAt.Left, GodotAt.Under, GodotAt.Top };

        sealed class GodotWays
        {
            public GodotAt End;                        // Where the lines leave the node, whichever way they are left
            public GodotAt Yes, No;                    // ...where they return true, and false
            public GodotAt Back;                       // ...where they return the node itself
            public ISymbol By;                         // The parameter of a method that is given the node, or the method that it's called on, whose own ways leave it out
            public InvocationExpressionSyntax Loops;   // What adds it each time a loop runs
            public InvocationExpressionSyntax Twice;   // What adds it where it's in the scene already
            public InvocationExpressionSyntax Maybe;   // ...where only some of the ways to there have added it
            public ExpressionSyntax Asks;              // What asks if it has a parent, where the match has none for one that is added

            public bool Left => (End & GodotAt.Left) != 0;
            public bool Placed => (End & ~GodotAt.Left) != 0 || Back != 0;
            public bool Wrong => Left && Placed;
            public bool Again => Loops != null || Twice != null || Maybe != null;

            // What another's lines say that these run
            public void Say(GodotWays its)
            {
                Loops ??= its.Loops;
                Twice ??= its.Twice;
                Maybe ??= its.Maybe;
                Asks ??= its.Asks;
            }
        }

        // `other?.AddChild(node);` of a node by this name, which adds nothing where `other` is null, in a line or anywhere in one.
        // null for none
        ConditionalAccessExpressionSyntax GodotMayAdd(SyntaxNode line, ISymbol name, CachedModel m) =>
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

        // Every way through these lines, from one where the node a name has is `from`. A method's own symbol is the name of the node
        // it's called on
        GodotWays GodotWaysOf(IEnumerable<StatementSyntax> lines, ISymbol name, CachedModel m, GodotAt from = GodotAt.Left)
        {
            var walk = new GodotWalk(this, lines.ToList(), name, m);
            walk.Run(from);
            return walk.Ways;
        }

        // The walk of a method's lines, or of some of them. `at` is where the node is by then, all through
        sealed class GodotWalk
        {
            public readonly GodotWays Ways = new GodotWays();
            readonly Lowerer lowerer;
            readonly IReadOnlyList<StatementSyntax> lines;
            readonly CachedModel m;
            readonly ISymbol name;
            readonly bool itself, own;                                                                   // It's the node the code is of; and no field, which other code can change
            readonly HashSet<ISymbol> names = new HashSet<ISymbol>(SymbolEqualityComparer.Default);      // (`var other = node;` and `node is Boss boss` name it too)
            readonly HashSet<string> spelled = new HashSet<string>(StringComparer.Ordinal);
            bool again;                                  // In a loop, past its first time
            GodotOut around;
            InvocationExpressionSyntax asked;            // A call that is a test itself: `if (!TryPlace(node))`
            (GodotAt Yes, GodotAt No)? answer;           // ...and what it says

            public GodotWalk(Lowerer lowerer, IReadOnlyList<StatementSyntax> lines, ISymbol name, CachedModel m)
            {
                this.lowerer = lowerer;
                this.lines = lines;
                this.m = m;
                this.name = Definition(name);
                itself = name is IMethodSymbol;
                own = itself || name is ILocalSymbol || name is IParameterSymbol;
                if (!itself)
                    Names(this.name);
                foreach (var line in lines)
                    Others(line);
            }

            void Names(ISymbol one)
            {
                names.Add(one);
                spelled.Add(one.Name);
            }

            // The other names the lines give it
            void Others(SyntaxNode node)
            {
                if (!Touches(node))
                    return;
                foreach (var at in node.DescendantNodes())
                {
                    if (at is VariableDeclaratorSyntax { Initializer: { Value: var given } } declared && Use(Uncast(given), out _) != null && m.GetDeclaredSymbol(declared) is ILocalSymbol local && !lowerer.GodotGivenAgain(local, m))
                        Names(local);
                    else if (at is IsPatternExpressionSyntax asks && Use(Uncast(asks.Expression), out _) != null && GodotNamed(asks.Pattern) is SingleVariableDesignationSyntax named && m.GetDeclaredSymbol(named) is ILocalSymbol other)
                        Names(other);
                }
            }

            // Whether there is anything of the node in some code, or that may be
            bool Touches(SyntaxNode node) => itself || lowerer.GodotSpelled(node).Overlaps(spelled) || !own && lowerer.GodotCalls(node);

            // The use of the node that some code is, with what is before its dot. `sure`: it's this one's, and not the same field of another
            ExpressionSyntax Use(SyntaxNode node, out bool sure)
            {
                sure = true;
                if (itself && node is ThisExpressionSyntax self)
                    return self;
                node = (node as MemberAccessExpressionSyntax)?.Name ?? (node as MemberBindingExpressionSyntax)?.Name ?? node;
                if (!(node is SimpleNameSyntax id) || !spelled.Contains(id.Identifier.ValueText) || !(Definition(m.GetSymbolInfo(id).Symbol) is ISymbol symbol) || !names.Contains(symbol))
                    return null;
                var whole = WithReceiver(id);
                sure = symbol is ILocalSymbol || symbol is IParameterSymbol || whole == id || whole is MemberAccessExpressionSyntax { Expression: ThisExpressionSyntax _ };
                return whole;
            }

            public void Run(GodotAt from) => Leave(Lines(lines, from));

            // `=> ...` of a method
            public void Run(ExpressionSyntax arrow, bool gives, GodotAt from)
            {
                Others(arrow.Parent);
                if (gives)
                    Return(arrow, from);
                else
                    Leave(Value(arrow, from));
            }

            GodotAt Leave(GodotAt at)
            {
                Ways.End |= at;
                Ways.Yes |= at;
                Ways.No |= at;
                return GodotAt.Nowhere;
            }

            GodotAt Return(ExpressionSyntax value, GodotAt at)
            {
                if (value == null || m.GetTypeInfo(value).Type?.SpecialType != SpecialType.System_Boolean)
                    return Leave(Value(value, at));
                Test(value, at, out var yes, out var no);
                Ways.End |= yes | no;
                Ways.Yes |= yes;
                Ways.No |= no;
                return GodotAt.Nowhere;
            }

            // The code waits, or the name is given another node: one that isn't added by then is left out
            GodotAt Lost(GodotAt at, GodotAt then)
            {
                Ways.End |= at & GodotAt.Left;
                return at == GodotAt.Nowhere ? at : then;
            }

            GodotAt Lines(IReadOnlyList<StatementSyntax> of, GodotAt at)
            {
                foreach (var line in of)
                {
                    if (at == GodotAt.Nowhere)
                        return at;
                    at = Line(line, at);
                }
                return at;
            }

            GodotAt Line(StatementSyntax line, GodotAt at)
            {
                switch (line)
                {
                    case BlockSyntax block:
                        return Lines(block.Statements, at);
                    case IfStatementSyntax test:
                        Test(test.Condition, at, out var yes, out var no);
                        return Lines(StatementsOf(test.Statement), yes) | (test.Else == null ? no : Lines(StatementsOf(test.Else.Statement), no));
                    case SwitchStatementSyntax by:
                    {
                        at = Value(by.Expression, at);
                        var here = around = new GodotOut { Switch = true, Around = around };
                        var past = by.Sections.Any(section => section.Labels.Any(label => label is DefaultSwitchLabelSyntax)) ? GodotAt.Nowhere : at;
                        foreach (var section in by.Sections)
                            past |= Lines(section.Statements, at);
                        around = here.Around;
                        return past | here.Breaks;
                    }
                    case WhileStatementSyntax turns:
                        return Loop(turns.Condition, Array.Empty<ExpressionSyntax>(), turns.Statement, false, at);
                    case DoStatementSyntax turns:
                        return Loop(turns.Condition, Array.Empty<ExpressionSyntax>(), turns.Statement, true, at);
                    case ForStatementSyntax turns:
                        at = Value(turns.Declaration, at);
                        foreach (var start in turns.Initializers)
                            at = Value(start, at);
                        return Loop(turns.Condition, turns.Incrementors, turns.Statement, false, at);
                    case CommonForEachStatementSyntax each:
                        return Loop(null, null, each.Statement, false, Value(each.Expression, at));
                    case BreakStatementSyntax _ when around != null:
                        around.Breaks |= at;
                        return GodotAt.Nowhere;
                    case ContinueStatementSyntax _:
                    {
                        var of = around;
                        while (of != null && of.Switch)
                            of = of.Around;
                        if (of == null)
                            return Leave(at);
                        of.Continues |= at;
                        return GodotAt.Nowhere;
                    }
                    case ReturnStatementSyntax gives:
                        return Return(gives.Expression, at);
                    case BreakStatementSyntax _:
                    case GotoStatementSyntax _:
                    case ThrowStatementSyntax _:
                        return Leave(at);
                    case LocalFunctionStatementSyntax _:
                        return at;
                    case LabeledStatementSyntax said:
                        return Line(said.Statement, at);
                    case CheckedStatementSyntax inside:
                        return Lines(inside.Block.Statements, at);
                    case UsingStatementSyntax inside:
                        return Lines(StatementsOf(inside.Statement), Value((SyntaxNode)inside.Declaration ?? inside.Expression, at));
                    case TryStatementSyntax tried:
                    {
                        var past = Lines(tried.Block.Statements, at);
                        foreach (var caught in tried.Catches)
                            past |= Lines(caught.Block.Statements, at);
                        return tried.Finally == null ? past : Lines(tried.Finally.Block.Statements, past);
                    }
                    case YieldStatementSyntax waits:
                        at = Value(waits.Expression, at);
                        return waits.IsKind(SyntaxKind.YieldBreakStatement) ? Leave(at) : Lost(at, own ? at : GodotAt.Gone);
                }
                return Value(line, at);
            }

            // `steps` null: a `foreach`, which ends whenever what it goes over does
            GodotAt Loop(ExpressionSyntax test, IEnumerable<ExpressionSyntax> steps, StatementSyntax body, bool first, GodotAt at)
            {
                void asks(GodotAt from, out GodotAt more, out GodotAt over)
                {
                    more = over = from;
                    if (steps != null)
                        Test(test, from, out more, out over);
                }
                var here = around = new GodotOut { Around = around };
                bool before = again;
                var past = GodotAt.Nowhere;
                if (!first)
                    asks(at, out at, out past);
                for (int turn = 0; turn < 2; turn++) // (what the second one starts from is all that any later one does)
                {
                    again |= turn > 0;
                    var end = Lines(StatementsOf(body), at) | here.Continues;
                    foreach (var step in steps ?? Array.Empty<ExpressionSyntax>())
                        end = Value(step, end);
                    asks(end, out var more, out var over);
                    past |= over;
                    at |= more;
                }
                again = before;
                around = here.Around;
                return past | here.Breaks;
            }

            // Where the node is once a test is true, and once it's false
            void Test(ExpressionSyntax test, GodotAt at, out GodotAt yes, out GodotAt no)
            {
                yes = at;
                no = GodotAt.Nowhere;
                if (test == null || at == GodotAt.Nowhere) // (`for (;;)`)
                    return;
                test = Strip(test);
                if (m.GetConstantValue(test) is { HasValue: true, Value: bool always })
                {
                    if (!always)
                        (yes, no) = (no, yes);
                    return;
                }
                GodotAt first, second;
                switch (test)
                {
                    case PrefixUnaryExpressionSyntax not when not.IsKind(SyntaxKind.LogicalNotExpression):
                        Test(not.Operand, at, out no, out yes);
                        return;
                    case BinaryExpressionSyntax both when both.IsKind(SyntaxKind.LogicalAndExpression):
                        Test(both.Left, at, out first, out no);
                        Test(both.Right, first, out yes, out second);
                        no |= second;
                        return;
                    case BinaryExpressionSyntax either when either.IsKind(SyntaxKind.LogicalOrExpression):
                        Test(either.Left, at, out yes, out first);
                        Test(either.Right, first, out second, out no);
                        yes |= second;
                        return;
                }
                if (There(test) is bool there) // (one that was freed, or that other code has, may be none)
                {
                    yes = there ? at : at & GodotAt.Gone;
                    no = there ? at & GodotAt.Gone : at;
                    return;
                }
                if (AsksParent(test, out bool none))
                {
                    if ((at & GodotAt.Top) != 0)
                        Ways.Asks ??= test;
                    yes = at & (GodotAt.Left | GodotAt.Gone);
                    no = at & ~GodotAt.Left;
                    if (!none)
                        (yes, no) = (no, yes);
                    return;
                }
                var (outer, its) = (asked, answer);
                (asked, answer) = (test as InvocationExpressionSyntax, null);
                at = Value(test, at);
                (yes, no) = answer is (GodotAt, GodotAt) says && (says.Yes | says.No) == at ? says : (at, at);
                (asked, answer) = (outer, its);
            }

            // `node != null`, `node is not null`, `node is Boss` of a Boss, `IsInstanceValid(node)`: true of a node code has just made,
            // and false for the reverse. null for any other test
            bool? There(ExpressionSyntax test)
            {
                bool of(ExpressionSyntax e) => e != null && Use(Uncast(e), out _) != null;
                switch (test)
                {
                    case BinaryExpressionSyntax b when (b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression)) && (IsNull(b.Left) ? of(b.Right) : IsNull(b.Right) && of(b.Left)):
                        return b.IsKind(SyntaxKind.NotEqualsExpression);
                    case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.IsExpression) && of(b.Left) && Always(b.Left, m.GetTypeInfo(b.Right).Type):
                        return true;
                    case IsPatternExpressionSyntax asks when of(asks.Expression):
                    {
                        var pattern = asks.Pattern;
                        bool there = true;
                        for (; pattern is UnaryPatternSyntax || pattern is ParenthesizedPatternSyntax; pattern = (pattern as UnaryPatternSyntax)?.Pattern ?? ((ParenthesizedPatternSyntax)pattern).Pattern)
                            there ^= pattern is UnaryPatternSyntax;
                        return pattern switch
                        {
                            ConstantPatternSyntax none when IsNull(none.Expression) => !there,
                            ConstantPatternSyntax type when Always(asks.Expression, m.GetSymbolInfo(type.Expression).Symbol as ITypeSymbol) => there,
                            TypePatternSyntax type when Always(asks.Expression, m.GetTypeInfo(type.Type).Type) => there,
                            DeclarationPatternSyntax type when Always(asks.Expression, m.GetTypeInfo(type.Type).Type) => there,
                            RecursivePatternSyntax any when any.PositionalPatternClause == null && (any.PropertyPatternClause?.Subpatterns.Count ?? 0) == 0 && (any.Type == null || Always(asks.Expression, m.GetTypeInfo(any.Type).Type)) => there,
                            _ => (bool?)null,
                        };
                    }
                    case InvocationExpressionSyntax call when CalledName(call) == "IsInstanceValid" && call.ArgumentList.Arguments.Count == 1 && of(call.ArgumentList.Arguments[0].Expression):
                        return true;
                }
                return null;
            }

            bool Always(ExpressionSyntax node, ITypeSymbol type) => type is INamedTypeSymbol named && m.GetTypeInfo(node).Type is INamedTypeSymbol its && IsUnder(its, named);

            // `node.GetParent() == null`: whether it's in the scene. `none`: that it isn't
            bool AsksParent(ExpressionSyntax test, out bool none)
            {
                if (test is InvocationExpressionSyntax asked && CalledName(asked) == "IsInsideTree" && (ReceiverOf(asked) is ExpressionSyntax whose ? Use(Uncast(whose), out _) != null : itself))
                {
                    Ways.Asks ??= test; // (nothing in the match says)
                    return none = false;
                }
                bool of(ExpressionSyntax e) => Uncast(e) is InvocationExpressionSyntax call && CalledName(call) is "GetParent" or "GetParentOrNull"
                    && (ReceiverOf(call) is ExpressionSyntax on ? Use(Uncast(on), out _) != null : itself);
                none = test.IsKind(SyntaxKind.EqualsExpression);
                if (test is BinaryExpressionSyntax b && (none || b.IsKind(SyntaxKind.NotEqualsExpression)))
                    return IsNull(b.Left) ? of(b.Right) : IsNull(b.Right) && of(b.Left);
                if (!(test is IsPatternExpressionSyntax asks) || !of(asks.Expression))
                    return false;
                none = asks.Pattern is ConstantPatternSyntax;
                return ((asks.Pattern as ConstantPatternSyntax ?? (asks.Pattern as UnaryPatternSyntax)?.Pattern as ConstantPatternSyntax)?.Expression is ExpressionSyntax one && IsNull(one));
            }

            // Where the node is once some code has run
            GodotAt Value(SyntaxNode node, GodotAt at)
            {
                if (node == null || at == GodotAt.Nowhere)
                    return at;
                if (!Touches(node))
                    return lowerer.GodotWaits(node) ? Lost(at, at) : at;
                switch (node)
                {
                    case InvocationExpressionSyntax deferred when GodotLater(deferred) is InvocationExpressionSyntax adds:
                        return Value(adds, at);
                    case AnonymousFunctionExpressionSyntax later: // (runs whenever)
                        return later.DescendantNodes().Any(inside => Use(inside, out _) is ExpressionSyntax used && used == inside && lowerer.GodotGoesOn(used, m)) ? GodotAt.Gone : at;
                    case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.LogicalAndExpression) || b.IsKind(SyntaxKind.LogicalOrExpression):
                    case PrefixUnaryExpressionSyntax not when not.IsKind(SyntaxKind.LogicalNotExpression):
                        Test((ExpressionSyntax)node, at, out var yes, out var no);
                        return yes | no;
                    case BinaryExpressionSyntax either when either.IsKind(SyntaxKind.CoalesceExpression):
                        at = Value(either.Left, at);
                        return at | Value(either.Right, at);
                    case ConditionalExpressionSyntax either:
                        Test(either.Condition, at, out yes, out no);
                        return Value(either.WhenTrue, yes) | Value(either.WhenFalse, no);
                    case ConditionalAccessExpressionSyntax maybe:
                    {
                        bool always = Use(Uncast(maybe.Expression), out _) != null || maybe.WhenNotNull is InvocationExpressionSyntax asks && lowerer.GodotSure(asks, m);
                        at = Value(maybe.Expression, at);
                        return Value(maybe.WhenNotNull, at) | (always ? GodotAt.Nowhere : at);
                    }
                    case SwitchExpressionSyntax by:
                    {
                        at = Value(by.GoverningExpression, at);
                        var past = GodotAt.Nowhere;
                        foreach (var arm in by.Arms)
                            past |= Value(arm.Expression, Value(arm.WhenClause, at));
                        return past;
                    }
                    case AwaitExpressionSyntax waits:
                        at = Value(waits.Expression, at);
                        return Lost(at, own ? at : GodotAt.Gone);
                    case AssignmentExpressionSyntax set when Use(Uncast(set.Left), out bool its) != null && its || set.Left is TupleExpressionSyntax many && many.Arguments.Any(one => Use(Uncast(one.Expression), out bool same) != null && same):
                    {
                        if (set.IsKind(SyntaxKind.CoalesceAssignmentExpression))
                            return at | Value(set.Right, at);
                        at = Value(set.Right, at);
                        // (`node = node.With(3);`)
                        return Uncast(set.Right) is InvocationExpressionSyntax gives && Givers(gives).Any() ? at : Lost(at, GodotAt.Gone);
                    }
                }
                foreach (var child in node.ChildNodes())
                    at = Value(child, at);
                if (Use(node, out bool sure) is ExpressionSyntax use && use == node)
                    return sure ? Used(use, at) : Used(use, at) == at ? at : GodotAt.Gone;
                if (node is InvocationExpressionSyntax call && m.GetSymbolInfo(call).Symbol is IMethodSymbol method)
                {
                    bool mine = ReceiverOf(call) == null && !(call.Expression is MemberBindingExpressionSyntax);
                    if (itself && mine && !method.IsStatic && method.MethodKind != MethodKind.LocalFunction)
                        return Called(call, method, at); // (`Enter();`)
                    if (method.DeclaringSyntaxReferences.Length == 0 || own && method.MethodKind != MethodKind.LocalFunction)
                        return at;
                    // A method that adds what a field has, or a local function what a local around it does
                    if (mine || ReceiverOf(call) is ThisExpressionSyntax)
                        return Passed(name, method, call, at);
                    return method.DeclaringSyntaxReferences.Any(r => lowerer.GodotGoesOn(name, r.GetSyntax(), 0, lowerer.ModelOf(r.SyntaxTree))) ? GodotAt.Gone : at;
                }
                return at;
            }

            // The nodes a call gives back that this one is among: `Named(node)`, `node.With(3)`
            IEnumerable<ISymbol> Givers(InvocationExpressionSyntax call)
            {
                if (!(m.GetSymbolInfo(call).Symbol is IMethodSymbol { ReturnsVoid: false, DeclaringSyntaxReferences: { Length: > 0 } } method))
                    yield break;
                foreach (var argument in call.ArgumentList.Arguments)
                    if (Use(Uncast(argument.Expression), out _) != null && GodotParameter(argument, method) is IParameterSymbol parameter && lowerer.GodotGivesBack(parameter, method))
                        yield return parameter;
                if (ReceiverOf(call) is ExpressionSyntax on ? Use(Uncast(on), out _) != null : itself && !method.IsStatic)
                    if (GodotCalledOn(method) is ISymbol own && lowerer.GodotGivesBack(own, method))
                        yield return own;
            }

            // ...once what it's used for has
            GodotAt Used(ExpressionSyntax use, GodotAt at)
            {
                var value = GodotWhole(use);
                switch (value.Parent)
                {
                    case ArgumentSyntax { Parent: { Parent: InvocationExpressionSyntax call } } argument when m.GetSymbolInfo(call).Symbol is IMethodSymbol method:
                        if (GodotAddedNode(call, method) is ExpressionSyntax added)
                            return added == argument.Expression ? Adds(call, method, value, at) : at;
                        if (method.DeclaringSyntaxReferences.Length == 0)
                            break;
                        if (!(GodotParameter(argument, method) is IParameterSymbol parameter) || parameter.RefKind != RefKind.None || parameter.IsParams)
                            return argument.RefKindKeyword.IsKind(SyntaxKind.OutKeyword) ? Lost(at, GodotAt.Gone) : GodotAt.Gone;
                        return Passed(parameter, method, call, at);
                    case MemberAccessExpressionSyntax of when of.Expression == value:
                        return of.Parent is InvocationExpressionSyntax on && on.Expression == of && m.GetSymbolInfo(on).Symbol is IMethodSymbol its ? Called(on, its, at) : at;
                    case ConditionalAccessExpressionSyntax maybe when maybe.Expression == value:
                        return GodotFirstAsked(maybe) is InvocationExpressionSyntax first && m.GetSymbolInfo(first).Symbol is IMethodSymbol called ? Called(first, called, at) : at;
                    case ReturnStatementSyntax _:
                    case ArrowExpressionClauseSyntax _: // (what calls it has it)
                        Ways.Back |= at;
                        return GodotAt.Nowhere;
                    case EqualsValueClauseSyntax { Parent: VariableDeclaratorSyntax declared } when names.Contains(m.GetDeclaredSymbol(declared)):
                    case IsPatternExpressionSyntax _:
                        return at;
                }
                if ((at & GodotAt.Left) == 0)
                    return at;
                var then = lowerer.GodotOnward(value, m);
                Ways.Say(then);
                return at & ~GodotAt.Left | then.End;
            }

            GodotAt Adds(InvocationExpressionSyntax call, IMethodSymbol method, ExpressionSyntax node, GodotAt at)
            {
                if ((at & (GodotAt.Left | GodotAt.Gone)) == 0)
                    Ways.Twice ??= call;
                else if (again && (at & (GodotAt.Under | GodotAt.Top)) != 0)
                    Ways.Loops ??= call;
                else if ((at & GodotAt.Gone) == 0 && (at & (GodotAt.Under | GodotAt.Top)) != 0)
                    Ways.Maybe ??= call;
                var receiver = ReceiverOf(call);
                var above = receiver == null || receiver is ThisExpressionSyntax ? m.GetDeclaredSymbol(call.FirstAncestorOrSelf<TypeDeclarationSyntax>()) as ITypeSymbol : m.GetTypeInfo(receiver).Type;
                // (as GodotAddedTo has it)
                var tree = lowerer.GodotTreeOf(receiver, m, out _);
                bool under = tree == GodotTree.None && GodotAddsBy(call, method) == "AddChild" && above != null && !IsGodotBodyNode(above) && !IsGodotBodyNode(m.GetTypeInfo(node).Type) && !(receiver != null && IsGodotGetParent(receiver, m))
                    && (IsIdentity(above) || IsGodotComponent(above) || IsGodotEntityNode(above));
                return at & GodotAt.Gone | (tree == GodotTree.Owner && !IsGodotBodyNode(m.GetTypeInfo(node).Type) ? GodotAt.Under | GodotAt.Top : under ? GodotAt.Under : GodotAt.Top);
            }

            // Once a method that is called on it has run
            GodotAt Called(InvocationExpressionSyntax call, IMethodSymbol method, GodotAt at) =>
                method.Name is "QueueFree" or "Free" && IsGodot(method.ContainingType) ? GodotAt.Gone
                : method.DeclaringSyntaxReferences.Length == 0 ? at : Passed(GodotCalledOn(method), method, call, at);

            // Once a method of the game's has run, which has the node by a name of its own, or by this one
            GodotAt Passed(ISymbol by, IMethodSymbol method, InvocationExpressionSyntax call, GodotAt at)
            {
                GodotAt end = at & GodotAt.Gone, yes = end, no = end, back = GodotAt.Nowhere;
                foreach (var one in GodotPlaces)
                {
                    if ((at & one) == 0)
                        continue;
                    var does = lowerer.GodotHanded(by, method, one);
                    end |= does.End;
                    yes |= does.Yes;
                    no |= does.No;
                    back |= does.Back;
                    if (one == GodotAt.Left)
                        Ways.Say(does);
                    else if (does.Twice != null && (at & (GodotAt.Left | GodotAt.Gone)) == 0)
                        Ways.Twice ??= call;
                    else if (does.Twice != null && (at & GodotAt.Gone) == 0)
                        Ways.Maybe ??= call;
                    // (one that says whether it did leaves the rest to who calls it)
                    if (one == GodotAt.Left && does.Left && method.ReturnsVoid && ((does.End | does.Back) & (GodotAt.Under | GodotAt.Top)) != 0)
                        Ways.By ??= does.By ?? by;
                }
                if (method.ReturnsVoid || call.Parent is ExpressionStatementSyntax)
                    return end | back;
                if (call == asked)
                {
                    answer = (yes, no);
                    return yes | no;
                }
                // (what says whether it did is asked later)
                if ((end & GodotAt.Left) != 0 && (end & ~GodotAt.Left) != 0)
                    end = end & ~GodotAt.Left | GodotAt.Gone;
                return back == GodotAt.Nowhere ? end : end | Used(call, back);
            }
        }

        // The name that a pattern gives what it tests: `node is Boss boss`
        static SingleVariableDesignationSyntax GodotNamed(PatternSyntax pattern) =>
            ((pattern as DeclarationPatternSyntax)?.Designation ?? (pattern as RecursivePatternSyntax)?.Designation ?? (pattern as VarPatternSyntax)?.Designation) as SingleVariableDesignationSyntax;

        // `First()` of `node?.First()?.Second()`. null for no call
        static InvocationExpressionSyntax GodotFirstAsked(ConditionalAccessExpressionSyntax maybe)
        {
            var first = maybe.WhenNotNull;
            while (true)
                switch (first)
                {
                    case ConditionalAccessExpressionSyntax more: first = more.Expression; break;
                    case InvocationExpressionSyntax { Expression: MemberBindingExpressionSyntax _ } call: return call;
                    case InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax of }: first = of.Expression; break;
                    default: return null;
                }
        }

        // The parameter an argument is for, of the method as it is written
        static IParameterSymbol GodotParameter(ArgumentSyntax argument, IMethodSymbol method) => ParameterOf(argument, method) is IParameterSymbol its
            ? method.ReducedFrom is IMethodSymbol whole ? whole.Parameters[its.Ordinal + 1] : its.OriginalDefinition : null;

        // The name a method has the node that it's called on by: the method's own symbol, or the first parameter of an extension
        static ISymbol GodotCalledOn(IMethodSymbol method) => method.ReducedFrom is IMethodSymbol whole ? whole.Parameters[0] : method.OriginalDefinition;

        // Whether a method gives back the node it's called on, or a parameter: `return this;`
        bool GodotGivesBack(ISymbol name, IMethodSymbol method)
        {
            if (method.ReturnsVoid)
                return false;
            foreach (var reference in method.DeclaringSyntaxReferences)
            {
                var m = ModelOf(reference.SyntaxTree);
                if (Returned(reference.GetSyntax()).SelectMany(GodotSides).Any(one => name is IMethodSymbol ? one is ThisExpressionSyntax : Same(m.GetSymbolInfo(one).Symbol, name)))
                    return true;
            }
            return false;
        }

        readonly Dictionary<SyntaxNode, HashSet<string>> godotSpelled = new Dictionary<SyntaxNode, HashSet<string>>();
        readonly Dictionary<SyntaxNode, bool> godotWaits = new Dictionary<SyntaxNode, bool>(), godotCalls = new Dictionary<SyntaxNode, bool>();
        readonly Dictionary<ISymbol, bool> godotGivenAgain = new Dictionary<ISymbol, bool>(SymbolEqualityComparer.Default);

        // Every name some code has in it
        HashSet<string> GodotSpelled(SyntaxNode node)
        {
            if (!godotSpelled.TryGetValue(node, out var names))
                godotSpelled[node] = names = new HashSet<string>(node.DescendantNodesAndSelf().OfType<SimpleNameSyntax>().Select(name => name.Identifier.ValueText)
                    .Concat(node.DescendantNodesAndSelf().Select(at => at is SingleVariableDesignationSyntax named ? named.Identifier.ValueText : at is VariableDeclaratorSyntax declared ? declared.Identifier.ValueText : null).Where(name => name != null)), StringComparer.Ordinal);
            return names;
        }

        bool GodotCalls(SyntaxNode node)
        {
            if (!godotCalls.TryGetValue(node, out bool calls))
                godotCalls[node] = calls = node.DescendantNodesAndSelf().Any(at => at is InvocationExpressionSyntax);
            return calls;
        }

        bool GodotWaits(SyntaxNode node)
        {
            if (!godotWaits.TryGetValue(node, out bool waits))
                godotWaits[node] = waits = node.DescendantNodesAndSelf(at => !(at is AnonymousFunctionExpressionSyntax || at is LocalFunctionStatementSyntax)).Any(at => at is AwaitExpressionSyntax or YieldStatementSyntax);
            return waits;
        }

        // Whether a local, or a parameter, is given another value past where it's declared
        bool GodotGivenAgain(ISymbol name, CachedModel m)
        {
            if (!godotGivenAgain.TryGetValue(name, out bool again))
                godotGivenAgain[name] = again = !(name.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax().Ancestors().OfType<MemberDeclarationSyntax>().FirstOrDefault() is SyntaxNode member)
                    || GodotSpelled(member).Contains(name.Name) && AssignedIn(member, name, m) || member.DescendantNodes().OfType<TupleExpressionSyntax>().Any(many => many.Arguments.Any(one => IsWritten((SyntaxNode)one.Expression) && Same(m.GetSymbolInfo(one.Expression).Symbol, name)));
            return again;
        }

        // ---- What a method of the game's does with a node ----

        readonly Dictionary<(ISymbol, IMethodSymbol, GodotAt), GodotWays> godotHanded = new Dictionary<(ISymbol, IMethodSymbol, GodotAt), GodotWays>();
        readonly List<(ISymbol, IMethodSymbol, GodotAt)> godotHandedOpen = new List<(ISymbol, IMethodSymbol, GodotAt)>();
        int godotHandedOver = int.MaxValue; // The outermost of those that one inside it asked again

        // ...which it has as one of its parameters, as the node it's called on (its own symbol) or as a name that is this one's too
        GodotWays GodotHanded(ISymbol name, IMethodSymbol method, GodotAt from)
        {
            name = Definition(name);
            method = (method.ReducedFrom ?? method).OriginalDefinition;
            var key = (name, method, from);
            int depth = godotHandedOpen.IndexOf(key);
            if (depth >= 0)
                godotHandedOver = Math.Min(godotHandedOver, depth);
            if (godotHanded.TryGetValue(key, out var known))
                return known;
            depth = godotHandedOpen.Count;
            godotHandedOpen.Add(key);
            int over = godotHandedOver;
            godotHanded[key] = new GodotWays(); // (one that calls itself: the other ways say, and then it's asked again with those)
            GodotWays ways;
            while (true)
            {
                godotHandedOver = int.MaxValue;
                ways = depth % 48 == 47 ? GodotOnNewStack(() => GodotHandedOnce(name, method, from)) : GodotHandedOnce(name, method, from);
                var before = godotHanded[key];
                godotHanded[key] = ways;
                if (godotHandedOver > depth || before.End == ways.End && before.Yes == ways.Yes && before.No == ways.No && before.Back == ways.Back)
                    break;
            }
            godotHandedOpen.RemoveAt(depth);
            if (godotHandedOver < depth) // (what it says rests on one that isn't done)
                godotHanded.Remove(key);
            godotHandedOver = Math.Min(over, godotHandedOver < depth ? godotHandedOver : int.MaxValue);
            return ways;
        }

        // A node handed on through hundreds of methods, one calling the next, is followed through each inside the last: more
        // than the stack an editor's compiler gives
        static GodotWays GodotOnNewStack(Func<GodotWays> work)
        {
            GodotWays ways = null;
            System.Runtime.ExceptionServices.ExceptionDispatchInfo failed = null;
            var thread = new System.Threading.Thread(() =>
            {
                try { ways = work(); }
                catch (Exception e) { failed = System.Runtime.ExceptionServices.ExceptionDispatchInfo.Capture(e); }
            }, 8 << 20);
            thread.Start();
            thread.Join();
            failed?.Throw();
            return ways;
        }

        GodotWays GodotHandedOnce(ISymbol name, IMethodSymbol method, GodotAt from)
        {
            var ways = new GodotWays();
            bool any = false;
            foreach (var run in GodotRuns(method))
                foreach (var reference in run.DeclaringSyntaxReferences)
                {
                    var (body, arrow) = reference.GetSyntax() switch
                    {
                        BaseMethodDeclarationSyntax said => (said.Body, said.ExpressionBody),
                        LocalFunctionStatementSyntax said => (said.Body, said.ExpressionBody),
                        _ => (null, null),
                    };
                    if (body == null && arrow == null)
                        continue;
                    any = true;
                    var its = name is IMethodSymbol ? run : name is IParameterSymbol { ContainingSymbol: IMethodSymbol of } parameter && Same(of, method) ? run.Parameters[parameter.Ordinal] : name;
                    var walk = new GodotWalk(this, body == null ? Array.Empty<StatementSyntax>() : (IReadOnlyList<StatementSyntax>)body.Statements, its, ModelOf(reference.SyntaxTree));
                    if (body != null)
                        walk.Run(from);
                    else
                        walk.Run(arrow.Expression, !run.ReturnsVoid, from);
                    ways.End |= walk.Ways.End;
                    ways.Yes |= walk.Ways.Yes;
                    ways.No |= walk.Ways.No;
                    ways.Back |= walk.Ways.Back;
                    ways.By ??= walk.Ways.By;
                    ways.Say(walk.Ways);
                }
            if (!any)
                ways.End = ways.Yes = ways.No = from == GodotAt.Left ? GodotAt.Gone : from;
            return ways;
        }

        readonly Dictionary<IMethodSymbol, List<IMethodSymbol>> godotRuns = new Dictionary<IMethodSymbol, List<IMethodSymbol>>(SymbolEqualityComparer.Default);

        // The methods a call of one may run: itself, and each that overrides it, or that is an interface's here
        List<IMethodSymbol> GodotRuns(IMethodSymbol method)
        {
            if (godotRuns.TryGetValue(method, out var runs))
                return runs;
            runs = godotRuns[method] = new List<IMethodSymbol> { method };
            if (!(method.IsVirtual || method.IsAbstract || method.IsOverride))
                return runs;
            foreach (var tree in GameTrees(method.Name))
            {
                CachedModel m = null;
                foreach (var declared in tree.All<MethodDeclarationSyntax>())
                {
                    if (declared.Identifier.ValueText != method.Name || !((m ??= ModelOf(tree)).GetDeclaredSymbol(declared) is IMethodSymbol one) || Same(one, method))
                        continue;
                    bool under = method.ContainingType.TypeKind == TypeKind.Interface && Same(Definition(one.ContainingType.FindImplementationForInterfaceMember(method)), one);
                    for (var up = one.OverriddenMethod; up != null && !under; up = up.OverriddenMethod)
                        under = Same(Definition(up), method);
                    if (under)
                        runs.Add(one);
                }
            }
            return runs;
        }

        // ---- What becomes of one that is given a name, or put in a list ----

        readonly Dictionary<SyntaxNode, GodotWays> godotOnward = new Dictionary<SyntaxNode, GodotWays>();

        // ...by the lines after that. `End` is Left where none adds it, Gone where each way does (or code that isn't followed does),
        // and both where some do
        GodotWays GodotOnward(ExpressionSyntax value, CachedModel m)
        {
            if (godotOnward.TryGetValue(value, out var known))
                return known;
            var ways = godotOnward[value] = new GodotWays { End = GodotAt.Gone };
            if (!GodotGoesOn(value, m))
            {
                ways.End = GodotAt.Left;
                return ways;
            }
            GodotWays its = null;
            ISymbol name = null;
            switch (value.Parent)
            {
                case EqualsValueClauseSyntax { Parent: VariableDeclaratorSyntax { Parent: { Parent: LocalDeclarationStatementSyntax line } } declared }:
                    its = GodotWaysOf(GodotRest(line), name = m.GetDeclaredSymbol(declared), m);
                    break;
                case AssignmentExpressionSyntax { Parent: ExpressionStatementSyntax line } set when set.Right == value && (Uncast(set.Left) is IdentifierNameSyntax || Uncast(set.Left) is MemberAccessExpressionSyntax { Expression: ThisExpressionSyntax _ }):
                    its = GodotWaysOf(GodotRest(line), name = m.GetSymbolInfo(Uncast(set.Left)).Symbol, m);
                    break;
                case ArgumentSyntax { Parent: { Parent: InvocationExpressionSyntax call } } when ReceiverOf(call) is ExpressionSyntax held && m.GetSymbolInfo(call).Symbol is IMethodSymbol { DeclaringSyntaxReferences: { Length: 0 } } added && !IsGodot(added.ContainingType):
                    its = GodotListed(name = m.GetSymbolInfo(Uncast(held)).Symbol, call, m);
                    break;
            }
            if (its == null)
                return ways;
            ways.Say(its);
            ways.By = its.By;
            // (what calls the method may add it on the others)
            if (its.Left && its.Placed && !(BodyAround(value) is SyntaxNode body && GodotCallersGoOn(name, body, m)))
                ways.End |= GodotAt.Left;
            return ways;
        }

        // The loops over a list that a node is in, one after the other: `foreach (var node in Waiting) AddChild(node);`
        GodotWays GodotListed(ISymbol list, SyntaxNode after, CachedModel m)
        {
            var ways = new GodotWays { End = GodotAt.Left };
            if (list == null || !(BodyAround(after) is SyntaxNode body))
                return ways;
            foreach (var loop in body.DescendantNodes().OfType<ForEachStatementSyntax>().Where(loop => loop.SpanStart > after.Span.End && Same(m.GetSymbolInfo(Uncast(loop.Expression)).Symbol, list)))
            {
                var from = ways.End;
                ways.End = from & GodotAt.Gone;
                foreach (var one in GodotPlaces)
                {
                    if ((from & one) == 0)
                        continue;
                    var its = GodotWaysOf(StatementsOf(loop.Statement), m.GetDeclaredSymbol(loop), m, one);
                    ways.End |= its.End | its.Back;
                    if (one == GodotAt.Left)
                        ways.Say(its);
                }
            }
            return ways;
        }

        // Whether what calls a method adds what a name of the class's has, after each call
        bool GodotCallersGoOn(ISymbol name, SyntaxNode body, CachedModel m)
        {
            if (name is ILocalSymbol || name is IParameterSymbol { RefKind: RefKind.None })
                return false;
            var calls = GodotCallsOf(m.GetDeclaredSymbol(body) as IMethodSymbol);
            return calls.Count > 0 && calls.All(call => GodotGoesOn(name, call.Call, call.Call.Span.End, call.Model, new Dictionary<(SyntaxNode, int, string), bool>()));
        }

        // Each node that code makes and hands on: to a method of the game's, or back to what called it
        void GodotLearnHanded()
        {
            if (!IsGodotHost)
                return;
            var seen = new HashSet<(SyntaxNode, GodotAt)>();
            void handed(ISymbol name, IMethodSymbol method, InvocationExpressionSyntax call, CachedModel m, GodotAt at)
            {
                var back = GodotAt.Nowhere;
                foreach (var one in GodotPlaces)
                {
                    if ((at & one) == 0)
                        continue;
                    var does = GodotHanded(name, method, one);
                    back |= does.Back;
                    if (one != GodotAt.Left && does.Twice != null)
                        GodotSayTwice(call, m);
                    if (one != GodotAt.Left)
                        continue;
                    GodotSaySeen(does, m);
                    if (does.Left && method.ReturnsVoid && ((does.End | does.Back) & (GodotAt.Under | GodotAt.Top)) != 0)
                        GodotSayHanded(does.By ?? name);
                }
                if (back != GodotAt.Nowhere)
                    follow(call, m, back, true);
            }
            // (a method that returns one gives it to each line that calls it)
            void callers(SyntaxNode body, CachedModel m, GodotAt at)
            {
                foreach (var (call, its) in GodotCallsOf(body == null ? null : m.GetDeclaredSymbol(body) as IMethodSymbol))
                    follow(call, its, at, true);
            }
            // ...and one that has a parameter for it, to the name each has there
            void given(ISymbol name, IReadOnlyList<StatementSyntax> rest, SyntaxNode at, CachedModel m, GodotAt from, bool say)
            {
                if (name == null)
                    return;
                var back = GodotAt.Nowhere;
                foreach (var one in GodotPlaces)
                {
                    if ((from & one) == 0)
                        continue;
                    var ways = GodotWaysOf(rest, name, m, one);
                    back |= ways.Back;
                    if (one != GodotAt.Left && ways.Twice != null)
                        GodotSayTwice(ways.Twice, m);
                    if (one == GodotAt.Left && say && !GodotCallersGoOn(name, BodyAround(at), m))
                        GodotSayWays(ways, at, name, rest, m);
                }
                if (back != GodotAt.Nowhere)
                    callers(BodyAround(at), m, back);
                if (!(name is IParameterSymbol { RefKind: RefKind.Out } parameter))
                    return;
                var end = GodotWaysOf(rest, name, m).End;
                foreach (var (call, its) in GodotCallsOf(parameter.ContainingSymbol as IMethodSymbol))
                    if (call.ArgumentList.Arguments.FirstOrDefault(argument => Same(GodotParameter(argument, (IMethodSymbol)its.GetSymbolInfo(call).Symbol), Definition(parameter))) is ArgumentSyntax to
                        && call.FirstAncestorOrSelf<StatementSyntax>() is StatementSyntax line && seen.Add((to, end)))
                        given(to.Expression is DeclarationExpressionSyntax { Designation: SingleVariableDesignationSyntax named } ? its.GetDeclaredSymbol(named) : its.GetSymbolInfo(Uncast(to.Expression)).Symbol, GodotRest(line).Prepend(line).ToList(), to, its, end, true);
            }
            void follow(ExpressionSyntax made, CachedModel m, GodotAt at, bool back)
            {
                var value = GodotWhole(made);
                if (at == GodotAt.Nowhere || !seen.Add((value, at)) || !GodotGoesOn(value, m)) // (one that no way adds is said where it's made)
                    return;
                switch (value.Parent)
                {
                    case ArgumentSyntax { Parent: { Parent: InvocationExpressionSyntax call } } argument when m.GetSymbolInfo(call).Symbol is IMethodSymbol method:
                        if (GodotAddedNode(call, method) == argument.Expression && (at & GodotAt.Left) == 0)
                            GodotSayTwice(call, m);
                        else if (method.DeclaringSyntaxReferences.Length == 0 && GodotOnward(value, m) is GodotWays listed && (at & GodotAt.Left) != 0)
                            GodotSayWays(listed, call, null, null, m);
                        else if (method.DeclaringSyntaxReferences.Length > 0 && GodotParameter(argument, method) is IParameterSymbol { RefKind: RefKind.None } parameter)
                            handed(parameter, method, call, m, at);
                        break;
                    case MemberAccessExpressionSyntax { Parent: InvocationExpressionSyntax on } of when on.Expression == of && m.GetSymbolInfo(on).Symbol is IMethodSymbol { DeclaringSyntaxReferences: { Length: > 0 } } called:
                        handed(GodotCalledOn(called), called, on, m, at);
                        break;
                    case ReturnStatementSyntax _:
                    case ArrowExpressionClauseSyntax _:
                        callers(BodyAround(value), m, at);
                        break;
                    // (one that this very line makes is said as that is written: GodotSpawnLine, GodotMadeValue)
                    case EqualsValueClauseSyntax { Parent: VariableDeclaratorSyntax { Parent: { Parent: LocalDeclarationStatementSyntax line } } declared }:
                        given(m.GetDeclaredSymbol(declared), GodotRest(line), value, m, at, back);
                        break;
                    case AssignmentExpressionSyntax { Parent: ExpressionStatementSyntax line } set:
                        given(m.GetSymbolInfo(Uncast(set.Left)).Symbol, GodotRest(line), value, m, at, back);
                        break;
                }
            }
            foreach (var one in godotInstantiations)
                follow(one.Call, ModelOf(one.Call.SyntaxTree), GodotAt.Left, false);
        }

        // A value, with the casts around it, the `?:` it is a side of, the `??` and the arm of a switch
        static ExpressionSyntax GodotWhole(ExpressionSyntax value)
        {
            value = WithCasts(value);
            while (value.Parent is ConditionalExpressionSyntax either && either.Condition != value || value.Parent is BinaryExpressionSyntax b && b.IsKind(SyntaxKind.CoalesceExpression)
                || value.Parent is SwitchExpressionArmSyntax picked && picked.Expression == value)
                value = WithCasts((ExpressionSyntax)(value.Parent is SwitchExpressionArmSyntax arm ? arm.Parent : value.Parent));
            return value;
        }

        // ---- What is said of it ----

        // A name given a node that is in the match from there on, where a way on from there leaves it out. Whether there is one
        bool GodotSayLeft(ExpressionSyntax made, ISymbol name, StatementSyntax line, CachedModel m) =>
            name != null && GodotSayWays(GodotOnward(GodotWhole(made), m), made, name, GodotRest(line), m);

        // ...or adds it again. `name` null: one in a list
        bool GodotSayWays(GodotWays ways, SyntaxNode at, ISymbol name, IReadOnlyList<StatementSyntax> rest, CachedModel m)
        {
            bool said = GodotSaySeen(ways, m);
            if (!ways.Wrong || ways.Loops != null || ways.Maybe != null)
                return said;
            if (ways.By != null)
                GodotSayHanded(ways.By);
            else if (name == null)
                RefuseAt(at, "PGC0003", $"The node `{Short(at)}` keeps is in the match already, and not every way through the loop over it adds it to the scene. Have the loop call `AddChild` or `QueueFree` for each.");
            else if (rest.Select(after => GodotMayAdd(after, name, m)).FirstOrDefault(maybe => maybe != null) is ConditionalAccessExpressionSyntax maybe)
                GodotSayMayAdd(maybe, name.Name);
            else
                RefuseAt(at, "PGC0003", $"`{name.Name}` is in the match from this line on, and not every way on from here adds it to the scene. Have each way call `AddChild({name.Name})` or `{name.Name}.QueueFree()`, with no return or wait before that.");
            return true;
        }

        // What the lines do that is wrong wherever the node comes from. Whether there is any
        bool GodotSaySeen(GodotWays ways, CachedModel m)
        {
            if (ways.Loops != null)
                RefuseAt(ways.Loops, "PGC0003", $"`{Short(ways.Loops)}` adds one node each time its loop runs. Instantiate the scene in the loop, for a node each time, or add it once.");
            if (ways.Twice != null)
                GodotSayTwice(ways.Twice, m);
            if (ways.Maybe != null)
                GodotSayTwice(ways.Maybe, m, true);
            if (ways.Asks != null)
                RefuseAt(ways.Asks, "PGC0003", $"`{Short(ways.Asks)}` can't tell whether the node was added: in the match, one at the top of the scene has no parent, and neither has a physics body. Do it in an `else` of what adds the node, or keep that in a `bool`.");
            return ways.Again || ways.Asks != null;
        }

        // The nodes this was said of, by name: what adds one after that is said by it too
        readonly HashSet<ISymbol> godotAgain = new HashSet<ISymbol>(SymbolEqualityComparer.Default);

        // `maybe`: some of the ways to there haven't added it
        void GodotSayTwice(InvocationExpressionSyntax call, CachedModel m, bool maybe = false)
        {
            var added = m.GetSymbolInfo(call).Symbol is IMethodSymbol method ? GodotAddedNode(call, method) : null;
            string node = added == null ? null : Short(added);
            if (added != null && m.GetSymbolInfo(Uncast(added)).Symbol is ISymbol name)
                godotAgain.Add(name);
            RefuseAt(call, "PGC0003", maybe ? $"{(node == null ? "The node" : $"`{node}`")} may be in the scene already here: a line above adds it on some of the ways to `{Short(call)}`. Add it in one place, or do this in the `else` of what adds it above."
                : node == null ? $"`{Short(call)}` adds a node that is in the scene already. To put it under another node, use its `Reparent(parent, false)`."
                : $"`{node}` is in the scene already, so `{Short(call)}` can't add it. To put it under another node, use `{node}.Reparent(parent, false);`.");
        }

        void GodotSayHanded(ISymbol by)
        {
            string node = by.Name;
            var at = by.DeclaringSyntaxReferences[0].GetSyntax();
            var m = ModelOf(at.SyntaxTree);
            if (!(by is IMethodSymbol))
            {
                if (BodyAround(at) is SyntaxNode of && GodotMayAdd(of, by, m) is ConditionalAccessExpressionSyntax maybe)
                    GodotSayMayAdd(maybe, node);
                else
                    RefuseAt(at, "PGC0003", $"`{by.ContainingSymbol.Name}` is given a node that is in the match already, and not every way through it adds `{node}` to the scene. Have each way call `AddChild({node})` or `{node}.QueueFree()`, with no return or wait before that.");
                return;
            }
            var name = (at as MethodDeclarationSyntax)?.ReturnType ?? at;
            RefuseAt(name, "PGC0003", $"`{node}` is called on a node that is in the match already, and not every way through it adds that to the scene. Have each way call `AddChild(this)` or `QueueFree()`, with no return or wait before that.");
        }
    }
}
