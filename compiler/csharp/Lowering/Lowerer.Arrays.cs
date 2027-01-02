// Arrays, as Unity code writes them: `public Wave[] waves;`, `public Transform[] waypoints;`, `int[] costs`, set in
// the Inspector and read by `.Length`, an index and `foreach`. The simulation keeps two things an array can be:
//
//  - a list, which is what an array with no length said is, wherever it is written: a field, a local, a parameter,
//    what a method returns. Unity saves an array as it saves a list, so the bake fills it as one;
//  - its own fixed array, for a field with its length said (`[Length(8)] public int[] lanes;`), and for a local
//    written out with its elements that code only reads by index (`int[] steps = { 1, 2, 4 };`).
//
// `new T[n]` is a list of n elements, each the type's zero, as C#'s are: assigned to a place it empties the list and
// makes it n long, and where a value is asked it is `[default; n]`, or a few written out. An array's
// element is the element itself in C#, of either kind (`marks[0].Bump()` changes the array's own, where a list hands
// a struct out as a copy), so what the simulation's language changes only by replacing an element is the element
// taken out, changed and put back (Lowerer.Data.Changed.cs).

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
        // The most elements a new array is written out with
        const int ArrayWritten = 256;

        bool? anyArrays;

        // Whether the game writes an array at all: where it writes none, nothing here has anything to read.
        bool AnyArrays()
        {
            if (anyArrays == null)
                anyArrays = GameTrees().Any(tree => tree.AllOf<ArrayTypeSyntax, ImplicitArrayCreationExpressionSyntax>().Length > 0);
            return anyArrays.Value;
        }

        // Whether the game has anything whose element is changed by taking it out of its list: a data class, or an
        // array, whose element C# changes where it is.
        bool AnyKept() => AnyData() || AnyArrays();

        // An array kept at a length that never changes, where one could be made anew or made longer: a field with
        // its length said. (A local that is the fixed array is only ever read by index: OnlyIndexed.)
        bool IsFixedArray(ExpressionSyntax e)
        {
            var symbol = model.GetSymbolInfo(Strip(e)).Symbol;
            return (symbol is IFieldSymbol || symbol is IPropertySymbol) && Attribute(symbol, "Length") != null;
        }

        // ...or a local that names one, or `(all = made)`: its length, or null for any other
        int? FixedLength(ExpressionSyntax e) =>
            Strip(e) is AssignmentExpressionSyntax set && set.IsKind(SyntaxKind.SimpleAssignmentExpression) ? FixedLength(set.Left)
                : model.GetSymbolInfo(Strip(e)).Symbol is var symbol && symbol is ILocalSymbol { Type: IArrayTypeSymbol } local
                ? local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax { Initializer: { Value: ExpressionSyntax given } } ? FixedLength(given) : null
                : IsFixedArray(e) && Attribute(symbol, "Length").ConstructorArguments.FirstOrDefault().Value is int length ? length : null;

        // Whether `e` is one of those, or a line's pick that can be
        bool GivesFixed(ExpressionSyntax e) => Strip(e) switch
        {
            ConditionalExpressionSyntax either => GivesFixed(either.WhenTrue) || GivesFixed(either.WhenFalse),
            SwitchExpressionSyntax picks => picks.Arms.Any(arm => GivesFixed(arm.Expression)),
            var one => FixedLength(one) != null,
        };

        // Whether `e` is an array of `length` elements, as far as the code says: one of those, one written out, or nothing
        bool IsOfLength(ExpressionSyntax e, int length) => Strip(e) switch
        {
            ConditionalExpressionSyntax either => IsOfLength(either.WhenTrue, length) && IsOfLength(either.WhenFalse, length),
            SwitchExpressionSyntax picks => picks.Arms.All(arm => IsOfLength(arm.Expression, length)),
            ThrowExpressionSyntax _ => true,
            CastExpressionSyntax cast => IsOfLength(cast.Expression, length),
            InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Clone" } } } cloned } => IsOfLength(cloned.Expression, length),
            var one => ArrayElements(one)?.Expressions.Count == length || ArrayLength(one) is ExpressionSyntax size && model.GetConstantValue(size) is { HasValue: true, Value: int made } && made == length
                || FixedLength(one) == length || IsNoValue(one),
        };

        // One of those where an array of any length goes, which it is not in the simulation: handed to the game's own method,
        // given back by one, or stored in another place.
        void FixedGiven(SyntaxNode body)
        {
            if (!AnyArrays())
                return;
            foreach (var set in body.Under<AssignmentExpressionSyntax>())
                if (set.IsKind(SyntaxKind.SimpleAssignmentExpression) && IsFixedArray(set.Left) && FixedLength(set.Left) is int kept && !IsOfLength(set.Right, kept))
                    RefuseAt(set.Right, "PCS0015", $"`{Short(set.Left)}` has a fixed length, so it can't be set to `{Short(set.Right)}`. Remove `[Length]` from the field.");
            foreach (var e in body.Under<IdentifierNameSyntax>().Cast<ExpressionSyntax>().Concat(body.Under<MemberAccessExpressionSyntax>()))
            {
                SyntaxNode at = e;
                string between = null; // ...`?:` or `switch`, where that may pick an array of any length instead
                int? length = null;
                while (at.Parent is ParenthesizedExpressionSyntax || at.Parent is ConditionalExpressionSyntax picked && picked.Condition != at || at.Parent is SwitchExpressionArmSyntax arm && arm.Expression == at)
                {
                    at = at.Parent;
                    var others = at is ConditionalExpressionSyntax either ? new[] { either.WhenTrue, either.WhenFalse } : at is SwitchExpressionArmSyntax ? ((SwitchExpressionSyntax)at.Parent).Arms.Select(one => one.Expression).ToArray() : null;
                    if (at is SwitchExpressionArmSyntax)
                        at = at.Parent;
                    if (others != null && between == null && (length ??= FixedLength(e)) != null && others.Any(other => !other.Span.Contains(e.Span) && !IsOfLength(other, length.Value)))
                        between = at is SwitchExpressionSyntax ? "switch" : "?:";
                }
                if (between != null)
                {
                    RefuseAt(e, "PCS0015", $"`{Short(e)}` has a fixed length, so `{between}` can't pick between it and an array of any length. Remove `[Length]` from the field.");
                    continue;
                }
                if (!(at.Parent is ArgumentSyntax || at.Parent is MemberAccessExpressionSyntax { Parent: InvocationExpressionSyntax } named && named.Name != at || at.Parent is AssignmentExpressionSyntax to && to.Right == at
                        || at.Parent is ReturnStatementSyntax || at.Parent is ArrowExpressionClauseSyntax) || !IsFixedArray(e))
                    continue;
                var extended = at.Parent is MemberAccessExpressionSyntax on && on.Expression == at && on.Parent is InvocationExpressionSyntax asked
                    && model.GetSymbolInfo(asked).Symbol is IMethodSymbol { ReducedFrom: IMethodSymbol } reduced && IsGames(reduced) ? reduced : null;
                string why = extended != null ? $"so `{NameSaid(extended)}` can't take it"
                    : at.Parent is ArgumentSyntax { Parent: { Parent: InvocationExpressionSyntax call } } && model.GetSymbolInfo(call).Symbol is IMethodSymbol method && (IsGames(method) || method.Name is "Add" or "Insert" or "Enqueue" or "Push")
                        ? $"so `{NameSaid(method)}` can't take it"
                    : at.Parent is AssignmentExpressionSyntax set && set.Right == at && !IsFixedArray(set.Left) && SayCopies ? $"so `{Short(set.Left)}` can't be the same array"
                    : at.Parent is ReturnStatementSyntax || at.Parent is ArrowExpressionClauseSyntax { Parent: MethodDeclarationSyntax or LocalFunctionStatementSyntax } ? "so a method can't return it" : null;
                if (why != null)
                    RefuseAt(e, "PCS0015", $"`{Short(e)}` has a fixed length, {why}. Remove `[Length]` from the field.");
            }
        }

        // An array, a list or kept at a fixed length: its element is the element itself in C#.
        bool IsArray(ExpressionSyntax e) => RankOf(e == null ? null : model.GetTypeInfo(e).Type) > 0;

        static InitializerExpressionSyntax ArrayElements(ExpressionSyntax e) => e switch
        {
            ArrayCreationExpressionSyntax made => made.Initializer,
            ImplicitArrayCreationExpressionSyntax made => made.Initializer,
            InitializerExpressionSyntax bare when bare.IsKind(SyntaxKind.ArrayInitializerExpression) => bare,
            _ => null,
        };

        // `new T[n]` with no elements written, of one dimension: its length, or null for anything else.
        static ExpressionSyntax ArrayLength(ExpressionSyntax e) =>
            e is ArrayCreationExpressionSyntax made && made.Initializer == null && made.Type.RankSpecifiers.Count > 0 && made.Type.RankSpecifiers[0].Rank == 1
                && !(made.Type.RankSpecifiers[0].Sizes[0] is OmittedArraySizeExpressionSyntax) ? made.Type.RankSpecifiers[0].Sizes[0] : null;

        // An array made, as a value: its elements where they are written, and for `new T[n]` n of the type's default
        // (`[default; n]`, or each written out where they are few).
        string ArrayValue(ExpressionSyntax e)
        {
            var info = model.GetTypeInfo(e);
            if ((info.Type ?? info.ConvertedType) is IArrayTypeSymbol many && many.Rank > 1)
                return ManyValue(e, many); // (Lowerer.Arrays.Many.cs)
            // Its elements written: a list's literal, an array among them a literal in the literal
            if (ArrayElements(e) is InitializerExpressionSyntax elements)
                return "[" + string.Join(", ", Items(e, (info.Type ?? info.ConvertedType) is IArrayTypeSymbol list ? list.ElementType : null, elements.Expressions)) + "]";
            if (ArrayLength(e) is ExpressionSyntax size)
            {
                var known = model.GetConstantValue(size);
                if (known.HasValue && known.Value is int n && n >= 0 && n <= ArrayWritten)
                    return "[" + string.Join(", ", Enumerable.Repeat("default", n)) + "]";
                return "[default; " + Expression(size) + "]";
            }
            return "[]";
        }

        // What a list, a set or a map is made of, each as it's written. One read where it's made, `new float[] { 1, 2 }[i]`,
        // has in Purr what its values are, the widest of them: where none is the list's own type by itself, the last is
        // made one, `[1, float(2)]`.
        List<string> Items(ExpressionSyntax made, ITypeSymbol type, IReadOnlyList<ExpressionSyntax> values)
        {
            var items = values.Select(Expression).ToList();
            if (items.Count == 0 || type == null || !IsNumber(type) || !ReadWhereMade(made))
                return items;
            string purr = TypeName(type, made);
            if (purr is "int" or "long" or "float" or "double" && !values.Any(v => model.GetTypeInfo(v).Type is ITypeSymbol own && IsNumber(own) && TypeName(own, v) == purr))
                items[items.Count - 1] = purr + "(" + items[items.Count - 1] + ")";
            return items;
        }

        // Whether a list is read where it's made, and has no place that says its type: a member, an element or a method
        // of it is, a `foreach` goes over it, or .NET's own method is handed it (`Array.IndexOf(new[] { 1, 2 }, x)`)
        bool ReadWhereMade(ExpressionSyntax made)
        {
            SyntaxNode at = made;
            while (at.Parent is ParenthesizedExpressionSyntax)
                at = at.Parent;
            return at.Parent switch
            {
                MemberAccessExpressionSyntax member => member.Expression == at,
                ElementAccessExpressionSyntax element => element.Expression == at,
                CommonForEachStatementSyntax each => each.Expression == at,
                ArgumentSyntax { Parent: { Parent: InvocationExpressionSyntax call } } =>
                    model.GetSymbolInfo(call).Symbol?.ContainingNamespace?.ToString() is "System" or "System.Linq",
                _ => false,
            };
        }

        // `costs = new int[n];`, a statement: the list emptied and made n long, each element the type's zero, as
        // C#'s are. The length is worked out before the list is emptied (`costs = new int[costs.Length * 2]`). A property
        // with a `set` of its own is handed the new list instead.
        bool ArrayMade(ExpressionSyntax e) =>
            e != null && Strip(e) is AssignmentExpressionSyntax a && a.IsKind(SyntaxKind.SimpleAssignmentExpression) && ArrayLength(Strip(a.Right)) != null
            && model.GetTypeInfo(a.Left).Type is IArrayTypeSymbol && !IsFixedArray(a.Left) && !IsSetByCode(a.Left);

        // Whether a statement is such an assignment, or returns an array made with its length: more than a line.
        bool ArrayMakes(StatementSyntax s) => AnyArrays()
            && (s is ExpressionStatementSyntax made && (ArrayMade(made.Expression) || Strip(made.Expression) is AssignmentExpressionSyntax set && ManyLengths(Strip(set.Right)) != null) && !Elsewhere(made.Expression)
                || s is ReturnStatementSyntax returned && returned.Expression != null && ArrayLength(Strip(returned.Expression)) != null);

        // `return new int[n];`: a list of the method's own made n long, and returned.
        bool ArrayReturned(ExpressionSyntax value, int depth)
        {
            if (value == null || !AnyArrays() || !(ArrayLength(Strip(value)) is ExpressionSyntax size) || !(model.GetTypeInfo(Strip(value)).Type is IArrayTypeSymbol type))
                return false;
            string name = FreshName(value, "made");
            Line(depth, "{");
            Line(depth + 1, "mut " + TypeName(type, value) + " " + name + " = [];");
            Line(depth + 1, name + ".Resize(" + Expression(size) + ");");
            Line(depth + 1, "return " + name + ";");
            Line(depth, "}");
            return true;
        }

        bool ArrayAssigned(ExpressionSyntax e, int depth)
        {
            if (AnyArrays() && ManyAssigned(e, depth))
                return true;
            if (!AnyArrays() || !ArrayMade(e) || Elsewhere(e))
                return false;
            var a = (AssignmentExpressionSyntax)Strip(e);
            var size = ArrayLength(Strip(a.Right));
            string place = Expression(a.Left);
            Line(depth, "{");
            string length;
            if (model.GetConstantValue(size).HasValue)
            {
                length = Expression(size);
            }
            else
            {
                length = FreshName(e, "length");
                Line(depth + 1, "var " + length + " = " + Expression(size) + ";");
            }
            // (Another array, and what else has the one from before keeps that)
            string made = SayCopies ? FreshName(e, "made") : place;
            Line(depth + 1, SayCopies ? "mut " + TypeName(model.GetTypeInfo(a.Left).Type, a.Left) + " " + made + " = [];" : place + ".Clear();");
            Line(depth + 1, made + ".Resize(" + length + ");");
            if (SayCopies)
                Line(depth + 1, place + " = " + made + ";");
            Line(depth, "}");
            return true;
        }

        // A local that is an array, declared with one made: null for any other declaration (a local declared with a
        // place is that place's own, as a list's is).
        string ArrayLocal(VariableDeclarationSyntax d, VariableDeclaratorSyntax v, ILocalSymbol local, bool allowMut)
        {
            if (!(local.Type is IArrayTypeSymbol type) || v.Initializer == null)
                return null;
            var value = Strip(v.Initializer.Value);
            string name = v.Identifier.ValueText;
            if (ArrayElements(value) is InitializerExpressionSyntax elements && type.Rank == 1)
            {
                string mut = allowMut && mutableLocals.Contains(local) ? "mut " : "";
                // Written out and only read by index: the simulation's fixed array, which is the method's own
                // (TypeOf: a local that holds prefabs says so, Identity.Prefabs)
                if (OnlyIndexed(v, local))
                    return mut + TypeOf(local, type.ElementType, d.Type) + "[" + elements.Expressions.Count + "] " + name + " = " + ArrayValue(value);
                return mut + TypeOf(local, type, d.Type) + " " + name + " = " + ArrayValue(value);
            }
            if (type.Rank > 1 && (ArrayElements(value) ?? (object)ManyLengths(value)) != null)
                return (allowMut && mutableLocals.Contains(local) ? "mut " : "") + TypeOf(local, type, d.Type) + " " + name + " = " + ArrayValue(value);
            if (ArrayLength(value) is ExpressionSyntax size)
            {
                if (!(d.Parent is LocalDeclarationStatementSyntax))
                    return null;
                return "mut " + TypeOf(local, type, d.Type) + " " + name + " = []; " + name + ".Resize(" + Expression(size) + ")";
            }
            return null;
        }

        // Whether every use of a local is `a[i]`, `a.Length` or the list a `foreach` goes through: nothing that takes
        // the array whole (`a[1..3]` does), which would ask for a list.
        bool OnlyIndexed(VariableDeclaratorSyntax v, ILocalSymbol local)
        {
            var scope = v.Ancestors().OfType<MemberDeclarationSyntax>().First();
            foreach (var use in scope.Under<IdentifierNameSyntax>())
            {
                if (use.Identifier.ValueText != local.Name || !Same(model.GetSymbolInfo(use).Symbol, local))
                    continue;
                SyntaxNode at = use;
                while (at.Parent is ParenthesizedExpressionSyntax)
                    at = at.Parent;
                bool read = at.Parent is ElementAccessExpressionSyntax element && element.Expression == at
                        && element.ArgumentList.Arguments.All(index => model.GetTypeInfo(index.Expression).Type?.ToDisplayString() != "System.Range")
                    || at.Parent is MemberAccessExpressionSyntax member && member.Expression == at && member.Name.Identifier.ValueText == "Length"
                    // (a loop over the fixed array reads a copy of it, which a line of the loop that writes it can tell)
                    || at.Parent is ForEachStatementSyntax each && each.Expression == at && !Writes(each.Statement).Any(target => Same(model.GetSymbolInfo(Root(target)).Symbol, local));
                if (!read)
                    return false;
            }
            return true;
        }

        // A copy of a list, a map, a set or an array, as C# writes one: what a refusal of two places sharing one says
        // to write.
        static string CopyOf(ITypeSymbol type, string of) =>
            type is IArrayTypeSymbol ? "(" + type.ToDisplayString().Replace("*", "") + ")" + of + ".Clone()" : IsBuilder(type) ? "new StringBuilder(" + of + ".ToString())" : "new " + type.ToDisplayString().Replace("System.Collections.Generic.", "") + "(" + of + ")";

        const string ArrayResizeCode =
            "// .NET's Array.Resize: another array of that length, with what the first held. One of that length already stays.\n" +
            "void ArrayResize<T>(mut List<T> array, int length)\n" +
            "{\n" +
            "    if (array.count == length) return;\n" +
            "    mut List<T> made = array.Copy();\n" +
            "    made.Resize(length);\n" +
            "    array = made;\n" +
            "}\n";

        // An array of a fixed length is no list in Purr, and has none of a list's methods
        static string FixedIndexOfCode(int length) =>
            "// .NET's Array.IndexOf for an array of " + length + "\n" +
            "int FixedIndexOf" + length + "<T>(T[" + length + "] array, T item)\n" +
            "{\n" +
            "    for (int i = 0; i < " + length + "; i++) if (array[i] == item) return i;\n" +
            "    return -1;\n" +
            "}\n";

        // .NET's own for an array that the simulation has for a list: null for any other call.
        string ArrayCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (ArrayBound(call, method) is string bound)
                return bound;
            var owner = method.ContainingType;
            var args = call.ArgumentList.Arguments;
            var receiver = (call.Expression as MemberAccessExpressionSyntax)?.Expression;
            if (owner?.SpecialType == SpecialType.System_Array && method.IsStatic)
            {
                if (IsWholeArrayCall(method))
                    return RefuseAt(call, "PCS0551", $"`Array.{method.Name}` must be its own statement.");
                switch (method.Name)
                {
                    case "Empty" when args.Count == 0:
                        return "[]";
                    case "IndexOf" when args.Count == 2 && FixedLength(args[0].Expression) is int length:
                        return Use("FixedIndexOf" + length, FixedIndexOfCode(length)) + "<" + TypeName(ElementOf(model.GetTypeInfo(args[0].Expression).Type), call) + ">(" + Expression(args[0].Expression) + ", " + Expression(args[1].Expression) + ")";
                    case "IndexOf" when args.Count == 2:
                        return Expression(args[0].Expression) + ".IndexOf(" + Expression(args[1].Expression) + ")";
                    // Another array there, and the one that was is as long as before for who else names it
                    case "Resize" when args.Count == 2 && SayCopies && !IsFixedArray(args[0].Expression):
                        Use("ArrayResize", ArrayResizeCode);
                        return "ArrayResize(" + Expression(args[0].Expression) + ", " + Expression(args[1].Expression) + ")";
                    // The array is the place's own: the same list made longer or shorter, what it held kept
                    case "Resize" when args.Count == 2 && !IsFixedArray(args[0].Expression):
                        return Expression(args[0].Expression) + ".Resize(" + Expression(args[1].Expression) + ")";
                    case "Resize" when args.Count == 2:
                        return Refused(call, $"`{args[0].Expression}` has a fixed length. To resize it, remove `[Length]` from the field, or create it with `new int[n]`.");
                }
                return Refused(call, $"`Array.{method.Name}` isn't supported in simulated code. Use `Array.IndexOf`, `Resize`, `Clear`, `Fill`, `Reverse`, `Copy`, `Sort`, `Empty<T>()` or a loop.");
            }
            // A copy is the value: `(int[])costs.Clone()`, `list.ToArray()`
            if (receiver != null && args.Count == 0 && (owner?.SpecialType == SpecialType.System_Array && method.Name == "Clone" || IsCollection(owner, "List") && method.Name == "ToArray"))
                return Copied(receiver);
            return null;
        }
    }
}
