// A change through a reference inside a larger expression: `hand.Add(deck.Draw())`, `var card = deck.Draw();`,
// `total += shop.Buy(item);`, `if (deck.Reserve())`, `return bank.Take(5) > 0;`. A change of another entity is an
// Edit of it, a statement, so the call is made in an Edit on the line before, into a local the line reads, as a
// chain's loop is (Lowerer.Linq.cs, `ahead`). C#'s order is kept: what C# works out on the line before it makes the
// call changes nothing, and what of it the call could change is worked out into a local before the Edit too; a call
// C# makes only where a test before it holds (`&&`, `||`, `?:`) is made under that test. A `while` whose test makes
// one asks it at the top of each turn.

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
        // The calls being made on the line before: their own Edit is open while they are lowered
        readonly HashSet<SyntaxNode> makingBefore = new HashSet<SyntaxNode>();
        // What of the statement being lowered is made on the line before already, and the local that holds it
        readonly Dictionary<SyntaxNode, string> madeBefore = new Dictionary<SyntaxNode, string>();
        // For each statement, what of it C# works out before such a call that is to be worked out on the line before
        // too, as it is lowered (SpilledBefore)
        readonly Dictionary<SyntaxNode, HashSet<SyntaxNode>> spillPlans = new Dictionary<SyntaxNode, HashSet<SyntaxNode>>();
        readonly HashSet<SyntaxNode> spilling = new HashSet<SyntaxNode>();

        // Whether `call` changes another entity through a reference and no Edit of it is open: what is made before
        // its line (Before, below). `writes`: it changes its class's own fields.
        bool ChangesBefore(InvocationExpressionSyntax call, Held held, bool writes, List<OwnPart> beyond) =>
            code != null && held.Kind == Hold.Reference && !held.Previous && !makingBefore.Contains(call)
            && (writes ? EditingOf(held) == null : beyond.Any(b => b.Use == Access.Write) && EntityEditing(held) == null)
            && WriteOf(call) != null;

        // Whether an expression makes such a call (one a loop's test or an `else if` holds is made at its own line).
        bool ChangesInLine(ExpressionSyntax e) =>
            code != null && e.DescendantNodesAndSelf(n => !(n is AnonymousFunctionExpressionSyntax)).OfType<InvocationExpressionSyntax>().Any(ChangedThrough);

        bool ChangedThrough(InvocationExpressionSyntax call) =>
            WriteOf(call) is Held held && held.Kind == Hold.Reference && !held.Previous && EditingOf(held) == null && EntityEditing(held) == null;

        // Whether what is worked out here is a local the line before made, or will be: worked out once, whatever
        // reads it (a `??` asks it and reads it).
        bool MadeBefore(SyntaxNode node) =>
            madeBefore.ContainsKey(node)
            || code != null && node is InvocationExpressionSyntax call && !makingBefore.Contains(call) && ahead != null && aheadIn != null && aheadIn.Span.Contains(call.Span) && ChangedThrough(call);

        // The call made in an Edit on the line before, into a local: what the line reads where the call was ("default"
        // where it is refused, said).
        string Before(InvocationExpressionSyntax call, IMethodSymbol original, Facts callee, ExpressionSyntax receiver, string name, List<OwnPart> beyond)
        {
            if (madeBefore.TryGetValue(call, out var known) && aheadMade != null && aheadMade.Contains(call))
                return known;
            string said = $"{receiver}.{name}(...)";
            // Where there is no line before that runs when this does: a loop's step, a field's value
            if (ahead == null || aheadIn == null || !aheadIn.Span.Contains(call.Span))
                return RefuseAt(call, "PCS0528", $"`{name}` changes another entity, so it can't be called in a loop's test or step, or in a field's first value. Store its result first: `var kept = {said};`. In a loop, do that in the body and `break` on it.");
            if (call.Ancestors().TakeWhile(a => a != aheadIn).Any(a => a is AnonymousFunctionExpressionSyntax))
                return RefuseAt(call, "PCS0528", $"`{name}` changes another entity, so it can't be called in a lambda. Call it before the lambda (`var kept = {said};`), or write a loop.");
            var guards = Guards(call, aheadIn);
            if (guards == null)
                return RefuseAt(call, "PCS0528", $"`{name}` changes another entity, so it can't be called under a `??`, a `?.` or a `switch` expression. Use an `if` on its own line: `if (x == null) x = {said};`");
            var type = original.ReturnType;
            // A method with type parameters is no function of the simulation's (each method is one, written once), and
            // its value is a `T` only the call knows: the words say what to write for it, not where to put the call
            if (original.IsGenericMethod)
                return RefuseAt(call, "PCS0528", $"`{name}` changes another entity, so it can't have type parameters. {WrittenFor(call, original, name)}");
            if (!HeldBefore(type))
                return RefuseAt(call, "PCS0528", $"`{name}` changes another entity and returns {(IsShared(type) ? "a " + CollectionKind(type) : $"a `{type.Name}`")}, so call it on its own line first: `var kept = {said};`");
            // What C# works out on the line before the call and the call could change, or that changes something
            // itself, is worked out first, into a local of its own, as the line is lowered (SpilledBefore); what is
            // still to be lowered is worked out here
            var change = ChangeOf(callee);
            var lines = new List<string>();
            foreach (var (part, place) in WorkedBefore(call, aheadIn))
            {
                if (madeBefore.ContainsKey(part) && aheadMade.Contains(part))
                    continue;
                // The place a `+=` writes, read where it is written: what names it is worked out before (above), and
                // the call may not change the place itself
                if (place)
                {
                    if (part is ExpressionSyntax target && PlaceChanged(target, change) is SyntaxNode storage)
                    {
                        string op = ((AssignmentExpressionSyntax)part.Parent).OperatorToken.Text;
                        return RefuseAt(part, "PCS0528", $"`{said}` may change `{Short(part)}`. Store its result first, `var kept = {said};`, then write `{Short(part)} {op} kept;`.");
                    }
                    continue;
                }
                var read = ReadsChanged(part, change);
                bool quiet = ChainQuiet(part, lambdas: true, made: MadeBefore);
                if (read == null && quiet)
                    continue;
                string stands = read == null
                    ? $"`{said}` runs before this line, but `{Short(part)}` changes something first"
                    : $"`{said}` runs before this line and may change `{Short(read)}`, which `{Short(part)}` reads";
                if (!(part is ExpressionSyntax value) || !Spillable(value))
                    return RefuseAt(part, "PCS0528", $"{stands}. {NotSpillable(part)}");
                // ...into a local, under the tests that stand before it there
                string kept = ChainName(LocalOf(value), value);
                madeBefore[value] = kept;
                aheadMade.Add(value);
                lines.AddRange(Under(Guards(value, aheadIn), kept, value, () => Expression(value)));
            }
            // An out declaration belongs to the caller's block. Only the call that fills it goes inside
            // the Edit and any short-circuit guards. Unread declarations still lower to out _.
            foreach (var argument in call.ArgumentList.Arguments)
            {
                if (!argument.RefKindKeyword.IsKind(SyntaxKind.OutKeyword)
                    || !(argument.Expression is DeclarationExpressionSyntax declaration)
                    || !(declaration.Designation is SingleVariableDesignationSyntax single)
                    || !(model.GetDeclaredSymbol(single) is ILocalSymbol local) || NeverNamed(local))
                    continue;
                lines.Add("mut " + TypeOf(local, local.Type, declaration) + " " + local.Name + " = default;");
                madeBefore[declaration] = local.Name;
                aheadMade.Add(declaration);
            }
            // The call, in an Edit of the entity
            string into = ChainName(LocalOf(call), call);
            var edit = new List<Captured>();
            var outer = capture;
            var at = here;
            capture = edit;
            makingBefore.Add(call);
            bool made;
            try
            {
                made = WriteOf(call) is Held held && Edit(held, new SyntaxNode[] { call }, 0, Quiet(call, true), inner => Line(inner, into + " = " + Expression(call) + ";"));
            }
            finally
            {
                capture = outer;
                here = at;
                makingBefore.Remove(call);
            }
            if (edit.Count == 0)
                return RefuseAt(call, "PCS0528", $"`{name}` can't be called here, because its entity was just spawned. Call it on its own line after the Spawn.");
            lines.AddRange(Under(guards, into, call, null, edit));
            ahead.AddRange(lines);
            aheadMade.Add(call);
            madeBefore[call] = into;
            return into;
        }

        // A part of the line that C# works out before a change the simulation makes on the line before, and that the
        // change could alter or that changes something itself: worked out on the line before too, as the line reaches
        // it, so that what is before the line is in C#'s order. The local that holds it, or null.
        string SpilledBefore(ExpressionSyntax e)
        {
            if (code == null || ahead == null || aheadIn == null || aheadMade == null)
                return null;
            if (madeBefore.TryGetValue(e, out var made) && aheadMade.Contains(e))
                return made;
            if (spilling.Contains(e) || !PlanOf(aheadIn).Contains(e))
                return null;
            string kept = ChainName(LocalOf(e), e);
            List<string> lines;
            spilling.Add(e);
            try
            {
                lines = Under(Guards(e, aheadIn), kept, e, () => Expression(e));
            }
            finally
            {
                spilling.Remove(e);
            }
            ahead.AddRange(lines);
            aheadMade.Add(e);
            madeBefore[e] = kept;
            return kept;
        }

        // What of a statement is to be worked out before its line (SpilledBefore): worked out once, as the statement
        // is first lowered. Each change through a reference it makes on the line before, and what stands before that.
        HashSet<SyntaxNode> PlanOf(SyntaxNode root)
        {
            if (spillPlans.TryGetValue(root, out var plan))
                return plan;
            plan = new HashSet<SyntaxNode>();
            spillPlans[root] = plan;
            foreach (var call in root.DescendantNodesAndSelf(n => !(n is AnonymousFunctionExpressionSyntax)).OfType<InvocationExpressionSyntax>())
            {
                // Only a method of an identity, called on something: the rest change nothing of another
                if (!(call.Expression is MemberAccessExpressionSyntax || call.Expression is MemberBindingExpressionSyntax)
                    || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method) || !IsIdentity(method.ContainingType)
                    || !(Known((method.ReducedFrom ?? method).OriginalDefinition) is Facts callee) || !ChangedThrough(call) || Guards(call, root) == null)
                    continue;
                var change = ChangeOf(callee);
                foreach (var (part, place) in WorkedBefore(call, root))
                    if (!place && part is ExpressionSyntax value && (ReadsChanged(value, change) != null || !ChainQuiet(value, lambdas: true, made: MadeBefore)) && Spillable(value))
                        plan.Add(value);
            }
            return plan;
        }

        // Whether a part of the line can be worked out into a local before it: a value a local holds, under tests
        // that can be written before the line, that assigns nothing
        bool Spillable(ExpressionSyntax value) =>
            HeldBefore(model.GetTypeInfo(value).Type) && aheadIn != null && Guards(value, aheadIn) != null
            && !value.DescendantNodesAndSelf().Any(n => n is AssignmentExpressionSyntax || n is AnonymousFunctionExpressionSyntax
                || n is PrefixUnaryExpressionSyntax up && (up.IsKind(SyntaxKind.PreIncrementExpression) || up.IsKind(SyntaxKind.PreDecrementExpression))
                || n is PostfixUnaryExpressionSyntax down && (down.IsKind(SyntaxKind.PostIncrementExpression) || down.IsKind(SyntaxKind.PostDecrementExpression)));

        // What of a place the call changes: a field or a property of a class it changes along the way to it, a
        // Transform's where it moves one. Null where it changes none (a local, the caller's own fields).
        SyntaxNode PlaceChanged(ExpressionSyntax place, Changing change)
        {
            for (var at = Strip(place); at != null;)
            {
                if (model.GetSymbolInfo(at).Symbol is ISymbol symbol && (symbol is IFieldSymbol || symbol is IPropertySymbol) && !symbol.IsStatic
                    && (change.Types.Any(t => Same(t, symbol.ContainingType)) || change.Transform && (IsUnity(symbol.ContainingType) && symbol.ContainingType.Name == "Transform" || symbol.Name == "transform")))
                    return at;
                at = at switch
                {
                    MemberAccessExpressionSyntax member => Strip(member.Expression),
                    ElementAccessExpressionSyntax element => Strip(element.Expression),
                    _ => null,
                };
            }
            return null;
        }

        // Why a part of the line can't be worked out before it, and the line to write
        string NotSpillable(SyntaxNode part)
        {
            if (part.DescendantNodesAndSelf().OfType<AssignmentExpressionSyntax>().FirstOrDefault() is AssignmentExpressionSyntax assigned)
                return $"Put `{Short(assigned)};` on the line before, and write `{Short(assigned.Left)}` here.";
            if (part.DescendantNodesAndSelf().FirstOrDefault(n => n.IsKind(SyntaxKind.PreIncrementExpression) || n.IsKind(SyntaxKind.PreDecrementExpression)
                    || n.IsKind(SyntaxKind.PostIncrementExpression) || n.IsKind(SyntaxKind.PostDecrementExpression)) is ExpressionSyntax stepped)
                return $"Put `{Short(stepped)}` on the line before, and use its result here.";
            return "Store the call's result on its own line first (`var kept = ...;`), and use `kept` here.";
        }

        // `mut T kept = default;` and the lines that set it, under the tests that stand before it on the line: what is
        // worked out (`value`), or what an Edit writes (`edit`).
        List<string> Under(List<(ExpressionSyntax Test, bool Holds)> guards, string kept, ExpressionSyntax at, Func<string> value, List<Captured> edit = null)
        {
            var lines = new List<string>();
            string type = TypeOf(null, edit == null ? model.GetTypeInfo(at).Type : ((IMethodSymbol)model.GetSymbolInfo(at).Symbol).ReturnType, at);
            if (guards.Count == 0 && edit == null)
            {
                lines.Add("var " + kept + " = " + value() + ";");
                return lines;
            }
            lines.Add("mut " + type + " " + kept + " = default;");
            var body = edit != null ? edit.Select(c => new string(' ', 4 * c.Depth) + c.Text).ToList() : new List<string> { kept + " = " + value() + ";" };
            if (guards.Count == 0)
            {
                lines.AddRange(body);
                return lines;
            }
            var tests = new List<string>();
            foreach (var (test, holds) in guards)
            {
                string text = Condition(test);
                bool whole = Strip(test) is BinaryExpressionSyntax || Strip(test) is ConditionalExpressionSyntax || Strip(test) is IsPatternExpressionSyntax;
                tests.Add(holds ? (whole && guards.Count > 1 && !(test is ParenthesizedExpressionSyntax) ? "(" + text + ")" : text) : Not(text));
            }
            lines.Add("if (" + string.Join(" && ", tests) + ")");
            lines.Add("{");
            lines.AddRange(body.Select(line => "    " + line));
            lines.Add("}");
            return lines;
        }

        // A value a local made before the line holds: a plain value, text, an entity, a `T?` of one (`default` is
        // each one's none).
        bool HeldBefore(ITypeSymbol type) =>
            type is INamedTypeSymbol maybe && maybe.OriginalDefinition.SpecialType == SpecialType.System_Nullable_T ? HeldBefore(maybe.TypeArguments[0])
            : type != null && type.SpecialType != SpecialType.System_Void && !(type is IArrayTypeSymbol)
            && !(type is INamedTypeSymbol named && named.IsGenericType && !IsPurr(named, "Entity"))
            && (type.IsValueType || type.SpecialType == SpecialType.System_String || IsIdentity(type) || IsPurr(type, "Entity")
                || IsAssetClass(type) // A ScriptableObject's asset, a row that never changes (`CardData card = deck.Draw();`)
                || IsEntityObject(type)); // A GameObject or a Transform, an entity (`var orb = pool.Get(key);`: Identity.Collections)

        // The local's name: the method's, as a value (`Draw` becomes `draw`), or that of the first thing what is worked out
        // reads, as it was before (`deck.left * 100` becomes `leftBefore`)
        string LocalOf(ExpressionSyntax e)
        {
            string name = e switch
            {
                InvocationExpressionSyntax call when call.Expression is MemberAccessExpressionSyntax m => m.Name.Identifier.ValueText,
                InvocationExpressionSyntax call when call.Expression is SimpleNameSyntax n => n.Identifier.ValueText,
                _ => null,
            };
            if (name != null)
                return name.Length == 0 ? "made" : char.ToLowerInvariant(name[0]) + name.Substring(1);
            bool read(SimpleNameSyntax n) => model.GetSymbolInfo(n).Symbol is ISymbol s && (s is IFieldSymbol || s is IPropertySymbol || s is ILocalSymbol || s is IParameterSymbol);
            name = e.DescendantNodesAndSelf().OfType<SimpleNameSyntax>().FirstOrDefault(n => read(n) && !(n.Parent is MemberAccessExpressionSyntax m && m.Expression == n))?.Identifier.ValueText;
            return string.IsNullOrEmpty(name) ? "before" : char.ToLowerInvariant(name[0]) + name.Substring(1) + "Before";
        }

        // What C# works out on the line before `at` is called, in its order: at each step up from it, what stands
        // before it there. `Place`: the place an assignment writes, whose own value an `=` doesn't read.
        IEnumerable<(SyntaxNode Part, bool Place)> WorkedBefore(SyntaxNode at, SyntaxNode within)
        {
            for (var node = at; node != within && node.Parent != null; node = node.Parent)
            {
                var parent = node.Parent;
                foreach (var sibling in parent.ChildNodes())
                {
                    if (sibling == node || sibling.SpanStart >= node.SpanStart)
                        break;
                    switch (sibling)
                    {
                        // A call's name: what is worked out is what it's called on
                        case MemberAccessExpressionSyntax called when parent is InvocationExpressionSyntax invoked && invoked.Expression == sibling:
                            yield return (called.Expression, false);
                            break;
                        case SimpleNameSyntax _ when parent is InvocationExpressionSyntax invoked && invoked.Expression == sibling:
                            break;
                        // A type is no value
                        case TypeSyntax type when type is PredefinedTypeSyntax || model.GetSymbolInfo(type).Symbol is ITypeSymbol || model.GetSymbolInfo(type).Symbol is INamespaceSymbol:
                            break;
                        // `x = call()` reads nothing of `x` but what names its place; `x += call()` reads `x`
                        case ExpressionSyntax left when parent is AssignmentExpressionSyntax a && a.Left == left && a.IsKind(SyntaxKind.SimpleAssignmentExpression):
                            foreach (var inner in PlaceParts(left))
                                yield return (inner, false);
                            break;
                        case ExpressionSyntax left when parent is AssignmentExpressionSyntax a && a.Left == left:
                            foreach (var inner in PlaceParts(left))
                                yield return (inner, false);
                            yield return (left, true);
                            break;
                        case ArgumentSyntax argument:
                            yield return (argument.Expression, false);
                            break;
                        case InterpolationSyntax hole:
                            yield return (hole.Expression, false);
                            break;
                        case VariableDeclaratorSyntax declared when declared.Initializer != null:
                            yield return (declared.Initializer.Value, false);
                            break;
                        case ExpressionSyntax e:
                            yield return (e, false);
                            break;
                    }
                }
            }
        }

        // What names a place: `a.b` of `a.b.c`, `list` and `i` of `list[i]`, nothing of a name.
        static IEnumerable<ExpressionSyntax> PlaceParts(ExpressionSyntax place)
        {
            switch (place)
            {
                case ParenthesizedExpressionSyntax inner:
                    foreach (var part in PlaceParts(inner.Expression))
                        yield return part;
                    break;
                case MemberAccessExpressionSyntax member:
                    yield return member.Expression;
                    break;
                case ElementAccessExpressionSyntax element:
                    yield return element.Expression;
                    foreach (var index in element.ArgumentList.Arguments)
                        yield return index.Expression;
                    break;
            }
        }

        // What a call changes: its class's component, the others it changes of its entity, its Transform, and what it
        // changes through the World.
        sealed class Changing
        {
            public readonly HashSet<ISymbol> Types = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            public bool Transform;
        }

        static Changing ChangeOf(Facts callee)
        {
            var change = new Changing { Transform = callee.Transform == Access.Write };
            if (callee.Self != null && callee.Self.Use == Access.Write)
                change.Types.Add(callee.Self.Type);
            foreach (var b in callee.Components.Where(b => b.Use == Access.Write))
                change.Types.Add(b.Type);
            change.Types.UnionWith(callee.Edited);
            return change;
        }

        // The first thing `part` reads of what the call changes: a field of a class it changes (of any entity: a
        // reference may name the entity the call is for, or this one), a Transform's member where it moves one, a
        // method that reaches them. Null where there is none.
        SyntaxNode ReadsChanged(SyntaxNode part, Changing change)
        {
            bool changed(ITypeSymbol type) => type != null && change.Types.Any(t => Same(t, type));
            foreach (var node in part.DescendantNodesAndSelf(n => !MadeBefore(n)))
            {
                if (MadeBefore(node))
                    continue;
                switch (node)
                {
                    case InvocationExpressionSyntax call when model.GetSymbolInfo(call).Symbol is IMethodSymbol method:
                    {
                        if (change.Transform && IsUnity(method.ContainingType) && method.ContainingType.Name == "Transform")
                            return node;
                        if (ApiOf(method) == Api.GetComponent && method.TypeArguments.Length == 1 && (changed(method.TypeArguments[0]) || change.Transform && method.TypeArguments[0].Name == "Transform"))
                            return node;
                        var original = (method.ReducedFrom ?? method).OriginalDefinition;
                        if (original.DeclaringSyntaxReferences.Length == 0 || !(Known(original) is Facts read))
                            break;
                        if (read.Self != null && read.Self.Use != Access.None && changed(read.Self.Type) || read.Components.Any(b => b.Use != Access.None && changed(b.Type))
                            || change.Transform && read.Transform != Access.None || read.World != Access.None && (change.Types.Count > 0 || change.Transform))
                            return node;
                        break;
                    }
                    case SimpleNameSyntax named:
                    {
                        var symbol = model.GetSymbolInfo(named).Symbol;
                        if (symbol is IFieldSymbol field && !field.IsStatic && changed(field.ContainingType)
                            || symbol is IPropertySymbol property && !property.IsStatic && (changed(property.ContainingType)
                                || change.Transform && (IsUnity(property.ContainingType) && property.ContainingType.Name == "Transform" || property.Name == "transform")))
                            return node;
                        break;
                    }
                }
            }
            return null;
        }

        // ---- A loop's test that makes such a call ----

        // `while (deck.Reserve()) n++;`: the test is asked at the top of each turn, after the lines it needs before it.
        bool WhileChanging(WhileStatementSyntax w, int depth)
        {
            if (code == null || !ChangesInLine(w.Condition))
                return false;
            Line(depth, "while (true)");
            Line(depth, "{");
            var tested = new List<string>();
            string condition = Once(w.Condition, tested, () => Condition(w.Condition));
            foreach (var read in tested)
                Line(depth + 1, read);
            Line(depth + 1, "if (" + Not(condition) + ") break;");
            if (w.Statement is BlockSyntax block)
                Statements(block.Statements, depth + 1, "continue");
            else
                Statement(w.Statement, depth + 1);
            Line(depth, "}");
            return true;
        }

        // "Write `Get` for the type it is called with here, `XPGem GetXPGem(string key, Vector3 position)` with `XPGem`
        // for `T`, and call that": a generic method of the game's, said for the types a call gives it
        string WrittenFor(SyntaxNode call, IMethodSymbol original, string name)
        {
            var given = model.GetSymbolInfo(call).Symbol as IMethodSymbol;
            if (given == null || !given.IsGenericMethod || given.TypeArguments.Length != original.TypeParameters.Length || given.TypeArguments.Any(t => t is ITypeParameterSymbol))
                return $"Write `{name}` once for each type it is called with, and call that.";
            string types = string.Concat(given.TypeArguments.Select(t => t.Name));
            string parameters = string.Join(", ", given.Parameters.Select(p => $"{p.Type.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat)} {p.Name}"));
            string returns = given.ReturnsVoid ? "void" : given.ReturnType.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat);
            return $"Write it for the type used here, `{returns} {name}{types}({parameters})`, and call that.";
        }
    }
}
