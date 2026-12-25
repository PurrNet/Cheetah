// What a match came to: `[MatchResult] static RaceResult result;` in a simulated class. The static is the match's as
// any other is (Identity.Statics), and its mark goes on to Purr, whose program gives the field as JSON when the match
// ends and from its replay. A match has one result, so a game marks one struct. What
// a mark can't do is said here, where C# has it, before purrc would.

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
        const string ResultMark = "MatchResult";

        // The member the game marks, once it is known to be right
        ISymbol matchResult;
        bool matchResultSet;

        // `[field: MatchResult]` on an auto-property puts the mark on the field C# makes for it
        static bool IsMatchResult(ISymbol member) =>
            Has(member, ResultMark) || member is IPropertySymbol property
                && property.ContainingType.GetMembers().OfType<IFieldSymbol>().Any(f => Same(f.AssociatedSymbol, property) && Has(f, ResultMark));

        // Every mark in the game, before its code is studied: the one that is right is kept whatever reads it
        void MatchResults()
        {
            ISymbol first = null;
            foreach (var tree in GameTrees(ResultMark, ResultMark + "Attribute"))
            {
                var m = ModelOf(tree);
                foreach (var member in tree.Declared<MemberDeclarationSyntax>().Where(d => d.AttributeLists.Count > 0))
                {
                    var marked = member switch
                    {
                        FieldDeclarationSyntax field => field.Declaration.Variables.Select(v => new KeyValuePair<SyntaxToken, ISymbol>(v.Identifier, m.GetDeclaredSymbol(v))),
                        PropertyDeclarationSyntax property => new[] { new KeyValuePair<SyntaxToken, ISymbol>(property.Identifier, m.GetDeclaredSymbol(property)) },
                        _ => Enumerable.Empty<KeyValuePair<SyntaxToken, ISymbol>>(),
                    };
                    foreach (var one in marked)
                    {
                        if (one.Value == null || !IsMatchResult(one.Value))
                            continue;
                        if (WhyNoResult(one.Value) is string why)
                            Report(one.Key, "PCS0612", why);
                        else if (first != null)
                            Report(one.Key, "PCS0612", $"A match has one result, and `{first.ContainingType.Name}.{first.Name}` is it ({Where(first)}). Put both in one struct and mark a static of that struct.");
                        else
                            first = one.Value;
                    }
                }
            }
            if (first == null)
                return;
            matchResult = first;
            if (IsIdentity(first.ContainingType))
                RecordOf(first.ContainingType).Kept.Add(first);
            else
                matchResultSet = true; // (a singleton's field, set through whatever is handed the singleton)
        }

        // Why a marked member can be no result, with what to write instead; null where it can
        static string WhyNoResult(ISymbol member)
        {
            var owner = member.ContainingType;
            var type = member is IFieldSymbol f ? f.Type : ((IPropertySymbol)member).Type;
            bool singleton = Implements(owner, "ISingleton");
            string said = Describe(type), line = $"`[MatchResult] static {said} {member.Name};`";
            if (!singleton && (!IsIdentity(owner) || owner.IsGenericType))
                return $"[MatchResult] does nothing in `{owner.Name}`, which is {(IsIdentity(owner) ? "a generic class" : "not part of the simulation")}. Move `{member.Name}` to a class that derives from SimulatedIdentity: {line}.";
            if (!singleton && !member.IsStatic)
                return $"Every `{owner.Name}` has its own `{member.Name}`, and a match has one result. Make it static: {line}.";
            if (IsLocalMember(member) || singleton && Has(owner, "Local"))
                return $"`{member.Name}` is [Local], so each machine has its own, and the result is the match's. Remove [Local].";
            if (!singleton && member is IPropertySymbol property && !ChangingStaticOfIdentity(property))
                return $"`{member.Name}` has code of its own, so it keeps no value. Mark a static field: {line}.";
            if (!singleton && (member is IFieldSymbol { IsConst: true } || IsReadOnlyStatic(member)))
                return $"`{member.Name}` can't be set, so it can't say what a match came to. Write {line}.";
            var held = type is INamedTypeSymbol { OriginalDefinition: { SpecialType: SpecialType.System_Nullable_T } } maybe ? maybe.TypeArguments[0] : type;
            if (!IsResultStruct(held))
                return $"[MatchResult] needs a struct of your own, and `{member.Name}` is `{said}`. Put it in one: `struct {owner.Name}Result {{ public {said} {member.Name}; }}`, then `[MatchResult] static {owner.Name}Result result;`.";
            if (ObjectIn(held, new HashSet<ITypeSymbol>(SymbolEqualityComparer.Default)) is KeyValuePair<ISymbol, ITypeSymbol> found)
                return $"`{found.Key.ContainingType.Name}.{found.Key.Name}` is an object of the match (`{Describe(found.Value)}`), which is gone when the match is over. Store its player (`PlayerID`), a number or a name instead.";
            return null;
        }

        // A struct the game declares, or a plain class of its own data, which the simulation keeps as one
        static bool IsResultStruct(ITypeSymbol type) =>
            type is INamedTypeSymbol named && named.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(named) && !IsPurrApi(named) && !IsMarked(named)
            && FamilyOf(named) == null && (named.TypeKind == TypeKind.Struct || IsDataClass(named));

        // The first field in a result that holds an object of the match, and what the object is
        static KeyValuePair<ISymbol, ITypeSymbol>? ObjectIn(ITypeSymbol type, HashSet<ITypeSymbol> seen)
        {
            if (!(type is INamedTypeSymbol named) || !seen.Add(type) || named.DeclaringSyntaxReferences.Length == 0)
                return null;
            foreach (var member in named.GetMembers().Where(member => !member.IsStatic))
            {
                var held = member is IFieldSymbol { IsImplicitlyDeclared: false } field ? field.Type : member is IPropertySymbol property && IsAutoProperty(property) ? property.Type : null;
                if (held == null)
                    continue;
                foreach (var part in PartsOf(held))
                {
                    if (IsReference(part) || IsPurr(part, "Entity"))
                        return new KeyValuePair<ISymbol, ITypeSymbol>(member, part);
                    if (ObjectIn(part, seen) is KeyValuePair<ISymbol, ITypeSymbol> inside)
                        return inside;
                }
            }
            return null;
        }

        // A type, or those a list, a map, a set or an array of it holds
        static IEnumerable<ITypeSymbol> PartsOf(ITypeSymbol type) => type switch
        {
            IArrayTypeSymbol array => PartsOf(array.ElementType),
            INamedTypeSymbol named when named.DeclaringSyntaxReferences.Length == 0 && named.TypeArguments.Length > 0 && !IsPurr(named, "Entity") => named.TypeArguments.SelectMany(PartsOf),
            _ => new[] { type },
        };

        // A use of a static by the simulation's code (MatchStatic): whether it is the result, set
        void ResultUsed(ExpressionSyntax at, ISymbol symbol)
        {
            if (matchResult == null || matchResultSet || !Same(symbol, matchResult))
                return;
            // (a place named by `ref`, and an object of a class kept as a value, may be changed through that name)
            matchResultSet = IsWritten(at) || ChangesPlace(at, model) || at.Parent is RefExpressionSyntax || StaticType(symbol).TypeKind == TypeKind.Class;
        }

        // Once every method was written: a result nothing sets would be its default in every match
        void MatchResultUnset()
        {
            if (matchResult == null || matchResultSet)
                return;
            var type = StaticType(matchResult);
            Report(matchResult.Locations[0], "PCS0612", $"No simulated code sets `{matchResult.Name}`, so every match would end with the same result. Set it before the match finishes, in a [Simulate] or [On<T>] method: "
                + $"`{matchResult.Name} = new {Describe(type).TrimEnd('?')} {{ ... }};`.");
        }
    }
}
