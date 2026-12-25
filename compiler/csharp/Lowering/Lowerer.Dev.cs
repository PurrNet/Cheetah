// What only a development build has: `[Dev]` on a method, a class, a struct or an enum. Purr has
// the same word, so a declaration lowers with `dev` before it and purr leaves it out of a release build; plain C# is
// emptied by the package's post-processor (IdentityWeaver.Dev.cs). What is said here, of simulated and plain code alike:
//
//   - PCS0599: what every build has uses what is [Dev], which would fail only as the release is built; an override
//     that is [Dev], which a release build would run emptied.

using System;
using System.Collections.Generic;
using System.Linq;
using System.Threading;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // "dev " while what is declared is [Dev] (Declare), for the lines that begin a declaration (Line)
        string devWord = "";

        internal static bool IsDev(ISymbol symbol)
        {
            if (symbol is IMethodSymbol { AssociatedSymbol: { } property })
                symbol = property;
            for (; symbol != null && !(symbol is INamespaceSymbol); symbol = symbol.ContainingSymbol)
                if (Attribute(symbol, "Dev") is AttributeData mark && IsPurr(mark.AttributeClass, "DevAttribute"))
                    return true;
            return false;
        }

        // ...as `<assembly>.identities.json` says it of a class or a command: a release's bake leaves them out
        static string DevKey(ISymbol symbol) => IsDev(symbol) ? ", \"dev\": true" : "";

        // A line outside every block begins a declaration where a word begins it, its attributes aside
        string DevLine(string text)
        {
            int at = 0;
            while (at < text.Length && text[at] == '[')
            {
                int depth = 0;
                bool quoted = false;
                for (; at < text.Length; at++)
                {
                    if (text[at] == '"' && text[at - 1] != '\\')
                        quoted = !quoted;
                    else if (!quoted && text[at] == '[')
                        depth++;
                    else if (!quoted && text[at] == ']' && --depth == 0)
                        break;
                }
                for (at++; at < text.Length && text[at] == ' ';)
                    at++;
            }
            return at < text.Length && char.IsLetter(text[at]) ? text.Insert(at, devWord) : text;
        }

        void DevRules()
        {
            foreach (var use in DevUses(compilation, GameTrees(), ModelOf, by => lowered.Contains(by.OriginalDefinition), cancel))
                Report(use.Key, "PCS0599", use.Value);
            // A simulated class under another, or of an interface, is one of those the simulation's code asks an entity
            // about (Identity.Inherit, Identity.Interfaces): code every build has, which would name this one
            foreach (var tree in GameTrees())
                foreach (var syntax in tree.Declared<ClassDeclarationSyntax>().Where(c => c.AttributeLists.Count > 0))
                {
                    if (!(ModelOf(tree).GetDeclaredSymbol(syntax) is INamedTypeSymbol type) || !Has(type, "Dev") || !IsIdentity(type))
                        continue;
                    var over = IsIdentity(type.BaseType) && type.BaseType.DeclaringSyntaxReferences.Length > 0 ? type.BaseType
                        : type.Interfaces.FirstOrDefault(i => i.DeclaringSyntaxReferences.Length > 0);
                    if (over != null && !IsDev(over))
                        Report(syntax.Identifier, "PCS0599", $"`{type.Name}` is [Dev], so it can't be {(over.TypeKind == TypeKind.Interface ? "an" : "a")} `{over.Name}`, which every build has. Put the [Dev] code in a class of its own on the same object, and get the `{over.Name}` with `GetComponent<{over.Name}>()`.");
                }
        }

        // Of an assembly with no simulated code, which is never lowered (a HUD's): asked of a copy, as the lowering is
        // (PurrAnalyzer.Analyze)
        public static IEnumerable<KeyValuePair<Location, string>> PlainDevUses(Compilation compilation, CancellationToken cancel)
        {
            var copy = compilation.Clone();
            return DevUses(copy, copy.SyntaxTrees, tree => copy.GetSemanticModel(tree), _ => false, cancel);
        }

        // Each use of what is [Dev] by what isn't, once for each pair of them
        internal static IEnumerable<KeyValuePair<Location, string>> DevUses(Compilation compilation, IEnumerable<SyntaxTree> trees, Func<SyntaxTree, CachedModel> modelOf,
            Func<ISymbol, bool> simulated, CancellationToken cancel)
        {
            if (compilation.GetTypeByMetadataName("PurrNet.Cheetah.DevAttribute") == null || EditorsOwn(compilation))
                yield break;
            var all = trees.ToList();
            var names = DevNames(compilation, all, cancel);
            if (names.Count == 0)
                yield break;
            foreach (var tree in all)
            {
                cancel.ThrowIfCancellationRequested();
                CachedModel m = null;
                var said = new HashSet<(ISymbol, ISymbol)>();
                foreach (var node in tree.AllOf<MethodDeclarationSyntax, SimpleNameSyntax>())
                {
                    if (node is MethodDeclarationSyntax over && over.AttributeLists.Count > 0 && over.Modifiers.Any(SyntaxKind.OverrideKeyword))
                    {
                        m ??= modelOf(tree);
                        if (m.GetDeclaredSymbol(over) is IMethodSymbol method && Has(method, "Dev") && !IsDev(method.ContainingType))
                            yield return new KeyValuePair<Location, string>(over.Identifier.GetLocation(),
                                $"`{method.Name}` is an override, so it can't be [Dev]: a release build would run it empty. Override it in every build, and call a [Dev] method from it in `#if UNITY_EDITOR || DEVELOPMENT_BUILD`, or mark the whole class [Dev].");
                        continue;
                    }
                    if (!(node is SimpleNameSyntax name) || !names.Contains(name.Identifier.ValueText) || InNameOf(name))
                        continue;
                    m ??= modelOf(tree);
                    var used = m.GetSymbolInfo(name).Symbol;
                    if (used is IMethodSymbol { ReducedFrom: { } extension })
                        used = extension;
                    if (used == null || used is INamespaceSymbol || used is ILocalSymbol || used is IParameterSymbol || used is ITypeParameterSymbol || !IsDev(used))
                        continue;
                    var by = Writer(name, m);
                    if (by == null || IsDev(by))
                        continue;
                    bool match = simulated(by);
                    if (!match && LeftOutOfRelease(name))
                        continue;
                    // What is marked: the class where the class is, so its members aren't each said
                    var marked = used;
                    while (!Has(marked, "Dev"))
                        marked = marked.ContainingSymbol;
                    if (!said.Add((by, marked.OriginalDefinition)))
                        continue;
                    string whose = by is INamedTypeSymbol ? "can't be built on it" : "can't use it";
                    yield return new KeyValuePair<Location, string>(name.GetLocation(),
                        $"`{marked.Name}` is [Dev], so `{by.Name}` {whose}: a release build doesn't have it. Mark `{by.Name}` [Dev] too"
                        + (match || by is INamedTypeSymbol || by is IFieldSymbol || by is IPropertySymbol ? "." : ", or put the line in `#if UNITY_EDITOR || DEVELOPMENT_BUILD`."));
                }
            }
        }

        // The editor's own assemblies and the tests, which no player has
        static bool EditorsOwn(Compilation compilation)
        {
            string name = compilation.AssemblyName ?? "";
            return name.EndsWith("Editor", StringComparison.Ordinal) || name.Contains(".Editor.") || name.Contains("-Editor-")
                || compilation.ReferencedAssemblyNames.Any(r => r.Name == "nunit.framework");
        }

        // The names of what is [Dev], and of a [Dev] type's members: the only words worth asking C# about
        static HashSet<string> DevNames(Compilation compilation, List<SyntaxTree> trees, CancellationToken cancel)
        {
            var names = new HashSet<string>(StringComparer.Ordinal);
            void Type(INamedTypeSymbol type)
            {
                if (Has(type, "Dev"))
                    names.Add(type.Name);
                foreach (var member in type.GetMembers())
                {
                    if (member is INamedTypeSymbol inner)
                        Type(inner);
                    else if (!member.IsImplicitlyDeclared && member.CanBeReferencedByName && (Has(member, "Dev") || IsDev(type)))
                        names.Add(member.Name);
                }
            }
            void Space(INamespaceSymbol space)
            {
                cancel.ThrowIfCancellationRequested();
                foreach (var member in space.GetMembers())
                {
                    if (member is INamespaceSymbol inner)
                        Space(inner);
                    else
                        Type((INamedTypeSymbol)member);
                }
            }
            // This assembly's own, where a file writes the attribute at all
            if (trees.Any(t => t.All<AttributeSyntax>().Any(a => a.Name.ToString() is string n && (n.EndsWith("Dev", StringComparison.Ordinal) || n.EndsWith("DevAttribute", StringComparison.Ordinal)))))
                Space(compilation.Assembly.GlobalNamespace);
            // ...and those of the game's other assemblies, which reference the API as this one does
            foreach (var assembly in compilation.SourceModule.ReferencedAssemblySymbols)
            {
                if (Array.IndexOf(GameCode.PackageAssemblies, assembly.Name) < 0
                    && assembly.Modules.Any(module => module.ReferencedAssemblies.Any(r => r.Name == "PurrNet.Cheetah.Api")))
                    Space(assembly.GlobalNamespace);
            }
            return names;
        }

        static bool InNameOf(SyntaxNode node) =>
            node.Ancestors().OfType<InvocationExpressionSyntax>().Any(call => call.Expression is IdentifierNameSyntax { Identifier: { ValueText: "nameof" } });

        // The member whose code or declaration a name is in, or the type whose bases it is among
        static ISymbol Writer(SyntaxNode at, CachedModel m)
        {
            for (var node = at.Parent; node != null; node = node.Parent)
            {
                if (node is VariableDeclaratorSyntax variable && node.Parent?.Parent is BaseFieldDeclarationSyntax)
                    return m.GetDeclaredSymbol(variable);
                if (node is BaseFieldDeclarationSyntax field)
                    return m.GetDeclaredSymbol(field.Declaration.Variables[0]);
                if (node is MemberDeclarationSyntax member && !(node is BaseNamespaceDeclarationSyntax))
                    return m.GetDeclaredSymbol(member);
            }
            return null; // A using's alias: what uses it is asked itself
        }

        // Whether a release build's compile leaves a line out: in an `#if` branch that is taken now and isn't with
        // neither UNITY_EDITOR nor DEVELOPMENT_BUILD defined
        static bool LeftOutOfRelease(SyntaxNode node)
        {
            var root = node.SyntaxTree.GetRoot();
            if (!root.ContainsDirectives)
                return false;
            var defined = new HashSet<string>(node.SyntaxTree.Options.PreprocessorSymbolNames.Where(s => s != "UNITY_EDITOR" && !s.StartsWith("UNITY_EDITOR_", StringComparison.Ordinal) && s != "DEVELOPMENT_BUILD"));
            var open = new Stack<bool>();
            for (var d = root.GetFirstDirective(); d != null && d.SpanStart < node.SpanStart; d = d.GetNextDirective())
            {
                switch (d)
                {
                    case IfDirectiveTriviaSyntax on:
                        open.Push(on.BranchTaken && !Holds(on.Condition, defined));
                        break;
                    case ElifDirectiveTriviaSyntax other when open.Count > 0:
                        open.Pop();
                        open.Push(other.BranchTaken && !Holds(other.Condition, defined));
                        break;
                    case ElseDirectiveTriviaSyntax _ when open.Count > 0:
                        open.Pop();
                        open.Push(false);
                        break;
                    case EndIfDirectiveTriviaSyntax _ when open.Count > 0:
                        open.Pop();
                        break;
                }
            }
            return open.Any(left => left);
        }

        static bool Holds(ExpressionSyntax condition, HashSet<string> defined) => condition switch
        {
            ParenthesizedExpressionSyntax inner => Holds(inner.Expression, defined),
            PrefixUnaryExpressionSyntax not => !Holds(not.Operand, defined),
            BinaryExpressionSyntax two => two.Kind() switch
            {
                SyntaxKind.LogicalAndExpression => Holds(two.Left, defined) && Holds(two.Right, defined),
                SyntaxKind.LogicalOrExpression => Holds(two.Left, defined) || Holds(two.Right, defined),
                SyntaxKind.EqualsExpression => Holds(two.Left, defined) == Holds(two.Right, defined),
                _ => Holds(two.Left, defined) != Holds(two.Right, defined),
            },
            LiteralExpressionSyntax literal => literal.IsKind(SyntaxKind.TrueLiteralExpression),
            IdentifierNameSyntax symbol => defined.Contains(symbol.Identifier.ValueText),
            _ => true,
        };
    }
}
