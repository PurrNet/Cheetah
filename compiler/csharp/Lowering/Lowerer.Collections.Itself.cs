// A property's `set` handed the very array that its element is in: `rows[0].From = rows;`. C# runs the `set` on the element
// where it is, so `value` shows what it changes. The match hands it a copy, which wouldn't, and nothing would say so. The
// array can go by another name too, or come out of a method, a map or a struct that holds it. So what such a `set` is handed
// has to be made there: a new array, a copy, or a local that was given one (PCS0402).
//
// Asked only of a `set` with code, on an array's element, of a property whose type can have that array, or a list that the
// `set` changes.

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // An array's element that a `set` changes where it is
        sealed class SetInPlace
        {
            public ITypeSymbol Type; // What the array has: `Row`
            public IPropertySymbol Property;
            public List<ITypeSymbol> Lists; // The kinds of list in the element that the `set` changes, which C#'s copy of the element shares
            public bool Within; // Another of the array's type can have the array too: `rows[0]` that of `rows[0].kids[1]`
            public readonly HashSet<ISymbol> Asked = new HashSet<ISymbol>(SymbolEqualityComparer.Default); // The locals and methods being looked into
        }

        readonly HashSet<SyntaxNode> setItself = new HashSet<SyntaxNode>(); // The assignments refused here, of which nothing more is said

        void SetsOfItself(SyntaxNode body)
        {
            foreach (var set in body.Under<AssignmentExpressionSyntax>())
                if (set.IsKind(SyntaxKind.SimpleAssignmentExpression) || set.IsKind(SyntaxKind.CoalesceAssignmentExpression))
                    foreach (var (left, value) in GivenEach(set.Left, set.Right))
                        if (ElementSet(left) is SetInPlace element && MayHaveIt(element.Property.Type, element) && !IsMadeHere(value, element) && setItself.Add(set))
                            RefuseAt(value ?? left, "PCS0402", WhyOfItself(left, value, element));
        }

        // What each place on the left of an assignment is given: `(rows[0].From, n) = (rows, 1)`. Null where a call gives them all
        static IEnumerable<(ExpressionSyntax Left, ExpressionSyntax Value)> GivenEach(ExpressionSyntax left, ExpressionSyntax value)
        {
            if (!(Strip(left) is TupleExpressionSyntax places))
                return new[] { (Strip(left), Strip(value)) };
            var values = Strip(value) is TupleExpressionSyntax tuple && tuple.Arguments.Count == places.Arguments.Count ? tuple : null;
            return places.Arguments.SelectMany((place, i) => GivenEach(place.Expression, values?.Arguments[i].Expression));
        }

        // Null for a plain field, for a `set` that only keeps its value, and for a struct in a local of its own
        SetInPlace ElementSet(ExpressionSyntax left)
        {
            if (!(model.GetSymbolInfo(left).Symbol is IPropertySymbol { IsStatic: false, SetMethod: { } } property) || property.ContainingType.TypeKind != TypeKind.Struct
                || property.DeclaringSyntaxReferences.Length == 0 || IsAutoProperty(property))
                return null;
            foreach (var place in Written(left))
            {
                var parts = ChainThrough(place).ToList();
                int at = parts.FindIndex(part => part is ElementAccessExpressionSyntax of && model.GetTypeInfo(of.Expression).Type is IArrayTypeSymbol);
                if (at < 0)
                    continue;
                var type = ((IArrayTypeSymbol)model.GetTypeInfo(((ElementAccessExpressionSyntax)parts[at]).Expression).Type).ElementType;
                var lists = new List<ITypeSymbol>();
                ListsSetChanges(property, lists, new HashSet<ISymbol>(SymbolEqualityComparer.Default));
                return new SetInPlace { Type = type, Property = property, Lists = lists, Within = parts.Skip(at + 1).Any(part => Same(model.GetTypeInfo(part).Type, type)) };
            }
            return null;
        }

        // The lists of its struct that a `set` changes, by itself or by another `set`, and those in them
        void ListsSetChanges(IPropertySymbol property, List<ITypeSymbol> lists, HashSet<ISymbol> seen)
        {
            if (!seen.Add(property) || !(property.SetMethod?.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is SyntaxNode set))
                return;
            foreach (var list in ListsIn(property.ContainingType))
                if (CollectionChangedIn(set, list, new HashSet<ISymbol>(SymbolEqualityComparer.Default)))
                    ListTypes((list as IFieldSymbol)?.Type ?? ((IPropertySymbol)list).Type, lists);
            var m = (SemanticModel)ModelOf(set);
            foreach (var other in set.Under<AssignmentExpressionSyntax>())
                if (m.GetSymbolInfo(other.Left).Symbol is IPropertySymbol { IsStatic: false } its && !IsAutoProperty(its) && Same(its.ContainingType, property.ContainingType))
                    ListsSetChanges(its, lists, seen);
        }

        // A struct's lists, as its code names them, and those of the structs in it
        static IEnumerable<ISymbol> ListsIn(ITypeSymbol type) =>
            type.GetMembers().OfType<IFieldSymbol>().Where(f => !f.IsStatic).SelectMany(f => IsShared(f.Type) ? new[] { f.AssociatedSymbol ?? f }
                : f.Type.TypeKind == TypeKind.Struct && f.Type.DeclaringSyntaxReferences.Length > 0 ? ListsIn(f.Type) : Enumerable.Empty<ISymbol>());

        static void ListTypes(ITypeSymbol type, List<ITypeSymbol> lists)
        {
            if (IsShared(type))
            {
                if (lists.Any(known => Same(known, type)))
                    return;
                lists.Add(type);
                ListTypes(Within(type, 1), lists);
            }
            else if (type?.TypeKind == TypeKind.Struct && type.DeclaringSyntaxReferences.Length > 0)
                foreach (var list in ListsIn(type))
                    ListTypes((list as IFieldSymbol)?.Type ?? ((IPropertySymbol)list).Type, lists);
        }

        // Whether a value can have the element's array or such a list, as far as its type says
        static bool MayHaveIt(ITypeSymbol type, SetInPlace element, HashSet<ISymbol> seen = null)
        {
            if (Same(type, element.Type))
                return element.Within || element.Lists.Count > 0;
            if (element.Lists.Any(list => Same(list, type)))
                return true;
            if (type is IArrayTypeSymbol array)
                return Same(array.ElementType, element.Type) || MayHaveIt(array.ElementType, element, seen);
            if (!(type is INamedTypeSymbol named) || named.SpecialType is SpecialType.System_Object or SpecialType.System_Array)
                return true;
            // (`IReadOnlyList<Row>` can be the array, and a `List<Row>` is of copies)
            if (named.TypeArguments.Any(of => named.TypeKind == TypeKind.Interface && Same(of, element.Type) || MayHaveIt(of, element, seen)))
                return true;
            seen ??= new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            return named.TypeKind == TypeKind.Struct && named.DeclaringSyntaxReferences.Length > 0 && seen.Add(named)
                && named.GetMembers().OfType<IFieldSymbol>().Any(f => !f.IsStatic && MayHaveIt(f.Type, element, seen));
        }

        // Whether a value is made where it's written, with all it's made of that can have the array
        bool IsMadeHere(ExpressionSyntax value, SetInPlace element)
        {
            value = Strip(value);
            if (value == null)
                return false;
            var type = model.GetTypeInfo(value).Type;
            bool made(ExpressionSyntax e) => IsMadeHere(e, element);
            switch (value)
            {
                case LiteralExpressionSyntax _:
                case DefaultExpressionSyntax _:
                case ThrowExpressionSyntax _:
                    return true;
                case BaseObjectCreationExpressionSyntax of:
                    return (of.ArgumentList == null || of.ArgumentList.Arguments.All(a => IsShared(type) ? IsCopied(a.Expression, element) : made(a.Expression))) && MadeOf(of.Initializer).All(made);
                case ArrayCreationExpressionSyntax array:
                    return MadeOf(array.Initializer).All(made);
                case ImplicitArrayCreationExpressionSyntax array:
                    return MadeOf(array.Initializer).All(made);
            }
            if (type != null && !MayHaveIt(type, element))
                return true;
            switch (value)
            {
                case CastExpressionSyntax cast:
                    return made(cast.Expression);
                case ConditionalExpressionSyntax either:
                    return made(either.WhenTrue) && made(either.WhenFalse);
                case SwitchExpressionSyntax picks:
                    return picks.Arms.All(arm => made(arm.Expression));
                case BinaryExpressionSyntax two when two.IsKind(SyntaxKind.CoalesceExpression):
                    return made(two.Left) && made(two.Right);
                case AssignmentExpressionSyntax set when set.IsKind(SyntaxKind.SimpleAssignmentExpression):
                    return made(set.Right);
                case TupleExpressionSyntax tuple:
                    return tuple.Arguments.All(a => made(a.Expression));
                case WithExpressionSyntax with:
                    return made(with.Expression) && MadeOf(with.Initializer).All(made);
                case ElementAccessExpressionSyntax slice when !IsPlace(slice): // (`rows[1..3]`)
                    return IsCopied(slice.Expression, element);
                case IdentifierNameSyntax id:
                    return model.GetSymbolInfo(id).Symbol is ILocalSymbol { IsRef: false } local && IsMadeLocal(local, id, element);
                case InvocationExpressionSyntax call when model.GetSymbolInfo(call).Symbol is IMethodSymbol method:
                    if (method.DeclaringSyntaxReferences.Length > 0)
                        return IsMadeBy(method, element);
                    return method.Name is "Clone" or "ToArray" or "ToList" or "GetRange" ? ReceiverOf(call) is ExpressionSyntax copied && IsCopied(copied, element) : method.Name == "Empty" && method.IsStatic;
            }
            return false;
        }

        // Whether a new list of something's elements has nothing of theirs: `rows` in `rows.ToArray()`, `rows.Select(one => new Row { ... })`
        bool IsCopied(ExpressionSyntax of, SetInPlace element) =>
            ElementOf(model.GetTypeInfo(of).Type) is ITypeSymbol type && !MayHaveIt(type, element)
            || Strip(of) is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Select" } } } } each && LambdaOf(each) is LambdaExpressionSyntax { ExpressionBody: { } one } && IsMadeHere(one, element)
            || IsMadeHere(of, element);

        // What an initializer gives: `rows` of `{ rows = rows, n = 3 }`, of `{ rows, other }` and of `{ { 4, rows } }`
        static IEnumerable<ExpressionSyntax> MadeOf(InitializerExpressionSyntax list) =>
            list == null ? Enumerable.Empty<ExpressionSyntax>() : list.Expressions.Select(e => e is AssignmentExpressionSyntax set ? set.Right : e)
                .SelectMany(e => e is InitializerExpressionSyntax more ? MadeOf(more) : new[] { e });

        // A local that was given one made there, which has no other name (`var same = rows; same[0].From = rows;`), and
        // nothing since that can have the array
        bool IsMadeLocal(ILocalSymbol local, IdentifierNameSyntax here, SetInPlace element)
        {
            if (!(local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax { Initializer: { } first } declared)
                || !(declared.FirstAncestorOrSelf<MemberDeclarationSyntax>() is SyntaxNode body) || !element.Asked.Add(local))
                return false;
            bool may(ExpressionSyntax e) => MayHaveIt(model.GetTypeInfo(e).Type, element);
            bool of(ExpressionSyntax place) => place != null && Same(PlaceRoot(place), local);
            bool made = IsMadeHere(first.Value, element) && !Writes(body).Any(place => of(place) && may(place))
                && !body.Under<IdentifierNameSyntax>().Any(id => id != here && Same(model.GetSymbolInfo(id).Symbol, local) && IsHandedOn(id, element))
                && !StoredOnce(body).Any(kept => !declared.Span.Contains(kept.Store.Span) && may(kept.Value) && (Same(kept.At.Of, local) || of(kept.Into)));
            element.Asked.Remove(local);
            return made;
        }

        // Whether something else can have a local's array from where it's named: `kept = rows`, `Keep(rows)`, `ref rows[0]`
        bool IsHandedOn(IdentifierNameSyntax name, SetInPlace element)
        {
            ExpressionSyntax place = name;
            while (place.Parent is ParenthesizedExpressionSyntax || place.Parent is MemberAccessExpressionSyntax of && of.Expression == place || place.Parent is ElementAccessExpressionSyntax at && at.Expression == place)
                place = (ExpressionSyntax)place.Parent;
            var type = model.GetTypeInfo(place).Type;
            switch (place.Parent)
            {
                case RefExpressionSyntax _:
                    return true;
                case ArgumentSyntax handed when !handed.RefKindKeyword.IsKind(SyntaxKind.None):
                    return true;
                case ForEachStatementSyntax loop when loop.Expression == place:
                    return MayHaveIt(ElementOf(type), element);
                case InvocationExpressionSyntax call when call.Expression == place:
                    return !(model.GetSymbolInfo(call).Symbol is IMethodSymbol { DeclaringSyntaxReferences: { Length: 0 } } method)
                        || MayHaveIt(model.GetTypeInfo(call).Type, element) && !(method.Name is "Clone" or "ToArray" or "ToList" or "GetRange");
            }
            return MayHaveIt(type, element);
        }

        // A method of the game's that hands back only what it makes: `rows[0].Kids = MakeKids(3);`
        bool IsMadeBy(IMethodSymbol method, SetInPlace element)
        {
            var declared = (method.ReducedFrom ?? method).OriginalDefinition;
            var syntax = declared.DeclaringSyntaxReferences[0].GetSyntax();
            var body = syntax is MethodDeclarationSyntax m ? m.ExpressionBody : (syntax as LocalFunctionStatementSyntax)?.ExpressionBody;
            var given = body != null ? new List<ExpressionSyntax> { body.Expression } : syntax.Under<ReturnStatementSyntax>().Select(r => r.Expression).ToList();
            if (given.Count == 0 || declared.IsVirtual || declared.IsOverride || !element.Asked.Add(declared))
                return false;
            var saved = model;
            model = ModelOf(syntax);
            try
            {
                return given.All(value => IsMadeHere(value, element));
            }
            finally
            {
                model = saved;
                element.Asked.Remove(declared);
            }
        }

        // Why it's refused, and what to write
        string WhyOfItself(ExpressionSyntax left, ExpressionSyntax value, SetInPlace element)
        {
            var type = value == null ? null : model.GetTypeInfo(value).Type;
            string plain = value == null || value is IdentifierNameSyntax || value is MemberAccessExpressionSyntax || value is ElementAccessExpressionSyntax || value is InvocationExpressionSyntax ? value?.ToString() : "(" + value + ")";
            if (IsShared(type) && !MayHaveIt(Within(type, 1), element))
                return $"`{Short(left)}` and `{Short(value)}` can't share one {CollectionKind(type)} in simulated code. Copy it: `{CopyOf(type, plain)}`";
            string why = $"The `set` of `{element.Property.Name}` changes a `{element.Type.Name}` where it is, and {(value == null ? "what it's given" : $"`{Short(value)}`")} may have the same one. C# shows the change there too, and simulated code doesn't. ";
            if (element.Lists.Count == 0)
                return why + "Give it a new one, with copies of its arrays.";
            return why + "Give it copies with their own lists" + (type != null && Same(ElementOf(type), element.Type) && CopyWhole(element.Type, "one") is string copy
                ? $": `{plain}.Select(one => {copy}).{(type is IArrayTypeSymbol ? "ToArray" : "ToList")}()`" : ".");
        }
    }
}
