// A type the game writes in several parts (`partial struct Purse`, what it keeps in one file and what it does in another),
// which is one in Purr. What it keeps is in the order the game's files are read in (Lowerer.Order.cs), never the one that a
// compile was handed them in: every machine that builds the game lays it out alike. And of a struct in parts, the methods,
// properties and operators are written once the match's code names them, as a class's methods are: a part of it can be plain
// C#'s own, or one that a tool writes, full of .NET.

using System;
using System.Collections.Generic;
using System.Collections.Immutable;
using System.Linq;
using System.Text.RegularExpressions;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        static bool InParts(INamedTypeSymbol type) => type.DeclaringSyntaxReferences.Length > 1;

        List<TypeDeclarationSyntax> DeclarationsInOrder(INamedTypeSymbol type) =>
            type.DeclaringSyntaxReferences.OrderBy(part => PlaceOf(part.SyntaxTree)).ThenBy(part => part.Span.Start).Select(part => part.GetSyntax()).OfType<TypeDeclarationSyntax>().ToList();

        IEnumerable<ISymbol> MembersInOrder(INamedTypeSymbol type) =>
            !InParts(type) ? (IEnumerable<ISymbol>)type.GetMembers()
                : type.GetMembers().OrderBy(member => PlaceOf(member.Locations.FirstOrDefault()?.SourceTree)).ThenBy(member => member.Locations.FirstOrDefault()?.SourceSpan.Start ?? 0);

        Dictionary<SyntaxTree, int> places;

        // Where a file comes among the game's
        int PlaceOf(SyntaxTree file)
        {
            places ??= trees.Select((tree, at) => new KeyValuePair<SyntaxTree, int>(tree, at)).ToDictionary(one => one.Key, one => one.Value);
            return file != null && places.TryGetValue(file, out int at) ? at : -1;
        }

        // The same order for what is worked out of the compile alone, which the project's folder isn't known to: by the files'
        // whole paths, folder by folder, as ComparePaths has them (a closed hierarchy's classes: Lowerer.Values.Hierarchy.cs)
        static readonly Comparer<SyntaxReference> ByPlace = Comparer<SyntaxReference>.Create((a, b) =>
        {
            int path = ComparePaths(a.SyntaxTree.FilePath.Replace('\\', '/'), b.SyntaxTree.FilePath.Replace('\\', '/'));
            return path != 0 ? path : a.Span.Start.CompareTo(b.Span.Start);
        });

        static IEnumerable<SyntaxReference> PartsByPlace(INamedTypeSymbol type) => type.DeclaringSyntaxReferences.OrderBy(part => part, ByPlace);

        static IEnumerable<ISymbol> MembersByPlace(INamedTypeSymbol type) =>
            !InParts(type) ? (IEnumerable<ISymbol>)type.GetMembers()
                : type.GetMembers().Where(member => member.DeclaringSyntaxReferences.Length > 0).OrderBy(member => member.DeclaringSyntaxReferences[0], ByPlace);

        // Whether `member` is written once the match's code names it
        bool IsOnDemand(ISymbol member) =>
            member?.ContainingType is INamedTypeSymbol { TypeKind: TypeKind.Struct } type && InParts(type) && !IsGenerated(type)
            && (member is IPropertySymbol { IsStatic: false, IsIndexer: false } property ? !IsAutoProperty(property)
                : member is IMethodSymbol method && (!IsBodiless(method) || IsCalled(method)) && (method.MethodKind == MethodKind.UserDefinedOperator
                    || method.MethodKind == MethodKind.Ordinary && !method.IsStatic && !IsObjectOverride(method) && !IsAskedByName(method, Kind(type))));

        // The other of two operators that go together, in C# as in Purr: `>` beside `<`
        static IMethodSymbol PairOf(IMethodSymbol method)
        {
            string other = method.Name switch
            {
                WellKnownMemberNames.EqualityOperatorName => WellKnownMemberNames.InequalityOperatorName,
                WellKnownMemberNames.InequalityOperatorName => WellKnownMemberNames.EqualityOperatorName,
                WellKnownMemberNames.LessThanOperatorName => WellKnownMemberNames.GreaterThanOperatorName,
                WellKnownMemberNames.GreaterThanOperatorName => WellKnownMemberNames.LessThanOperatorName,
                WellKnownMemberNames.LessThanOrEqualOperatorName => WellKnownMemberNames.GreaterThanOrEqualOperatorName,
                WellKnownMemberNames.GreaterThanOrEqualOperatorName => WellKnownMemberNames.LessThanOrEqualOperatorName,
                _ => null,
            };
            return other == null ? null : method.ContainingType.GetMembers(other).OfType<IMethodSymbol>()
                .FirstOrDefault(one => one.Parameters.Select(p => p.Type).SequenceEqual(method.Parameters.Select(p => p.Type), SymbolEqualityComparer.Default));
        }

        // What the match itself asks of an input
        static bool IsAskedOfInput(IMethodSymbol method, string kind) =>
            kind == "input" && (method.Name == "Sample" || method.Name == "Sanitize" || method.Name == "Extrapolate"
                || method.Name == "Predict" && method.ReturnsVoid && method.Parameters.Length == 0); // Its old name, which purrc refuses with the new one

        // ...and of a struct or a component, though no line of the game's names it: how a view blends two ticks' values is purrc's to find
        static bool IsAskedByName(IMethodSymbol method, string kind) =>
            IsAskedOfInput(method, kind) || method.Name == "Interpolate" && !method.IsStatic && kind is "struct" or "component";

        // Asks for what `code` names of the structs in parts
        void ReachParts(SyntaxNode code)
        {
            if (!AnyInParts())
                return;
            foreach (var named in code.DescendantNodesAndSelf().OfType<ExpressionSyntax>())
            {
                var symbol = model.GetSymbolInfo(named).Symbol;
                if (symbol == null || InViewLambda(named, model))
                    continue;
                if (Definition(symbol) is ISymbol member && IsOnDemand(member))
                    Reach(member);
                if (symbol is IMethodSymbol { IsGenericMethod: true } generic)
                    ReachCompared(generic.TypeParameters, generic.TypeArguments);
            }
        }

        // ...and for the `<` of one that a generic method or struct is given, which Purr compares by: of `Best(prices)`, where that
        // is a `T Best<T>(List<T> all) where T : IComparable<T>`, and of a `Podium<Price>` (Lowerer.Types.cs)
        void ReachCompared(ImmutableArray<ITypeParameterSymbol> asks, ImmutableArray<ITypeSymbol> given)
        {
            if (given.Length == 0 || !AnyInParts())
                return;
            foreach (var less in asks.Zip(given, (its, type) => its.ConstraintTypes.Length == 0 ? null : type.OriginalDefinition as INamedTypeSymbol)
                .Where(type => type != null).SelectMany(type => type.GetMembers(WellKnownMemberNames.LessThanOperatorName)).Where(IsOnDemand))
                Reach(less);
        }

        bool? anyInParts;

        // Whether the game has such a struct: where it has none, no line is looked at
        bool AnyInParts() => anyInParts ??= basis != null ? basis.AnyInParts() : GameTrees().Any(tree => tree.All<StructDeclarationSyntax>().Any(part =>
            part.Modifiers.Any(SyntaxKind.PartialKeyword) && ModelOf(tree).GetDeclaredSymbol(part) is INamedTypeSymbol type && InParts(type)));

        // ---- Partial methods ----

        // One with its body in another place is two symbols, and what names it names the one with none, which would do nothing here
        static bool IsHalf(IMethodSymbol method) => method.OriginalDefinition.PartialImplementationPart != null;

        void HalfRefused(IMethodSymbol method) =>
            Report(method.Locations[0], "PCS0200", $"Simulated code can't use `{method.Name}`, which is a `partial` method. Write it in one place, without `partial`.");

        // Whether a struct is written without `method`: a partial one, but for what the match asks of it by its name, and one with
        // no body that a call of it is written of
        bool IsPartial(MethodDeclarationSyntax method, string kind) =>
            method.Modifiers.Any(SyntaxKind.PartialKeyword) && ModelOf(method.SyntaxTree).GetDeclaredSymbol(method) is IMethodSymbol symbol && !IsAskedByName(symbol, kind) && !IsCalled(symbol);

        // One that has no body in any part
        static bool IsBodiless(IMethodSymbol method) =>
            !IsHalf(method) && method.DeclaringSyntaxReferences.Length == 1 && method.DeclaringSyntaxReferences[0].GetSyntax() is MethodDeclarationSyntax { Body: null, ExpressionBody: null } written
            && written.Modifiers.Any(SyntaxKind.PartialKeyword);

        HashSet<SyntaxNode> callsLeftOut;
        HashSet<ISymbol> bodilessCalled;

        // The calls that C# leaves out, each with what it's handed and what it's called on: `Changed(Next());` of a method with
        // no body. The study reads nothing of them: for `Changed(GetComponent<Health>());` no Health is needed. One that does
        // nothing anyway, `Changed(hp);`, is a call like any other, of a method that does nothing: but not in a game where a class
        // derives from another, as a call is written there for the body that each class has (Identity.Inherit), and none has one
        HashSet<SyntaxNode> CallsLeftOut()
        {
            if (callsLeftOut != null)
                return callsLeftOut;
            if (basis != null)
            {
                callsLeftOut = basis.CallsLeftOut();
                bodilessCalled = basis.bodilessCalled;
                return callsLeftOut;
            }
            callsLeftOut = new HashSet<SyntaxNode>();
            bodilessCalled = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            foreach (var tree in GameTrees())
            {
                foreach (var written in tree.Declared<MethodDeclarationSyntax>())
                {
                    if (written.Body != null || !written.Modifiers.Any(SyntaxKind.PartialKeyword) || !(ModelOf(tree).GetDeclaredSymbol(written) is IMethodSymbol method) || !IsBodiless(method))
                        continue;
                    foreach (var use in UsesOf(method))
                    {
                        SyntaxNode call = use.Key.FirstAncestorOrSelf<InvocationExpressionSyntax>();
                        if (call == null || !Same(Definition(use.Value.GetSymbolInfo(call).Symbol), method))
                            continue;
                        if (!Inherits && !InProperty(call, use.Value) && OnlyHandsOver((InvocationExpressionSyntax)call, method, use.Value))
                        {
                            bodilessCalled.Add(method);
                            continue;
                        }
                        while (call.Parent is ConditionalAccessExpressionSyntax)
                            call = call.Parent;
                        callsLeftOut.Add(call);
                    }
                }
            }
            return callsLeftOut;
        }

        // Whether such a call hands over what is there already and does nothing else, so that it's the same whether it's made or not:
        // it runs none of the game's code, changes and declares nothing, and each local it names has a value by then. Not one that is
        // handed an object, `Met(other);`: what that goes as is worked out by the World or the entity itself, which the code around
        // may have no other use for, and so not have. Nor one handed `null` or a struct's own `this`, nor one of a method of a data class
        // that others derive from (Lowerer.Values.Hierarchy.cs): none of them can be written
        bool OnlyHandsOver(InvocationExpressionSyntax call, IMethodSymbol method, CachedModel m)
        {
            if (method.IsGenericMethod || FamilyOf(method.ContainingType) != null || method.Parameters.Any(p => p.RefKind != RefKind.None || p.IsParams)
                || !(call.Expression is IdentifierNameSyntax || call.Expression is MemberAccessExpressionSyntax on && (on.Expression is ThisExpressionSyntax || m.GetSymbolInfo(on.Expression).Symbol is INamedTypeSymbol)))
                return false;
            var locals = new List<ISymbol>();
            foreach (var given in call.ArgumentList.Arguments.Select(argument => argument.Expression))
            {
                var type = m.GetTypeInfo(given);
                if (type.Type == null || Strip(given) is ThisExpressionSyntax || !Same(type.Type, type.ConvertedType) && !(type.Type.IsValueType && type.ConvertedType?.IsValueType == true))
                    return false;
                if (type.ConvertedType is { IsReferenceType: true } of && of.SpecialType != SpecialType.System_String && !IsShared(of))
                    return false;
                foreach (var node in given.DescendantNodesAndSelf(within => !(within is InvocationExpressionSyntax named && IsNameOf(named))))
                {
                    if (node is VariableDesignationSyntax || node is AnonymousFunctionExpressionSyntax || !(node is InvocationExpressionSyntax) && IsEffect(node) || SaysMore(node, m)
                            || node is ExpressionSyntax part && m.GetConversion(part) is { IsUserDefined: true, MethodSymbol: { DeclaringSyntaxReferences: { Length: > 0 } } })
                        return false;
                    var symbol = m.GetSymbolInfo(node).Symbol;
                    switch (symbol)
                    {
                        case IMethodSymbol { MethodKind: MethodKind.Constructor } made when made.ContainingType.IsReferenceType || made.DeclaringSyntaxReferences.Length > 0:
                        case IMethodSymbol { MethodKind: MethodKind.UserDefinedOperator or MethodKind.Conversion } own when own.DeclaringSyntaxReferences.Length > 0:
                        case IMethodSymbol { MethodKind: MethodKind.Ordinary or MethodKind.ReducedExtension or MethodKind.LocalFunction or MethodKind.DelegateInvoke } asked when !asked.IsStatic || !IsQuiet(asked):
                        case IPropertySymbol its when its.DeclaringSyntaxReferences.Length > 0 ? !IsAutoProperty(its) : its.ContainingType.Name == "Random" || its.Name.IndexOf("andom", StringComparison.Ordinal) >= 0:
                            return false;
                        case ILocalSymbol { IsConst: false } or IParameterSymbol { RefKind: RefKind.Out }:
                            locals.Add(symbol);
                            break;
                    }
                }
            }
            return locals.Count == 0 || locals.All(((SemanticModel)m).AnalyzeDataFlow(call).DefinitelyAssignedOnEntry.Contains);
        }

        // Whether a text is made with something that isn't a number or a text, which a ToString of the game's own may say: `$"{gold}"`
        static bool SaysMore(SyntaxNode text, CachedModel m) => text switch
        {
            InterpolationSyntax said => !IsNumberOrText(m.GetTypeInfo(said.Expression).Type),
            BinaryExpressionSyntax both => IsText(m.GetTypeInfo(both).Type) && !(IsNumberOrText(m.GetTypeInfo(both.Left).Type) && IsNumberOrText(m.GetTypeInfo(both.Right).Type)),
            _ => false,
        };

        // Whether code is in a property with a `set`, which can call no method: one with a `get` alone is a function (Identity.Properties)
        static bool InProperty(SyntaxNode code, CachedModel m) =>
            code.FirstAncestorOrSelf<PropertyDeclarationSyntax>() is PropertyDeclarationSyntax syntax && m.GetDeclaredSymbol(syntax) is IPropertySymbol property && property.SetMethod != null && HasCode(property);

        // Whether a method with no body has calls that are written, and so is written itself
        bool IsCalled(IMethodSymbol method) => CallsLeftOut() != null && bodilessCalled.Contains(method);

        bool IsLeftOut(ExpressionSyntax call) => CallsLeftOut().Contains(call);

        // ...which is said of it where it would have been written: nothing in it is lost (Lowerer.Lost.cs)
        void SayLeftOut(ExpressionSyntax call)
        {
            const string why = "C# leaves out a call of a `partial` method with no body, and what it's handed";
            if (telling == call || call.Parent is ExpressionStatementSyntax line && telling == line)
                Because(why, whole: true);
            else
                LeftOut(call, why);
        }

        // Of a loop's starts or its steps, those that C# runs
        IEnumerable<ExpressionSyntax> WithoutLeftOut(IEnumerable<ExpressionSyntax> steps)
        {
            foreach (var step in steps)
                if (IsLeftOut(step))
                    SayLeftOut(step);
                else
                    yield return step;
        }

        // Whether a name is only there for such a call
        bool InCallLeftOut(SyntaxNode name) => CallsLeftOut().Count > 0 && name.Ancestors().Any(CallsLeftOut().Contains);

        // Whether code that C# doesn't leave out reads a local or a parameter, and not only sets it or a part of it
        bool IsReadBesides(ISymbol symbol, SyntaxNode body)
        {
            var set = new HashSet<SyntaxNode>(Writes(body).Select(target => (SyntaxNode)Root(target)));
            return body.Under<IdentifierNameSyntax>().Any(name => name.Identifier.ValueText == symbol.Name && !set.Contains(name) && !InCallLeftOut(name) && Same(model.GetSymbolInfo(name).Symbol, symbol));
        }

        // Whether a line around one at `depth` declares a local by this name: `int was = hp;`, `Entity other = touched.otherPart;`,
        // `Got(out int left);`. Many a local of C# is none in the match: another name for a place, this machine's own, or in parts
        bool IsDeclared(string name, int depth)
        {
            const string type = @"(?:mut )?[\w.]+(?:<[^()=]*>)?[\w\[\]?]* ";
            var declares = new Regex(@"^(?!else )" + type + Regex.Escape(name) + @" = |\bout " + type + Regex.Escape(name) + "[,)]");
            string text = output.ToString();
            // (a blank line parts two functions, and never is in one)
            var lines = text.Substring(text.LastIndexOf("\n\n", StringComparison.Ordinal) + 1).Split('\n').Where(line => line != "")
                .Select(line => (Depth: (line.Length - line.TrimStart(' ').Length) / 4, Text: line.TrimStart(' ')));
            if (capture != null)
                lines = lines.Concat(capture.Select(line => (line.Depth, line.Text)));
            foreach (var (at, line) in lines.Reverse())
            {
                if (at > depth) // in a block that's over
                    continue;
                if (declares.IsMatch(line))
                    return true;
                depth = at;
            }
            return false;
        }

        // What is written of such a call: the names it declares, which the code around it has too, with no value:
        // `Got(Next(out int left)); left = 3;`. And the locals it names are read, as for C#, or purrc would say that `was` is
        // never used: `int was = hp; hp = value; Changed(was);`. So are the objects and touches a hook or a command is handed,
        // `Entity other = touched.otherPart;`, and a parameter the code changes, which are locals too
        void WithoutCall(ExpressionSyntax call, int depth)
        {
            SayLeftOut(call);
            var function = ((SemanticModel)model).GetEnclosingSymbol(call.SpanStart);
            var body = call.Ancestors().First(at => at is MemberDeclarationSyntax || at is LocalFunctionStatementSyntax || at is AnonymousFunctionExpressionSyntax);
            var set = ((SemanticModel)model).AnalyzeDataFlow(call).DefinitelyAssignedOnEntry;
            var seen = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            foreach (var name in call.DescendantNodes().OfType<IdentifierNameSyntax>())
            {
                var symbol = model.GetSymbolInfo(name).Symbol;
                if (!(symbol is ILocalSymbol local && (local.IsConst || set.Contains(local)) || symbol is IParameterSymbol { RefKind: RefKind.None })
                        || !Same(symbol.ContainingSymbol, function) || !seen.Add(symbol) || !IsDeclared(RowName(symbol), depth))
                    continue;
                // (of a list its count is, as it would be copied. One of the game's own structs or classes may have lists, so not
                // where other code reads it anyway)
                var type = model.GetTypeInfo(name).Type;
                if (type.DeclaringSyntaxReferences.Length > 0 && type.TypeKind != TypeKind.Enum && IsReadBesides(symbol, body))
                    continue;
                Beside(depth, "_ = " + RowName(symbol) + (!IsShared(type) && !(type.Name is "KeyCollection" or "ValueCollection") ? "" : type is IArrayTypeSymbol { Rank: > 1 } || IsQueue(type) || IsStack(type) ? ".items.count" : ".count") + ";");
            }
            foreach (var made in call.DescendantNodes().OfType<SingleVariableDesignationSyntax>())
                if (model.GetDeclaredSymbol(made) is ILocalSymbol own && ScopeOf(own).Under<IdentifierNameSyntax>().Any(name => !call.Span.Contains(name.Span) && name.Identifier.ValueText == own.Name && Same(model.GetSymbolInfo(name).Symbol, own)))
                    Beside(depth, (mutableLocals.Contains(own) ? "mut " : "") + TypeOf(own, own.Type, made) + " " + own.Name + ";");
        }
    }
}
