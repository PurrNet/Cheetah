// What a struct or a data class of the game's says of itself. C# calls its own `ToString` wherever a value of it becomes
// text: `$"costs {price}"`, `"costs " + price`, `string.Format`, `string.Join`, a StringBuilder, a log. Purr has a text of
// its own for every value (`Price { coins = 5 }`), so the call is written: `$"costs {price.ToString()}"`. The method is
// written into its type once the simulation's text asks for it. One that only plain C# asks isn't, as it may use what the
// simulation hasn't. Where the simulation asks for such a one, or for an event's, which has no methods in Purr, the text
// is Purr's own, and a warning says so (PCS0946).

using System.Collections.Generic;
using System.Linq;
using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;
using Microsoft.CodeAnalysis.Text;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        static bool IsOwnToString(MethodDeclarationSyntax method) =>
            method.Identifier.ValueText == "ToString" && method.ParameterList.Parameters.Count == 0 && method.Modifiers.Any(SyntaxKind.OverrideKeyword);

        // Whether the game has any, asked before a line is bound for it
        bool AnySaysItself => anySaysItself ??= GameTrees("ToString").Any(tree => tree.Declared<MethodDeclarationSyntax>().Any(method =>
            IsOwnToString(method) && ModelOf(tree).GetDeclaredSymbol(method) is IMethodSymbol says && ItsToString(says.ContainingType) != null));
        bool? anySaysItself;

        // The `ToString` of a type of the game's that says itself. Null for any other. (Of classes under one another the
        // value's kind would pick one: none of those is written)
        static IMethodSymbol ItsToString(ITypeSymbol type) =>
            type is INamedTypeSymbol named && named.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(named) && !IsPurrApi(named) && !IsApiSpace(named.ContainingNamespace)
                && (named.TypeKind == TypeKind.Struct || IsDataClass(named) && FamilyOf(named) == null)
                ? named.OriginalDefinition.GetMembers("ToString").OfType<IMethodSymbol>().FirstOrDefault(m => m.IsOverride && m.Parameters.Length == 0 && m.DeclaringSyntaxReferences.Length > 0) : null;

        // ...where the simulation can run it. `written` is the code that asks for its text, as that is written
        IMethodSymbol OwnToString(ITypeSymbol type, SyntaxNode written = null) => Sayable(ItsToString(type), written);

        IMethodSymbol Sayable(IMethodSymbol says, SyntaxNode written = null)
        {
            if (says != null && written != null)
                textsAsked.Add((says, written));
            return says != null && !unsaid.ContainsKey(says) && Kind(says.ContainingType) is "struct" or "component" or "singleton" ? says : null;
        }

        // The `ToString` C# calls on `e`, a value written where text goes: its own, that of the value a `Price?` has, or
        // that of each value of a list a `string.Join` takes. Null where it calls none of the game's, and for
        // `price.ToString()`, which names it
        IMethodSymbol SaidBy(ExpressionSyntax e, CachedModel m, bool written = false)
        {
            if (!AnySaysItself || Strip(e) != e)
                return null;
            var whole = e;
            while (whole.Parent is ExpressionSyntax held && Strip(held) == e)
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
            var says = ItsToString(maybe ?? (joined ? ElementOf(type) : type));
            if (says == null || sum && !(m.GetSymbolInfo(whole.Parent).Symbol is IMethodSymbol { MethodKind: MethodKind.BuiltinOperator, ReturnType: { SpecialType: SpecialType.System_String } }))
                return null;
            return call == null || joined || MakesText(maker) && m.GetTypeInfo(whole).ConvertedType?.SpecialType == SpecialType.System_Object ? Sayable(says, written ? e : null) : null;
        }

        // Whether what a call takes as any object is there to be written: `string.Format`, `sb.Append`, `Debug.Log`, `GD.Print`
        static bool MakesText(IMethodSymbol method) =>
            method != null && (IsText(method.ContainingType) ? method.Name is "Format" or "Concat" or "Join" : IsBuilder(method.ContainingType)
                || IsUnity(method.ContainingType) && (method.ContainingType.Name == "Debug" || method.Name == "print") || IsGodot(method.ContainingType) && method.ContainingType.Name == "GD");

        // `.ToString()` after a value that becomes text, `text` being the value
        string AsText(ExpressionSyntax e, string text) =>
            SaidBy(e, model, written: true) is IMethodSymbol says && Same(says.ContainingType, model.GetTypeInfo(e).Type?.OriginalDefinition) ? (Loosest(text) == Binds.Primary ? text : "(" + text + ")") + ItsText(says, e) : text;

        string ItsText(IMethodSymbol says, SyntaxNode at)
        {
            if (says == null)
                return "";
            Reach(says);
            return ".ToString(" + string.Join(", ", SaidWith(says, at)) + ")";
        }

        // What a call of one passes for what it needs. The next lowering goes without it where the code here hasn't that
        List<string> SaidWith(IMethodSymbol says, SyntaxNode at)
        {
            int before = diagnostics.Count;
            var needs = FactsOf(says);
            var given = MemberArguments(needs, at);
            if (diagnostics.Skip(before).FirstOrDefault(d => !d.IsHint) is LoweringDiagnostic error)
                cantSay[says] = error;
            else if (localCode && code != null && !Has(code.Method, "View") && needs != null && needs.World != Access.None)
                cantSay[says] = new LoweringDiagnostic(at.GetLocation(), "PCS0946", "A `[Local]` method can't read another object of the match.");
            return given;
        }

        // The same for each that a method makes text with, itself or through what it calls: where `error` says that the code
        // here can't call the method, the next lowering's may need nothing
        void CantSayBelow(Facts callee, LoweringDiagnostic error, HashSet<ISymbol> seen)
        {
            if (callee == null || !callee.Hidden || !seen.Add(callee.Method))
                return;
            if (Same(ItsToString(callee.Method.ContainingType), callee.Method))
                cantSay[callee.Method] = error;
            foreach (var site in callee.Calls)
                CantSayBelow(facts.TryGetValue(site.Callee.OriginalDefinition, out var below) ? below : null, error, seen);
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

        // ---- One the simulation can't run ----

        // Those this lowering goes without, each with what the one before it said of their code (Lower)
        Dictionary<ISymbol, LoweringDiagnostic> unsaid = new Dictionary<ISymbol, LoweringDiagnostic>(SymbolEqualityComparer.Default);

        // ...and those the next goes without: where text asked for one, the code hadn't what it needs, and this is said there
        readonly Dictionary<ISymbol, LoweringDiagnostic> cantSay = new Dictionary<ISymbol, LoweringDiagnostic>(SymbolEqualityComparer.Default);

        // Each `ToString` that text asked for, and where
        readonly List<(IMethodSymbol Says, SyntaxNode At)> textsAsked = new List<(IMethodSymbol, SyntaxNode)>();

        // Whether the simulation can't run a `ToString` that text asked for: the game builds without
        bool AnyUnsaid()
        {
            if (!AnySaysItself)
                return false;
            int before = unsaid.Count;
            var asked = queued.OfType<IMethodSymbol>().Where(method => Same(ItsToString(method.ContainingType), method)).ToList();
            foreach (var says in asked)
                if (cantSay.TryGetValue(says, out var error))
                    unsaid[says] = error;
            // (after those: what is said where one of them is asked for is no fault of another that names the same code)
            if (unsaid.Count == before)
                foreach (var says in asked)
                    if (ErrorIn(says, new HashSet<ISymbol>(SymbolEqualityComparer.Default)) is LoweringDiagnostic error)
                        unsaid[says] = error;
            return unsaid.Count > before;
        }

        // What stops code from being the simulation's: in it, or in what it names. (Another's `ToString` is asked for by itself)
        LoweringDiagnostic ErrorIn(ISymbol code, HashSet<ISymbol> seen)
        {
            foreach (var syntax in code.DeclaringSyntaxReferences.Select(r => r.GetSyntax()))
            {
                var apart = code is INamedTypeSymbol ? syntax.Under<MethodDeclarationSyntax>().Where(IsOwnToString).Select(method => method.Span).ToList() : new List<TextSpan>();
                bool its(TextSpan at) => syntax.Span.Contains(at) && !apart.Any(method => method.Contains(at));
                if (diagnostics.FirstOrDefault(d => !d.IsHint && d.Location.SourceTree == syntax.SyntaxTree && its(d.Location.SourceSpan)) is LoweringDiagnostic error)
                    return error;
                var m = ModelOf(syntax.SyntaxTree);
                foreach (var name in syntax.Under<SimpleNameSyntax>().Where(name => its(name.Span) && !InNameOf(name)))
                {
                    // (a type before a dot is there for a static of its own, which comes after it)
                    if (!(Definition(m.GetSymbolInfo(name).Symbol) is ISymbol named) || IsPurrApi(named) || named is INamedTypeSymbol && name.Parent is MemberAccessExpressionSyntax)
                        continue;
                    if (apart.Count == 0 && OnlyPurrRefuses(named, name, m) is string why)
                        return new LoweringDiagnostic(name.GetLocation(), "PCS0946", why);
                    // (a struct is written whole, whatever is asked of it)
                    bool follow = named is IMethodSymbol method && !Same(ItsToString(method.ContainingType), method) || named is IPropertySymbol || named is IFieldSymbol { IsStatic: true }
                        || named is INamedTypeSymbol type && (type.TypeKind == TypeKind.Struct || IsDataClass(type));
                    if (follow && seen.Add(named) && ErrorIn(named, seen) is LoweringDiagnostic below)
                        return below;
                }
            }
            return null;
        }

        // What is lowered as it is, and refused once it's Purr: `named`, where code names it
        string OnlyPurrRefuses(ISymbol named, SimpleNameSyntax at, CachedModel m)
        {
            if (IsLocalMember(named))
                return $"`{named.Name}` is `[Local]`, so simulated code can't read it.";
            if (!(named is IFieldSymbol { IsStatic: true, IsConst: false } shared))
                return null;
            if (IsBuilder(shared.Type))
                return $"All code shares the one `StringBuilder` in `{shared.Name}`, which simulated code can't change. Make one where you use it.";
            if (shared.Type.TypeKind == TypeKind.Delegate)
                return $"Simulated code can't keep a method in a static field, as `{shared.Name}` does. Call the method itself.";
            if (!shared.IsReadOnly || IsStaticCandidate(shared))
                return null;
            return !ConstantHolds(shared.Type) ? $"Simulated code can't keep `{shared.Name}` in a struct. Move it to a static class."
                : ChangesPlace(Whole(at), m) ? $"`{shared.Name}` is a constant in simulated code, which can't change it." : null;
        }

        // Where the match's text is no longer what C# makes of the value
        void UnsaidText()
        {
            // (one that plain C# can't run either: what stopped it in the match is said too, as that may be the one to change)
            foreach (var gone in unsaid.Where(gone => !LoweringDiagnostic.IsWarningId(gone.Value.Id)))
                if (gone.Key.DeclaringSyntaxReferences.Any(r => diagnostics.Any(d => !d.IsHint && d.Location.SourceTree == r.SyntaxTree && r.Span.Contains(d.Location.SourceSpan))))
                    diagnostics.Add(gone.Value);
            foreach (var asked in textsAsked.Where(asked => Sayable(asked.Says) == null).GroupBy(asked => (ISymbol)asked.Says, SymbolEqualityComparer.Default).ToList())
            {
                var at = asked.Select(one => one.At).FirstOrDefault(code => MatchRuns(code, new HashSet<ISymbol>(SymbolEqualityComparer.Default)));
                if (at == null)
                    continue;
                string name = asked.Key.ContainingType.Name, kind = Kind(asked.Key.ContainingType), so = $"so the text at {PlaceSaid(at)} has the fields of `{name}` instead.";
                if (unsaid.TryGetValue(asked.Key, out var error))
                    Report(asked.Key.Locations[0], "PCS0946", $"Simulated code can't run the `ToString` of `{name}`, {so} {PlaceSaid(error.Location)}: {error.Message}",
                        $"Simulated code can't run the `ToString` of `{name}`, {so} {PlaceSaid(error.Location)}: {error.Summary}");
                else
                    Report(asked.Key.Locations[0], "PCS0946", $"{(kind == "scene" ? "A" : "An")} {kind} has no `ToString` of its own in simulated code, {so} Make the text in a static method that takes the {kind}: `static string Words({name} {char.ToLowerInvariant(kind[0])}) => $\"...\";`.");
            }
        }

        // Whether the match runs the code `at` is in: each method of a struct is written, also one that only plain C# calls, and
        // so is what that calls. One that only a property, a constructor or an operator calls is written, and not reached by name
        bool MatchRuns(SyntaxNode at, HashSet<ISymbol> seen)
        {
            var m = ModelOf(at.SyntaxTree);
            bool reached = OnSimulation(at, m);
            if (!reached && (InViewLambda(at, m) || RunHere(at, m)))
                return false;
            var member = at.FirstAncestorOrSelf<MemberDeclarationSyntax>();
            if (!(member is PropertyDeclarationSyntax || member is MethodDeclarationSyntax method && (!reached || method.Parent is StructDeclarationSyntax || IsOwnToString(method) || method.Modifiers.Any(SyntaxKind.StaticKeyword)))
                || !(m.GetDeclaredSymbol(member) is ISymbol symbol) || symbol.IsStatic && Entries.Any(entry => Has(symbol, entry))
                || Kind(symbol.ContainingType) == "input" && symbol.Name is "Sample" or "Sanitize" or "Extrapolate")
                return true;
            return seen.Add(symbol) && UsesOf(symbol).Select(use => (SyntaxNode)use.Key).Concat(textsAsked.Where(asked => Same(asked.Says, symbol)).Select(asked => asked.At).ToList()).Any(use => MatchRuns(use, seen));
        }
    }
}
