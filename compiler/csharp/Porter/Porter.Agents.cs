// The porter's step for a script that sends a NavMeshAgent: in every class made simulated, Unity's agent is written as the
// match's, PurrNavMeshAgent, which has the same members (CodeFixes/AgentSwap.cs). All of the port's together, as one class
// may hold another's. A class that uses a member the match's agent hasn't, or whose agent a script left alone takes as
// Unity's, keeps Unity's, and what's in the way is said at its line: written, the scripts wouldn't compile.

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
        sealed partial class Pass
        {
            // A class the port makes simulated that names Unity's agent
            sealed class Walks
            {
                public PortText File;
                public TypeDeclarationSyntax Type;
                public Dictionary<SyntaxNode, Func<SyntaxNode, SyntaxNode>> Swaps;
                public List<string> Dragged;
                public bool Agent;      // ...and not only what one says of the link it's on (OffMeshLinkData)
                public string Key => PortPlan.Key(File, Type.Identifier.ValueText);
            }

            bool agentsMade;
            readonly HashSet<string> agentsKept = new HashSet<string>(StringComparer.Ordinal);   // Their classes, by key

            List<Walks> WalksOf(Compilation compilation)
            {
                var all = new List<Walks>();
                foreach (var file in files.Where(f => plan.Ported.Contains(f) && (f.Text.Contains("NavMeshAgent") || f.Text.Contains("OffMeshLinkData"))))
                {
                    var tree = compilation.SyntaxTrees.First(t => t.FilePath == file.Path);
                    var model = compilation.GetSemanticModel(tree);
                    foreach (var type in tree.GetRoot().DescendantNodes().OfType<ClassDeclarationSyntax>().Where(t => !(t.Parent is TypeDeclarationSyntax)))
                    {
                        if (!plan.Converted.Contains(PortPlan.Key(file, type.Identifier.ValueText)))
                            continue;
                        var swaps = AgentSwap.Of(type, model);
                        if (swaps.Count > 0)
                            all.Add(new Walks { File = file, Type = type, Swaps = swaps, Dragged = AgentSwap.Dragged(type, model),
                                Agent = swaps.Keys.Any(s => AgentSwap.IsAgent(model.GetSymbolInfo(s).Symbol)) });
                    }
                }
                return all;
            }

            // The scripts with these classes' agents the match's, as C# then compiles them
            Compilation WithAgents(List<Walks> walks)
            {
                foreach (var mine in walks.GroupBy(w => w.File))
                {
                    var swaps = mine.SelectMany(w => w.Swaps).ToDictionary(s => s.Key, s => s.Value);
                    mine.Key.Text = AgentSwap.Swapped(mine.First().Type.SyntaxTree.GetRoot(), swaps).ToFullString();
                }
                return Compile();
            }

            static List<Diagnostic> ErrorsOf(Compilation compilation) =>
                compilation.GetDiagnostics().Where(d => d.Severity == DiagnosticSeverity.Error).ToList();

            // The class of `walks` an error is in, null for one elsewhere
            static Walks Of(List<Walks> walks, Diagnostic error)
            {
                var type = error.Location.SourceTree?.GetRoot().FindNode(error.Location.SourceSpan).AncestorsAndSelf().OfType<ClassDeclarationSyntax>().LastOrDefault();
                return type == null ? null : walks.FirstOrDefault(w => w.File.Path == error.Location.SourceTree.FilePath && w.Type.Identifier.ValueText == type.Identifier.ValueText);
            }

            bool Agents()
            {
                if (agentsMade)
                    return false;
                agentsMade = true;
                var walks = WalksOf(lastCompilation);
                while (walks.Count > 0)
                {
                    var before = walks.Select(w => w.File).Distinct().ToDictionary(f => f, f => f.Text);
                    var broken = ErrorsOf(WithAgents(walks));
                    if (broken.Count == 0)
                    {
                        foreach (var w in walks)
                        {
                            if (!w.Agent)
                            {
                                Record(w.File, "fix", w.Type.Identifier.ValueText, null, "`OffMeshLinkData` is now `Navigation.OffMeshLinkData`", "what the match's agents say of the link they're on, with the same members.");
                                continue;
                            }
                            string fields = string.Join(" and ", w.Dragged.Select(f => $"`{f}`"));
                            Record(w.File, "fix", w.Type.Identifier.ValueText, null, "`NavMeshAgent` is now `PurrNavMeshAgent`",
                                "the match's own agent, with the same members. Change the object's too: right-click its NavMeshAgent in the Inspector and pick Make Simulated (PurrNavMeshAgent)."
                                + (fields.Length > 0 ? $" Then drag it into {fields} again." : ""));
                        }
                        return true;
                    }
                    foreach (var pair in before)
                        pair.Key.Text = pair.Value;
                    var blamed = broken.Select(e => Of(walks, e)).Where(w => w != null).Distinct().ToList();
                    if (blamed.Count == 0)
                        blamed = walks;
                    foreach (var w in blamed)
                        agentsKept.Add(w.Key);
                    walks = walks.Except(blamed).ToList();
                }
                return false;
            }

            // What keeps a class's agent Unity's, at its lines as ported, in place of what the lowering says of that agent at
            // each line that uses it
            List<PortLeft> AgentsLeft()
            {
                var left = new Dictionary<string, PortLeft>(StringComparer.Ordinal);
                if (agentsKept.Count == 0 || lastCompilation == null)
                    return left.Values.ToList();
                var walks = WalksOf(lastCompilation).Where(w => agentsKept.Contains(w.Key)).ToList();
                var before = walks.Select(w => w.File).Distinct().ToDictionary(f => f, f => f.Text);
                var compilation = WithAgents(walks);
                foreach (var error in ErrorsOf(compilation))
                {
                    var tree = error.Location.SourceTree;
                    if (tree == null)
                        continue;
                    var symbol = compilation.GetSemanticModel(tree).GetSymbolInfo(tree.GetRoot().FindNode(error.Location.SourceSpan, false, true)).Symbol;
                    var says = error.Id == "CS0619" ? symbol?.GetAttributes().FirstOrDefault(a => a.AttributeClass?.Name == "ObsoleteAttribute")?.ConstructorArguments.FirstOrDefault().Value as string : null;
                    string message = (says != null ? $"the match's agent has no `{symbol.Name}`. {says}" : $"with the match's agent here, C# says: {error.GetMessage()}. Change this line")
                        + " Then write `PurrNavMeshAgent` for `NavMeshAgent` in this class: your IDE offers to.";
                    string key = tree.FilePath + "\0" + message;
                    if (!left.TryGetValue(key, out var one))
                        left[key] = one = new PortLeft { Path = tree.FilePath, Id = "PCS0510", Message = message };
                    int line = error.Location.GetLineSpan().StartLinePosition.Line + 1;
                    if (!one.Lines.Contains(line))
                        one.Lines.Add(line);
                }
                foreach (var pair in before)
                    pair.Key.Text = pair.Value;
                var kept = new HashSet<string>(walks.Select(w => w.File.Path));
                last = last.Where(d => !AgentSwap.Mends(d.Message) || !kept.Contains(d.Location.SourceTree?.FilePath)).ToList();
                return left.Values.ToList();
            }
        }
    }
}
