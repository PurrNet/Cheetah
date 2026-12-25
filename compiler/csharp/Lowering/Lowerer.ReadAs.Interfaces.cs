// A parameter or a local typed as what a list is to C#, read as the list it is given:
//
//     int Total(IReadOnlyList<int> xs) { ... }    Total(scores);        int Total(List<int> xs) { ... }
//
// The simulation has no interface of a collection, and needs none where every caller hands the method one kind: the
// parameter is that. Where one hands a list and another an array it is refused as written.
//

using System;
using System.Collections.Generic;
using System.Linq;
using System.Threading;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        static bool NamesCollection(TypeSyntax type) =>
            ((type as QualifiedNameSyntax)?.Right ?? type) is GenericNameSyntax { Identifier: { ValueText: "IEnumerable" or "ICollection" or "IList" or "IReadOnlyCollection" or "IReadOnlyList" or "ISet" or "IReadOnlySet" or "IDictionary" or "IReadOnlyDictionary" } };

        static bool IsKeptCollection(ITypeSymbol type) =>
            type is IArrayTypeSymbol { Rank: 1 } || IsCollection(type, "List") || IsCollection(type, "HashSet") || IsCollection(type, "Dictionary");

        static SentMessages InterfacesAsLists(Reading reading)
        {
            var (compilation, cancel) = (reading.Compilation, reading.Cancel);
            static bool candidate(SyntaxNode n) =>
                n is ParameterSyntax { Type: not null, Default: null, Parent: ParameterListSyntax { Parent: MethodDeclarationSyntax _ } } p && NamesCollection(p.Type)
                || n is VariableDeclarationSyntax { Parent: LocalDeclarationStatementSyntax } v && NamesCollection(v.Type);
            var planner = reading.Planner();
            var rewrites = new Dictionary<SyntaxTree, List<Rewrite>>();
            var parameters = new Dictionary<ISymbol, GivenCollection>(SymbolEqualityComparer.Default);
            foreach (var tree in compilation.SyntaxTrees)
            {
                if (IsShownTree(tree))
                    continue;
                var m = planner.ModelOf(tree);
                foreach (var node in tree.AllOf<ParameterSyntax, VariableDeclarationSyntax>().Where(candidate).Where(n => planner.SimulationMay(n)))
                {
                    if (node is ParameterSyntax parameter)
                    {
                        if (m.GetDeclaredSymbol(parameter) is IParameterSymbol { RefKind: RefKind.None, IsParams: false, ContainingSymbol: IMethodSymbol method } p && IsOnlyOne(method))
                            parameters[p] = new GivenCollection { At = parameter };
                        continue;
                    }
                    // `IReadOnlyList<int> hits = unit.hits;`
                    var declares = (VariableDeclarationSyntax)node;
                    if (declares.Variables.Count == 1 && declares.Variables[0].Initializer?.Value is ExpressionSyntax value && m.GetTypeInfo(value).Type is ITypeSymbol own && Holds(m.GetTypeInfo(declares.Type).Type, own)
                        && UsedAs(declares.Variables[0].Identifier.ValueText, m.GetDeclaredSymbol(declares.Variables[0]), declares.FirstAncestorOrSelf<MemberDeclarationSyntax>(), own, m) is List<Rewrite> uses)
                    {
                        Add(rewrites, tree, new Rewrite(declares.Type.Span, own.ToMinimalDisplayString((SemanticModel)m, declares.SpanStart)));
                        foreach (var use in uses)
                            Add(rewrites, tree, use);
                    }
                }
            }
            if (parameters.Count > 0)
                planner.CollectionsGiven(parameters, rewrites);
            return Rewritten(compilation, rewrites, cancel);
        }

        sealed class GivenCollection
        {
            public ParameterSyntax At;
            public ITypeSymbol Type;        // What it is handed
            public bool Many;               // ...of more than one kind, or one that can't be said
            public readonly List<ISymbol> From = new List<ISymbol>();   // Parameters of the same handed on
        }

        // A method no other stands for: what it takes can be said again.
        static bool IsOnlyOne(IMethodSymbol method) =>
            method.MethodKind == MethodKind.Ordinary && !method.IsGenericMethod && !method.IsVirtual && !method.IsOverride && !method.IsAbstract && method.DeclaringSyntaxReferences.Length == 1 && method.PartialDefinitionPart == null
            && method.ContainingType.GetMembers(method.Name).Length == 1 && !method.ContainingType.IsGenericType
            && !method.ContainingType.AllInterfaces.Any(i => i.GetMembers(method.Name).Any(m => Same(method.ContainingType.FindImplementationForInterfaceMember(m), method)));

        // Whether what is given holds just what is asked for: `List<int>` for `IEnumerable<int>`, no `List<Dog>` for `IEnumerable<Animal>`.
        static bool Holds(ITypeSymbol asked, ITypeSymbol given) =>
            asked is INamedTypeSymbol face && IsKeptCollection(given)
            && (given is IArrayTypeSymbol array ? face.TypeArguments.Length == 1 && Same(face.TypeArguments[0], array.ElementType)
                : given is INamedTypeSymbol kept && kept.TypeArguments.Length == face.TypeArguments.Length && kept.TypeArguments.Zip(face.TypeArguments, Same).All(same => same));

        void CollectionsGiven(Dictionary<ISymbol, GivenCollection> parameters, Dictionary<SyntaxTree, List<Rewrite>> rewrites)
        {
            void give(IParameterSymbol to, ExpressionSyntax value, CachedModel m)
            {
                if (to == null || !parameters.TryGetValue(to.OriginalDefinition, out var of))
                    return;
                if (Strip(value) is IdentifierNameSyntax id && m.GetSymbolInfo(id).Symbol is IParameterSymbol from && parameters.ContainsKey(from))
                    of.From.Add(from);
                else if (m.GetTypeInfo(value).Type is ITypeSymbol type && Holds(to.Type, type) && (of.Type == null || Same(of.Type, type)))
                    of.Type = type;
                else
                    of.Many = true;
            }
            var names = new HashSet<string>(parameters.Keys.Select(p => p.ContainingSymbol.Name));
            foreach (var tree in GameTrees(names))
            {
                var m = ModelOf(tree);
                foreach (var name in tree.All<SimpleNameSyntax>().Where(n => names.Contains(n.Identifier.ValueText)))
                {
                    if (!(m.GetSymbolInfo(name).Symbol is IMethodSymbol method) || !parameters.Keys.Any(p => Same(p.ContainingSymbol, (method.ReducedFrom ?? method).OriginalDefinition)) || !SimulationMay(name))
                        continue;
                    var original = (method.ReducedFrom ?? method).OriginalDefinition;
                    var called = name.Parent is MemberAccessExpressionSyntax on && on.Name == name ? on : (ExpressionSyntax)name;
                    if (!(called.Parent is InvocationExpressionSyntax call) || call.Expression != called)
                    {
                        // (Handed on as a value: it takes what it says)
                        foreach (var p in original.Parameters)
                            if (parameters.TryGetValue(p, out var of))
                                of.Many = true;
                        continue;
                    }
                    if (method.ReducedFrom != null)
                        give(original.Parameters[0], ((MemberAccessExpressionSyntax)called).Expression, m);
                    foreach (var argument in call.ArgumentList.Arguments)
                        if (ParameterOf(argument, method) is IParameterSymbol p)
                            give(original.Parameters.First(q => q.Name == p.Name), argument.Expression, m);
                }
            }
            for (bool more = true; more;)
            {
                more = false;
                foreach (var of in parameters.Values)
                    foreach (var from in of.From.Select(p => parameters[p]))
                    {
                        if (!of.Many && (from.Many || from.Type != null && of.Type != null && !Same(of.Type, from.Type)))
                            of.Many = more = true;
                        else if (of.Type == null && from.Type != null)
                        {
                            of.Type = from.Type;
                            more = true;
                        }
                    }
            }
            // (One a method hands on to another is one kind with it, or neither is said again)
            var written = new Dictionary<ISymbol, List<Rewrite>>(SymbolEqualityComparer.Default);
            foreach (var pair in parameters)
                if (!pair.Value.Many && pair.Value.Type != null
                    && UsedAs(pair.Key.Name, pair.Key, (MemberDeclarationSyntax)pair.Value.At.Parent.Parent, pair.Value.Type, ModelOf(pair.Value.At.SyntaxTree)) is List<Rewrite> uses)
                    written[pair.Key] = uses;
            for (bool more = true; more;)
            {
                more = false;
                foreach (var pair in parameters)
                    if (written.ContainsKey(pair.Key) && pair.Value.From.Any(from => !written.ContainsKey(from)))
                        more = written.Remove(pair.Key);
            }
            foreach (var pair in written)
            {
                var at = parameters[pair.Key].At;
                Add(rewrites, at.SyntaxTree, new Rewrite(at.Type.Span).Write(parameters[pair.Key].Type.ToMinimalDisplayString((SemanticModel)ModelOf(at.SyntaxTree), at.SpanStart), at.Type.Span));
                foreach (var use in pair.Value)
                    Add(rewrites, at.SyntaxTree, use);
            }
        }

        // What is written again where a name has the collection's own type: an array's `Count` is its `Length`. Null for
        // one given another value, or asked for what only the interface has.
        static List<Rewrite> UsedAs(string name, ISymbol symbol, MemberDeclarationSyntax member, ITypeSymbol type, CachedModel m)
        {
            var uses = new List<Rewrite>();
            foreach (var id in member.Under<IdentifierNameSyntax>().Where(n => n.Identifier.ValueText == name && Same(m.GetSymbolInfo(n).Symbol, symbol)))
            {
                if (id.Parent is AssignmentExpressionSyntax set && set.Left == id || id.Parent is ArgumentSyntax { RefKindKeyword: { RawKind: not 0 } })
                    return null;
                if (!(id.Parent is MemberAccessExpressionSyntax on) || on.Expression != id || !(m.GetSymbolInfo(on).Symbol is ISymbol asked) || asked is IMethodSymbol { ReducedFrom: not null })
                    continue;
                if (type is IArrayTypeSymbol)
                {
                    if (asked.Name != "Count" || !(asked is IPropertySymbol))
                        return null;
                    uses.Add(new Rewrite(on.Name.Span).Write("Length", on.Name.Span));
                }
                else if (type.GetMembers(asked.Name).All(own => own.DeclaredAccessibility != Accessibility.Public))
                    return null;
            }
            return uses;
        }
    }
}
