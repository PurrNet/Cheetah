// A method with no mark is a helper, and which side it is on is worked out from what it does, itself or through the
// helpers it calls:
//
//   - neutral: neither side's (maths, a read of the match). Both may call it;
//   - the simulation's: it changes the match, or does what only the simulation can (a spawn, a send, a `View(...)`);
//   - the engine's: it uses the engine's objects or what differs on each machine. Reading the match is fine in it.
//
// An error is where the two meet, never in a helper that is one of them alone: in a helper that is both, at its line
// that uses the engine (called or not); where simulated code calls an engine's helper (PCS0548, as a line that uses
// the engine itself is: Identity.Apart); and where the engine's code (its messages, views, local handlers, scripts
// that aren't simulated) calls or names one that changes the match (PCS0506). A helper nothing calls is said nothing of.
//
// The kinds are asked twice. While the study sorts a method's lines (Identity.Shown) they are read off the code
// (`HelperOf`), and what the simulation does is taken widely: whatever a `View(...)` couldn't. Once all is lowered, what
// plain C# can't do is what its checks say (Identity.cs, `Plain`), kept back for a helper and said where the engine's
// code calls it (`PlainSides`): plain C# may move a Transform, and the simulation's helper that does is no error there.
//
// The porter lowers without any of it (`LowerForPort`): it moves the helper an error is in, and so reads them there.

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // The lowering as the porter reads it: each error in the method that has to change, whoever calls it
        public static LoweringResult LowerForPort(Compilation compilation, string root, bool inProject, string inputManager) =>
            Lower(compilation, root, inProject, inputManager, null, null, null, default, porting: true);

        bool porting;
        bool helpersKnown; // From the study on: before it, which fields are entities isn't settled (Identity.Objects)

        // How AsksUnity takes a call of a helper: as the engine's where the helper is (0), as nothing, while the helper
        // around it is read (`ownAsk`), and as before the study (`wideAsk`, PlainMethod)
        int ownAsk;
        bool wideAsk;
        int othersCount; // Whether another object's own (`enemy.animator`) counts, which a sorted line leaves to the lowering

        sealed class Helper
        {
            public IMethodSymbol Method;
            public MethodDeclarationSyntax Syntax;
            public CachedModel Model;
            public SyntaxNode Engine, Changes;              // The first place of its own that uses the engine, and that is the simulation's
            public bool Writes;                             // `Changes` is a change of the match, not only something the simulation alone does
            public readonly List<(SyntaxNode At, Helper To)> Names = new List<(SyntaxNode, Helper)>();
            public Helper EngineBy, ChangesBy;              // ...or the helper it names that does
            public SyntaxNode EngineAt, ChangesAt;          // ...and where it names it
            public bool Simulated => Changes != null || ChangesBy != null;
            public bool UsesEngine => Engine != null || EngineBy != null;
            public bool EnginesOnly => UsesEngine && !Simulated;
        }

        readonly Dictionary<IMethodSymbol, Helper> helperKinds = new Dictionary<IMethodSymbol, Helper>(SymbolEqualityComparer.Default);
        HashSet<string> declaredMethods;

        // Whether a method is a helper the simulation could call: a static method, or a simulated class's own, that no
        // mark and no engine runs
        bool IsHelper(IMethodSymbol method) =>
            method.MethodKind == MethodKind.Ordinary && method.DeclaringSyntaxReferences.Length > 0 && (method.IsStatic || IsIdentity(method.ContainingType))
            && !IsGenerated(method) && !InShownPart(method) && !MethodMarks.Any(k => Has(method, k)) && !Has(method, "Worker") && !IsCalledView(method)
            && !IsHostMessage(method) && !IsAuthoring(method);

        // The helper a method is, with its kind; null for one that is none, and before the study
        Helper HelperOf(IMethodSymbol method)
        {
            if (!helpersKnown || method == null)
                return null;
            method = (method.ReducedFrom ?? method).OriginalDefinition;
            if (helperKinds.TryGetValue(method, out var known))
                return known;
            if (!IsHelper(method))
                return helperKinds[method] = null;
            // Every helper it reaches that isn't known yet, then the two sides, each from where it is to who names it
            var found = new List<Helper>();
            var todo = new Stack<Helper>();
            Helper add(IMethodSymbol of)
            {
                of = (of.ReducedFrom ?? of).OriginalDefinition;
                if (helperKinds.TryGetValue(of, out var helper))
                    return helper;
                if (!IsHelper(of))
                    return helperKinds[of] = null;
                helper = new Helper { Method = of };
                helper.Syntax = of.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<MethodDeclarationSyntax>().FirstOrDefault(s => s.Body != null || s.ExpressionBody != null);
                helperKinds[of] = helper;
                found.Add(helper);
                todo.Push(helper);
                return helper;
            }
            var asked = add(method);
            while (todo.Count > 0)
            {
                cancel.ThrowIfCancellationRequested();
                var helper = todo.Pop();
                if (helper.Syntax != null)
                {
                    helper.Model = ModelOf(helper.Syntax);
                    ReadHelper(helper);
                    foreach (var (at, to) in HelperNames(helper.Syntax, helper.Model, helper.Method, listeners: false))
                        if (add(to) is Helper named && named != helper)
                            helper.Names.Add((at, named));
                }
                // A call of a virtual one runs any override
                if (Overridable(helper.Method))
                    foreach (var type in Overriders(helper.Method, helper.Method.ContainingType))
                        if (Declared(type, Slot(helper.Method)) is IMethodSymbol body && add(body) is Helper over && over != helper)
                            helper.Names.Add((null, over));
            }
            var callers = new Dictionary<Helper, List<(Helper From, SyntaxNode At)>>();
            foreach (var helper in found)
                foreach (var (at, to) in helper.Names)
                {
                    if (!callers.TryGetValue(to, out var list))
                        callers[to] = list = new List<(Helper, SyntaxNode)>();
                    list.Add((helper, at));
                }
            var before = callers.Keys.Where(to => !found.Contains(to)).ToList();
            var spread = new Queue<Helper>(found.Concat(before).Where(h => h.Simulated));
            while (spread.Count > 0)
            {
                var by = spread.Dequeue();
                if (callers.TryGetValue(by, out var from))
                    foreach (var (caller, at) in from)
                        if (!caller.Simulated)
                        {
                            caller.ChangesBy = by;
                            caller.ChangesAt = at;
                            spread.Enqueue(caller);
                        }
            }
            spread = new Queue<Helper>(found.Concat(before).Where(h => h.EnginesOnly));
            while (spread.Count > 0)
            {
                var by = spread.Dequeue();
                if (callers.TryGetValue(by, out var from))
                    foreach (var (caller, at) in from)
                        if (!caller.UsesEngine)
                        {
                            caller.EngineBy = by;
                            caller.EngineAt = at;
                            if (!caller.Simulated)
                                spread.Enqueue(caller);
                        }
            }
            return asked;
        }

        // The helper of the engine's a method is, or null
        Helper EngineHelper(IMethodSymbol method) => HelperOf(method) is Helper { EnginesOnly: true } helper ? helper : null;

        // The methods of the game's a body names, a `View(...)`'s lambda left out: each call, each method handed on as a
        // value, and one an Invoke or a StartCoroutine names by its name. What takes a listener off runs nothing; what
        // adds one runs it later, for whoever raises the event (`listeners`)
        IEnumerable<(SyntaxNode At, IMethodSymbol To)> HelperNames(SyntaxNode body, CachedModel m, IMethodSymbol method, bool listeners)
        {
            if (declaredMethods == null)
            {
                declaredMethods = new HashSet<string>(StringComparer.Ordinal);
                foreach (var tree in GameTrees())
                    foreach (var declared in tree.Declared<MethodDeclarationSyntax>())
                        declaredMethods.Add(declared.Identifier.ValueText);
            }
            foreach (var node in body.DescendantNodes(n => !(n is InvocationExpressionSyntax view && CalledName(view) == "View" && IsViewCall(view, m, out _))))
            {
                if (node is SimpleNameSyntax name && declaredMethods.Contains(name.Identifier.ValueText))
                {
                    if (NamedMethod(name, m) is IMethodSymbol to && ListenerPart(name, m) is var part && (part == 0 || part == 1 && listeners))
                        yield return (name.Parent is InvocationExpressionSyntax call && call.Expression == name ? call
                            : name.Parent is MemberAccessExpressionSyntax on && on.Name == name ? on.Parent is InvocationExpressionSyntax called && called.Expression == on ? called : (SyntaxNode)on : name, to);
                }
                else if (node is InvocationExpressionSyntax later && NamedLater(later, m, method.ContainingType) is IMethodSymbol by)
                    yield return (later, by);
            }
        }

        // The method of the game's a name is, called or handed on; null for a `nameof`'s
        static IMethodSymbol NamedMethod(SimpleNameSyntax name, CachedModel m)
        {
            SyntaxNode whole = name.Parent is MemberAccessExpressionSyntax on && on.Name == name ? on : name;
            if (whole.Parent is ArgumentSyntax { Parent: ArgumentListSyntax { Parent: InvocationExpressionSyntax { Expression: IdentifierNameSyntax { Identifier: { ValueText: "nameof" } } } } })
                return null;
            return m.GetSymbolInfo(name).Symbol is IMethodSymbol { MethodKind: MethodKind.Ordinary or MethodKind.ReducedExtension } to && to.DeclaringSyntaxReferences.Length > 0
                ? (to.ReducedFrom ?? to).OriginalDefinition : null;
        }

        // Whether a name is what a subscription adds (1) or takes off (2): `Died += M`, `onDone.AddListener(M)`
        static int ListenerPart(SyntaxNode name, CachedModel m)
        {
            SyntaxNode whole = name.Parent is MemberAccessExpressionSyntax on && on.Name == name ? on : name;
            if (whole.Parent is AssignmentExpressionSyntax set && set.Right == whole)
                return set.IsKind(SyntaxKind.AddAssignmentExpression) ? 1 : set.IsKind(SyntaxKind.SubtractAssignmentExpression) ? 2 : 0;
            if (whole.Parent is ArgumentSyntax { Parent: ArgumentListSyntax { Parent: InvocationExpressionSyntax call } } && UnityListened(call, m) is string said)
                return said == "AddListener" ? 1 : 2;
            return 0;
        }

        // The method `Invoke(nameof(Flash), 2)`, `InvokeRepeating` or `StartCoroutine("Flash")` names, of the code's own class
        static IMethodSymbol NamedLater(InvocationExpressionSyntax call, CachedModel m, INamedTypeSymbol type)
        {
            if (!(CalledName(call) is "Invoke" or "InvokeRepeating" or "StartCoroutine") || type == null || call.ArgumentList.Arguments.Count == 0
                || ReceiverOf(call) is ExpressionSyntax on && !(Strip(on) is ThisExpressionSyntax)
                || !(m.GetConstantValue(call.ArgumentList.Arguments[0].Expression).Value is string named)
                || !(m.GetSymbolInfo(call).Symbol is IMethodSymbol unity) || !IsUnity(unity.ContainingType) || unity.ContainingType.Name != "MonoBehaviour")
                return null;
            for (var at = type; at != null; at = at.BaseType)
                if (at.GetMembers(named).OfType<IMethodSymbol>().FirstOrDefault(x => x.DeclaringSyntaxReferences.Length > 0) is IMethodSymbol found)
                    return found.OriginalDefinition;
            return null;
        }

        // The helper of the engine's an expression runs, where it runs one: a call of it, one named to an Invoke, one
        // handed to a call that isn't a subscription (`beats.ForEach(Flash)`)
        Helper EngineNamed(ExpressionSyntax e, CachedModel m)
        {
            if (!helpersKnown || wideAsk || ownAsk > 0)
                return null;
            if (e is InvocationExpressionSyntax call)
            {
                if (!(m.GetSymbolInfo(call).Symbol is IMethodSymbol called))
                    return null;
                return called.DeclaringSyntaxReferences.Length > 0 || called.ReducedFrom != null ? EngineHelper(called)
                    : CalledName(call) is "Invoke" or "InvokeRepeating" or "StartCoroutine" && NamedLater(call, m, m.GetEnclosingSymbol(call.SpanStart)?.ContainingType) is IMethodSymbol later ? EngineHelper(later) : null;
            }
            if (!(e is SimpleNameSyntax || e is MemberAccessExpressionSyntax) || !(e.Parent is ArgumentSyntax))
                return null;
            var name = e as SimpleNameSyntax ?? ((MemberAccessExpressionSyntax)e).Name;
            return NamedMethod(name, m) is IMethodSymbol handed && ListenerPart(name, m) == 0 ? EngineHelper(handed) : null;
        }

        // The first helper of the engine's a statement runs, and where; null where what it asks of the engine first is its own
        (Helper Helper, ExpressionSyntax At) EngineAsked(SyntaxNode node, CachedModel m)
        {
            if (helpersKnown)
                foreach (var part in node.DescendantNodesAndSelf())
                    if (part is ExpressionSyntax e && AsksUnity(e, m))
                        return (EngineNamed(e, m), e);
            return (null, null);
        }

        bool RunsEngineHelper(SyntaxNode node, CachedModel m)
        {
            if (helpersKnown && !wideAsk && ownAsk == 0)
                foreach (var part in node.DescendantNodesAndSelf())
                    if (part is ExpressionSyntax e && EngineNamed(e, m) != null)
                        return true;
            return false;
        }

        // ---- What a helper does itself ----

        void ReadHelper(Helper helper)
        {
            ownAsk++;
            othersCount++;
            try
            {
                foreach (var at in EngineLines(helper.Syntax, helper.Model, helper.Method))
                {
                    helper.Engine = IsOwnerRead(at, helper.Model) ? at : FirstAsked(at, helper.Model);
                    break;
                }
                helper.Changes = SimulationPart(helper.Syntax, helper.Model, helper.Method, out helper.Writes);
            }
            finally
            {
                ownAsk--;
                othersCount--;
            }
        }

        static readonly HashSet<string> OwnerNames = new HashSet<string>(StringComparer.Ordinal) { "isOwner", "IsOwner" };

        static bool IsOwnerRead(SyntaxNode node, CachedModel m) =>
            node is SimpleNameSyntax { Identifier: { ValueText: "isOwner" or "IsOwner" } } name && m.GetSymbolInfo(name).Symbol is IPropertySymbol { IsStatic: false } read && IsIdentityBase(read.ContainingType);

        // The lines of a method that the simulation couldn't run, as it sorts its own (Identity.Shown, SortStatement): a
        // raise is both sides', and what stays the lowering's is asked nothing. A read of `isOwner` is one too
        IEnumerable<SyntaxNode> EngineLines(MethodDeclarationSyntax syntax, CachedModel m, IMethodSymbol method)
        {
            bool owners = syntax.SyntaxTree.Named(OwnerNames).In(syntax).Count > 0;
            if (syntax.ExpressionBody != null)
            {
                foreach (var line in Lines(syntax.ExpressionBody.Expression))
                    yield return line;
                yield break;
            }
            if (syntax.Body == null)
                yield break;
            foreach (var line in Statement(syntax.Body))
                yield return line;

            IEnumerable<SyntaxNode> Lines(SyntaxNode node, bool none = false) // (`none`: known to ask nothing of the engine)
            {
                if (none && !owners)
                    yield break;
                if (IsViewCall(node, m, out _))
                    yield break;
                // (nothing of a static method that uses the engine was ever the simulation's: PlainMethod)
                if (!none && AsksUnity(node, m) && !IsRaise(node, m) && (method.IsStatic && ownAsk > 0 || !KeptAsItIs(node, m)))
                    yield return node;
                else if (owners && node.DescendantNodesAndSelf().FirstOrDefault(n => IsOwnerRead(n, m)) is SyntaxNode owner)
                    yield return owner;
            }

            IEnumerable<SyntaxNode> Statement(StatementSyntax s)
            {
                IEnumerable<StatementSyntax> under;
                switch (s)
                {
                    case BlockSyntax block: under = block.Statements; break;
                    case CheckedStatementSyntax @checked: under = @checked.Block.Statements; break;
                    case LabeledStatementSyntax labeled: under = new[] { labeled.Statement }; break;
                    case LocalFunctionStatementSyntax _: yield break;
                    default:
                        var heads = Heads(s, out var inner);
                        if (heads == null || heads.Any(h => AsksUnity(h, m)))
                        {
                            foreach (var line in Lines(s))
                                yield return line;
                            yield break;
                        }
                        foreach (var head in heads)
                            foreach (var line in Lines(head, none: true))
                                yield return line;
                        under = s is SwitchStatementSyntax @switch ? @switch.Sections.SelectMany(section => section.Statements) : inner;
                        break;
                }
                foreach (var statement in under)
                    foreach (var line in Statement(statement))
                        yield return line;
            }
        }

        // The first thing a method does that a `View(...)` couldn't: a change of the match (`writes`), or what only the
        // simulation does. What a `View(...)` in it does is the View's
        SyntaxNode SimulationPart(MethodDeclarationSyntax syntax, CachedModel m, IMethodSymbol method, out bool writes)
        {
            var views = CalledName(syntax, "View") ? syntax.Under<InvocationExpressionSyntax>().Where(call => CalledName(call) == "View" && IsViewCall(call, m, out _)).ToList() : new List<InvocationExpressionSyntax>();
            bool viewed(SyntaxNode node) => views.Any(view => view.Span.Contains(node.Span));
            SyntaxNode first = null;
            bool change = false;
            void at(SyntaxNode node, bool changes)
            {
                if (first == null || node.SpanStart < first.SpanStart)
                    (first, change) = (node, changes);
            }
            var alone = new Facts { Model = m };
            var whole = new ShownLine { Node = syntax };
            foreach (var target in Writes(syntax))
            {
                if (viewed(target))
                    continue;
                var symbol = m.GetSymbolInfo(Strip(target)).Symbol;
                if (symbol is IEventSymbol || (symbol is IFieldSymbol || symbol is IPropertySymbol) && !symbol.IsStatic && IsIdentity(symbol.ContainingType) && FieldKind(symbol) == "local")
                    continue;
                if (symbol is IParameterSymbol || symbol is ILocalSymbol)
                    continue;
                if (SimulationPlace(target, alone, whole) != null || OfState(target, m) || Strip(target) is MemberAccessExpressionSyntax body && IsPhysics(m.GetTypeInfo(body.Expression).Type) && UnitysOwn(m.GetTypeInfo(body.Expression).Type) == null)
                    at(target.Parent is AssignmentExpressionSyntax or PostfixUnaryExpressionSyntax or PrefixUnaryExpressionSyntax ? target.Parent : target, true);
            }
            foreach (var target in ChangedByCalls(syntax, m, _ => true))
            {
                if (viewed(target))
                    continue;
                var symbol = m.GetSymbolInfo(Strip(target)).Symbol;
                if (symbol is IParameterSymbol || symbol is ILocalSymbol || (symbol is IFieldSymbol || symbol is IPropertySymbol) && !symbol.IsStatic && IsIdentity(symbol.ContainingType) && FieldKind(symbol) == "local")
                    continue;
                if (SimulationPlace(target, alone, whole) != null || OfState(target, m))
                    at((SyntaxNode)target.FirstAncestorOrSelf<InvocationExpressionSyntax>() ?? target, true);
            }
            if (IsGodotHost)
                foreach (var said in HeldBack(() => GodotPlainWrites(syntax, m, method, method.Name)))
                    if (said.Location.SourceTree.GetRoot().FindNode(said.Location.SourceSpan, getInnermostNodeForTie: true) is SyntaxNode place && !viewed(place))
                        at(place.Parent is AssignmentExpressionSyntax set ? set : place, true);
            foreach (var part in syntax.UnderOf<InvocationExpressionSyntax, AssignmentExpressionSyntax, ConditionalAccessExpressionSyntax, ConditionalAccessExpressionSyntax>())
            {
                if (first != null && part.SpanStart >= first.SpanStart)
                    break;
                if (part is InvocationExpressionSyntax view && views.Contains(view))
                {
                    at(view, false);
                    break;
                }
                if (viewed(part))
                    continue;
                if (RaiseOf(part, m).Subscribers != null)
                    at(part, false);
                else if (!(part is ConditionalAccessExpressionSyntax) && UnityChange(part, m, "`View(...)`") != null)
                    at(part, true);
                else if (part is InvocationExpressionSyntax call && m.GetSymbolInfo(call).Symbol is IMethodSymbol called)
                {
                    var original = (called.ReducedFrom ?? called).OriginalDefinition;
                    if (IsHelper(original)) // (its own kind says: HelperNames)
                        continue;
                    if (SimulationCall(called, out var why) && !DestroysUnitysOwn(call, called, m))
                        at(call, why == "changes the entity");
                    else if (GodotSceneChangeHere(call, called, "`View(...)`") != null)
                        at(call, true);
                    else if (call.Expression is MemberAccessExpressionSyntax on)
                    {
                        var type = m.GetTypeInfo(on.Expression).Type;
                        if (type != null && (IsPhysics(type) || HoldsKeptBodies(type)) && UnitysOwn(type) == null || IsSimulated(on.Expression, m) && !OwnReads(called) && Changes(called, on.Expression, m))
                            at(call, false);
                    }
                }
            }
            writes = change;
            return first;
        }

        // Whether a place is in a simulated class's state, whoever's: `health`, `other.health`, `cannon.aim.x`
        bool OfState(ExpressionSyntax place, CachedModel m)
        {
            for (var e = Strip(place); e != null;)
            {
                if (m.GetSymbolInfo(e).Symbol is ISymbol member && (member is IFieldSymbol || member is IPropertySymbol property && IsAutoProperty(property)) && !member.IsStatic
                    && IsIdentity(member.ContainingType))
                    return FieldKind(member) is "state" or "prefab";
                e = e is ElementAccessExpressionSyntax element ? Strip(element.Expression)
                    : e is MemberAccessExpressionSyntax access && m.GetTypeInfo(access.Expression).Type is ITypeSymbol held && (held.IsValueType || IsDataClass(held)) ? Strip(access.Expression) : null;
            }
            return false;
        }

        static bool CalledName(SyntaxNode node, string name) => node.SyntaxTree.Named(name).Any(n => node.Span.Contains(n.Span));

        // ---- What is said ----

        // What an engine's helper uses, and where: "`Flash` uses Unity's objects (`anim.Play()`, G.cs line 9)"
        string EngineCause(Helper helper)
        {
            var by = helper;
            while (by.Engine == null)
                by = by.EngineBy;
            string at = PlaceSaid(by.Engine);
            if (IsOwnerRead(by.Engine, by.Model))
                return $"`{helper.Method.Name}` reads `{by.Engine}`, which differs between machines ({at})";
            ownAsk++;
            othersCount++;
            string who = EngineWho(by.Engine, by.Model);
            ownAsk--;
            othersCount--;
            return $"`{helper.Method.Name}` uses {who} (`{Brief(by.Engine)}`, {at})";
        }

        string EngineWho(SyntaxNode node, CachedModel m)
        {
            if (IsGodotHost && FirstAsked(node, m) is ExpressionSyntax asked && (m.GetSymbolInfo(asked).Symbol?.ContainingType is INamedTypeSymbol owner && IsGodot(owner)
                    || asked.DescendantNodesAndSelf().OfType<ExpressionSyntax>().Any(e => IsGodotOwn(m.GetTypeInfo(e).Type))))
                return "Godot's objects";
            return Who(node, m) == "Unity" ? (IsGodotHost ? "Godot's objects" : "Unity's objects") : "plain C#";
        }

        // What a helper of the simulation's does, and where: "changes simulation state (`ammo -= 1`, G.cs line 12)"
        string ChangesCause(Helper helper)
        {
            while (helper.Changes == null)
                helper = helper.ChangesBy;
            return (helper.Writes ? "changes simulation state" : "does what only simulated code can") + $" (`{Brief(helper.Changes)}`, {PlaceSaid(helper.Changes)})";
        }

        // Whether a method's calls can become Views by its mark (Identity.ViewCall)
        static bool MayBeViewCall(IMethodSymbol method) =>
            method.MethodKind == MethodKind.Ordinary && method.ReturnsVoid && !method.IsAsync && !method.IsGenericMethod && !method.IsOverride && method.Parameters.All(p => p.RefKind == RefKind.None);

        static bool WaitsIn(SyntaxNode node) => node.DescendantNodesAndSelf().Any(n => n is YieldStatementSyntax || n is AwaitExpressionSyntax);

        // PCS0548 where simulated code calls a helper of the engine's (`node`, the line; `at`, the call)
        string CallsEngine(Helper helper, SyntaxNode node, ExpressionSyntax at, bool inStatic)
        {
            string name = helper.Method.Name, cause = EngineCause(helper);
            string mark = MayBeViewCall(helper.Method) && at is InvocationExpressionSyntax direct && CalledName(direct) == name ? $"mark `{name}` `[ViewCall]`, which makes its calls Views" : null;
            // A coroutine or a task the code waits for: started beside the simulation, which waits its own time
            if (WaitsIn(node))
            {
                var run = at.Parent is ArgumentSyntax && at.FirstAncestorOrSelf<InvocationExpressionSyntax>(call => call != at) is InvocationExpressionSyntax starts ? starts : at;
                return $"{cause}, so simulated code can't wait for it. Start it with `View(() => {Brief(run)});`, and wait a fixed time in simulated code.";
            }
            // This machine's own code sends nothing to the match, so no [ViewCall] either (PCS0546)
            if (inStatic && code != null && code.Local && !code.Match)
                return $"{cause}, so simulated code can't call it. Keep what it needs in a [Local] static field, and call `{name}` in a [View] method or a plain script that reads it.";
            if (inStatic)
                return $"{cause}, so simulated code can't call it. " + (mark != null ? Capitalize(mark) + "." : "Call it from a [View] or [On<T>, Local] method.");
            string wrapped = node is ExpressionStatementSyntax statement ? $"View(() => {Brief(statement.Expression)});"
                : node is ExpressionSyntax body ? $"View(() => {Brief(body)})" : "View(() => { ... });";
            return $"{cause}, so simulated code can't call it. Write `{wrapped}`" + (mark != null ? $", or {mark}." : ".") + EveryFrame(helper);
        }

        // One that sets an object of the engine's from the class's fields may be a [View] itself: a View runs once, which a
        // player who joins later never sees
        string EveryFrame(Helper helper)
        {
            if (helper.Engine == null || helper.Method.IsStatic || !MayBeViewCall(helper.Method) || helper.Method.Parameters.Length > 0 || Overridable(helper.Method))
                return "";
            var line = helper.Engine.AncestorsAndSelf().FirstOrDefault(n => n is StatementSyntax || n.Parent is ArrowExpressionClauseSyntax);
            return line != null && SetOrRaise(line, helper.Model, out bool raise) != null && !raise
                ? $" If it should always match the class's fields, remove its calls and make `{helper.Method.Name}` a `[View]` method, which runs every frame." : "";
        }

        // PCS0548 at a line of the engine's in a helper that changes the match too: `changes`, what it does there
        string Mixes(IMethodSymbol method, SyntaxNode node, CachedModel m, string changes)
        {
            string name = method.Name;
            var (called, at) = EngineAsked(node, m);
            if (called != null && WaitsIn(node))
                return CallsEngine(called, node, at, false);
            string uses = called != null ? "calls " + EngineCause(called).Replace("` uses ", "`, which uses ").Replace("` reads ", "`, which reads ")
                : $"uses {EngineWho(node, m)} (`{Brief(FirstAsked(node, m))}`)";
            string wrapped = node is ExpressionStatementSyntax statement ? $"View(() => {Brief(statement.Expression)});"
                : node is ExpressionSyntax body ? $"View(() => {Brief(body)})" : "View(() => { ... });";
            bool declares = node is LocalDeclarationStatementSyntax || node is ReturnStatementSyntax;
            return $"`{name}` {changes} and also {uses}. A method can't mix the two. "
                + (method.IsStatic || declares ? "Move one of them to its own method." : $"Write `{wrapped}`, or move one of them to its own method.");
        }

        // The helper a method is where it is both sides'; null for any other, and for what Purr runs itself
        Helper BothSides(Facts f) => !f.Entry && HelperOf(f.Method) is Helper { Simulated: true, UsesEngine: true } both ? both : null;

        // Where PCS0548 is said of a line: at the call of a helper that is the engine's, and the line itself otherwise
        SyntaxNode ApartAt(Facts f, SyntaxNode node) => BothSides(f) == null && EngineAsked(node, f.Model) is (Helper _, var called) ? called : node;

        // The engine's lines of a helper that is both sides', where the study sorts none (a static or a generic method)
        void MixedLines(Facts f)
        {
            if (!(BothSides(f) is Helper both))
                return;
            othersCount++;
            foreach (var node in EngineLines(f.Syntax, f.Model, f.Method).Where(n => !IsOwnerRead(n, f.Model)).ToList())
            {
                var line = new ShownLine { Node = node };
                f.Out[node] = line;
                f.Shown.Add(line);
                if (node is LocalDeclarationStatementSyntax declaration)
                    foreach (var variable in declaration.Declaration.Variables)
                        if (f.Model.GetDeclaredSymbol(variable) is ILocalSymbol declared)
                        {
                            line.Declares.Add(declared);
                            f.ShownLocals.Add(declared);
                        }
                Refuse(line, node, "PCS0548", Mixes(f.Method, node, f.Model, ChangesCause(both)));
            }
            othersCount--;
        }

        // A View hands on no method that is the simulation's, which a button or a callback would run on this machine:
        // `View(() => button.onClick.AddListener(Refill))`
        void SimulationNames(ShownLine line, CachedModel m)
        {
            foreach (var name in line.Node.Under<SimpleNameSyntax>())
            {
                SyntaxNode whole = name.Parent is MemberAccessExpressionSyntax on && on.Name == name ? on : name;
                if (whole.Parent is InvocationExpressionSyntax call && call.Expression == whole || declaredMethods != null && !declaredMethods.Contains(name.Identifier.ValueText)
                    || !(NamedMethod(name, m) is IMethodSymbol to) || !(HelperOf(to) is Helper { Simulated: true } helper) || ListenerPart(name, m) == 2)
                    continue;
                Refuse(line, whole, "PCS0543", $"`{to.Name}` {ChangesCause(helper)}, so this machine's code can't run it. Hand on a [Command] that calls it instead.");
                return;
            }
        }

        // ---- Plain C#: where the engine's code reaches what changes the match ----

        // What Report says while a helper's own checks run: kept, and said where it counts
        List<LoweringDiagnostic> heldBack;

        List<LoweringDiagnostic> HeldBack(Action checks)
        {
            var outer = heldBack;
            var mine = heldBack = new List<LoweringDiagnostic>();
            try { checks(); }
            finally { heldBack = outer; }
            return mine;
        }

        // A method of plain C#'s as `Plain` saw it
        sealed class PlainBody
        {
            public SyntaxNode Body;
            public CachedModel Model;
            public IMethodSymbol Method;
            public string Name, Mark;
            public bool Helper;
            public List<LoweringDiagnostic> Said;    // A helper's: what plain C# can't do in it
            public string Changes;                   // ...and what of it changes the match, with where
        }

        readonly List<PlainBody> plainBodies = new List<PlainBody>();

        // Whether a method of plain C#'s is a helper, which is whoever's calls it, and not code the engine or another
        // library runs by itself: a message, a view, a handler, a method of a script that isn't simulated, one an attribute
        // of the engine's names, one an interface or a base class of another library's asks for
        bool PlainHelper(SyntaxNode body, IMethodSymbol method)
        {
            if (!(body is MethodDeclarationSyntax) || method.MethodKind != MethodKind.Ordinary || MovedToPlain(method) || IsCalledView(method) || IsHostMessage(method)
                || method.Parameters.Any(p => IsInputAction(p.Type)) || method.IsStatic && method.Name == "Main")
                return false;
            if (!method.IsStatic && !IsIdentity(method.ContainingType) && IsUnityOwn(method.ContainingType))
                return false;
            if (!method.IsStatic && IsIdentity(method.ContainingType) && IsPhysicsMessage(method.Name) || IsAuthoring(method))
                return false;
            if (method.GetAttributes().Any(a => a.AttributeClass is INamedTypeSymbol mark && mark.DeclaringSyntaxReferences.Length == 0 && !IsPurrApi(mark)
                    && !NamespaceUnder(mark.ContainingNamespace, "System") && !NamespaceUnder(mark.ContainingNamespace, "JetBrains")))
                return false;
            for (var up = method.OverriddenMethod; up != null; up = up.OverriddenMethod)
                if (up.DeclaringSyntaxReferences.Length == 0)
                    return false;
            foreach (var asked in method.ContainingType.AllInterfaces)
                if (asked.DeclaringSyntaxReferences.Length == 0)
                    foreach (var member in asked.GetMembers().OfType<IMethodSymbol>())
                        if ((member.Name == method.Name || method.ExplicitInterfaceImplementations.Length > 0) && Same(method.ContainingType.FindImplementationForInterfaceMember(member)?.OriginalDefinition, method.OriginalDefinition))
                            return false;
            return true;
        }

        void PlainChecked(SyntaxNode body, CachedModel m, IMethodSymbol method, string name, Action checks)
        {
            var plain = new PlainBody { Body = body, Model = m, Method = method.OriginalDefinition, Name = name };
            plain.Mark = !method.IsStatic && method.MethodKind == MethodKind.Ordinary && IsIdentity(method.ContainingType) ? MessageMark(method.Name) : null;
            plainBodies.Add(plain);
            if (!PlainHelper(body, method))
            {
                checks();
                return;
            }
            plain.Helper = true;
            plain.Said = HeldBack(checks);
            foreach (var said in plain.Said)
            {
                if (said.Id == "PCS0506" || said.Id == "PCS0532")
                    plain.Changes ??= PlainCause(said);
                else if (said.IsHint || said.Id == "PCS0507" || said.Id == "PGC0008") // What nobody could call, and what only the Inspector knows
                    Report(said.Location, said.Id, said.Message, said.Summary);
            }
        }

        // What a check of plain C#'s found, as its callers are told it
        string PlainCause(LoweringDiagnostic said)
        {
            var node = said.Location.SourceTree.GetRoot().FindNode(said.Location.SourceSpan, getInnermostNodeForTie: true);
            if (node is ArgumentSyntax argument)
                node = argument.Expression;
            if (node is InvocationExpressionSyntax call && ModelOf(node.SyntaxTree).GetSymbolInfo(call).Symbol is IMethodSymbol called && HelperOf(called) is Helper { Simulated: true } helper)
                return ChangesCause(helper);
            if (node.Parent is AssignmentExpressionSyntax set && set.Left == node || node.Parent is PostfixUnaryExpressionSyntax || node.Parent is PrefixUnaryExpressionSyntax
                || node.Parent is MemberAccessExpressionSyntax on && on.Parent is InvocationExpressionSyntax && on.Expression == node)
                node = node.Parent is MemberAccessExpressionSyntax ? node.Parent.Parent : node.Parent;
            string what = said.Message.Contains("needs the match entity") ? "needs the match entity"
                : said.Message.Contains("simulated listeners") ? "raises an event with simulated listeners"
                : said.Id == "PCS0532" ? said.Message.Contains("would only keep") ? "keeps a simulated object across scene loads" : "destroys a simulated object" : "changes simulation state";
            return $"{what} (`{Brief(node)}`, {PlaceSaid(node)})";
        }

        // Once every method of plain C#'s was looked at: a helper that changes the match is said where the engine's code
        // names it, or in it where it uses the engine too, or not at all
        void PlainSides()
        {
            var said = plainBodies.Where(b => b.Helper && b.Said.Count > 0).ToList();
            if (said.Count == 0)
                return;
            // Who names each helper: asked only here, where something is wrong
            var helpers = plainBodies.Where(b => b.Helper).GroupBy(b => b.Method, SymbolEqualityComparer.Default).ToDictionary(g => (IMethodSymbol)g.Key, g => g.First(), SymbolEqualityComparer.Default);
            var spelled = new HashSet<string>(helpers.Keys.Select(h => ((IMethodSymbol)h).Name), StringComparer.Ordinal);
            var named = new Dictionary<PlainBody, List<(SyntaxNode At, PlainBody From)>>();
            var lateNames = new HashSet<string>(StringComparer.Ordinal) { "Invoke", "InvokeRepeating", "StartCoroutine" };
            void name(IMethodSymbol to, SyntaxNode at, PlainBody from)
            {
                if (to == null || !helpers.TryGetValue(to, out var target) || target == from)
                    return;
                if (!named.TryGetValue(target, out var list))
                    named[target] = list = new List<(SyntaxNode, PlainBody)>();
                list.Add((at, from));
            }
            foreach (var from in plainBodies)
            {
                var tree = from.Body.SyntaxTree;
                foreach (var at in tree.Named(spelled).In(from.Body))
                    if (NamedMethod(at, from.Model) is IMethodSymbol to && ListenerPart(at, from.Model) != 2)
                        name(to, at.Parent is MemberAccessExpressionSyntax on && on.Name == at ? on : at, from);
                foreach (var at in tree.Named(lateNames).In(from.Body))
                    if (at.FirstAncestorOrSelf<InvocationExpressionSyntax>() is InvocationExpressionSyntax call && NamedLater(call, from.Model, from.Method.ContainingType) is IMethodSymbol later)
                        name(later, call.ArgumentList.Arguments[0].Expression, from);
            }
            // What changes the match through another helper that does
            var spread = new Queue<PlainBody>(said.Where(b => b.Changes != null));
            while (spread.Count > 0)
            {
                var by = spread.Dequeue();
                if (named.TryGetValue(by, out var callers))
                    foreach (var (_, from) in callers)
                        if (from.Helper && from.Changes == null)
                        {
                            from.Changes = by.Changes;
                            spread.Enqueue(from);
                        }
            }
            // One that is both: said in it, at each line of the engine's
            var mixed = new HashSet<PlainBody>();
            foreach (var body in plainBodies.Where(b => b.Helper && b.Changes != null))
            {
                if (!(HelperOf(body.Method) is Helper { UsesEngine: true } kind))
                    continue;
                mixed.Add(body);
                if (facts.ContainsKey(body.Method)) // (the study said it: Identity.Apart)
                    continue;
                othersCount++;
                foreach (var line in EngineLines(kind.Syntax, kind.Model, kind.Method).ToList())
                    if (IsOwnerRead(line, kind.Model))
                        Report(line, "PCS0587", $"`{body.Name}` {body.Changes} and also reads `{line}`, which differs between machines. Read it in a [View] or engine method, or limit a [Command] to the owner with `[WithOwnership]`.");
                    else
                        Report(line, "PCS0548", Mixes(body.Method, line, kind.Model, body.Changes));
                othersCount--;
            }
            // The engine's code that names one, and what it reaches through helpers that are neither
            // (Unity's authoring messages may: they set what an entity starts with, and aren't among the bodies)
            var reached = new HashSet<PlainBody>(plainBodies.Where(b => !b.Helper));
            foreach (var target in helpers.Values.Where(b => b.Changes != null && !mixed.Contains(b)))
                if (named.TryGetValue(target, out var callers))
                    foreach (var (at, from) in callers.Where(c => !c.From.Helper))
                        Report(at.Parent is InvocationExpressionSyntax call && call.Expression == at ? call : at, "PCS0506", EngineCalls(from, target.Method, target.Changes, false, at));
            for (bool more = true; more;)
            {
                more = false;
                foreach (var pair in named)
                    if (!reached.Contains(pair.Key) && pair.Value.Any(c => reached.Contains(c.From)))
                        more |= reached.Add(pair.Key);
            }
            // What is wrong only where plain C# runs it (a list it finds empty, an object it turns)
            foreach (var body in said.Where(b => reached.Contains(b) || NamedInView(b.Method)))
                foreach (var one in body.Said)
                    if (!one.IsHint && one.Id != "PCS0506" && one.Id != "PCS0532" && one.Id != "PCS0507" && one.Id != "PGC0008")
                        Report(one.Location, one.Id, one.Message, one.Summary);
        }

        // The helpers that Unity's authoring messages alone run, themselves or through one another, for the porter, which
        // reads each helper's errors in it
        HashSet<IMethodSymbol> AuthoredOnly()
        {
            var authored = new HashSet<IMethodSymbol>(SymbolEqualityComparer.Default);
            var callers = new Dictionary<IMethodSymbol, HashSet<IMethodSymbol>>(SymbolEqualityComparer.Default);
            var bodies = new List<(SyntaxNode Body, CachedModel Model, IMethodSymbol Method)>();
            foreach (var tree in GameTrees())
                foreach (var member in CodeOf(tree))
                {
                    var m = ModelOf(tree);
                    var symbol = member is BaseFieldDeclarationSyntax field ? m.GetDeclaredSymbol(field.Declaration.Variables[0]) : m.GetDeclaredSymbol(member);
                    bodies.Add((member, m, symbol as IMethodSymbol));
                }
            if (!bodies.Any(b => b.Method != null && IsAuthoring(b.Method)))
                return authored;
            foreach (var (body, m, method) in bodies)
                foreach (var name in body.Under<SimpleNameSyntax>())
                    if (NamedMethod(name, m) is IMethodSymbol to && !Same(to, method) && IsHelper(to))
                    {
                        if (!callers.TryGetValue(to, out var by))
                            callers[to] = by = new HashSet<IMethodSymbol>(SymbolEqualityComparer.Default);
                        by.Add(method?.OriginalDefinition ?? to); // (a field's initializer is no message)
                    }
            // Two that call each other, which a message calls, are left to be said: this starts from none
            for (bool more = true; more;)
            {
                more = false;
                foreach (var pair in callers)
                    if (pair.Value.All(by => IsAuthoring(by) || authored.Contains(by)))
                        more |= authored.Add(pair.Key);
            }
            return authored;
        }

        // Whether a `View(...)` of simulated code names a helper
        bool NamedInView(IMethodSymbol method) =>
            GameTrees(method.Name).Any(tree => tree.Named(method.Name).Any(name => InViewLambda(name, ModelOf(tree)) && Same(NamedMethod(name, ModelOf(tree)), method)));

        // PCS0506 where the engine's code (`from`) calls or names a method that changes the match
        string EngineCalls(PlainBody from, IMethodSymbol target, string changes, bool simulated, SyntaxNode at)
        {
            string said = $"`{target.Name}` {changes}, ";
            if (MovedToPlain(from.Method))
                return said + $"which {ViewKind(from.Method)} can't do. Call it from a [Simulate], [On<T>] or [Command] method.";
            if (IsCalledView(from.Method))
                return said + $"which a [ViewCall] method can't do. Call it in simulated code, before the call of `{from.Name}`.";
            // One handed to a button or a timer of the engine's, or in a lambda that is: whoever runs it asks for a command
            // (not the name an Invoke is given, which runs later as the caller's own code)
            bool handed = !porting && (at is SimpleNameSyntax || at is MemberAccessExpressionSyntax) && !(at.Parent is InvocationExpressionSyntax);
            bool later = handed || !porting && at.Ancestors().TakeWhile(a => a != from.Body).Any(a => a is AnonymousFunctionExpressionSyntax);
            if (from.Mark != null && !later)
                return said + $"and this `{from.Name}` runs only on this machine. {MarkOrForm(from.Method.Name, from.Mark, from.Method)}.";
            // One nothing simulated calls may be the command itself
            if (!simulated && !target.IsStatic && IsIdentity(target.ContainingType) && target.ReturnsVoid && !target.IsGenericMethod && !target.IsAsync && !Overridable(target))
                return said + $"and `{from.Name}` runs only on this machine. Make `{target.Name}` a command: `[Command] void {target.Name}(..., [Sender] PlayerID sender = default)`"
                    + (handed ? $", and hand on a lambda that calls it: `{LambdaOf(target)}`." : ".");
            return said + $"and `{from.Name}` runs only on this machine. Call it from a [Command] method, and call that here"
                + (handed ? " in a lambda." : ".");
        }

        // The methods of each simulated class that change the match and that no code of the simulation's has to call, for
        // `<assembly>.identities.json`: `"changes": [{ "class": "Player", "method": "Refill", "file": ..., "line": ...,
        // "command": true }]`. No code shows who calls one that a scene names, a Button's OnClick in Unity's Inspector or a
        // signal connected in Godot's editor: the build looks there, and says it as PCS0506 is said of code (unity_wired.inc,
        // purr_wired.gd). `command` where it may be the command itself. An auto-property's setter is one too in Unity, by the
        // name Unity saves it under (`set_Ready`). In Godot a [Command] is too (`"sent": true`): a call written in C# sends it,
        // and Godot's own, of a signal, doesn't
        string ChangesFacts(Func<string, string> path)
        {
            if (porting)
                return "";
            var plain = new Dictionary<IMethodSymbol, PlainBody>(SymbolEqualityComparer.Default);
            foreach (var body in plainBodies.Where(b => b.Helper && b.Changes != null))
                plain[body.Method] = body;
            // Whether it changes the match, and whether nothing simulated calls it
            bool changes(IMethodSymbol method, out bool free)
            {
                free = plain.ContainsKey(method) || inspectorPending.Contains(method);
                return free || facts.TryGetValue(method, out var f) && !f.Entry && lowered.Contains(method) && NeedsSimulation(f) || madeCalls.Contains(method) && !lowered.Contains(method);
            }
            var types = new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default);
            foreach (var record in identityRecords)
                for (var type = record.Type; type != null && IsIdentity(type) && type.DeclaringSyntaxReferences.Length > 0; type = type.BaseType)
                    types.Add(type);
            var said = new List<string>();
            foreach (var type in types.OrderBy(MetadataName, StringComparer.Ordinal))
            {
                // By name, the nearest class's of each: a scene has the name alone, so every method of it must be one
                var methods = new List<IMethodSymbol>();
                for (var at = type; at != null && at.DeclaringSyntaxReferences.Length > 0; at = at.BaseType)
                    foreach (var member in at.GetMembers().OfType<IMethodSymbol>())
                        if (!member.IsStatic && !member.IsAbstract && member.MethodKind == MethodKind.Ordinary && !methods.Any(m => Same(Slot(m), Slot(member.OriginalDefinition))))
                            methods.Add(member.OriginalDefinition);
                foreach (var named in methods.GroupBy(m => m.Name).OrderBy(g => g.Key, StringComparer.Ordinal))
                {
                    if (IsGodotHost && named.Any(m => Has(m, "Command")))
                    {
                        add(named.Key, named.First(m => Has(m, "Command")), "sent");
                        continue;
                    }
                    bool command = true;
                    if (!named.All(m => { bool does = changes(m, out bool free); command &= free && MayBeViewCall(m) && !Overridable(m); return does; }))
                        continue;
                    add(named.Key, named.First(), command ? "command" : "");
                }
                if (!IsGodotHost)
                    for (var at = type; at != null && at.DeclaringSyntaxReferences.Length > 0; at = at.BaseType)
                        foreach (var property in at.GetMembers().OfType<IPropertySymbol>().Where(p => !p.IsStatic && p.SetMethod != null && IsAutoProperty(p) && FieldKind(p) == "state").OrderBy(p => p.Name, StringComparer.Ordinal))
                            add(property.SetMethod.Name, property, "");
                void add(string name, ISymbol symbol, string can)
                {
                    var span = symbol.Locations[0].GetLineSpan();
                    said.Add("    { \"class\": " + Json(MetadataName(type)) + ", \"method\": " + Json(name) + ", \"file\": " + Json(path(span.Path)) + ", \"line\": "
                        + (span.StartLinePosition.Line + 1).ToString(System.Globalization.CultureInfo.InvariantCulture) + (can.Length > 0 ? ", \"" + can + "\": true" : "") + " }");
                }
            }
            return said.Count == 0 ? "" : ",\n  \"changes\": [\n" + string.Join(",\n", said) + "\n  ]";
        }

        // `(a, b) => Refill(a, b)`
        static string LambdaOf(IMethodSymbol method)
        {
            string given = string.Join(", ", method.Parameters.Select(p => p.Name));
            return (method.Parameters.Length == 1 ? given : "(" + given + ")") + " => " + method.Name + "(" + given + ")";
        }
    }
}
