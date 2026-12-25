// A step of each round, after the fixes that keep what a script means: the lines of a simulated method that reach
// Unity's objects, which the lowering refuses (PCS0548, Lowerer.Identity.Apart), wrapped where they stand in
// `View(() => ...)`, the lines that follow one another as one (FixOffers.View). Simulated code holds the simulation
// only, and what a machine shows is written apart, where the developer reads it. A raise and
// a line the Inspector decides (PCS0924) are no such line: the lowering still takes them out itself.

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;
using PurrNet.Cheetah.CSharp.CodeFixes;

namespace PurrNet.Cheetah.CSharp.Porting
{
    public static partial class Porter
    {
        // The lowering's error that a View mends: a line that reaches Unity's objects in simulated code
        const string ApartId = "PCS0548";

        // A line's text as a View's first line is compared: its words, with no `;` after it (a lambda of one line is
        // written with none)
        static string ViewKey(SyntaxNode line) =>
            string.Join(" ", line.WithoutTrivia().ToString().Split(new[] { ' ', '\t', '\r', '\n' }, StringSplitOptions.RemoveEmptyEntries)).TrimEnd(';');

        // The first line a `View(() => ...)` holds: its lambda's one expression, or its block's first statement
        static SyntaxNode FirstWrapped(InvocationExpressionSyntax view) =>
            view.ArgumentList.Arguments.LastOrDefault()?.Expression is LambdaExpressionSyntax lambda
                ? lambda.Block != null ? lambda.Block.Statements.FirstOrDefault() : (SyntaxNode)lambda.ExpressionBody
                : null;

        sealed partial class Pass
        {
            // True where it wrapped a run
            bool Views()
            {
                var edits = new Dictionary<PortText, PortEdits>();
                var said = new List<PortRecord>();
                foreach (var hints in last.Where(d => d.Id == ApartId).GroupBy(d => d.Location.SourceTree))
                {
                    var tree = hints.Key;
                    var file = FileOf(tree);
                    if (file == null || !plan.Ported.Contains(file))
                        continue;
                    var root = tree.GetRoot();
                    var model = lastCompilation.GetSemanticModel(tree);
                    // Each line a statement, or a method's `=>` (a run of its own)
                    var found = new HashSet<SyntaxNode>();
                    foreach (var d in hints)
                    {
                        var line = root.FindNode(d.Location.SourceSpan, false, true);
                        if (line is StatementSyntax || line is ExpressionSyntax && line.Parent is ArrowExpressionClauseSyntax)
                            found.Add(line);
                    }
                    var lines = found.Where(s => !s.Ancestors().Any(found.Contains)).OrderBy(s => s.SpanStart).ToList();
                    var runs = new List<List<SyntaxNode>>();
                    foreach (var line in lines)
                    {
                        var before = runs.Count == 0 ? null : runs[runs.Count - 1];
                        if (before != null && before[before.Count - 1] is StatementSyntax previous && Next(previous) == line)
                            before.Add(line);
                        else
                            runs.Add(new List<SyntaxNode> { line });
                    }
                    // A local a run makes is read by no code after it: the lowering refuses a shown line's local read past its
                    // run (PCS0545), so the lambda hides none
                    var made = new Dictionary<SyntaxNode, int>();   // The Views made in each class this round
                    foreach (var run in runs)
                    {
                        var offer = run[0] is ExpressionSyntax body ? FixOffers.View(root, body) : FixOffers.View(root, run.Cast<StatementSyntax>().ToList());
                        if (offer == null)
                            continue;
                        if (!edits.TryGetValue(file, out var mine))
                            edits[file] = mine = new PortEdits();
                        if (!mine.Take(Changes(tree, offer)))
                            continue;
                        var type = run[0].FirstAncestorOrSelf<TypeDeclarationSyntax>();
                        made.TryGetValue(type ?? root, out int earlier);
                        made[type ?? root] = earlier + 1;
                        // Its place once the port is done: the View that starts with its first line, else the how-manyeth
                        // View of the class (Porter.Left, LineOf)
                        int ordinal = type == null ? -1 : type.DescendantNodes().OfType<InvocationExpressionSyntax>().Count(c => IsView(c) && c.SpanStart < run[0].SpanStart) + earlier;
                        said.Add(new PortRecord
                        {
                            File = file,
                            Step = "view",
                            Class = type?.Identifier.ValueText,
                            Member = MemberName(run[0]),
                            ViewLine = ViewKey(run[0]),
                            View = ordinal,
                            What = What(run),
                            Why = Why(run, model),
                        });
                    }
                }
                foreach (var pair in edits)
                    pair.Key.Text = pair.Value.Apply(pair.Key.Text);
                records.AddRange(said);
                return said.Count > 0;
            }

            // The statement after this one in its block or switch section, or null
            static StatementSyntax Next(StatementSyntax statement)
            {
                var list = statement.Parent is BlockSyntax block ? block.Statements : statement.Parent is SwitchSectionSyntax section ? section.Statements : default;
                int at = list.IndexOf(statement);
                return at >= 0 && at + 1 < list.Count ? list[at + 1] : null;
            }

            static bool IsView(InvocationExpressionSyntax call) => call.Expression is IdentifierNameSyntax name && name.Identifier.ValueText == "View";

            // `flame.SetInteger("Heat", heat);` in `View(() => ...)`, or the first of several and how many follow it
            static string What(List<SyntaxNode> run)
            {
                string first = Brief(run[0]);
                return run.Count == 1
                    ? $"`{first}` in `View(() => ...)`"
                    : $"`{first}` and the {(run.Count == 2 ? "line" : (run.Count - 1) + " lines")} after it in `View(() => {{ ... }})`";
            }

            static string Brief(SyntaxNode line)
            {
                string text = string.Join(" ", line.WithoutTrivia().ToString().Split(new[] { ' ', '\t', '\r', '\n' }, StringSplitOptions.RemoveEmptyEntries));
                return text.Length <= 60 ? text : text.Substring(0, 57) + "...";
            }

            // What a View is, and where a [View] method shows it better, as the lines read (the lowering refuses them before
            // it times them): a set (a member's, a `Set...` call's) under nothing that decides whether it runs, from the
            // class's own fields and nothing of the method's, follows those fields; and a line in the tick under nothing
            // that decides whether it runs is sent every tick
            static string Why(List<SyntaxNode> run, SemanticModel model)
            {
                string why = "it uses Unity objects, so it runs on each machine after the tick.";
                var method = run[0].FirstAncestorOrSelf<MethodDeclarationSyntax>();
                bool always = method != null && !run[0].Ancestors().TakeWhile(a => a != method).Any(a => a is IfStatementSyntax || a is ElseClauseSyntax
                    || a is SwitchStatementSyntax || a is CommonForEachStatementSyntax || a is ForStatementSyntax || a is WhileStatementSyntax || a is DoStatementSyntax
                    || a is TryStatementSyntax);
                bool tick = always && (method.Identifier.ValueText == "OnTick" && method.ParameterList.Parameters.Count == 1
                    || model.GetDeclaredSymbol(method) is IMethodSymbol declared && declared.GetAttributes().Any(a => a.AttributeClass?.Name == "SimulateAttribute"));
                if (always && run.All(Sets) && run.All(line => FollowsFields(line, model)))
                    why += " To show it every frame, also for players who join later, use a [View] method: `[View] void Show() { ... }`.";
                else if (tick)
                    why += " It runs every tick for every entity. If it only shows fields, use a [View] method instead: `[View] void Show() { ... }`.";
                return why;
            }

            // Whether a line reads a field of its own class, and nothing of its method's (a local, a parameter)
            static bool FollowsFields(SyntaxNode line, SemanticModel model)
            {
                var type = model.GetDeclaredSymbol(line.FirstAncestorOrSelf<TypeDeclarationSyntax>()) as INamedTypeSymbol;
                bool field = false;
                foreach (var name in line.DescendantNodes().OfType<IdentifierNameSyntax>())
                {
                    var symbol = model.GetSymbolInfo(name).Symbol;
                    if (symbol is ILocalSymbol || symbol is IParameterSymbol)
                        return false;
                    field |= symbol is IFieldSymbol own && !own.IsStatic && SymbolEqualityComparer.Default.Equals(own.ContainingType, type)
                        && !(name.Parent is MemberAccessExpressionSyntax access && access.Parent is AssignmentExpressionSyntax set && set.Left == access && access.Expression == name)
                        && !(name.Parent is MemberAccessExpressionSyntax called && called.Expression == name && called.Parent is InvocationExpressionSyntax);
                }
                return field;
            }

            // A set of a member (`bar.fillAmount = x`), or a call that sets by its name (`panel.SetActive(x)`; a trigger fires)
            static bool Sets(SyntaxNode line)
            {
                var e = line is ExpressionStatementSyntax statement ? statement.Expression : line as ExpressionSyntax;
                if (e is AssignmentExpressionSyntax set)
                    return set.IsKind(SyntaxKind.SimpleAssignmentExpression) && set.Left is MemberAccessExpressionSyntax;
                return e is InvocationExpressionSyntax call && call.Expression is MemberAccessExpressionSyntax on
                    && on.Name.Identifier.ValueText is string name && name.Length > 3 && name.StartsWith("Set", StringComparison.Ordinal) && char.IsUpper(name[3]) && name != "SetTrigger";
            }
        }
    }
}
