// The quick fixes for the C# front end's diagnostics, as edits of a file's syntax: each error says what to write, and
// where it can be written for the user, it is. Also two of C#'s own errors this spelling makes common: a name both
// Purr and UnityEngine have (`Time`, `Debug`, `Random`, `Math`), and a struct field's initializer on C# 9. A
// simulated identity's: the component a Spawn lacks, a write of simulation state from plain C# (a command for it, or
// the field marked [Local]; in an unmarked `Update`, `Awake` or another of Unity's messages the simulation runs, the
// method's mark), a plain method nothing the simulation reaches that destroys an entity or changes state through
// another method (made a command), `transform.position` written where `localPosition` runs on every thread, a read
// through a reference that keeps its method on one thread, as the tick's start (`.Previous()`), and `partial` on a
// class with lines that only show, which Purr writes back as plain C# in a part of the class. Lines that reach Unity's
// objects, wrapped where they stand in `View(() => ...)` (`View`, below).
//
// No workspace here: an IDE's provider (Fixes.cs) hands each offer to Roslyn's workspace as a code action, and the
// porter (compiler/csharp/Porter), which runs where there is none, applies them to its own trees. One implementation
// of each fix for both.

using System;
using System.Collections.Generic;
using System.Collections.Immutable;
using System.Linq;
using System.Text.RegularExpressions;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;
using Microsoft.CodeAnalysis.Text;

namespace PurrNet.Cheetah.CSharp.CodeFixes
{
    // One fix the code can be given: what an IDE's lightbulb says, the key fix-all groups offers by (the same for
    // every offer of one kind, whatever it names), and the file's new root.
    public sealed class FixOffer
    {
        readonly Func<SyntaxNode> apply;

        public FixOffer(string title, string key, Func<SyntaxNode> apply)
        {
            Title = title;
            Key = key;
            this.apply = apply;
        }

        public string Title { get; }
        public string Key { get; }

        public SyntaxNode Apply() => apply();

        // The file as the fix leaves it for whoever reads it whole (an IDE's fix): with `using PurrNet;` where the fix
        // wrote a PlayerID and the file had no such using. Apply() is the change alone, for what joins several
        public SyntaxNode Whole() => FixOffers.WithPlayers(apply());
    }

    public static class FixOffers
    {
        public static readonly ImmutableArray<string> Ids = ImmutableArray.Create(
            "PCS0004", // a field that isn't public
            "PCS0008", // data declared as a class
            "PCS0011", // a system, handler or view that isn't static
            "PCS0023", // an enum stored as a type the simulation's isn't, whose members fit an int
            "PCS0036", // a command without its sender
            "PCS0037", // [Local] on a component
            "PCS0108", // a call of Unity's NavMeshAgent
            "PCS0402", // two places sharing one list
            "PCS0505", // a Spawn of an identity without a component its code needs
            "PCS0506", // simulation state written from plain C#
            "PCS0510", // Unity's NavMeshAgent in simulated code, which the match's PurrNavMeshAgent takes the place of
            "PCS0532", // Unity's Destroy of an entity's object in plain C#
            "PCS0540", // a class with shown lines that isn't partial
            "PCS0543", // a View that sends Unity's NavMeshAgent
            "PCS0544", // a value a shown line can't be handed, which the line before can work out
            "PCS0548", // a line of simulated code that reaches Unity's objects, wrapped where it stands in View(() => ...)
            "PCS0909", // Unity's collision or trigger message unmarked, which Unity never sends a simulated body
            "PCS0584", // a marked Unity message whose form (`[On<Events.*>]` or `[Simulate] void OnTick()`) runs as it does
            "PCS0588", // UnityEngine.Time.* in simulated code, rewritten to Match.*
            "PCS0900", // transform.position written
            "PCS0902", // a read through a reference of what the method changes
            "PCS0913", // an enum worked on as flags with no [Flags]
            "PCS0938", // a reference used with no test that it names an entity
            "CS0104",  // a name both the API and another namespace the file imports have
            "CS7036",  // a command called by its bare name in the class that declares it
            "CS8773"); // a struct field's initializer on C# 9

        // The ids whose offers read the semantic model: an IDE asks for it only where one is there
        public static bool NeedsModel(string id) => id is "PCS0108" or "PCS0402" or "PCS0506" or "PCS0510" or "PCS0532" or "PCS0543" or "PCS0544" or "PCS0902" or "CS0104" or "CS7036";

        // The offers for one diagnostic, at `span` of the file whose root is `root`, in the order an IDE lists them (the
        // first is the one a test applies). `model` is asked only for the ids NeedsModel names.
        public static List<FixOffer> For(string id, string message, TextSpan span, SyntaxNode root, Func<SemanticModel> model)
        {
            var offers = new List<FixOffer>();
            var node = root.FindNode(span, false, true);
            switch (id)
            {
                case "PCS0004" when node.FirstAncestorOrSelf<FieldDeclarationSyntax>() is FieldDeclarationSyntax field:
                    Replace(offers, "Make it public", id, root, field, Public(field));
                    break;
                case "PCS0008" when node.FirstAncestorOrSelf<ClassDeclarationSyntax>() is ClassDeclarationSyntax data:
                    Replace(offers, "Make it a struct", id, root, data, ToStruct(data));
                    break;
                case "PCS0011" when node.FirstAncestorOrSelf<MethodDeclarationSyntax>() is MethodDeclarationSyntax method:
                    Replace(offers, "Make it static", id, root, method,
                        method.AddModifiers(SyntaxFactory.Token(SyntaxKind.StaticKeyword).WithTrailingTrivia(SyntaxFactory.Space)));
                    break;
                case "PCS0023" when node.FirstAncestorOrSelf<EnumDeclarationSyntax>() is EnumDeclarationSyntax stored && stored.BaseList?.Types.Count == 1
                                    && message.Contains("Its members fit an `int`"):
                    Replace(offers, "Store it as an int", id, root, stored.BaseList.Types[0].Type,
                        SyntaxFactory.PredefinedType(SyntaxFactory.Token(SyntaxKind.IntKeyword)).WithTriviaFrom(stored.BaseList.Types[0].Type));
                    break;
                case "PCS0913" when node.FirstAncestorOrSelf<EnumDeclarationSyntax>() is EnumDeclarationSyntax unmarked:
                    Replace(offers, "Mark it [System.Flags]", id, root, unmarked, WithFlags(unmarked, root));
                    break;
                case "PCS0036" when node.FirstAncestorOrSelf<MethodDeclarationSyntax>() is MethodDeclarationSyntax command:
                    Replace(offers, "Add a sender parameter", id, root, command, WithSender(command));
                    break;
                case "PCS0037" when node.FirstAncestorOrSelf<StructDeclarationSyntax>() is StructDeclarationSyntax component:
                    Replace(offers, "Remove [Local]", id, root, component, WithoutLocal(component));
                    break;
                // The whole class's: its field, what fills it and every call are one type's
                case "PCS0108" or "PCS0300" or "PCS0510" or "PCS0543" when AgentSwap.Mends(message)
                                                              && node.AncestorsAndSelf().OfType<TypeDeclarationSyntax>().LastOrDefault() is TypeDeclarationSyntax walks:
                    offers.Add(new FixOffer(AgentSwap.MendsLink(message) ? "Use the match's OffMeshLinkData" : "Use the match's PurrNavMeshAgent", "agent", () => AgentSwap.Swapped(root, AgentSwap.Of(walks, model()))));
                    break;
                // (An element's property takes no copy of the array its element is in: the message says what else to write)
                case "PCS0402" when !message.Contains("takes no copy") && node.FirstAncestorOrSelf<AssignmentExpressionSyntax>() is AssignmentExpressionSyntax assignment:
                {
                    var semantic = model();
                    var type = semantic.GetTypeInfo(assignment.Right).Type;
                    if (type != null)
                    {
                        string name = type.ToMinimalDisplayString(semantic, assignment.SpanStart), of = assignment.Right.ToString();
                        bool plain = assignment.Right is IdentifierNameSyntax || assignment.Right is MemberAccessExpressionSyntax || assignment.Right is ElementAccessExpressionSyntax || assignment.Right is InvocationExpressionSyntax;
                        var copy = SyntaxFactory.ParseExpression(type is IArrayTypeSymbol ? $"({name}){(plain ? of : $"({of})")}.Clone()" : $"new {name}({of})");
                        Replace(offers, "Copy it", id, root, assignment.Right, copy.WithTriviaFrom(assignment.Right));
                    }
                    break;
                }
                case "PCS0505" when node.FirstAncestorOrSelf<ArgumentListSyntax>() is ArgumentListSyntax spawned
                                    && Regex.Match(message, "with no `([A-Za-z_][A-Za-z0-9_.]*)`") is Match missing && missing.Success:
                {
                    // What the message says to add (`new PurrNet.Cheetah.Game.Box3D.Body()` for a Rigidbody), else the type it names
                    var add = Regex.Match(message, @"Add `new ([A-Za-z_][A-Za-z0-9_.]*)\(\)`");
                    string made = add.Success ? add.Groups[1].Value : missing.Groups[1].Value;
                    Replace(offers, $"Add {missing.Groups[1].Value} to the Spawn", id, root, spawned, WithArgument(spawned, "new " + made + "()"));
                    break;
                }
                case "PCS0506":
                    PlainWrite(offers, message, root, node, model());
                    break;
                case "PCS0532" when node.FirstAncestorOrSelf<MethodDeclarationSyntax>() is MethodDeclarationSyntax destroys:
                    // A plain method nothing the simulation reaches: made a command itself, as the message says
                    if (message.Contains("make it a command: "))
                        MakeCommand(offers, id, root, destroys);
                    else
                        MarkMessage(offers, id, message, root, destroys);
                    break;
                case "PCS0909" when node.FirstAncestorOrSelf<MethodDeclarationSyntax>() is MethodDeclarationSyntax touched:
                    MarkMessage(offers, id, message, root, touched);
                    break;
                case "PCS0584" when node.FirstAncestorOrSelf<MethodDeclarationSyntax>() is MethodDeclarationSyntax formed:
                    if (message.Contains("Remove the attributes: `void "))
                        Unmarked(offers, id, root, formed);
                    else
                        MessageForm(offers, id, message, root, formed);
                    break;
                case "PCS0588" when Regex.Match(message, @"write `Match\.([A-Za-z_][A-Za-z0-9_]*)`") is Match clock && clock.Success
                                    && (node is MemberAccessExpressionSyntax || node is IdentifierNameSyntax):
                {
                    string member = clock.Groups[1].Value;
                    bool hasSimulation = node.Ancestors().OfType<BaseNamespaceDeclarationSyntax>().Any(n => n.Name.ToString() == "PurrNet.Cheetah")
                        || node.Ancestors().OfType<NamespaceDeclarationSyntax>().SelectMany(n => n.Usings)
                            .Concat((root as CompilationUnitSyntax)?.Usings ?? default)
                            .Any(u => u.Alias == null && u.StaticKeyword.IsKind(SyntaxKind.None) && u.Name.ToString() == "PurrNet.Cheetah");
                    string target = (hasSimulation ? "Match." : "PurrNet.Cheetah.Match.") + member;
                    Replace(offers, $"Write Match.{member}", id, root, node,
                        SyntaxFactory.ParseExpression(target).WithTriviaFrom(node));
                    break;
                }
                case "PCS0544" when node is ExpressionSyntax handed && message.Contains("on the line before"):
                    LineBefore(offers, id, root, handed, model(), message.Contains("is a property with code"));
                    break;
                // ...but not the Input System's actions, which a View would read as this machine's player's
                // (InputActionWords)
                case "PCS0548" when !message.Contains("the Input System's actions, which live on each player's machine"):
                {
                    // The line where it stands: a method's `=>`, or the statement (the porter wraps the lines that follow
                    // one another as one: compiler/csharp/Porter, Porter.Views.cs). Said at a call of a helper that is the
                    // engine's, it is the line the call is in. None where no wrap mends it: a coroutine waited for, a value
                    // or a static method (Lowerer.Identity.Helpers)
                    var body = node.AncestorsAndSelf().TakeWhile(a => !(a is StatementSyntax)).OfType<ExpressionSyntax>().FirstOrDefault(e => e.Parent is ArrowExpressionClauseSyntax);
                    var wrapped = !message.Contains("View(() =>") || message.Contains("so simulated code can't wait for it") ? null
                        : body != null ? View(root, body)
                        : (node as StatementSyntax ?? node.FirstAncestorOrSelf<StatementSyntax>()) is StatementSyntax line ? View(root, new[] { line })
                        : null;
                    if (wrapped != null)
                        offers.Add(wrapped);
                    // ...or the helper's mark, which makes every call of it a View
                    var called = Regex.Match(message, "ark `([^`]+)` `\\[ViewCall\\]`, which makes its calls Views");
                    if (called.Success && HelperNamed(root, node, called.Groups[1].Value) is MethodDeclarationSyntax helper)
                        offers.Add(new FixOffer($"Mark {helper.Identifier.ValueText} [ViewCall]", "PCS0548:viewcall", () => root.ReplaceNode(helper, Marked(helper, "ViewCall", root))));
                    break;
                }
                case "PCS0540" when node.FirstAncestorOrSelf<TypeDeclarationSyntax>() is TypeDeclarationSyntax shown:
                {
                    // The class, and each type it is nested in: a part of a nested class is written inside a part of the outer
                    var open = shown.AncestorsAndSelf().OfType<TypeDeclarationSyntax>().Where(t => !t.Modifiers.Any(SyntaxKind.PartialKeyword)).ToList();
                    if (open.Count > 0)
                        offers.Add(new FixOffer("Add partial", id, () => root.ReplaceNodes(open, (was, now) => Partial(now))));
                    break;
                }
                case "PCS0900" when node is MemberAccessExpressionSyntax place && place.Name.Identifier.ValueText == "position":
                    Replace(offers, "Write localPosition", id, root, place.Name, SyntaxFactory.IdentifierName("localPosition").WithTriviaFrom(place.Name));
                    break;
                case "PCS0902":
                {
                    // The reference that is read: the expression itself (`target == null`, an argument), or what
                    // a member is read of (`target.health`, `target.transform`)
                    var read = model();
                    var reference = node as ExpressionSyntax;
                    while (reference is MemberAccessExpressionSyntax member && !HasPrevious(read.GetTypeInfo(reference).Type))
                        reference = member.Expression;
                    if (reference != null && !HasPrevious(read.GetTypeInfo(reference).Type))
                        reference = null;
                    if (reference != null)
                    {
                        bool whole = reference is IdentifierNameSyntax || reference is MemberAccessExpressionSyntax || reference is InvocationExpressionSyntax
                            || reference is ElementAccessExpressionSyntax || reference is ParenthesizedExpressionSyntax || reference is ThisExpressionSyntax;
                        string text = reference.WithoutTrivia().ToString();
                        Replace(offers, "Read the start-of-tick value with .Previous()", id, root, reference,
                            SyntaxFactory.ParseExpression((whole ? text : "(" + text + ")") + ".Previous()").WithTriviaFrom(reference));
                    }
                    break;
                }
                case "PCS0938":
                    TestFirst(offers, id, message, root, node);
                    break;
                case "CS0104":
                    Ambiguous(offers, root, node, model());
                    break;
                case "CS7036" when node.FirstAncestorOrSelf<InvocationExpressionSyntax>() is InvocationExpressionSyntax call
                                   && call.Expression is IdentifierNameSyntax callee:
                {
                    var target = model().GetSymbolInfo(call).CandidateSymbols.OfType<IMethodSymbol>().FirstOrDefault();
                    if (target != null && target.GetAttributes().Any(a => a.AttributeClass?.Name == "CommandAttribute"))
                    {
                        var qualified = SyntaxFactory.ParseExpression("PurrCommands." + callee.Identifier.ValueText).WithTriviaFrom(callee);
                        Replace(offers, "Call the command", id, root, callee, qualified);
                    }
                    break;
                }
                case "CS8773" when node.FirstAncestorOrSelf<VariableDeclaratorSyntax>() is VariableDeclaratorSyntax variable
                                   && variable.Initializer != null && variable.Parent?.Parent is FieldDeclarationSyntax f && f.Parent is StructDeclarationSyntax:
                    Replace(offers, "Write the default as [Default(...)]", id, root, f, AsDefault(f, variable));
                    break;
            }
            return offers;
        }

        static void Replace(List<FixOffer> offers, string title, string key, SyntaxNode root, SyntaxNode old, SyntaxNode replacement) =>
            offers.Add(new FixOffer(title, key, () => root.ReplaceNode(old, replacement)));

        // What has `.Previous()`: a simulated script, and a body or a wheel another entity has (PurrRigidbody, PurrWheelCollider);
        // not a Transform or a GameObject held as itself
        static bool HasPrevious(ITypeSymbol type) =>
            IsIdentity(type) || type is INamedTypeSymbol { Name: "PurrRigidbody" or "PurrRigidbody2D" or "PurrWheelCollider" or "PurrCar" or "PurrCharacterController2D" or "PurrNavMeshAgent" } body && InApi(body.ContainingNamespace);

        static bool IsIdentity(ITypeSymbol type)
        {
            for (var b = type?.BaseType; b != null; b = b.BaseType)
            {
                if (b.Name == "SimulatedIdentity")
                    return true;
            }
            return false;
        }

        // The API's namespaces (Lowerer.IsApiSpace): PurrNet.Cheetah, and PurrNet.Cheetah.Builtins for the names
        // UnityEngine has too
        static bool InApi(INamespaceSymbol space) => space?.ToDisplayString() is "PurrNet.Cheetah" or "PurrNet.Cheetah.Builtins";

        static FieldDeclarationSyntax Public(FieldDeclarationSyntax field)
        {
            var kept = field.Modifiers.Where(m => !m.IsKind(SyntaxKind.PrivateKeyword) && !m.IsKind(SyntaxKind.InternalKeyword) && !m.IsKind(SyntaxKind.ProtectedKeyword));
            var modifiers = SyntaxFactory.TokenList(new[] { SyntaxFactory.Token(SyntaxKind.PublicKeyword).WithTrailingTrivia(SyntaxFactory.Space) }.Concat(kept));
            if (field.Modifiers.Count == 0)
                return field.WithDeclaration(field.Declaration.WithoutLeadingTrivia()).WithModifiers(modifiers.Replace(modifiers[0], modifiers[0].WithLeadingTrivia(field.GetLeadingTrivia())));
            return field.WithModifiers(modifiers.Replace(modifiers[0], modifiers[0].WithLeadingTrivia(field.Modifiers[0].LeadingTrivia)));
        }

        // `[System.Flags]` on a line of its own above the enum, at its indent and under what is written above it
        static EnumDeclarationSyntax WithFlags(EnumDeclarationSyntax type, SyntaxNode root)
        {
            var leading = type.GetLeadingTrivia();
            var indent = SyntaxFactory.TriviaList(leading.Reverse().TakeWhile(t => t.IsKind(SyntaxKind.WhitespaceTrivia)).Reverse());
            var mark = SyntaxFactory.AttributeList(SyntaxFactory.SingletonSeparatedList(SyntaxFactory.Attribute(SyntaxFactory.ParseName("System.Flags"))))
                .WithLeadingTrivia(leading).WithTrailingTrivia(Line(root));
            var bare = type.WithLeadingTrivia(indent);
            return bare.WithAttributeLists(bare.AttributeLists.Insert(0, mark));
        }

        // `partial` goes last of the modifiers, next to `class`
        public static TypeDeclarationSyntax Partial(TypeDeclarationSyntax type)
        {
            var partial = SyntaxFactory.Token(SyntaxKind.PartialKeyword).WithTrailingTrivia(SyntaxFactory.Space);
            if (type.Modifiers.Count > 0)
                return (TypeDeclarationSyntax)type.WithModifiers(type.Modifiers.Add(partial));
            return (TypeDeclarationSyntax)type.WithKeyword(type.Keyword.WithLeadingTrivia()).WithModifiers(SyntaxFactory.TokenList(partial.WithLeadingTrivia(type.Keyword.LeadingTrivia)));
        }

        static StructDeclarationSyntax ToStruct(ClassDeclarationSyntax type) =>
            SyntaxFactory.StructDeclaration(type.AttributeLists, type.Modifiers.Remove(type.Modifiers.FirstOrDefault(m => m.IsKind(SyntaxKind.SealedKeyword))),
                SyntaxFactory.Token(type.Keyword.LeadingTrivia, SyntaxKind.StructKeyword, type.Keyword.TrailingTrivia),
                type.Identifier, type.TypeParameterList, type.BaseList, type.ConstraintClauses, type.OpenBraceToken, type.Members, type.CloseBraceToken, type.SemicolonToken);

        static MethodDeclarationSyntax WithSender(MethodDeclarationSyntax command)
        {
            var parameters = command.ParameterList.Parameters;
            // An identity's command is called as a method, by code that names no sender: the connection supplies it
            if (!command.Modifiers.Any(SyntaxKind.StaticKeyword))
                return command.WithParameterList(WithParameter(command.ParameterList, "[Sender] PlayerID sender = default"));
            var sender = SyntaxFactory.ParseParameterList("([Sender] PlayerID sender)").Parameters[0];
            // Before any parameter with a default, which C# keeps last.
            int at = parameters.IndexOf(p => p.Default != null);
            return command.WithParameterList(command.ParameterList.WithParameters(at < 0 ? parameters.Add(sender) : parameters.Insert(at, sender)));
        }

        static ParameterListSyntax WithParameter(ParameterListSyntax list, string parameter)
        {
            var added = SyntaxFactory.ParseParameterList("(" + parameter + ")").Parameters[0];
            var separators = list.Parameters.GetSeparators().ToList();
            if (list.Parameters.Count > 0)
                separators.Add(SyntaxFactory.Token(SyntaxKind.CommaToken).WithTrailingTrivia(SyntaxFactory.Space));
            return list.WithParameters(SyntaxFactory.SeparatedList(list.Parameters.Concat(new[] { added }), separators));
        }

        static ArgumentListSyntax WithArgument(ArgumentListSyntax list, string argument)
        {
            var added = SyntaxFactory.Argument(SyntaxFactory.ParseExpression(argument));
            var separators = list.Arguments.GetSeparators().ToList();
            if (list.Arguments.Count > 0)
                separators.Add(SyntaxFactory.Token(SyntaxKind.CommaToken).WithTrailingTrivia(SyntaxFactory.Space));
            return list.WithArguments(SyntaxFactory.SeparatedList(list.Arguments.Concat(new[] { added }), separators));
        }

        // An attribute (`[On<T>]`, `[Command]`) on a line of its own above a method, at its indent, first of its
        // attributes and under what is written above it (its comment): what the porter writes on a message too
        public static MethodDeclarationSyntax Marked(MethodDeclarationSyntax method, string mark, SyntaxNode root)
        {
            var list = SyntaxFactory.ParseCompilationUnit("[" + mark + "] class X { }").Members[0].AttributeLists[0];
            var leading = method.GetLeadingTrivia();
            var indent = leading.LastOrDefault(t => t.IsKind(SyntaxKind.WhitespaceTrivia));
            var bare = method.WithLeadingTrivia(indent);
            return bare.WithAttributeLists(bare.AttributeLists.Insert(0, list.WithLeadingTrivia(leading).WithTrailingTrivia(Line(root))));
        }

        // One of Unity's messages the simulation runs under its own name once it is marked: the mark is the fix, where
        // the message says it ("Mark the method `[On<T>]`"): a write in one, a Destroy in one, and a touch message Unity
        // never sends a simulated body (PCS0909). Where the message says its form instead ("Write it as
        // `[On<Events.Spawned>] void OnSpawned()`", Lowerer.Identity.Forms), the
        // fix writes the mark and the form at once, which the error over a marked message would ask for next (PCS0584)
        static void MarkMessage(List<FixOffer> offers, string id, string message, SyntaxNode root, MethodDeclarationSyntax method)
        {
            if (message.Contains("Write it as `["))
            {
                var changes = FormSaid(message, method, out string title, out string addMark);
                if (changes.Count == 0)
                    return;
                if (addMark != null)
                {
                    // `[Simulate]` or `[On<Events.Spawned>]` on a line of its own above the method, at its indent, under its comment
                    var indent = method.GetLeadingTrivia().LastOrDefault(t => t.IsKind(SyntaxKind.WhitespaceTrivia));
                    changes.Insert(0, new TextChange(new TextSpan(method.SpanStart, 0), "[" + addMark + "]" + Line(root).ToFullString() + indent.ToFullString()));
                }
                offers.Add(new FixOffer(title, id + ":mark", () =>
                {
                    var tree = root.SyntaxTree;
                    return tree.WithChangedText(tree.GetText().WithChanges(changes.OrderBy(c => c.Span.Start))).GetRoot();
                }));
                return;
            }
            var marks = Regex.Match(message, @"Mark the method `\[(Simulate|On<[^>]+>)\]`");
            if (!marks.Success)
                return;
            string mark = marks.Groups[1].Value;
            offers.Add(new FixOffer($"Mark {method.Identifier.ValueText} [{mark}]", id + ":mark", () => root.ReplaceNode(method, Marked(method, mark, root))));
        }

        // A marked Unity message written in the simulation's own form, as the message says it (Lowerer.Identity.Forms):
        // "`[On<Events.Spawned>] void OnSpawned()`" or "`[Simulate] void OnTick()`"
        static void MessageForm(List<FixOffer> offers, string id, string message, SyntaxNode root, MethodDeclarationSyntax method)
        {
            var changes = FormSaid(message, method, out string title, out _);
            if (changes.Count == 0)
                return;
            offers.Add(new FixOffer(title, id + ":form", () =>
            {
                var tree = root.SyntaxTree;
                return tree.WithChangedText(tree.GetText().WithChanges(changes)).GetRoot();
            }));
        }

        // The form a message says, as changes of the method's text, and the fix's title:
        // "`[On<Events.Spawned>] void OnSpawned()`" or "`[Simulate] void OnTick()`" (keeping any attributes beside).
        static readonly Regex FormHeaderSaid = new Regex(@"`((?:\[([^`]*?)\] )+(void|IEnumerator) (\w+)\(([^`]*)\))`");
        static readonly Regex FirstAttr = new Regex(@"^\[([^,\]]+)");

        static List<TextChange> FormSaid(string message, MethodDeclarationSyntax method, out string title, out string addMark)
        {
            var match = FormHeaderSaid.Match(message);
            addMark = null;
            title = match.Success ? $"Write it as `{match.Groups[1].Value}`" : null;
            if (!match.Success)
                return new List<TextChange>();
            var first = FirstAttr.Match(match.Groups[1].Value);
            if (first.Success)
                addMark = first.Groups[1].Value.Trim();
            var changes = FormChanges(method, match.Groups[4].Value, match.Groups[5].Value);
            // ...and the line the form's body starts with, where the message says one (FormLines.cs)
            if (FormLines.Said(message) is string firstLine)
                changes.AddRange(FormLines.FirstLine(method, firstLine));
            return changes.OrderBy(c => c.Span.Start).ToList();
        }

        // What writes a marked message in its form, as changes of its file's text, which keep everything else as it was
        // (the porter writes the same, compiler/csharp/Porter): its name, and its parameters where changed.
        public static List<TextChange> FormChanges(MethodDeclarationSyntax method, string name, string parameters)
        {
            var changes = new List<TextChange>();
            changes.Add(new TextChange(method.Identifier.Span, name));
            if (parameters != null && method.ParameterList.Parameters.ToString() != parameters)
                changes.Add(new TextChange(method.ParameterList.Span, "(" + parameters + ")"));
            return changes.OrderBy(c => c.Span.Start).ToList();
        }

        // An [On<...>, Local] message, this machine's code as Unity's own message is (Lowerer.Identity.Forms): its marks off,
        // with their line where they stand alone, and its event where it takes one (Unity hands its message none).
        // None offered where it takes more, which plain C# isn't handed
        static void Unmarked(List<FixOffer> offers, string id, SyntaxNode root, MethodDeclarationSyntax method)
        {
            var taken = method.ParameterList.Parameters;
            if (taken.Count > 1 || taken.Count == 1 && !(taken[0].Type?.ToString().Split('.').Last() is "EarlySpawned" or "Spawned" or "Enabled" or "Disabled" or "Destroyed"))
                return;
            var changes = new List<TextChange>();
            foreach (var list in method.AttributeLists)
            {
                var others = list.Attributes.Where(a => !IsOnOrLocalAttr(a.Name.ToString())).ToList();
                if (others.Count == list.Attributes.Count)
                    continue;
                changes.Add(others.Count > 0
                    ? new TextChange(list.Span, "[" + string.Join(", ", others) + "]")
                    : new TextChange(TextSpan.FromBounds(list.Span.Start, list.GetLastToken().GetNextToken().SpanStart), ""));
            }
            if (taken.Count == 1)
                changes.Add(new TextChange(method.ParameterList.Span, "()"));
            offers.Add(new FixOffer($"Remove the attribute: `void {method.Identifier.ValueText}()`", id + ":unmark", () =>
            {
                var tree = root.SyntaxTree;
                return tree.WithChangedText(tree.GetText().WithChanges(changes)).GetRoot();
            }));
        }

        static bool IsOnOrLocalAttr(string name)
        {
            int lt = name.IndexOf('<');
            string bare = (lt >= 0 ? name.Substring(0, lt) : name).Split('.').Last();
            return bare is "On" or "OnAttribute" or "Local" or "LocalAttribute";
        }

        // A plain method made a command, as the message's first way out says: `[Command]` above it and the player who
        // sent it last of its parameters. Plain C# that called it now asks the simulation to run it
        static void MakeCommand(List<FixOffer> offers, string id, SyntaxNode root, MethodDeclarationSyntax method)
        {
            offers.Add(new FixOffer($"Make {method.Identifier.ValueText} a command", id + ":command", () => root.ReplaceNode(method, AsCommand(method, root))));
        }

        // The one method of the name in the file that a message at a call of it (`node`) names, the class's own first;
        // null where it is in another file, or there are several
        static MethodDeclarationSyntax HelperNamed(SyntaxNode root, SyntaxNode node, string name)
        {
            var named = root.DescendantNodes().OfType<MethodDeclarationSyntax>().Where(m => m.Identifier.ValueText == name).ToList();
            var own = named.Where(m => m.Parent == node.FirstAncestorOrSelf<TypeDeclarationSyntax>()).ToList();
            return own.Count == 1 ? own[0] : own.Count == 0 && named.Count == 1 ? named[0] : null;
        }

        // The method as a command: `[Command]` above it, the player who sent it last of its parameters
        public static MethodDeclarationSyntax AsCommand(MethodDeclarationSyntax method, SyntaxNode root) =>
            Marked(method.WithParameterList(WithParameter(method.ParameterList, "[Sender] PlayerID sender = default")), "Command", root);

        // Simulation state written from plain C#. A method nothing in the simulation calls becomes a command itself;
        // a write in a message Unity sends (`hp -= 1;` in Update) becomes a call of a command made for it; and either
        // way the field can be this machine's instead, [Local]. In an unmarked message the simulation runs under its
        // name, the mark comes first; a plain method that changes state through another method it calls is made a
        // command too.
        static void PlainWrite(List<FixOffer> offers, string message, SyntaxNode root, SyntaxNode node, SemanticModel model)
        {
            var method = node.FirstAncestorOrSelf<MethodDeclarationSyntax>();
            var type = node.FirstAncestorOrSelf<ClassDeclarationSyntax>();
            if (method == null || type == null || !(node is ExpressionSyntax target))
                return;
            MarkMessage(offers, "PCS0506", message, root, method);
            // "Make `Refill` a command: ...", at the engine's call of a helper that changes the match (Lowerer.Identity.Helpers)
            var asked = Regex.Match(message, "Make `([^`]+)` a command: ");
            if (asked.Success)
            {
                var lambda = Regex.Match(message, "hand on a lambda that calls it: `([^`]+)`");
                if (HelperNamed(root, node, asked.Groups[1].Value) is MethodDeclarationSyntax helper)
                {
                    if (!lambda.Success)
                        MakeCommand(offers, "PCS0506", root, helper);
                    else
                        offers.Add(new FixOffer($"Make {helper.Identifier.ValueText} a command", "PCS0506:command", () =>
                            root.ReplaceNodes(new SyntaxNode[] { helper, node }, (was, now) => was == node
                                ? SyntaxFactory.ParseExpression(lambda.Groups[1].Value).WithTriviaFrom(node) : AsCommand((MethodDeclarationSyntax)now, root))));
                }
                return;
            }
            // "`Pulled` is raised only on this machine, as nothing the simulation runs calls `Pull`, ..."
            // (Lowerer.Identity.Events.cs, `PlainRaises`)
            if (message.Contains("` is raised only on this machine, as nothing the simulation runs calls") && !method.Modifiers.Any(SyntaxKind.StaticKeyword))
            {
                MakeCommand(offers, "PCS0506", root, method);
                return;
            }
            // `changes simulation state, and `Choose` is plain C#: ... Call it from a [Command] method, and call that here`
            if (node.FirstAncestorOrSelf<InvocationExpressionSyntax>() != null && message.Contains("Call it from a [Command] method, and call that here")
                && !method.Modifiers.Any(SyntaxKind.StaticKeyword))
            {
                MakeCommand(offers, "PCS0506", root, method);
                return;
            }
            // The identity's field the place names: `hp`, or `seenAt` of `seenAt.x`
            IFieldSymbol field = null;
            ExpressionSyntax named = null;
            for (var e = target; e != null && field == null; e = e is MemberAccessExpressionSyntax access ? access.Expression : (e as ElementAccessExpressionSyntax)?.Expression)
            {
                if (model.GetSymbolInfo(e).Symbol is IFieldSymbol f && IsIdentity(f.ContainingType))
                {
                    field = f;
                    named = e;
                }
            }
            if (field == null)
                return;
            var assignment = target.Parent as AssignmentExpressionSyntax;
            // ...and where it reaches another's (a static the match keeps, `PlayerStats.Money -= cost`; a field through a
            // reference) and nothing the simulation runs reaches the method: the lowering's "put it in a [Command] method"
            if (message.Contains("nothing the simulation runs calls")
                || (message.Contains("nothing the simulation runs reaches") || message.Contains("Put the change in a [Command] method and call that here")) && !method.Modifiers.Any(SyntaxKind.StaticKeyword))
                MakeCommand(offers, "PCS0506", root, method);
            else if (named == target && target is IdentifierNameSyntax && assignment != null && assignment.Left == target
                     && assignment.Parent is ExpressionStatementSyntax && type.Members.Contains(method))
            {
                string name = "Set" + char.ToUpperInvariant(field.Name[0]) + field.Name.Substring(1);
                string valueType = field.Type.ToMinimalDisplayString(model, method.SpanStart);
                // `hp -= 1` asks for `hp - 1`
                string op = assignment.OperatorToken.Text;
                string value = op == "=" ? assignment.Right.ToString()
                    : field.Name + " " + op.Substring(0, op.Length - 1) + " " + (assignment.Right is BinaryExpressionSyntax ? "(" + assignment.Right + ")" : assignment.Right.ToString());
                var call = SyntaxFactory.ParseExpression(name + "(" + value + ")").WithTriviaFrom(assignment);
                string line = Line(root).ToString(), indent = method.GetLeadingTrivia().LastOrDefault(t => t.IsKind(SyntaxKind.WhitespaceTrivia)).ToString();
                var setter = SyntaxFactory.ParseMemberDeclaration(
                    $"{line}{indent}[Command]{line}{indent}void {name}({valueType} value, [Sender] PlayerID sender = default) => {field.Name} = value;{line}");
                offers.Add(new FixOffer($"Change it through a new command, {name}", "PCS0506:setter", () =>
                {
                    int at = type.Members.IndexOf(method);
                    var changed = type.ReplaceNode(assignment, call);
                    changed = changed.WithMembers(changed.Members.Insert(at + 1, setter));
                    return root.ReplaceNode(type, changed);
                }));
            }
            // The field itself, where it is declared in this file
            var declared = field.DeclaringSyntaxReferences.FirstOrDefault();
            if (declared != null && declared.SyntaxTree == root.SyntaxTree && root.FindNode(declared.Span).FirstAncestorOrSelf<FieldDeclarationSyntax>() is FieldDeclarationSyntax declaration)
            {
                var local = SyntaxFactory.ParseCompilationUnit("[Local] class X { }").Members[0].AttributeLists[0];
                var marked = declaration.WithoutLeadingTrivia();
                marked = marked.WithAttributeLists(marked.AttributeLists.Insert(0, local.WithLeadingTrivia(declaration.GetLeadingTrivia()).WithTrailingTrivia(SyntaxFactory.Space)));
                Replace(offers, $"Make {field.Name} [Local]", "PCS0506:local", root, declaration, marked);
            }
        }

        // A value a View or a raise reads that it can't be handed, worked out on the line before into a local it reads,
        // as the message says: a property with code (`Doubled`), or what it reads of an object it can't be handed whole
        // (`firePoint.position` of an entity's object, `enemy.position` of a Transform). The line is a statement of its
        // own in a block, or a View's lambda, whose own line the local goes before (and the value reads nothing the
        // lambda declares); the value is a struct (a number, a vector, an enum...), and the line uses the object no other
        // way here. It keeps what the script means: the line read the value right there, which the simulation now does,
        // where played it would have read it later
        // PCS0938: the test the hint names (`if (target == null) return;`, `continue;` in a loop, `yield break;` in a
        // coroutine) on the line before the statement of the reference's first untested use, in its block, which then
        // covers the uses after it there. None where that isn't a statement of a block (an expression-bodied member, a
        // statement an `if` holds alone), inside a lambda or a local function, or where leaving needs a value.
        static void TestFirst(List<FixOffer> offers, string id, string message, SyntaxNode root, SyntaxNode node)
        {
            var said = Regex.Match(message, @"[Tt]est it first: (if \((?:.+ == null|!world\.Has<.+>\(.+\))\) (?:return|continue|yield break);)(?: \(From the last build in the \w+ editor\.\))?$");
            if (!said.Success)
                return;
            var statement = node.FirstAncestorOrSelf<StatementSyntax>();
            if (statement == null || !(statement.Parent is BlockSyntax block) || block.Parent is LocalFunctionStatementSyntax
                || node.Ancestors().TakeWhile(a => a != statement).Any(a => a is AnonymousFunctionExpressionSyntax || a is LocalFunctionStatementSyntax)
                || block.Ancestors().Any(a => a is AnonymousFunctionExpressionSyntax || a is LocalFunctionStatementSyntax))
                return;
            var test = SyntaxFactory.ParseStatement(said.Groups[1].Value);
            if (test.ContainsDiagnostics)
                return;
            var indent = statement.GetLeadingTrivia().Reverse().TakeWhile(t => t.IsKind(SyntaxKind.WhitespaceTrivia)).Reverse();
            var before = test.WithLeadingTrivia(statement.GetLeadingTrivia()).WithTrailingTrivia(Line(root));
            var after = statement.WithLeadingTrivia(indent);
            int at = block.Statements.IndexOf(statement);
            var tested = block.WithStatements(block.Statements.Replace(statement, after).Insert(at, before));
            offers.Add(new FixOffer("Test it first: " + said.Groups[1].Value, id, () => root.ReplaceNode(block, tested)));
        }

        static void LineBefore(List<FixOffer> offers, string id, SyntaxNode root, ExpressionSyntax handed, SemanticModel model, bool property)
        {
            if (handed is IdentifierNameSyntax bare && handed.Parent is MemberAccessExpressionSyntax self && self.Name == bare && self.Expression is ThisExpressionSyntax)
                handed = self;
            var statement = handed.FirstAncestorOrSelf<StatementSyntax>();
            // In a View's lambda the line before is the View's own, whose lambda is handed what it reads as it is there
            var lambda = handed.FirstAncestorOrSelf<AnonymousFunctionExpressionSyntax>();
            if (lambda != null)
            {
                if (!(lambda.Parent is ArgumentSyntax argument && argument.Parent?.Parent is InvocationExpressionSyntax view
                      && view.Expression is IdentifierNameSyntax named && named.Identifier.ValueText == "View" && view.Parent is ExpressionStatementSyntax viewed)
                    || lambda.Ancestors().Any(a => a is AnonymousFunctionExpressionSyntax))
                    return;
                statement = viewed;
            }
            if (!(statement is ExpressionStatementSyntax || statement is LocalDeclarationStatementSyntax) || !(statement.Parent is BlockSyntax block))
                return;
            ExpressionSyntax value = handed;
            if (!property)
            {
                while (value.Parent is MemberAccessExpressionSyntax access && access.Expression == value && !(access.Parent is InvocationExpressionSyntax call && call.Expression == access))
                    value = access;
                if (value == handed)
                    return;
            }
            if (!(model.GetTypeInfo(value).Type is ITypeSymbol type) || !type.IsValueType)
                return;
            // Its name, of what it reads: `firePoint.position` is `firePointPosition`
            var words = new List<string>();
            for (var e = value; e != null;)
            {
                if (e is MemberAccessExpressionSyntax member)
                {
                    words.Insert(0, member.Name.Identifier.ValueText);
                    e = member.Expression;
                }
                else if (e is IdentifierNameSyntax name)
                {
                    // (a local or parameter of the View's own lambda is none on the line before)
                    if (lambda != null && model.GetSymbolInfo(name).Symbol is ISymbol own && (own is ILocalSymbol || own is IParameterSymbol)
                        && own.DeclaringSyntaxReferences.Any(r => lambda.Span.Contains(r.Span)))
                        return;
                    words.Insert(0, name.Identifier.ValueText);
                    e = null;
                }
                else if (e is ThisExpressionSyntax)
                    e = null;
                else
                    return;
            }
            string word = string.Concat(words.Select((w, i) => (i == 0 ? char.ToLowerInvariant(w[0]) : char.ToUpperInvariant(w[0])) + w.Substring(1)));
            if (SyntaxFacts.GetKeywordKind(word) != SyntaxKind.None || SyntaxFacts.GetContextualKeywordKind(word) != SyntaxKind.None)
                word += "Value";
            string local = word;
            for (int n = 2; model.LookupSymbols(statement.SpanStart, name: local).Any() || block.DescendantNodes().OfType<VariableDeclaratorSyntax>().Any(v => v.Identifier.ValueText == local); n++)
                local = word + n;
            // Each place the line reads the same value
            var same = statement.DescendantNodes().OfType<ExpressionSyntax>().Where(e => e.GetType() == value.GetType() && SyntaxFactory.AreEquivalent(e, value)).ToList();
            same = same.Where(e => !same.Any(o => o != e && o.Span.Contains(e.Span))).ToList();
            var indent = statement.GetLeadingTrivia().Reverse().TakeWhile(t => t.IsKind(SyntaxKind.WhitespaceTrivia)).Reverse();
            var line = statement.ReplaceNodes(same, (was, now) => SyntaxFactory.IdentifierName(local).WithTriviaFrom(was)).WithLeadingTrivia(indent);
            var before = SyntaxFactory.ParseStatement($"var {local} = {value.WithoutTrivia()};").WithLeadingTrivia(statement.GetLeadingTrivia()).WithTrailingTrivia(Line(root));
            int at = block.Statements.IndexOf(statement);
            var worked = block.WithStatements(block.Statements.Replace(statement, line).Insert(at, before));
            offers.Add(new FixOffer($"Store {value.WithoutTrivia()} in a local first", id, () => root.ReplaceNode(block, worked)));
        }

        // Lines that reach Unity's objects written where they stand in a lambda named View, which each machine runs once
        // the tick has run there, with what they read of the simulation copied at the line:
        // `View(() => flame.SetInteger("Heat", heat));` for one expression, else a block of the lines,
        //
        //     View(() =>
        //     {
        //         animator.SetTrigger("Hit");
        //         hitSound.Play();
        //     });
        //
        // each line one indent deeper, its comments with it. `run` is statements that follow one another in a block or
        // a switch section, or one statement where a statement goes (`if (dead) View(() => boom.Play());`). Null where
        // it is neither. The porter wraps each run of the lines the lowering takes out of the simulation with it.
        public static FixOffer View(SyntaxNode root, IReadOnlyList<StatementSyntax> run)
        {
            if (run.Count == 0)
                return null;
            var first = run[0];
            var last = run[run.Count - 1];
            SyntaxList<StatementSyntax>? list = first.Parent is BlockSyntax block ? block.Statements : first.Parent is SwitchSectionSyntax section ? section.Statements : (SyntaxList<StatementSyntax>?)null;
            int at = list?.IndexOf(first) ?? 0;
            if (list == null ? run.Count != 1 : at < 0 || at + run.Count > list.Value.Count || run.Where((s, i) => list.Value[at + i] != s).Any())
                return null;
            string eol = Line(root).ToFullString();
            StatementSyntax made;
            if (run.Count == 1 && first is ExpressionStatementSyntax one)
            {
                made = SyntaxFactory.ParseStatement($"View(() => {one.Expression});");
            }
            else
            {
                string indent = Indent(first);
                string unit = IndentUnit(first, indent);
                // From the first line's first token to the last line's last: the lines between keep their comments
                var text = root.SyntaxTree.GetText().ToString(TextSpan.FromBounds(first.SpanStart, last.Span.End));
                var lines = Regex.Split(text, "\r\n|\n");
                var body = new System.Text.StringBuilder();
                for (int i = 0; i < lines.Length; i++)
                {
                    string line = lines[i].TrimEnd();
                    body.Append(eol);
                    if (line.Length > 0)
                        body.Append(i == 0 ? indent + unit : unit).Append(line);
                }
                made = SyntaxFactory.ParseStatement($"View(() =>{eol}{indent}{{{body}{eol}{indent}}});");
            }
            made = made.WithLeadingTrivia(first.GetLeadingTrivia()).WithTrailingTrivia(last.GetTrailingTrivia());
            return new FixOffer("Wrap in View(() => ...)", "View", () =>
                list == null
                    ? root.ReplaceNode(first, made)
                    : root.ReplaceNode(first.Parent, first.Parent is BlockSyntax b
                        ? (SyntaxNode)b.WithStatements(Replaced(b.Statements, at, run.Count, made))
                        : ((SwitchSectionSyntax)first.Parent).WithStatements(Replaced(((SwitchSectionSyntax)first.Parent).Statements, at, run.Count, made))));
        }

        // ...and a method's `=>` of one such line: `void Glow() => View(() => flame.Play());`. Null for another expression
        public static FixOffer View(SyntaxNode root, ExpressionSyntax body)
        {
            if (!(body.Parent is ArrowExpressionClauseSyntax arrow) || !(arrow.Parent is MethodDeclarationSyntax))
                return null;
            var made = SyntaxFactory.ParseExpression($"View(() => {body})").WithTriviaFrom(body);
            return new FixOffer("Wrap in View(() => ...)", "View", () => root.ReplaceNode(body, made));
        }

        static SyntaxList<StatementSyntax> Replaced(SyntaxList<StatementSyntax> statements, int at, int count, StatementSyntax made)
        {
            var kept = statements.Take(at).Concat(new[] { made }).Concat(statements.Skip(at + count));
            return SyntaxFactory.List(kept);
        }

        // The spaces and tabs a statement's line starts with
        static string Indent(SyntaxNode node) =>
            string.Concat(node.GetLeadingTrivia().Reverse().TakeWhile(t => t.IsKind(SyntaxKind.WhitespaceTrivia)).Reverse().Select(t => t.ToFullString()));

        // One indent of the file: what the statement's line has more than its block's brace, else four spaces
        static string IndentUnit(StatementSyntax statement, string indent)
        {
            if (statement.Parent is BlockSyntax block)
            {
                var brace = block.OpenBraceToken;
                var before = brace.LeadingTrivia.Reverse().TakeWhile(t => t.IsKind(SyntaxKind.WhitespaceTrivia)).Reverse();
                string outer = string.Concat(before.Select(t => t.ToFullString()));
                bool own = brace.GetPreviousToken().TrailingTrivia.Any(t => t.IsKind(SyntaxKind.EndOfLineTrivia));
                if (own && indent.StartsWith(outer, StringComparison.Ordinal) && indent.Length > outer.Length)
                    return indent.Substring(outer.Length);
            }
            return indent.Contains("\t") ? "\t" : "    ";
        }

        // `using <name>;` among a file's usings, before the first that sorts after it (the System ones first, as IDEs
        // keep them), or at the top
        public static CompilationUnitSyntax WithUsing(CompilationUnitSyntax unit, string name)
        {
            var line = Line(unit);
            var plain = unit.Usings;
            int at = 0;
            while (at < plain.Count && (plain[at].Alias != null || !plain[at].StaticKeyword.IsKind(SyntaxKind.None) || IsSystem(plain[at].Name.ToString())
                                        || string.CompareOrdinal(plain[at].Name.ToString(), name) < 0))
                at++;
            var directive = SyntaxFactory.ParseCompilationUnit("using " + name + ";").Usings[0].WithTrailingTrivia(line);
            if (plain.Count == 0)
            {
                // At the very top, under the file's leading comment, with a line between it and the code
                var first = unit.GetFirstToken(includeZeroWidth: true);
                var leading = first.LeadingTrivia;
                var stripped = unit.ReplaceToken(first, first.WithLeadingTrivia());
                return stripped.WithUsings(SyntaxFactory.SingletonList(directive.WithLeadingTrivia(leading).WithTrailingTrivia(line, line)));
            }
            if (at == 0)
            {
                // The first using's comment stays at the top
                var leading = plain[0].GetLeadingTrivia();
                var moved = plain.Replace(plain[0], plain[0].WithLeadingTrivia());
                return unit.WithUsings(moved.Insert(0, directive.WithLeadingTrivia(leading)));
            }
            return unit.WithUsings(plain.Insert(at, directive));
        }

        static bool IsSystem(string name) => name == "System" || name.StartsWith("System.", StringComparison.Ordinal);

        // A file that names a PlayerID (the sender a fix gave a command) with `using PurrNet;`, whose type it is, where
        // it has no such using: a player of a match is PurrNet's own PlayerID
        public static SyntaxNode WithPlayers(SyntaxNode root)
        {
            if (!(root is CompilationUnitSyntax unit) || unit.Usings.Any(u => u.Alias == null && u.StaticKeyword.IsKind(SyntaxKind.None) && u.Name.ToString() == "PurrNet"))
                return root;
            bool named = unit.DescendantNodes().OfType<IdentifierNameSyntax>().Any(n => n.Identifier.ValueText == "PlayerID"
                && !(n.Parent is QualifiedNameSyntax qualified && qualified.Right == n) && !(n.Parent is MemberAccessExpressionSyntax member && member.Name == n));
            return named ? WithUsing(unit, "PurrNet") : root;
        }

        // The file's own line ending: the first one written in it, or `\n` in a file of one line
        public static SyntaxTrivia Line(SyntaxNode root)
        {
            var line = root.DescendantTrivia().FirstOrDefault(t => t.IsKind(SyntaxKind.EndOfLineTrivia));
            return line.IsKind(SyntaxKind.None) ? SyntaxFactory.EndOfLine("\n") : line;
        }

        // `[Local] public struct Spark : IComponent` is `public struct Spark : IComponent`: a list left empty goes, its
        // line with it, and the struct keeps the list's leading trivia (its comment)
        static StructDeclarationSyntax WithoutLocal(StructDeclarationSyntax type)
        {
            var leading = type.GetLeadingTrivia();
            var lists = new List<AttributeListSyntax>();
            foreach (var list in type.AttributeLists)
            {
                var kept = list.Attributes.Where(a => a.Name.ToString() != "Local" && a.Name.ToString() != "LocalAttribute"
                                                      && a.Name.ToString() != "PurrNet.Cheetah.Local" && a.Name.ToString() != "PurrNet.Cheetah.LocalAttribute").ToList();
                if (kept.Count > 0)
                    lists.Add(list.WithAttributes(SyntaxFactory.SeparatedList(kept)));
            }
            var stripped = type.WithAttributeLists(SyntaxFactory.List(lists));
            return lists.Count == 0 ? stripped.WithLeadingTrivia(leading) : stripped;
        }

        // `public float radius = 20;` on C# 9 is `[Default(20f)] public float radius;`.
        static FieldDeclarationSyntax AsDefault(FieldDeclarationSyntax field, VariableDeclaratorSyntax variable)
        {
            var value = variable.Initializer.Value.ToString();
            var attribute = SyntaxFactory.ParseCompilationUnit("[Default(" + value + ")] class X { }").Members[0].AttributeLists[0];
            var withoutInitializer = field.ReplaceNode(variable, variable.WithInitializer(null).WithTrailingTrivia(variable.Initializer.GetTrailingTrivia()));
            var leading = field.GetLeadingTrivia();
            return withoutInitializer.WithoutLeadingTrivia()
                .WithAttributeLists(withoutInitializer.AttributeLists.Insert(0, attribute.WithLeadingTrivia(leading).WithTrailingTrivia(SyntaxFactory.Space)));
        }

        // `Math` meaning both PurrNet.Cheetah.Math and System.Math, or (the static spelling, with
        // `using PurrNet.Cheetah.Builtins;`) `Time` meaning both PurrNet.Cheetah.Builtins.Time and UnityEngine.Time:
        // say which, once for the file, with a using alias for each type the compiler names, the API's first. Each
        // alias offer's key names the type, so the porter can take the one a name meant before the API's using came
        static void Ambiguous(List<FixOffer> offers, SyntaxNode root, SyntaxNode node, SemanticModel model)
        {
            if (!(node is IdentifierNameSyntax name) || !(root is CompilationUnitSyntax unit))
                return;
            var types = model.GetSymbolInfo(name).CandidateSymbols.Select(s => s as INamedTypeSymbol ?? s.ContainingType).Where(t => t != null)
                .Distinct<INamedTypeSymbol>(SymbolEqualityComparer.Default)
                .OrderBy(t => InApi(t.ContainingNamespace) ? 0 : 1).ThenBy(t => t.ToDisplayString(), StringComparer.Ordinal).ToList();
            var newline = Line(root);
            // Inside a namespace, a using written in it is read before the file's: the API's namespace's using there makes
            // every name it shares with the file's other usings the API's, with no alias for each
            var space0 = node.FirstAncestorOrSelf<NamespaceDeclarationSyntax>();
            foreach (var api in types.Where(t => InApi(t.ContainingNamespace)).Select(t => t.ContainingNamespace.ToDisplayString()).Distinct())
            {
                var purr = unit.Usings.FirstOrDefault(u => u.Alias == null && u.StaticKeyword.IsKind(SyntaxKind.None) && u.Name.ToString() == api);
                if (purr == null || space0 == null)
                    continue;
                offers.Add(new FixOffer($"Use {api}'s types in this namespace", "CS0104:prefer:" + api, () =>
                {
                    var moved = unit.RemoveNode(purr, SyntaxRemoveOptions.KeepNoTrivia);
                    var target = moved.DescendantNodes().OfType<NamespaceDeclarationSyntax>().First(n => n.Name.ToString() == space0.Name.ToString());
                    // Indented as the namespace's members are, with a line between it and them
                    var indent = target.Members.FirstOrDefault()?.GetLeadingTrivia().LastOrDefault(t => t.IsKind(SyntaxKind.WhitespaceTrivia)) ?? SyntaxFactory.Whitespace("    ");
                    var inside = SyntaxFactory.UsingDirective(SyntaxFactory.ParseName(api)).NormalizeWhitespace()
                        .WithLeadingTrivia(indent).WithTrailingTrivia(newline, newline);
                    return moved.ReplaceNode(target, target.WithUsings(target.Usings.Insert(0, inside)));
                }));
            }
            // The alias is the type's own name, which `[Min]` finds as well as `Min` would
            foreach (var type in types.Where(t => !t.IsGenericType))
            {
                string space = type.ContainingNamespace.ToDisplayString();
                var alias = SyntaxFactory.UsingDirective(SyntaxFactory.NameEquals(type.Name), SyntaxFactory.ParseName(type.ToDisplayString()))
                    .NormalizeWhitespace().WithTrailingTrivia(newline);
                offers.Add(new FixOffer($"Use {space}'s {type.Name} in this file", "CS0104:alias:" + type.ToDisplayString(), () => unit.AddUsings(alias)));
            }
        }
    }

    // A form's first line, as the fix over a marked message writes it beside the form's name (FixOffers.FormSaid) and the
    // porter beside it (compiler/csharp/Porter, Porter.Forms.cs): what Unity handed the message, which the form's event
    // carries, made a local the body reads as it read the parameter, `float breakForce = j.force.magnitude;`
    // (Lowerer.Asked, JointFirstLine). The rest of the method's text is kept: a block's statements, and an expression's
    // body made a block of the line and the expression.
    public static class FormLines
    {
        // What a message says of a form's first line: "`[On<Events.JointBroke>] void OnJointBroke(Events.JointBroke j)`, its first line `...`"
        static readonly Regex FirstLineSaid = new Regex(@"\)`, its first line `([^`]+)`");

        // The line a message says, or null
        public static string Said(string message)
        {
            var said = FirstLineSaid.Match(message);
            return said.Success ? said.Groups[1].Value : null;
        }

        // The change that writes `line` first in the method's body: before its first statement, at its indent; an
        // expression's body made a block at the method's indent. None for a method with neither, or an empty block
        // (which reads nothing Unity handed it)
        public static List<TextChange> FirstLine(MethodDeclarationSyntax method, string line)
        {
            var changes = new List<TextChange>();
            string eol = EndOfLine(method);
            if (method.Body != null)
            {
                var first = method.Body.Statements.FirstOrDefault();
                if (first == null)
                    return changes;
                changes.Add(new TextChange(new TextSpan(first.SpanStart, 0), line + eol + IndentOf(first)));
                return changes;
            }
            if (method.ExpressionBody == null)
                return changes;
            string indent = IndentOf(method);
            string inner = indent + "    ";
            var expression = method.ExpressionBody.Expression;
            string block = eol + indent + "{" + eol + inner + line + eol + inner + expression + ";" + eol + indent + "}";
            // From the end of the parameter list (its space and `=>` go) to the end of the `;`
            changes.Add(new TextChange(TextSpan.FromBounds(method.ParameterList.Span.End, method.SemicolonToken.Span.End), block));
            return changes;
        }

        // The whitespace before a node on its line
        static string IndentOf(SyntaxNode node)
        {
            var text = node.SyntaxTree.GetText();
            var line = text.Lines.GetLineFromPosition(node.SpanStart);
            int at = line.Start;
            while (at < node.SpanStart && char.IsWhiteSpace(text[at]))
                at++;
            return text.ToString(TextSpan.FromBounds(line.Start, at));
        }

        // The file's line end, as its first line has it
        static string EndOfLine(SyntaxNode node)
        {
            var text = node.SyntaxTree.GetText();
            foreach (var line in text.Lines)
                if (line.EndIncludingLineBreak > line.End)
                    return text.ToString(TextSpan.FromBounds(line.End, line.EndIncludingLineBreak));
            return "\n";
        }
    }
}
