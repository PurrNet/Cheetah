// `SendMessage("Heal", amount)` in simulated code. Unity calls the method of that name on every
// script of the object, found by its name while the game runs. Where the name is a constant, every class of the game
// that has a method of that name is known when the code is compiled, so the statement is read as the calls it makes,
// one for each such class, in the order the simulation has the classes' files: `if (TryGetComponent(out Health
// sentHealth)) sentHealth.Heal(amount);`, `if (other.TryGetComponent(out Health sentHealth)) ...` for another object,
// and the class's own method called as its own (`Heal(amount);`). The lowering reads those as it reads the same lines
// written by hand (a component of the entity looked up, a method of another object's component: Identity.References),
// so what each method needs is found as for any call. The calls are written into a compilation the lowering alone
// reads; the game's C# is not changed, and every place the lowering names in it (a diagnostic, a line of the Purr's
// map) is said again where the game's own text has it. A method another class then calls that C# would not let it
// (private, protected) is `internal` in that compilation. What isn't one of these is refused where it is written
// (MessageAdvice, Lowerer.Small.cs), with what to write.
//
// `BroadcastMessage` and `SendMessageUpwards` are the same, each class's method called in a loop over the
// components of that class the search finds, the object's own first: `foreach (var sentHealth in
// GetComponentsInChildren<Health>()) sentHealth.Heal(amount);`, `GetComponentsInParent` up (Identity.Children).

using System;
using System.Collections.Generic;
using System.Linq;
using System.Threading;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;
using Microsoft.CodeAnalysis.Text;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // The compilation the lowering reads where the game sends messages (or writes another of the forms read as
        // longer C#: Lowerer.ReadAs.cs), and how its places are the game's.
        internal sealed class SentMessages
        {
            internal Compilation Compilation;
            // For each tree written again: the game's own, and the changes made to it, in order (where in the game's
            // text, how long there, where in the new, how long there)
            internal readonly Dictionary<SyntaxTree, (SyntaxTree Original, List<(int At, int Length, int To, int ToLength)> Changes)> Trees =
                new Dictionary<SyntaxTree, (SyntaxTree, List<(int, int, int, int)>)>();
            // For a tree another pass wrote, the game's text copied into what was written: from where, how much, to where,
            // how much there (a name written as another's: not the same)
            internal readonly Dictionary<SyntaxTree, List<(int At, int Length, int To, int ToLength)>> Copies = new Dictionary<SyntaxTree, List<(int, int, int, int)>>();

            // A place in the compilation as the game's text has it: a place in written calls is the message's own.
            internal Location Back(Location location)
            {
                while (location != null && location.IsInSource && Trees.TryGetValue(location.SourceTree, out var tree))
                    location = Location.Create(tree.Original, Before(location.SourceTree, tree.Changes, location.SourceSpan));
                return location;
            }

            TextSpan Before(SyntaxTree written, List<(int At, int Length, int To, int ToLength)> changes, TextSpan span)
            {
                if (Copies.TryGetValue(written, out var copies))
                    foreach (var c in copies)
                        if (span.Start >= c.To && span.End <= c.To + c.ToLength)
                            return c.Length == c.ToLength ? new TextSpan(c.At + span.Start - c.To, span.Length) : new TextSpan(c.At, c.Length);
                int start = Map(changes, span.Start, false), end = Map(changes, span.End, true);
                return TextSpan.FromBounds(start, Math.Max(start, end));
            }

            internal LoweringDiagnostic Back(LoweringDiagnostic d) =>
                Trees.Count == 0 || !d.Location.IsInSource || !Trees.ContainsKey(d.Location.SourceTree) ? d
                    : new LoweringDiagnostic(Back(d.Location), d.Id, Said(d.Message, d.Location), Said(d.Summary, d.Location)) { OneThread = d.OneThread, Asks = d.Asks };

            // A message in the game's own names: one written in a name's place (`itOut`, `items[iAt]` for `i`) is that name.
            string Said(string message, Location location)
            {
                message = WithoutNotes(message);
                for (var at = location; at != null && at.IsInSource && Trees.TryGetValue(at.SourceTree, out var tree); at = Location.Create(tree.Original, Before(at.SourceTree, tree.Changes, at.SourceSpan)))
                {
                    if (!Copies.TryGetValue(at.SourceTree, out var copies))
                        continue;
                    SourceText written = at.SourceTree.GetText(), own = tree.Original.GetText();
                    var names = new Dictionary<string, string>(StringComparer.Ordinal);
                    foreach (var c in copies)
                        if (c.Length != c.ToLength && c.ToLength < 200 && SyntaxFacts.IsValidIdentifier(own.ToString(new TextSpan(c.At, c.Length))) && SyntaxFacts.GetKeywordKind(own.ToString(new TextSpan(c.At, c.Length))) == SyntaxKind.None)
                            names[written.ToString(new TextSpan(c.To, c.ToLength))] = own.ToString(new TextSpan(c.At, c.Length));
                    // (`found`, what a search in a line was kept in, is the search: Lowerer.ReadAs.None.cs)
                    var member = at.SourceTree.GetRoot().FindToken(at.SourceSpan.Start).Parent?.FirstAncestorOrSelf<MemberDeclarationSyntax>();
                    foreach (var c in copies)
                        if (member != null && member.Span.Contains(c.To) && c.ToLength < 12 && c.To < at.SourceSpan.End && written.ToString(new TextSpan(c.To, c.ToLength)) is var kept && kept.StartsWith("found", StringComparison.Ordinal) && kept.Skip(5).All(char.IsDigit)
                            && !SyntaxFacts.IsValidIdentifier(own.ToString(new TextSpan(c.At, c.Length))))
                            names[kept] = Short(own.ToString(new TextSpan(c.At, c.Length)));
                    // (`new List<int> { a, b }`, where the message is about it, is the `[a, b]` it was: Lowerer.ReadAs.Listed.cs)
                    foreach (var c in tree.Changes)
                        if (c.Length > 0 && own[c.At] == '[' && at.SourceSpan.IntersectsWith(new TextSpan(c.To, c.ToLength)))
                            names[Short(written.ToString(new TextSpan(c.To, c.ToLength)))] = Short(own.ToString(new TextSpan(c.At, c.Length)));
                    foreach (var name in names.OrderByDescending(n => n.Key.Length))
                        for (int i = 0; (i = message.IndexOf(name.Key, i, StringComparison.Ordinal)) >= 0;)
                        {
                            bool whole = (i == 0 || !SyntaxFacts.IsIdentifierPartCharacter(message[i - 1])) && (i + name.Key.Length == message.Length || !SyntaxFacts.IsIdentifierPartCharacter(message[i + name.Key.Length]));
                            if (whole)
                                message = message.Substring(0, i) + name.Value + message.Substring(i + name.Key.Length);
                            i += whole ? name.Value.Length : name.Key.Length;
                        }
                }
                return message;
            }

            // A node of the compilation as the game's tree has it (the shown lines a test deletes)
            internal SyntaxNode Back(SyntaxNode node)
            {
                if (node == null || !Trees.ContainsKey(node.SyntaxTree))
                    return node;
                var at = Back(node.GetLocation());
                return at.SourceTree.GetRoot().FindNode(at.SourceSpan);
            }

            static int Map(List<(int At, int Length, int To, int ToLength)> changes, int p, bool end)
            {
                int by = 0;
                foreach (var c in changes)
                {
                    if (p < c.To || end && p == c.To)
                        break;
                    if (p < c.To + c.ToLength)
                        return end ? c.At + c.Length : c.At;
                    by = c.At + c.Length - (c.To + c.ToLength);
                }
                return p + by;
            }
        }

        // The compilation with each message the simulation calls directly written as its calls: null where the game
        // sends none that is, which costs a look at each file's names.
        static readonly string[] SendWords = { "SendMessage", "BroadcastMessage", "SendMessageUpwards" };

        static SentMessages Sent(Reading reading)
        {
            var (compilation, cancel) = (reading.Compilation, reading.Cancel);
            var sending = compilation.SyntaxTrees.Where(t => !IsShownTree(t) && MayHaveAny(t, SendWords) && t.GetRoot(cancel).DescendantTokens()
                .Any(k => k.IsKind(SyntaxKind.IdentifierToken) && k.ValueText is "SendMessage" or "BroadcastMessage" or "SendMessageUpwards")).ToList();
            if (sending.Count == 0)
                return null;
            var planner = reading.Planner();
            var changes = new Dictionary<SyntaxTree, List<TextChange>>();
            var widened = new HashSet<IMethodSymbol>(SymbolEqualityComparer.Default);
            void change(SyntaxTree tree, TextChange c)
            {
                if (!changes.TryGetValue(tree, out var list))
                    changes[tree] = list = new List<TextChange>();
                list.Add(c);
            }
            foreach (var tree in planner.GameTrees().Where(sending.Contains))
            {
                var m = planner.ModelOf(tree);
                foreach (var call in tree.All<InvocationExpressionSyntax>())
                {
                    if (planner.SendPlan(call, m, out var text, out var widen, out var span) != null || text == null)
                        continue;
                    change(tree, new TextChange(span, text));
                    foreach (var method in widen)
                        if (widened.Add(method) && Widened(method) is (SyntaxTree at, TextChange c))
                            change(at, c);
                }
            }
            if (changes.Count == 0)
                return null;
            var sent = new SentMessages();
            var written = compilation;
            foreach (var pair in changes)
            {
                var tree = pair.Key;
                var ordered = pair.Value.OrderBy(c => c.Span.Start).ToList();
                var text = tree.GetText(cancel);
                var again = tree.WithChangedText(text.WithChanges(ordered));
                var map = new List<(int, int, int, int)>();
                int moved = 0;
                foreach (var c in ordered)
                {
                    map.Add((c.Span.Start, c.Span.Length, c.Span.Start + moved, c.NewText.Length));
                    moved += c.NewText.Length - c.Span.Length;
                }
                sent.Trees[again] = (tree, map);
                written = written.ReplaceSyntaxTree(tree, again);
            }
            sent.Compilation = written;
            return sent;
        }

        // The messages the compilation read has written as their calls, where the lowering reads one (Lower)
        SentMessages sentMessages;

        // What the game's own text has where `token` is: another where it was written for it
        string OwnText(SyntaxToken token) =>
            (sentMessages?.Back(token.GetLocation()) ?? token.GetLocation()) is { SourceTree: { } tree } at ? tree.GetText().ToString(at.SourceSpan) : token.Text;

        // Whether `at` is in calls written for a message, which the game's text has as `SendMessage(...)`
        // (the last pass's trees, whose text is a message's calls and nothing another pass wrote: Lowerer.ReadAs.cs)
        bool IsSent(SyntaxNode at) => sentMessages != null && !sentMessages.Copies.ContainsKey(at.SyntaxTree) && sentMessages.Trees.TryGetValue(at.SyntaxTree, out var tree)
            && tree.Changes.Any(c => at.SpanStart >= c.To && at.SpanStart < c.To + c.ToLength);

        // `void Heal(int amount)` called from another class: `internal void Heal(int amount)`, and `protected` (with
        // the overrides of it, which must say the same) `protected internal`. Null where nothing is to change.
        static (SyntaxTree, TextChange)? Widened(IMethodSymbol method)
        {
            if (!(method.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is MethodDeclarationSyntax d))
                return null;
            var mods = d.Modifiers;
            var protectedToken = mods.FirstOrDefault(t => t.IsKind(SyntaxKind.ProtectedKeyword));
            if (protectedToken.IsKind(SyntaxKind.ProtectedKeyword))
                return (d.SyntaxTree, new TextChange(new TextSpan(protectedToken.Span.End, 0), " internal"));
            var privateToken = mods.FirstOrDefault(t => t.IsKind(SyntaxKind.PrivateKeyword));
            if (privateToken.IsKind(SyntaxKind.PrivateKeyword))
                return (d.SyntaxTree, new TextChange(privateToken.Span, "internal"));
            int at = mods.Count > 0 ? mods[0].SpanStart : d.ReturnType.SpanStart;
            return (d.SyntaxTree, new TextChange(new TextSpan(at, 0), "internal "));
        }

        // ---- Which methods hear one ----

        // A message's statement as the calls it makes (`text`, in place of `span`: the statement, or a method's or a
        // lambda's `=> SendMessage(...)`), and the methods those reach that C# would not let the calling class call
        // (`widen`). Returns why it can't be (and `text` null); null with `text` null where the call is no message the
        // simulation's code sends.
        string SendPlan(InvocationExpressionSyntax call, CachedModel m, out string text, out List<IMethodSymbol> widen, out TextSpan span)
        {
            text = null;
            widen = new List<IMethodSymbol>();
            span = default;
            if (!(m.GetSymbolInfo(call).Symbol is IMethodSymbol method) || !IsUnity(method.ContainingType)
                || method.Name != "SendMessage" && method.Name != "SendMessageUpwards" && method.Name != "BroadcastMessage")
                return null;
            var calling = call.FirstAncestorOrSelf<ClassDeclarationSyntax>() is ClassDeclarationSyntax inside ? m.GetDeclaredSymbol(inside) as INamedTypeSymbol : null;
            if (calling == null || !IsIdentity(calling))
                return null;
            var args = call.ArgumentList.Arguments;
            string name = method.Name;
            // BroadcastMessage goes to the object and every object under it, SendMessageUpwards to the object and each
            // one above it: for each class, each of its components there that the search finds (Identity.Children)
            bool each = name != "SendMessage";
            string search = name == "BroadcastMessage" ? "GetComponentsInChildren" : "GetComponentsInParent";
            if (args.Count == 0)
                return null;
            if (!(m.GetConstantValue(args[0].Expression) is { HasValue: true } constant) || !(constant.Value is string called))
                return $"`{name}` needs a constant method name, not `{args[0].Expression}`. Write `{name}(\"Heal\", amount)`, or call the method: {(each ? $"`foreach (var health in {search}<Health>()) health.Heal(amount);`" : "`if (TryGetComponent(out Health health)) health.Heal(amount);`")}.";
            bool isOptions(ArgumentSyntax a) => m.GetTypeInfo(a.Expression).Type?.Name == "SendMessageOptions";
            var values = args.Skip(1).Where(a => !isOptions(a)).ToList();
            var options = args.Skip(1).FirstOrDefault(isOptions);
            bool required = true;
            if (options != null)
            {
                if (!(m.GetConstantValue(options.Expression) is { HasValue: true } chosen))
                    return $"`{name}` needs a constant option, not `{options.Expression}`. Write `SendMessageOptions.DontRequireReceiver` or leave it out.";
                required = Convert.ToInt32(chosen.Value) == 0;
            }
            // Where its calls are written: in place of the statement, of a method's `=> SendMessage(...);`, or of a
            // lambda's body
            if (call.Parent is ExpressionStatementSyntax statement)
                span = statement.Span;
            else if (call.Parent is ArrowExpressionClauseSyntax arrow && (arrow.Parent is MethodDeclarationSyntax || arrow.Parent is LocalFunctionStatementSyntax))
                span = TextSpan.FromBounds(arrow.SpanStart, (arrow.Parent is MethodDeclarationSyntax declared ? declared.SemicolonToken : ((LocalFunctionStatementSyntax)arrow.Parent).SemicolonToken).Span.End);
            else if (call.Parent is LambdaExpressionSyntax lambda && lambda.ExpressionBody == call)
                span = call.Span;
            else if (call.Parent is ConditionalAccessExpressionSyntax maybe)
                return $"`?.` isn't supported with `{name}`. Write `if ({maybe.Expression} != null) {maybe.Expression}.{name}(\"{called}\"{(values.Count > 0 ? ", ..." : "")});`.";
            else
                return $"`{name}(\"{called}\")` must be its own statement: `{name}(\"{called}\"{(values.Count > 0 ? ", ..." : "")});`.";
            if (UnityMessages.Contains(called))
                return $"`{called}` is a message Unity sends itself, so simulated code can't send it. Move its code to a method with another name and send that.";
            var value = values.FirstOrDefault()?.Expression;
            var valueType = value == null ? null : m.GetTypeInfo(value).Type;
            var receiver = ReceiverOf(call);
            bool self = receiver == null || receiver is ThisExpressionSyntax || receiver.ToString() is "gameObject" or "transform" or "this.gameObject" or "this.transform";
            // A message to this object alone, heard by the calling class: its own method, called as its own
            bool ownOf(INamedTypeSymbol type) => !each && self && (Same(type, calling) || IsUnder(calling, type));
            // The line to write by hand for a class's method
            string byHand(INamedTypeSymbol type, string member, string arguments)
            {
                if (ownOf(type))
                    return $"`{member}({arguments});`";
                string x = FirstLower(type.Name);
                return each
                    ? $"`foreach (var {x} in {(self ? "" : receiver + ".")}{search}<{type.Name}>()) {x}.{member}({arguments});`"
                    : $"`if ({(self ? "" : receiver + ".")}TryGetComponent(out {type.Name} {x})) {x}.{member}({arguments});`";
            }

            // Every class of the game with a method of that name: the simulation's hear it, a plain one can't be called
            var hearers = new List<(INamedTypeSymbol Type, IMethodSymbol Method, int Order)>();
            int order = 0;
            foreach (var tree in GameTrees())
            {
                var tm = ModelOf(tree);
                foreach (var declared in tree.Declared<ClassDeclarationSyntax>())
                {
                    order++;
                    if (!(tm.GetDeclaredSymbol(declared) is INamedTypeSymbol type) || hearers.Any(h => Same(h.Type, type)))
                        continue;
                    var named = type.GetMembers(called).OfType<IMethodSymbol>().Where(x => x.MethodKind == MethodKind.Ordinary).ToList();
                    if (named.Count == 0)
                        continue;
                    if (!IsIdentity(type))
                    {
                        if (!IsScriptClass(type))
                            continue;
                        return $"`{type.Name}` also has a `{called}`, and it's plain C#, which simulated code can't call. Rename it, or send the message from plain C#.";
                    }
                    if (named.Count > 1)
                        return $"`{type.Name}` has {named.Count} methods named `{called}`. Give them different names and call the one you mean: {byHand(type, called, "...")}.";
                    var heard = named[0];
                    if (heard.IsOverride)
                        continue; // Heard through the class that declares it
                    if (heard.IsStatic)
                        return $"`{type.Name}.{called}` is static, so a message can't reach it. Call it directly: `{type.Name}.{called}(...)`.";
                    if (heard.IsGenericMethod || heard.Parameters.Any(p => p.RefKind != RefKind.None) || heard.Parameters.Length > 1)
                        return $"`{type.Name}.{called}` takes {(heard.IsGenericMethod ? "types" : heard.Parameters.Length > 1 ? heard.Parameters.Length + " values" : "a `ref` or an `out`")}, and a message passes one value at most. Call it directly: {byHand(type, called, "...")}.";
                    if (IsEnumerator(heard.ReturnType))
                        return $"`{type.Name}.{called}` is a coroutine, so a message can't start it. Start it directly: {byHand(type, "StartCoroutine", (ownOf(type) ? "" : FirstLower(type.Name) + ".") + called + "(" + string.Join(", ", values.Select(v => v.Expression.ToString())) + ")")}.";
                    if (heard.Parameters.Length == 1)
                    {
                        string wants = heard.Parameters[0].Type.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat);
                        if (value == null)
                            return $"`{type.Name}.{called}` needs {An(wants)}. Pass one: `{name}(\"{called}\", value)`.";
                        bool fits = value.IsKind(SyntaxKind.NullLiteralExpression) ? heard.Parameters[0].Type.IsReferenceType
                            : valueType != null && ((CSharpCompilation)compilation).ClassifyConversion(valueType, heard.Parameters[0].Type) is var conversion
                              && (conversion.IsIdentity || conversion.IsReference && conversion.IsImplicit);
                        if (!fits)
                            return $"`{type.Name}.{called}` takes {An(wants)}, but this message passes {(valueType == null ? "a value with no type" : An(valueType.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat)))}. Pass {An(wants)}{(heard.Parameters[0].Type.SpecialType == SpecialType.System_Single ? $" (`{value}f` or `(float){value}`)" : "")}.";
                    }
                    hearers.Add((type, heard, order));
                }
            }
            // A class under another that hears it, with a method of its own of that name: C# would call it as the class
            // above's, Unity as its own
            foreach (var h in hearers)
                if (hearers.Any(o => !Same(o.Type, h.Type) && IsUnder(h.Type, o.Type)))
                    return $"`{h.Type.Name}.{called}` hides the `{called}` of its base class. Make it an `override`, or rename it.";

            int position = call.SpanStart;
            string local(string wanted)
            {
                string chosen = wanted;
                for (int n = 2; m.LookupSymbols(position, name: chosen).Length > 0; n++)
                    chosen = wanted + n;
                return chosen;
            }
            string typeName(INamedTypeSymbol type)
            {
                var found = m.LookupNamespacesAndTypes(position, name: type.Name);
                return found.Length == 1 && Same(found[0], type) ? type.Name : type.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat);
            }
            if (hearers.Count == 0 && required)
                return $"No class in the game has a method named `{called}`, so nothing receives this message. Remove it, or send it with `SendMessageOptions.DontRequireReceiver`.";
            var parts = new List<string>();
            string handed = value == null ? "" : value.ToString();
            bool anyTakes = hearers.Any(h => h.Method.Parameters.Length == 1);
            // The value is worked out once, before any hears it, and where none does, as Unity does: kept where more
            // than one hears it or it changes something (a call), which a search's loop would work out for each
            if (value != null && !m.GetConstantValue(value).HasValue && (anyTakes ? hearers.Count > 1 || !IsPlain(value) : !IsPlain(value)))
            {
                handed = local("sentValue");
                parts.Add($"var {handed} = {value};");
            }
            string to = self ? "" : receiver.ToString() + ".";
            // The object is found once, as Unity finds it: kept where finding it calls something. (A field it reads is
            // read again for each class, which differs only where a method that hears it changes the sender's field;
            // a GameObject kept in a local would be a shown line's.)
            if (!self && !IsPlain(receiver))
            {
                string kept = local("sentTo");
                parts.Add($"var {kept} = {receiver};");
                to = kept + ".";
            }
            foreach (var h in hearers.OrderBy(h => h.Order))
            {
                string argument = h.Method.Parameters.Length == 1 ? handed : "";
                bool own = ownOf(h.Type);
                if (!compilation.IsSymbolAccessibleWithin(h.Method, calling, own ? calling : h.Type))
                {
                    if (h.Method.DeclaredAccessibility == Accessibility.ProtectedAndInternal)
                        return $"`{h.Type.Name}.{called}` is `private protected`, so this message can't call it. Make it `internal`.";
                    widen.Add(h.Method);
                    widen.AddRange(Overriders(h.Method));
                }
                if (own)
                {
                    parts.Add($"{called}({argument});");
                    continue;
                }
                string named = local("sent" + h.Type.Name);
                parts.Add(each
                    ? $"foreach (var {named} in {to}{search}<{typeName(h.Type)}>()) {named}.{called}({argument});"
                    : $"if ({to}TryGetComponent(out {typeName(h.Type)} {named})) {named}.{called}({argument});");
            }
            text = (parts.Count == 0 ? "{ }" : "{ " + string.Join(" ", parts) + " }") + LineBreaks(call.SyntaxTree.GetText(cancel).ToString(span));
            return null;
        }

        // Every method of the game's that overrides `method`, at any depth
        IEnumerable<IMethodSymbol> Overriders(IMethodSymbol method)
        {
            foreach (var tree in GameTrees())
            {
                var tm = ModelOf(tree);
                foreach (var d in tree.Declared<MethodDeclarationSyntax>())
                    if (tm.GetDeclaredSymbol(d) is IMethodSymbol o && o.IsOverride)
                        for (var up = o.OverriddenMethod; up != null; up = up.OverriddenMethod)
                            if (Same(up.OriginalDefinition, method.OriginalDefinition))
                            {
                                yield return o;
                                break;
                            }
            }
        }

        // A class Unity puts on an object: one that derives from MonoBehaviour
        static bool IsScriptClass(INamedTypeSymbol type)
        {
            for (var t = type.BaseType; t != null; t = t.BaseType)
                if (t.Name == "MonoBehaviour" && IsUnity(t))
                    return true;
            return false;
        }

        // What reads the same however often it is read, with nothing changed: names, `this`, members, literals and
        // what operators make of them
        static bool IsPlain(ExpressionSyntax e) => !e.DescendantNodesAndSelf().Any(n =>
            n is InvocationExpressionSyntax || n is AssignmentExpressionSyntax || n is ObjectCreationExpressionSyntax || n is ImplicitObjectCreationExpressionSyntax
            || n is PostfixUnaryExpressionSyntax p && !p.IsKind(SyntaxKind.SuppressNullableWarningExpression)
            || n is PrefixUnaryExpressionSyntax q && (q.IsKind(SyntaxKind.PreIncrementExpression) || q.IsKind(SyntaxKind.PreDecrementExpression))
            || n is ElementAccessExpressionSyntax || n is AwaitExpressionSyntax || n is AnonymousFunctionExpressionSyntax);

        // The line ends of what a message's calls are written in place of, kept after them, so every line after it is
        // where it was
        static string LineBreaks(string text)
        {
            var breaks = new System.Text.StringBuilder();
            for (int i = 0; i < text.Length; i++)
            {
                if (text[i] == '\r' && i + 1 < text.Length && text[i + 1] == '\n')
                {
                    breaks.Append("\r\n");
                    i++;
                }
                else if (text[i] == '\n' || text[i] == '\r')
                {
                    breaks.Append(text[i]);
                }
            }
            return breaks.ToString();
        }

        static string FirstLower(string name) => char.ToLowerInvariant(name[0]) + name.Substring(1);
    }
}
