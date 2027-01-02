// The game's own data classes: `[Serializable] public class Wave { public int count; public float rate; }`, used as
// a field, a list's element or a local. A class is a reference in C# and what the simulation keeps is a value, so
// one is kept as a struct only where the two can't be told apart, and the lowering shows it:
//
//  - a class no code ever changes after it is made (what the Inspector authors) is copied freely: a copy of what
//    never changes is the thing itself;
//  - a class that code changes is changed where it is kept. A local bound to a place (`Slot slot = slots[i];`) is
//    a name for that place, a `foreach` that changes its elements goes through the list by number, and a method that
//    changes what it is handed takes it `mut` (Lowerer.Data.Changed.cs);
//  - what only a reference can say is refused, with the line and what to write: one object kept in two places
//    (PCS0534), compared with another or with `null` (PCS0535), and a change the lowering can't place (PCS0536).
//
// A class is data where it has fields the simulation has values for, and methods and properties on them. One that
// derives from another, is an interface's, holds code (an Action), a Unity object or itself is no data: it stays plain
// C#'s own, as before.

using System;
using System.Collections.Generic;
using System.Linq;
using System.Runtime.CompilerServices;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // ---- What a data class is ----

        sealed class DataJudged
        {
            public string Why;
        }

        // Each class judged once: a symbol is its compilation's own, and is forgotten with it
        static readonly ConditionalWeakTable<INamedTypeSymbol, DataJudged> dataJudged = new ConditionalWeakTable<INamedTypeSymbol, DataJudged>();

        // A class of the game's that is no part of the simulation by what it derives from: no identity, no marker of
        // Purr's, no object of Unity's, no ScriptableObject (whose assets are the build's rows, which a data class's
        // field names as it names any value: Lowerer.ScriptableObjects.cs).
        static bool IsPlainClass(INamedTypeSymbol type) =>
            type.TypeKind == TypeKind.Class && type.DeclaringSyntaxReferences.Length > 0 && !type.IsStatic && !IsGenerated(type)
            && !IsIdentity(type) && !IsIdentityBase(type) && !IsMarked(type) && !IsMarker(type) && !IsUnityOwn(type) && !IsAssetClass(type);

        // (a class of a closed hierarchy, or its interface, is one where its family is kept: Lowerer.Values.Hierarchy.cs)
        static bool IsDataClass(ITypeSymbol type) =>
            type is INamedTypeSymbol named && (FamilyOf(named) is Family family ? family.Why == null : IsPlainClass(named) && WhyNotData(named) == null);

        // A data class, or a list, a map, a set or an array that holds one.
        static bool HoldsData(ITypeSymbol type) => type switch
        {
            IArrayTypeSymbol array => HoldsData(array.ElementType),
            INamedTypeSymbol named => IsDataClass(named) || named.TypeArguments.Any(HoldsData),
            _ => false,
        };

        // Why a plain class of the game's is no data the simulation keeps; null where it is.
        static string WhyNotData(INamedTypeSymbol type)
        {
            type = type.OriginalDefinition;
            if (dataJudged.TryGetValue(type, out var known))
                return known.Why;
            var judged = new DataJudged { Why = JudgeData(type, new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default)) };
            return dataJudged.GetValue(type, _ => judged).Why;
        }

        const string HoldsItself = "and a value can't hold itself";

        static string JudgeData(INamedTypeSymbol type, HashSet<INamedTypeSymbol> inside)
        {
            // One of a closed hierarchy is judged with its family (Lowerer.Values.Hierarchy.cs)
            if (FamilyOf(type) is Family family)
                return family.Why;
            if (!inside.Add(type)) // (what is an object can have another of its kind)
                return HasObjects(type.ContainingAssembly) ? null : $"a `{type.Name}`, {HoldsItself}";
            try
            {
                if (type.IsAbstract)
                    return "it's abstract";
                if (type.BaseType != null && type.BaseType.SpecialType != SpecialType.System_Object)
                    return $"it derives from `{type.BaseType.Name}`. Put shared data in a field instead: `public {type.BaseType.Name} shared;`";
                if (type.AllInterfaces.Length > 0)
                    return $"it implements the interface `{type.AllInterfaces[0].Name}`";
                if (type.IsGenericType)
                    return "it has type parameters";
                if (type.IsRecord)
                    return "it's a record. Make it a class";
                foreach (var member in type.GetMembers())
                {
                    if (member.IsStatic || member.IsImplicitlyDeclared)
                        continue;
                    if (member is IEventSymbol raised)
                        return $"it has a C# event (`{raised.Name}`)";
                    var held = member is IFieldSymbol field && !field.IsConst ? field.Type : member is IPropertySymbol property && IsAutoProperty(property) ? property.Type : null;
                    // (what to keep in place of a class that holds itself is said with the name of the field that does)
                    if (held != null && NotDataValue(held, inside) is string why)
                        return $"its field `{member.Name}` is {why}" + (!why.EndsWith(HoldsItself, StringComparison.Ordinal) ? ""
                            : held is IArrayTypeSymbol || held is INamedTypeSymbol several && several.IsGenericType
                                ? $". Keep them all in one list and store their indexes in it here: `public List<int> {member.Name};`"
                                : $". Keep them all in one list and store its index in it here: `public int {member.Name} = -1;`");
                }
                return null;
            }
            finally
            {
                inside.Remove(type);
            }
        }

        // What a field of a class holds that the simulation keeps no value of; null where it keeps one. (A type the
        // simulation has no name for at all is said where the field is written: TypeName.)
        static string CodeInCollectionValue(ITypeSymbol type) =>
            $"a collection of `{Describe(type)}`, and code can't be stored in a collection. Store an enum and pick the method with a `switch`";

        static string NotDataValue(ITypeSymbol type, HashSet<INamedTypeSymbol> inside)
        {
            switch (type)
            {
                case IArrayTypeSymbol array:
                    return CodeInCollection(array) ? CodeInCollectionValue(array) : NotDataValue(array.ElementType, inside);
                case INamedTypeSymbol named:
                    // Code kept in a collection: which method an element holds can't be known (Identity.Events.Code)
                    if (CodeInCollection(named))
                        return CodeInCollectionValue(named);
                    if (named.SpecialType == SpecialType.System_Object)
                        return "an `object`, which has no known type";
                    if (named.SpecialType != SpecialType.None || named.TypeKind == TypeKind.Enum)
                        return null;
                    // Code: the simulation keeps which method or lambda it holds, as a simulated class's field does
                    // (Identity.Events.Code). Not Unity's own, nor one that takes a `ref`.
                    if (named.TypeKind == TypeKind.Delegate)
                        return IsCodeType(named) ? null
                            : InUnity(named) ? $"a `{Describe(named)}`. Use an `Action` instead"
                            : $"a `{Describe(named)}` with a `ref` parameter. Return the value instead";
                    // (a body or a wheel is the entity that has it: Unity.Physics.Kept)
                    if (IsIdentity(named) || IsEntityObject(named) || IsKeptBody(named) || IsCoroutineHandle(named))
                        return null;
                    if (IsUnityOwn(named))
                        return GamesObject(named) != null
                            ? $"a `{Describe(named)}`, a MonoBehaviour that isn't a SimulatedIdentity"
                            : $"a `{Describe(named)}`, a {(IsGodot(named) ? "Godot" : "Unity")} object";
                    // A class of a closed hierarchy, or its interface: the value of its family (Lowerer.Values.Hierarchy.cs)
                    if (FamilyOf(named) is Family family)
                        return family.Judging && !HasObjects(named.ContainingAssembly) ? $"a `{named.Name}`, {HoldsItself}"
                            : family.Why == null ? null : $"{An(named.Name)}, which can't be simulation data ({family.Why})";
                    if (named.TypeKind == TypeKind.Interface)
                        return $"a `{Describe(named)}`, an interface";
                    foreach (var argument in named.TypeArguments)
                        if (NotDataValue(argument, inside) is string within)
                            return within;
                    if (named.TypeKind == TypeKind.Class && IsPlainClass(named))
                    {
                        var inner = named.OriginalDefinition;
                        bool again = inside.Contains(inner);
                        string why = JudgeData(inner, inside);
                        return why == null ? null : again ? why : $"a `{named.Name}`, which can't be simulation data ({why})";
                    }
                    return null;
            }
            return null;
        }

        // What is said of a class of the game's where the simulation would keep one and can't.
        static string ClassRefused(INamedTypeSymbol type)
        {
            if (FamilyOf(type) is Family family && family.Why != null)
                return $"`{type.Name}` can't be simulation data: {family.Why}.";
            if (GamesObject(type) is INamedTypeSymbol games)
                return GamesObjectAdvice(games);
            if (IsPlainClass(type) && WhyNotData(type) is string why)
                return $"`{type.Name}` can't be simulation data because {why}.";
            return $"`{type.Name}` can't be used in simulated code.";
        }

        // ---- The fields of identities that hold data ----

        // A field of an identity typed as a data class (or a list of one) is the simulation's state where a line the
        // simulation can reach names it, and plain C#'s own where only plain C# does (a view's memory, an editor's
        // settings): as a GameObject's is (Identity.Objects).
        // (ReachedOnce, the methods the simulation's code can reach, worked out once, is Identity.Prefabs')
        readonly HashSet<ISymbol> dataFields = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
        // An identity owns its [Local] lists unless compiled code (including a native view) needs one.
        // Emitting a plain C# list would also pull its element type into simulation.
        bool IsLocalList(ISymbol member, ITypeSymbol type) => IsCollection(type, "List") && IsLocalMember(member);

        void DataFields()
        {
            var spelled = new HashSet<string>(StringComparer.Ordinal);
            foreach (var tree in GameTrees())
            {
                var m = ModelOf(tree);
                foreach (var declared in tree.Declared<ClassDeclarationSyntax>())
                {
                    if (!(m.GetDeclaredSymbol(declared) is INamedTypeSymbol type) || !IsIdentity(type))
                        continue;
                    foreach (var member in type.GetMembers())
                    {
                        if (member.IsStatic)
                            continue;
                        var held = member is IFieldSymbol field ? field.Type : member is IPropertySymbol auto && IsAutoProperty(auto) ? auto.Type : null;
                        if (held == null)
                            continue;
                        if (IsLocalList(member, held) || HoldsData(held) || HoldsGodotAsset(held))
                            spelled.Add(member.Name);
                    }
                }
            }
            if (spelled.Count == 0)
                return;
            foreach (var tree in GameTrees(spelled))
            {
                var m = ModelOf(tree);
                foreach (var name in tree.All<SimpleNameSyntax>())
                {
                    // A method the simulation can reach, or what is in no method (a property's code)
                    if (!spelled.Contains(name.Identifier.ValueText) || UnreachedMethod(name, m, ReachedOnce()))
                        continue;
                    var symbol = m.GetSymbolInfo(name).Symbol;
                    var type = symbol is IFieldSymbol field ? field.Type : symbol is IPropertySymbol property && IsAutoProperty(property) ? property.Type : null;
                    if (type == null || symbol.IsStatic || !IsIdentity(symbol.ContainingType) || (!IsLocalList(symbol, type) && !HoldsData(type) && !HoldsGodotAsset(type)))
                        continue;
                    dataFields.Add(symbol);
                }
            }
        }

        // ---- What only a reference can say (PCS0535) ----

        // `null` where a data class goes, a data class compared, and a list asked which of its elements one is.
        string DataRefused(ExpressionSyntax e)
        {
            switch (e)
            {
                case LiteralExpressionSyntax literal when (literal.IsKind(SyntaxKind.NullLiteralExpression) || literal.IsKind(SyntaxKind.DefaultLiteralExpression))
                    && model.GetTypeInfo(e).ConvertedType is INamedTypeSymbol missing && IsDataClass(missing):
                    return NoNull(e, missing);
                case DefaultExpressionSyntax _ when model.GetTypeInfo(e).Type is INamedTypeSymbol missing && IsDataClass(missing):
                    return NoNull(e, missing);
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression):
                {
                    var compared = DataOf(b.Left) ?? DataOf(b.Right);
                    if (compared == null)
                        return null;
                    if (IsNull(b.Left) || IsNull(b.Right))
                        return AskedOfHanded(IsNull(b.Left) ? b.Right : b.Left) ?? AskedOfThere(IsNull(b.Left) ? b.Right : b.Left) ?? NoNull(b, compared);
                    if (IsSameAsked(compared)) // (the same object: Purr's `==` of two asks that)
                        return null;
                    return RefuseAt(b, "PCS0535", $"`{b}` can't compare `{compared.Name}` objects, because they're stored by value. Compare a field instead: `a.id {b.OperatorToken.Text} b.id`.");
                }
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.CoalesceExpression) && NoneTag(DataOf(b.Left)) == null && DataOf(b.Left) is INamedTypeSymbol either:
                    return NoNull(b, either);
                case AssignmentExpressionSyntax a when a.IsKind(SyntaxKind.CoalesceAssignmentExpression) && NoneTag(DataOf(a.Left)) == null && DataOf(a.Left) is INamedTypeSymbol filled:
                    return NoNull(a, filled);
                case ConditionalAccessExpressionSyntax asked when NoneTag(DataOf(asked.Expression)) == null && DataOf(asked.Expression) is INamedTypeSymbol may:
                    return NoNull(asked, may);
                case IsPatternExpressionSyntax pattern when NoneTag(DataOf(pattern.Expression)) == null && DataOf(pattern.Expression) is INamedTypeSymbol tested:
                    return AskedOfHanded(pattern.Expression) ?? AskedOfThere(pattern.Expression) ?? NoNull(pattern, tested);
                case InvocationExpressionSyntax call when call.Expression is MemberAccessExpressionSyntax on && (on.Name.Identifier.ValueText is "Contains" or "IndexOf" or "LastIndexOf" or "Remove")
                    && model.GetSymbolInfo(call).Symbol is IMethodSymbol found && IsCollection(found.ContainingType, "List") && found.Parameters.Length == 1
                    && found.ContainingType.TypeArguments[0] is INamedTypeSymbol element && IsDataClass(element):
                    if (IsSameAsked(element))
                        return null;
                    return RefuseAt(call, "PCS0535", $"`{on.Name.Identifier.ValueText}` can't find a `{element.Name}` object, because they're stored by value. Loop over `{on.Expression}` and compare a field, or store its index.");
                // What a method that tests its parameter is handed (Lowerer.ReadAs.There.cs)
                case InvocationExpressionSyntax call when AskedParameters().Count > 0 && call.ArgumentList.Arguments.Select(AskedArgument).FirstOrDefault(said => said != null) is string refused:
                    return refused;
                // The same asked of an array: `Array.IndexOf(waves, wave)`
                case InvocationExpressionSyntax call when model.GetSymbolInfo(call).Symbol is IMethodSymbol found && found.IsStatic && found.ContainingType?.SpecialType == SpecialType.System_Array
                    && (found.Name is "IndexOf" or "LastIndexOf") && call.ArgumentList.Arguments.Count >= 2
                    && model.GetTypeInfo(call.ArgumentList.Arguments[0].Expression).Type is IArrayTypeSymbol searched && searched.ElementType is INamedTypeSymbol element && IsDataClass(element):
                {
                    if (IsSameAsked(element))
                        return null;
                    string array = call.ArgumentList.Arguments[0].Expression.ToString();
                    return RefuseAt(call, "PCS0535", $"`Array.{found.Name}` can't find a `{element.Name}` object, because they're stored by value. Loop over `{array}` and compare a field, or store its index.");
                }
            }
            return null;
        }

        // Whether `==` and `Contains` ask of a class for the one object, and its objects are that here (Lowerer.Sharing.cs)
        bool IsSameAsked(INamedTypeSymbol type) => SayCopies && !ComparesByValue(type);

        INamedTypeSymbol DataOf(ExpressionSyntax e) =>
            !IsNull(e) && model.GetTypeInfo(e).Type is INamedTypeSymbol type && IsDataClass(type) ? type : null;

        // A test for `null` of what a method is handed to store, which is always there (Lowerer.Data.Handed.cs)
        string AskedOfHanded(ExpressionSyntax e) =>
            Strip(e) is IdentifierNameSyntax id && IsHandedOver(model.GetSymbolInfo(id).Symbol) && NoneTested(e, out bool holds) ? holds ? "true" : "false" : null;

        // The `map.Values` a search goes through, where that is what is tested, or what the local tested was given
        ExpressionSyntax SearchedValues(ExpressionSyntax tested)
        {
            var e = Strip(tested is ConditionalAccessExpressionSyntax asked ? asked.Expression : tested);
            if (e is IdentifierNameSyntax id && model.GetSymbolInfo(id).Symbol is ILocalSymbol local)
                e = BoundTo(local);
            if (!(e is InvocationExpressionSyntax))
                return null;
            while (e is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax on } call && IsLinq(model.GetSymbolInfo(call).Symbol as IMethodSymbol))
                e = Strip(on.Expression);
            return e is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Values" } } } values && IsCollection(model.GetTypeInfo(values.Expression).Type, "Dictionary") ? values : null;
        }

        string NoNull(SyntaxNode at, INamedTypeSymbol type)
        {
            // (A local a search gives that is then given what can't be named: said where it is, DataAssigned)
            var tested = (at as BinaryExpressionSyntax ?? at.Parent as BinaryExpressionSyntax) is BinaryExpressionSyntax either ? IsNull(either.Left) ? either.Right : either.Left : (at as IsPatternExpressionSyntax ?? at.Parent as IsPatternExpressionSyntax)?.Expression ?? at as ExpressionSyntax;
            if (IsChanged(type) && tested != null && Strip(tested) is IdentifierNameSyntax id && model.GetSymbolInfo(id).Symbol is ILocalSymbol local && Reassigned(local) && BoundTo(local) is ExpressionSyntax bound && FoundCall(bound) != null)
                return "default";
            // `var it = items.Find(...); items.Remove(it); if (it != null) spare.Add(it);`: taken out of its list before it is asked (Lowerer.ReadAs.Taken.cs)
            if (tested != null && Strip(tested) is IdentifierNameSyntax taken && model.GetSymbolInfo(taken).Symbol is ILocalSymbol own && Strip(BoundTo(own)) is IdentifierNameSyntax was && model.GetSymbolInfo(was).Symbol is ILocalSymbol named
                && FoundList(named, model) is ExpressionSyntax list && own.DeclaringSyntaxReferences[0].GetSyntax().FirstAncestorOrSelf<StatementSyntax>() is StatementSyntax line && NextLine(line) is StatementSyntax removes)
                return RefuseAt(at, "PCS0535", $"Check `{named.Name}` for `null` before it is taken out of `{list}`: `if ({named.Name} != null) {{ {Brief(removes)}; ... }}`.");
            // `var best = scores.Values.OrderBy(...).FirstOrDefault(); if (best == null) ...`: a list's search has a "none", and a dictionary's doesn't
            if (SearchedValues(tested) is ExpressionSyntax values)
                return RefuseAt(at, "PCS0535", $"A search of `{values}` can't give `null` in simulated code. Search a list of them: `var all = {values}.ToList();`, then use `all` where this search has `{values}`. To change the one it finds, search `{((MemberAccessExpressionSyntax)values).Expression}.Keys` instead, and change `{((MemberAccessExpressionSyntax)values).Expression}[key]`.");
            // `byRank[3] = null;` means the entry is gone, which a collection of values says by removing it
            if (at.Parent is AssignmentExpressionSyntax set && set.Right == at && set.IsKind(SyntaxKind.SimpleAssignmentExpression) && Strip(set.Left) is ElementAccessExpressionSyntax place
                && place.ArgumentList.Arguments.Count == 1 && model.GetTypeInfo(place.Expression).Type is INamedTypeSymbol held && (IsCollection(held, "Dictionary") || IsCollection(held, "List")))
            {
                string take = IsCollection(held, "Dictionary") ? $"To remove it, use `{place.Expression}.Remove({place.ArgumentList.Arguments[0].Expression});`"
                    : $"To remove it, use `{place.Expression}.RemoveAt({place.ArgumentList.Arguments[0].Expression});`";
                return RefuseAt(at, "PCS0535", $"`{type.Name}` is stored by value and can't be `null`. {take}. To mark it as unset, add `public bool has{type.Name};`.");
            }
            return RefuseAt(at, "PCS0535", $"`{type.Name}` is stored by value and can't be `null`. Add `public bool has{type.Name};`, or store an index with -1 for none.");
        }

        // A name nothing the code around `at` can name has: `wanted`, with a number where that's taken.
        string FreshName(SyntaxNode at, string wanted)
        {
            string name = wanted;
            var member = at.AncestorsAndSelf().OfType<MemberDeclarationSyntax>().First();
            // (nor a name a chain's loop has taken in the method: Lowerer.Linq.cs, `ChainName`)
            chainTaken.TryGetValue(member, out var chained);
            for (int n = 2; member.DescendantTokens().Any(t => t.IsKind(SyntaxKind.IdentifierToken) && t.ValueText == name)
                || model.LookupSymbols(at.SpanStart, name: name).Length > 0 || chained != null && chained.Contains(name); n++)
                name = wanted + n;
            return name;
        }
    }
}
