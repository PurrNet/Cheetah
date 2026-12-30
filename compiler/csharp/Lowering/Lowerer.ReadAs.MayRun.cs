// Which plain C# the read passes leave alone. A pass that changes a file gives the lowering another compilation, in
// which every class of the game is declared and every line bound again: worth it for code the simulation runs, and a
// second lost at each save for a menu's `goto case` in a big game. So a pass asks of plain code whether the simulation
// may run it, from the code back to who names it. The careful side: what can't be told may run

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        internal sealed partial class Reading
        {
            HashSet<SyntaxTree> simulatedFiles;                                        // Those that declare simulated code
            readonly HashSet<ISymbol> neverRun = new HashSet<ISymbol>(SymbolEqualityComparer.Default); // Plain members found so

            // Whether a method is declared in a file with simulated code
            public bool InSimulatedFile(ISymbol symbol) => symbol.DeclaringSyntaxReferences.Any(at => SimulatedFiles.Contains(at.SyntaxTree));

            public bool IsSimulatedFile(SyntaxTree tree) => SimulatedFiles.Contains(tree);

            public IEnumerable<SyntaxTree> InSimulation() => SimulatedFiles.Where(tree => !IsShownTree(tree));

            HashSet<SyntaxTree> SimulatedFiles => simulatedFiles ??= GameCode.SimulatedTrees(Compilation, Cancel) ?? new HashSet<SyntaxTree>();

            // Whether the simulation may run the code at `at`
            public bool MayRun(SyntaxNode at)
            {
                if (SimulatedFiles.Contains(at.SyntaxTree) || !(MemberOf(at, out bool runs) is ISymbol member) || runs)
                    return true;
                var seen = new HashSet<ISymbol>(SymbolEqualityComparer.Default) { member };
                var todo = new Queue<ISymbol>(seen);
                while (todo.Count > 0)
                {
                    Cancel.ThrowIfCancellationRequested();
                    var asked = todo.Dequeue();
                    if (neverRun.Contains(asked))
                        continue;
                    foreach (var name in NamesOf(asked))
                    {
                        Basis().BindNames(new HashSet<string>(StringComparer.Ordinal) { name });
                        foreach (var tree in Compilation.SyntaxTrees)
                        {
                            if (IsShownTree(tree) || !MayHave(tree, name))
                                continue;
                            if (SimulatedFiles.Contains(tree) && tree.All<LiteralExpressionSyntax>().Any(text => text.Token.ValueText == name))
                                return true; // (`SendMessage("Refresh")`)
                            var m = Basis().ModelOf(tree);
                            foreach (var named in m.Named(name))
                            {
                                if (!CanBe(m.GetSymbolInfo(named, Cancel).Symbol, asked))
                                    continue;
                                if (Shows(named, m))
                                    continue;
                                if (!(MemberOf(named, out runs) is ISymbol by) || runs)
                                    return true;
                                if (seen.Add(by))
                                    todo.Enqueue(by);
                            }
                        }
                    }
                }
                neverRun.UnionWith(seen);
                return false;
            }

            // The method or the property a line is in, and whether the simulation reaches it; null in anything else that
            // can hold code (a field's value, a constructor, an operator), which runs where nothing names it
            ISymbol MemberOf(SyntaxNode at, out bool runs)
            {
                var member = at.FirstAncestorOrSelf<MemberDeclarationSyntax>();
                runs = member is MethodDeclarationSyntax method && Basis().MethodMay(method);
                return member is MethodDeclarationSyntax || member is PropertyDeclarationSyntax ? Basis().ModelOf(at.SyntaxTree).GetDeclaredSymbol((SyntaxNode)member, Cancel) : null;
            }

            // In a `View(...)`'s lambda, whose code is this machine's plain C#
            bool Shows(SyntaxNode at, CachedModel m) => at.Ancestors().OfType<InvocationExpressionSyntax>().Any(call =>
                (call.Expression as SimpleNameSyntax ?? (call.Expression as MemberAccessExpressionSyntax)?.Name)?.Identifier.ValueText == "View" && IsViewCall(call, m, out _));

            static IEnumerable<string> NamesOf(ISymbol member)
            {
                var said = member is IMethodSymbol method ? method.ExplicitInterfaceImplementations.Select(i => i.Name)
                    : member is IPropertySymbol property ? property.ExplicitInterfaceImplementations.Select(i => i.Name) : Enumerable.Empty<string>();
                return said.DefaultIfEmpty(member.Name).Distinct();
            }

            // Whether what a name means may be `member`: it, one it overrides, one of an interface it may be the
            // implementation of (a class under its own may say so), or something the compiler can't tell
            internal static bool CanBe(ISymbol symbol, ISymbol member)
            {
                if (symbol == null)
                    return true;
                symbol = ((symbol as IMethodSymbol)?.ReducedFrom ?? symbol).OriginalDefinition;
                for (var over = member; over != null; over = (over as IMethodSymbol)?.OverriddenMethod ?? (ISymbol)(over as IPropertySymbol)?.OverriddenProperty)
                    if (Same(symbol, over.OriginalDefinition))
                        return true;
                return symbol.Kind == member.Kind && symbol.ContainingType?.TypeKind == TypeKind.Interface && !member.IsStatic
                    && (member.DeclaredAccessibility == Accessibility.Public || member.Name.Contains('.'));
            }
        }
    }
}
