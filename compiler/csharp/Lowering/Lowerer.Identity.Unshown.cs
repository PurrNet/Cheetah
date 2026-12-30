// What plain C# can't see of the match yet (PCS0601). The match's values reach a script's fields each frame, and an
// [OnChanged(...), Local] handler's parameters, as the engine's side makes them: Unity's weaver (IdentityWeaver.Lay),
// Godot's bridge (PurrGodotBridge.FromVariant). Unity's makes no object of a class of the game's own, which the match
// keeps as a struct: a state, an item. Godot's makes one of a class alone, and none of a family (a state's classes), nor a
// queue, a stack or a grid. Such a field keeps what it was made with, and such a handler gets null, so the line that asks
// says so.
//
// Unity's weaver says it of the fields plain C# reads, by the code compiled. Here it is said of Godot's fields, and of
// both engines' handlers.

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
        internal const string UnshownId = "PCS0601";

        // What of `type` the engine's side can't make: itself, or what it holds. Null where it makes all of it.
        ITypeSymbol Unmade(ITypeSymbol type, int depth = 0)
        {
            if (depth > 8)
                return null;
            if (type is IArrayTypeSymbol array)
                return array.Rank > 1 ? array : Unmade(array.ElementType, depth + 1);
            if (!(type is INamedTypeSymbol named))
                return null;
            if (IsQueue(named) || IsStack(named) || IsDataClass(named) && !MadeByField(named))
                return named;
            IEnumerable<ITypeSymbol> held = named.TypeArguments;
            if (MadeByField(named) && named.DeclaringSyntaxReferences.Length > 0)
                held = held.Concat(named.GetMembers().OfType<IFieldSymbol>().Where(f => !f.IsStatic && !f.IsConst).Select(f => f.Type));
            return held.Select(part => Unmade(part, depth + 1)).FirstOrDefault(part => part != null);
        }

        // Whether the engine's side makes one of `type` from the values of its fields: a struct, and in Godot a class of the
        // game's that is of no family (PurrGodotBridge.Unmade)
        bool MadeByField(ITypeSymbol type) => type.TypeKind == TypeKind.Struct || IsGodotHost && IsDataClass(type) && KeptFamily(type) == null;

        // Each simulated field Godot's plain code reads and never gets, said where it is first read, as Unity's weaver does.
        // A method or a property that simulated code runs too (`shared`) is right there and wrong in plain code: it is said
        // where plain code uses it.
        void GodotUnshown(List<PlainBody> shared)
        {
            var fields = new HashSet<ISymbol>(identityRecords.SelectMany(record => record.Fields)
                .Where(field => field.Kind == "state" && Unmade(field.Type) != null).Select(field => field.Member), SymbolEqualityComparer.Default);
            if (fields.Count == 0)
                return;
            var names = new HashSet<string>(fields.Select(field => field.Name), StringComparer.Ordinal);
            // Those that read one, and which, themselves or through another
            var through = new Dictionary<ISymbol, ISymbol>(SymbolEqualityComparer.Default);
            for (bool more = true; more;)
            {
                more = false;
                foreach (var body in shared)
                    if (!through.ContainsKey(Member(body.Method)) && UnshownReads(body, fields, names, through).FirstOrDefault() is { At: not null } read)
                    {
                        through[Member(body.Method)] = read.Field;
                        names.Add(Member(body.Method).Name);
                        more = true;
                    }
            }
            var said = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            foreach (var body in plainBodies)
                foreach (var (at, field, part, by, inside) in UnshownReads(body, fields, names, through))
                    if (said.Add(field))
                        Report(at, UnshownId, $"{(by == null ? "" : $"`{at}` reads ")}`{field.ContainingType.Name}.{field.Name}{inside}`{(by == null ? " only has its" : ", which only has its")} starting value here: "
                            + $"plain C# can't see the match's {UnmadeWords(part)} yet. {(KeptFamily(part) != null ? "Keep an enum beside it that simulated code sets, and read that." : UnmadeFix(part))}");
        }

        // ...each in one method: where, the field, what of it can't be made, what it is read through, and where in the field
        IEnumerable<(ExpressionSyntax At, ISymbol Field, ITypeSymbol Part, ISymbol By, string Inside)> UnshownReads(PlainBody body, HashSet<ISymbol> fields, HashSet<string> names,
            Dictionary<ISymbol, ISymbol> through)
        {
            foreach (var id in body.Body.Under<IdentifierNameSyntax>())
            {
                if (!names.Contains(id.Identifier.ValueText))
                    continue;
                var at = id.Parent is MemberBindingExpressionSyntax bound ? bound : Whole(id);
                if (!(body.Model.GetSymbolInfo(id).Symbol?.OriginalDefinition is ISymbol symbol) || IsWritten(at) || IsNameof(at))
                    continue;
                if (through.TryGetValue(symbol, out var field))
                    yield return (at, field, Unmade(TypeOf(field)), symbol, "");
                else if (fields.Contains(symbol) && UnmadeAt(ref at, TypeOf(symbol), body.Model, out string inside) is ITypeSymbol part)
                    yield return (at, symbol, part, null, inside);
            }
        }

        // What can't be made of what a line reads at `at`, of a value of `type`. `Pack.Count`, of a struct that holds a queue
        // beside it, arrives; `at` becomes the whole of what is read
        ITypeSymbol UnmadeAt(ref ExpressionSyntax at, ITypeSymbol type, CachedModel m, out string inside)
        {
            inside = "";
            while (MadeByField(type) && at.Parent is MemberAccessExpressionSyntax into && into.Expression == at
                && m.GetSymbolInfo(into).Symbol is IFieldSymbol { IsStatic: false } part)
                (at, type, inside) = (into, part.Type, inside + "." + part.Name);
            return Unmade(type);
        }

        // What of an event, or of a changed struct, never reaches the plain C# that hears it, in either engine
        void UnshownHeard()
        {
            var said = new HashSet<string>(StringComparer.Ordinal);
            foreach (var body in plainBodies)
            {
                bool lambdas = MayHave(body.Body.SyntaxTree, "Subscribe");
                if (!lambdas && !body.Method.Parameters.Any(BringsUnmade))
                    continue;
                foreach (var id in body.Body.Under<IdentifierNameSyntax>())
                {
                    if (!(id.Parent is MemberAccessExpressionSyntax into && into.Expression == id) || !(body.Model.GetSymbolInfo(id).Symbol is IParameterSymbol parameter) || !BringsUnmade(parameter))
                        continue;
                    ExpressionSyntax at = id;
                    if (UnmadeAt(ref at, parameter.Type, body.Model, out string inside) is ITypeSymbol part && inside != "" && said.Add(parameter.Type.ToDisplayString() + inside))
                        Report(at, UnshownId, $"`{at}` never arrives here: plain C# can't see the match's {UnmadeWords(part)} yet. "
                            + (KeptFamily(part) != null ? "Put an enum beside it, and read that." : UnmadeFix(part, "Put what plain C# needs in fields of its own beside it")));
                }
            }
        }

        bool BringsUnmade(IParameterSymbol parameter) =>
            parameter.Type.TypeKind == TypeKind.Struct && (IsEvent(parameter.Type) || Attribute(parameter.ContainingSymbol, "OnChanged") != null) && Unmade(parameter.Type) != null;

        static ITypeSymbol TypeOf(ISymbol member) => member is IFieldSymbol field ? field.Type : ((IPropertySymbol)member).Type;

        static ISymbol Member(IMethodSymbol method) => (method.AssociatedSymbol ?? method).OriginalDefinition;

        // `nameof(bag)`
        static bool IsNameof(ExpressionSyntax at) =>
            at.Parent is ArgumentSyntax { Parent: ArgumentListSyntax { Parent: InvocationExpressionSyntax { Expression: IdentifierNameSyntax { Identifier: { ValueText: "nameof" } } } } };

        static string UnmadeWords(ITypeSymbol part) => IsQueue(part) ? "queues" : IsStack(part) ? "stacks" : $"`{Describe(part)}` {(part is IArrayTypeSymbol ? "arrays" : "objects")}";

        string UnmadeFix(ITypeSymbol part, string own = "Keep what plain C# needs in simulated fields of its own")
        {
            var element = part is IArrayTypeSymbol array ? array.ElementType : IsQueue(part) || IsStack(part) ? ((INamedTypeSymbol)part).TypeArguments[0] : null;
            if (element == null)
                return $"{own}, or make `{Describe(part)}` a struct.";
            return Unmade(element) != null ? own + "." : $"{own}, or use {(part is IArrayTypeSymbol ? $"a flat `{Describe(element)}[]`" : $"a `List<{Describe(element)}>`")}.";
        }

        // An [OnChanged(...), Local] handler of either engine, which is handed null for a class of the game's (of a struct, what
        // never reaches it is said where it is read: UnshownHeard)
        void UnshownChange(IMethodSymbol method, ISymbol field, ITypeSymbol type, List<IParameterSymbol> values, SyntaxNode at)
        {
            if (values.Count == 0 || !IsDataClass(type) || MadeByField(type))
                return;
            Report(at, UnshownId, $"{string.Join(" and ", values.Select(value => $"`{value.Name}`"))} {(values.Count == 1 ? "is" : "are")} always null here: `{method.Name}` is plain C#, which can't see the match's {UnmadeWords(type)} yet. "
                + (KeptFamily(type) != null ? $"Keep an enum beside `{field.Name}` that simulated code sets, and watch that."
                    : $"Watch a simulated field that holds what this method shows, or make `{Describe(type)}` a struct."));
        }
    }
}
