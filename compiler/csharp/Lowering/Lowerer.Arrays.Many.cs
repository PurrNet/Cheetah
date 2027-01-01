// Arrays of two and three dimensions: `int[,] cells = new int[8, 6];`, `cells[x, y]`, `cells.GetLength(0)`. Each is a
// list of all its elements and its lengths beside it, in C#'s order (the last index goes fastest), in a struct written
// into the game where one is used: so an element is whatever an array's is (text, a reference, a class), a small one
// costs what it holds, and `foreach`, `Length` and `Array.Clear` are the list's.

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        const string Array2Code =
            "// .NET's T[,]: every element in one list, row by row, with the two lengths beside it.\n" +
            "[InPlace]\n" +
            "struct Array2<T>\n" +
            "{\n" +
            "    List<T> items;\n" +
            "    int length0;\n" +
            "    int length1;\n" +
            "\n" +
            "    mut void Make(int a, int b)\n" +
            "    {\n" +
            "        items.Clear();\n" +
            "        items.Resize(a * b);\n" +
            "        length0 = a;\n" +
            "        length1 = b;\n" +
            "    }\n" +
            "}\n";

        const string Array2OfCode =
            "// `new T[a, b]`: each element its type's zero.\n" +
            "Array2<T> Array2Of<T>(int a, int b) { return Array2<T> { items = [default; a * b], length0 = a, length1 = b }; }\n";

        const string Array2AtCode =
            "// Where `cells[x, y]` is in the list, or -1 where .NET throws, which reads as zero and writes nothing.\n" +
            "int Array2At(int length1, int x, int y) { return y >= 0 && y < length1 ? x * length1 + y : -1; }\n";

        const string Array3Code =
            "// .NET's T[,,]: every element in one list, the last index going fastest, with the three lengths beside it.\n" +
            "[InPlace]\n" +
            "struct Array3<T>\n" +
            "{\n" +
            "    List<T> items;\n" +
            "    int length0;\n" +
            "    int length1;\n" +
            "    int length2;\n" +
            "\n" +
            "    mut void Make(int a, int b, int c)\n" +
            "    {\n" +
            "        items.Clear();\n" +
            "        items.Resize(a * b * c);\n" +
            "        length0 = a;\n" +
            "        length1 = b;\n" +
            "        length2 = c;\n" +
            "    }\n" +
            "}\n";

        const string Array3OfCode =
            "// `new T[a, b, c]`: each element its type's zero.\n" +
            "Array3<T> Array3Of<T>(int a, int b, int c) { return Array3<T> { items = [default; a * b * c], length0 = a, length1 = b, length2 = c }; }\n";

        const string Array3AtCode =
            "// Where `cells[x, y, z]` is in the list, or -1 where .NET throws, which reads as zero and writes nothing.\n" +
            "int Array3At(int length1, int length2, int x, int y, int z)\n" +
            "{\n" +
            "    return y >= 0 && y < length1 && z >= 0 && z < length2 ? (x * length1 + y) * length2 + z : -1;\n" +
            "}\n";

        static int RankOf(ITypeSymbol type) => type is IArrayTypeSymbol array ? array.Rank : 0;

        bool IsArrayOfMany(ExpressionSyntax e) => e != null && RankOf(model.GetTypeInfo(e).Type) > 1;

        // `Array2<int>`, with its struct written into the game.
        string ArrayOfManyType(IArrayTypeSymbol array, SyntaxNode at)
        {
            if (array.Rank > 3)
                return TypeRefused(array, at, "An array can have up to three dimensions. Use one array and work the index out: `cells[(x * height + y) * depth + z]`.");
            return (array.Rank == 2 ? Use("Array2", Array2Code) : Use("Array3", Array3Code)) + "<" + TypeName(array.ElementType, at) + ">";
        }

        // The list an array's elements are in: itself, or of more dimensions the one inside it.
        string Listed(ExpressionSyntax array) => Expression(array) + (IsArrayOfMany(array) ? ".items" : "");

        // `cells[x, y]`
        string ElementOfMany(ElementAccessExpressionSyntax el)
        {
            int rank = RankOf(model.GetTypeInfo(el.Expression).Type);
            // Written twice: for the list, and for its lengths
            if (!IsPlace(Strip(el.Expression)) || !Calm(el.Expression))
                return RefuseAt(el.Expression, "PCS0551", $"Store `{Short(el.Expression)}` in a local before reading an element of it.");
            if (rank > 3)
                return "default";
            string on = Expression(el.Expression);
            string at = rank == 2 ? Use("Array2At", Array2AtCode) : Use("Array3At", Array3AtCode);
            return on + ".items[" + at + "(" + on + ".length1, " + (rank == 3 ? on + ".length2, " : "") + string.Join(", ", el.ArgumentList.Arguments.Select(a => Expression(a.Expression))) + ")]";
        }

        // The lengths of `new T[a, b]` with no elements written, or null for anything else.
        static List<ExpressionSyntax> ManyLengths(ExpressionSyntax e) =>
            e is ArrayCreationExpressionSyntax { Initializer: null } made && made.Type.RankSpecifiers.Count > 0 && made.Type.RankSpecifiers[0].Rank > 1 ? made.Type.RankSpecifiers[0].Sizes.ToList() : null;

        // An array of more than one dimension made, as a value.
        string ManyValue(ExpressionSyntax e, IArrayTypeSymbol type)
        {
            string name = ArrayOfManyType(type, e);
            if (type.Rank > 3)
                return "default";
            if (ArrayElements(e) is InitializerExpressionSyntax written)
            {
                // `{ { 1, 2 }, { 3, 4 } }`: C# has every row as long as the first
                var lengths = new List<int>();
                IEnumerable<ExpressionSyntax> all = new[] { (ExpressionSyntax)written };
                for (int d = 0; d < type.Rank; d++)
                {
                    lengths.Add(all.FirstOrDefault() is InitializerExpressionSyntax first ? first.Expressions.Count : 0);
                    all = all.OfType<InitializerExpressionSyntax>().SelectMany(row => row.Expressions).ToList();
                }
                return name + " { items = [" + string.Join(", ", all.Select(Expression)) + "], " + string.Join(", ", lengths.Select((n, d) => "length" + d + " = " + n)) + " }";
            }
            var sizes = ManyLengths(e).Select(Expression).ToList();
            // A field's default is a constant, which calls nothing
            if (inDefault)
                return name + " { items = [default; " + string.Join(" * ", ManyLengths(e).Select(Operand)) + "], " + string.Join(", ", sizes.Select((n, d) => "length" + d + " = " + n)) + " }";
            string of = type.Rank == 2 ? Use("Array2Of", Array2OfCode) : Use("Array3Of", Array3OfCode);
            return of + "<" + TypeName(type.ElementType, e) + ">(" + string.Join(", ", sizes) + ")";
        }

        // `cells = new int[w, h];`, a statement: the array's own list made as long, so none is made to be copied.
        bool ManyAssigned(ExpressionSyntax e, int depth)
        {
            // (Another name may have the array it had: Lowerer.Sharing.cs)
            if (SayCopies || !(Strip(e) is AssignmentExpressionSyntax a) || !a.IsKind(SyntaxKind.SimpleAssignmentExpression) || !(ManyLengths(Strip(a.Right)) is List<ExpressionSyntax> sizes)
                || sizes.Count > 3 || !IsArrayOfMany(a.Left) || !IsPlace(Strip(a.Left)) || IsSetByCode(a.Left) || Strip(a.Left) is ElementAccessExpressionSyntax || Elsewhere(e))
                return false;
            Line(depth, Expression(a.Left) + ".Make(" + string.Join(", ", sizes.Select(Expression)) + ");");
            return true;
        }

        // `cells.Length`, `Rank`: null for anything else.
        string ManyMember(MemberAccessExpressionSyntax m, string name) =>
            !IsArrayOfMany(m.Expression) ? null
            : name == "Length" ? Expression(m.Expression) + ".items.count"
            : name == "Rank" ? RankOf(model.GetTypeInfo(m.Expression).Type).ToString()
            : null;

        // `cells.GetLength(0)`, `GetUpperBound(0)`, `GetLowerBound(0)`, of an array of any dimensions: null for anything else.
        string ArrayBound(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (method.ContainingType?.SpecialType != SpecialType.System_Array || method.IsStatic || !(method.Name is "GetLength" or "GetUpperBound" or "GetLowerBound")
                || !(call.Expression is MemberAccessExpressionSyntax on) || call.ArgumentList.Arguments.Count != 1)
                return null;
            var asked = call.ArgumentList.Arguments[0].Expression;
            int rank = RankOf(model.GetTypeInfo(on.Expression).Type);
            if (!(model.GetConstantValue(asked) is { HasValue: true, Value: int d }) || d < 0 || d >= rank)
                return RefuseAt(asked, "PCS0551", $"Write the dimension as a number from 0 to {rank - 1}: `{Short(on.Expression)}.{method.Name}(0)`.");
            if (method.Name == "GetLowerBound")
                return "0";
            string length = Expression(on.Expression) + (rank == 1 ? ".count" : ".length" + d);
            return method.Name == "GetLength" ? length : "(" + length + " - 1)";
        }
    }
}
