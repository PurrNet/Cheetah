// What a struct or a data class of the game's says of itself. C# calls its own `ToString` wherever a value of it becomes
// text: `$"costs {price}"`, `"costs " + price`, `string.Format`, `string.Join`, a StringBuilder, a log. Purr has a text of
// its own for every value (`Price { coins = 5 }`), so the call is written: `$"costs {price.ToString()}"`. The method is
// written into its type once the simulation's text asks for it. One that only plain C# asks isn't, as it may use what the
// simulation hasn't.

using System.Collections.Generic;
using System.Linq;
using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        static bool IsOwnToString(MethodDeclarationSyntax method) =>
            method.Identifier.ValueText == "ToString" && method.ParameterList.Parameters.Count == 0 && method.Modifiers.Any(SyntaxKind.OverrideKeyword);

        // Whether the game has any, asked before a line is bound for it
        bool AnySaysItself => anySaysItself ??= GameTrees("ToString").Any(tree => tree.Declared<MethodDeclarationSyntax>().Any(method =>
            IsOwnToString(method) && ModelOf(tree).GetDeclaredSymbol(method) is IMethodSymbol says && OwnToString(says.ContainingType) != null));
        bool? anySaysItself;

        // The `ToString` of a type of the game's that says itself. Null for any other. (Of classes under one another the
        // value's kind would pick one: none of those is written)
        static IMethodSymbol OwnToString(ITypeSymbol type) =>
            type is INamedTypeSymbol named && named.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(named) && !IsPurrApi(named) && !IsApiSpace(named.ContainingNamespace)
                && (named.TypeKind == TypeKind.Struct || IsDataClass(named) && FamilyOf(named) == null)
                ? named.OriginalDefinition.GetMembers("ToString").OfType<IMethodSymbol>().FirstOrDefault(m => m.IsOverride && m.Parameters.Length == 0 && m.DeclaringSyntaxReferences.Length > 0) : null;

        // The `ToString` C# calls on `e`, a value written where text goes: its own, that of the value a `Price?` has, or
        // that of each value of a list a `string.Join` takes. Null where it calls none of the game's, and for
        // `price.ToString()`, which names it
        IMethodSymbol SaidBy(ExpressionSyntax e, CachedModel m)
        {
            if (!AnySaysItself || e is ParenthesizedExpressionSyntax)
                return null;
            var whole = e;
            while (whole.Parent is ParenthesizedExpressionSyntax held)
                whole = held;
            var call = (whole.Parent as ArgumentSyntax)?.Parent?.Parent as InvocationExpressionSyntax;
            bool sum = whole.Parent is BinaryExpressionSyntax plus && plus.IsKind(SyntaxKind.AddExpression)
                || whole.Parent is AssignmentExpressionSyntax adds && adds.IsKind(SyntaxKind.AddAssignmentExpression) && adds.Right == whole;
            bool asked = whole.Parent is MemberAccessExpressionSyntax on && on.Expression == whole && on.Name.Identifier.ValueText == "ToString"
                && on.Parent is InvocationExpressionSyntax { ArgumentList: { Arguments: { Count: 0 } } };
            if (!sum && !asked && call == null && !(whole.Parent is InterpolationSyntax))
                return null;
            var type = m.GetTypeInfo(e).Type;
            var maybe = IsNullable(type) ? ((INamedTypeSymbol)type).TypeArguments[0] : null;
            if (asked && maybe == null)
                return null;
            var maker = call == null ? null : m.GetSymbolInfo(call).Symbol as IMethodSymbol;
            bool joined = maker?.Name is "Join" or "Concat" && IsText(maker.ContainingType) && !IsText(type) && ElementOf(type) != null;
            var says = OwnToString(maybe ?? (joined ? ElementOf(type) : type));
            if (says == null || sum && !(m.GetSymbolInfo(whole.Parent).Symbol is IMethodSymbol { MethodKind: MethodKind.BuiltinOperator, ReturnType: { SpecialType: SpecialType.System_String } }))
                return null;
            return call == null || joined || MakesText(maker) && m.GetTypeInfo(whole).ConvertedType?.SpecialType == SpecialType.System_Object ? says : null;
        }

        // Whether what a call takes as any object is there to be written: `string.Format`, `sb.Append`, `Debug.Log`, `GD.Print`
        static bool MakesText(IMethodSymbol method) =>
            method != null && (IsText(method.ContainingType) ? method.Name is "Format" or "Concat" or "Join" : IsBuilder(method.ContainingType)
                || IsUnity(method.ContainingType) && (method.ContainingType.Name == "Debug" || method.Name == "print") || IsGodot(method.ContainingType) && method.ContainingType.Name == "GD");

        // `.ToString()` after a value that becomes text, `text` being the value
        string AsText(ExpressionSyntax e, string text) =>
            SaidBy(e, model) is IMethodSymbol says && Same(says.ContainingType, model.GetTypeInfo(e).Type?.OriginalDefinition) ? (Loosest(text) == Binds.Primary ? text : "(" + text + ")") + ItsText(says, e) : text;

        string ItsText(IMethodSymbol says, SyntaxNode at)
        {
            if (says == null)
                return "";
            Reach(says);
            return ".ToString(" + string.Join(", ", MemberArguments(Known(says), at)) + ")";
        }

        const string TextJoinSaidCode =
            "// .NET's string.Join, of a list of what says itself.\n" +
            "string TextJoinSaid<T>(string separator, List<T> parts)\n" +
            "{\n" +
            "    mut string text = \"\";\n" +
            "    for (int i = 0; i < parts.count; i++) text += i == 0 ? parts[i].ToString() : separator + parts[i].ToString();\n" +
            "    return text;\n" +
            "}\n";

        // The methods code reaches by making text of a value, which it doesn't name (Reached)
        IEnumerable<IMethodSymbol> SaidIn(SyntaxNode code, CachedModel m) =>
            AnySaysItself ? code.DescendantNodes().OfType<ExpressionSyntax>().Select(e => SaidBy(e, m)).Where(says => says != null) : Enumerable.Empty<IMethodSymbol>();

        // Where a type written before anything asked for its text has room for its `ToString`
        readonly Dictionary<ISymbol, (StringBuilder In, int At)> textRooms = new Dictionary<ISymbol, (StringBuilder, int)>(SymbolEqualityComparer.Default);

        // Whether a type's method is a `ToString` that nothing has asked for so far
        bool IsUnasked(MethodDeclarationSyntax method) =>
            IsOwnToString(method) && ModelOf(method.SyntaxTree).GetDeclaredSymbol(method) is IMethodSymbol says && !(Same(OwnToString(says.ContainingType), says) && queued.Contains(says));

        // One that text asks for, put at the end of its type. A type that isn't written yet is written with it
        void Says(MethodDeclarationSyntax syntax, IMethodSymbol says)
        {
            var type = says.ContainingType;
            if (!textRooms.TryGetValue(says, out var room))
            {
                Reach(type);
                return;
            }
            textRooms.Remove(says);
            Into(SpaceOf(type), type);
            From(syntax);
            int from = output.Length;
            if (output[room.At - 2] != '{')
                output.Append('\n');
            Method(syntax, type, Kind(type));
            MoveUp(from, room.At);
        }
    }
}
