// A type the game writes in several parts (`partial struct Purse`, what it keeps in one file and what it does in another),
// which is one in Purr. What it keeps is in the order the game's files are read in (Lowerer.Order.cs), never the one that a
// compile was handed them in: every machine that builds the game lays it out alike. And of a struct in parts, the methods,
// properties and operators are written once the match's code names them, as a class's methods are: a part of it can be plain
// C#'s own, or one that a tool writes, full of .NET.

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        static bool InParts(INamedTypeSymbol type) => type.DeclaringSyntaxReferences.Length > 1;

        List<TypeDeclarationSyntax> DeclarationsInOrder(INamedTypeSymbol type) =>
            type.DeclaringSyntaxReferences.OrderBy(part => PlaceOf(part.SyntaxTree)).ThenBy(part => part.Span.Start).Select(part => part.GetSyntax()).OfType<TypeDeclarationSyntax>().ToList();

        IEnumerable<ISymbol> MembersInOrder(INamedTypeSymbol type) =>
            !InParts(type) ? (IEnumerable<ISymbol>)type.GetMembers()
                : type.GetMembers().OrderBy(member => PlaceOf(member.Locations.FirstOrDefault()?.SourceTree)).ThenBy(member => member.Locations.FirstOrDefault()?.SourceSpan.Start ?? 0);

        Dictionary<SyntaxTree, int> places;

        // Where a file comes among the game's
        int PlaceOf(SyntaxTree file)
        {
            places ??= trees.Select((tree, at) => new KeyValuePair<SyntaxTree, int>(tree, at)).ToDictionary(one => one.Key, one => one.Value);
            return file != null && places.TryGetValue(file, out int at) ? at : -1;
        }

        // The same order for what is worked out of the compile alone, which the project's folder isn't known to: by the files'
        // whole paths, folder by folder, as ComparePaths has them (a closed hierarchy's classes: Lowerer.Values.Hierarchy.cs)
        static readonly Comparer<SyntaxReference> ByPlace = Comparer<SyntaxReference>.Create((a, b) =>
        {
            int path = ComparePaths(a.SyntaxTree.FilePath.Replace('\\', '/'), b.SyntaxTree.FilePath.Replace('\\', '/'));
            return path != 0 ? path : a.Span.Start.CompareTo(b.Span.Start);
        });

        static IEnumerable<SyntaxReference> PartsByPlace(INamedTypeSymbol type) => type.DeclaringSyntaxReferences.OrderBy(part => part, ByPlace);

        static IEnumerable<ISymbol> MembersByPlace(INamedTypeSymbol type) =>
            !InParts(type) ? (IEnumerable<ISymbol>)type.GetMembers()
                : type.GetMembers().Where(member => member.DeclaringSyntaxReferences.Length > 0).OrderBy(member => member.DeclaringSyntaxReferences[0], ByPlace);

        // Whether `member` is written once the match's code names it
        bool IsOnDemand(ISymbol member) =>
            member?.ContainingType is INamedTypeSymbol { TypeKind: TypeKind.Struct } type && InParts(type) && !IsGenerated(type)
            && (member is IPropertySymbol { IsStatic: false, IsIndexer: false } property ? !IsAutoProperty(property)
                : member is IMethodSymbol method && !IsBodiless(method) && (method.MethodKind == MethodKind.UserDefinedOperator
                    || method.MethodKind == MethodKind.Ordinary && !method.IsStatic && !IsObjectOverride(method) && !IsAskedByName(method, Kind(type))));

        // The other of two operators that go together, in C# as in Purr: `>` beside `<`
        static IMethodSymbol PairOf(IMethodSymbol method)
        {
            string other = method.Name switch
            {
                WellKnownMemberNames.EqualityOperatorName => WellKnownMemberNames.InequalityOperatorName,
                WellKnownMemberNames.InequalityOperatorName => WellKnownMemberNames.EqualityOperatorName,
                WellKnownMemberNames.LessThanOperatorName => WellKnownMemberNames.GreaterThanOperatorName,
                WellKnownMemberNames.GreaterThanOperatorName => WellKnownMemberNames.LessThanOperatorName,
                WellKnownMemberNames.LessThanOrEqualOperatorName => WellKnownMemberNames.GreaterThanOrEqualOperatorName,
                WellKnownMemberNames.GreaterThanOrEqualOperatorName => WellKnownMemberNames.LessThanOrEqualOperatorName,
                _ => null,
            };
            return other == null ? null : method.ContainingType.GetMembers(other).OfType<IMethodSymbol>()
                .FirstOrDefault(one => one.Parameters.Select(p => p.Type).SequenceEqual(method.Parameters.Select(p => p.Type), SymbolEqualityComparer.Default));
        }

        // What the match itself asks of an input
        static bool IsAskedOfInput(IMethodSymbol method, string kind) =>
            kind == "input" && (method.Name == "Sample" || method.Name == "Sanitize" || method.Name == "Extrapolate"
                || method.Name == "Predict" && method.ReturnsVoid && method.Parameters.Length == 0); // Its old name, which purrc refuses with the new one

        // ...and what it asks of any type, though no line of the game's names it: how a view blends two ticks' values is purrc's to find
        static bool IsAskedByName(IMethodSymbol method, string kind) =>
            IsAskedOfInput(method, kind) || method.Name == "Interpolate" && !method.IsStatic && kind is "struct" or "component";

        // Asks for what `code` names of the structs in parts
        void ReachParts(SyntaxNode code)
        {
            if (!AnyInParts())
                return;
            foreach (var named in code.DescendantNodesAndSelf().OfType<ExpressionSyntax>())
            {
                var symbol = model.GetSymbolInfo(named).Symbol;
                if (symbol == null || InViewLambda(named, model))
                    continue;
                if (Definition(symbol) is ISymbol member && IsOnDemand(member))
                    Reach(member);
                // `Best(prices)`, of a `T Best<T>(List<T> all) where T : IComparable<T>`: Purr compares by `<`
                if (symbol is IMethodSymbol { IsGenericMethod: true } generic)
                    foreach (var less in generic.TypeParameters.Zip(generic.TypeArguments, (asks, given) => asks.ConstraintTypes.Length == 0 ? null : given.OriginalDefinition as INamedTypeSymbol)
                        .Where(given => given != null).SelectMany(given => given.GetMembers(WellKnownMemberNames.LessThanOperatorName)).Where(IsOnDemand))
                        Reach(less);
            }
        }

        bool? anyInParts;

        // Whether the game has such a struct: where it has none, no line is looked at
        bool AnyInParts() => anyInParts ??= basis != null ? basis.AnyInParts() : GameTrees().Any(tree => tree.All<StructDeclarationSyntax>().Any(part =>
            part.Modifiers.Any(SyntaxKind.PartialKeyword) && ModelOf(tree).GetDeclaredSymbol(part) is INamedTypeSymbol type && InParts(type)));

        // ---- Partial methods ----

        // One with its body in another place is two symbols, and what names it names the one with none, which would do nothing here
        static bool IsHalf(IMethodSymbol method) => method.OriginalDefinition.PartialImplementationPart != null;

        void HalfRefused(IMethodSymbol method) =>
            Report(method.Locations[0], "PCS0200", $"Simulated code can't use `{method.Name}`, which is a `partial` method. Write it in one place, without `partial`.");

        // Whether a struct is written without `method`: a partial one, but for what the match asks of it by its name
        bool IsPartial(MethodDeclarationSyntax method, string kind) =>
            method.Modifiers.Any(SyntaxKind.PartialKeyword) && !IsAskedByName((IMethodSymbol)ModelOf(method.SyntaxTree).GetDeclaredSymbol(method), kind);

        // One that has no body in any part
        static bool IsBodiless(IMethodSymbol method) =>
            !IsHalf(method) && method.DeclaringSyntaxReferences.Length == 1 && method.DeclaringSyntaxReferences[0].GetSyntax() is MethodDeclarationSyntax { Body: null, ExpressionBody: null } written
            && written.Modifiers.Any(SyntaxKind.PartialKeyword);

        HashSet<SyntaxNode> callsLeftOut;

        // The calls that C# leaves out, each with what it's handed and what it's called on: `Changed(Next());` of a method with
        // no body. The study reads nothing of them: for `Changed(GetComponent<Health>());` no Health is needed
        HashSet<SyntaxNode> CallsLeftOut()
        {
            if (callsLeftOut != null)
                return callsLeftOut;
            if (basis != null)
                return callsLeftOut = basis.CallsLeftOut();
            callsLeftOut = new HashSet<SyntaxNode>();
            foreach (var tree in GameTrees())
            {
                foreach (var written in tree.Declared<MethodDeclarationSyntax>())
                {
                    if (written.Body != null || !written.Modifiers.Any(SyntaxKind.PartialKeyword) || !(ModelOf(tree).GetDeclaredSymbol(written) is IMethodSymbol method) || !IsBodiless(method))
                        continue;
                    foreach (var use in UsesOf(method))
                    {
                        SyntaxNode call = use.Key.FirstAncestorOrSelf<InvocationExpressionSyntax>();
                        if (call == null || !Same(Definition(use.Value.GetSymbolInfo(call).Symbol), method))
                            continue;
                        while (call.Parent is ConditionalAccessExpressionSyntax)
                            call = call.Parent;
                        callsLeftOut.Add(call);
                    }
                }
            }
            return callsLeftOut;
        }

        bool IsLeftOut(ExpressionSyntax call) => CallsLeftOut().Contains(call);

        // The locals that only such a call reads, though other lines set them: `died` in `bool died = false; if (hp <= 0) died =
        // true; Killed(died);`. A line still has to read them, or purrc says that they're never used
        IEnumerable<IdentifierNameSyntax> OnlyReadBy(ExpressionSyntax call) =>
            call.Under<IdentifierNameSyntax>().Where(name => model.GetSymbolInfo(name).Symbol is ILocalSymbol { IsConst: false } local && (!NeverNamed(local) || IsTakenApart(local)) && !IsReadElsewhere(local))
                .GroupBy(name => name.Identifier.ValueText).Select(same => same.First());

        bool IsReadElsewhere(ILocalSymbol local) =>
            ScopeOf(local).Under<IdentifierNameSyntax>().Any(name => name.Identifier.ValueText == local.Name && Same(model.GetSymbolInfo(name).Symbol, local) && !InCallLeftOut(name) && !IsOnlySet(name));

        // `died = true;`, `info.amount = n;`, `at++;`
        static bool IsOnlySet(ExpressionSyntax place)
        {
            while (place.Parent is MemberAccessExpressionSyntax of && of.Expression == place)
                place = of;
            return place.Parent is AssignmentExpressionSyntax set && set.Left == place && set.Parent is ExpressionStatementSyntax
                || place.Parent is PostfixUnaryExpressionSyntax or PrefixUnaryExpressionSyntax { RawKind: (int)SyntaxKind.PreIncrementExpression or (int)SyntaxKind.PreDecrementExpression } && place.Parent.Parent is ExpressionStatementSyntax or ForStatementSyntax;
        }

        // `var (a, b) = Two();`, which gives each a line of its own, also one that nothing else names
        static bool IsTakenApart(ILocalSymbol local) =>
            local.DeclaringSyntaxReferences[0].GetSyntax() is SingleVariableDesignationSyntax { Parent: ParenthesizedVariableDesignationSyntax or DeclarationExpressionSyntax { Parent: ArgumentSyntax { Parent: TupleExpressionSyntax } } };

        // Whether a name is only there for such a call
        bool InCallLeftOut(SyntaxNode name) => CallsLeftOut().Count > 0 && name.Ancestors().Any(CallsLeftOut().Contains);
    }
}
