// One pass of the porter over the files from their text as read: steps 1 and 2 as written, then rounds of the lowering
// and the fixes it asks for until nothing changes. A pass that learns the lowering refuses a mark or a command it made
// says so, and the next pass starts again from the files as read without it.

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;
using Microsoft.CodeAnalysis.Text;
using PurrNet.Cheetah.CSharp.CodeFixes;

namespace PurrNet.Cheetah.CSharp.Porting
{
    // A change as recorded: its file, its step, and what in the file as ported it is at (a class, a member of it, or a
    // using), whose line is read once the port is done
    sealed class PortRecord
    {
        public PortText File;
        public string Step, Class, Member, Using, What, Why;
        public bool ChangesWhoRuns;
        // A run wrapped in View(...): its first line's text, by which its View is found once the port is done, and the
        // how-manyeth View of its class it was when wrapped, where a later step changed that text (Porter.Left, LineOf)
        public string ViewLine;
        public int View = -1;
    }

    public static partial class Porter
    {
        // The fixes the porter applies that keep what the script means (step 5; step 3's `partial` with them): the
        // field of a data struct made public (it was the struct's all along; Unity's Inspector shows it now), the
        // player who sent a command taken (an optional parameter no caller passes), a command called by its bare
        // name made a call of it, a struct field's initializer on C# 9 written as [Default] (the same value), and a
        // value a shown line reads worked out on the line before (the line read it right there, as the simulation
        // now does; shown, it would read it later).
        static readonly HashSet<string> Keeps = new HashSet<string>(StringComparer.Ordinal) { "PCS0540", "PCS0004", "PCS0036", "CS7036", "CS8773", "PCS0544", "PCS0588" };

        sealed partial class Pass
        {
            readonly PortRequest request;
            readonly List<PortText> files;
            readonly PortPlan plan;
            readonly Dictionary<string, string> refusedMarks, refusedCommands;
            readonly HashSet<string> asks;   // The commands made beside a method for a script left alone (LeftAloneCalls), by key
            readonly Dictionary<string, string> promoted;   // Scripts that look like presentation found changing the match: by path, why (Promote)
            readonly Dictionary<string, string> notAsked = new Dictionary<string, string>(StringComparer.Ordinal);  // A call in a script left alone not made a command's: why, by its method's key
            readonly PortResult result;
            readonly HashSet<string> players;   // The files a pass wrote a PlayerID into that had no `using PurrNet;`, by path
            bool learnedPlayers;
            readonly List<PortRecord> records = new List<PortRecord>();
            readonly Dictionary<string, PortText> marked = new Dictionary<string, PortText>(StringComparer.Ordinal);
            readonly Dictionary<string, HashSet<string>> commands = new Dictionary<string, HashSet<string>>(StringComparer.Ordinal);
            readonly List<string> madeLast = new List<string>();   // The commands the last round made, which C# compiled before
            IReadOnlyList<LoweringDiagnostic> last = new LoweringDiagnostic[0];
            Compilation lastCompilation;
            List<Diagnostic> errors = new List<Diagnostic>();

            public Pass(PortRequest request, List<PortText> files, PortPlan plan, Dictionary<string, string> refusedMarks, Dictionary<string, string> refusedCommands,
                HashSet<string> asks, Dictionary<string, string> promoted, HashSet<string> players, PortResult result)
            {
                this.players = players;
                this.request = request;
                this.promoted = promoted;
                this.files = files;
                this.plan = plan;
                this.refusedMarks = refusedMarks;
                this.refusedCommands = refusedCommands;
                this.asks = asks;
                this.result = result;
            }

            // True where the pass learned a refusal and must start over
            public bool Run()
            {
                Simulated();
                for (int round = 0; round < Rounds; round++)
                {
                    var compilation = Compile();
                    // A file that now names a PlayerID (a command's sender) and has no `using PurrNet;`: the pass starts
                    // over with the using written first, so every line it says is a line of the file as it ends
                    if (learnedPlayers)
                        return true;
                    errors = compilation.GetDiagnostics().Where(d => d.Severity == DiagnosticSeverity.Error).ToList();
                    if (errors.Count > 0)
                    {
                        if (MendCSharp(compilation))
                            continue;
                        if (CommandsBroke(compilation))
                            return true;
                        // The lowering wasn't asked of the scripts as they end: what it said of them a round before
                        // is of other text
                        last = new LoweringDiagnostic[0];
                        lastCompilation = null;
                        return false;
                    }
                    var lowering = Lowerer.LowerForPort(compilation, request.Root, request.InProject, request.InputManager);
                    result.Lowerings++;
                    last = lowering.Diagnostics;
                    lastCompilation = compilation;
                    lastPurr = lowering.Purr;
                    if (Refused())
                        return true;
                    if (Promote())
                        return true;
                    madeLast.Clear();
                    if (Agents())
                        continue;
                    if (Fix(Keeps))
                        continue;
                    if (Views())
                        continue;
                    if (Commands())
                        continue;
                    if (LeftAloneCalls())
                        continue;
                    Forms();
                    return false;
                }
                result.Stopped = $"the port stopped after {Rounds} rounds with fixes left. Run it again to continue.";
                return false;
            }

            // ---- Steps 1 and 2: the class made simulated, the using, and Unity's messages marked ----

            void Simulated()
            {
                // `using PurrNet;` in a file an earlier pass wrote a PlayerID into: PurrNet's type, which a player of
                // a match is
                foreach (var file in files.Where(f => players.Contains(f.Path)))
                {
                    file.Text = FixOffers.WithUsing((CompilationUnitSyntax)CSharpSyntaxTree.ParseText(file.Text, request.Parse, file.Path).GetRoot(), "PurrNet").ToFullString();
                    Record(file, "using", null, null, "`using PurrNet;`", "for `PlayerID`, the player who sent a command.", "PurrNet");
                }
                foreach (var file in files.Where(plan.Ported.Contains))
                {
                    var root = (CompilationUnitSyntax)CSharpSyntaxTree.ParseText(file.Text, request.Parse, file.Path).GetRoot();
                    var replace = new Dictionary<SyntaxNode, SyntaxNode>();
                    bool any = false;
                    foreach (var type in root.DescendantNodes().OfType<ClassDeclarationSyntax>())
                    {
                        string key = PortPlan.Key(file, type.Identifier.ValueText);
                        if (!plan.Converted.Contains(key))
                            continue;
                        any = true;
                        if (plan.DirectBase.Contains(key) && type.BaseList?.Types.FirstOrDefault()?.Type is TypeSyntax mono
                            && (mono is IdentifierNameSyntax || mono is QualifiedNameSyntax || mono is AliasQualifiedNameSyntax))
                        {
                            replace[mono] = SyntaxFactory.IdentifierName("SimulatedIdentity").WithTriviaFrom(mono);
                            Record(file, "simulated", type.Identifier.ValueText, null, "`MonoBehaviour` is now `SimulatedIdentity`",
                                "its code runs in the match, the same on every machine."
                                + (plan.Reached.TryGetValue(file, out var reached) ? " " + reached : ""));
                        }
                        else if (plan.Under.TryGetValue(key, out var over))
                            Record(file, "under", type.Identifier.ValueText, null, $"`{type.Identifier.ValueText}` is simulated through `{over}`",
                                $"it derives from `{over}`, which is now simulated.");
                        foreach (var method in type.Members.OfType<MethodDeclarationSyntax>())
                        {
                            string mark = MessageMark(method);
                            if (mark == null)
                                continue;
                            string at = MethodKey(file, type, method);
                            if (refusedMarks.ContainsKey(at))
                                continue;
                            // A click asked of the server: the message stays plain C#, and the methods it calls are made
                            // commands as they change the match (Porter.Plain.cs)
                            if (plan.PlainMessages.TryGetValue(at, out var plain))
                            {
                                records.Add(new PortRecord
                                {
                                    File = file, Step = "plain", Class = type.Identifier.ValueText, Member = method.Identifier.ValueText, ChangesWhoRuns = true,
                                    What = $"`{method.Identifier.ValueText}` stays plain C#, not [{mark}]", Why = plain.Why,
                                });
                                continue;
                            }
                            replace[method] = FixOffers.Marked(method, mark, root);
                            marked[at] = file;
                            Record(file, "mark", type.Identifier.ValueText, method.Identifier.ValueText, $"`{method.Identifier.ValueText}` is now [{mark}]",
                                Lowerer.MarkSaid(method.Identifier.ValueText) + (plan.PlainRefused.TryGetValue(at, out var notPlain) ? " But " + notPlain : ""));
                        }
                    }
                    if (!any)
                        continue;
                    var changed = (CompilationUnitSyntax)root.ReplaceNodes(replace.Keys, (was, now) => replace[was]);
                    if (!changed.Usings.Any(u => u.Alias == null && u.StaticKeyword.IsKind(SyntaxKind.None) && u.Name.ToString() == "PurrNet.Cheetah"))
                    {
                        changed = FixOffers.WithUsing(changed, "PurrNet.Cheetah");
                        Record(file, "using", null, null, "`using PurrNet.Cheetah;`", "for `SimulatedIdentity`, `[Simulate]`, `[On<T>]` and `[Command]`.", "PurrNet.Cheetah");
                    }
                    file.Text = changed.ToFullString();
                }
            }

            // The mark a method of a class made simulated takes as Unity's message, as the lowering says (Lowerer.MarkFor):
            // one Unity sends (no parameter, the Collision or Collider of a touch, or OnJointBreak's force; void, or a
            // coroutine), not marked already, and not an override (the method it overrides is the one marked:
            // Identity.Inherit). Null for any other
            static string MessageMark(MethodDeclarationSyntax method)
            {
                string mark = Lowerer.MarkAttributeFor(method.Identifier.ValueText);
                if (mark == null || method.TypeParameterList != null || method.Modifiers.Any(SyntaxKind.StaticKeyword) || method.Modifiers.Any(SyntaxKind.OverrideKeyword)
                    || method.Modifiers.Any(SyntaxKind.AbstractKeyword) || method.Body == null && method.ExpressionBody == null)
                    return null;
                if (method.AttributeLists.SelectMany(l => l.Attributes).Any(a => IsMark(a.Name.ToString())))
                    return null;
                var parameters = method.ParameterList.Parameters;
                if (parameters.Count > 1 || parameters.Count == 1 && !(parameters[0].Type?.ToString() is string given && IsGiven(method.Identifier.ValueText, given)))
                    return null;
                string returns = method.ReturnType.ToString();
                return returns == "void" || returns.EndsWith("IEnumerator", StringComparison.Ordinal) ? mark : null;
            }

            static readonly HashSet<string> Given = new HashSet<string>(StringComparer.Ordinal) { "Collision", "Collider", "Collision2D", "Collider2D" };

            static bool IsGiven(string message, string type) =>
                Given.Contains(type.Split('.').Last()) || message == "OnJointBreak" && (type == "float" || type.Split('.').Last() == "Single");

            static bool IsMark(string name)
            {
                int lt = name.IndexOf('<');
                string bare = (lt >= 0 ? name.Substring(0, lt) : name).Split('.').Last();
                if (bare.EndsWith("Attribute", StringComparison.Ordinal))
                    bare = bare.Substring(0, bare.Length - "Attribute".Length);
                return bare == "Simulate" || bare == "On" || bare == "View" || bare == "Command" || bare == "ShouldPredict";
            }

            // ---- The rounds ----

            Compilation Compile()
            {
                var trees = new List<SyntaxTree>();
                foreach (var file in files.Where(f => !f.Apart))
                {
                    var tree = CSharpSyntaxTree.ParseText(file.Text, request.Parse, file.Path);
                    // A file the port wrote a PlayerID into (a command's sender) needs `using PurrNet;`, whose type it
                    // is: learned, and the pass starts over (Run)
                    if (file.Text != file.Original && FixOffers.WithPlayers(tree.GetRoot()) != tree.GetRoot())
                        learnedPlayers |= players.Add(file.Path);
                    trees.Add(tree);
                }
                Compilation compilation = CSharpCompilation.Create(request.Assembly, trees, request.References, request.Options);
                // Commands' calls, as Unity's compile writes them with the same generator
                CSharpGeneratorDriver.Create(new Generator().AsSourceGenerator()).WithUpdatedParseOptions(request.Parse)
                    .RunGeneratorsAndUpdateCompilation(compilation, out compilation, out _);
                return compilation;
            }

            PortText FileOf(SyntaxTree tree) => tree == null ? null : files.FirstOrDefault(f => f.Path == tree.FilePath);

            // A diagnostic's method, as a key the passes share: the file, the class and the method's name
            string MethodAt(Location location, out MethodDeclarationSyntax method)
            {
                method = null;
                var file = FileOf(location.SourceTree);
                if (file == null)
                    return null;
                var node = location.SourceTree.GetRoot().FindNode(location.SourceSpan, false, true);
                method = node.FirstAncestorOrSelf<MethodDeclarationSyntax>();
                var type = method?.FirstAncestorOrSelf<ClassDeclarationSyntax>();
                return type == null ? null : MethodKey(file, type, method);
            }

            static string MethodKey(PortText file, ClassDeclarationSyntax type, MethodDeclarationSyntax method) =>
                PortPlan.Key(file, type.Identifier.ValueText) + "." + method.Identifier.ValueText;

            // A mark the lowering refuses (what it says of the head of a method the porter marked: its name, its
            // parameters, as PCS0519 and PCS0017 say them), or a command it made that the lowering doesn't take as
            // written (what it says of the method now that it didn't before): learned, and the pass starts over
            // without it
            bool Refused()
            {
                bool learned = false;
                // (...but for a line a View mends, which the step after wraps: Porter.Views.cs)
                foreach (var d in last.Where(d => !d.IsHint && d.Id != FormSaid && d.Id != ApartId && !Keeps.Contains(d.Id)))
                {
                    string at = MethodAt(d.Location, out var method);
                    if (at == null || !marked.ContainsKey(at) || refusedMarks.ContainsKey(at))
                        continue;
                    int body = method.Body?.SpanStart ?? method.ExpressionBody?.SpanStart ?? method.Span.End;
                    if (d.Id == "PCS0519" || d.Location.SourceSpan.Start < body)
                    {
                        refusedMarks[at] = d.Message;
                        learned = true;
                    }
                }
                foreach (var made in commands)
                {
                    var now = last.Where(d => !d.IsHint && d.Id != ApartId && !Keeps.Contains(d.Id) && MethodAt(d.Location, out _) == made.Key).Select(d => d.Message).Where(m => !made.Value.Contains(m)).ToList();
                    if (now.Count > 0 && !refusedCommands.ContainsKey(made.Key))
                    {
                        refusedCommands[made.Key] = string.Join(" ", now.Distinct());
                        learned = true;
                    }
                }
                return learned;
            }

            // C#'s own errors that the port itself made, mended as the fixes for them write: a name the API's using made
            // ambiguous keeps the type it meant before it (CS0104), and the others in Keeps. False where none is
            // mended: what is left is then C#'s, and the lowering isn't asked
            bool MendCSharp(Compilation compilation)
            {
                var edits = new Dictionary<PortText, PortEdits>();
                var said = new List<PortRecord>();
                foreach (var error in errors)
                {
                    var file = FileOf(error.Location.SourceTree);
                    if (file == null || !plan.Ported.Contains(file) || error.Id != "CS0104" && !Keeps.Contains(error.Id))
                        continue;
                    var tree = error.Location.SourceTree;
                    var model = compilation.GetSemanticModel(tree);
                    var offers = FixOffers.For(error.Id, error.GetMessage(), error.Location.SourceSpan, tree.GetRoot(), () => model);
                    FixOffer offer;
                    string what = null, why = null;
                    if (error.Id == "CS0104")
                    {
                        var name = tree.GetRoot().FindNode(error.Location.SourceSpan, false, true) as IdentifierNameSyntax;
                        var meant = name == null ? null : MeantBefore(file, name.Identifier.ValueText);
                        offer = offers.FirstOrDefault(o => meant != null && o.Key == "CS0104:alias:" + meant) ?? offers.FirstOrDefault(o => o.Key.StartsWith("CS0104:alias:", StringComparison.Ordinal));
                        if (offer == null)
                            continue;
                        string type = offer.Key.Substring("CS0104:alias:".Length);
                        string alias = name.Identifier.ValueText;
                        what = $"`using {alias} = {type};`";
                        why = $"`{alias}` is in `PurrNet.Cheetah` and another namespace. The alias keeps what it meant before (`{type}`).";
                        said.Add(new PortRecord { File = file, Step = "names", Using = alias, What = what, Why = why });
                    }
                    else
                    {
                        offer = offers.FirstOrDefault();
                        if (offer == null)
                            continue;
                        said.Add(new PortRecord { File = file, Step = "fix", What = offer.Title, Why = error.GetMessage() });
                    }
                    if (!edits.TryGetValue(file, out var mine))
                        edits[file] = mine = new PortEdits();
                    if (!mine.Take(Changes(tree, offer)))
                        said.RemoveAt(said.Count - 1);
                }
                foreach (var pair in edits)
                    pair.Key.Text = pair.Value.Apply(pair.Key.Text);
                records.AddRange(said);
                return edits.Values.Any(e => e.Taken.Count > 0);
            }

            // The type a name meant in the file as it was read, before the port's using came in
            string MeantBefore(PortText file, string name)
            {
                var game = files.Where(f => !f.Apart).ToList();
                var trees = game.Select(f => CSharpSyntaxTree.ParseText(f.Original, request.Parse, f.Path)).ToList();
                var compilation = CSharpCompilation.Create(request.Assembly, trees, request.References, request.Options);
                var tree = trees[game.IndexOf(file)];
                var model = compilation.GetSemanticModel(tree);
                foreach (var node in tree.GetRoot().DescendantNodes().OfType<IdentifierNameSyntax>().Where(n => n.Identifier.ValueText == name))
                {
                    var symbol = model.GetSymbolInfo(node).Symbol;
                    var type = symbol as INamedTypeSymbol ?? symbol?.ContainingType;
                    if (type != null && type.Name == name)
                        return type.ToDisplayString();
                }
                return null;
            }

            static IEnumerable<TextChange> Changes(SyntaxTree tree, FixOffer offer)
            {
                var root = offer.Apply();
                return root.SyntaxTree.GetChanges(tree);
            }

            // Steps 3 and 5: every fix of these ids the lowering's diagnostics in the ported files are offered, the first
            // offered for each, those that meet another waiting for the next round
            bool Fix(HashSet<string> ids)
            {
                var edits = new Dictionary<PortText, PortEdits>();
                var said = new List<PortRecord>();
                foreach (var d in last.Where(d => ids.Contains(d.Id)))
                {
                    var file = FileOf(d.Location.SourceTree);
                    if (file == null || !plan.Ported.Contains(file))
                        continue;
                    var tree = d.Location.SourceTree;
                    var model = lastCompilation.GetSemanticModel(tree);
                    var offer = FixOffers.For(d.Id, d.Message, d.Location.SourceSpan, tree.GetRoot(), () => model).FirstOrDefault();
                    if (offer == null)
                        continue;
                    if (!edits.TryGetValue(file, out var mine))
                        edits[file] = mine = new PortEdits();
                    if (!mine.Take(Changes(tree, offer)))
                        continue;
                    var node = tree.GetRoot().FindNode(d.Location.SourceSpan, false, true);
                    var type = node.FirstAncestorOrSelf<TypeDeclarationSyntax>();
                    if (d.Id == "PCS0540")
                        said.Add(new PortRecord { File = file, Step = "partial", Class = type?.Identifier.ValueText, What = "`partial`", Why = d.Message });
                    else
                        said.Add(new PortRecord { File = file, Step = "fix", Class = type?.Identifier.ValueText, Member = MemberName(node), What = offer.Title, Why = d.Message });
                }
                foreach (var pair in edits)
                    pair.Key.Text = pair.Value.Apply(pair.Key.Text);
                records.AddRange(said);
                return said.Count > 0;
            }

            static string MemberName(SyntaxNode node)
            {
                var member = node.FirstAncestorOrSelf<MemberDeclarationSyntax>(m => m is MethodDeclarationSyntax || m is FieldDeclarationSyntax || m is PropertyDeclarationSyntax);
                return member switch
                {
                    MethodDeclarationSyntax m => m.Identifier.ValueText,
                    PropertyDeclarationSyntax p => p.Identifier.ValueText,
                    FieldDeclarationSyntax f => f.Declaration.Variables.First().Identifier.ValueText,
                    _ => null,
                };
            }

            // Step 4: a method of a simulated class that changes simulation state and that nothing the simulation runs
            // reaches is made a command, as the first of the lowering's ways out says (PCS0506, PCS0532: "make it a
            // command itself"), one a method, those the lowering refused made so in an earlier pass aside
            bool Commands()
            {
                var edits = new Dictionary<PortText, PortEdits>();
                var said = new List<PortRecord>();
                var made = new HashSet<string>(StringComparer.Ordinal);
                var above = Above();
                foreach (var d in last.Where(d => d.Id == "PCS0506" || d.Id == "PCS0532"))
                {
                    var file = FileOf(d.Location.SourceTree);
                    string at = MethodAt(d.Location, out var method);
                    // Under the method plain C#'s call runs, which is made the command instead (Porter.Under.cs). In a
                    // round that makes one, the others wait for the next, which lowers the scripts with it a command: what
                    // they change may be the simulation's code by then
                    Top top = null;
                    if (at != null && above.TryGetValue(at, out top))
                        (at, method, file) = (top.Key, top.Method, top.File);
                    else if (above.Count > 0)
                        continue;
                    if (file == null || at == null || !plan.Ported.Contains(file) || made.Contains(at) || commands.ContainsKey(at) || refusedCommands.ContainsKey(at))
                        continue;
                    var type = method.FirstAncestorOrSelf<ClassDeclarationSyntax>();
                    string key = PortPlan.Key(file, type.Identifier.ValueText);
                    if (!plan.Converted.Contains(key) && !plan.Identities.Contains(key))
                        continue;
                    var tree = method.SyntaxTree;
                    var model = lastCompilation.GetSemanticModel(tree);
                    // A method subscribed to a simulated script's event (`lever.Pulled += Open;`) is the simulation's, which
                    // a raise calls: nothing is made of it. A raise in plain C# is said where it is, and its method is what
                    // is made a command (Lowerer.Identity.Events.cs, `PlainRaises`)
                    if (model.GetDeclaredSymbol(method) is IMethodSymbol handed && SubscribedToSimulated(handed))
                        continue;
                    var whole = tree.GetRoot();
                    var offer = top != null ? new FixOffer($"Make {method.Identifier.ValueText} a command", d.Id + ":command", () => whole.ReplaceNode(method, FixOffers.AsCommand(method, whole)))
                        : FixOffers.For(d.Id, d.Message, d.Location.SourceSpan, whole, () => model).FirstOrDefault(o => o.Key.EndsWith(":command", StringComparison.Ordinal));
                    if (offer == null)
                        continue;
                    // A value it returns: a command returns none, as the server runs it at a tick after the call. Where no
                    // script reads the value, the method is made `void` with the command; where one does, it isn't made one
                    string returns = method.ReturnType.ToString(), voided = null;
                    if (returns != "void" && !returns.EndsWith("IEnumerator", StringComparison.Ordinal) && model.GetDeclaredSymbol(method) is IMethodSymbol declared)
                    {
                        if (ReadsValue(declared, returns) is string reads)
                        {
                            refusedCommands[at] = $"a command returns nothing, but {reads}";
                            continue;
                        }
                        if (Voided(method) is MethodDeclarationSyntax plain)
                        {
                            var root = tree.GetRoot();
                            offer = new FixOffer(offer.Title, offer.Key, () => root.ReplaceNode(method, FixOffers.AsCommand(plain, root)));
                            voided = returns;
                        }
                    }
                    if (!edits.TryGetValue(file, out var mine))
                        edits[file] = mine = new PortEdits();
                    if (!mine.Take(Changes(tree, offer)))
                        continue;
                    made.Add(at);
                    madeLast.Add(at);
                    // What the lowering says of the method as it is, which a command it takes says no more of
                    commands[at] = new HashSet<string>(last.Where(x => !x.IsHint && x.Id != ApartId && !Keeps.Contains(x.Id) && MethodAt(x.Location, out _) == at).Select(x => x.Message), StringComparer.Ordinal);
                    string name = method.Identifier.ValueText;
                    said.Add(new PortRecord
                    {
                        File = file, Step = "command", Class = type.Identifier.ValueText, Member = name, ChangesWhoRuns = true,
                        What = $"`{name}` is now a [Command]",
                        Why = (top != null ? OneCommand(top, Callers(top.Symbol))
                            : $"it changes simulation state from plain C# ({Callers(model.GetDeclaredSymbol(method))}). Calling it now asks the server, and it runs on every machine.")
                            + (voided != null ? $" It now returns `void`, not `{voided}`, because a command can't return a value." : ""),
                    });
                }
                foreach (var pair in edits)
                    pair.Key.Text = pair.Value.Apply(pair.Key.Text);
                records.AddRange(said);
                return said.Count > 0;
            }

            // A script left alone as presentation (a Camera's, a Text's) whose own code changes the match, as the lowering
            // says (`Money -= cost`, line 75): only a simulated class's code can, so it is made simulated, said with why, and
            // the pass starts over with it. A call it makes of a simulated class's method is LeftAloneCalls' instead
            bool Promote()
            {
                bool learned = false;
                foreach (var d in last.Where(d => (d.Id == "PCS0506" || d.Id == "PCS0532") && !d.Message.Contains("Call it from a [Command] method, and call that here")))
                {
                    var file = FileOf(d.Location.SourceTree);
                    if (file == null || !plan.Looks.Contains(file) || promoted.ContainsKey(file.Path))
                        continue;
                    var node = d.Location.SourceTree.GetRoot().FindNode(d.Location.SourceSpan, false, true);
                    var method = node.FirstAncestorOrSelf<MemberDeclarationSyntax>(m => m is MethodDeclarationSyntax || m is PropertyDeclarationSyntax);
                    // ...but not for a change made in one of Unity's messages that reads a device (`if
                    // (Input.GetKeyDown(...)) Bank.Money -= 10;` in `Update`): marked, it would read the devices of the
                    // object's owner, and nobody owns a script of the scene's. The lowering's words say what to write
                    if (method is MethodDeclarationSyntax message && Lowerer.MarkFor(message.Identifier.ValueText) != null && ReadsDevice(message))
                        continue;
                    string name = method is MethodDeclarationSyntax m ? m.Identifier.ValueText
                        : method?.FirstAncestorOrSelf<PropertyDeclarationSyntax>()?.Identifier.ValueText ?? "its code";
                    string statement = node.FirstAncestorOrSelf<StatementSyntax>()?.ToString().Trim() ?? node.ToString();
                    if (statement.Length > 60)
                        statement = statement.Substring(0, 57) + "...";
                    promoted[file.Path] = $"`{name}` changes the match (`{statement}`, line {d.Location.GetLineSpan().StartLinePosition.Line + 1})";
                    learned = true;
                }
                return learned;
            }

            // Whether a method reads a key, a button, the mouse, a touch or a stick, Unity's old way or the Input System's
            static bool ReadsDevice(MethodDeclarationSyntax method) =>
                method.DescendantNodes().OfType<IdentifierNameSyntax>().Any(n => n.Identifier.ValueText is string name
                    && (name == "Input" || name == "Mouse" || name == "Keyboard" || name == "Gamepad" || name == "Touchscreen" || name == "Joystick"));

            // A method of a simulated class the simulation calls that a script the port leaves alone calls too, as a line of
            // its own (a selection's `unit.SetSelected(true)`, an order's `u.Attack(target)`): simulation code doesn't call
            // a command (PCS0106), so the method stays as it is, and a command is made beside it that calls it
            // (`RequestAttack`), which the script left alone calls instead, as the lowering says ("Call it from a [Command]
            // method, and call that here"). A call that can't be made so is said, with why (notAsked)
            bool LeftAloneCalls()
            {
                var edits = new Dictionary<PortText, PortEdits>();
                var said = new List<PortRecord>();
                var made = new Dictionary<string, string>(StringComparer.Ordinal);   // A method's key -> the command made beside it this round
                foreach (var d in last.Where(d => d.Id == "PCS0506" && d.Message.Contains("Call it from a [Command] method, and call that here")))
                {
                    var file = FileOf(d.Location.SourceTree);
                    if (file == null || !file.Chosen || file.Apart || !plan.LeftAlone.ContainsKey(file))
                        continue;
                    var tree = d.Location.SourceTree;
                    var model = lastCompilation.GetSemanticModel(tree);
                    string from = MethodAt(d.Location, out var caller);
                    var call = tree.GetRoot().FindNode(d.Location.SourceSpan, false, true).FirstAncestorOrSelf<InvocationExpressionSyntax>();
                    // A script's: a plain class's or an asset's method may be what the simulation reaches one day, and a
                    // command asked from there would be asked by every machine
                    if (from == null || call == null || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol target)
                        || !(model.GetDeclaredSymbol(caller)?.ContainingType is INamedTypeSymbol script) || !IsMonoBehaviour(script))
                        continue;
                    string why = AskedWhyNot(call, target, out var declared, out var type, out var targetFile);
                    string name = "Request" + target.Name;
                    string key = targetFile == null ? null : PortPlan.Key(targetFile, type.Identifier.ValueText) + "." + name;
                    if (why == null && refusedCommands.TryGetValue(key, out var refused))
                        why = $"`{name}` can't be a command: {Lower(refused)}";
                    // A method of that name there: the command this pass made in an earlier round, or the class's own
                    bool exists = why == null && type.Members.OfType<MethodDeclarationSyntax>().Any(m => m.Identifier.ValueText == name);
                    if (exists && !asks.Contains(key))
                        why = $"`{type.Identifier.ValueText}` already has a method named `{name}`";
                    if (why != null)
                    {
                        notAsked[from] = $"`{caller.Identifier.ValueText}` calls `{target.Name}` (line {d.Location.GetLineSpan().StartLinePosition.Line + 1}), which changes simulation state, but no command was made for it: {why.TrimEnd('.')}.";
                        continue;
                    }
                    // The call asks for the command: `u.RequestAttack(target)`
                    var callee = call.Expression is MemberAccessExpressionSyntax access ? access.Name : ((MemberBindingExpressionSyntax)call.Expression).Name;
                    if (!edits.TryGetValue(file, out var mine))
                        edits[file] = mine = new PortEdits();
                    var root = tree.GetRoot();
                    if (!mine.Take(Changes(tree, new FixOffer("", "", () => root.ReplaceNode(callee, SyntaxFactory.IdentifierName(name).WithTriviaFrom(callee))))))
                        continue;
                    string where = $"line {call.GetLocation().GetLineSpan().StartLinePosition.Line + 1} of {System.IO.Path.GetFileName(tree.FilePath)}";
                    said.Add(new PortRecord
                    {
                        File = file, Step = "command", Class = caller.FirstAncestorOrSelf<ClassDeclarationSyntax>()?.Identifier.ValueText, Member = caller.Identifier.ValueText, ChangesWhoRuns = true,
                        What = $"`{caller.Identifier.ValueText}` now calls `{name}` instead of `{target.Name}` ({where})",
                        Why = $"`{target.Name}` changes simulation state, but this script isn't simulated. The new [Command] `{name}` asks the server, and it runs on every machine.",
                    });
                    string at = KeyOf(target);
                    if (made.ContainsKey(at) || exists)
                        continue;
                    // The command, after the method: `[Command] public void RequestAttack(Unit target, [Sender] PlayerID sender = default) => Attack(target);`
                    var targetTree = declared.SyntaxTree;
                    var targetRoot = targetTree.GetRoot();
                    string line = FixOffers.Line(targetRoot).ToString(), indent = declared.GetLeadingTrivia().LastOrDefault(t => t.IsKind(SyntaxKind.WhitespaceTrivia)).ToString();
                    var parameters = declared.ParameterList.Parameters.Select(p => p.WithoutTrivia().ToString()).Concat(new[] { "[Sender] PlayerID sender = default" });
                    string visibility = declared.Modifiers.Any(SyntaxKind.PublicKeyword) ? "public " : declared.Modifiers.Any(SyntaxKind.InternalKeyword) ? "internal " : "";
                    var command = SyntaxFactory.ParseMemberDeclaration($"{line}{indent}[Command]{line}{indent}{visibility}void {name}({string.Join(", ", parameters)}) => "
                        + $"{target.Name}({string.Join(", ", declared.ParameterList.Parameters.Select(p => p.Identifier.ValueText))});{line}");
                    if (!edits.TryGetValue(targetFile, out var theirs))
                        edits[targetFile] = theirs = new PortEdits();
                    var placed = type.WithMembers(type.Members.Insert(type.Members.IndexOf(declared) + 1, command));
                    if (!theirs.Take(Changes(targetTree, new FixOffer("", "", () => targetRoot.ReplaceNode(type, placed)))))
                        continue;
                    made[at] = name;
                    asks.Add(key);
                    madeLast.Add(key);
                    commands[key] = new HashSet<string>(StringComparer.Ordinal);
                    said.Add(new PortRecord
                    {
                        File = targetFile, Step = "command", Class = type.Identifier.ValueText, Member = name, ChangesWhoRuns = true,
                        What = $"`{name}` is a new [Command] that calls `{target.Name}`",
                        Why = $"`{caller.Identifier.ValueText}` ({where}) isn't simulated, so it calls this to change simulation state.",
                    });
                }
                foreach (var pair in edits)
                    pair.Key.Text = pair.Value.Apply(pair.Key.Text);
                records.AddRange(said);
                return said.Count > 0;
            }

            // Why a call in a script left alone can't ask for a command made beside the method it calls; null where it can.
            // It needs a line of its own (what a command returns no one reads), a method of a class the port makes
            // simulated or that is simulated, called on an object (`unit.SetSelected(true)`), and parameters a command can
            // have as they are
            string AskedWhyNot(InvocationExpressionSyntax call, IMethodSymbol target, out MethodDeclarationSyntax declared, out ClassDeclarationSyntax type, out PortText file)
            {
                declared = null;
                type = null;
                file = null;
                foreach (var reference in target.OriginalDefinition.DeclaringSyntaxReferences)
                {
                    if (reference.GetSyntax() is MethodDeclarationSyntax method && method.FirstAncestorOrSelf<ClassDeclarationSyntax>() is ClassDeclarationSyntax owner && FileOf(method.SyntaxTree) is PortText found)
                    {
                        declared = method;
                        type = owner;
                        file = found;
                    }
                }
                if (declared == null || !plan.Ported.Contains(file))
                    return "it isn't a method of a simulated class";
                string key = PortPlan.Key(file, type.Identifier.ValueText);
                if (!plan.Converted.Contains(key) && !plan.Identities.Contains(key))
                    return "it isn't a method of a simulated class";
                if (!(call.Parent is ExpressionStatementSyntax || call.Parent is ConditionalAccessExpressionSyntax conditional && conditional.WhenNotNull == call && conditional.Parent is ExpressionStatementSyntax))
                    return $"this line uses what `{target.Name}` returns, and a command returns nothing";
                if (!(call.Expression is MemberAccessExpressionSyntax || call.Expression is MemberBindingExpressionSyntax))
                    return $"it's called without an object, like `unit.{target.Name}(...)`";
                if (target.IsStatic || target.IsGenericMethod || declared.Body == null && declared.ExpressionBody == null)
                    return target.IsStatic ? "it's static" : "it's generic or has no body";
                if (target.Parameters.Any(p => p.RefKind != RefKind.None || p.IsParams))
                    return "it has a `ref`, `out`, `in` or `params` parameter";
                return null;
            }

            // C#'s errors after the last round made commands, which C# compiled before them: a command a script hands on
            // as a delegate (`enemy.Died += OnEnemyDied`) no longer fits it with the player who sent it as a parameter
            // more. Each command an error names, or is in, is learned as refused in C#'s words, and the pass starts over
            // without it; where an error names none of them, each the round made is
            bool CommandsBroke(Compilation compilation)
            {
                if (madeLast.Count == 0)
                    return false;
                var why = new Dictionary<string, string>(StringComparer.Ordinal);
                foreach (var error in errors)
                {
                    var tree = error.Location.SourceTree;
                    var file = FileOf(tree);
                    if (file == null)
                        continue;
                    var model = compilation.GetSemanticModel(tree);
                    var node = tree.GetRoot().FindNode(error.Location.SourceSpan, false, true);
                    string where = $"line {error.Location.GetLineSpan().StartLinePosition.Line + 1} of {System.IO.Path.GetFileName(tree.FilePath)}";
                    // The commands the error's code names (a delegate handed one, a call C# can't choose for), else the
                    // one it is in, else, outside any method (an interface the class no longer implements), its class's
                    var names = new Dictionary<string, SimpleNameSyntax>(StringComparer.Ordinal);
                    foreach (var name in node.DescendantNodesAndSelf().OfType<SimpleNameSyntax>())
                    {
                        var info = model.GetSymbolInfo(name);
                        foreach (var method in (info.Symbol != null ? new[] { info.Symbol } : info.CandidateSymbols.ToArray()).OfType<IMethodSymbol>())
                        {
                            string key = KeyOf(method);
                            if (key != null && madeLast.Contains(key) && !names.ContainsKey(key))
                                names[key] = name;
                        }
                    }
                    var inside = MethodAt(error.Location, out var within);
                    var type = node.FirstAncestorOrSelf<ClassDeclarationSyntax>();
                    var those = names.Count > 0 ? names.Keys.ToList()
                        : madeLast.Contains(inside) ? new List<string> { inside }
                        : within == null && type != null ? madeLast.Where(m => m.StartsWith(PortPlan.Key(file, type.Identifier.ValueText) + ".", StringComparison.Ordinal)).ToList()
                        : new List<string>();
                    foreach (var at in those.Where(a => !why.ContainsKey(a)))
                    {
                        var name = names.TryGetValue(at, out var n) ? n : null;
                        var called = name?.Parent is MemberAccessExpressionSyntax access && access.Name == name ? access.Parent : name?.Parent;
                        string statement = name?.FirstAncestorOrSelf<StatementSyntax>()?.ToString().Trim();
                        why[at] = name != null && !(called is InvocationExpressionSyntax) && statement != null
                            ? $"it's used as a delegate (`{statement}`, {where}), and a command has an extra sender parameter: {error.GetMessage()} ({error.Id})"
                            : $"the scripts then don't compile: {error.GetMessage()} ({error.Id}, {where})";
                    }
                }
                // C# names none of them: each the round made, which C# compiled without
                if (why.Count == 0)
                {
                    var first = errors[0];
                    var span = first.Location.GetLineSpan();
                    foreach (var at in madeLast)
                        why[at] = $"the scripts don't compile with the new commands: {first.GetMessage()} ({first.Id}, line {span.StartLinePosition.Line + 1} of {System.IO.Path.GetFileName(span.Path ?? "")})";
                }
                foreach (var pair in why)
                    refusedCommands[pair.Key] = pair.Value;
                return true;
            }

            // Whether a script's `+=` hands the method to an event of a simulated class (`lever.Pulled += Open;`)
            bool SubscribedToSimulated(IMethodSymbol method)
            {
                foreach (var tree in lastCompilation.SyntaxTrees.Where(t => FileOf(t) != null))
                {
                    var model = lastCompilation.GetSemanticModel(tree);
                    foreach (var a in tree.GetRoot().DescendantNodes().OfType<AssignmentExpressionSyntax>().Where(a => a.IsKind(SyntaxKind.AddAssignmentExpression)))
                        if (model.GetSymbolInfo(a.Left).Symbol is IEventSymbol e && IsIdentity(e.ContainingType)
                            && model.GetSymbolInfo(a.Right).Symbol is IMethodSymbol target && SymbolEqualityComparer.Default.Equals(target.OriginalDefinition, method.OriginalDefinition))
                            return true;
                }
                return false;
            }

            // Where a script's code reads what a method returns (`int left = inventory.AddItem(...)`), or hands the method
            // on as a delegate, said; null where every call of it is a line of its own
            string ReadsValue(IMethodSymbol method, string returns)
            {
                foreach (var tree in lastCompilation.SyntaxTrees.Where(t => FileOf(t) != null))
                {
                    var model = lastCompilation.GetSemanticModel(tree);
                    foreach (var name in tree.GetRoot().DescendantNodes().OfType<SimpleNameSyntax>().Where(n => n.Identifier.ValueText == method.Name))
                    {
                        var info = model.GetSymbolInfo(name);
                        if (!((info.Symbol ?? info.CandidateSymbols.FirstOrDefault()) is IMethodSymbol target) || !SymbolEqualityComparer.Default.Equals(target.OriginalDefinition, method.OriginalDefinition))
                            continue;
                        ExpressionSyntax called = name.Parent is MemberAccessExpressionSyntax access && access.Name == name ? access
                            : name.Parent is MemberBindingExpressionSyntax binding ? binding : (ExpressionSyntax)name;
                        bool invoked = called.Parent is InvocationExpressionSyntax call && call.Expression == called;
                        if (invoked && (called.Parent.Parent is ExpressionStatementSyntax
                                        || called.Parent.Parent is ConditionalAccessExpressionSyntax conditional && conditional.WhenNotNull == called.Parent && conditional.Parent is ExpressionStatementSyntax))
                            continue;
                        if (name.Ancestors().OfType<InvocationExpressionSyntax>().Any(n => n.Expression is IdentifierNameSyntax named && named.Identifier.ValueText == "nameof"))
                            continue;
                        var owner = name.FirstAncestorOrSelf<TypeDeclarationSyntax>();
                        var caller = name.FirstAncestorOrSelf<MemberDeclarationSyntax>(m => m is MethodDeclarationSyntax || m is PropertyDeclarationSyntax);
                        string who = (owner == null ? "" : owner.Identifier.ValueText + ".") + (caller is MethodDeclarationSyntax m ? m.Identifier.ValueText : caller is PropertyDeclarationSyntax p ? p.Identifier.ValueText : "?");
                        string where = $"line {name.GetLocation().GetLineSpan().StartLinePosition.Line + 1} of {System.IO.Path.GetFileName(tree.FilePath)}";
                        return invoked ? $"`{who}` reads the `{returns}` it returns ({where})" : $"`{who}` uses it as a delegate ({where})";
                    }
                }
                return null;
            }

            // The method made `void`, where what it returns is plain (a literal, a name, a field, a test of those): each
            // `return x;` is `return;`, and one that ends the method goes. Null where a value it returns is worked out by
            // a call or changes something, which `return;` would leave unrun
            static MethodDeclarationSyntax Voided(MethodDeclarationSyntax method)
            {
                var type = SyntaxFactory.PredefinedType(SyntaxFactory.Token(SyntaxKind.VoidKeyword)).WithTriviaFrom(method.ReturnType);
                if (method.ExpressionBody != null)
                {
                    var e = method.ExpressionBody.Expression;
                    bool statement = e is InvocationExpressionSyntax || e is AssignmentExpressionSyntax || e is ObjectCreationExpressionSyntax
                        || e is PrefixUnaryExpressionSyntax pre && (pre.IsKind(SyntaxKind.PreIncrementExpression) || pre.IsKind(SyntaxKind.PreDecrementExpression))
                        || e is PostfixUnaryExpressionSyntax post && (post.IsKind(SyntaxKind.PostIncrementExpression) || post.IsKind(SyntaxKind.PostDecrementExpression));
                    return statement ? method.WithReturnType(type) : null;
                }
                if (method.Body == null)
                    return null;
                var returns = method.Body.DescendantNodes(n => !(n is AnonymousFunctionExpressionSyntax || n is LocalFunctionStatementSyntax)).OfType<ReturnStatementSyntax>().ToList();
                if (returns.Any(r => r.Expression != null && !Plain(r.Expression)))
                    return null;
                var body = method.Body.ReplaceNodes(returns, (was, now) => now.WithExpression(null).WithReturnKeyword(now.ReturnKeyword.WithTrailingTrivia()));
                if (body.Statements.LastOrDefault() is ReturnStatementSyntax end && end.GetLeadingTrivia().All(t => t.IsKind(SyntaxKind.WhitespaceTrivia) || t.IsKind(SyntaxKind.EndOfLineTrivia)))
                    body = body.WithStatements(body.Statements.RemoveAt(body.Statements.Count - 1));
                return method.WithReturnType(type).WithBody(body);
            }

            // An expression that works nothing out by a call and changes nothing: `return;` in its place leaves nothing unrun
            static bool Plain(ExpressionSyntax e) => e switch
            {
                LiteralExpressionSyntax _ => true,
                IdentifierNameSyntax _ => true,
                ThisExpressionSyntax _ => true,
                DefaultExpressionSyntax _ => true,
                PredefinedTypeSyntax _ => true,
                MemberAccessExpressionSyntax access => Plain(access.Expression),
                ParenthesizedExpressionSyntax parenthesized => Plain(parenthesized.Expression),
                PrefixUnaryExpressionSyntax unary => (unary.IsKind(SyntaxKind.LogicalNotExpression) || unary.IsKind(SyntaxKind.UnaryMinusExpression) || unary.IsKind(SyntaxKind.UnaryPlusExpression)) && Plain(unary.Operand),
                BinaryExpressionSyntax binary => Plain(binary.Left) && Plain(binary.Right),
                ConditionalExpressionSyntax conditional => Plain(conditional.Condition) && Plain(conditional.WhenTrue) && Plain(conditional.WhenFalse),
                CastExpressionSyntax cast => Plain(cast.Expression),
                ElementAccessExpressionSyntax element => Plain(element.Expression) && element.ArgumentList.Arguments.All(a => Plain(a.Expression)),
                _ => false,
            };

            // A method's key, where the scripts declare it
            string KeyOf(IMethodSymbol method)
            {
                foreach (var reference in method.OriginalDefinition.DeclaringSyntaxReferences)
                {
                    if (reference.GetSyntax() is MethodDeclarationSyntax declared && declared.FirstAncestorOrSelf<ClassDeclarationSyntax>() is ClassDeclarationSyntax type
                        && FileOf(declared.SyntaxTree) is PortText file)
                        return MethodKey(file, type, declared);
                }
                return null;
            }

            // Who calls a method in the scripts: plain C#, named; or none, which a button or a UnityEvent may be
            string Callers(IMethodSymbol method)
            {
                if (method == null)
                    return "called by plain C#";
                var found = new List<string>();
                foreach (var tree in lastCompilation.SyntaxTrees.Where(t => FileOf(t) != null))
                {
                    var model = lastCompilation.GetSemanticModel(tree);
                    foreach (var call in tree.GetRoot().DescendantNodes().OfType<InvocationExpressionSyntax>())
                    {
                        if (!(model.GetSymbolInfo(call).Symbol is IMethodSymbol target) || !SymbolEqualityComparer.Default.Equals(target.OriginalDefinition, method))
                            continue;
                        var caller = call.FirstAncestorOrSelf<MemberDeclarationSyntax>(m => m is MethodDeclarationSyntax || m is PropertyDeclarationSyntax);
                        var owner = call.FirstAncestorOrSelf<TypeDeclarationSyntax>();
                        string where = (owner == null ? "" : owner.Identifier.ValueText + ".") + (caller is MethodDeclarationSyntax m ? m.Identifier.ValueText : caller is PropertyDeclarationSyntax p ? p.Identifier.ValueText : "?");
                        found.Add($"`{where}`, line {call.GetLocation().GetLineSpan().StartLinePosition.Line + 1} of {System.IO.Path.GetFileName(tree.FilePath)}");
                    }
                }
                if (found.Count == 0)
                    return "no script calls it, so a button or UnityEvent does";
                return "called by " + string.Join("; ", found.Distinct().Take(3)) + (found.Count > 3 ? "; ..." : "");
            }

            void Record(PortText file, string step, string type, string member, string what, string why, string usingName = null) =>
                records.Add(new PortRecord { File = file, Step = step, Class = type, Member = member, What = what, Why = why, Using = usingName });

            // ---- What the pass ends with ----

            public void Finish()
            {
                result.Left.AddRange(AgentsLeft());
                Porter.Finish(request, files, plan, records, last, lastCompilation, errors, refusedMarks, refusedCommands, asks, notAsked, result);
            }
        }
    }
}
