// A local or a parameter named with one of the simulation language's words (`component`, `parallel`, `@default`), read as
// one named `component_`: its name says nothing outside its method, so no line the lowering writes of it has to know.
// What keeps its name (a field, an enum's member) is written `@component` where it is declared or stands alone (Word).
// So is one with the name of a field its method reads past it (`void Set(int x) { this.x = x; }`): a value's method has
// no `this` in the simulation's language, where the field is `x` alone, and nor has a component's property. And so is a
// local of a lambda's own with the name of one around the lambda, whose lines can be written between those of the method.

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
        // A name as the simulation's language has it where it is declared, or stands alone. After a `.` it needs nothing.
        internal static string Word(string name) => PurrWords.Words.Contains(name) ? "@" + name : name;

        // A name the lowering makes up for a local: none of the language's (one that is a word only before another name does)
        static bool IsLanguages(string name) => PurrWords.Words.Contains(name) || PurrWords.Builtin.Contains(name) || PurrWords.Generic.Contains(name);

        // The name a node declares for its own method alone; none for another's
        static SyntaxToken LocalName(SyntaxNode node)
        {
            switch (node)
            {
                case ParameterSyntax p when !(p.Parent?.Parent is TypeDeclarationSyntax): // (a record's is its property's)
                    return p.Identifier;
                case VariableDeclaratorSyntax v when !(v.Parent?.Parent is BaseFieldDeclarationSyntax):
                    return v.Identifier;
                case ForEachStatementSyntax f:
                    return f.Identifier;
                case SingleVariableDesignationSyntax d:
                    return d.Identifier;
                case LocalFunctionStatementSyntax l:
                    return l.Identifier;
                case FromClauseSyntax from:
                    return from.Identifier;
                case LetClauseSyntax let:
                    return let.Identifier;
                default:
                    return default;
            }
        }

        // Whether a value's own method reads a field past the parameter or local `node` declares: `this.x`, of an `x`
        static bool HidesField(SyntaxNode node, string name)
        {
            var member = node.FirstAncestorOrSelf<MemberDeclarationSyntax>();
            // (a constructor only gives its parameters to fields: Lowerer.Small.cs)
            return member is not ConstructorDeclarationSyntax && member?.Parent is TypeDeclarationSyntax && MayHave(node.SyntaxTree, "this")
                && member.DescendantNodes().OfType<MemberAccessExpressionSyntax>().Any(m => Strip(m.Expression) is ThisExpressionSyntax && m.Name.Identifier.ValueText == name);
        }

        // Whether a local of a lambda's own, `kept` in `rows.ForEach(row => { var kept = row + 1; ... })`, has the name of one around it
        static bool HidesLocal(SyntaxNode node, string name, Func<CachedModel> m)
        {
            if (node is ParameterSyntax)
                return false; // (ChainName)
            foreach (var lambda in node.Ancestors().TakeWhile(a => !(a is MemberDeclarationSyntax)).OfType<AnonymousFunctionExpressionSyntax>())
                if (MayHaveOutside(lambda, name) && m().LookupSymbols(lambda.SpanStart, name: name).Any(s => s is ILocalSymbol || s is IParameterSymbol))
                    return true;
            return false;
        }

        // ...asked of the text first: whether the lambda's method declares the name anywhere but in the lambda
        static bool MayHaveOutside(SyntaxNode lambda, string name) =>
            lambda.FirstAncestorOrSelf<MemberDeclarationSyntax>()?.DescendantNodes(n => n != lambda).Any(n => LocalName(n).ValueText == name) == true;

        // What a value's name gives the part it is of a tuple (`hp` of `(hp, 2)`), written out, as another name wouldn't give it
        static string NameGiven(IdentifierNameSyntax id, CachedModel m)
        {
            string name = id.Identifier.ValueText;
            return id.Parent is ArgumentSyntax { NameColon: null, Parent: TupleExpressionSyntax tuple } part && !(tuple.Parent is AssignmentExpressionSyntax set && set.Left == tuple)
                && m.GetTypeInfo(tuple).Type is INamedTypeSymbol { IsTupleType: true } whole && whole.TupleElements[tuple.Arguments.IndexOf(part)].Name == name ? name + ": " : "";
        }

        static SentMessages WordsAsNames(Reading reading)
        {
            var (compilation, cancel) = (reading.Compilation, reading.Cancel);
            Dictionary<ISymbol, string> named = null;
            Lowerer planner = null;
            foreach (var tree in compilation.SyntaxTrees.Where(tree => !IsShownTree(tree)))
                foreach (var node in tree.AllOf<ParameterSyntax, VariableDeclaratorSyntax, ForEachStatementSyntax, SingleVariableDesignationSyntax, LocalFunctionStatementSyntax>()
                    .Concat(tree.AllOf<FromClauseSyntax, LetClauseSyntax>()))
                {
                    string name = LocalName(node).ValueText;
                    if (name == null)
                        continue;
                    bool hides = !PurrWords.Words.Contains(name), local = hides && !HidesField(node, name);
                    if (local && !HidesLocal(node, name, () => (planner ??= reading.Planner()).ModelOf(tree)) || !reading.MayRun(node))
                        continue;
                    planner ??= reading.Planner();
                    // (an identity's method names its component: `hero.x`)
                    if (!(planner.ModelOf(tree).GetDeclaredSymbol(node) is ISymbol symbol) || hides && !local && IsIdentity(symbol.ContainingType) && node.FirstAncestorOrSelf<BasePropertyDeclarationSyntax>() == null)
                        continue;
                    string other = name + "_";
                    for (int n = 2; MayHave(tree, other); n++)
                        other = name + "_" + n;
                    (named ??= new Dictionary<ISymbol, string>(SymbolEqualityComparer.Default))[symbol] = other;
                }
            if (named == null)
                return null;
            var rewrites = new Dictionary<SyntaxTree, List<Rewrite>>();
            var words = named.Keys.Select(s => s.Name).Distinct().ToList();
            foreach (var tree in compilation.SyntaxTrees)
            {
                cancel.ThrowIfCancellationRequested();
                if (IsShownTree(tree) || !MayHaveAny(tree, words))
                    continue;
                var m = planner.ModelOf(tree);
                foreach (var node in tree.All())
                {
                    if (LocalName(node) is { RawKind: not 0 } declared && words.Contains(declared.ValueText) && m.GetDeclaredSymbol(node) is ISymbol own && named.TryGetValue(own, out var its))
                        Add(rewrites, tree, new Rewrite(declared.Span).Write(its, declared.Span));
                    if (!(node is IdentifierNameSyntax id) || !words.Contains(id.Identifier.ValueText) || !(m.GetSymbolInfo(id).Symbol is ISymbol used) || !named.TryGetValue(used, out its))
                        continue;
                    // (`nameof(component)` is the text it was)
                    if (id.Parent is ArgumentSyntax { Parent: ArgumentListSyntax { Parent: InvocationExpressionSyntax { Expression: IdentifierNameSyntax { Identifier: { ValueText: "nameof" } } } text } }
                        && m.GetConstantValue(text) is { HasValue: true, Value: string said })
                        Add(rewrites, tree, new Rewrite(text.Span).Write(SymbolDisplay.FormatLiteral(said, quote: true), text.Span));
                    else
                        Add(rewrites, tree, new Rewrite(id.Span).Write(NameGiven(id, m) + its, id.Span));
                }
            }
            return Rewritten(compilation, rewrites, cancel);
        }
    }
}
