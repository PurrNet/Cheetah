// C#'s patterns, in `switch` statements, `switch` expressions and `is`. Purr's switch takes constants of a whole
// number, a char or an enum, so a switch with any other case (a pattern, a `when`, text, a tuple) is a chain of
// tests: `if ... else if ... else` for the statement, `c1 ? v1 : c2 ? v2 : v3` for the expression. A pattern is the
// test it says: `> 0 and < 10` is `x > 0 && x < 10`, `{ hp: 0 }` is `x.hp == 0`, `(0, _)` is `x.Item1 == 0`

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;
using Microsoft.CodeAnalysis.Operations;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // The value a pattern tests: its text, its parts where it is a tuple made where it is tested, its type.
        sealed class PatternValue
        {
            public string Text;
            public List<PatternValue> Parts;
            public ITypeSymbol Type;
            public bool Prefab;     // Unity's, whose type is a GameObject's as any other
            public string None => Prefab || IsGodotPackedScene(Type) || IsAsset(Type) ? "default" : "null"; // (Purr has no null of a prefab, nor of an asset)
        }

        // What Purr's switch takes: a whole number, a char, an enum.
        static bool Switchable(ITypeSymbol type) =>
            type != null && (type.TypeKind == TypeKind.Enum || type.SpecialType is SpecialType.System_Int32 or SpecialType.System_Int64 or SpecialType.System_Char or SpecialType.System_Byte);

        static bool IsConstantCase(PatternSyntax pattern) => pattern is ConstantPatternSyntax;

        // ---- switch statements ----

        // A switch Purr's switch can't say, as a chain of tests; false where it can (Switch).
        bool SwitchTested(SwitchStatementSyntax sw, int depth)
        {
            var governing = model.GetTypeInfo(sw.Expression).Type;
            bool patterns = sw.Sections.SelectMany(s => s.Labels).Any(l => l is CasePatternSwitchLabelSyntax p && (!IsConstantCase(p.Pattern) || p.WhenClause != null));
            if (!patterns && Switchable(governing) && !(Strip(sw.Expression) is TupleExpressionSyntax))
                return false;
            // A case that leaves the switch before its end, or goes to another case, can't be an `if`'s block
            foreach (var section in sw.Sections)
            {
                var body = SectionBody(section);
                foreach (var node in body.SelectMany(s => s.DescendantNodesAndSelf(n => !(n is SwitchStatementSyntax || IsLoopOrFunction(n)) || n == s)))
                {
                    if (node is BreakStatementSyntax early && !OwnLoopInside(early, sw))
                    {
                        RefuseAt(early, "PCS0117", "`break` can't leave this switch early, because its cases aren't all constants. Put the rest of the case in an `else`.");
                        return true;
                    }
                    if (node is GotoStatementSyntax jump && (jump.IsKind(SyntaxKind.GotoCaseStatement) || jump.IsKind(SyntaxKind.GotoDefaultStatement)))
                    {
                        RefuseAt(jump, "PCS0115", GotoCaseAdvice);
                        return true;
                    }
                }
                // C# shares a switch's locals between its cases, and each case is a block of its own here
                foreach (var id in section.Under<IdentifierNameSyntax>())
                    if (model.GetSymbolInfo(id).Symbol is ILocalSymbol shared && shared.DeclaringSyntaxReferences.FirstOrDefault() is SyntaxReference declared
                        && sw.Span.Contains(declared.Span) && !section.Span.Contains(declared.Span))
                    {
                        RefuseAt(id, "PCS0117", $"`{shared.Name}` is declared in another case. Declare it before the switch.");
                        return true;
                    }
            }
            var before = new List<string>();
            var value = SwitchValue(sw.Expression, sw, before, "PCS0117", ReadAfter(sw.Sections.SelectMany(section => section.Labels).Select(label =>
                ((SyntaxNode)(label as CasePatternSwitchLabelSyntax)?.Pattern ?? (label as CaseSwitchLabelSyntax)?.Value, (label as CasePatternSwitchLabelSyntax)?.WhenClause?.Condition, (ExpressionSyntax)null))));
            if (value == null)
                return true;
            int inner = depth;
            if (before.Count > 0)
            {
                Line(depth, "{");
                inner = depth + 1;
                foreach (var line in before)
                    Line(inner, line);
            }
            var fallback = sw.Sections.FirstOrDefault(section => section.Labels.Any(l => l is DefaultSwitchLabelSyntax));
            bool first = true, closed = false;
            foreach (var section in sw.Sections)
            {
                var tests = new List<string>();
                bool calm = true;
                foreach (var label in section.Labels)
                {
                    if (label is DefaultSwitchLabelSyntax)
                        continue;
                    var designations = new Dictionary<ISymbol, string>(SymbolEqualityComparer.Default);
                    string test = label switch
                    {
                        CaseSwitchLabelSyntax c => ConstantTest(value, c.Value),
                        CasePatternSwitchLabelSyntax p => PatternTest(p.Pattern, value, designations, "PCS0117"),
                        _ => null,
                    };
                    if (test == null)
                        return true;
                    if (label is CasePatternSwitchLabelSyntax { WhenClause: WhenClauseSyntax when })
                    {
                        test = JoinedTests(test, Borrowing(designations, () => Condition(when.Condition)), "&&");
                        calm &= Calm(when.Condition);
                    }
                    tests.Add(test);
                }
                if (tests.Count == 0)
                    continue;
                // (a `when` that does something is asked before the case that every value meets: `case 1 when Bump() > 0: case var _:`)
                string condition = tests.Any(t => t == "true") && calm ? "true" : tests.Count == 1 ? tests[0] : string.Join(" || ", tests.Select(Grouped));
                if (condition == "true")
                {
                    // A case every value meets: the rest is never reached
                    Line(inner, first ? "{" : "else");
                    if (!first)
                        Line(inner, "{");
                    SectionStatements(section, inner + 1);
                    Line(inner, "}");
                    closed = true;
                    break;
                }
                Line(inner, (first ? "if (" : "else if (") + condition + ")");
                Line(inner, "{");
                SectionStatements(section, inner + 1);
                Line(inner, "}");
                first = false;
                if (tests.Contains("true"))
                {
                    closed = true;
                    break;
                }
            }
            if (fallback != null && SectionBody(fallback).Count == 0)
                CaseEnds(fallback);
            else if (fallback != null && closed)
                foreach (var never in fallback.Statements)
                    LeftOut(never, "a case before it takes every value");
            else if (fallback != null)
            {
                if (!first)
                    Line(inner, "else");
                Line(inner, "{");
                SectionStatements(fallback, inner + 1);
                Line(inner, "}");
            }
            if (before.Count > 0)
                Line(depth, "}");
            return true;
        }

        // (One whose case can be written in its place is, before the lowering reads it: Lowerer.ReadAs.cs)
        const string GotoCaseAdvice = "This `goto` can't be written as the other case's lines, because it is in a loop, or that case comes back here or declares a local. Move the shared code to a method and call it from both cases.";

        // Whether a `break` is of a loop or a switch inside the switch `sw` (and so no leaving of `sw`).
        static bool OwnLoopInside(BreakStatementSyntax b, SwitchStatementSyntax sw)
        {
            for (var at = b.Parent; at != null && at != sw; at = at.Parent)
                if (at is SwitchStatementSyntax || at is ForStatementSyntax || at is CommonForEachStatementSyntax || at is WhileStatementSyntax || at is DoStatementSyntax)
                    return true;
            return false;
        }

        // A case's statements less the `break;` that ends it (in a block of its own, or last).
        static List<StatementSyntax> SectionBody(SwitchSectionSyntax section)
        {
            var statements = section.Statements.ToList();
            if (statements.Count == 1 && statements[0] is BlockSyntax only)
                statements = only.Statements.ToList();
            if (statements.Count > 0 && statements[statements.Count - 1] is BreakStatementSyntax)
                statements.RemoveAt(statements.Count - 1);
            return statements;
        }

        void CaseEnds(SwitchSectionSyntax section)
        {
            var whole = section.Statements.Count == 1 && section.Statements[0] is BlockSyntax only ? only.Statements : section.Statements;
            if (whole.Count > 0 && whole.Last() is BreakStatementSyntax ends)
                LeftOut(ends, "its case ends there anyway");
        }

        void SectionStatements(SwitchSectionSyntax section, int depth)
        {
            CaseEnds(section);
            // What a case's one pattern names is a local of its block, as the value tested
            if (section.Labels.Count == 1 && section.Labels[0] is CasePatternSwitchLabelSyntax label)
                foreach (var designation in label.Pattern.DescendantNodesAndSelf().OfType<SingleVariableDesignationSyntax>())
                    if (model.GetDeclaredSymbol(designation) is ILocalSymbol named && designatedAs.TryGetValue(named, out var text)
                        && section.Statements.Any(s => s.DescendantNodes().OfType<IdentifierNameSyntax>().Any(id => id.Identifier.ValueText == named.Name && Same(model.GetSymbolInfo(id).Symbol, named))))
                        Line(depth, (mutableLocals.Contains(named) ? "mut " : "") + "var " + named.Name + " = " + text + ";");
            Statements(SectionBody(section), depth);
        }

        // What each pattern's names stand for, kept for the case's block
        readonly Dictionary<ISymbol, string> designatedAs = new Dictionary<ISymbol, string>(SymbolEqualityComparer.Default);

        string Borrowing(Dictionary<ISymbol, string> names, Func<string> lower)
        {
            var saved = new Dictionary<ISymbol, string>(SymbolEqualityComparer.Default);
            foreach (var name in names)
            {
                if (borrows.TryGetValue(name.Key, out var had))
                    saved[name.Key] = had;
                borrows[name.Key] = name.Value;
            }
            try
            {
                return lower();
            }
            finally
            {
                foreach (var name in names)
                {
                    if (saved.TryGetValue(name.Key, out var had))
                        borrows[name.Key] = had;
                    else
                        borrows.Remove(name.Key);
                }
            }
        }

        // What a switch does before it reads its value for the last time, which may be another by then: C# reads it once.
        // Of each case: its test (null where every value meets it), its `when`, and what an arm gives
        List<ExpressionSyntax> ReadAfter(IEnumerable<(SyntaxNode Test, ExpressionSyntax When, ExpressionSyntax Gives)> cases)
        {
            var done = new List<ExpressionSyntax>();
            var doing = new HashSet<ExpressionSyntax>();
            foreach (var one in cases)
            {
                if (one.Test != null && !(one.Test is DiscardPatternSyntax))
                    doing.UnionWith(done);
                if (one.When != null && !DoesNothing(one.When))
                    done.Add(one.When);
                // (`var v when Next() > v => Next() + v`)
                if (one.Test == null || !one.Test.DescendantNodesAndSelf().Any(n => n is SingleVariableDesignationSyntax))
                    continue;
                doing.UnionWith(done);
                if (one.Gives != null && !DoesNothing(one.Gives))
                    doing.Add(one.Gives);
            }
            return doing.ToList();
        }

        // Whether the value of `e`, a plain read, may be another after `doing`
        bool MayTurn(ExpressionSyntax e, List<ExpressionSyntax> doing)
        {
            if (doing.Count == 0 || IsSteady(e))
                return false;
            foreach (var name in e.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>())
            {
                var symbol = model.GetSymbolInfo(name).Symbol;
                if (name.Parent is MemberAccessExpressionSyntax member && member.Name == name)
                {
                    // (`this.hp`, `mate.hp`: whoever has the object may set it. A part of a value, and a list's count, are what they're of)
                    if (symbol is IFieldSymbol { IsConst: false, IsReadOnly: false } or IPropertySymbol && model.GetTypeInfo(member.Expression).Type is { IsReferenceType: true } of && !IsCollection(of) && !IsText(of))
                        return true;
                    continue;
                }
                if (!(symbol is ILocalSymbol || symbol is IParameterSymbol { RefKind: RefKind.None } given && !IsIdentity(given.Type)))
                    return true;
                // (a function written in the method may write it wherever it's called)
                var functions = name.Ancestors().OfType<MemberDeclarationSyntax>().First().DescendantNodes().Where(n => n is LocalFunctionStatementSyntax || n is AnonymousFunctionExpressionSyntax);
                if (doing.Concat(functions).Any(node => Writes(node).Any(place => Same(PlaceRoot(place), symbol))))
                    return true;
            }
            return false;
        }

        // The value a switch tests, read once: where it is no plain read, or may be another after `doing`, a local kept
        // first (into `before`, for a statement), or refused (for an expression where no line can go before it).
        PatternValue SwitchValue(ExpressionSyntax e, SyntaxNode at, List<string> before, string id, List<ExpressionSyntax> doing = null)
        {
            var stripped = e;
            while (stripped is ParenthesizedExpressionSyntax p)
                stripped = p.Expression;
            var type = model.GetTypeInfo(e).Type;
            if (stripped is TupleExpressionSyntax tuple)
            {
                var parts = new List<PatternValue>();
                foreach (var argument in tuple.Arguments)
                {
                    // (`(age, Next())`: what comes after it in the tuple may change it too)
                    var after = tuple.Arguments.SkipWhile(other => other != argument).Skip(1).Select(other => other.Expression).Where(other => !DoesNothing(other));
                    var part = SwitchValue(argument.Expression, argument, before, id, (doing ?? new List<ExpressionSyntax>()).Concat(after).ToList());
                    if (part == null)
                        return null;
                    parts.Add(part);
                }
                return new PatternValue { Parts = parts, Type = type };
            }
            bool prefab = IsPrefabValue(e, model), turns = doing != null && MayTurn(e, doing);
            if (IsPlainRead(e) && !turns)
                return new PatternValue { Text = Expression(e), Type = type, Prefab = prefab };
            // (an expression has no statement of its own: an operator on plain reads is read again, and what else only
            // reads is kept before the line)
            if (before == null && IsRepeatable(e) && !turns)
                return new PatternValue { Text = Expression(e), Type = type, Prefab = prefab };
            if (before == null && DoesNothing(e) && CanGoAhead(e))
            {
                string kept = FormLocal(e, "value");
                if (aheadMade.Add(e))
                    ahead.Add((IsNulled(type) ? "mut " : "") + KeptIn(kept, e, Expression(e)));
                return new PatternValue { Text = kept, Type = type, Prefab = prefab };
            }
            if (before == null)
            {
                RefuseAt(e, id, IsRepeatable(e) ? $"`{e}` may change while this switch tests it. Write it as a `switch` statement." : $"Store `{e}` in a local before this switch: `var value = {e};`");
                return null;
            }
            string name = FormLocal(at, "value");
            var reads = new List<string>();
            string text = WithAhead(e, reads, () => Expression(e));
            before.AddRange(reads);
            before.Add(KeptIn(name, e, text));
            return new PatternValue { Text = name, Type = type, Prefab = prefab };
        }

        // Whether `e`, which only reads, gives the same in a line before the statement: nothing is done before it there, and
        // it's always read, or can be read whatever there is
        bool CanGoAhead(ExpressionSyntax e)
        {
            if (ahead == null || aheadIn == null)
                return false;
            if (IsFirstIn(e, aheadIn))
                return true;
            foreach (var node in aheadIn.DescendantNodesAndSelf())
                if (node.Contains(e) ? node is AnonymousFunctionExpressionSyntax : node is ExpressionSyntax && node.SpanStart < e.SpanStart && !DoesNothing(node))
                    return false;
            return !e.AncestorsAndSelf().TakeWhile(at => at != aheadIn).Any(IsBranch) || !e.DescendantNodesAndSelf().Any(n => n is ElementAccessExpressionSyntax || n is BinaryExpressionSyntax sum && (sum.IsKind(SyntaxKind.DivideExpression) || sum.IsKind(SyntaxKind.ModuloExpression)));
        }

        // ---- switch expressions ----

        // A switch expression Purr's can't say, as a chain of `?:`; null where it can (SwitchExpression).
        string SwitchExpressionTested(SwitchExpressionSyntax sw)
        {
            var governing = model.GetTypeInfo(sw.GoverningExpression).Type;
            bool constants = sw.Arms.All(a => a.WhenClause == null && (a.Pattern is DiscardPatternSyntax || IsConstantCase(a.Pattern)));
            bool discarded = sw.Arms.Count > 0 && sw.Arms[sw.Arms.Count - 1].Pattern is DiscardPatternSyntax;
            bool exhaustive = discarded || model.GetOperation(sw) is ISwitchExpressionOperation op && op.IsExhaustive || CoversEnum(sw, governing);
            if (!exhaustive)
                return RefuseAt(sw, "PCS0148", "This switch doesn't cover every value. Add `_ => ...` as the last arm.");
            if (constants && Switchable(governing) && !(Strip(sw.GoverningExpression) is TupleExpressionSyntax))
            {
                if (discarded)
                    return null;
                // Every value is an arm's: the last arm is the rest, as Purr's switch says it
                var arms = sw.Arms.Select((arm, i) => (i == sw.Arms.Count - 1 ? "_" : Expression(((ConstantPatternSyntax)arm.Pattern).Expression)) + " => " + Arm(arm.Expression));
                return Expression(sw.GoverningExpression) + " switch { " + string.Join(", ", arms) + " }";
            }
            var value = SwitchValue(sw.GoverningExpression, sw, null, "PCS0148", ReadAfter(sw.Arms.Select(arm => ((SyntaxNode)arm.Pattern, arm.WhenClause?.Condition, arm.Expression))));
            if (value == null)
                return "default";
            var chain = new List<(string Test, string Value)>();
            for (int i = 0; i < sw.Arms.Count; i++)
            {
                var arm = sw.Arms[i];
                var designations = new Dictionary<ISymbol, string>(SymbolEqualityComparer.Default);
                string test = PatternTest(arm.Pattern, value, designations, "PCS0148");
                if (test == null)
                    return "default";
                if (arm.WhenClause != null)
                    test = JoinedTests(test, Borrowing(designations, () => Condition(arm.WhenClause.Condition)), "&&");
                string given = Borrowing(designations, () => Arm(arm.Expression));
                // The last arm, or one every value meets, is what the rest are
                if (test == "true" || i == sw.Arms.Count - 1)
                {
                    chain.Add((null, given));
                    break;
                }
                chain.Add((test, given));
            }
            if (chain.Count == 1)
                return chain[0].Value;
            return "(" + string.Concat(chain.Select(c => c.Test == null ? Valued(c.Value) : c.Test + " ? " + Valued(c.Value) + " : ")) + ")";
        }

        static string Valued(string value) => value.Contains(" ? ") && !IsAtom(value) ? "(" + value + ")" : value;

        // Whether a switch on an enum has an arm for each of its named values (C# warns of the rest, unnamed).
        bool CoversEnum(SwitchExpressionSyntax sw, ITypeSymbol governing)
        {
            if (!(governing is INamedTypeSymbol e) || e.TypeKind != TypeKind.Enum)
                return false;
            var armed = new HashSet<object>(sw.Arms.Where(a => a.WhenClause == null && a.Pattern is ConstantPatternSyntax).Select(a => model.GetConstantValue(((ConstantPatternSyntax)a.Pattern).Expression).Value));
            return e.GetMembers().OfType<IFieldSymbol>().Where(f => f.HasConstantValue).All(f => armed.Contains(f.ConstantValue));
        }

        // ---- is ----

        const string ValueNamedCode =
            "// `x is int k` of a plain value, which always is one: `k` is what it was there.\n" +
            "bool ValueNamed<T>(T value, out T named)\n" +
            "{\n" +
            "    named = value;\n" +
            "    return true;\n" +
            "}\n";

        // A number, an enum, a vector, a struct, text: a value there always is, of its own type
        static bool IsPlainValue(ITypeSymbol type) => type != null && (type.IsValueType && type.OriginalDefinition.SpecialType != SpecialType.System_Nullable_T || IsText(type));

        // `x is int` of a plain value (always so) or of a `T?` (where it has one). Null for any other type or value.
        string TypeAsked(BinaryExpressionSyntax asked)
        {
            var type = model.GetTypeInfo(asked.Right).Type;
            var own = model.GetTypeInfo(asked.Left).Type;
            if (type == null || own == null)
                return null;
            if (own is INamedTypeSymbol n && n.OriginalDefinition.SpecialType == SpecialType.System_Nullable_T && Same(n.TypeArguments[0], type))
                return MaybeOf(asked.Left) is Maybe maybe ? maybe.There ?? "true" : OperandText(Expression(asked.Left)) + " != null";
            if (!IsPlainValue(own) || !Same(own, type))
                return null;
            return IsRepeatable(asked.Left) ? "true" : Use("ValueNamed", ValueNamedCode) + "(" + Expression(asked.Left) + ", out _)";
        }

        // `x is > 0 and < 10`, `p is { hp: 0 }`, `t is (0, _)`, `n is int k` of a plain value: the test it is. Null for what
        // Pattern writes itself (a constant, `null`, `not null`, a `T?`'s `is int v`, a type).
        string PatternTested(IsPatternExpressionSyntax pattern)
        {
            switch (pattern.Pattern)
            {
                case DeclarationPatternSyntax _ when model.GetTypeInfo(pattern.Expression).Type is ITypeSymbol own && (IsPlainValue(own) || IsCollection(own)):
                    break;
                case ConstantPatternSyntax _ or TypePatternSyntax _ or DeclarationPatternSyntax _ or UnaryPatternSyntax _ when IsNulled(model.GetTypeInfo(pattern.Expression).Type): // (Lowerer.Nulls.cs)
                    break;
                case ConstantPatternSyntax constant when !MayBeNone(pattern.Expression) || IsNull(constant.Expression):
                case DeclarationPatternSyntax _:
                case TypePatternSyntax _:
                case UnaryPatternSyntax not when not.Pattern is ConstantPatternSyntax c && c.Expression.IsKind(SyntaxKind.NullLiteralExpression):
                    return null;
            }
            // What it names is a local of its own (Designated), of a value: a list there is the place's own in C#
            if (pattern.Pattern.DescendantNodesAndSelf().OfType<SingleVariableDesignationSyntax>().FirstOrDefault(d => !(model.GetDeclaredSymbol(d) is ILocalSymbol local && (IsPlainValue(local.Type) || IsNulled(local.Type)))) is SingleVariableDesignationSyntax named)
                return RefuseAt(named, "PCS0149", $"`{named.Identifier.ValueText}` can't be declared inside this pattern. Test first, then declare it: `var {named.Identifier.ValueText} = ...;`");
            int tests = pattern.Pattern.DescendantNodesAndSelf().Count(n => n is ConstantPatternSyntax || n is RelationalPatternSyntax || n is RecursivePatternSyntax || n is SingleVariableDesignationSyntax);
            // (one that may be none is read twice: asked whether it's there, then compared)
            if (MayBeNone(pattern.Expression) && pattern.Pattern.DescendantNodesAndSelf().Any(n => n is RelationalPatternSyntax || n is ConstantPatternSyntax c && !IsNull(c.Expression)))
                tests++;
            else if (IsNulled(model.GetTypeInfo(pattern.Expression).Type) && pattern.Pattern.DescendantNodesAndSelf().Any(n => n is SingleVariableDesignationSyntax)) // (`Next() is Gem gem`)
                tests++;
            PatternValue value;
            // `Next() is > 3 and < 9`: worked out once, in a local the test itself declares
            if (tests > 1 && !IsRepeatable(pattern.Expression) && model.GetTypeInfo(pattern.Expression).Type is INamedTypeSymbol { IsTupleType: false } once
                && (IsPlainValue(once) || IsNulled(once)))
            {
                value = new PatternValue { Text = ChainName("value", pattern), Type = once };
                string kept = Use("ValueNamed", ValueNamedCode) + "(" + Expression(pattern.Expression) + (IsNulled(once) ? ", out mut " : ", out ") + TypeName(once, pattern) + " " + value.Text + ")";
                return PatternTest(pattern.Pattern, value, null, "PCS0149") is string of ? AllOf(new[] { kept, of }) : "false";
            }
            if (tests > 1 && !IsRepeatable(pattern.Expression) && !(Strip(pattern.Expression) is TupleExpressionSyntax))
                return RefuseAt(pattern.Expression, "PCS0149", $"Store `{pattern.Expression}` in a local before testing it: `var value = {pattern.Expression};`");
            value = Strip(pattern.Expression) is TupleExpressionSyntax || tests > 1 ? SwitchValue(pattern.Expression, pattern, null, "PCS0149") : new PatternValue { Text = Expression(pattern.Expression), Type = model.GetTypeInfo(pattern.Expression).Type };
            if (value == null)
                return "false";
            return PatternTest(pattern.Pattern, value, null, "PCS0149") ?? "false";
        }

        // `best is int found` where Purr's own `is` can't name it (it does in an `if`'s or a loop's condition, joined by `&&`): the
        // test alone, with `found` read as `best!`. Null where Purr's can.
        string NamedValue(IsPatternExpressionSyntax pattern)
        {
            if (!(((DeclarationPatternSyntax)pattern.Pattern).Designation is SingleVariableDesignationSyntax single) || !(model.GetDeclaredSymbol(single) is ILocalSymbol local)
                || !(model.GetTypeInfo(pattern.Expression).Type is INamedTypeSymbol tested) || !tested.IsValueType)
                return null;
            if (NamesInCondition(pattern))
                return null;
            var value = Strip(pattern.Expression);
            string name = single.Identifier.ValueText;
            if (!StaysForName(pattern, local, out var changed))
                return RefuseAt(pattern, "PCS0149", $"`{name}` can't be declared here{(changed != null && IsRepeatable(value) ? $", because `{Short(changed.Parent is AssignmentExpressionSyntax set && set.Left == changed ? set : changed)}` may change `{value}` before `{name}` is read" : "")}. Store it in a local first: `var kept = {value};`, then test `kept is int {name}` in an `if`.".Replace("is int ", "is " + local.Type.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat) + " "));
            string text = OperandText(Expression(value));
            // (`age is int a` of an `int`: another name for it)
            bool may = IsNullable(tested);
            borrows[local] = may ? text + "!" : text;
            return may ? text + " != null" : "true";
        }

        // Whether Purr's own `is` can name what the pattern does: in an `if`'s or a loop's condition, joined by `&&`
        static bool NamesInCondition(IsPatternExpressionSyntax pattern)
        {
            SyntaxNode at = pattern;
            while (at.Parent is ParenthesizedExpressionSyntax || at.Parent is BinaryExpressionSyntax both && both.IsKind(SyntaxKind.LogicalAndExpression))
                at = at.Parent;
            return at.Parent is IfStatementSyntax || at.Parent is WhileStatementSyntax || at.Parent is ForStatementSyntax f && f.Condition == at;
        }

        // Whether what a pattern tests is still that at each use of the name it gives it, `local`, so it can be read there. `changed`:
        // what may put another value there before the last of them, null where it's worked out anew each time
        bool StaysForName(IsPatternExpressionSyntax pattern, ILocalSymbol local, out ExpressionSyntax changed)
        {
            var value = Strip(pattern.Expression);
            var scope = pattern.Ancestors().OfType<MemberDeclarationSyntax>().First();
            var root = PlaceRoot(value);
            bool own = root is ILocalSymbol || root is IParameterSymbol { RefKind: RefKind.None };
            var uses = scope.Under<IdentifierNameSyntax>().Where(id => Same(model.GetSymbolInfo(id).Symbol, local)).ToList();
            changed = Writes(scope).Where(target => Same(PlaceRoot(target), root) || !own)
                .Concat(own ? Enumerable.Empty<ExpressionSyntax>() : scope.Under<InvocationExpressionSyntax>().Where(call => !Calm(call)))
                .FirstOrDefault(change => uses.Any(use => MayComeBefore(change, pattern, use)));
            return IsRepeatable(value) && changed == null;
        }

        // ---- The tests patterns are ----

        // The test `pattern` is of `value`; what it names goes into `designations` (and `designatedAs`, for a case's
        // block), or is a local the test itself declares where there are none (an `is`). Null where it is refused (said, with `id`).
        string PatternTest(PatternSyntax pattern, PatternValue value, Dictionary<ISymbol, string> designations, string id)
        {
            switch (pattern)
            {
                case DiscardPatternSyntax _:
                    return "true";
                case ParenthesizedPatternSyntax p:
                {
                    var inner = PatternTest(p.Pattern, value, designations, id);
                    return inner == null || inner == "true" || IsAtom(inner) ? inner : "(" + inner + ")";
                }
                case ConstantPatternSyntax c when value.Parts == null:
                    return ConstantTest(value, c.Expression);
                case RelationalPatternSyntax r when value.Parts == null:
                    return Holding(value, false, " " + r.OperatorToken.Text + " " + Expression(r.Expression));
                case BinaryPatternSyntax b:
                {
                    string left = PatternTest(b.Left, value, designations, id), right = left == null ? null : PatternTest(b.Right, value, designations, id);
                    if (left == null || right == null)
                        return null;
                    return JoinedTests(left, right, b.IsKind(SyntaxKind.AndPattern) ? "&&" : "||");
                }
                case UnaryPatternSyntax not:
                {
                    if (not.Pattern is ConstantPatternSyntax unlike && value.Parts == null)
                        return IsNull(unlike.Expression) && !IsText(value.Type) && NoneTag(value.Type) == null ? value.Text + " != " + value.None : ConstantTest(value, unlike.Expression, negated: true);
                    var inner = PatternTest(not.Pattern, value, designations, id);
                    return inner == null ? null : Negated(inner);
                }
                case VarPatternSyntax v:
                    return Designated(v.Designation, value, designations, pattern, id);
                case TypePatternSyntax t:
                    return TypeTest(model.GetTypeInfo(t.Type).Type, value, pattern, id);
                case DeclarationPatternSyntax d:
                {
                    string test = TypeTest(model.GetTypeInfo(d.Type).Type, value, pattern, id);
                    if (test == null)
                        return null;
                    var holds = value.Type is INamedTypeSymbol n && n.OriginalDefinition.SpecialType == SpecialType.System_Nullable_T ? new PatternValue { Text = value.Text + "!", Type = n.TypeArguments[0] } : value;
                    return Designated(d.Designation, holds, designations, pattern, id) is string named ? AllOf(new[] { test, named }) : null;
                }
                case RecursivePatternSyntax r:
                    return RecursiveTest(r, value, designations, id);
            }
            RefuseAt(pattern, id, PatternRefusal(pattern));
            return null;
        }

        string PatternRefusal(PatternSyntax pattern) =>
            pattern.Kind().ToString().StartsWith("List", StringComparison.Ordinal) || pattern.Kind().ToString().StartsWith("Slice", StringComparison.Ordinal)
                ? "List patterns (`[1, .., 3]`) aren't supported in simulated code. Test the items directly: `items.Count == 3 && items[0] == 1`."
                : $"The pattern `{pattern}` isn't supported in simulated code. Compare with `==` and `<`, or test fields by name: `{{ hp: 0 }}`.";

        // `case 3:`, `is "on"`, `is true`: `value == 3`, `value == "on"`, `value`.
        string ConstantTest(PatternValue value, ExpressionSyntax constant, bool negated = false)
        {
            if (value.Parts != null)
            {
                RefuseAt(constant, "PCS0117", "Test each part of the tuple: `case (0, 0):`.");
                return null;
            }
            if (IsNull(constant) && NoneTag(value.Type) is string tag)
                return OperandText(value.Text) + "." + tag + (negated ? " != 0" : " == 0");
            if (IsNull(constant) && !IsText(value.Type))
                return value.Text + (negated ? " != " : " == ") + value.None;
            // `case OreTile:`, a class that C# reads as a name
            if (model.GetSymbolInfo(constant).Symbol is INamedTypeSymbol tested)
                return TypeTest(tested, value, constant, "PCS0117") is string typed ? negated ? Negated(typed) : typed : null;
            if (model.GetConstantValue(constant).Value is bool truth && value.Type?.SpecialType == SpecialType.System_Boolean)
                return truth != negated ? value.Text : Negated(value.Text);
            return Holding(value, negated, " " + (negated ? "!=" : "==") + " " + ConstantText(constant));
        }

        // `value` with `test` after it. One that may be none is asked first, and meets none but the test of another (`is not 3`)
        static string Holding(PatternValue value, bool negated, string test) =>
            !IsNullable(value.Type) ? OperandText(value.Text) + test
                : $"({value.Text} {(negated ? "== null ||" : "!= null &&")} {value.Text}!{test})";

        // `int` against a value: always so where the value is an int, and there where it is an `int?`.
        string TypeTest(ITypeSymbol type, PatternValue value, SyntaxNode at, string id)
        {
            if (type == null || value.Type == null)
                return "true";
            if (value.Parts == null && IsTileAsset(value.Type) && IsTileAsset(type)) // (Unity.Tilemaps)
                return IsTiles(value.Text, type);
            if (value.Parts == null && AssetsAlike(value.Type, type))
                return AssetIs(value.Type, (INamedTypeSymbol)type, value.Text);
            if (value.Parts == null && IsAsset(type) && Same(type, value.Type))
                return OperandText(value.Text) + " != default";
            if (Same(type, value.Type))
                return NoneTag(type) is string tag ? OperandText(value.Text) + "." + tag + " != 0" : "true";
            if (value.Type is INamedTypeSymbol n && n.OriginalDefinition.SpecialType == SpecialType.System_Nullable_T && Same(n.TypeArguments[0], type) && value.Parts == null)
                return value.Text + " != null";
            RefuseAt(at, id, $"Testing whether a `{value.Type.ToDisplayString()}` is a `{type.ToDisplayString()}` isn't supported in simulated code. Store an enum and compare it instead.");
            return null;
        }

        // What `var x`, `int x` or `var (a, b)` names: the value, or its parts. The test that names it, "true" for none, null where refused.
        string Designated(VariableDesignationSyntax designation, PatternValue value, Dictionary<ISymbol, string> designations, SyntaxNode at, string id)
        {
            switch (designation)
            {
                case DiscardDesignationSyntax _:
                    return "true";
                case SingleVariableDesignationSyntax single when model.GetDeclaredSymbol(single) is ILocalSymbol local:
                {
                    if (value.Parts != null)
                    {
                        RefuseAt(single, id, $"`{single.Identifier.ValueText}` can't name the whole tuple here. Name its parts: `var (a, b)`.");
                        return null;
                    }
                    if (designations == null)
                    {
                        bool read = !NeverNamed(local);
                        return !read && IsAtom(value.Text) ? "true" : Use("ValueNamed", ValueNamedCode) + "(" + value.Text + ", out "
                            + (read ? (OutMut(local) ? "mut " : "") + TypeOf(local, local.Type, single) + " " + RowName(local) : "_") + ")";
                    }
                    designations[local] = value.Text;
                    designatedAs[local] = value.Text;
                    return "true";
                }
                case ParenthesizedVariableDesignationSyntax several:
                {
                    var parts = PartsOf(value, several.Variables.Count, at, id);
                    if (parts == null)
                        return null;
                    var named = parts.Select((part, i) => Designated(several.Variables[i], part, designations, at, id)).ToList();
                    return named.Contains(null) ? null : AllOf(named);
                }
            }
            return "true";
        }

        // Tests that must all hold, those that always do left out
        static string AllOf(IEnumerable<string> tests)
        {
            var real = tests.Where(t => t != "true").ToList();
            return real.Count == 0 ? "true" : real.Count == 1 ? real[0] : string.Join(" && ", real.Select(t => Grouped(t, "&&")));
        }

        // `{ hp: 0, aim.x: > 0 }`, `(0, _)`, `Point { x: 1 } p`: each part's test, joined.
        string RecursiveTest(RecursivePatternSyntax r, PatternValue value, Dictionary<ISymbol, string> designations, string id)
        {
            var tests = new List<string>();
            if (r.Type != null)
            {
                string typed = TypeTest(model.GetTypeInfo(r.Type).Type, value, r, id);
                if (typed == null)
                    return null;
                tests.Add(typed);
                if (value.Parts == null && IsAsset(value.Type))
                    value = new PatternValue { Text = value.Text, Type = model.GetTypeInfo(r.Type).Type };
                if (value.Type is INamedTypeSymbol n && n.OriginalDefinition.SpecialType == SpecialType.System_Nullable_T && value.Parts == null)
                    value = new PatternValue { Text = value.Text + "!", Type = n.TypeArguments[0] };
            }
            else if (value.Type is INamedTypeSymbol maybe && maybe.OriginalDefinition.SpecialType == SpecialType.System_Nullable_T && value.Parts == null)
            {
                tests.Add(value.Text + " != null");
                value = new PatternValue { Text = value.Text + "!", Type = maybe.TypeArguments[0] };
            }
            else if (value.Parts == null && NoneTag(value.Type) is string tag)
            {
                tests.Add(OperandText(value.Text) + "." + tag + " != 0");
            }
            else if (value.Parts == null && IsAsset(value.Type))
            {
                tests.Add(OperandText(value.Text) + " != default");
            }
            if (r.PositionalPatternClause != null)
            {
                var parts = PartsOf(value, r.PositionalPatternClause.Subpatterns.Count, r.PositionalPatternClause, id);
                if (parts == null)
                    return null;
                for (int i = 0; i < parts.Count; i++)
                {
                    var test = PatternTest(r.PositionalPatternClause.Subpatterns[i].Pattern, parts[i], designations, id);
                    if (test == null)
                        return null;
                    tests.Add(test);
                }
            }
            if (r.PropertyPatternClause != null)
            {
                foreach (var sub in r.PropertyPatternClause.Subpatterns)
                {
                    var member = MemberTested(sub, value, id);
                    if (member == null)
                        return null;
                    var test = PatternTest(sub.Pattern, member, designations, id);
                    if (test == null)
                        return null;
                    tests.Add(test);
                }
            }
            if (r.Designation != null)
            {
                string named = Designated(r.Designation, value, designations, r, id);
                if (named == null)
                    return null;
                tests.Add(named);
            }
            return AllOf(tests);
        }

        // A tuple's parts: a tuple made where it's tested, or a tuple's values by place.
        List<PatternValue> PartsOf(PatternValue value, int count, SyntaxNode at, string id)
        {
            if (value.Parts != null && value.Parts.Count == count)
                return value.Parts;
            if (value.Text != null && value.Type is INamedTypeSymbol tuple && tuple.IsTupleType && tuple.TupleElements.Length == count)
                return tuple.TupleElements.Select((f, i) => new PatternValue { Text = value.Text + ".Item" + (i + 1), Type = f.Type }).ToList();
            RefuseAt(at, id, $"`Deconstruct` on a `{value.Type?.ToDisplayString() ?? "value"}` can't be used in a pattern. Test its fields by name: `{{ x: 0, y: 0 }}`.");
            return null;
        }

        // The member a property pattern tests: a field of the game's struct, a tuple's element, a vector's part,
        // a list's or a text's length.
        PatternValue MemberTested(SubpatternSyntax sub, PatternValue value, string id)
        {
            var named = (ExpressionSyntax)sub.NameColon?.Name ?? (sub as SyntaxNode).ChildNodes().OfType<ExpressionColonSyntax>().FirstOrDefault()?.Expression;
            if (named == null || value.Parts != null)
            {
                RefuseAt(sub, id, "Name a field in this pattern: `{ hp: 0 }`.");
                return null;
            }
            if (value.Type is INamedTypeSymbol owner && IsIdentity(owner))
            {
                RefuseAt(sub, id, $"A pattern can't test a field of another entity. Read it into a local first: `var {Capitalize(owner.Name).ToLowerInvariant()}Value = ...;`");
                return null;
            }
            // `aim.x: 0` (C# 10) is `{ aim: { x: 0 } }`
            var path = new List<IdentifierNameSyntax>();
            for (var e = named; ;)
            {
                if (e is IdentifierNameSyntax last)
                {
                    path.Insert(0, last);
                    break;
                }
                if (e is MemberAccessExpressionSyntax m)
                {
                    path.Insert(0, (IdentifierNameSyntax)m.Name);
                    e = m.Expression;
                    continue;
                }
                RefuseAt(sub, id, "Name a field in this pattern: `{ hp: 0 }`.");
                return null;
            }
            var at = value;
            foreach (var part in path)
            {
                var symbol = model.GetSymbolInfo(part).Symbol;
                string text = null;
                ITypeSymbol type = null;
                switch (symbol)
                {
                    case IFieldSymbol f when f.ContainingType?.IsTupleType == true:
                        text = OperandText(at.Text) + "." + TupleField(f);
                        type = f.Type;
                        break;
                    case IFieldSymbol f when !f.IsStatic && at.Type is INamedTypeSymbol of && IsAsset(of):
                        text = AssetReadOf(part, f, of, at.Text);
                        type = f.Type;
                        break;
                    case IFieldSymbol f when !f.IsStatic && (f.DeclaringSyntaxReferences.Length > 0 && !IsIdentity(f.ContainingType) || (IsUnity(f.ContainingType) || IsMathematics(f.ContainingType)) && f.Name is "x" or "y" or "z" or "w" or "r" or "g" or "b" or "a"):
                        text = OperandText(at.Text) + (IsUnity(f.ContainingType) && f.ContainingType.Name == "Quaternion" ? ".value." : ".") + f.Name;
                        type = f.Type;
                        break;
                    case IFieldSymbol f when !f.IsStatic && IsGodot(f.ContainingType) && f.Name is "X" or "Y" or "Z" or "W" or "R" or "G" or "B" or "A":
                        text = OperandText(at.Text) + (f.ContainingType.Name == "Quaternion" ? ".value." : ".") + f.Name.ToLowerInvariant();
                        type = f.Type;
                        break;
                    case IPropertySymbol p when p.Name == "Length" && p.ContainingType?.SpecialType == SpecialType.System_String:
                        text = OperandText(at.Text) + ".length";
                        type = p.Type;
                        break;
                    case IPropertySymbol p when p.Name == "Count" && (IsCollection(p.ContainingType, "List") || IsCollection(p.ContainingType, "Dictionary") || IsCollection(p.ContainingType, "HashSet")):
                        text = OperandText(at.Text) + ".count";
                        type = p.Type;
                        break;
                    case IPropertySymbol p when (p.Name == "Key" || p.Name == "Value") && p.ContainingType?.Name == "KeyValuePair":
                        text = OperandText(at.Text) + "." + p.Name.ToLowerInvariant();
                        type = p.Type;
                        break;
                    case IPropertySymbol p when !p.IsStatic && at.Type is INamedTypeSymbol of && IsAsset(of):
                        text = AssetReadOf(part, p, of, at.Text);
                        type = p.Type;
                        break;
                }
                if (text == null)
                {
                    RefuseAt(part, id, $"`{part.Identifier.ValueText}` can't be tested in a pattern. Use `if (value.{part.Identifier.ValueText} == ...)`.");
                    return null;
                }
                at = new PatternValue { Text = text, Type = type };
            }
            return at;
        }

        // Two tests joined by `&&` or `||`, a test every value meets left out of an `&&`.
        static string JoinedTests(string left, string right, string op)
        {
            if (op == "&&")
            {
                if (left == "true")
                    return right;
                if (right == "true")
                    return left;
            }
            else if (left == "true" || right == "true")
                return "true";
            return Grouped(left, op) + " " + op + " " + Grouped(right, op);
        }

        // A test as a part of another: in parentheses where it has an operator Purr would take before the one it's in.
        static string Grouped(string test) => Grouped(test, "||");

        static string Grouped(string test, string op) =>
            IsAtom(test) || !TopLevel(test, op == "&&" ? "||" : "&&") && !TopLevel(test, " ? ") ? test : "(" + test + ")";

        // Whether `op` is in `text` outside parentheses and quotes.
        static bool TopLevel(string text, string op)
        {
            int depth = 0;
            for (int i = 0; i < text.Length; i++)
            {
                char c = text[i];
                if (c == '"' || c == '\'')
                {
                    for (i++; i < text.Length && text[i] != c; i++)
                        if (text[i] == '\\')
                            i++;
                    continue;
                }
                if (c == '(' || c == '[' || c == '{')
                    depth++;
                else if (c == ')' || c == ']' || c == '}')
                    depth--;
                else if (depth == 0 && string.CompareOrdinal(text, i, op, 0, op.Length) == 0)
                    return true;
            }
            return false;
        }

        // A pattern's constant beside `==`: `Trait.Knight | Trait.Undead` in parentheses.
        string ConstantText(ExpressionSyntax constant) => constant is BinaryExpressionSyntax ? "(" + Expression(constant) + ")" : Expression(constant);

        static string OperandText(string text) => IsAtom(text) || text.EndsWith("!", StringComparison.Ordinal) && IsAtom(text.TrimEnd('!')) ? text : "(" + text + ")";
    }
}
