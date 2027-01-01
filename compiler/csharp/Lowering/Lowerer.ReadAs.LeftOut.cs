// A call of a `partial` method that nobody wrote a body for, which C# leaves out, with what it's handed and what it's called on:
//
//     partial void Changed(int from);
//
//     Changed(Next());                             (nothing)
//     if (hit) Changed(hp);                        if (hit) { }
//     set => Changed(value);                       set { }
//     bought.ForEach(one => Changed(one));         bought.ForEach(one => { });
//     for (int i = 0; i < 3; i++, Changed(i))      for (int i = 0; i < 3; i++)
//     Changed(Next(out int left)); left = 3;       int left; left = 3;
//
// It's the first of the passes, so the code is studied, refused and written as if the line weren't there: `Next()` isn't called,
// and the game needs no Health for `Changed(GetComponent<Health>());`. Only which locals it reads is said in its place,
// `/*purrRead was*/`, and then in the Purr (SayRead), or purrc would warn of one that nothing else reads.

using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.RegularExpressions;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;
using Microsoft.CodeAnalysis.Text;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        const string ReadNote = "purrRead";

        static SentMessages CallsLeftOut(Reading reading)
        {
            var calls = new Dictionary<SyntaxNode, CachedModel>();
            Lowerer planner = null;
            foreach (var tree in reading.Compilation.SyntaxTrees.Where(tree => !IsShownTree(tree) && MayHave(tree, "partial")))
                foreach (var written in tree.Declared<MethodDeclarationSyntax>())
                {
                    reading.Cancel.ThrowIfCancellationRequested();
                    if (written.Body != null || written.ExpressionBody != null || !written.Modifiers.Any(SyntaxKind.PartialKeyword))
                        continue;
                    planner ??= reading.Planner();
                    if (!(planner.ModelOf(tree).GetDeclaredSymbol(written) is IMethodSymbol method) || !IsBodiless(method))
                        continue;
                    foreach (var use in planner.UsesOf(method))
                    {
                        SyntaxNode call = use.Key.FirstAncestorOrSelf<InvocationExpressionSyntax>();
                        if (call == null || !Same(Definition(use.Value.GetSymbolInfo(call).Symbol), method) || !reading.MayRun(call))
                            continue;
                        while (call.Parent is ConditionalAccessExpressionSyntax) // `other?.Changed(1);`
                            call = call.Parent;
                        calls[call] = use.Value;
                    }
                }

            var rewrites = new Dictionary<SyntaxTree, List<Rewrite>>();
            // (The lines after it keep their numbers. `#if` and its like stay, with the code they switch off: a call can end in the middle of one)
            void put(SyntaxTree tree, TextSpan span, string text)
            {
                var (left, whole, from) = (new Rewrite(span, text), tree.GetText(reading.Cancel), span.Start);
                void lines(int to) => left.Write(new string('\n', whole.ToString(TextSpan.FromBounds(from, to)).Count(c => c == '\n')));
                foreach (var kept in tree.GetRoot(reading.Cancel).DescendantTrivia(span).Where(trivia => trivia.IsDirective || trivia.IsKind(SyntaxKind.DisabledTextTrivia)))
                {
                    lines(kept.FullSpan.Start);
                    left.Copy(kept.FullSpan);
                    from = kept.FullSpan.End;
                }
                lines(span.End);
                Add(rewrites, tree, left);
            }

            // The names that a call declares and the code around it has too
            string names(SyntaxNode call, SyntaxNode around)
            {
                string said = "";
                foreach (var made in call.DescendantNodes().OfType<SingleVariableDesignationSyntax>())
                    if (calls[call].GetDeclaredSymbol(made) is ILocalSymbol own && around.DescendantNodes().OfType<IdentifierNameSyntax>().Any(name => name.Identifier.ValueText == own.Name
                            && Same(calls[call].GetSymbolInfo(name).Symbol, own) && !name.Ancestors().Any(calls.ContainsKey)))
                        said += own.Type.ToMinimalDisplayString((SemanticModel)calls[call], made.SpanStart) + " " + made.Identifier.Text + "; ";
                return said;
            }

            var loops = new HashSet<SyntaxNode>();
            foreach (var call in calls.Keys.Where(one => !one.Ancestors().Any(calls.ContainsKey)))
            {
                var (tree, m) = (call.SyntaxTree, calls[call]);
                switch (call.Parent)
                {
                    case ExpressionStatementSyntax { Parent: BlockSyntax or SwitchSectionSyntax } line:
                        put(tree, line.Span, names(call, line.Parent is SwitchSectionSyntax section ? section.Parent : line.Parent) + LocalsRead(call, m));
                        break;
                    case ExpressionStatementSyntax line:
                        put(tree, line.Span, "{ " + LocalsRead(call, m) + "}");
                        break;
                    case ArrowExpressionClauseSyntax arrow: // ...up to its `;`
                        put(tree, TextSpan.FromBounds(arrow.SpanStart, arrow.GetLastToken().GetNextToken().Span.End), "{ " + LocalsRead(call, m) + "}");
                        break;
                    case LambdaExpressionSyntax _:
                        put(tree, call.Span, "{ " + LocalsRead(call, m) + "}");
                        break;
                    case ForStatementSyntax loop when loops.Add(loop):
                        string ahead = string.Concat(loop.Initializers.Concat(loop.Incrementors).Where(calls.ContainsKey).Select(each => names(each, loop)));
                        if (ahead != "")
                        {
                            put(tree, new TextSpan(loop.SpanStart, 0), "{ " + ahead);
                            put(tree, new TextSpan(loop.Span.End, 0), " }");
                        }
                        foreach (var list in new[] { loop.Initializers, loop.Incrementors })
                            for (int i = 0; i < list.Count; i++)
                            {
                                int first = i;
                                while (i < list.Count && calls.ContainsKey(list[i]))
                                    i++;
                                if (i > first) // With the comma after them, or the one before
                                    put(tree, i < list.Count ? TextSpan.FromBounds(list[first].SpanStart, list[i].SpanStart)
                                        : TextSpan.FromBounds(first > 0 ? list[first - 1].Span.End : list[0].SpanStart, list[i - 1].Span.End), string.Concat(list.Skip(first).Take(i - first).Select(each => LocalsRead(each, m))));
                            }
                        break;
                }
            }
            return Rewritten(reading.Compilation, rewrites, reading.Cancel);
        }

        // Which locals a call reads, as a comment. Those that one is declared with too, and a local function's: with the call gone,
        // nothing may be left of them in the Purr, `var also = list; Changed(also);`
        static string LocalsRead(SyntaxNode call, CachedModel m)
        {
            var read = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            var names = call.DescendantNodes().OfType<IdentifierNameSyntax>().ToList();
            for (int i = 0; i < names.Count; i++)
                if (m.GetSymbolInfo(names[i]).Symbol is ISymbol symbol && symbol is ILocalSymbol or IParameterSymbol or IMethodSymbol { MethodKind: MethodKind.LocalFunction } && read.Add(symbol))
                    foreach (var at in symbol.DeclaringSyntaxReferences)
                    {
                        var made = at.GetSyntax();
                        made = made is ForEachStatementSyntax each ? each.Expression : made is SingleVariableDesignationSyntax ? made.FirstAncestorOrSelf<AssignmentExpressionSyntax>() : made; // `var (a, b) = (x, y);`
                        if (made != null)
                            names.AddRange(made.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>());
                    }
            return read.Count == 0 ? "" : "/*" + ReadNote + " " + string.Join(" ", read.Select(symbol => symbol.Name).Distinct()) + " */";
        }

        // Code that a message quotes, without that
        static string WithoutNotes(string code) => code.Contains("/*" + ReadNote) ? Regex.Replace(code, @"/\*" + ReadNote + @" [^*]*\*/ ?", "") : code;

        // What a line begins with that says which locals code reads that has no Purr (DIAG_READ, compiler/src/common.h)
        const string SaidRead = "//purr:read ";

        // Says it of the calls left out of the body `of`, with the names that the locals have in the Purr written of it since `from`:
        // one that a word of Purr's or another local has the name of is `component_` or `had2` there, one that is another name of
        // an element is only its index, `topIndex`, and a parameter that changes is a local of its own (Body)
        void SayRead(SyntaxNode of, int depth, int from)
        {
            if (!MayHave(of.SyntaxTree, ReadNote))
                return;
            var read = new HashSet<string>(of.DescendantTrivia().Where(trivia => trivia.IsKind(SyntaxKind.MultiLineCommentTrivia)).Select(trivia => trivia.ToString().Split(' '))
                .Where(said => said[0] == "/*" + ReadNote).SelectMany(said => said.Skip(1).Take(said.Length - 2)), StringComparer.Ordinal);
            if (read.Count == 0)
                return;
            read.UnionWith(renamed.Where(name => read.Contains(name.Key.Name)).Select(name => name.Value).ToList());
            var here = Regex.Matches(output.ToString(from, output.Length - from), @"[A-Za-z_]\w*").Cast<Match>().Select(word => word.Value).Distinct()
                .Where(word => read.Any(name => word.StartsWith(name, StringComparison.Ordinal) && Regex.IsMatch(word.Substring(name.Length), "^(Index)?_?[0-9]*$"))).ToList();
            if (here.Count > 0)
                Beside(depth, SaidRead + string.Join(" ", here));
        }
    }
}
