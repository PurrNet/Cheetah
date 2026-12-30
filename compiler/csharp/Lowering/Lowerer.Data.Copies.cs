// A local that is a copy in the simulation and the very object in C#:
//
//     var stock = stocks.Values.First(s => s.id == 4);     // nothing here says at which key it is
//     stock.count--;                                       // C# changes the one in `stocks`
//
// A list's element found is a name for its place (Lowerer.Data.Found.cs), and so are the elements of a list made of
// another's (Lowerer.ReadAs.Picked.cs). What can't be is a copy, which gives C#'s answers as long as nothing is changed
// through it, and nothing changes what it was copied from before it is read. Refused where something does (PCS0536).

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        void CopiesRefused(SyntaxNode body)
        {
            foreach (var v in body.Under<VariableDeclaratorSyntax>())
            {
                if (v.Initializer == null || !(model.GetDeclaredSymbol(v) is ILocalSymbol local) || !(Strip(v.Initializer.Value) is InvocationExpressionSyntax given) || !HoldsChanged(local.Type) || IsMade(given) || IsTakenOut(local) || MakesNew(given))
                    continue;
                bool one = IsDataClass(local.Type);
                if (one ? !IsChanged(local.Type) || FoundList(local, model) != null || model.GetSymbolInfo(given).Symbol is not IMethodSymbol { Name: not "GetValueOrDefault" } : !IsShared(local.Type) || PickOf(local, v) is { Source: not null } or { Gathered: true })
                    continue;
                // (One tested for `null`, and one given another, are said to be neither: PCS0535, PCS0534)
                if (one && (Reassigned(local) || NamesOf(local, v).Any(use => use.Parent is BinaryExpressionSyntax two && (IsNull(two.Left) || IsNull(two.Right)) || use.Parent is IsPatternExpressionSyntax)))
                    continue;
                string name = DataIn(local.Type).First(IsChanged).Name;
                if (one && FirstThrough(local) is DataEvent changed)
                    RefuseAt(changed.Node, "PCS0536", $"`{Short(given)}` gives a copy of the `{name}` in simulated code, so this change would be lost. {Instead(given, name)}");
                else if (ReadStale(local) is (SyntaxNode read, DataEvent by))
                    RefuseAt(read, "PCS0536", $"`{Brief(by.Node)}` may change what is read here, and `{Short(given)}` gave {(one ? "a copy" : "copies")} of it from before that in simulated code. Ask for it again after that line.");
            }
        }

        // A loop's lists that are copies: of a chain, or of what a method hands back (`foreach (var row in rows)` of a stored
        // list goes by number where one is changed: Lowerer.ReadAs.Mapped.cs).
        void CopiedRows(SyntaxNode body)
        {
            foreach (var loop in body.Under<ForEachStatementSyntax>())
            {
                if (!(model.GetDeclaredSymbol(loop) is ILocalSymbol each) || !IsShared(each.Type) || GivenOther(loop, LoopStart(loop)) != null) // (LoopOverOld says)
                    continue;
                if (ChangedPlaces(loop.Statement).FirstOrDefault(change => ReachOf(change.Place, change.Set, each) >= 0).Node is SyntaxNode changed)
                    RefuseAt(changed, "PCS0403", $"`{each.Name}` is a copy of a {CollectionKind(each.Type)} here, so this change is lost. "
                        // `foreach (var gems in bags.Select(b => b.gems)) gems.Add(8);`
                        + (Strip(loop.Expression) is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Select" } } } of } select && IsPlace(Strip(of.Expression))
                            && LambdaOf(select) is LambdaExpressionSyntax { ExpressionBody: ExpressionSyntax one } lambda && ParameterOf(lambda, model) is IParameterSymbol by && IsPlace(Strip(one))
                                ? $"Loop over `{of.Expression}` and change `{one}`: `foreach (var {by.Name} in {of.Expression}) ...`."
                                : $"Loop over the {CollectionKind(each.Type)}s where they are kept, and test each inside the loop."));
                else
                    foreach (var link in HeldFrom(loop.Expression).Select(link => link.Element()).Where(link => link.Depth == 0))
                        if (ChangedIn(loop.Statement, loop.Expression, (link.Of, link.Level), NamesOf(each, loop)) is SyntaxNode change)
                        {
                            RefuseAt(change, "PCS0403", $"`{each.Name}` is a copy of a {CollectionKind(each.Type)} that this line changes, so it misses the change. Loop over the {CollectionKind(each.Type)}s where they are kept.");
                            break;
                        }
            }
        }

        // What to write to have the one that is kept.
        string Instead(InvocationExpressionSyntax given, string name)
        {
            var from = Strip(given);
            while (from is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax on })
                from = Strip(on.Expression);
            return from is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Values" } } } values && MapValue(values.Expression) != null
                ? $"Go through the dictionary, and change the one you look for there: `foreach (var pair in {values.Expression}) if (...) {{ pair.Value... ; break; }}`."
                : $"Find its index, then use `{name} found = list[index];`.";
        }

        // The first line that changes an object, or what is in it, through a local.
        DataEvent FirstThrough(ILocalSymbol local) =>
            DataEvents(MemberOf(local)).FirstOrDefault(e => e.Through.Contains(local, SymbolEqualityComparer.Default) && (e.Of.Count > 0 || !Same(e.Through[0], local)));

        static SyntaxNode MemberOf(ILocalSymbol local) => local.DeclaringSyntaxReferences[0].GetSyntax().Ancestors().OfType<MemberDeclarationSyntax>().First();

        // Where what a local was declared with is read, by its name or by the name of something in it, after what may have
        // changed that; and what may have. Null for nowhere.
        (SyntaxNode Read, DataEvent By)? ReadStale(ILocalSymbol local) =>
            local.DeclaringSyntaxReferences[0].GetSyntax() is VariableDeclaratorSyntax v ? ReadStale(local, v, new List<ISymbol>(), DataEvents(MemberOf(local)), 0) : null;

        (SyntaxNode Read, DataEvent By)? ReadStale(ILocalSymbol local, VariableDeclaratorSyntax v, List<ISymbol> within, List<DataEvent> events, int depth)
        {
            foreach (var use in NamesOf(local, v))
            {
                if (use.Parent is AssignmentExpressionSyntax set && set.Left == use || !IsDataClass(local.Type) && within.Count == 0 && Counted(use))
                    continue;
                var read = new List<ISymbol>(within);
                ExpressionSyntax at = use;
                bool asked = false; // (A property with code, or a method: it can read any field)
                while (!asked && (at.Parent is ParenthesizedExpressionSyntax || at.Parent is PostfixUnaryExpressionSyntax sure && sure.IsKind(SyntaxKind.SuppressNullableWarningExpression)
                    || at.Parent is ElementAccessExpressionSyntax element && element.Expression == at || at.Parent is MemberAccessExpressionSyntax on && on.Expression == at && model.GetSymbolInfo(on).Symbol is IFieldSymbol or IPropertySymbol))
                {
                    if (at.Parent is MemberAccessExpressionSyntax member && model.GetSymbolInfo(member).Symbol is ISymbol field && field.ContainingType is INamedTypeSymbol owner && IsDataClass(owner))
                    {
                        if (asked = field is IPropertySymbol property && !IsAutoProperty(property))
                            break;
                        read.Add(field.OriginalDefinition);
                    }
                    at = (ExpressionSyntax)at.Parent;
                }
                var type = model.GetTypeInfo(at).Type;
                if (events.FirstOrDefault(e => MayComeBefore(e.Node, v, use) && ChangesRead(e, read, type)) is DataEvent before)
                    return (use, before);
                // (`found.gems.Find(...)`: one of them still)
                while (at.Parent is ParenthesizedExpressionSyntax || at.Parent is MemberAccessExpressionSyntax { Parent: InvocationExpressionSyntax } called && called.Expression == at)
                    at = (ExpressionSyntax)(at.Parent is ParenthesizedExpressionSyntax ? at.Parent : at.Parent.Parent);
                type = model.GetTypeInfo(at).Type;
                if (depth < 16 && at.Parent is EqualsValueClauseSyntax { Parent: VariableDeclaratorSyntax next } && type != null && (IsDataClass(type) || IsShared(type)) && model.GetDeclaredSymbol(next) is ILocalSymbol other
                    && ReadStale(other, next, read, events, depth + 1) is (SyntaxNode, DataEvent) later)
                    return later;
            }
            return null;
        }

        // Whether an event may change one of the fields read on the way to a value, or something in the value, of type `of`.
        bool ChangesRead(DataEvent e, IReadOnlyList<ISymbol> read, ITypeSymbol of) =>
            KnownOf(e) is not DataEvent known || read.Any(known.Fields.Contains)
            || known.AnyField && read.Any(field => known.Of.Any(changed => Same(DataKey(changed), DataKey(field.ContainingType))))
            || of != null && DataIn(of).Any(kept => known.Of.Any(changed => WithinData(kept, changed)));
    }
}
