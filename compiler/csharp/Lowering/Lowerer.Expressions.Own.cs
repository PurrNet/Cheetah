// What C# lets a struct say of itself that the simulation's language has no form of: a conversion, an indexer, what
// `true`, `false`, `++` and `--` are of it, and the equality of its fields that .NET's collections ask of one with no
// `==`. Each is refused where code uses it, with the method to write.

using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // An operator the simulation's language can't declare
        static bool IsOwnForm(OperatorDeclarationSyntax o) =>
            o.OperatorToken.IsKind(SyntaxKind.TrueKeyword) || o.OperatorToken.IsKind(SyntaxKind.FalseKeyword) || o.OperatorToken.IsKind(SyntaxKind.PlusPlusToken) || o.OperatorToken.IsKind(SyntaxKind.MinusMinusToken);

        bool? anyOwnForms;

        // Whether the game declares any: where it does not, no line is looked at.
        bool AnyOwnForms() => anyOwnForms ??= basis != null ? basis.AnyOwnForms() : GameTrees().Any(tree =>
            tree.AllOf<ConversionOperatorDeclarationSyntax, IndexerDeclarationSyntax>().Length > 0 || tree.All<OperatorDeclarationSyntax>().Any(IsOwnForm));

        static bool IsGames(IMethodSymbol method) => method != null && method.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(method);

        // Refuses `e` where it is, or is converted by, one of the game's own such forms. Null for any other.
        string OwnFormRefused(ExpressionSyntax e, TypeInfo info)
        {
            if (!AnyOwnForms())
                return null;
            string Operand(ExpressionSyntax value) => Strip(value) is BinaryExpressionSyntax or PrefixUnaryExpressionSyntax or CastExpressionSyntax or ConditionalExpressionSyntax ? $"({Short(Strip(value))})" : Short(Strip(value));
            string Name(ITypeSymbol type) => type.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat);
            string Said(ITypeSymbol type) => Name(type).Split('.').Last() is var name && name.Length > 0 ? char.ToUpperInvariant(name[0]) + name.Substring(1) : "Value";
            string Converts(ITypeSymbol from, ITypeSymbol to, IMethodSymbol by) => Same(by.ContainingType, to)
                ? $"`{Name(to)}`'s conversion from `{Name(from)}` isn't supported in simulated code. Make it a static method, and call it: `static {Name(to)} From{Said(from)}({Name(from)} value)`, then `{Name(to)}.From{Said(from)}({Short(Strip(e is CastExpressionSyntax cast ? cast.Expression : e))})`."
                : $"`{Name(from)}`'s conversion to `{Name(to)}` isn't supported in simulated code. Make it a method, and call it: `public {Name(to)} To{Said(to)}()`, then `{Operand(e is CastExpressionSyntax cast2 ? cast2.Expression : e)}.To{Said(to)}()`.";
            if (e is CastExpressionSyntax && model.GetSymbolInfo(e).Symbol is IMethodSymbol { MethodKind: MethodKind.Conversion } written && IsGames(written))
                return RefuseAt(e, "PCS0154", Converts(written.Parameters[0].Type, written.ReturnType, written));
            if (e is ElementAccessExpressionSyntax at && model.GetSymbolInfo(e).Symbol is IPropertySymbol { IsIndexer: true } indexer && indexer.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(indexer))
                return RefuseAt(e, "PCS0154", $"`{Name(indexer.ContainingType)}`'s indexer isn't supported in simulated code. Make it a method: `public {Name(indexer.Type)} At({string.Join(", ", indexer.Parameters.Select(p => Name(p.Type) + " " + p.Name))})`, then `{Short(at.Expression)}.At({string.Join(", ", at.ArgumentList.Arguments)})`.");
            if (e is PrefixUnaryExpressionSyntax or PostfixUnaryExpressionSyntax && model.GetSymbolInfo(e).Symbol is IMethodSymbol { MethodKind: MethodKind.UserDefinedOperator, Name: "op_Increment" or "op_Decrement" } step && IsGames(step))
            {
                var place = e is PrefixUnaryExpressionSyntax pre ? pre.Operand : ((PostfixUnaryExpressionSyntax)e).Operand;
                return RefuseAt(e, "PCS0154", $"`{(step.Name == "op_Increment" ? "++" : "--")}` of `{Name(step.ContainingType)}` isn't supported in simulated code. Make it a method: `{place} = {place}.{(step.Name == "op_Increment" ? "Next" : "Before")}();`.");
            }
            if (info.Type != null && !Same(info.Type, info.ConvertedType) || info.Type != null && e.Parent is IfStatementSyntax or WhileStatementSyntax or DoStatementSyntax or ForStatementSyntax or ConditionalExpressionSyntax or PrefixUnaryExpressionSyntax or BinaryExpressionSyntax)
            {
                if (info.ConvertedType != null && model.GetConversion(e) is { IsUserDefined: true, MethodSymbol: IMethodSymbol { MethodKind: MethodKind.Conversion } made } && IsGames(made))
                    return RefuseAt(e, "PCS0154", Converts(info.Type, info.ConvertedType, made));
                bool tested = e.Parent is IfStatementSyntax or WhileStatementSyntax or DoStatementSyntax or ForStatementSyntax || e.Parent is ConditionalExpressionSyntax c && c.Condition == e
                    || e.Parent is BinaryExpressionSyntax b && (b.IsKind(SyntaxKind.LogicalAndExpression) || b.IsKind(SyntaxKind.LogicalOrExpression));
                if (tested && info.Type is INamedTypeSymbol { TypeKind: TypeKind.Struct } value && value.GetMembers("op_True").OfType<IMethodSymbol>().Any(IsGames))
                    return RefuseAt(e, "PCS0154", $"`{Name(value)}`'s `operator true` isn't supported in simulated code. Make it a `bool` property, and test that: `{Short(e)}.IsTrue`.");
            }
            return null;
        }

        // `path == other` of two lists: whether they are one object, in C#.
        string SameObjectRefused(BinaryExpressionSyntax b)
        {
            if (IsNull(b.Left) || IsNull(b.Right) || !(model.GetTypeInfo(b.Left).Type is ITypeSymbol left) || !IsShared(left) || !IsShared(model.GetTypeInfo(b.Right).Type))
                return null;
            string kind = CollectionKind(left);
            return RefuseAt(b, "PCS0155", $"`{Short(b)}` asks whether both are the same {kind} object, and simulated code has no {kind} objects to compare. Compare what is in them, in a loop, or keep an `int` that says which {kind} is meant.");
        }

        static bool IsFloatVector(ITypeSymbol type) =>
            type != null && (IsGodot(type) && type.Name is "Vector2" or "Vector3" or "Vector4" || type is INamedTypeSymbol math && IsMathematics(math) && type.Name is "float2" or "float3" or "float4" or "double2" or "double3" or "double4");

        // `V % 2f` of a vector of floats: what to write for one of its parts
        string VectorRemainder(ExpressionSyntax of, ExpressionSyntax by)
        {
            string x = IsGodot(model.GetTypeInfo(of).Type) ? ".X" : ".x";
            string By() => IsFloatVector(model.GetTypeInfo(by).Type) ? (Strip(by) is IdentifierNameSyntax or MemberAccessExpressionSyntax ? Short(Strip(by)) + x : "2f") : Short(Strip(by));
            return "Floating-point `%` isn't supported in simulated code. Wrap each part on its own, like `" + (IsGodotHost ? "Mathf.PosMod(" : "Mathf.Repeat(") + (Strip(of) is IdentifierNameSyntax or MemberAccessExpressionSyntax ? Short(Strip(of)) : "v") + x + ", " + By() + ")`.";
        }

        // `a.Equals(b)` of a game's struct whose `Equals` takes an `object`, its own override or the one every struct
        // has: simulated code has no `object`, so the struct needs one that takes it by its type. A number, an enum or
        // an object is compared with `==`.
        string BoxedEqualsRefused(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (method.Name != "Equals" || method.Parameters.Length == 0 || method.ContainingType.SpecialType == SpecialType.System_String)
                return null;
            var one = method.IsStatic ? call.ArgumentList.Arguments[0].Expression : call.Expression is MemberAccessExpressionSyntax on ? on.Expression : null;
            var type = (one == null ? model.GetEnclosingSymbol(call.SpanStart)?.ContainingType : model.GetTypeInfo(one).Type) as INamedTypeSymbol;
            if (type == null)
                return null;
            if (IsNumber(type) || type.SpecialType is SpecialType.System_Boolean or SpecialType.System_Char || type.TypeKind == TypeKind.Enum || IsIdentity(type))
                return RefuseAt(call, "PCS0156", $"`Equals` can't be used here in simulated code. Use `{(one == null ? "this" : Short(Strip(one)))} == {Short(call.ArgumentList.Arguments.Last().Expression)}`.");
            if (method.Parameters[0].Type.SpecialType != SpecialType.System_Object || type.TypeKind != TypeKind.Struct || type.DeclaringSyntaxReferences.Length == 0 || IsGenerated(type))
                return null;
            var fields = type.GetMembers().Where(m => !m.IsStatic && (m is IFieldSymbol { IsImplicitlyDeclared: false } || m is IPropertySymbol { IsIndexer: false } p && IsAutoProperty(p))).Select(m => m.Name).ToList();
            string same = fields.Count == 0 ? "true" : string.Join(" && ", fields.Select(f => f + " == other." + f));
            string how = method.IsStatic ? $", and use `{Short(Strip(one))}.Equals({Short(call.ArgumentList.Arguments.Last().Expression)})`" : "";
            return RefuseAt(call, "PCS0156", $"`Equals(object)` can't be used in simulated code. Add one that takes a `{type.Name}` to `{type.Name}`{how}: `public bool Equals({type.Name} other) => {same};`.");
        }

        // `points.Contains(p)` of a game's struct: C# compares all its fields, or as its `Equals` says.
        string FieldsComparedRefused(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!(method.Name is "Contains" or "IndexOf" or "LastIndexOf" or "Remove" or "ContainsValue") || !(call.Expression is MemberAccessExpressionSyntax on))
                return null;
            var from = method.IsStatic && method.ReducedFrom == null ? call.ArgumentList.Arguments.FirstOrDefault()?.Expression : on.Expression;
            var element = from == null ? null : model.GetTypeInfo(from).Type is IArrayTypeSymbol array ? array.ElementType
                : model.GetTypeInfo(from).Type is INamedTypeSymbol { TypeArguments: { Length: > 0 } } of && (IsShared(of) || IsLinq(method)) && !IsCollection(of, "HashSet") ? of.TypeArguments[of.TypeArguments.Length - 1] : null;
            if (!(element is INamedTypeSymbol { TypeKind: TypeKind.Struct } value) || value.DeclaringSyntaxReferences.Length == 0 || IsGenerated(value)
                || method.Name == "Remove" && IsCollection(model.GetTypeInfo(from).Type, "Dictionary"))
                return null;
            string field = value.GetMembers().OfType<IFieldSymbol>().FirstOrDefault(f => !f.IsStatic && !f.IsImplicitlyDeclared)?.Name ?? "id";
            string by = $"(one => one.{field} == other.{field})";
            return RefuseAt(call, "PCS0156", $"`{method.Name}` can't compare `{value.Name}` structs in simulated code. Say what to compare: `{Short(Strip(from))}." + (method.Name is "IndexOf" or "LastIndexOf" ? "Find" + method.Name.Replace("Of", "") : method.Name == "Remove" ? "RemoveAll" : "Any") + by + "`.");
        }
    }
}
