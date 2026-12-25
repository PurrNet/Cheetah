// The porter's last step: a message it marked by Unity's name is written in the simulation's own form, a handler named
// for its event (`[On<Events.Spawned>] void OnSpawned()`, Lowerer.HandlerName and HandlerParameters) and a tick as
// `[Simulate] void OnTick()` (Lowerer.TickName), where the lowering writes the same game of the form but for the
// names. Where it would not, the message keeps
// Unity's name and its record says why.

using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.RegularExpressions;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;
using Microsoft.CodeAnalysis.Text;
using PurrNet.Cheetah.CSharp.CodeFixes;

namespace PurrNet.Cheetah.CSharp.Porting
{
    public static partial class Porter
    {
        sealed partial class Pass
        {
            string lastPurr;   // What the lowering of `last` wrote

            // What the lowering says of a marked message whose form runs as it does (Lowerer.Identity.Forms): no refusal
            // of the mark, and gone once the form is written, which this step does
            const string FormSaid = "PCS0584";

            // A message the porter marked, and its form
            sealed class Form
            {
                public PortText File;
                public string Class, Message, Heard, Name;   // Heard: the event, null for a tick
                public bool Coroutine;
                public string Left;                          // Why it keeps Unity's name, or null
                public bool Tick => Heard == null;
                public string Key => File.Path + "|" + Class;   // Its class
                public string Id => Key + "." + Message;        // It
            }

            // How many times the forms are tried, each without the ones the last try showed the lowering writes otherwise
            const int FormRounds = 6;

            void Forms()
            {
                var forms = FormsOf();
                var tried = forms.Where(f => f.Left == null).ToList();
                var taken = new List<Form>();
                if (tried.Count > 0 && lastPurr != null && lastCompilation != null)
                {
                    var before = files.ToDictionary(f => f, f => f.Text);
                    var again = new HashSet<Form>();
                    bool done = false;
                    for (int round = 0; round < FormRounds && tried.Count > 0 && !done; round++)
                    {
                        foreach (var file in files)
                            file.Text = before[file];
                        foreach (var mine in tried.GroupBy(f => f.File))
                            mine.Key.Text = Rewritten(mine.Key, mine.ToList());
                        var compilation = Compile();
                        var broken = compilation.GetDiagnostics().Where(d => d.Severity == DiagnosticSeverity.Error).ToList();
                        Dictionary<string, string> otherwise;
                        LoweringResult lowering = null;
                        if (broken.Count > 0)
                            otherwise = Broken(compilation, broken, tried);
                        else
                        {
                            lowering = Lowerer.Lower(compilation, request.Root, request.InProject, request.InputManager);
                            result.Lowerings++;
                            otherwise = Otherwise(lowering, compilation, tried);
                        }
                        if (otherwise.Count == 0)
                        {
                            taken = tried;
                            last = lowering.Diagnostics;
                            lastCompilation = compilation;
                            lastPurr = lowering.Purr;
                            done = true;
                            break;
                        }
                        var blamed = new Dictionary<Form, string>();
                        foreach (var form in tried)
                            if (otherwise.TryGetValue(form.Id, out var why) || otherwise.TryGetValue(form.Key, out why) || otherwise.TryGetValue("*", out why))
                                blamed[form] = why;
                        // A tick's declaration follows its class's messages under Unity's names (no `Update` before
                        // `Start`, none of an object never woken): where a handler of its class is kept back with it, the
                        // tick is tried once more without
                        foreach (var pair in blamed)
                            if (pair.Key.Tick && !again.Contains(pair.Key) && blamed.Keys.Any(o => !o.Tick && o.Key == pair.Key.Key))
                                again.Add(pair.Key);
                            else
                                pair.Key.Left = pair.Value;
                        tried = tried.Where(f => f.Left == null).ToList();
                    }
                    if (!done)
                    {
                        foreach (var file in files)
                            file.Text = before[file];
                        foreach (var form in tried)
                            form.Left = "the simulation doesn't run the same code under the new name";
                    }
                }
                Say(forms, taken);
            }

            // The messages the porter marked, each with its form, or why it keeps Unity's name: what is the owner's to
            // settle, and a name the class has already
            List<Form> FormsOf()
            {
                var forms = new List<Form>();
                var refused = RefusedClasses();
                // ...where the lowering says the form runs the same (FormSaid), the form is tried there all the same
                var said = new HashSet<string>(last.Where(d => d.Id == FormSaid).Select(d => MethodAt(d.Location, out _)).Where(k => k != null), StringComparer.Ordinal);
                foreach (var file in files.Where(plan.Ported.Contains))
                {
                    var root = CSharpSyntaxTree.ParseText(file.Text, request.Parse, file.Path).GetRoot();
                    foreach (var type in root.DescendantNodes().OfType<ClassDeclarationSyntax>())
                    {
                        var methods = type.Members.OfType<MethodDeclarationSyntax>().ToList();
                        var mine = methods.Where(m => marked.ContainsKey(MethodKey(file, type, m))).ToList();
                        if (mine.Count == 0)
                            continue;
                        // The class's messages by Unity's names, marked by the porter or by hand
                        var messages = methods.Where(m => Lowerer.MarkFor(m.Identifier.ValueText) != null
                                                          && m.AttributeLists.SelectMany(l => l.Attributes).Any(a => IsMark(a.Name.ToString()))).ToList();
                        var ticks = messages.Where(m => Lowerer.MarkFor(m.Identifier.ValueText) == "Simulate").Select(m => $"`{m.Identifier.ValueText}`").ToList();
                        var names = new HashSet<string>(type.Members.Select(MemberName).Where(n => n != null), StringComparer.Ordinal);
                        foreach (var method in mine)
                        {
                            string message = method.Identifier.ValueText;
                            var form = new Form
                            {
                                File = file, Class = type.Identifier.ValueText, Message = message, Heard = Lowerer.MessageHeard(message),
                                Coroutine = method.ReturnType.ToString().EndsWith("IEnumerator", StringComparison.Ordinal),
                            };
                            form.Name = form.Tick ? Lowerer.TickName : Lowerer.HandlerName(form.Heard);
                            var mark = method.AttributeLists.FirstOrDefault(l => l.Attributes.Any(a => IsMark(a.Name.ToString())));
                            if (form.Tick && message == "FixedUpdate")
                                form.Left = "it runs after the physics step when the match's time is scaled";
                            else if (form.Tick && message == "LateUpdate")
                                form.Left = "it runs after the other ticks (by hand, use `[Simulate, After(Stages.Tick)]`)";
                            else if (form.Tick && ticks.Count > 1)
                                form.Left = $"the class has two ticks ({string.Join(" and ", ticks)})";
                            else if (!form.Tick && Lowerer.IsStay(message))
                                form.Left = "a touch that continues has no other name yet";
                            else if (!form.Tick && Lowerer.MessageOfPhysics(message) && !Lowerer.PhysicsFormBuilt(message))
                                form.Left = $"it uses a value that `Events.{form.Heard.Split('.').Last()}` doesn't have in C# yet";
                            else if (names.Contains(form.Name))
                                form.Left = $"the class already has a `{form.Name}`";
                            else if (method.Modifiers.Any(SyntaxKind.VirtualKeyword))
                                form.Left = "subclasses override it by its name";
                            else if (form.Tick && (form.Coroutine || method.Modifiers.Any(m => !IsAccess(m))))
                                form.Left = $"a tick must be `[Simulate] void {Lowerer.TickName}()`, and this one is {(form.Coroutine ? "a coroutine" : "declared differently")}";
                            else if (mark == null || mark.Attributes.Count != 1)
                                form.Left = "its mark shares a list with other attributes";
                            else if (refused.TryGetValue(form.Key, out int line) && !said.Contains(MethodKey(file, type, method)))
                                form.Left = $"line {line} of its class has an error to fix first";
                            forms.Add(form);
                        }
                    }
                }
                return forms;
            }

            // The classes of the ported files the lowering refuses a line of, each with the first such line: what it
            // doesn't write, a form there can't be held to
            Dictionary<string, int> RefusedClasses()
            {
                var refused = new Dictionary<string, int>(StringComparer.Ordinal);
                foreach (var d in last.Where(d => !d.IsHint && d.Id != FormSaid))
                {
                    var file = FileOf(d.Location.SourceTree);
                    var type = d.Location.SourceTree?.GetRoot().FindNode(d.Location.SourceSpan, false, true).FirstAncestorOrSelf<ClassDeclarationSyntax>();
                    if (file == null || type == null)
                        continue;
                    string key = file.Path + "|" + type.Identifier.ValueText;
                    int line = d.Location.GetLineSpan().StartLinePosition.Line + 1;
                    if (!refused.TryGetValue(key, out int first) || line < first)
                        refused[key] = line;
                }
                return refused;
            }

            static bool IsAccess(SyntaxToken modifier) =>
                modifier.IsKind(SyntaxKind.PublicKeyword) || modifier.IsKind(SyntaxKind.PrivateKeyword) || modifier.IsKind(SyntaxKind.ProtectedKeyword) || modifier.IsKind(SyntaxKind.InternalKeyword);

            // A file's text with these forms written, as the fix over a marked message writes them (FixOffers.FormChanges):
            // a handler's name and parameters; a tick's name, its [Simulate] mark kept. A
            // physics message's form takes the event alone, and what Unity handed it is the form's first line where the
            // method names it (FormLines.FirstLine, Lowerer.JointFirstLine: `float breakForce = j.force.magnitude;`)
            string Rewritten(PortText file, List<Form> forms)
            {
                var root = CSharpSyntaxTree.ParseText(file.Text, request.Parse, file.Path).GetRoot();
                var changes = new List<TextChange>();
                foreach (var type in root.DescendantNodes().OfType<ClassDeclarationSyntax>())
                {
                    var mine = forms.Where(f => f.Class == type.Identifier.ValueText).ToList();
                    if (mine.Count == 0)
                        continue;
                    foreach (var form in mine)
                    {
                        var method = type.Members.OfType<MethodDeclarationSyntax>().FirstOrDefault(m => m.Identifier.ValueText == form.Message && marked.ContainsKey(MethodKey(file, type, m)));
                        if (method == null)
                            continue;
                        if (!form.Tick && Lowerer.PhysicsFormBuilt(form.Message))
                        {
                            changes.AddRange(FixOffers.FormChanges(method, form.Name, Lowerer.HandlerParameters(form.Heard)));
                            var given = method.ParameterList.Parameters.FirstOrDefault()?.Identifier.ValueText;
                            if (given != null && ((SyntaxNode)method.Body ?? method.ExpressionBody)?.DescendantTokens().Any(t => t.IsKind(SyntaxKind.IdentifierToken) && t.ValueText == given) == true)
                                changes.AddRange(FormLines.FirstLine(method, Lowerer.JointFirstLine(given)));
                        }
                        else if (form.Tick)
                            changes.AddRange(FixOffers.FormChanges(method, form.Name, null));
                        else
                        {
                            string fp = Lowerer.HandlerParameters(form.Heard);
                            string own = method.ParameterList.Parameters.ToString();
                            string combined = fp.Length == 0 ? own : (own.Length == 0 ? fp : fp + ", " + own);
                            changes.AddRange(FixOffers.FormChanges(method, form.Name, combined));
                        }
                    }
                }
                return SourceText.From(file.Text).WithChanges(changes.OrderBy(c => c.Span.Start)).ToString();
            }

            // The forms C# refuses, with its words: a class's where an error is in it, a form's where an error names its
            // message by the old name (a call of `Start()` elsewhere); "*" where it names none
            Dictionary<string, string> Broken(Compilation compilation, List<Diagnostic> broken, List<Form> tried)
            {
                var otherwise = new Dictionary<string, string>(StringComparer.Ordinal);
                foreach (var error in broken)
                {
                    string why = $"its new form doesn't compile: {error.GetMessage()} ({error.Id})";
                    var file = FileOf(error.Location.SourceTree);
                    var type = error.Location.SourceTree?.GetRoot().FindNode(error.Location.SourceSpan, false, true).FirstAncestorOrSelf<ClassDeclarationSyntax>();
                    var mine = tried.Where(f => file == f.File && type?.Identifier.ValueText == f.Class).ToList();
                    var named = tried.Where(f => error.GetMessage().Contains($"'{f.Message}'")).ToList();
                    if (mine.Count == 0 && named.Count == 0)
                        otherwise["*"] = why;
                    foreach (var form in mine)
                        otherwise[form.Key] = why;
                    foreach (var form in named)
                        otherwise[form.Id] = why;
                }
                return otherwise;
            }

            // The forms the lowering writes otherwise than it wrote the marked messages, but for the names: what it says of
            // the scripts, and its Purr, a declaration at a time in order. A difference is a form's where it is in the
            // form's method or names it, its class's where it is only of the class, "*" where it is of none of them
            Dictionary<string, string> Otherwise(LoweringResult lowering, Compilation compilation, List<Form> tried)
            {
                var otherwise = new Dictionary<string, string>(StringComparer.Ordinal);
                var was = Said(last, lastCompilation, null);
                var now = Said(lowering.Diagnostics, compilation, tried);
                foreach (var key in was.Keys.Union(now.Keys).Where(k => Count(was, k) != Count(now, k)))
                {
                    var (said, at, method) = now.TryGetValue(key, out var n) ? n[0] : was[key][0];
                    var hit = tried.Where(f => at == f.Key && (f.Message == method || f.Name == method)).ToList();
                    string why = $"the new name gives another error: {said}";
                    if (hit.Count > 0)
                        foreach (var form in hit)
                            otherwise[form.Id] = why;
                    else if (tried.Any(f => at == f.Key))
                        otherwise[at] = why;
                    else
                        otherwise["*"] = why;
                }
                var before = Blocks(lastPurr, null);
                var after = Blocks(lowering.Purr, tried);
                if (before.SequenceEqual(after))
                    return otherwise;
                var differ = Apart(before, after).Concat(Apart(after, before)).ToList();
                if (differ.Count == 0)   // The same declarations in another order: the first that moved
                    differ = before.Zip(after, (a, b) => (a, b)).Where(p => p.a != p.b).Take(1).SelectMany(p => new[] { p.a, p.b }).ToList();
                foreach (var block in differ)
                {
                    var hit = tried.Where(f => Regex.IsMatch(block, $@"(?<![A-Za-z0-9_]){Regex.Escape(f.Class)}[_.]{Regex.Escape(f.Message)}(?![A-Za-z0-9_])")).ToList();
                    if (hit.Count > 0)
                    {
                        foreach (var form in hit)
                            if (!otherwise.ContainsKey(form.Id))
                                otherwise[form.Id] = Why(block, new[] { form });
                        continue;
                    }
                    var classes = tried.Where(f => Regex.IsMatch(block, $@"(?<![A-Za-z0-9_]){Regex.Escape(f.Class)}[_.]")).ToList();
                    if (classes.Count == 0)
                        otherwise["*"] = Why(block, null);
                    foreach (var form in classes)
                        if (!otherwise.ContainsKey(form.Key))
                            otherwise[form.Key] = Why(block, tried.Where(f => f.Key == form.Key));
                }
                return otherwise;
            }

            static int Count(Dictionary<string, List<(string, string, string)>> said, string key) => said.TryGetValue(key, out var list) ? list.Count : 0;

            // What a lowering says that is no hint, by its id, file and words with the forms' names read as the messages',
            // each with the words, the class it is in and the method
            Dictionary<string, List<(string, string, string)>> Said(IReadOnlyList<LoweringDiagnostic> diagnostics, Compilation compilation, List<Form> forms)
            {
                var said = new Dictionary<string, List<(string, string, string)>>(StringComparer.Ordinal);
                foreach (var d in diagnostics.Where(d => !d.IsHint && d.Id != FormSaid))
                {
                    string message = Regex.Replace(d.Message, @"\d+", "0");   // A line it names moves where a mark's line goes
                    foreach (var form in forms ?? new List<Form>())
                        message = Regex.Replace(message, $@"(?<![A-Za-z0-9_]){Regex.Escape(form.Name)}(?![A-Za-z0-9_])", form.Message);
                    var file = FileOf(d.Location.SourceTree);
                    var node = d.Location.SourceTree?.GetRoot().FindNode(d.Location.SourceSpan, false, true);
                    var type = node?.FirstAncestorOrSelf<ClassDeclarationSyntax>();
                    string at = file == null || type == null ? null : file.Path + "|" + type.Identifier.ValueText;
                    string key = d.Id + "\0" + (file?.Path ?? "") + "\0" + message;
                    if (!said.TryGetValue(key, out var list))
                        said[key] = list = new List<(string, string, string)>();
                    list.Add((d.Message, at, node?.FirstAncestorOrSelf<MethodDeclarationSyntax>()?.Identifier.ValueText));
                }
                return said;
            }

            // The Purr's declarations, a blank line apart, with the forms' names read as the messages' (`Mover_OnTick`
            // as `Mover_Update`) and a shown line's number, which its method's name is in, set aside
            static List<string> Blocks(string purr, List<Form> forms)
            {
                string text = Regex.Replace(purr.Replace("\r\n", "\n"), @"\bline = -?\d+", "line = 0");
                foreach (var form in forms ?? new List<Form>())
                {
                    text = Regex.Replace(text, $@"(?<![A-Za-z0-9_]){Regex.Escape(form.Class)}_{Regex.Escape(form.Name)}(?![A-Za-z0-9])", form.Class + "_" + form.Message);
                    text = Regex.Replace(text, $@"(?<![A-Za-z0-9_]){Regex.Escape(form.Class)}\.{Regex.Escape(form.Name)}(?![A-Za-z0-9_])", form.Class + "." + form.Message);
                }
                return Regex.Split(text, @"\n[ \t]*\n").Select(b => b.Trim()).Where(b => b.Length > 0).ToList();
            }

            // The blocks of `a` that `b` hasn't, as many times as `a` has them more
            static IEnumerable<string> Apart(List<string> a, List<string> b)
            {
                var left = b.GroupBy(x => x).ToDictionary(g => g.Key, g => g.Count(), StringComparer.Ordinal);
                foreach (var block in a)
                {
                    if (left.TryGetValue(block, out int n) && n > 0)
                        left[block] = n - 1;
                    else
                        yield return block;
                }
            }

            // Why a declaration the lowering writes otherwise keeps messages under Unity's names
            static string Why(string block, IEnumerable<Form> forms)
            {
                if (Regex.IsMatch(block, @"_TurnedOn\b|_TurnedOff\b|_Enabled\b|_Disabled\b|_Started\b|UnityEngine\.(Unstarted|Unawoken|Inactive|Enabling|Disabling)\b"))
                    return "the game turns objects on and off (`SetActive`, `enabled`), which would run differently under the new name";
                if (block.Contains("LateUpdate") || forms != null && forms.Any(f => f.Message == "LateUpdate"))
                    return "`LateUpdate` runs after every `Update` and `FixedUpdate`";
                return "the game would run differently under the new name";
            }

            // Each marked message's record says its form, or why it keeps Unity's name
            void Say(List<Form> forms, List<Form> taken)
            {
                foreach (var form in forms)
                {
                    var record = records.FirstOrDefault(r => r.Step == "mark" && r.File == form.File && r.Class == form.Class && r.Member == form.Message);
                    if (record == null)
                        continue;
                    if (taken.Contains(form))
                    {
                        foreach (var other in records.Where(r => r.File == form.File && r.Class == form.Class && r.Member == form.Message))
                            other.Member = form.Name;
                        record.What = form.Tick
                            ? $"`{form.Message}` is now `[Simulate] void {form.Name}()`"
                            : $"`{form.Message}` is now `[{Lowerer.HandlerAttribute(form.Heard)}] {(form.Coroutine ? "IEnumerator" : "void")} {form.Name}({Lowerer.HandlerParameters(form.Heard)})`";
                    }
                    else if (form.Left != null)
                        record.Why += $" It keeps Unity's name because {form.Left.TrimEnd('.')}.";
                }
            }
        }
    }
}
