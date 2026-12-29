// Arguments named in a call of the library's (Unity's, Godot's, .NET's, PurrNet's own), read as the call with each in
// its parameter's place:
//
//     Mathf.Lerp(t: 0.5f, a: from, b: to)     Mathf.Lerp(from, to, 0.5f)
//     new Vector3(y: 1, x: 2, z: 3)           new Vector3(2, 1, 3)
//
// What lowers such a call takes its arguments by place, so this is the one that reads their names. C# works arguments out
// in the order they are written: where another order could give another result the call is left with its names, and
// refused (NamedRefused). The game's own methods keep theirs, which Purr has too, and works out in that order.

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
        static SentMessages NamedAsPlaced(Reading reading)
        {
            Dictionary<SyntaxTree, List<Rewrite>> rewrites = null;
            Lowerer planner = null;
            foreach (var tree in reading.Compilation.SyntaxTrees.Where(tree => !IsShownTree(tree)))
                foreach (var list in tree.AllOf<ArgumentListSyntax, BracketedArgumentListSyntax>().Cast<BaseArgumentListSyntax>().OrderByDescending(list => list.SpanStart)) // A call before the one it's an argument of
                {
                    if (!list.Arguments.Any(a => a.NameColon != null) || !reading.MayRun(list))
                        continue;
                    planner ??= reading.Planner();
                    planner.model = planner.ModelOf(tree);
                    var inner = rewrites != null && rewrites.TryGetValue(tree, out var done) ? done.Where(r => list.Span.Contains(r.At)).ToList() : new List<Rewrite>();
                    if (!(planner.PlacedArguments(list, inner) is Rewrite placed))
                        continue;
                    if (inner.Count > 0)
                        rewrites[tree].RemoveAll(inner.Contains);
                    Add(rewrites ??= new Dictionary<SyntaxTree, List<Rewrite>>(), tree, placed);
                }
            return rewrites == null ? null : Rewritten(reading.Compilation, rewrites, reading.Cancel);
        }

        // The arguments in their parameters' places, with `inner` (the calls in them so written) made; null where they stay
        // as they are.
        Rewrite PlacedArguments(BaseArgumentListSyntax list, List<Rewrite> inner)
        {
            var parameters = model.GetSymbolInfo(list.Parent).Symbol switch
            {
                IMethodSymbol method when IsLibrary(method) => method.Parameters,
                IPropertySymbol { IsIndexer: true } indexer when IsLibrary(indexer) => indexer.Parameters,
                _ => default,
            };
            if (parameters.IsDefaultOrEmpty)
                return null;
            var given = list.Arguments;
            var places = given.Select((a, i) => a.NameColon == null ? i : parameters.ToList().FindIndex(p => p.Name == a.NameColon.Name.Identifier.ValueText)).ToList();
            // (a `params` named is the array itself, and one not named takes what is left)
            if (places.Any(at => at < 0) || places.Distinct().Count() < places.Count || given.Count > parameters.Length)
                return null;
            bool inOrder = places.Zip(places.Skip(1), (one, next) => one < next).All(so => so);
            if (!inOrder && !AnyOrder(given, places))
                return null;
            // PurrNet's own are Purr's functions, which have the names
            if (inOrder && model.GetSymbolInfo(list.Parent).Symbol is IMethodSymbol own && IsPurrApi(own))
                return null;
            var placed = new Rewrite(list.Arguments.Span);
            for (int at = 0; at <= places.Max(); at++)
            {
                if (at > 0)
                    placed.Write(", ");
                int from = places.IndexOf(at);
                if (from >= 0)
                {
                    var argument = given[from];
                    CopyWith(placed, Microsoft.CodeAnalysis.Text.TextSpan.FromBounds(argument.NameColon == null ? argument.SpanStart : argument.NameColon.Span.End, argument.Span.End), inner);
                    continue;
                }
                if (!(Omitted(parameters[at]) is string left))
                    return null;
                placed.Write(left);
            }
            return placed;
        }

        // What a parameter that is left out is given, as C#; null for one that can't be written.
        static string Omitted(IParameterSymbol parameter)
        {
            if (!parameter.HasExplicitDefaultValue)
                return null;
            string type = parameter.Type.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat);
            if (!(parameter.ExplicitDefaultValue is object value))
                return parameter.Type.IsReferenceType || parameter.Type.OriginalDefinition.SpecialType == SpecialType.System_Nullable_T ? "null" : "default(" + type + ")";
            if (value is float endless && float.IsInfinity(endless))
                return endless > 0 ? "float.PositiveInfinity" : "float.NegativeInfinity";
            return parameter.Type.TypeKind == TypeKind.Enum ? "(" + type + ")(" + value + ")" : SymbolDisplay.FormatPrimitive(value, quoteStrings: true, useHexadecimalNumbers: false) + (value is float ? "f" : "");
        }

        // A library's, whose calls are lowered by what they are. (A game's own in another assembly keeps its names.)
        static bool IsLibrary(ISymbol symbol)
        {
            var space = symbol?.ContainingNamespace;
            while (space?.ContainingNamespace is { IsGlobalNamespace: false } outer)
                space = outer;
            return symbol != null && symbol.DeclaringSyntaxReferences.Length == 0 && !IsGenerated(symbol) && (space?.Name is "System" or "UnityEngine" or "Unity" or "Godot" || IsPurrApi(symbol));
        }

        // Whether arguments worked out in their parameters' order give what they do in the order written: those that
        // move past another only read what no argument changes.
        bool AnyOrder(SeparatedSyntaxList<ArgumentSyntax> given, List<int> places)
        {
            var written = new HashSet<ISymbol>(given.SelectMany(a => Writes(a)).Select(target => model.GetSymbolInfo(Root(target)).Symbol).Where(s => s != null), SymbolEqualityComparer.Default);
            bool runs = given.Any(a => !Calm(a.Expression));
            bool Steady(ArgumentSyntax a) => Calm(a.Expression) && (!runs || a.Expression.DescendantNodesAndSelf().OfType<SimpleNameSyntax>().All(name =>
                model.GetSymbolInfo(name).Symbol is ISymbol read && !written.Contains(read)
                && (read is ILocalSymbol || read is IParameterSymbol || read is ITypeSymbol || read is INamespaceSymbol || read is IFieldSymbol { IsConst: true } || read is IFieldSymbol { IsStatic: true, IsReadOnly: true }
                    || read is IFieldSymbol { ContainingType: { TypeKind: TypeKind.Struct } } && name.Parent is MemberAccessExpressionSyntax of && of.Name == name)));
            // (those that do something keep the order they have)
            var kept = Enumerable.Range(0, given.Count).Where(i => !Steady(given[i])).Select(i => places[i]).ToList();
            return kept.Zip(kept.Skip(1), (one, next) => one < next).All(so => so);
        }

        // The calls of the library's in a body whose arguments still have their names: they can't be put in order.
        void NamedRefused(SyntaxNode body)
        {
            foreach (var list in body.Under<ArgumentListSyntax>())
                if (list.Arguments.FirstOrDefault(a => a.NameColon != null) is ArgumentSyntax named && model.GetSymbolInfo(list.Parent).Symbol is IMethodSymbol method
                    && IsLibrary(method) && !IsPurrApi(method))
                    NamedRefused(named, list, method);
        }

        void NamedRefused(ArgumentSyntax named, BaseArgumentListSyntax arguments, IMethodSymbol method)
        {
            string name = method.MethodKind == MethodKind.Constructor ? "new " + method.ContainingType.Name : method.ContainingType.Name + "." + method.Name;
            string order = string.Join(", ", method.Parameters.Take(Math.Max(arguments.Arguments.Count, 1)).Select(p => p.Name));
            var works = arguments.Arguments.FirstOrDefault(a => !Calm(a.Expression)) ?? named;
            RefuseAt(named, "PCS0200", $"`{name}`'s named arguments are out of order, and `{works.Expression}` must run in the order written. Store it in a local on the line before, then call `{name}({order})`.");
        }
    }
}
