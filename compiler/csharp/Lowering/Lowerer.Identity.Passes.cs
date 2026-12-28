// The frame's view passes: a [View, Native] runs in the simulation's frame, a plain
// [View] in Unity's after it, and `[After]`/`[Before]` between the two kinds alternate them within the frame. Each view
// gets a level from the order its `[After]`s and `[Before]`s say, the lowest that holds them: a native view an even one
// (0: the frame's own; 2n: the native pass n, `[Embed(n)]`, which Unity's runner asks for), a plain view an odd one
// (2n + 1: the plain pass n, the facts' `pass`). One kind after the other is a level on; the same kind may share one.
// A plain view's place among those of its pass is the plain views it comes after (the facts' `after`).

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        Dictionary<IMethodSymbol, int> viewLevels;
        Dictionary<IMethodSymbol, List<IMethodSymbol>> viewsBefore; // Each view's: the views it comes after
        int nativePasses;

        // A method the passes order: a [View] (not an [On<T>]) of a simulated class, or a static one
        bool IsOrderedView(IMethodSymbol m) =>
            m.MethodKind == MethodKind.Ordinary && Has(m, "View") && !Has(m, "On") && (m.IsStatic || IsIdentity(m.ContainingType));

        static bool IsNativeView(IMethodSymbol m) => Has(m, "Native");

        // The view's level: 0 for a native view and 1 for a plain one that nothing orders
        int ViewLevel(IMethodSymbol m)
        {
            ViewPasses();
            return viewLevels.TryGetValue(m.OriginalDefinition, out var level) ? level : IsNativeView(m) ? 0 : 1;
        }

        // A native view's pass: 0 for the frame's own
        int NativePass(IMethodSymbol m) => ViewLevel(m) / 2;

        // A plain view's pass, and the plain views it comes after
        int PlainPass(IMethodSymbol m) => (ViewLevel(m) - 1) / 2;

        IEnumerable<IMethodSymbol> PlainAfter(IMethodSymbol m)
        {
            ViewPasses();
            return viewsBefore.TryGetValue(m.OriginalDefinition, out var before) ? before.Where(b => !IsNativeView(b)) : Enumerable.Empty<IMethodSymbol>();
        }

        // The views an `[After]` or `[Before]` of view `m` names: `nameof(Show)` (or its text) of the class's own, or
        // another class's through nameof; `<T>` (or typeof(T)) every view of `T`'s. None for what names no view.
        // With each, its overrides, which run in its place.
        List<IMethodSymbol> OrderedViews(IMethodSymbol m, AttributeData a, IReadOnlyCollection<IMethodSymbol> views)
        {
            var named = NamedViews(m, a, views);
            if (Inherits)
                named.AddRange(views.Where(v => v.IsOverride && !named.Contains(v, SymbolEqualityComparer.Default)
                    && named.Any(n => Overridable(n) && Same(Slot(n), Slot(v)) && IsUnder(v.ContainingType, n.ContainingType))).ToList());
            return named;
        }

        List<IMethodSymbol> NamedViews(IMethodSymbol m, AttributeData a, IReadOnlyCollection<IMethodSymbol> views)
        {
            var named = new List<IMethodSymbol>();
            INamedTypeSymbol of = a.AttributeClass.Arity == 1 ? a.AttributeClass.TypeArguments[0] as INamedTypeSymbol
                : a.ConstructorArguments.Length == 1 && a.ConstructorArguments[0].Kind == TypedConstantKind.Type ? a.ConstructorArguments[0].Value as INamedTypeSymbol : null;
            if (of != null)
            {
                named.AddRange(views.Where(v => Same(v.ContainingType, of)));
                return named;
            }
            if (a.ConstructorArguments.Length != 1 || !(a.ConstructorArguments[0].Value is string name))
                return named;
            var written = (a.ApplicationSyntaxReference?.GetSyntax() as AttributeSyntax)?.ArgumentList?.Arguments.FirstOrDefault()?.Expression;
            if (written is InvocationExpressionSyntax nameOf && nameOf.ArgumentList.Arguments.Count == 1)
            {
                var info = ModelOf(written).GetSymbolInfo(nameOf.ArgumentList.Arguments[0].Expression);
                var symbols = info.Symbol != null ? new[] { info.Symbol } : info.CandidateSymbols.ToArray();
                foreach (var s in symbols.OfType<IMethodSymbol>())
                    if (views.Contains(s.OriginalDefinition, SymbolEqualityComparer.Default))
                        named.Add(s.OriginalDefinition);
                if (named.Count > 0)
                    return named;
            }
            for (var type = m.ContainingType; type != null && named.Count == 0; type = type.BaseType)
                named.AddRange(views.Where(v => Same(v.ContainingType, type.OriginalDefinition) && v.Name == name));
            return named;
        }

        void ViewPasses()
        {
            if (viewLevels != null)
                return;
            viewLevels = new Dictionary<IMethodSymbol, int>(SymbolEqualityComparer.Default);
            viewsBefore = new Dictionary<IMethodSymbol, List<IMethodSymbol>>(SymbolEqualityComparer.Default);
            var views = new List<IMethodSymbol>();
            var syntaxOf = new Dictionary<IMethodSymbol, MethodDeclarationSyntax>(SymbolEqualityComparer.Default);
            foreach (var tree in GameTrees())
            {
                var model = ModelOf(tree);
                foreach (var declared in tree.Declared<MethodDeclarationSyntax>())
                {
                    if (model.GetDeclaredSymbol(declared) is IMethodSymbol m && IsOrderedView(m) && !syntaxOf.ContainsKey(m))
                    {
                        views.Add(m);
                        syntaxOf[m] = declared;
                    }
                }
            }
            foreach (var v in views)
                viewsBefore[v] = new List<IMethodSymbol>();
            foreach (var v in views)
            {
                foreach (var dir in new[] { "After", "Before" })
                {
                    foreach (var a in Attributes(v, dir))
                    {
                        foreach (var t in OrderedViews(v, a, views))
                        {
                            if (Same(t, v))
                                continue;
                            var (first, then) = dir == "After" ? (t, v) : (v, t);
                            if (!viewsBefore[then].Contains(first, SymbolEqualityComparer.Default))
                                viewsBefore[then].Add(first);
                        }
                    }
                }
            }
            // Each view's level once those it comes after have theirs: the least of its kind at or past what each says
            var state = new Dictionary<IMethodSymbol, int>(SymbolEqualityComparer.Default); // 1: being worked out, 2: done
            var cycle = new List<IMethodSymbol>();
            int Level(IMethodSymbol v)
            {
                if (state.TryGetValue(v, out var s))
                {
                    if (s == 1 && cycle.Count == 0)
                        cycle.Add(v);
                    return viewLevels.TryGetValue(v, out var had) ? had : IsNativeView(v) ? 0 : 1;
                }
                state[v] = 1;
                int level = IsNativeView(v) ? 0 : 1;
                foreach (var first in viewsBefore[v])
                {
                    int need = Level(first) + (IsNativeView(first) == IsNativeView(v) ? 0 : 1);
                    if (need > level)
                        level = need;
                }
                if ((level % 2 == 0) != IsNativeView(v))
                    level++;
                viewLevels[v] = level;
                state[v] = 2;
                return level;
            }
            foreach (var v in views)
                Level(v);
            if (cycle.Count > 0)
            {
                var v = cycle[0];
                Report(syntaxOf[v].Identifier, "PCS0519", $"`{v.Name}` comes after itself through the views' [After] and [Before]. Remove one of them to break the loop.");
            }
            nativePasses = views.Where(IsNativeView).Select(v => viewLevels[v] / 2).DefaultIfEmpty(0).Max();
        }

        // A plain view's pass and the plain views it comes after, for `<assembly>.identities.json`: `, "pass": 1` where it
        // isn't the first, `, "after": ["Boid.Show"]` (each by its class as metadata names it) where it follows any
        string PassFacts(IMethodSymbol m)
        {
            int pass = PlainPass(m);
            var after = PlainAfter(m).Select(b => Json(MetadataName(b.ContainingType) + "." + b.Name)).Distinct().ToList();
            return (pass > 0 ? ", \"pass\": " + pass.ToString(System.Globalization.CultureInfo.InvariantCulture) : "")
                + (after.Count > 0 ? ", \"after\": [" + string.Join(", ", after) + "]" : "");
        }

        // How many native passes the game has past the frame's own, which Unity's runner asks for after the plain
        // passes before them: none said where it has none
        string NativePassesKey()
        {
            ViewPasses();
            return nativePasses > 0 ? ",\n  \"nativePasses\": " + nativePasses.ToString(System.Globalization.CultureInfo.InvariantCulture) : "";
        }

        // A view's [After]/[Before] of other views, as Purr has it: the native views it names, by their Purr names
        // (`After(Boid_Smooth)`), as the simulation orders native views among themselves; "" where it names plain ones
        // alone, which the passes order (above). Null for an attribute that names no view, or of what isn't a view.
        string ViewOrder(IMethodSymbol m, AttributeData a)
        {
            if (!(a.AttributeClass.Name == "AfterAttribute" || a.AttributeClass.Name == "BeforeAttribute") || !IsOrderedView(m))
                return null;
            ViewPasses();
            var named = OrderedViews(m, a, viewsBefore.Keys.ToList());
            if (named.Count == 0)
                return null;
            string here = SpaceOf(m);
            var native = named.Where(IsNativeView).Select(t =>
            {
                string space = SpaceOf(t);
                return (space.Length == 0 || space == here ? "" : space + ".") + PurrName(t);
            }).Distinct().ToList();
            return native.Count == 0 ? "" : a.AttributeClass.Name.Substring(0, a.AttributeClass.Name.Length - 9) + "(" + string.Join(", ", native) + ")";
        }
    }
}
