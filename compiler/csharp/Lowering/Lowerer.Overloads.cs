// Two methods of one name whose parameters are one type in the simulation's language, where C# has two:
// `int Sum(int[] all)` beside `int Sum(List<int> all)` both take a List<int>, `Go(GameObject g)` beside
// `Go(Transform t)` an Entity, and `Use(Tool t)` beside `Use(Axe a)` the one struct a closed hierarchy is. The first
// keeps its name, and each after it has its parameters' C# types in its own, `Board_Sum_ListInt32`: C# has picked which
// one each call means, so each call names its own.

using System;
using System.Linq;
using System.Text;
using Microsoft.CodeAnalysis;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // What a method's name has after it, where one declared before it in its class would be the same: "" for any other
        static string OverloadMark(IMethodSymbol method)
        {
            method = method.OriginalDefinition;
            if (method.MethodKind != MethodKind.Ordinary || method.Parameters.Length == 0)
                return "";
            if (method.ContainingType.GetMembers(method.Name).Length < 2)
                return "";
            foreach (var other in MembersByPlace(method.ContainingType).Where(one => one.Name == method.Name))
            {
                if (SymbolEqualityComparer.Default.Equals(other, method))
                    return "";
                if (other is IMethodSymbol before && before.MethodKind == MethodKind.Ordinary && before.Parameters.Length == method.Parameters.Length
                    && before.Parameters.Zip(method.Parameters, (a, b) => OneType(a.Type, b.Type)).All(same => same))
                    return "_" + string.Join("_", method.Parameters.Select(p => TypeWord(p.Type)));
            }
            return "";
        }

        // Whether two C# types may be one in the simulation's language
        static bool OneType(ITypeSymbol a, ITypeSymbol b)
        {
            if (SymbolEqualityComparer.Default.Equals(a, b))
                return true;
            if (ListElement(a) is ITypeSymbol one && ListElement(b) is ITypeSymbol other)
                return OneType(one, other);
            if (MeansObject(a) && MeansObject(b))
                return true;
            if ((a.SpecialType == SpecialType.System_String || IsBuilder(a)) && (b.SpecialType == SpecialType.System_String || IsBuilder(b)))
                return true;
            // The classes of a closed hierarchy are its root's struct (Lowerer.Values.Hierarchy.cs)
            return a.TypeKind == TypeKind.Class && b.TypeKind == TypeKind.Class && SymbolEqualityComparer.Default.Equals(TopClass(a), TopClass(b))
                && TopClass(a).SpecialType == SpecialType.None && !MeansObject(a) && !MeansObject(b);
        }

        // The element of what is a list there: an array of one dimension, a List and .NET's interfaces of one
        static ITypeSymbol ListElement(ITypeSymbol type) => type switch
        {
            IArrayTypeSymbol array => array.Rank == 1 ? array.ElementType : null,
            INamedTypeSymbol { TypeArguments: { Length: 1 } } named when NamespaceEquals(named.ContainingNamespace, "System.Collections.Generic")
                && named.Name is "List" or "IList" or "ICollection" or "IEnumerable" or "IReadOnlyList" or "IReadOnlyCollection" => named.TypeArguments[0],
            _ => null,
        };

        // An object of the match's, by whichever of its components the C# has it: an Entity where the code only names it
        static bool MeansObject(ITypeSymbol type) => IsEntityObject(type) || IsIdentity(type) || IsKeptBody(type);

        static ITypeSymbol TopClass(ITypeSymbol type)
        {
            while (type.BaseType != null && type.BaseType.SpecialType == SpecialType.None)
                type = type.BaseType;
            return type;
        }

        // A type in a name: `ListInt32`, `Int32Array`, `Transform`
        static string TypeWord(ITypeSymbol type)
        {
            if (type is IArrayTypeSymbol array)
                return TypeWord(array.ElementType) + "Array";
            var word = new StringBuilder(type.Name);
            if (type is INamedTypeSymbol named)
                foreach (var argument in named.TypeArguments)
                    word.Append(TypeWord(argument));
            return word.ToString();
        }
    }
}
