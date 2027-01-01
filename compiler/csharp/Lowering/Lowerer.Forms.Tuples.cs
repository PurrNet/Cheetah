// C#'s tuples. A tuple of n values is a generic struct of the simulation's, `TupleN<T1, ..., Tn> { Ti Itemi; }`,
// written once after the game's code: a tuple made is that struct made, an element read by name is its place's
// field, a deconstruction is a local or an assignment for each element, a foreach that deconstructs names its
// element and takes the parts out first, and `==` of two tuples compares their values in order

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
        readonly Dictionary<int, string> tupleNames = new Dictionary<int, string>();

        string TupleType(INamedTypeSymbol tuple, SyntaxNode at)
        {
            var elements = tuple.TupleElements;
            if (elements.Length > 7)
                return TypeRefused(tuple, at, "Tuples can have up to 7 values in simulated code. Use a struct instead: `public struct Totals { public int kills; ... }`.");
            return TupleName(elements.Length) + "<" + string.Join(", ", elements.Select(e => TypeName(e.Type, at))) + ">";
        }

        // The struct a tuple of `count` values is, written once: `Tuple2`, or `CSharpTuple2` where the game has a
        // type of that name.
        string TupleName(int count)
        {
            if (tupleNames.TryGetValue(count, out var known))
                return known;
            string name = "Tuple" + count;
            if (compilation.GetSymbolsWithName(name, SymbolFilter.Type).Any())
                name = "CSharpTuple" + count;
            var parameters = Enumerable.Range(1, count).Select(i => "T" + i).ToList();
            helpers[name] = "// C#'s tuple of " + count + " values: its values in order, Item1 on\nstruct " + name + "<" + string.Join(", ", parameters) + ">\n{\n"
                + string.Concat(parameters.Select((p, i) => "    " + p + " Item" + (i + 1) + ";\n")) + "}\n";
            tupleNames[count] = name;
            PlainValue(name);
            return name;
        }

        // `(a, b)` as a value: the struct made, `Tuple2<int, float> { Item1 = a, Item2 = b }`.
        string TupleValue(TupleExpressionSyntax t)
        {
            if (t.Parent is AssignmentExpressionSyntax assigned && assigned.Left == t || t.Parent is ArgumentSyntax { Parent: TupleExpressionSyntax } && IsDeconstructionPart(t))
                return RefuseAt(t, "PCS0133", "`(a, b) = ...` must be its own statement. Move it to its own line.");
            var info = model.GetTypeInfo(t);
            var type = info.ConvertedType as INamedTypeSymbol ?? info.Type as INamedTypeSymbol;
            if (type == null || !type.IsTupleType || type.TupleElements.Length != t.Arguments.Count)
                return RefuseAt(t, "PCS0133", "This tuple needs a type. Declare it first: `(int, float) pair = (a, b);`");
            return TupleType(type, t) + " { " + string.Join(", ", t.Arguments.Select((a, i) => "Item" + (i + 1) + " = " + Expression(a.Expression))) + " }";
        }

        bool IsDeconstructionPart(TupleExpressionSyntax t)
        {
            SyntaxNode at = t;
            while (at.Parent is ArgumentSyntax { Parent: TupleExpressionSyntax outer })
                at = outer;
            return at.Parent is AssignmentExpressionSyntax a && a.Left == at || at.Parent is ForEachVariableStatementSyntax;
        }

        // An element read by its name or its place: the struct's field.
        static string TupleField(IFieldSymbol field) => (field.CorrespondingTupleField ?? field).Name;

        // ---- Deconstruction ----

        static bool IsDeconstruction(ExpressionSyntax e) =>
            e is AssignmentExpressionSyntax a && a.IsKind(SyntaxKind.SimpleAssignmentExpression)
            && (a.Left is TupleExpressionSyntax || a.Left is DeclarationExpressionSyntax d && d.Designation is ParenthesizedVariableDesignationSyntax);

        // What a deconstruction gives a value to: a place there already, a local declared here, a discard, or a
        // tuple of them.
        sealed class TupleTarget
        {
            public SyntaxNode At;
            public ExpressionSyntax Place;
            public ILocalSymbol Declared;
            public SyntaxToken Name;
            public TypeSyntax Type;
            public bool Discard;
            public List<TupleTarget> Parts;
        }

        // ...and the value each target is given: an expression of the right side, or a text (a part of a value).
        sealed class TupleAssign
        {
            public TupleTarget Target;
            public ExpressionSyntax Value;
            public string Text;
        }

        TupleTarget TargetOf(ExpressionSyntax e)
        {
            switch (e)
            {
                case ParenthesizedExpressionSyntax p:
                    return TargetOf(p.Expression);
                case TupleExpressionSyntax t:
                    return new TupleTarget { At = t, Parts = t.Arguments.Select(a => TargetOf(a.Expression)).ToList() };
                case DeclarationExpressionSyntax d:
                    return TargetOf(d.Designation, d.Type);
                case IdentifierNameSyntax id when model.GetSymbolInfo(id).Symbol is IDiscardSymbol:
                    return new TupleTarget { At = id, Discard = true };
            }
            return new TupleTarget { At = e, Place = e };
        }

        TupleTarget TargetOf(VariableDesignationSyntax d, TypeSyntax type)
        {
            switch (d)
            {
                case SingleVariableDesignationSyntax single:
                    return new TupleTarget { At = single, Declared = model.GetDeclaredSymbol(single) as ILocalSymbol, Name = single.Identifier, Type = type };
                case ParenthesizedVariableDesignationSyntax several:
                    return new TupleTarget { At = several, Parts = several.Variables.Select(v => TargetOf(v, type)).ToList() };
            }
            return new TupleTarget { At = d, Discard = true };
        }

        static IEnumerable<TupleTarget> Leaves(TupleTarget target) =>
            target.Parts == null ? new[] { target } : target.Parts.SelectMany(Leaves);

        // `var (a, b) = (1, 2);`, `(x, y) = (y, x);`, `var (min, max) = Range(list);`: a statement for each part.
        bool TupleStatement(ExpressionSyntax e, int depth)
        {
            if (!IsDeconstruction(e))
                return false;
            int had = wrote;
            var a = (AssignmentExpressionSyntax)e;
            var target = TargetOf(a.Left);
            var places = Leaves(target).Where(l => l.Place != null).ToList();
            foreach (var place in places)
                if (TupleTargetRefused(place.Place) is string why)
                {
                    RefuseAt(place.Place, "PCS0133", why);
                    return true;
                }
            // C# finds every place before it assigns any: a place found through one assigned before it is refused
            for (int i = 0; i < places.Count; i++)
                for (int j = 0; j < i; j++)
                {
                    var earlier = PlaceRoot(places[j].Place);
                    var one = new HashSet<ISymbol>(earlier == null ? new ISymbol[0] : new[] { earlier }, SymbolEqualityComparer.Default);
                    if (PlaceIndexes(places[i].Place).Any(index => Mentions(index, one))
                        || Same(PlaceRoot(places[i].Place), earlier) && IsWholePlace(places[j].Place) && ThroughShared(places[i].Place))
                    {
                        RefuseAt(places[i].Place, "PCS0133", $"`{places[i].Place}` depends on `{places[j].Place}`, which this line also assigns. Assign them one at a time.");
                        return true;
                    }
                }
            var roots = new HashSet<ISymbol>(places.Select(p => PlaceRoot(p.Place)).Where(s => s != null), SymbolEqualityComparer.Default);
            var before = new List<string>();
            var assigns = new List<TupleAssign>();
            if (!Deconstructed(target, a.Right, null, null, a, roots, before, assigns))
                return true;
            // C# works out every value first and then assigns them: in order is the same, but where a value reads a
            // place assigned before it, or changes something, each value is kept first
            bool held = places.Count > 0 && assigns.Count > 1 && assigns.Select((x, i) => (x, i)).Any(p =>
                p.x.Value != null && (p.i > 0 && !Calm(p.x.Value) || Mentions(p.x.Value, roots)));
            if (held)
                foreach (var x in assigns.Where(x => x.Value != null && !(x.Target.Discard && Calm(x.Value))))
                {
                    string kept = FormLocal(x.Target.At, (x.Target.Name.ValueText is string n && n.Length > 0 ? n : LastName(x.Target.Place) ?? "value") + "Next");
                    before.Add(KeptIn(kept, x.Value, Expression(x.Value)));
                    x.Text = kept;
                    x.Value = null;
                }
            // ...and finds every place before the first value: `(got, slots[next]) = Take();`, where Take changes `next`
            var indexes = IndexesFirst(places.Select(p => p.Place), a.Right, depth);
            foreach (var line in before)
                Line(depth, line);
            foreach (var x in assigns)
                TupleAssigned(x, depth);
            if (wrote == had)
                Because("nothing reads it");
            foreach (var index in indexes)
                chainKept.Remove(index);
            return true;
        }

        // The local, parameter or field a place is in: `bag` of `bag.items[i]`, `hp` of `this.hp`.
        ISymbol PlaceRoot(ExpressionSyntax place)
        {
            for (var e = Strip(place); ;)
            {
                if (e is MemberAccessExpressionSyntax m)
                {
                    if (IsThisOrBase(m.Expression))
                        return model.GetSymbolInfo(m).Symbol;
                    e = Strip(m.Expression);
                }
                else if (e is ElementAccessExpressionSyntax el)
                    e = Strip(el.Expression);
                else
                    return model.GetSymbolInfo(e).Symbol;
            }
        }

        // `i` and `order[j]` of `rows[i].slots[order[j]]`: what finds a place, from the left as C# works it out
        static IEnumerable<ExpressionSyntax> PlaceIndexes(ExpressionSyntax place) =>
            Strip(place).DescendantNodesAndSelf(n => !(n is BracketedArgumentListSyntax)).OfType<ElementAccessExpressionSyntax>()
                .SelectMany(el => el.ArgumentList.Arguments.Select(a => a.Expression)).OrderBy(index => index.SpanStart);

        static bool IsWholePlace(ExpressionSyntax place) =>
            Strip(place) is IdentifierNameSyntax || Strip(place) is MemberAccessExpressionSyntax m && m.Expression is ThisExpressionSyntax;

        // Whether a place is an element of a list, a map or an array, which C# holds by reference
        bool ThroughShared(ExpressionSyntax place) =>
            Strip(place).DescendantNodesAndSelf().OfType<ElementAccessExpressionSyntax>().Any(el => model.GetTypeInfo(el.Expression).Type is ITypeSymbol t && IsShared(t));

        // Gives each target of `target` its value from `value` (an expression) or `text` (a part of a value),
        // into `assigns`; lines that keep a value first go into `before`. False where it is refused (said).
        bool Deconstructed(TupleTarget target, ExpressionSyntax value, string text, ITypeSymbol type, SyntaxNode at, HashSet<ISymbol> roots, List<string> before, List<TupleAssign> assigns)
        {
            if (target.Parts == null)
            {
                assigns.Add(new TupleAssign { Target = target, Value = value, Text = text });
                return true;
            }
            var stripped = value;
            while (stripped is ParenthesizedExpressionSyntax p)
                stripped = p.Expression;
            if (stripped is TupleExpressionSyntax literal && literal.Arguments.Count == target.Parts.Count)
            {
                for (int i = 0; i < literal.Arguments.Count; i++)
                    if (!Deconstructed(target.Parts[i], literal.Arguments[i].Expression, null, null, at, roots, before, assigns))
                        return false;
                return true;
            }
            type ??= model.GetTypeInfo(value).Type;
            if (text == null)
            {
                if (IsPlainRead(value) && !Mentions(value, roots))
                    text = Expression(value);
                else if (Leaves(target).Any(GoesAnywhere))
                {
                    text = FormLocal(value, "values");
                    before.Add(KeptIn(text, value, Expression(value)));
                }
                else // `var (_, _) = Both();`
                {
                    text = "_";
                    if (Dropped(value) is string line)
                        before.Add(line);
                }
            }
            if (type is INamedTypeSymbol tuple && tuple.IsTupleType && tuple.TupleElements.Length == target.Parts.Count)
            {
                for (int i = 0; i < target.Parts.Count; i++)
                    if (!Deconstructed(target.Parts[i], null, text + ".Item" + (i + 1), tuple.TupleElements[i].Type, at, roots, before, assigns))
                        return false;
                return true;
            }
            if (type is INamedTypeSymbol pair && pair.Name == "KeyValuePair" && pair.ContainingNamespace?.ToDisplayString() == "System.Collections.Generic" && target.Parts.Count == 2)
            {
                return Deconstructed(target.Parts[0], null, text + ".key", pair.TypeArguments[0], at, roots, before, assigns)
                    && Deconstructed(target.Parts[1], null, text + ".value", pair.TypeArguments[1], at, roots, before, assigns);
            }
            var names = string.Join(", ", target.Parts.Select(p => "out var " + (p.Name.ValueText is string n && n.Length > 0 ? n : "part")));
            RefuseAt(target.At, "PCS0133", type != null && type.GetMembers("Deconstruct").Length > 0 && type.DeclaringSyntaxReferences.Length > 0
                ? $"Automatic deconstruction of `{type.Name}` isn't supported in simulated code. Call it: `{value?.ToString() ?? "value"}.Deconstruct({names});`"
                : $"A `{type?.ToDisplayString() ?? "value"}` can't be deconstructed in simulated code. Read its parts by name: `var a = value.a;`");
            return false;
        }

        // Whether what a target is given goes anywhere
        bool GoesAnywhere(TupleTarget target) => target.Place != null || target.Declared != null && NamedAfter(target.Declared, target.At);

        // One target given its value.
        void TupleAssigned(TupleAssign x, int depth)
        {
            string value() => x.Text ?? Expression(x.Value);
            var target = x.Target;
            void unread()
            {
                if (x.Value != null && !Calm(x.Value) && (x.Text != null ? "_ = " + x.Text + ";" : Dropped(x.Value)) is string line)
                    Line(depth, line);
            }
            if (target.Discard)
            {
                unread();
                return;
            }
            if (target.Place != null)
            {
                string place = Expression(target.Place);
                Line(depth, place + " = " + value() + ";");
                return;
            }
            var local = target.Declared;
            if (local == null)
                return;
            if (!GoesAnywhere(target))
            {
                unread();
                return;
            }
            bool typed = target.Type != null && !target.Type.IsVar || x.Value != null && NeedsItsType(x.Value);
            string type = typed ? TypeOf(local, local.Type, (SyntaxNode)target.Type ?? target.At) : "var";
            Line(depth, (mutableLocals.Contains(local) ? "mut " : "") + type + " " + target.Name.ValueText + " = " + value() + ";");
        }

        // A value Purr gives its type from where it goes: `default`, `null`, `[]` for a new list.
        bool NeedsItsType(ExpressionSyntax value)
        {
            var e = Strip(value);
            return e is DefaultExpressionSyntax || e.IsKind(SyntaxKind.DefaultLiteralExpression) || e.IsKind(SyntaxKind.NullLiteralExpression)
                || e is ImplicitObjectCreationExpressionSyntax || e is BaseObjectCreationExpressionSyntax && model.GetTypeInfo(e).Type is ITypeSymbol made && IsShared(made);
        }

        // Whether code names `local` anywhere in the code it is declared in.
        bool NamedAfter(ILocalSymbol local, SyntaxNode at)
        {
            var body = at.Ancestors().FirstOrDefault(n => n is BaseMethodDeclarationSyntax || n is AccessorDeclarationSyntax || n is LocalFunctionStatementSyntax || n is AnonymousFunctionExpressionSyntax) ?? at.SyntaxTree.GetRoot();
            return body.Under<IdentifierNameSyntax>().Any(id => id.Identifier.ValueText == local.Name && Same(model.GetSymbolInfo(id).Symbol, local));
        }

        // Whether `e` reads any of `symbols` (besides `skip`, the place's own root).
        bool Mentions(SyntaxNode e, HashSet<ISymbol> symbols, SyntaxNode skip = null) =>
            symbols.Count > 0 && e.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>().Any(id => id != skip && model.GetSymbolInfo(id).Symbol is ISymbol s && symbols.Contains(s));

        // A value read where it is, which reading twice reads the same: a local, a parameter, a field of one, a
        // constant, an element at a steady index.
        bool IsPlainRead(ExpressionSyntax e)
        {
            switch (e)
            {
                case ParenthesizedExpressionSyntax p:
                    return IsPlainRead(p.Expression);
                case LiteralExpressionSyntax _:
                    return true;
                // (a simulated class's own field is its row's: `walls.open`)
                case IdentifierNameSyntax id:
                    return model.GetSymbolInfo(id).Symbol is ILocalSymbol || model.GetSymbolInfo(id).Symbol is IParameterSymbol
                        || model.GetSymbolInfo(id).Symbol is IFieldSymbol field && (field.IsConst || code?.Identity == null || !field.IsStatic && OwnFieldRefused(field, id) == null);
                // ...and what a list, a map, a set or a text says of itself: its count, its length
                case MemberAccessExpressionSyntax m when model.GetSymbolInfo(m).Symbol is IPropertySymbol p:
                    return (p.Name == "Count" && (IsCollection(p.ContainingType, "List") || IsCollection(p.ContainingType, "Dictionary") || IsCollection(p.ContainingType, "HashSet"))
                        || p.Name == "Length" && p.ContainingType?.SpecialType == SpecialType.System_String
                        || (p.Name == "Key" || p.Name == "Value") && p.ContainingType?.Name == "KeyValuePair") && IsPlainRead(m.Expression);
                case MemberAccessExpressionSyntax m:
                    return model.GetSymbolInfo(m).Symbol is IFieldSymbol f && (f.IsConst || f.IsStatic && f.IsReadOnly
                        || !f.IsStatic && m.Expression is ThisExpressionSyntax && OwnFieldRefused(f, m) == null
                        || !f.IsStatic && !(model.GetTypeInfo(m.Expression).Type is INamedTypeSymbol owner && IsIdentity(owner)) && IsPlainRead(m.Expression));
                case ElementAccessExpressionSyntax el:
                    return IsPlainRead(el.Expression) && el.ArgumentList.Arguments.All(a => IsPlainRead(a.Expression));
            }
            return false;
        }

        // A value read again where it is used again, giving the same: a plain read, or C#'s own operators on such
        // (`ticks % 2`, `-at.x`). A game's own operator is a call, worked out once.
        bool IsRepeatable(ExpressionSyntax e)
        {
            switch (e)
            {
                case ParenthesizedExpressionSyntax p:
                    return IsRepeatable(p.Expression);
                case BinaryExpressionSyntax b when !b.IsKind(SyntaxKind.CoalesceExpression) && !b.IsKind(SyntaxKind.AsExpression) && !b.IsKind(SyntaxKind.IsExpression):
                    return !(model.GetSymbolInfo(b).Symbol is IMethodSymbol op && op.MethodKind == MethodKind.UserDefinedOperator) && IsRepeatable(b.Left) && IsRepeatable(b.Right);
                case PrefixUnaryExpressionSyntax u when u.IsKind(SyntaxKind.UnaryMinusExpression) || u.IsKind(SyntaxKind.UnaryPlusExpression) || u.IsKind(SyntaxKind.LogicalNotExpression) || u.IsKind(SyntaxKind.BitwiseNotExpression):
                    return !(model.GetSymbolInfo(u).Symbol is IMethodSymbol op1 && op1.MethodKind == MethodKind.UserDefinedOperator) && IsRepeatable(u.Operand);
                case CastExpressionSyntax c:
                    return !(model.GetSymbolInfo(c).Symbol is IMethodSymbol op2 && op2.MethodKind == MethodKind.Conversion) && IsRepeatable(c.Expression);
            }
            return IsPlainRead(e);
        }

        // Why a deconstruction can't assign to `place`, or null where it can: a local, a parameter, a field of one
        // that is no entity's, an element of a list, a map or an array.
        string TupleTargetRefused(ExpressionSyntax place)
        {
            for (var at = Strip(place); ;)
            {
                if (at is MemberAccessExpressionSyntax m)
                {
                    if (!(model.GetSymbolInfo(m).Symbol is IFieldSymbol f) || f.IsStatic)
                        return $"`{m}` can't be assigned in a deconstruction. Use its own statement: `{place} = ...;`";
                    if (m.Expression is ThisExpressionSyntax)
                        return OwnFieldRefused(f, place);
                    if (model.GetTypeInfo(m.Expression).Type is INamedTypeSymbol other && IsIdentity(other))
                        return $"`{place}` belongs to another entity, so it can't be assigned in a deconstruction. Use its own statement: `{place} = ...;`";
                    at = Strip(m.Expression);
                }
                else if (at is ElementAccessExpressionSyntax el)
                {
                    at = Strip(el.Expression);
                }
                else
                {
                    var symbol = model.GetSymbolInfo(at).Symbol;
                    if (symbol is ILocalSymbol || symbol is IParameterSymbol p && !IsIdentity(p.Type))
                        return null;
                    if (symbol is IFieldSymbol own && !own.IsStatic)
                        return OwnFieldRefused(own, place);
                    return $"`{place}` can't be assigned in a deconstruction. Use its own statement: `{place} = ...;`";
                }
            }
        }

        // A field of the class's own is assigned as any line assigns it, where it is the simulation's to keep.
        string OwnFieldRefused(IFieldSymbol field, ExpressionSyntax place) =>
            code?.Identity != null && FieldKind(field) is string kind && kind != "unity" && (kind != "prefab" || IsGodotHost) ? null
                : $"`{place}` can't be assigned in a deconstruction. Use its own statement: `{place} = ...;`";

        // `foreach (var (key, value) in map)`: `foreach (var entry in map) { var key = entry.key; var value = entry.value; ... }`.
        void ForEachDeconstructed(ForEachVariableStatementSyntax fv, int depth)
        {
            var element = model.GetForEachStatementInfo(fv).ElementType;
            var target = TargetOf(fv.Variable);
            foreach (var place in Leaves(target).Where(l => l.Place != null))
                if (TupleTargetRefused(place.Place) is string why)
                {
                    RefuseAt(place.Place, "PCS0103", why);
                    return;
                }
            bool entries = element is INamedTypeSymbol pair && pair.Name == "KeyValuePair";
            // (a queue, a stack, a dictionary's keys: Lowerer.Collections.cs)
            string head = CollectionLoop(fv, out string each);
            if (head != null && each == null)
                return;
            string name = each ?? FormLocal(fv, entries ? "entry" : "item");
            var before = new List<string>();
            var assigns = new List<TupleAssign>();
            if (target.Parts == null || !Deconstructed(target, null, name, element, fv, new HashSet<ISymbol>(SymbolEqualityComparer.Default), before, assigns))
                return;
            void First(int inside)
            {
                foreach (var line in before)
                    Line(inside, line);
                foreach (var x in assigns)
                    TupleAssigned(x, inside);
            }
            // (`foreach (var (a, b) in pairs.OrderBy(p => p.a))`: the chain's own loop, Lowerer.Linq.cs)
            if (ChainOf(fv.Expression, model) is LinqChain chain && ChainLooped(chain))
            {
                ChainForeach(fv, chain, depth, name, First);
                return;
            }
            // A list made where the loop reads it is a local first, which gives `[...]` its type
            var made = fv.Expression;
            while (made is ParenthesizedExpressionSyntax parenthesized)
                made = parenthesized.Expression;
            bool local = made is BaseObjectCreationExpressionSyntax && model.GetTypeInfo(made).Type is ITypeSymbol madeType && IsShared(madeType);
            int inner = depth;
            string source;
            if (local)
            {
                source = FormLocal(fv.Expression, name + "Items");
                Line(depth, "{");
                Line(depth + 1, TypeName(model.GetTypeInfo(made).Type, made) + " " + source + " = " + Expression(made) + ";");
                inner = depth + 1;
            }
            else
                source = head == null ? Expression(fv.Expression) : null;
            Line(inner, head ?? "foreach (var " + name + " in " + source + ")");
            Line(inner, "{");
            First(inner + 1);
            if (fv.Statement is BlockSyntax block)
                Statements(block.Statements, inner + 1);
            else
                Statement(fv.Statement, inner + 1);
            Line(inner, "}");
            if (local)
                Line(depth, "}");
        }

        // ---- Comparing tuples ----

        bool IsTupleComparison(BinaryExpressionSyntax b) =>
            (b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression))
            && (model.GetTypeInfo(b.Left).Type is INamedTypeSymbol { IsTupleType: true } || model.GetTypeInfo(b.Right).Type is INamedTypeSymbol { IsTupleType: true });

        // `(a, b) == (c, d)` is `(a == c && b == d)`, as C# compares them: in order, by each element's own `==`.
        string TupleComparison(BinaryExpressionSyntax b)
        {
            var left = TupleParts(b.Left);
            var right = TupleParts(b.Right);
            if (left == null || right == null || left.Count != right.Count)
            {
                // (a part C# compares by its own `==`, or a tuple the comparison would work out once for each part)
                var own = new[] { b.Left, b.Right }.Select(side => model.GetTypeInfo(side).Type).OfType<INamedTypeSymbol>().Where(t => t.IsTupleType)
                    .SelectMany(t => t.TupleElements).FirstOrDefault(element => !IsComparedPart(element.Type));
                return RefuseAt(b, "PCS0133", own != null
                    ? $"These tuples can't be compared with `==`, because one part is a `{own.Type.ToDisplayString()}`. Compare each part: `a.Item1 == b.Item1 && a.Item2 == b.Item2`."
                    : "Store both tuples in locals before comparing them, or compare each part: `a.x == b.x && a.y == b.y`.");
            }
            // (`||` in parentheses: Purr takes `&&` first, as C# does)
            bool equals = b.IsKind(SyntaxKind.EqualsExpression);
            string joined = string.Join(equals ? " && " : " || ", left.Zip(right, (l, r) => l + (equals ? " == " : " != ") + r));
            return equals ? joined : "(" + joined + ")";
        }

        // A part a tuple's `==` compares as Purr's `==` does: a number, text, an entity, a player.
        bool IsComparedPart(ITypeSymbol t) => IsNumberOrText(t) || IsIdentity(t) || IsPurr(t, "Entity") || IsPurr(t, "PlayerID");

        // The texts of a tuple's parts for a comparison: a tuple made here, or one read where it is. Null for any other,
        // or where a part is a value C#'s `==` compares its own way (Unity's vectors, a struct).
        List<string> TupleParts(ExpressionSyntax e)
        {
            var stripped = e;
            while (stripped is ParenthesizedExpressionSyntax p)
                stripped = p.Expression;
            if (stripped is TupleExpressionSyntax literal)
                return literal.Arguments.All(a => IsComparedPart(model.GetTypeInfo(a.Expression).Type)) ? literal.Arguments.Select(a => Expression(a.Expression)).ToList() : null;
            if (!(model.GetTypeInfo(stripped).Type is INamedTypeSymbol tuple) || !tuple.IsTupleType || !IsPlainRead(stripped) || !tuple.TupleElements.All(f => IsComparedPart(f.Type)))
                return null;
            string text = Expression(stripped);
            return tuple.TupleElements.Select((f, i) => text + ".Item" + (i + 1)).ToList();
        }
    }
}
