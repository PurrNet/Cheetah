// What plain C# in Godot can't see of the match (PCS0601): which method a field holds (`Action Done`), a number of the
// match's that only the match can run. The match's other values reach a script's fields each frame, and an [OnChanged(...),
// Local] handler's parameters (PurrGodotBridge.FromVariant). Such a field keeps what it was made with, so the line that reads it
// says so, as Unity's weaver does of its own (IdentityWeaver.Lay).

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

        // A type that keeps which method: a delegate's
        static bool KeepsMethod(ITypeSymbol type) => type?.TypeKind == TypeKind.Delegate;

        // ...or one of the game's with a field that does
        bool HoldsMethod(ITypeSymbol type, int depth = 0) =>
            KeepsMethod(type) || depth < 8 && IsOfFields(type)
            && type.GetMembers().OfType<IFieldSymbol>().Any(field => !field.IsStatic && !field.IsConst && HoldsMethod(field.Type, depth + 1));

        bool IsOfFields(ITypeSymbol type) => type is INamedTypeSymbol { DeclaringSyntaxReferences: { Length: > 0 } } named && (named.TypeKind == TypeKind.Struct || IsDataClass(named));

        // Each simulated field Godot's plain code reads and never gets, said where it is first read.
        // A method or a property that simulated code runs too (`shared`) is right there and wrong in plain code: it is said
        // where plain code uses it.
        void GodotUnshown(List<PlainBody> shared)
        {
            var fields = new HashSet<ISymbol>(identityRecords.SelectMany(record => record.Fields)
                .Where(field => field.Kind == "state" && HoldsMethod(field.Type)).Select(field => field.Member), SymbolEqualityComparer.Default);
            if (fields.Count == 0)
                return;
            var names = new HashSet<string>(fields.Select(field => field.Name), StringComparer.Ordinal);
            // Those that read one, and which, themselves or through another
            var through = new Dictionary<ISymbol, (ISymbol Field, string Inside)>(SymbolEqualityComparer.Default);
            for (bool more = true; more;)
            {
                more = false;
                foreach (var body in shared)
                    if (!through.ContainsKey(Member(body.Method)) && UnshownReads(body, fields, names, through).FirstOrDefault() is { At: not null } read)
                    {
                        through[Member(body.Method)] = (read.Field, read.Inside);
                        names.Add(Member(body.Method).Name);
                        more = true;
                    }
            }
            var said = new HashSet<string>(StringComparer.Ordinal);
            foreach (var body in plainBodies)
                foreach (var (at, field, by, inside) in UnshownReads(body, fields, names, through))
                    if (said.Add(field.ToDisplayString() + inside))
                        Report(at, UnshownId, $"{(by == null ? "" : $"`{at}` reads ")}`{field.ContainingType.Name}.{field.Name}{inside}`{(by == null ? " only has its" : ", which only has its")} starting value here: "
                            + "only the match knows which method it holds. Keep an enum beside it that simulated code sets, and read that.");
        }

        // ...each in one method: where, the field, what it is read through, and where in the field
        IEnumerable<(ExpressionSyntax At, ISymbol Field, ISymbol By, string Inside)> UnshownReads(PlainBody body, HashSet<ISymbol> fields, HashSet<string> names,
            Dictionary<ISymbol, (ISymbol Field, string Inside)> through)
        {
            foreach (var id in body.Body.Under<IdentifierNameSyntax>())
            {
                if (!names.Contains(id.Identifier.ValueText))
                    continue;
                var at = id.Parent is MemberBindingExpressionSyntax bound ? bound : Whole(id);
                if (!(body.Model.GetSymbolInfo(id).Symbol?.OriginalDefinition is ISymbol symbol) || IsWritten(at) || IsNameof(at))
                    continue;
                if (through.TryGetValue(symbol, out var read))
                    yield return (at, read.Field, symbol, read.Inside);
                else if (fields.Contains(symbol) && ReadsMethod(ref at, TypeOf(symbol), body.Model, out string inside))
                    yield return (at, symbol, null, inside);
            }
        }

        // Whether a line reads which method at `at`, of a value of `type`. `Pack.Count`, of a struct that holds a method
        // beside it, arrives; `at` becomes the whole of what is read
        bool ReadsMethod(ref ExpressionSyntax at, ITypeSymbol type, CachedModel m, out string inside)
        {
            inside = "";
            while (IsOfFields(type) && at.Parent is MemberAccessExpressionSyntax into && into.Expression == at
                && m.GetSymbolInfo(into).Symbol is IFieldSymbol { IsStatic: false } part)
                (at, type, inside) = (into, part.Type, inside + "." + part.Name);
            return KeepsMethod(type);
        }

        // Which method an event, or a changed struct, has never reaches the plain C# that hears it
        void UnshownHeard()
        {
            if (!IsGodotHost)
                return;
            var said = new HashSet<string>(StringComparer.Ordinal);
            foreach (var body in plainBodies)
            {
                bool lambdas = MayHave(body.Body.SyntaxTree, "Subscribe");
                if (!lambdas && !body.Method.Parameters.Any(BringsMethod))
                    continue;
                foreach (var id in body.Body.Under<IdentifierNameSyntax>())
                {
                    if (!(id.Parent is MemberAccessExpressionSyntax into && into.Expression == id) || !(body.Model.GetSymbolInfo(id).Symbol is IParameterSymbol parameter) || !BringsMethod(parameter))
                        continue;
                    ExpressionSyntax at = id;
                    if (ReadsMethod(ref at, parameter.Type, body.Model, out string inside) && said.Add(parameter.Type.ToDisplayString() + inside))
                        Report(at, UnshownId, $"`{at}` never arrives here: only the match knows which method it holds. Put an enum beside it, and read that.");
                }
            }
        }

        bool BringsMethod(IParameterSymbol parameter) =>
            (IsEvent(parameter.Type) || Attribute(parameter.ContainingSymbol, "OnChanged") != null) && IsOfFields(parameter.Type) && HoldsMethod(parameter.Type);

        static ITypeSymbol TypeOf(ISymbol member) => member is IFieldSymbol field ? field.Type : ((IPropertySymbol)member).Type;

        static ISymbol Member(IMethodSymbol method) => (method.AssociatedSymbol ?? method).OriginalDefinition;

        // `nameof(bag)`
        static bool IsNameof(ExpressionSyntax at) =>
            at.Parent is ArgumentSyntax { Parent: ArgumentListSyntax { Parent: InvocationExpressionSyntax { Expression: IdentifierNameSyntax { Identifier: { ValueText: "nameof" } } } } };
    }
}
