// C# events between simulated scripts: `enemy.Died += OnEnemyDied;` in code the simulation runs, and
// `Died?.Invoke(this)` in the publisher's. A subscription the simulation's code makes is the match's state, and a raise
// calls each method subscribed, inside the raise, in the order they were subscribed, as C# does.
//
// - **Closed at compile time.** Which methods can ever be subscribed to an event is every `+=` of it in code the
//   simulation reaches (`Events`, read from the text before the study): each is a case, numbered from 1 in the files'
//   order. An event no such code subscribes to is what it was before, a shown line, to the byte.
// - **The state is the publisher's component**: `List<PurrHeard> Died;`, an element a subscription: the entity the
//   method runs for (`who`) and its case (`which`). So it is in the snapshots, the hashes, what is sent and a
//   recording, and a destroyed publisher's list goes with it.
// - **A raise is a function of the event's** (`Combatant_Died_raise`): a loop over the list as it was when the raise
//   began (the read-only component it is handed keeps its lists), and for each element the case's method, called as
//   a call through a reference is (Identity.Entities, `ThroughCall`; the dispatchers of Identity.Inherit): the
//   subscriber's component in an Edit of its entity, so an entity that is gone, or no longer has the class, is not
//   called. No lookup at run time, nothing allocated, a direct call for each case.
// - **Plain C#'s listeners keep what they had**: the raise is still the shown line it was (a send of its run's event,
//   or a line kept true), which plays the C# event on each machine, where only plain C# has subscribed.
// - **A UnityEvent field of a simulated class is one too** (`onDeath.AddListener(OnDied)`, `RemoveListener`,
//   `RemoveAllListeners`, `onDeath.Invoke()`): the same list and the same functions, by Unity's rules where they
//   differ from C#'s (RemoveListener takes off every match).

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // An event of a simulated class that the simulation's code subscribes a method to
        sealed class Subscribers
        {
            public ISymbol Event;                   // The C# event, or the UnityEvent field
            public bool Unity;                      // A UnityEvent: AddListener, RemoveListener, Invoke
            public INamedTypeSymbol Owner;          // The class that declares it, whose component keeps the list
            public readonly List<IMethodSymbol> Cases = new List<IMethodSymbol>();   // Case n is Cases[n - 1]
            // The cases some `+=` subscribes for an object that may not be the publisher (`enemy.Died += OnDied;`)
            public readonly HashSet<IMethodSymbol> ForOthers = new HashSet<IMethodSymbol>(SymbolEqualityComparer.Default);
            public string Name;                     // The raise's function
            public string Struct;                   // Its subscriptions' struct where a lambda takes values with it (Events.Lambdas)
            public bool Wanted;                     // A raise was written: the function is
            public bool SubscribeWanted;            // ...and a `+=`: its function
            public string Refused;                  // Why a raise can't be written
            public SyntaxNode At;
            // What the cases need, which the raise is handed: settled with the study
            public bool Time, Writes;
            // For each value the event hands: whether a method subscribed reads the fields of the object it is (the
            // raise is handed that object's component as well as its entity)
            public bool[] Reads;
            // The methods subscribed a raise can't call, with why: refused at each `+=` of them
            public readonly Dictionary<IMethodSymbol, string> CaseRefused = new Dictionary<IMethodSymbol, string>(SymbolEqualityComparer.Default);
            // Code kept in a field (Events.Code): one value, not a list; its places, and the name its function and its
            // struct are made from (`Door_onDone`)
            public bool Single;
            public string Stem;
            public readonly List<ISymbol> Places = new List<ISymbol>();
            // The Inspector's listeners (Events.Inspector): their cases, after every case of the code's, by number
            public readonly Dictionary<int, Wired> Inspector = new Dictionary<int, Wired>();
        }

        readonly Dictionary<ISymbol, Subscribers> heard = new Dictionary<ISymbol, Subscribers>(SymbolEqualityComparer.Default);
        readonly List<Subscribers> heardOrder = new List<Subscribers>();
        // The raises each method makes, with the event each raises
        readonly Dictionary<IMethodSymbol, List<(SyntaxNode Node, Subscribers Subscribers)>> raisesOf = new Dictionary<IMethodSymbol, List<(SyntaxNode, Subscribers)>>(SymbolEqualityComparer.Default);
        readonly Queue<Subscribers> raiseQueue = new Queue<Subscribers>();
        readonly Queue<Subscribers> subscribeQueue = new Queue<Subscribers>();

        const string HeardStruct = "PurrHeard";

        // ---- What is subscribed: read from the text, before the study ----

        void HeardEvents()
        {
            var declared = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            var unityEvents = new HashSet<SyntaxTree>(GameTreesOf("UnityEvent"));
            var reached = ReachedOnce();
            foreach (var tree in GameTrees())
            {
                var m = ModelOf(tree);
                foreach (var field in tree.Declared<EventFieldDeclarationSyntax>())
                    foreach (var v in field.Declaration.Variables)
                        if (m.GetDeclaredSymbol(v) is IEventSymbol e && IsIdentity(e.ContainingType))
                            declared.Add(e);
                // ...and a UnityEvent field of a simulated class (a static one isn't: a gap, said in the note)
                foreach (var field in tree.Declared<FieldDeclarationSyntax>())
                    foreach (var v in field.Declaration.Variables)
                        if (unityEvents.Contains(tree) && m.GetDeclaredSymbol(v) is IFieldSymbol f && !f.IsStatic && IsIdentity(f.ContainingType) && IsUnityEvent(f.Type))
                            declared.Add(f);
            }
            // ...and a field of code that the simulation's code adds to with `+=` (Events.Code)
            CodeListsDeclared(declared, reached);
            if (declared.Count == 0)
                return;
            var declaredNames = new HashSet<string>(declared.Select(d => d.Name), StringComparer.Ordinal);
            foreach (var tree in GameTrees(declaredNames))
            {
                if (IsShownTree(tree))
                    continue;
                var m = ModelOf(tree);
                foreach (var node in tree.AllOf<AssignmentExpressionSyntax, InvocationExpressionSyntax>())
                {
                    var (list, handed) = AddedAt(node, m);
                    bool adds = list != null;
                    if (!adds)
                        (list, handed) = RemovedAt(node, m);
                    // `onDone = Finish;` of a field of code `+=` adds to: the list is Finish alone (Events.Code)
                    if (list == null && node is AssignmentExpressionSyntax set && set.IsKind(SyntaxKind.SimpleAssignmentExpression) && !IsNull(set.Right))
                        (list, handed, adds) = (set.Left, set.Right, true);
                    if (list == null)
                        continue;
                    var strippedList = Strip(list);
                    var listName = (strippedList as SimpleNameSyntax ?? (strippedList as MemberAccessExpressionSyntax)?.Name)?.Identifier.ValueText;
                    if (listName != null && !declaredNames.Contains(listName))
                        continue;
                    if (!(m.GetSymbolInfo(strippedList).Symbol is ISymbol e) || !declared.Contains(e.OriginalDefinition))
                        continue;
                    if (!SimulationSubscribes(node, m, reached))
                        continue;
                    // A lambda handed to it is no code of the method it is written in: it runs when the event is raised
                    // (and one `-=` hands is taken off nothing, and runs never)
                    if (Strip(handed) is AnonymousFunctionExpressionSyntax apart)
                        lambdasApart.Add(apart);
                    if (!adds || !(SubscribedMethod(handed, m) is IMethodSymbol target) || !IsCaseMethod(target))
                        continue;
                    var h = HeardFor(e.OriginalDefinition, node);
                    if (!h.Cases.Any(c => Same(c, target)))
                        h.Cases.Add(target);
                    if (target.MethodKind == MethodKind.AnonymousFunction)
                        LambdaHeard(target, (AnonymousFunctionExpressionSyntax)Strip(handed), h, m);
                    // `Died += Again;` in the publisher's own code is for the publisher; anything else may be another's
                    var right = Strip(handed);
                    if (Strip(list) is MemberAccessExpressionSyntax on && !(Strip(on.Expression) is ThisExpressionSyntax)
                        || right is MemberAccessExpressionSyntax named && !(Strip(named.Expression) is ThisExpressionSyntax))
                        h.ForOthers.Add(target);
                }
            }
        }

        // `x.Died += M` and `x.onDeath.AddListener(M)`: the event as the code names it, and what it is handed. Nulls
        // for any other node.
        static (ExpressionSyntax List, ExpressionSyntax Handed) AddedAt(SyntaxNode node, CachedModel m)
        {
            if (node is AssignmentExpressionSyntax a && a.IsKind(SyntaxKind.AddAssignmentExpression))
                return (a.Left, a.Right);
            if (node is InvocationExpressionSyntax call && UnityListened(call, m) == "AddListener")
                return (((MemberAccessExpressionSyntax)call.Expression).Expression, call.ArgumentList.Arguments[0].Expression);
            return (null, null);
        }

        // `x.Died -= M` and `x.onDeath.RemoveListener(M)`
        static (ExpressionSyntax List, ExpressionSyntax Handed) RemovedAt(SyntaxNode node, CachedModel m)
        {
            if (node is AssignmentExpressionSyntax a && a.IsKind(SyntaxKind.SubtractAssignmentExpression))
                return (a.Left, a.Right);
            if (node is InvocationExpressionSyntax call && UnityListened(call, m) == "RemoveListener")
                return (((MemberAccessExpressionSyntax)call.Expression).Expression, call.ArgumentList.Arguments[0].Expression);
            return (null, null);
        }

        // A UnityEvent's `AddListener`, `RemoveListener` or `RemoveAllListeners` called: its name. Null for any other call.
        static string UnityListened(InvocationExpressionSyntax call, CachedModel m)
        {
            if (!(call.Expression is MemberAccessExpressionSyntax access))
                return null;
            string name = access.Name.Identifier.ValueText;
            if (name == "AddListener" || name == "RemoveListener")
            {
                if (call.ArgumentList.Arguments.Count != 1)
                    return null;
            }
            else if (name == "RemoveAllListeners")
            {
                if (call.ArgumentList.Arguments.Count != 0)
                    return null;
            }
            else
            {
                return null;
            }
            if (!(m.GetSymbolInfo(call).Symbol is IMethodSymbol method)
                || !(method.ContainingType is INamedTypeSymbol owner) || !InUnity(owner) || !owner.Name.StartsWith("UnityEvent", StringComparison.Ordinal))
                return null;
            return name;
        }

        static bool IsUnityEvent(ITypeSymbol type) => type is INamedTypeSymbol named && named.Name == "UnityEvent" && InUnity(named);

        // The method a raise of `h` would call each method subscribed like: the delegate's, or the UnityEvent's `Invoke`
        static IMethodSymbol InvokeOf(Subscribers h)
        {
            var type = (h.Event as IEventSymbol)?.Type ?? TypeHeld(h.Event);
            if (h.Unity)
                return (type as INamedTypeSymbol)?.GetMembers("Invoke").OfType<IMethodSymbol>().FirstOrDefault(i => i.Parameters.Length == ((INamedTypeSymbol)type).TypeArguments.Length);
            return (type as INamedTypeSymbol)?.DelegateInvokeMethod;
        }

        // How the code subscribes a method to it, for a message: `Died += OnDied;`, `onDeath.AddListener(OnDied);`
        static string SubscribeSaid(Subscribers h, string method) =>
            h.Unity ? $"{h.Event.Name}.AddListener({method});" : $"{h.Event.Name} += {method};";

        // A UnityEvent's method the lowering has no list for, in the simulation's code, in PCS0108's words with where to
        // write the line; null for any other call. A simulated class's own UnityEvent handed what no raise can call
        // (`onBoom.AddListener(wobble.Shake)`, a plain MonoBehaviour's method): plain C#'s listener. A UnityEvent of one
        // of Unity's own objects (`button.onClick.AddListener(() => Buy(3))`): Unity raises it on one machine.
        string UnityEventOfUnity(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!IsUnityEvent(method.ContainingType) || !(call.Expression is MemberAccessExpressionSyntax on))
                return null;
            string line = OneLine(call.ToString(), 60);
            if (model.GetSymbolInfo(Strip(on.Expression)).Symbol is IFieldSymbol own && IsIdentity(own.ContainingType))
            {
                string handed = call.ArgumentList.Arguments.Count == 1 ? OneLine(call.ArgumentList.Arguments[0].ToString(), 40) : null;
                // Taking off what simulated code never adds would do nothing: refused, with where listeners come off
                if (method.Name == "RemoveAllListeners")
                    return $"Simulated code adds no listener to `{own.Name}`, so `{line}` has nothing to take off: the listeners plain C# and the Inspector add aren't the simulation's. Take those off in plain C#, where they were added, such as an unmarked `void OnDisable()`, or delete this line.";
                if (method.Name == "RemoveListener")
                    return SubscribedMethod(call.ArgumentList.Arguments[0].Expression, model) is IMethodSymbol taken && IsCaseMethod(taken)
                        ? $"Simulated code never adds `{taken.Name}` to `{own.Name}`, so `{line}` has nothing to take off. Take listeners off in plain C#, where they were added, such as an unmarked `void OnDisable()`, or add it in simulated code first (`{own.Name}.AddListener({taken.Name});`)."
                        : $"`{handed}` isn't a method of a simulated class, so simulated code never adds it to `{own.Name}` and can't take it off. Take it off in plain C#, where it was added, such as an unmarked `void OnDisable()`.";
                return (handed == null ? "This listener" : $"`{handed}`") + $" isn't a method of a simulated class, so simulated code can't add it to `{own.Name}`. Add it in plain C#, such as an unmarked `void OnEnable()`.";
            }
            return $"`{Strip(on.Expression)}` is an event of a Unity object, which simulated code can't use. Write `{line};` in plain C#, such as an unmarked `void OnEnable()`, and call a [Command] from the listener.";
        }

        // The lambda a message shows: `() => ...`, `x => ...`, `(x, y) => ...`, by how many values the event hands on
        static string LambdaShape(Subscribers h)
        {
            int count = InvokeOf(h)?.Parameters.Length ?? 0;
            string[] names = { "x", "y", "z", "w" };
            return count switch
            {
                0 => "() => ...",
                1 => "x => ...",
                _ => "(" + string.Join(", ", Enumerable.Range(0, count).Select(i => i < names.Length ? names[i] : "v" + i)) + ") => ...",
            };
        }

        Subscribers HeardFor(ISymbol e, SyntaxNode at)
        {
            if (heard.TryGetValue(e, out var h))
                return h;
            h = new Subscribers { Event = e, Unity = e is IFieldSymbol f && IsUnityEvent(f.Type), Owner = e.ContainingType, At = at, Name = e.ContainingType.Name + "_" + e.Name + "_raise" };
            heard[e] = h;
            heardOrder.Add(h);
            return h;
        }

        // A `+=` in a method the simulation reaches, and no view's nor a local handler's: those are this machine's, and
        // what they subscribe is plain C#'s
        bool SimulationSubscribes(SyntaxNode at, CachedModel m, HashSet<ISymbol> reached)
        {
            var syntax = at.Ancestors().OfType<MethodDeclarationSyntax>().FirstOrDefault();
            return syntax != null && MethodSubscribes(syntax, m, reached);
        }

        bool MethodSubscribes(MethodDeclarationSyntax syntax, CachedModel m, HashSet<ISymbol> reached) =>
            MethodMay(syntax) && m.GetDeclaredSymbol(syntax) is IMethodSymbol method && reached.Contains(method.OriginalDefinition)
            && !Has(method, "View") && !(Has(method, "On") && Has(method, "Local"));

        // The method a `+=` hands on: `OnDied`, `this.OnDied`, `manager.OnDied`, or a lambda (`c => SetPhase(Phase.Defeat)`)
        static IMethodSymbol SubscribedMethod(ExpressionSyntax right, CachedModel m)
        {
            if (right == null)
                return null;
            right = Strip(right);
            if (right is AnonymousFunctionExpressionSyntax lambda)
                return m.GetSymbolInfo(lambda).Symbol as IMethodSymbol;
            if (!(right is IdentifierNameSyntax || right is MemberAccessExpressionSyntax))
                return null;
            var info = m.GetSymbolInfo(right);
            var method = info.Symbol as IMethodSymbol ?? (info.CandidateSymbols.Length == 1 ? info.CandidateSymbols[0] as IMethodSymbol : null);
            return method?.OriginalDefinition;
        }

        // A method of a simulated class's own, which a raise can call for the entity it runs for
        // (or a static method, which a raise calls for no object)
        bool IsCaseMethod(IMethodSymbol method) =>
            (method.MethodKind == MethodKind.Ordinary || method.MethodKind == MethodKind.AnonymousFunction && !method.IsAsync)
            && (IsStaticCase(method) || IsIdentity(method.ContainingType)) && method.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(method)
            && !Entries.Any(k => Has(method, k));

        // A case run for no object: a static method, or a lambda in one (`c => Count()` in a static class's method)
        static bool IsStaticCase(IMethodSymbol method) => method.IsStatic || LambdaOfStatic(method);

        static bool LambdaOfStatic(IMethodSymbol method)
        {
            if (method.MethodKind != MethodKind.AnonymousFunction)
                return false;
            ISymbol around = method.ContainingSymbol;
            while (around is IMethodSymbol inner && (inner.MethodKind == MethodKind.AnonymousFunction || inner.MethodKind == MethodKind.LocalFunction))
            {
                if (inner.IsStatic)
                    return true;
                around = inner.ContainingSymbol;
            }
            return around == null || around.IsStatic;
        }

        Subscribers HeardOf(ExpressionSyntax e, CachedModel m)
        {
            if (heard.Count == 0 || e == null)
                return null;
            return m.GetSymbolInfo(Strip(e)).Symbol is ISymbol symbol && (symbol is IEventSymbol || symbol is IFieldSymbol || symbol is IPropertySymbol) && heard.TryGetValue(symbol.OriginalDefinition, out var h) ? h : null;
        }

        bool IsSubscribed(ISymbol symbol) => heard.Count > 0 && (symbol is IEventSymbol || symbol is IFieldSymbol || symbol is IPropertySymbol) && heard.ContainsKey(symbol.OriginalDefinition);

        // An event the simulation's code subscribes to, where the code asks its list and not plain C#'s: tested against
        // null (`Died != null`), cleared (`Died = null`), or subscribed to (`who.Died += M`, in a helper the simulation
        // calls). Its raise is said where it is.
        bool KeptList(ExpressionSyntax e, ISymbol symbol)
        {
            if (!IsSubscribed(symbol))
                return false;
            var whole = e.Parent is MemberAccessExpressionSyntax access && access.Name == e ? access : e;
            return whole.Parent is BinaryExpressionSyntax test && (test.IsKind(SyntaxKind.EqualsExpression) || test.IsKind(SyntaxKind.NotEqualsExpression)) && (IsNull(test.Left) || IsNull(test.Right))
                || whole.Parent is AssignmentExpressionSyntax set && set.Left == whole && (set.IsKind(SyntaxKind.SimpleAssignmentExpression) && IsNull(set.Right)
                    || set.IsKind(SyntaxKind.AddAssignmentExpression) || set.IsKind(SyntaxKind.SubtractAssignmentExpression));
        }

        // The component's lists, one an event the simulation's code subscribes to
        List<string> HeardFields(INamedTypeSymbol type)
        {
            var lines = new List<string>();
            foreach (var h in heardOrder.Where(h => Same(h.Owner, type) && !h.Event.IsStatic))
            {
                ListDeclared(h);
                lines.Add(h.Inspector.Count > 0 ? $"// The listeners the Inspector wires to `{h.Event.Name}` (the bake writes them), then the methods the simulation's code subscribed to it, in the order it did"
                    : $"// The methods the simulation's code subscribed to `{h.Event.Name}`, in the order it did");
                lines.Add("List<" + StructOf(h) + "> " + h.Event.Name + ";");
            }
            CodeFields(type, lines); // ...and the fields that keep code (Events.Code)
            return lines;
        }

        // A `static event`'s list, in the singleton of its class's statics (Identity.Statics, `StaticsDeclarations`):
        // one for the match. False for any other member.
        bool HeardStatic(ISymbol member)
        {
            if (!(member is IEventSymbol e) || !e.IsStatic)
                return false;
            var h = heard.TryGetValue(e.OriginalDefinition, out var known) ? known : null;
            if (h != null)
                ListDeclared(h);
            else
                HeardDeclared();
            Line(1, $"// The methods the simulation's code subscribed to `{e.Name}`, in the order it did");
            Line(1, "List<" + (h == null ? HeardStruct : StructOf(h)) + "> " + e.Name + ";");
            return true;
        }

        // What a method uses of a `static event`'s class's statics, to subscribe or to raise
        void StaticHeard(Facts f, Subscribers h, Access use)
        {
            RecordOf(h.Owner).Kept.Add(h.Event);
            f.Statics[h.Owner] = f.Statics.TryGetValue(h.Owner, out var known) ? Max(known, use) : use;
        }

        // An event's list as the code names it: its object's component, or the statics' singleton of its class
        string ListOf(Subscribers h)
        {
            if (h.Event.IsStatic)
                return (code.StaticsNames.TryGetValue(h.Owner, out var kept) ? kept : Lowered(h.Owner.Name) + "Statics") + "." + h.Event.Name;
            var bound = code.Find(h.Owner) ?? (code.Self != null && Same(code.Self.Type, h.Owner) ? code.Self : null);
            return (bound?.Name ?? OwnerName(h.Owner)) + "." + h.Event.Name;
        }

        string StructOf(Subscribers h) => h.Struct ?? HeardStruct;

        void ListDeclared(Subscribers h)
        {
            if (h.Struct != null)
                HeardStructDeclared(h);
            else
                HeardDeclared();
        }

        void HeardDeclared() =>
            helpers["struct " + HeardStruct] = "// A method subscribed to a C# event by the simulation's code: the entity it runs for, and which method it is\n"
                + "struct " + HeardStruct + "\n{\n    Entity who;\n    int which;\n}\n";

        // ---- What a method's code does with them: the study ----

        // The raise of an event the simulation subscribes to: `Died?.Invoke(a)`, `Died.Invoke(a)`, `Died(a)`. Null where
        // the expression is none.
        (Subscribers Subscribers, ArgumentListSyntax Arguments) RaiseOf(SyntaxNode node, CachedModel m)
        {
            if (heard.Count == 0 && coded.Count == 0)
                return (null, null);
            ExpressionSyntax on;
            InvocationExpressionSyntax call;
            switch (node)
            {
                case ConditionalAccessExpressionSyntax maybe when maybe.WhenNotNull is InvocationExpressionSyntax invoked
                    && invoked.Expression is MemberBindingExpressionSyntax binding && binding.Name.Identifier.ValueText == "Invoke":
                    on = maybe.Expression;
                    call = invoked;
                    break;
                case InvocationExpressionSyntax invoked when invoked.Expression is MemberAccessExpressionSyntax access && access.Name.Identifier.ValueText == "Invoke":
                    on = access.Expression;
                    call = invoked;
                    break;
                case InvocationExpressionSyntax invoked when !(invoked.Parent is ConditionalAccessExpressionSyntax):
                    on = invoked.Expression;
                    call = invoked;
                    break;
                default:
                    return (null, null);
            }
            // By how it is spelled first: nearly every call of plain C# is of a method
            if (PlaceName(on) is string named && !RaisedNames().Contains(named))
                return (null, null);
            // ...or a call of code kept in a field (Events.Code)
            var h = HeardOf(on, m) ?? CodeOf(on, m);
            return h == null ? (null, null) : (h, call.ArgumentList);
        }

        // The names of the events and of the code kept that a raise can be of
        HashSet<string> raisedNames;
        int raisedKnown;
        HashSet<string> RaisedNames()
        {
            if (raisedNames == null || raisedKnown != heard.Count + coded.Count)
            {
                raisedNames = new HashSet<string>(heard.Keys.Concat(coded.Keys).Select(s => s.Name), StringComparer.Ordinal);
                raisedKnown = heard.Count + coded.Count;
            }
            return raisedNames;
        }

        // Right after a method's lines are sorted (Facts.Learn): what its subscriptions and its raises need of its entity,
        // and the arguments of a raise that is a shown line too, which the simulation's half reads now
        void HeardFacts(Facts f)
        {
            if (heard.Count == 0 && codeMade.Count == 0 && coded.Count == 0 || f.Code == null)
                return;
            // A method or a lambda made a value of code kept in a field: the entity it runs for is the code's own, where it
            // names it (Events.Code). (A lambda is no node of the code's own: CodeNodes leaves it out.)
            foreach (var made in codeMade)
            {
                var value = Strip((ExpressionSyntax)made.Key);
                if (made.Key.SyntaxTree != f.Code.SyntaxTree || !f.Code.Span.Contains(made.Key.Span) || made.Key == f.Code || InLambdaApart(f, made.Key.Parent) || IsStaticCase(made.Value.Target))
                    continue;
                if (value is IdentifierNameSyntax || value is AnonymousFunctionExpressionSyntax || value is MemberAccessExpressionSyntax own && Strip(own.Expression) is ThisExpressionSyntax)
                    f.Entity = true;
            }
            foreach (var node in CodeNodes(f))
            {
                // The list changed: `x.Died += M`, `-=`, `= null`; `x.onDeath.AddListener(M)`, `RemoveListener`, `RemoveAllListeners()`
                ExpressionSyntax changedList = null, handed = null;
                bool adds = false;
                if (node is AssignmentExpressionSyntax a && (a.IsKind(SyntaxKind.AddAssignmentExpression) || a.IsKind(SyntaxKind.SubtractAssignmentExpression)
                    || a.IsKind(SyntaxKind.SimpleAssignmentExpression)))
                {
                    changedList = a.Left;
                    handed = a.IsKind(SyntaxKind.SimpleAssignmentExpression) ? null : a.Right;
                    adds = a.IsKind(SyntaxKind.AddAssignmentExpression);
                }
                else if (node is InvocationExpressionSyntax listened && UnityListened(listened, f.Model) is string said)
                {
                    changedList = ((MemberAccessExpressionSyntax)listened.Expression).Expression;
                    handed = said == "RemoveAllListeners" ? null : listened.ArgumentList.Arguments[0].Expression;
                    adds = said == "AddListener";
                }
                if (changedList != null && HeardOf(changedList, f.Model) is Subscribers changed)
                {
                    ListUsed(f, changed, changedList, Access.Write, node);
                    // A subscription takes off the subscriptions of objects that are gone, which it asks the World
                    if (adds)
                        Raise(ref f.World, Access.Read);
                    // ...and who runs the method subscribed: the code's own entity, where it names it
                    if (handed != null && Strip(handed) is ExpressionSyntax right && SubscribedMethod(right, f.Model) is IMethodSymbol named && !IsStaticCase(named)
                        && (right is IdentifierNameSyntax || right is AnonymousFunctionExpressionSyntax || right is MemberAccessExpressionSyntax own && Strip(own.Expression) is ThisExpressionSyntax))
                        f.Entity = true;
                    continue;
                }
                // `Died != null`: the list is read (a UnityEvent's is always there)
                if (node is BinaryExpressionSyntax test && (test.IsKind(SyntaxKind.EqualsExpression) || test.IsKind(SyntaxKind.NotEqualsExpression))
                    && (IsNull(test.Right) ? test.Left : IsNull(test.Left) ? test.Right : null) is ExpressionSyntax tested && HeardOf(tested, f.Model) is Subscribers asked)
                {
                    if (!asked.Unity)
                        ListUsed(f, asked, tested, Access.Read, node);
                    continue;
                }
                var (h, arguments) = RaiseOf(node, f.Model);
                if (h == null)
                    continue;
                if (!raisesOf.TryGetValue(f.Method, out var list))
                    raisesOf[f.Method] = list = new List<(SyntaxNode, Subscribers)>();
                list.Add((node, h));
                // (a value of code kept in a field is read as any value is)
                if (!h.Single)
                    ListUsed(f, h, RaisedList(node), Access.Read, node);
                // A raise that is a shown line is the simulation's too: what it hands the methods subscribed is read
                var statement = node.Ancestors().OfType<StatementSyntax>().FirstOrDefault();
                if (statement != null && f.Out.ContainsKey(statement))
                    foreach (var argument in arguments.Arguments)
                        f.Handed.Add(argument.Expression);
                if (arguments.Arguments.Any(x => x.Expression.DescendantNodesAndSelf().OfType<ThisExpressionSyntax>().Any()) && !f.HasThis)
                    f.Entity = true;
            }
        }

        // What a method uses of the component that keeps an event's list, as the code names the event: its own (or a
        // class above its own), the statics' singleton, another component of its entity (`GetComponent<Health>()
        // .onDeath`), or another entity's through a reference, read or changed through the World
        void ListUsed(Facts f, Subscribers h, ExpressionSyntax list, Access use, SyntaxNode at)
        {
            if (h.Event.IsStatic)
            {
                StaticHeard(f, h, use);
                return;
            }
            var receiver = list == null ? null : Strip(list) is MemberAccessExpressionSyntax access ? access.Expression : null;
            if (OwnList(receiver, f, h))
            {
                if (f.Self != null)
                    Raise(ref OwnerBound(f, h.Owner, at).Use, use);
                return;
            }
            var held = HeldOf(receiver, f);
            if (held == null)
                return;
            if (held.Kind == Hold.Own)
            {
                // Another component of its own entity, which it is handed (and which the entity must have, as C#'s
                // GetComponent with no test would throw)
                var bound = held.Bound ?? (Strip(receiver) is InvocationExpressionSyntax got && ApiOf(f.Model.GetSymbolInfo(got).Symbol as IMethodSymbol) == Api.GetComponent
                    ? f.Bind(held.Type, true, receiver, f.Method) : null);
                if (bound != null)
                    Raise(ref bound.Use, use);
            }
            else if (held.Kind == Hold.Reference)
            {
                Reached(f, held, use);
            }
        }

        // Whether the code's own component keeps the list: the event named alone or through `this`, or through another
        // name of the code's own object where its class is the publisher's or one under it (`GetComponent<Health>()`
        // in a `Chaser` is the entity's Health, another component)
        bool OwnList(ExpressionSyntax receiver, Facts f, Subscribers h)
        {
            if (receiver == null || Strip(receiver) is ThisExpressionSyntax || Strip(receiver) is BaseExpressionSyntax)
                return true;
            return f?.Self != null && SelfEntity(receiver, f) && IsUnder(f.Self.Type, h.Owner);
        }

        // The event a raise names: `Died` in `Died?.Invoke(x)`, `onDeath` in `onDeath.Invoke()`
        static ExpressionSyntax RaisedList(SyntaxNode raise) => raise switch
        {
            ConditionalAccessExpressionSyntax maybe => maybe.Expression,
            InvocationExpressionSyntax call when call.Expression is MemberAccessExpressionSyntax access && access.Name.Identifier.ValueText == "Invoke" => access.Expression,
            InvocationExpressionSyntax call => call.Expression,
            _ => null,
        };

        // Every method a raise may call is learned with the method that raises, and is the simulation's where the raise is
        void LearnRaised(Facts f)
        {
            if (raisesOf.Count == 0 || !raisesOf.TryGetValue(f.Method, out var list))
                return;
            foreach (var h in list.Select(r => r.Subscribers).Distinct())
                foreach (var c in h.Cases)
                    Learn(c);
        }

        void MarkRaised(Facts f, bool match, bool local)
        {
            if (raisesOf.Count == 0 || !raisesOf.TryGetValue(f.Method, out var list))
                return;
            foreach (var h in list.Select(r => r.Subscribers).Distinct())
                foreach (var c in h.Cases)
                    if (facts.TryGetValue(c, out var callee))
                        Mark(callee, match, local);
        }

        // What a raise reaches: what each method it may call reads and changes, of the entity that method runs for,
        // through the World, as a call through a reference does (Identity.Inherit, `ReachTargets`)
        bool ReachRaised(Facts f)
        {
            if (raisesOf.Count == 0 || !raisesOf.TryGetValue(f.Method, out var list))
                return false;
            // Whether the entity subscribed is still there is asked of the World
            bool changed = Raise(ref f.World, Access.Read);
            foreach (var h in list.Select(r => r.Subscribers).Distinct())
            {
                foreach (var c in h.Cases)
                {
                    if (!facts.TryGetValue(c, out var callee))
                        continue;
                    if (callee.Time && callee.TimeParameter == null && !f.Time)
                        f.Time = changed = true;
                    if (callee.WorldParameter == null)
                        changed |= Raise(ref f.World, callee.World);
                    changed |= ReachLineage(f, new Held { Kind = Hold.Reference, Type = c.ContainingType }, callee);
                    if (callee.Self != null && callee.Self.Use != Access.None || callee.Entity)
                        changed |= Raise(ref f.World, Access.Read);
                    foreach (var kept in callee.Statics)
                    {
                        f.Statics.TryGetValue(kept.Key, out var mine);
                        if (kept.Value > mine || !f.Statics.ContainsKey(kept.Key))
                        {
                            f.Statics[kept.Key] = Max(mine, kept.Value);
                            changed = true;
                        }
                    }
                    // A simulated object a call of code kept in a field hands a method that reads or changes its fields:
                    // reached through the World (Events.Code, `CodeHanded`)
                    if (h.Single)
                        foreach (var p in c.Parameters)
                            if (IsIdentity(p.Type) && !IsReferenceParameter(p) && callee.Aliases.TryGetValue(p, out var bound) && bound.Use != Access.None)
                                changed |= Reached(f, new Held { Kind = Hold.Reference, Type = (INamedTypeSymbol)p.Type }, bound.Use);
                }
            }
            return changed;
        }

        // The methods a raise in `f` may call: for the schedule's hints (Identity.Threads, `Reaches`)
        IEnumerable<IMethodSymbol> RaisedFrom(Facts f) =>
            raisesOf.Count > 0 && raisesOf.TryGetValue(f.Method, out var list) ? list.SelectMany(r => r.Subscribers.Cases).Distinct<IMethodSymbol>(SymbolEqualityComparer.Default) : Enumerable.Empty<IMethodSymbol>();

        // ---- What is written ----

        enum Change { Add, Remove, RemoveAll, Clear }

        // `x.Died += M`, `x.Died -= M`, `Died = null`: the publisher's list changed. Null where the assignment is no
        // subscription the simulation keeps.
        string Subscribed(AssignmentExpressionSyntax a)
        {
            // A callback of an action's that is none of the match's (ReadAs.Actions made the others the reads they are)
            if (code != null && !localCode && !OnThisMachine && IsCallback(a, model) && CallbackRefused(a, model) is string callback)
                return RefuseAt(a, "PCS0510", $"`{Brief(a.Left)}` can't be subscribed to like this. {callback}");
            if (code == null || heard.Count == 0 || !(HeardOf(a.Left, model) is Subscribers h))
                return null;
            if (a.IsKind(SyntaxKind.SimpleAssignmentExpression))
            {
                // `onDeath = new UnityEvent();` takes every listener off too
                if (IsNull(a.Right) || h.Unity && Strip(a.Right) is BaseObjectCreationExpressionSyntax made && IsUnityEvent(model.GetTypeInfo(made).Type)
                    && (made.ArgumentList == null || made.ArgumentList.Arguments.Count == 0) && made.Initializer == null)
                    return Subscription(a, h, a.Left, null, Change.Clear);
                if (localCode)
                    return Subscription(a, h, a.Left, null, Change.Clear);
                return RefuseAt(a, "PCS0580", $"`{h.Event.Name}` can't be set to {(h.Unity ? "another UnityEvent" : "a delegate")} in simulated code. Subscribe with `{SubscribeSaid(h, "Method")}`, or clear it with `{h.Event.Name} = {(h.Unity ? "new UnityEvent()" : "null")};`.");
            }
            return Subscription(a, h, a.Left, a.Right, a.IsKind(SyntaxKind.AddAssignmentExpression) ? Change.Add : Change.Remove);
        }

        // `x.onDeath.AddListener(M)`, `RemoveListener(M)`, `RemoveAllListeners()` of a UnityEvent the simulation's code
        // subscribes to. Null for any other call (its `Invoke` is a raise: RaiseStatement).
        string Listened(InvocationExpressionSyntax call)
        {
            if (code == null || heard.Count == 0 || !(UnityListened(call, model) is string said))
                return null;
            var list = ((MemberAccessExpressionSyntax)call.Expression).Expression;
            if (!(HeardOf(list, model) is Subscribers h))
                return null;
            return said switch
            {
                "AddListener" => Subscription(call, h, list, call.ArgumentList.Arguments[0].Expression, Change.Add),
                "RemoveListener" => Subscription(call, h, list, call.ArgumentList.Arguments[0].Expression, Change.Remove),
                _ => Subscription(call, h, list, null, Change.RemoveAll),
            };
        }

        string Subscription(SyntaxNode at, Subscribers h, ExpressionSyntax named, ExpressionSyntax handed, Change change)
        {
            if (localCode) // A [View] method's, a [Local] handler's: this machine's code, and the list is the match's
                return RefuseAt(at, "PCS0580", $"A [View] method can't subscribe to `{h.Event.Name}`, because it has simulated listeners. Subscribe in a [Simulate], [On<T>] or [Command] method.");
            if (!(ListAt(h, named, true, at) is string list))
                return "default";
            // `RemoveAllListeners()` takes off what code added: the Inspector's listeners stay, as Unity's do
            // (Events.Inspector); `= new UnityEvent()` takes theirs off too
            if (change == Change.RemoveAll && h.Inspector.Count > 0)
                return InspectorKept(h, list);
            if (change == Change.Clear || change == Change.RemoveAll)
                return list + ".Clear()";
            var target = SubscribedMethod(handed, model);
            if (target == null || !IsCaseMethod(target))
                return RefuseAt(handed, "PCS0580", $"`{handed}` can't be subscribed to `{h.Event.Name}` in simulated code. Use a method of a simulated class (`{SubscribeSaid(h, "OnDied")}`) or a lambda written here (`{SubscribeSaid(h, LambdaShape(h))}`).");
            int which = CodeCase(h, target);
            if (which == 0)
            {
                // A method no subscription hands on would be taken off nothing: refused, as a line that does nothing
                if (change == Change.Remove)
                    return RefuseAt(at, "PCS0580", $"Simulated code never subscribes `{target.Name}` to `{h.Event.Name}`, so `{OneLine(at.ToString(), 60)}` has nothing to take off. Take it off where it was added (in plain C#, such as an unmarked `void OnDisable()`), or subscribe it in simulated code first (`{SubscribeSaid(h, target.Name)}`).");
                return RefuseAt(at, "PCS0580", $"`{target.Name}` is subscribed to `{h.Event.Name}` on a line the simulation doesn't run. Subscribe in a [Simulate], [On<T>] or [Command] method.");
            }
            string who = SubscriberEntity(handed);
            if (change == Change.Add)
            {
                SettleRaise(h);
                if (h.Refused != null) // Said at each subscription, where it is written; its raises then say nothing more
                    return RefuseAt(at, "PCS0581", h.Refused);
                if (h.CaseRefused.TryGetValue(target, out var refused))
                    return RefuseAt(handed, heardLambdas.TryGetValue(target, out var lambda) && lambda.Refused != null ? "PCS0580" : CantEnd(h, target) != null ? "PCS0582" : "PCS0581", refused);
                if (!h.SubscribeWanted)
                {
                    h.SubscribeWanted = true;
                    subscribeQueue.Enqueue(h);
                }
                if (h.Struct != null)
                    return Prefixed(h, "_subscribe") + "(" + list + ", " + TheWorld(at) + ", " + KeptSubscription(h, target, who, which) + ")";
                return Prefixed(h, "_subscribe") + "(" + list + ", " + TheWorld(at) + ", " + who + ", " + which.ToString(CultureInfo.InvariantCulture) + ")";
            }
            // C#'s `-=` takes off the last match; Unity's RemoveListener every one
            string remove = h.Unity ? "PurrUnlisten" : "PurrUnsubscribe";
            if (h.Struct != null)
                remove += "_" + h.Owner.Name + "_" + h.Event.Name;
            HeardRemovesDeclared(remove, StructOf(h), h.Unity);
            return remove + "(" + list + ", " + who + ", " + which.ToString(CultureInfo.InvariantCulture) + ")";
        }

        // An event's list as the code names it, to change (`change`) or to raise: the code's own component's, the
        // statics' singleton's, another component of its entity, or another entity's, in the Edit the statement is in
        // (changed) or through the World (read). Null where it can't be, said.
        string ListAt(Subscribers h, ExpressionSyntax named, bool change, SyntaxNode at)
        {
            var receiver = named == null ? null : Strip(named) is MemberAccessExpressionSyntax access ? access.Expression : null;
            if (h.Event.IsStatic || OwnList(receiver, code, h))
                return ListOf(h);
            var held = HeldOf(receiver, code);
            string did = change ? "subscribed to" : "raised";
            if (held == null || held.Kind != Hold.Reference && held.Kind != Hold.Own)
            {
                RefuseAt(at, "PCS0580", $"`{receiver}` can't be used to {(change ? "subscribe to" : "raise")} `{h.Event.Name}`, because it's {(held == null ? "not simulated" : "a read-only loop row")}. Use a field (`public {h.Owner.Name} {Lowered(h.Owner.Name)};`) or `GetComponent<{h.Owner.Name}>()`.");
                return null;
            }
            if (held.Kind == Hold.Own)
                return ComponentText(held, receiver) + "." + h.Event.Name;
            if (held.Previous && change)
            {
                RefuseAt(at, "PCS0580", $"`{receiver}` is the object as the tick started, which can't change. Subscribe on the current object.");
                return null;
            }
            if (!change)
                return ReferenceComponent(held, at) + "." + h.Event.Name;
            // In the Edit the statement is written in (Identity.References): the component's name there
            if (!(EditingOf(held) is Editing edit))
            {
                RefuseAt(at, "PCS0580", $"Put `{at};` on its own line.");
                return null;
            }
            return edit.Name + "." + h.Event.Name;
        }

        // The entity the method subscribed runs for: the code's own, or the reference it is named through
        string SubscriberEntity(ExpressionSyntax right)
        {
            right = Strip(right);
            if (SubscribedMethod(right, model) is IMethodSymbol method && IsStaticCase(method))
                return "default";
            if (right is MemberAccessExpressionSyntax access && !(Strip(access.Expression) is ThisExpressionSyntax))
                return EntityText(access.Expression);
            return OwnEntity(right);
        }

        // `PurrUnsubscribe`: C#'s `-=` of a method subscribed to an event, the last subscription of that method for that
        // entity goes. `PurrUnlisten`: Unity's RemoveListener, every one goes. One of each a list's struct.
        void HeardRemovesDeclared(string name, string type, bool every)
        {
            if (helpers.ContainsKey(name))
                return;
            helpers[name] = every
                ? "// Unity's RemoveListener of a method listening to a UnityEvent: every subscription of that method for that entity goes\n"
                    + "void " + name + "(mut List<" + type + "> heard, Entity who, int which)\n{\n"
                    + "    for (mut int i = heard.count - 1; i >= 0; i--)\n    {\n"
                    + "        if (heard[i].who == who && heard[i].which == which)\n            heard.RemoveAt(i);\n    }\n}\n"
                : "// C#'s `-=` of a method subscribed to an event: the last subscription of that method for that entity goes\n"
                    + "void " + name + "(mut List<" + type + "> heard, Entity who, int which)\n{\n"
                    + "    for (mut int i = heard.count - 1; i >= 0; i--)\n    {\n"
                    + "        if (heard[i].who == who && heard[i].which == which)\n        {\n"
                    + "            heard.RemoveAt(i);\n            return;\n        }\n    }\n}\n";
        }

        // `Died != null`, `Died == null` in the publisher's code: whether anything is subscribed
        string HeardTested(BinaryExpressionSyntax b)
        {
            if (code == null || heard.Count == 0 || !(b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression)))
                return null;
            var tested = IsNull(b.Right) ? b.Left : IsNull(b.Left) ? b.Right : null;
            if (tested == null || !(HeardOf(tested, model) is Subscribers h))
                return null;
            // A UnityEvent is an object Unity makes for the field, there whatever listens
            if (h.Unity)
                return b.IsKind(SyntaxKind.NotEqualsExpression) ? "true" : "false";
            return ListAt(h, tested, false, b) is string list ? list + ".count" + (b.IsKind(SyntaxKind.NotEqualsExpression) ? " > 0" : " == 0") : "default";
        }

        // A method subscribed that a raise can't call: refused at its `+=`, and not said again as plain C# (Identity, `Plain`)
        bool HeardRefused(IMethodSymbol method) =>
            heardOrder.Concat(codeOrder).Any(h => h.CaseRefused.ContainsKey(method.OriginalDefinition) || h.Refused != null && h.Cases.Any(c => Same(c, method)));

        // A raise in plain C# (a method nothing the simulation runs reaches) of an event the simulation's code subscribes
        // to calls plain C#'s listeners alone, on this machine: the methods the simulation subscribed are the match's,
        // and only a raise in the simulation calls them. Said at the raise, with how to make it the simulation's
        // (Identity, `Plain`); a method of its own that does, as a command, is what the port makes (Porter.Steps.cs)
        void PlainRaises(SyntaxNode body, CachedModel m, IMethodSymbol method, string name)
        {
            // A method the study reached that isn't lowered is one a refusal took out (a case that can't end, and what
            // it calls), said where it is refused
            if (heard.Count == 0 || facts.ContainsKey(method.OriginalDefinition))
                return;
            bool own = !method.IsStatic && method.MethodKind == MethodKind.Ordinary && IsIdentity(method.ContainingType);
            bool message = own && IsHostMessage(method);
            bool moved = MovedToPlain(method); // A class's [View] or [On<T>, Local], this machine's own (Identity.Views)
            foreach (var node in body.DescendantNodes())
            {
                if (!(RaiseOf(node, m).Subscribers is Subscribers h))
                    continue;
                var called = h.Cases.Where(c => !h.CaseRefused.ContainsKey(c)).ToList();
                string cases = string.Join(", ", called.Take(3).Select(c => $"`{CaseName(c)}`")) + (called.Count > 3 ? $" and {called.Count - 3} more" : "");
                string ask = moved
                    ? "Raise it in a [Simulate], [On<T>] or [Command] method"
                    : own && !message
                    ? $"Call `{name}` from a [Simulate] method, or make it a command: `[Command] void {name}(..., [Sender] PlayerID sender = default)`"
                    : $"Raise `{h.Event.Name}` in a [Command] method of `{h.Owner.Name}` and call that here";
                string raised = own && !message && !moved ? $"`{h.Event.Name}` is raised only on this machine, as nothing the simulation runs calls `{name}`" : $"`{name}` raises `{h.Event.Name}` only on this machine";
                Report(node, "PCS0506", $"{raised}, so its simulated listeners aren't called{(cases.Length > 0 ? $" ({cases})" : "")}. "
                    + (message ? InsteadOfMessage(name, null, method) ?? ask : ask) + ".");
            }
        }

        // A method subscribed whose event is raised in plain C#: that raise is said (PlainRaises), and the method, which
        // only a raise in the simulation calls, is not said again as plain C# (Identity, `Plain`). Where nothing raises
        // its event, what it does is said as of any method nothing the simulation runs reaches
        HashSet<Subscribers> raisedPlain;
        bool HeardRaisedPlain(IMethodSymbol method)
        {
            if (heard.Count == 0 || !heardOrder.Any(h => h.Cases.Any(c => Same(c, method))))
                return false;
            if (raisedPlain == null)
            {
                raisedPlain = new HashSet<Subscribers>();
                foreach (var tree in GameTrees())
                {
                    var m = ModelOf(tree);
                    foreach (var node in tree.AllOf<InvocationExpressionSyntax, ConditionalAccessExpressionSyntax>())
                        if (RaiseOf(node, m).Subscribers is Subscribers h && !raisedPlain.Contains(h) && node.FirstAncestorOrSelf<BaseMethodDeclarationSyntax>() is BaseMethodDeclarationSyntax body
                            && m.GetDeclaredSymbol(body) is IMethodSymbol raiser && !lowered.Contains(raiser) && (!Entries.Any(k => Has(raiser, k)) || MovedToPlain(raiser)))
                            raisedPlain.Add(h);
                }
            }
            return heardOrder.Any(h => raisedPlain.Contains(h) && h.Cases.Any(c => Same(c, method)));
        }

        // `x.Died -= c => ...` or `x.onDeath.RemoveListener(() => ...)`: a lambda taken off an event the simulation's code
        // subscribes to, which matches nothing (Events.Lambdas)
        bool RemovesNothing(ExpressionSyntax e)
        {
            e = Strip(e);
            var (list, handed) = RemovedAt(e, model);
            return list != null && Strip(handed) is AnonymousFunctionExpressionSyntax lambda && lambdasApart.Contains(lambda);
        }

        // The study's (Identity.Shown, `Writes`): the event a `-=` of a lambda names is not changed
        bool RemovedNothing(ExpressionSyntax target) =>
            target.Parent is AssignmentExpressionSyntax a && a.Left == target && a.IsKind(SyntaxKind.SubtractAssignmentExpression) && Strip(a.Right) is AnonymousFunctionExpressionSyntax lambda && lambdasApart.Contains(lambda);

        // A line that raises an event the simulation's code subscribes to: never kept true, since the methods
        // subscribed are called each time the line is passed (Identity.Shown)
        bool RaisesHeard(SyntaxNode line, CachedModel m) =>
            heard.Count > 0 && line.DescendantNodesAndSelf().Any(n => RaiseOf(n, m).Subscribers != null);

        bool IsRaise(SyntaxNode s) =>
            code != null && raisesOf.Count > 0 && raisesOf.ContainsKey(code.Method) && s is ExpressionStatementSyntax statement && RaiseOf(statement.Expression, model).Subscribers != null
            || ListSet(s).Set != null || UnityEventMade(s).Made != null;

        // `onDeath = new UnityEvent();` of a UnityEvent the simulation keeps the list of: the list emptied, the
        // Inspector's listeners too, beside the shown line that makes Unity's object a new one (which plain C#'s
        // listeners leave). Nulls for any other statement.
        (Subscribers Listed, AssignmentExpressionSyntax Made) UnityEventMade(SyntaxNode s)
        {
            if (code != null && heard.Count > 0 && !localCode && (s is ExpressionStatementSyntax setting ? setting.Expression : s as ExpressionSyntax) is AssignmentExpressionSyntax set
                && set.IsKind(SyntaxKind.SimpleAssignmentExpression) && HeardOf(set.Left, model) is Subscribers listed && listed.Unity
                && Strip(set.Right) is BaseObjectCreationExpressionSyntax made && IsUnityEvent(model.GetTypeInfo(made).Type)
                && (made.ArgumentList == null || made.ArgumentList.Arguments.Count == 0) && made.Initializer == null)
                return (listed, set);
            return (null, null);
        }

        // The event a message advises the method subscribed to send instead (`DiedHeard`, `OnRingHeard` for `onRing`)
        static string HeardEventName(Subscribers h) => char.ToUpperInvariant(h.Event.Name[0]) + h.Event.Name.Substring(1) + "Heard";

        // `onDone = Finish;` of a field of code `+=` adds to, or of an event in its class: the list made Finish alone, two
        // lines (Events.Code). Nulls for any other statement.
        (Subscribers Listed, AssignmentExpressionSyntax Set) ListSet(SyntaxNode s)
        {
            if (code != null && heard.Count > 0 && !localCode && (s is ExpressionStatementSyntax setting ? setting.Expression : s as ExpressionSyntax) is AssignmentExpressionSyntax set
                && set.IsKind(SyntaxKind.SimpleAssignmentExpression) && !IsNull(set.Right) && HeardOf(set.Left, model) is Subscribers listed && !listed.Unity
                && SubscribedMethod(set.Right, model) is IMethodSymbol alone && listed.Cases.Any(c => Same(c, alone)))
                return (listed, set);
            return (null, null);
        }

        // A statement that raises an event the simulation subscribes to: the raise's call, after its run's send where
        // it is a shown line too (Identity.Shown, `ShownStatement`). False for any other.
        bool RaiseStatement(SyntaxNode s, int depth)
        {
            // `Died -= c => ...;` takes off nothing, in C# too (a lambda is a delegate of its own): a line that does nothing,
            // refused with what takes a listener off
            if (code != null && lambdasApart.Count > 0 && (s is ExpressionStatementSyntax removal ? removal.Expression : s as ExpressionSyntax) is ExpressionSyntax removing && RemovesNothing(removing))
            {
                var (taken, _) = RemovedAt(Strip(removing), model);
                bool unity = !(Strip(removing) is AssignmentExpressionSyntax);
                string named = OneLine(taken.ToString(), 40);
                RefuseAt(removing, "PCS0580", $"`{OneLine(removing.ToString(), 60)}` takes nothing off: a lambda written here is a delegate of its own, which no subscription is (in C# too). Subscribe a method and take that off: `"
                    + (unity ? $"{named}.AddListener(OnHeard);` and `{named}.RemoveListener(OnHeard);`" : $"{named} += OnHeard;` and `{named} -= OnHeard;`") + ", or clear the list with "
                    + (unity ? $"`{named}.RemoveAllListeners();`." : $"`{named} = null;`."));
                return true;
            }
            // `onDone = Finish;` of a field of code `+=` adds to, or of an event in its class: the list is Finish alone
            if (ListSet(s) is (Subscribers listed, AssignmentExpressionSyntax set))
            {
                if (ListAt(listed, set.Left, true, set) is string cleared)
                {
                    string added = Subscription(set, listed, set.Left, set.Right, Change.Add);
                    Line(depth, cleared + ".Clear();");
                    Line(depth, added + ";");
                }
                return true;
            }
            // `onDeath = new UnityEvent();`: every listener goes, the Inspector's too
            if (UnityEventMade(s) is (Subscribers emptied, AssignmentExpressionSyntax made))
            {
                Line(depth, Subscription(made, emptied, made.Left, null, Change.Clear) + ";");
                return true;
            }
            if (code == null || raisesOf.Count == 0 || !raisesOf.TryGetValue(code.Method, out var list))
                return false;
            var expression = s is ExpressionStatementSyntax statement ? statement.Expression : s as ExpressionSyntax;
            if (expression == null)
                return false;
            var (h, arguments) = RaiseOf(expression, model);
            if (h == null)
                return false;
            if (localCode) // A [View] method's, a [Local] handler's: this machine's code
            {
                RefuseAt(expression, "PCS0581", h.Single
                    ? $"A [View] method can't call `{PlaceSaid(h)}`, because it holds a simulated method. Call it in a [Simulate], [On<T>] or [Command] method."
                    : $"A [View] method can't raise `{h.Event.Name}`, because it has simulated listeners. Raise it in a [Simulate], [On<T>] or [Command] method.");
                return true;
            }
            Line(depth, RaiseCall(expression, h, arguments) + ";");
            RaiseKeeps(expression, h);
            return true;
        }

        // What a shown line's hint adds where the line raises an event the simulation's code subscribes to: the methods
        // plain C# subscribed hear it as the line plays, and the simulation's are its own calls (Identity.Shown, `Hint`)
        string RaisedToo(Facts f, SyntaxNode line)
        {
            if (heard.Count == 0)
                return "";
            var raised = line.DescendantNodesAndSelf().Select(n => RaiseOf(n, f.Model).Subscribers).Where(h => h != null).Distinct().ToList();
            if (raised.Count == 0)
                return "";
            var methods = raised.SelectMany(h => h.Cases).Distinct<IMethodSymbol>(SymbolEqualityComparer.Default).Select(CaseName);
            return $" and calls the plain C# listeners of {Listed(raised.Select(h => h.Event.Name))} (the simulation calls {Listed(methods)} itself)";
        }

        // The schedule's cost of a raise, said by the event's name and the methods' (Identity.Threads): a method
        // subscribed that changes its object's fields does it through the World, in an Edit the raise can't put off,
        // and that keeps every method that raises it on one thread.
        void RaiseKeeps(SyntaxNode at, Subscribers h)
        {
            if (h.Refused != null || !h.Writes)
                return;
            var called = h.Cases.Where(c => !h.CaseRefused.ContainsKey(c)).ToList(); // A method refused at its `+=` isn't called
            // (a method subscribed in code and wired in the Inspector too is one case each, and named once)
            var changing = called.Where(c => !IsStaticCase(c) && Known(c) is Facts callee && EditsOwn(callee))
                .Select(CaseName).Distinct().ToList();
            bool moves = called.Any(c => !IsStaticCase(c) && Known(c) is Facts callee && callee.Transform == Access.Write);
            var through = called.Where(c => Known(c) is Facts callee && callee.World == Access.Write && callee.WorldParameter == null)
                .Select(CaseName).Where(n => !changing.Contains(n)).Distinct().ToList();
            if (changing.Count + through.Count == 0)
                return;
            string kept = code.Entry ? $"`{code.Method.Name}`" : $"every method that calls {CalledSaid(code.Method)}";
            string who = Listed(changing.Concat(through));
            if (h.Single)
            {
                ReportThread(at, "PCS0936", $"Calling `{PlaceSaid(h)}` here runs {who}, which change{(changing.Count + through.Count == 1 ? "s" : "")} other objects and keep{(changing.Count + through.Count == 1 ? "s" : "")} {kept} on one thread. If many objects call it in a tick, have the method send an event (`{EntityWord}.Send(new {char.ToUpperInvariant(h.Event.Name[0]) + h.Event.Name.Substring(1)}Called())`) and change the fields in its [On<T>] method.");
                return;
            }
            ReportThread(at, "PCS0936", $"Raising `{h.Owner.Name}.{h.Event.Name}` here runs {who}, which change{(changing.Count + through.Count == 1 ? "s" : "")} other objects and keep{(changing.Count + through.Count == 1 ? "s" : "")} {kept} on one thread. If many objects raise it in a tick, have the listener send an event (`{EntityWord}.Send(new {HeardEventName(h)}())`) and change the fields in its [On<T>] method.");
        }

        string RaiseCall(SyntaxNode at, Subscribers h, ArgumentListSyntax arguments)
        {
            SettleRaise(h);
            if (h.Refused != null) // Refused at each `+=` of it (`Subscribed`), all of which the simulation runs
                return "_ = 0";
            if (!h.Wanted)
            {
                h.Wanted = true;
                raiseQueue.Enqueue(h);
            }
            // A value of code that changes the object it is handed, handed the code's own: the call would change it in
            // an Edit beside the code's own component
            if (h.Single && at is ExpressionSyntax called && UnsetCode(called) != null)
                return "_ = 0";
            if (h.Single && CodeHandsOwn(at, h, arguments) is string own)
                return RefuseAt(at, "PCS0583", own);
            // The list as the raise began: C# raises to the methods subscribed then, whatever they change. (Code kept in
            // a field is its value, as any is read: Events.Code.)
            string raised = h.Single ? Expression(RaisedList(at)) : ListAt(h, RaisedList(at), false, at);
            if (raised == null)
                return "_ = 0";
            var passed = new List<string> { raised };
            if (h.Time)
                passed.Add(code.TimeName);
            passed.Add(code.WorldName);
            foreach (var owner in RaiseStatics(h))
                passed.Add(code.StaticsNames.TryGetValue(owner, out var name) ? name : "default");
            var invoke = InvokeOf(h);
            for (int i = 0; i < arguments.Arguments.Count; i++)
            {
                var value = arguments.Arguments[i].Expression;
                // A simulated object handed to code kept in a field is its entity, which each method reads or changes
                // in the call (CodeHanded)
                if (h.Single && i < invoke.Parameters.Length && IsIdentity(invoke.Parameters[i].Type))
                {
                    passed.Add(EntityText(value));
                    continue;
                }
                passed.Add(Expression(value));
                if (!h.Single && i < h.Reads.Length && h.Reads[i])
                    passed.Add(RaisedFields(value));
            }
            return Prefixed(h, h.Single ? "_call" : "_raise") + "(" + string.Join(", ", passed) + ")";
        }

        // An event's function, `Combatant_Died_raise`, as the code it is called from names it
        string Prefixed(Subscribers h, string what)
        {
            var of = SpaceOf(h.Owner);
            string name = (h.Stem ?? h.Owner.Name + "_" + h.Event.Name) + what;
            return of.Length == 0 || of == space ? name : of + "." + name;
        }

        // The fields of an object a raise hands on, for a method subscribed that reads them: the code's own component
        // as it is now, where the object is the code's own (`Died?.Invoke(this)`), and as the World has it otherwise
        string RaisedFields(ExpressionSyntax value)
        {
            var type = (INamedTypeSymbol)model.GetTypeInfo(value).Type;
            if (BoundOf(value, code) is Bound bound && bound.Name != null)
                return bound.Name;
            if (SelfEntity(Strip(value), code) && (code.Find(type) ?? code.Self) is Bound own && own.Name != null)
                return own.Name;
            return TheWorld(value) + ".Get<" + ComponentName(type) + ">(" + EntityText(value) + ")";
        }

        // What the cases are handed, and whether one can't be called by a raise
        void SettleRaise(Subscribers h)
        {
            if (h.Refused != null)
                return;
            h.Time = false;
            h.Writes = false;
            h.CaseRefused.Clear();
            var invoke = InvokeOf(h);
            if (invoke == null || !invoke.ReturnsVoid && !h.Single)
            {
                h.Refused = invoke == null ? $"`{h.Event.Name}` needs a delegate type, like `event Action<...>` or `UnityEvent<...>`."
                    : $"`{h.Event.Name}` can't return a value in simulated code. Use `event Action<...>` or `UnityEvent<...>`.";
                return;
            }
            h.Reads = new bool[invoke.Parameters.Length];
            for (int n = 0; n < h.Cases.Count; n++)
            {
                var c = h.Cases[n];
                var callee = Known(c);
                var refused = heardLambdas.TryGetValue(c, out var lambda) && lambda.Refused != null ? lambda.Refused
                    : callee == null ? $"`{CaseName(c)}` has no code the simulation can run." : CaseRefusal(h, c, callee, invoke);
                if (refused != null)
                {
                    h.CaseRefused[c] = refused;
                    continue;
                }
                // (an Inspector's listener is handed nothing of the event's but where it is `dynamic`: Events.Inspector)
                bool wiredValues = h.Inspector.TryGetValue(n + 1, out var listener) && listener.Mode != "dynamic";
                if (wiredValues && listener.Kept != null && IsIdentity(c.Parameters[0].Type) && !IsReferenceParameter(c.Parameters[0])
                    && callee.Aliases.TryGetValue(c.Parameters[0], out var kept) && kept.Use == Access.Write)
                    h.Writes = true;
                for (int i = 0; i < c.Parameters.Length && !wiredValues; i++)
                    if (IsIdentity(c.Parameters[i].Type) && !IsReferenceParameter(c.Parameters[i]) && callee.Aliases.TryGetValue(c.Parameters[i], out var reads) && reads.Use != Access.None)
                    {
                        h.Reads[i] = true;
                        // (code kept in a field hands the entity, and its call changes the object in an Edit: CodeHanded)
                        if (h.Single && reads.Use == Access.Write)
                            h.Writes = true;
                    }
                h.Time |= callee.Time && callee.TimeParameter == null;
                if (callee.Self != null && callee.Self.Use == Access.Write || callee.Components.Any(b => b.Use == Access.Write) || callee.Transform == Access.Write
                    || callee.World == Access.Write && callee.WorldParameter == null)
                    h.Writes = true;
            }
        }

        // Why a raise can't call a method subscribed to it, with what to write; null where it can. Said at each `+=` of it.
        string CaseRefusal(Subscribers h, IMethodSymbol c, Facts callee, IMethodSymbol invoke)
        {
            string said = heardLambdas.ContainsKey(c) ? $"The lambda `{CaseName(c)}`" : $"`{CaseName(c)}`";
            // A lambda that takes a value with it that can't be kept (Events.Lambdas)
            if (heardLambdas.TryGetValue(c, out var lambda) && lambda.Refused != null)
                return lambda.Refused;
            if (IsEnumerator(c.ReturnType) || IsWaiting(c) || StartsTasks(c))
                return $"{said} {(IsEnumerator(c.ReturnType) || IsWaiting(c) ? "is a coroutine" : "starts a coroutine")}, which `{h.Event.Name}` can't start. Use a method that sends an event (`{EntityWord}.Send(new {(h.Single ? char.ToUpperInvariant(h.Event.Name[0]) + h.Event.Name.Substring(1) + "Called" : HeardEventName(h))}())`), and start the coroutine in its [On<T>] method.";
            // Its own `transform` and its other components are its object's, handed by the raise as a call through a
            // reference hands them (Identity.Entities, Beyond; the dispatchers of Identity.Inherit): read as the World
            // has them, or changed in an Edit of that entity beside its class's. Its Rigidbody2D or Rigidbody is its
            // entity's body, handed as any component is (references-more, since dc5f6af2).
            if (callee.Queries.Count > 0 || callee.Devices || callee.Screen || callee.Physics != Access.None || callee.Physics2D != Access.None)
                return $"{said} {(callee.Queries.Count > 0 ? "loops over entities" : callee.Devices || callee.Screen ? "reads player input" : "queries physics")}, which it can't do when `{h.Event.Name}` calls it. Do that in a [Simulate] method of `{c.ContainingType.Name}`, and store what it needs in a field.";
            if (c.Parameters.Length != invoke.Parameters.Length && !OnlyInspector(h, c))
                return $"{said} takes {c.Parameters.Length} values, but `{h.Event.Name}` passes {invoke.Parameters.Length}.";
            if (h.Single && c.Parameters.Any(p => p.RefKind != RefKind.None))
                return $"{said} can't take `ref`, `in` or `out` parameters in simulated code. Return the value instead.";
            foreach (var p in c.Parameters)
                if (!h.Single && !OnlyInspector(h, c) && IsIdentity(p.Type) && !IsReferenceParameter(p) && callee.Aliases.TryGetValue(p, out var bound) && bound.Use == Access.Write)
                    return $"{said} can't change the fields of `{p.Name}`, which `{h.Event.Name}` passes as a copy. Change them in a method of `{p.Type.Name}`, like `{p.Name}.Hit(...)`.";
            if (CantEnd(h, c) is SyntaxNode again)
            {
                var line = again.GetLocation().GetLineSpan();
                return $"{said} {(h.Single ? "calls" : "raises")} `{h.Event.Name}` again every time ({System.IO.Path.GetFileName(line.Path)} line {line.StartLinePosition.Line + 1}), so it never ends. {(h.Single ? "Call" : "Raise")} it again only under a test, like `if (chain < 3)`.";
            }
            return null;
        }

        // A method subscribed that raises the same list again on every path, where it is the same list: a static event's,
        // or an event of the publisher's whose method only the publisher subscribes, for itself. The raise it reaches,
        // or null. What may end (a test, a raise of another object's) is C#'s to have, as deep as C#'s.
        SyntaxNode CantEnd(Subscribers h, IMethodSymbol c)
        {
            if (!h.Event.IsStatic && (h.ForOthers.Contains(c) || !IsUnder(c.ContainingType, h.Owner)))
                return null;
            return AlwaysRaises(c, h, new HashSet<IMethodSymbol>(SymbolEqualityComparer.Default));
        }

        SyntaxNode AlwaysRaises(IMethodSymbol method, Subscribers h, HashSet<IMethodSymbol> seen)
        {
            if (!seen.Add(method) || !(method.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<MethodDeclarationSyntax>().FirstOrDefault() is MethodDeclarationSyntax syntax))
                return null;
            var m = ModelOf(syntax.SyntaxTree);
            var statements = syntax.ExpressionBody != null ? new SyntaxNode[] { syntax.ExpressionBody.Expression }
                : syntax.Body?.Statements.Cast<SyntaxNode>().ToArray() ?? new SyntaxNode[0];
            foreach (var statement in statements)
            {
                if (statement is ReturnStatementSyntax || statement is ThrowStatementSyntax || statement is YieldStatementSyntax || statement is IfStatementSyntax
                    || statement is SwitchStatementSyntax || statement is TryStatementSyntax || statement is WhileStatementSyntax || statement is ForStatementSyntax || statement is ForEachStatementSyntax)
                    return null;
                var e = statement is ExpressionStatementSyntax expression ? expression.Expression : statement as ExpressionSyntax;
                if (e == null)
                    continue;
                if (RaiseOf(e, m).Subscribers == h)
                    return e;
                // ...or through a method of its own object's, or a static one, that it calls on every path
                if (Strip(e) is InvocationExpressionSyntax call && m.GetSymbolInfo(call).Symbol is IMethodSymbol callee
                    && (callee.IsStatic || ReceiverOf(call) == null || Strip(ReceiverOf(call)) is ThisExpressionSyntax)
                    && AlwaysRaises(callee.OriginalDefinition, h, seen) != null)
                    return e;
            }
            return null;
        }

        // The statics the cases use, which the raise is handed in this order
        List<INamedTypeSymbol> RaiseStatics(Subscribers h)
        {
            var owners = new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default);
            foreach (var c in h.Cases)
                if (facts.TryGetValue(c, out var callee))
                    owners.UnionWith(callee.Statics.Keys);
            return owners.OrderBy(Qualified, StringComparer.Ordinal).ToList();
        }

        // A method subscribed that the raise calls in an Edit of its entity: one that changes its class's fields, another
        // of its components, or its transform
        static bool EditsOwn(Facts callee) =>
            EditsSelf(callee) || callee.Components.Any(b => b.Parameter == null && b.Use == Access.Write) || callee.Transform == Access.Write;

        static bool EditsSelf(Facts callee) => callee.Self != null && callee.Self.Use == Access.Write;

        // Run's (LowerViews): the raise functions the code called, one at a time. False where none is waiting.
        bool WriteRaises()
        {
            if (raiseQueue.Count > 0)
            {
                var h = raiseQueue.Dequeue();
                if (h.Single)
                    WriteCall(h);
                else
                    WriteRaise(h);
                return true;
            }
            if (subscribeQueue.Count > 0)
            {
                WriteSubscribe(subscribeQueue.Dequeue());
                return true;
            }
            return false;
        }

        // `Combatant_Died_subscribe(mut List<PurrHeard> subscribed, World world, Entity who, int which)`: C#'s `+=`, the
        // method at the end of the list. The subscriptions of objects that are gone (or no longer have the method's
        // class) are taken off first: a raise calls none of them, and a list that only grew would be no bounded state
        void WriteSubscribe(Subscribers h)
        {
            var e = h.Event;
            var syntax = e.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).FirstOrDefault();
            if (syntax == null)
                return;
            model = ModelOf(syntax.SyntaxTree);
            var savedCode = code;
            code = null;
            From(syntax);
            Into(SpaceOf(h.Owner), h.Owner);
            string name = h.Owner.Name + "_" + e.Name + "_subscribe";
            names[space + "/" + name] = e;
            ListDeclared(h);
            if (output.Length > 0)
                output.Append('\n');
            Line(0, $"// `{(h.Unity ? e.Name + ".AddListener(...)" : e.Name + " += ...")}` in the simulation's code: the method at the end of `{h.Owner.Name}.{e.Name}`'s list, after the subscriptions of objects that are gone are taken off");
            // (where a lambda takes values with it, the subscription is made where it is, with them: Events.Lambdas)
            Line(0, "void " + name + "(mut List<" + StructOf(h) + "> subscribed, World world, " + (h.Struct != null ? h.Struct + " added" : "Entity who, int which") + ")");
            Line(0, "{");
            var byClass = h.Cases.Select((c, i) => (Case: c, Which: i + 1)).Where(x => !IsStaticCase(x.Case))
                .GroupBy(x => x.Case.ContainingType, SymbolEqualityComparer.Default).ToList();
            if (byClass.Count > 0)
            {
                Line(1, "for (mut int i = subscribed.count - 1; i >= 0; i--)");
                Line(1, "{");
                Line(2, "var heard = subscribed[i];");
                if (byClass.Count == 1 && byClass[0].Count() == h.Cases.Count)
                {
                    var type = (INamedTypeSymbol)byClass[0].Key;
                    Line(2, "if (!world.Has<" + ComponentName(type) + ">(Entity<" + ComponentName(type) + ">(heard.who))) subscribed.RemoveAt(i);");
                }
                else
                {
                    Line(2, "switch (heard.which)");
                    Line(2, "{");
                    foreach (var group in byClass)
                    {
                        var type = (INamedTypeSymbol)group.Key;
                        foreach (var x in group)
                            Line(3, "case " + x.Which.ToString(CultureInfo.InvariantCulture) + ":");
                        Line(4, "if (!world.Has<" + ComponentName(type) + ">(Entity<" + ComponentName(type) + ">(heard.who))) subscribed.RemoveAt(i);");
                        Line(4, "break;");
                    }
                    Line(2, "}");
                }
                Line(1, "}");
            }
            Line(1, h.Struct != null ? "subscribed.Add(added);" : "subscribed.Add(" + HeardStruct + " { who = who, which = which });");
            Line(0, "}");
            code = savedCode;
        }

        // `Combatant_Died_raise(List<PurrHeard> subscribed, mut World world, Entity<Combatant> obj, Combatant objRead)`:
        // each method subscribed, for the entity it was subscribed for, in the order of subscription, over the list as
        // the raise found it (a list handed to a function is the function's own copy)
        void WriteRaise(Subscribers h)
        {
            var e = h.Event;
            var syntax = e.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).FirstOrDefault();
            if (syntax == null)
                return;
            model = ModelOf(syntax.SyntaxTree);
            var savedCode = code;
            code = null;
            From(syntax);
            Into(SpaceOf(h.Owner), h.Owner);
            names[space + "/" + h.Name] = e;
            if (output.Length > 0)
                output.Append('\n');
            var invoke = InvokeOf(h);
            var taken = new HashSet<string>(StringComparer.Ordinal) { "heard", "subscribed", "world", "time" };
            var head = new List<string> { "List<" + StructOf(h) + "> subscribed" };
            var reads = new List<string>();
            var (staticsNames, values) = CaseHead(h, invoke, syntax, taken, head, reads);
            Line(0, h.Inspector.Count > 0 ? $"// `{h.Owner.Name}.{e.Name}` raised: each listener the Inspector wires to it, then each method subscribed to it by the simulation's code, in the order they were subscribed"
                : $"// `{h.Owner.Name}.{e.Name}` raised: each method subscribed to it by the simulation's code, in the order they were subscribed");
            Line(0, "void " + h.Name + "(" + string.Join(", ", head) + ")");
            Line(0, "{");
            Line(1, "foreach (var heard in subscribed)");
            Line(1, "{");
            // One method the raise edits its object's component of its class for, or a static one: every subscription
            // is it, and nothing is tested. Several, or one the raise asks for first (`if (world.Has<Ear>(heard.who))
            // ...`), are a switch: a last `if` of a loop is a guard purr's index looks at, and would be said in the
            // schedule of a loop no game wrote ("Loops that skip rows")
            bool switched = h.Cases.Count > 1 || h.Cases.Any(c => !IsStaticCase(c) && Known(c) is Facts only && !EditsSelf(only));
            if (switched)
            {
                Line(2, "switch (heard.which)");
                Line(2, "{");
            }
            for (int i = 0; i < h.Cases.Count; i++)
            {
                var c = h.Cases[i];
                if (Known(c) == null || h.CaseRefused.ContainsKey(c)) // Refused at its `+=`
                    continue;
                int depth = switched ? 4 : 2;
                if (switched)
                    Line(3, "case " + (i + 1).ToString(CultureInfo.InvariantCulture) + ":");
                WriteCase(h, c, i + 1, invoke, staticsNames, values, reads, taken, depth, null);
                if (switched)
                    Line(depth, "break;");
            }
            if (switched)
                Line(2, "}");
            Line(1, "}");
            Line(0, "}");
            code = savedCode;
        }

        static string Fresh(HashSet<string> taken, string wanted)
        {
            string name = wanted;
            for (int n = 2; taken.Contains(name) || IsLanguages(name); n++)
                name = wanted + n.ToString(CultureInfo.InvariantCulture);
            taken.Add(name);
            return name;
        }

        // What a raise's function (or a call's of code kept in a field: Events.Code) is handed after its list (its
        // value): the tick's time where a case reads it, the World, the statics the cases use, and the event's values;
        // for a raise, after an object's entity, its fields where a method subscribed reads them (`reads`: null for a
        // call, which hands the entity and reads or changes the object in the call, CodeHanded)
        (Dictionary<INamedTypeSymbol, string> Statics, List<string> Values) CaseHead(Subscribers h, IMethodSymbol invoke, SyntaxNode syntax, HashSet<string> taken, List<string> head, List<string> reads)
        {
            if (h.Time)
                head.Add("Time time");
            head.Add((h.Writes ? "mut " : "") + "World world");
            var staticsNames = new Dictionary<INamedTypeSymbol, string>(SymbolEqualityComparer.Default);
            foreach (var owner in RaiseStatics(h))
            {
                var write = h.Cases.Any(c => facts.TryGetValue(c, out var callee) && callee.Statics.TryGetValue(owner, out var use) && use == Access.Write);
                staticsNames[owner] = Fresh(taken, Lowered(owner.Name) + "Statics");
                head.Add((write ? "mut " : "") + StaticsType(owner) + " " + staticsNames[owner]);
            }
            var values = new List<string>();
            foreach (var p in invoke.Parameters)
            {
                string name = Fresh(taken, p.Name.Length > 0 && SyntaxFacts.IsValidIdentifier(p.Name) && !p.Name.StartsWith("arg", StringComparison.Ordinal) ? p.Name : "value" + values.Count.ToString(CultureInfo.InvariantCulture));
                bool identity = p.Type is INamedTypeSymbol named && IsIdentity(named);
                values.Add(name);
                head.Add((h.Single && CodeParameterChanged(h, p.Ordinal) ? "mut " : "") + (identity ? SelfOf((INamedTypeSymbol)p.Type) : TypeName(p.Type, syntax)) + " " + name);
                if (reads == null)
                    continue;
                // ...and its fields, where a method subscribed reads them
                bool read = identity && h.Reads[p.Ordinal];
                reads.Add(read ? Fresh(taken, name + "Read") : null);
                if (read)
                    head.Add(ComponentName(p.Type) + " " + reads[reads.Count - 1]);
            }
            return (staticsNames, values);
        }

        // A case of a raise or of a call: its method, for the entity it was subscribed (or set) for, in an Edit of that
        // entity where it changes it. `assign` goes before the call (`result = `, a call of a Func's).
        void WriteCase(Subscribers h, IMethodSymbol c, int which, IMethodSymbol invoke, Dictionary<INamedTypeSymbol, string> staticsNames, List<string> values, List<string> reads,
            HashSet<string> taken, int depth, string assign)
        {
            var callee = Known(c);
            var edits = new List<string>();
            var passed = new List<string>();
            var used = new HashSet<string>(taken, StringComparer.Ordinal);
            string handed(INamedTypeSymbol type, Access use, string entity)
            {
                string name = Lowered(PhysicsName(type));
                for (int n = 2; used.Contains(name) || IsLanguages(name); n++)
                    name = Lowered(PhysicsName(type)) + n.ToString(CultureInfo.InvariantCulture);
                used.Add(name);
                if (use == Access.Write)
                {
                    edits.Add("world.Edit<" + ComponentName(type) + ">(" + entity + ", " + name + ")");
                    return name;
                }
                return "world.Get<" + ComponentName(type) + ">(" + entity + ")";
            }
            string own(INamedTypeSymbol type) => "Entity<" + ComponentName(type) + ">(heard.who)";
            // Its Transform first, as a function is handed it (Identity.Entities, Beyond), of its entity said to be
            // of its class (a dispatcher's case's, Identity.Inherit)
            string typed = own(c.ContainingType);
            if (!IsStaticCase(c) && callee.Transform != Access.None)
                passed.Add(TransformHanded(callee.Transform, typed, edits, used));
            var self = callee.Self;
            if (self != null && self.Use != Access.None)
                passed.Add(handed(self.Type, self.Use, own(self.Type)));
            foreach (var component in callee.Components.Where(b => b.Parameter == null && b.Use != Access.None))
                passed.Add(handed(component.Type, component.Use, own(component.Type)));
            if (callee.Time && callee.TimeParameter == null)
                passed.Add("time");
            if (callee.World != Access.None && callee.WorldParameter == null)
                passed.Add("world");
            if (callee.Entity)
                passed.Add("heard.who");
            // What is above it, for a place in the world (Identity.Places): asked of the World for it
            if (callee.AboveHanded)
                passed.Add("world.ParentToWorld(heard.who)");
            foreach (var owner in callee.Statics.Keys.OrderBy(Qualified, StringComparer.Ordinal))
                passed.Add(staticsNames[owner]);
            // What a lambda took with it, kept in its subscription (Events.Lambdas)
            passed.AddRange(CapturesHanded(c, which));
            // An Inspector's listener: nothing, or the value its subscription keeps (Events.Inspector)
            if (InspectorHanded(h, c, which, handed) is List<string> wired)
                passed.AddRange(wired);
            else
                for (int k = 0; k < c.Parameters.Length; k++)
                    passed.Add(reads == null ? CodeHanded(c, c.Parameters[k], invoke.Parameters[k], values[k], handed) : HeardHanded(c, c.Parameters[k], invoke.Parameters[k], values[k], reads[k]));
            var of = SpaceOf(c);
            string call = (assign ?? "") + (of.Length == 0 || of == space ? CaseFunction(c) : of + "." + CaseFunction(c)) + "(" + string.Join(", ", passed) + ");";
            Reach(c);
            // An entity that is gone, or no longer has the class, isn't called: the Edit of its class's component
            // skips it. One whose method changes none of it is asked first, as C# would have had no object to call
            bool asked = !IsStaticCase(c) && !EditsSelf(callee);
            if (IsStaticCase(c) && edits.Count == 0)
            {
                Line(depth, call);
            }
            else if (edits.Count == 0)
            {
                Line(depth, "if (world.Has<" + ComponentName(c.ContainingType) + ">(heard.who)) " + call);
            }
            else
            {
                asked &= !IsStaticCase(c);
                int inner = asked ? depth + 1 : depth;
                if (asked)
                {
                    Line(depth, "if (world.Has<" + ComponentName(c.ContainingType) + ">(heard.who))");
                    Line(depth, "{");
                }
                Line(inner, string.Join(", ", edits));
                Line(inner, "{");
                Line(inner + 1, call);
                Line(inner, "}");
                if (asked)
                    Line(depth, "}");
            }
        }

        // What a raise hands a method subscribed for one of the event's values: as it is, or that object's component
        // (as the raise was handed it) where the event hands an object of a simulated class and the method reads that
        // object's fields
        string HeardHanded(IMethodSymbol target, IParameterSymbol theirs, IParameterSymbol raised, string value, string read)
        {
            if (!IsIdentity(theirs.Type))
                return value;
            if (IsReferenceParameter(theirs))
                return Same(theirs.Type, raised.Type) ? value : "Entity<" + ComponentName((INamedTypeSymbol)theirs.Type) + ">(" + value + ")";
            return read != null && Known(target) is Facts callee && callee.Aliases.TryGetValue(theirs, out var bound) && bound.Use != Access.None ? read : "default";
        }

    }
}
