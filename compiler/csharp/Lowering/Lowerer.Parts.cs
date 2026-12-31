// A type the game writes in several parts (`partial struct Purse`, what it keeps in one file and what it does in another),
// which is one in Purr. What it keeps is in the order the game's files are read in (Lowerer.Order.cs), never the one that a
// compile was handed them in: every machine that builds the game lays it out alike. And of a struct in parts, the methods,
// properties and operators are written once the match's code names them, as a class's methods are: a part of it can be plain
// C#'s own, or one that a tool writes, full of .NET.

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
                : member is IMethodSymbol method && !IsBodiless(method) && (method.MethodKind == MethodKind.UserDefinedOperator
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

        // Whether a struct is written without `method`: a partial one, but for what the match asks of it by its name
        bool IsPartial(MethodDeclarationSyntax method, string kind) =>
            method.Modifiers.Any(SyntaxKind.PartialKeyword) && !IsAskedByName((IMethodSymbol)ModelOf(method.SyntaxTree).GetDeclaredSymbol(method), kind);

        // One that has no body in any part
        static bool IsBodiless(IMethodSymbol method) =>
            !IsHalf(method) && method.DeclaringSyntaxReferences.Length == 1 && method.DeclaringSyntaxReferences[0].GetSyntax() is MethodDeclarationSyntax { Body: null, ExpressionBody: null } written
            && written.Modifiers.Any(SyntaxKind.PartialKeyword);

        HashSet<SyntaxNode> callsLeftOut;
        HashSet<ISymbol> namedLeftOut;

        // The calls that C# leaves out, each with what it's handed and what it's called on: `Changed(Next());` of a method with
        // no body. The study reads nothing of them: for `Changed(GetComponent<Health>());` no Health is needed
        HashSet<SyntaxNode> CallsLeftOut()
        {
            if (callsLeftOut != null)
                return callsLeftOut;
            if (basis != null)
            {
                callsLeftOut = basis.CallsLeftOut();
                namedLeftOut = basis.namedLeftOut;
                return callsLeftOut;
            }
            callsLeftOut = new HashSet<SyntaxNode>();
            namedLeftOut = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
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
                        while (call.Parent is ConditionalAccessExpressionSyntax)
                            call = call.Parent;
                        callsLeftOut.Add(call);
                        namedLeftOut.UnionWith(call.Under<IdentifierNameSyntax>().Select(name => use.Value.GetSymbolInfo(name).Symbol).OfType<ILocalSymbol>());
                    }
                }
            }
            return callsLeftOut;
        }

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

        // C# has a local read by such a call, and purrc says of one that no line reads that it's never used. So a line of its own
        // reads it, `_ = died;`, right after the one that declares it: `bool died = false; if (hp <= 0) died = true; Killed(died);`
        void ReadLeftOut(ILocalSymbol local, int depth)
        {
            if (CallsLeftOut().Count > 0 && namedLeftOut.Contains(local))
                Beside(depth, "_ = " + local.Name + ";");
        }

        // ...of a statement whose lines are those written since `from`, where one of them declares it with a value: a component
        // looked up is no local in Purr, nor is a list another name of the one it's taken from. An object that is one of a list's is
        // the number of its place there (`foundAt`), and a Transform3D is two (`at_origin`, `at_turn`)
        void ReadLeftOut(StatementSyntax s, int from, int depth)
        {
            if (!(s is LocalDeclarationStatementSyntax { IsConst: false } made) || CallsLeftOut().Count == 0)
                return;
            foreach (var local in made.Declaration.Variables.Select(v => model.GetDeclaredSymbol(v)).OfType<ILocalSymbol>().Where(namedLeftOut.Contains))
            {
                var lines = (capture != null ? capture.Skip(from).Where(line => line.Depth == depth).Select(line => line.Text)
                    : output.ToString(from, output.Length - from).Split('\n').Where(line => line.Length > depth * 4 && line[depth * 4] != ' ').Select(line => line.Substring(depth * 4))).ToList();
                foreach (var name in lines.Select(line => Regex.Match(line, @"^(?!(?:else|return)\b)\w[\w.<>\[\],? ]* (" + Regex.Escape(local.Name) + @"(?:At|_\w+)?) = ")).Where(its => its.Success).Select(its => its.Groups[1].Value).Distinct())
                    if (!lines.Contains("_ = " + name + ";"))
                        Beside(depth, "_ = " + name + ";");
            }
        }

        // Where the next line goes
        int LinesEnd => capture?.Count ?? output.Length;

        // What is written of such a call: a line that reads each local it names which another line declares in its middle, where that
        // has a value by then. And those it declares itself, which C# has, with no value: `Got(Next(out int left)); left = 3;`
        void WithoutCall(ExpressionStatementSyntax call, int depth)
        {
            SayLeftOut(call.Expression);
            foreach (var made in call.DescendantNodes().OfType<SingleVariableDesignationSyntax>())
                if (model.GetDeclaredSymbol(made) is ILocalSymbol own && !NeverNamed(own))
                    Beside(depth, (mutableLocals.Contains(own) ? "mut " : "") + TypeOf(own, own.Type, made) + " " + own.Name + ";");
            ImmutableArray<ISymbol> assigned = default;
            foreach (var name in call.Under<IdentifierNameSyntax>().GroupBy(name => name.Identifier.ValueText).Select(same => same.First()))
            {
                if (!(model.GetSymbolInfo(name).Symbol is ILocalSymbol local) || !IsNamedInLine(local) || call.Span.Contains(local.Locations[0].SourceSpan))
                    continue;
                if (assigned.IsDefault)
                    assigned = ((SemanticModel)model).AnalyzeDataFlow(call).DefinitelyAssignedOnEntry;
                if (assigned.Contains(local, SymbolEqualityComparer.Default) && Expression(name) == RowName(local))
                    Beside(depth, "_ = " + RowName(local) + ";");
            }
        }

        // `out int left` and `is int left`, but where only such calls name it, which is `out _` in Purr: not what a tuple is taken apart
        // into, nor what a `case` names, which have a line each. And a loop's `int i = 0`, where its test doesn't read it
        bool IsNamedInLine(ILocalSymbol local) => local.DeclaringSyntaxReferences[0].GetSyntax() switch
        {
            SingleVariableDesignationSyntax its => !(its.Parent is ParenthesizedVariableDesignationSyntax or DeclarationExpressionSyntax { Parent: ArgumentSyntax { Parent: TupleExpressionSyntax } })
                && its.FirstAncestorOrSelf<CasePatternSwitchLabelSyntax>() == null && !NeverNamed(local),
            VariableDeclaratorSyntax { Parent: VariableDeclarationSyntax { Variables: { Count: 1 }, Parent: ForStatementSyntax { Incrementors: { Count: < 2 }, Condition: var test } } } =>
                test == null || !test.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>().Any(name => name.Identifier.ValueText == local.Name),
            _ => false,
        };
    }
}
