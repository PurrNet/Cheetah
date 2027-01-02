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
                    case "IndexOf" when args.Count == 2:
                        return Expression(args[0].Expression) + ".IndexOf(" + Expression(args[1].Expression) + ")";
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
