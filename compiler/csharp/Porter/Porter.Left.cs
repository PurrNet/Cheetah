// What a port ends with: each file's new bytes and what was done to it, at its lines as ported; what the lowering still
// refuses, said once for the lines one cause refuses; and the fixes it offers that the porter doesn't apply, with why.

using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.RegularExpressions;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;
using PurrNet.Cheetah.CSharp.CodeFixes;

namespace PurrNet.Cheetah.CSharp.Porting
{
    public static partial class Porter
    {
        // Why each fix the lowering offers and the porter doesn't apply may change what the script does when it runs
        static string NotApplied(string key) => key switch
        {
            "PCS0900" => "`localPosition` is relative to the parent, so a child would move somewhere else.",
            "PCS0902" => "it then reads the value from the start of the tick.",
            "PCS0913" => "`[Flags]` changes how the enum prints, like `A, B`.",
            "PCS0023" => "the enum then takes more bytes.",
            "PCS0008" => "a struct is copied, not shared.",
            "PCS0011" => "the method can then no longer use its object.",
            "PCS0037" => "the component is then simulated: sent and rolled back.",
            "PCS0402" => "each then has its own list instead of sharing one.",
            "PCS0505" => "the spawned entity then has one more component.",
            "PCS0506:setter" => "the write then waits for the server's tick.",
            "PCS0506:local" => "the field then exists only on this machine.",
            "PCS0506:mark" => "the message then runs on every machine.",
            "PCS0532:mark" => "the message then runs on every machine.",
            "PCS0909:mark" => "the message then runs on every machine.",
            "PCS0584:form" => "it runs the same in the new form.",
            _ => "it may change what the script does.",
        };

        static void Finish(PortRequest request, List<PortText> files, PortPlan plan, List<PortRecord> records, IReadOnlyList<LoweringDiagnostic> last,
            Compilation compilation, List<Diagnostic> errors, Dictionary<string, string> refusedMarks, Dictionary<string, string> refusedCommands,
            HashSet<string> asks, Dictionary<string, string> notAsked, PortResult result)
        {
            var trees = files.ToDictionary(f => f, f => CSharpSyntaxTree.ParseText(f.Text, request.Parse, f.Path));
            foreach (var file in files.Where(f => f.Chosen))
            {
                var port = new PortFile { Path = file.Path, Before = file.Bytes, After = file.Write(), BroughtIn = file.BroughtIn };
                if (plan.LeftAlone.TryGetValue(file, out var alone))
                {
                    // Left alone, but for a call made a command's (LeftAloneCalls)
                    port.LeftAlone = alone;
                    if (file.Text == file.Original)
                        port.After = file.Bytes;
                }
                foreach (var r in records.Where(r => r.File == file))
                    port.Changes.Add(new PortChange { Line = LineOf(trees[file], r), Step = r.Step, What = r.What, Why = r.Why, ChangesWhoRuns = r.ChangesWhoRuns });
                port.Changes = port.Changes.OrderBy(c => c.ChangesWhoRuns ? 1 : 0).ThenBy(c => c.Line).ToList();
                result.Files.Add(port);
            }

            // C#'s own errors, where the port ends with them: the lowering wasn't asked
            foreach (var error in errors)
            {
                var span = error.Location.GetLineSpan();
                result.CSharpErrors.Add(new PortLeft { Path = span.Path ?? "", Lines = { span.StartLinePosition.Line + 1 }, Id = error.Id, Message = error.GetMessage() });
            }

            // A mark or a command the lowering refused, each in its words
            foreach (var refused in refusedMarks)
                result.Left.Add(Refusal(files, refused.Key, "PCS0519", $"left unmarked: {refused.Value}"));
            foreach (var refused in refusedCommands.Where(r => !asks.Contains(r.Key)))
                result.Left.Add(Refusal(files, refused.Key, "PCS0506", $"not made a command: {Lower(refused.Value)}"));
            // A script left alone that changes simulation state: a call of a method no command was made for, with why;
            // and a write of its own, which no command of its can ask for, as a command is a simulated class's method
            foreach (var asked in notAsked)
                result.Left.Add(Refusal(files, asked.Key, "PCS0506", null, asked.Value));
            var writes = new HashSet<string>(StringComparer.Ordinal);
            foreach (var d in last.Where(d => d.Id == "PCS0506" && !d.Message.Contains("Call it from a [Command] method, and call that here")))
            {
                var file = files.FirstOrDefault(f => f.Path == d.Location.SourceTree?.FilePath);
                if (file == null || !file.Chosen || !plan.LeftAlone.ContainsKey(file))
                    continue;
                var node = d.Location.SourceTree.GetRoot().FindNode(d.Location.SourceSpan, false, true);
                var method = node.FirstAncestorOrSelf<MethodDeclarationSyntax>();
                var type = node.FirstAncestorOrSelf<ClassDeclarationSyntax>();
                if (method == null || type == null || compilation == null || !(compilation.GetSemanticModel(d.Location.SourceTree).GetDeclaredSymbol(type) is INamedTypeSymbol script)
                    || !IsMonoBehaviour(script) || !writes.Add(file.Path + "|" + type.Identifier.ValueText + "." + method.Identifier.ValueText))
                    continue;
                result.Left.Add(Refusal(files, file.Path + "|" + type.Identifier.ValueText + "." + method.Identifier.ValueText, "PCS0506", null,
                    $"`{method.Identifier.ValueText}` changes simulation state, but `{type.Identifier.ValueText}` isn't simulated. Name `{System.IO.Path.GetFileName(file.Path)}` by itself to port it, or make the change in a [Command] method of a simulated class and call that."));
            }

            // What the lowering still says, the lines one cause refuses together. Of a script the port didn't choose or
            // change, only what the port made it say (a plain script's call into a class made simulated): what it said
            // there before is that script's, and the developer didn't ask about it
            HashSet<string> before = null;
            bool Ours(LoweringDiagnostic d, string path)
            {
                var file = files.FirstOrDefault(f => f.Path == path);
                if (file == null || file.Chosen || plan.Ported.Contains(file) || file.Text != file.Original)
                    return true;
                before ??= SaidBefore(request, files);
                return !before.Contains(path + "\0" + d.Id + "\0" + d.Message);
            }
            var groups = new Dictionary<string, PortLeft>(StringComparer.Ordinal);
            foreach (var d in last.Where(d => !d.IsHint))
            {
                var span = d.Location.GetLineSpan();
                string path = span.Path ?? "";
                if (!Ours(d, path))
                    continue;
                string cause = Cause(d);
                string key = path + "\0" + d.Id + "\0" + (cause ?? d.Message);
                if (!groups.TryGetValue(key, out var left))
                {
                    groups[key] = left = new PortLeft { Path = path, Id = d.Id, Message = d.Message, Cause = cause };
                    result.Left.Add(left);
                }
                int line = span.StartLinePosition.Line + 1;
                if (!left.Lines.Contains(line))
                    left.Lines.Add(line);
            }
            foreach (var left in result.Left)
                left.Lines.Sort();
            // ...by file and line
            var ordered = result.Left.OrderBy(l => l.Path, StringComparer.Ordinal).ThenBy(l => l.Lines.Count > 0 ? l.Lines[0] : 0).ToList();
            result.Left.Clear();
            result.Left.AddRange(ordered);

            // The fixes offered for what is left, and for the hints, that the porter doesn't apply
            if (compilation != null)
            {
                foreach (var d in last)
                {
                    var file = files.FirstOrDefault(f => f.Path == d.Location.SourceTree?.FilePath);
                    if (file == null || !plan.Ported.Contains(file) || !FixOffers.Ids.Contains(d.Id) || Keeps.Contains(d.Id))
                        continue;
                    var tree = d.Location.SourceTree;
                    var model = compilation.GetSemanticModel(tree);
                    foreach (var offer in FixOffers.For(d.Id, d.Message, d.Location.SourceSpan, tree.GetRoot(), () => model))
                    {
                        // The porter's own, which it tried (a mark it is offered for is one the lowering refused): said
                        // under what is left
                        if (offer.Key.EndsWith(":command", StringComparison.Ordinal) || offer.Key.EndsWith(":mark", StringComparison.Ordinal))
                            continue;
                        int line = d.Location.GetLineSpan().StartLinePosition.Line + 1;
                        if (result.Offered.Any(o => o.Path == file.Path && o.Line == line && o.Title == offer.Title))
                            continue;
                        result.Offered.Add(new PortOffer { Path = file.Path, Line = line, Id = d.Id, Title = offer.Title, Why = NotApplied(offer.Key) });
                    }
                }
            }
        }

        // What the lowering said of the scripts as they were read (nothing, where C# didn't compile them), each by its
        // file, id and words. Asked only where a script the port left as it was is refused at the end
        static HashSet<string> SaidBefore(PortRequest request, List<PortText> files)
        {
            var said = new HashSet<string>(StringComparer.Ordinal);
            var trees = files.Where(f => !f.Apart).Select(f => CSharpSyntaxTree.ParseText(f.Original, request.Parse, f.Path)).ToList();
            Compilation compilation = CSharpCompilation.Create(request.Assembly, trees, request.References, request.Options);
            CSharpGeneratorDriver.Create(new Generator().AsSourceGenerator()).WithUpdatedParseOptions(request.Parse)
                .RunGeneratorsAndUpdateCompilation(compilation, out compilation, out _);
            if (compilation.GetDiagnostics().Any(d => d.Severity == DiagnosticSeverity.Error))
                return said;
            foreach (var d in Lowerer.Lower(compilation, request.Root, request.InProject, request.InputManager).Diagnostics.Where(d => !d.IsHint))
                said.Add((d.Location.GetLineSpan().Path ?? "") + "\0" + d.Id + "\0" + d.Message);
            return said;
        }

        // The method one cause names, where the lines it refuses are many: a method nothing the simulation runs calls
        static string Cause(LoweringDiagnostic d)
        {
            if (d.Id != "PCS0506" && d.Id != "PCS0532")
                return null;
            var named = Regex.Match(d.Message, @"nothing the simulation runs (?:calls|reaches) `([A-Za-z_][A-Za-z0-9_]*)`");
            return named.Success ? named.Groups[1].Value : null;
        }

        static string Lower(string said) => said.Length == 0 ? said : char.ToLowerInvariant(said[0]) + said.Substring(1);

        // What the porter refused of a method, said at its line: `Name` and the message, or the whole of `said`
        static PortLeft Refusal(List<PortText> files, string key, string id, string message, string said = null)
        {
            // key: path|Class.Method
            int bar = key.LastIndexOf('|');
            string path = key.Substring(0, bar), member = key.Substring(bar + 1);
            int dot = member.IndexOf('.');
            var left = new PortLeft { Path = path, Id = id, Message = said ?? $"`{member.Substring(dot + 1)}` {message}", Cause = member.Substring(dot + 1) };
            var file = files.FirstOrDefault(f => f.Path == path);
            if (file != null)
            {
                var tree = CSharpSyntaxTree.ParseText(file.Text, path: path);
                int line = LineOf(tree, new PortRecord { Class = member.Substring(0, dot), Member = member.Substring(dot + 1) });
                if (line > 0)
                    left.Lines.Add(line);
            }
            return left;
        }

        // The line a record's class, member or using is at in the file as ported (1-based); 0 where it isn't found
        static int LineOf(SyntaxTree tree, PortRecord record)
        {
            var root = tree.GetRoot();
            SyntaxToken at = default;
            if (record.Using != null)
            {
                var directive = root.DescendantNodes().OfType<UsingDirectiveSyntax>()
                    .FirstOrDefault(u => u.Alias?.Name.Identifier.ValueText == record.Using || u.Alias == null && u.Name.ToString() == record.Using);
                if (directive != null)
                    at = directive.UsingKeyword;
            }
            else if (record.Class != null)
            {
                var type = root.DescendantNodes().OfType<TypeDeclarationSyntax>().FirstOrDefault(t => t.Identifier.ValueText == record.Class);
                // A run wrapped in View(...): that View's own line, found by its first line's text (in the member it was
                // wrapped in, where two start alike), else as the how-manyeth of the class it was
                var views = record.ViewLine == null || type == null ? new List<InvocationExpressionSyntax>() : type.DescendantNodes().OfType<InvocationExpressionSyntax>()
                    .Where(c => c.Expression is IdentifierNameSyntax called && called.Identifier.ValueText == "View").ToList();
                var alike = views.Where(c => FirstWrapped(c) is SyntaxNode first && ViewKey(first) == record.ViewLine).ToList();
                var view = alike.FirstOrDefault(c => (c.FirstAncestorOrSelf<MethodDeclarationSyntax>()?.Identifier.ValueText ?? c.FirstAncestorOrSelf<PropertyDeclarationSyntax>()?.Identifier.ValueText) == record.Member)
                    ?? alike.FirstOrDefault() ?? (record.View >= 0 ? views.ElementAtOrDefault(record.View) : null);
                if (view != null)
                    at = view.GetFirstToken();
                else if (type != null)
                {
                    at = type.Identifier;
                    if (record.Member != null)
                    {
                        foreach (var member in type.Members)
                        {
                            var name = member switch
                            {
                                MethodDeclarationSyntax m => m.Identifier,
                                PropertyDeclarationSyntax p => p.Identifier,
                                FieldDeclarationSyntax f => f.Declaration.Variables.First().Identifier,
                                _ => default,
                            };
                            if (name.ValueText == record.Member)
                            {
                                at = name;
                                break;
                            }
                        }
                    }
                }
            }
            return at.IsKind(SyntaxKind.None) ? 0 : tree.GetLineSpan(at.Span).StartLinePosition.Line + 1;
        }
    }
}
