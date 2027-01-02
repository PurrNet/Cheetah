// A simulated class's [View] and [On<T>, Local] methods are this machine's: plain C# on its object, which Unity's runner
// calls, a [View] at the end of every frame and an [On<T>, Local] as this machine hears the event.
// The lowering writes no Purr for them. What it does instead:
//
//   - says what they can't be handed or do, with what to write (PCS0553), and the plain C# checks of a class's other
//     methods (Plain: a write of the simulation's field, a call of a method the simulation runs);
//   - records each in `<assembly>.identities.json` (`views`), from which Unity's post-processor writes the calls
//     (IdentityWeaver.Views.cs);
//   - has purrc --embed hear an event of Purr's own that such a handler hears (`[Embed] local event(PlayerJoined heard)
//     PurrEmbed_PlayerJoined() { }`): the game's own events and the packages' are heard already, and which of them the
//     game's C# hears is said the same way, for a split world, whose regions tell each other of those alone.
//
// A static [View] is plain C# too, which Unity's runner calls once a frame, after the objects' views, handed the
// match's singletons it takes (the facts' top-level `staticViews`). With [Native] a view, a class's or a static one,
// is the simulation's code; a static [On<T>, Local] stays the simulation's local code. One
// named as Unity's message stays as the lowering has it (13g and 13b are the owner's).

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
        // One method of a class's that Unity's runner calls: what it is handed, in order. `Takes` is what the
        // post-processor loads for each parameter: "event" (an [On<T>, Local]'s first), "component" (a struct the entity
        // has: it runs only where it has one), "singleton", "identity" (another class on the object: it runs only
        // where it has one), "own" (the object's PurrRigidbody, PurrRigidbody2D or PurrAnimator: the same), "entity";
        // a component or a singleton "verified " where it is taken [Verified], the server's confirmed value (the
        // frame's confirmed packet: a component the confirmed world hasn't yet, and it isn't called); each "in " where
        // it is taken `in`.
        sealed class PlainView
        {
            public IMethodSymbol Method;
            public MethodDeclarationSyntax Syntax;
            public bool Heard, Changed, Verified;
            public ITypeSymbol Event;
            public string ChangedEvent;
            public readonly List<string> Takes = new List<string>();
            // A static [View]'s: whether it runs for each entity that has what it names, and its filters
            public bool Each;
            public bool? Owned;
            public readonly List<INamedTypeSymbol> With = new List<INamedTypeSymbol>(), Without = new List<INamedTypeSymbol>();
        }

        readonly List<PlainView> plainViews = new List<PlainView>();
        readonly List<PlainView> staticViews = new List<PlainView>(); // Static [View]s, of whatever class: called once a frame

        // Whether a method the simulation would have run is this machine's plain C# instead: a class's [View] or
        // [On<T>, Local], or a static [View], without [Native]
        bool MovedToPlain(IMethodSymbol m) =>
            Has(m, "Command") && Has(m, "Local") ||
            m.MethodKind == MethodKind.Ordinary && (m.IsStatic
                ? Has(m, "View") && !Has(m, "Native")
                : IsIdentity(m.ContainingType) && (IsGodotHost ? !GodotLifecycleMessages.Contains(m.Name) : !UnityMessages.Contains(m.Name)) && (Has(m, "View") && !Has(m, "Native") || (Has(m, "On") || Has(m, "OnChanged")) && Has(m, "Local")));

        // A class's [View, Native]: a view of the simulation's whose entities go at once, its body a function for one
        // entity that a parallel loop over the class's rows calls (Identity.Heard), so it runs on the frame's threads
        // where it is worth a round of them
        static bool NativeEach(IMethodSymbol m) =>
            !m.IsStatic && m.MethodKind == MethodKind.Ordinary && IsIdentity(m.ContainingType) && Has(m, "View") && Has(m, "Native");

        // What a [View, Native]'s objects, going at once, can't change, said in C# where it is written: another object's
        // [Local] fields (its own view writes those), and a [Local] field that holds text or a collection, which is kept
        // in this machine's one heap. False where it said one; purrc says the rest at the C# line, a parallel loop's
        // step's words (check_step_write).
        bool NativeEachKept(MethodDeclarationSyntax syntax, IMethodSymbol m)
        {
            var places = Writes(syntax).ToList();
            foreach (var call in syntax.Under<InvocationExpressionSyntax>())
            {
                if (call.Expression is MemberAccessExpressionSyntax on && model.GetSymbolInfo(call).Symbol is IMethodSymbol called && Changes(called, on.Expression))
                    places.Add(on.Expression);
            }
            foreach (var place in places)
            {
                for (var at = Strip(place); at != null; at = at is MemberAccessExpressionSyntax mm ? Strip(mm.Expression) : at is ElementAccessExpressionSyntax el ? Strip(el.Expression) : null)
                {
                    if (!(model.GetSymbolInfo(at).Symbol is IFieldSymbol field) || field.IsStatic || !Has(field, "Local") || !IsIdentity(field.ContainingType))
                        continue;
                    bool own = at is IdentifierNameSyntax || at is MemberAccessExpressionSyntax through && through.Expression is ThisExpressionSyntax;
                    if (!own)
                    {
                        Report(place, "PCS0553", $"`{m.Name}` is [View, Native], so it can only change its own [Local] fields, and `{Brief(place)}` is another object's. Change it in a plain `[View]`, or in that object's own view.");
                        return false;
                    }
                    // One that waits runs for each entity by itself, so it changes a list or text as any view does
                    if (!m.IsAsync && (field.Type.SpecialType == SpecialType.System_String || IsShared(field.Type) || HoldsText(field.Type)))
                    {
                        Report(place, "PCS0553", $"`{field.Name}` holds {(IsShared(field.Type) ? CollectionKind(field.Type) == "array" ? "an array" : "a " + CollectionKind(field.Type) : "text")}, which a [View, Native] method can't change. "
                            + $"Change it in a plain `[View]`, or in a static `[View, Native]` that loops over the objects (`foreach (var {Camel(m.ContainingType.Name)} in FindAll<{m.ContainingType.Name}>())`).");
                        return false;
                    }
                    break;
                }
            }
            return true;
        }

        static string ViewKind(IMethodSymbol m) => Has(m, "View") ? "a [View]" : Has(m, "OnChanged") ? "an [OnChanged, Local] method" : Has(m, "On") ? "an [On<T>, Local] method"
            : Has(m, "Command") && Has(m, "Local") ? "a [Dev, Command, Local] method" : IsCalledView(m) ? "a [ViewCall] method" : "a method";

        // Purr's own events that the match sends, which an [Embed] tap hears (check_embed_attribute in compiler/src/check.c).
        // Spawned, Destroyed, Shown and Hidden are per-entity lifecycle/visibility events (tapped with `with <Component>`
        // for [On<T>, Local] on a class, or untargeted for plain-C# PurrEvents.Subscribe). EarlySpawned, Enabled, Disabled,
        // Connected, Disconnected and Forgotten are refused for [On<T>, Local] / Subscribe.
        static readonly HashSet<string> EmbeddedEvents = new HashSet<string>
        {
            "PlayerJoined", "PlayerLeft", "Spawned", "Destroyed", "Shown", "Hidden", "Loaded", "Listed"
        };

        static readonly HashSet<string> EntityLifecycleEvents = new HashSet<string>
        {
            "Spawned", "Destroyed", "Shown", "Hidden"
        };

        // Plain-C# event subscription methods (PurrEvents.Subscribe/Unsubscribe, SimulatedIdentity.Subscribe/Unsubscribe):
        // allowed in plain C#, [View], [On<T>, Local], and View(() => ...); refused inside simulated code.
        internal static bool IsPlainSubscriptionMethod(IMethodSymbol method)
        {
            if (method == null)
                return false;
            var original = (method.ReducedFrom ?? method).OriginalDefinition;
            return (original.Name == "Subscribe" || original.Name == "Unsubscribe")
                && (IsPurr(original.ContainingType, "PurrEvents") || IsIdentityBase(original.ContainingType));
        }

        // Whether it's PurrEvents' own on one `.purr` component of Unity's (`target.Subscribe<Hit>(Flash)`), which hears what
        // is sent to its entity
        static bool OnPurrComponent(IMethodSymbol method) => method.ReducedFrom != null || method.IsExtensionMethod;

        // Where Unity's plain C# has the types of the .purr files that are classes to it: components, singletons, events, commands
        const string AuthoringSpace = "PurrNet.Cheetah.Authoring";

        // The component of a .purr file that a class of Unity's Add Component menu is, `Duel.Player`; null for every other class
        static string PurrComponentName(ITypeSymbol type)
        {
            const string space = AuthoringSpace;
            string within = type is INamedTypeSymbol && type.TypeKind == TypeKind.Class ? type.ContainingNamespace?.ToDisplayString() : null;
            return within == null || !NamespaceUnder(type.ContainingNamespace, space) || type.BaseType?.Name != "PurrComponent" ? null
                : within.Length == space.Length ? type.Name : within.Substring(space.Length + 1) + "." + type.Name;
        }

        void PlainEntry(MethodDeclarationSyntax syntax, IMethodSymbol m)
        {
            if (m.IsStatic)
            {
                StaticPlainEntry(syntax, m);
                return;
            }
            var view = new PlainView { Method = m, Syntax = syntax, Heard = Has(m, "On"), Changed = Has(m, "OnChanged") };
            string kind = ViewKind(m);
            if (m.ReturnsVoid == m.IsAsync)
            {
                Report(syntax.ReturnType, "PCS0553", $"`{m.Name}` is {kind}, so it returns `void`, or waits as `async PurrTask {m.Name}(...)`.");
                return;
            }
            OnChangedInfo changedInfo = null;
            if (view.Changed)
            {
                changedInfo = ResolveOnChanged(syntax, m, report: true);
                if (changedInfo == null)
                    return;
                view.ChangedEvent = changedInfo.PurrEventName;
                view.Verified = Has(m, "Verified");
            }
            INamedTypeSymbol heardType = view.Heard ? OnEventType(m) : null;
            if (view.Heard)
            {
                if (heardType == null)
                {
                    Report(syntax.Identifier, "PCS0553", $"Name the event that `{m.Name}` hears: `[On<Damage>, Local] void {m.Name}(Damage d)`.");
                    return;
                }
                if (IsPurrApi(heardType) && !EmbeddedEvents.Contains(heardType.Name) && !PlainTouch(syntax, m, heardType)) // A touch's: Touches
                {
                    // Enabled/Disabled (and EarlySpawned) are Unity's own lifecycle messages, run each time: the runner
                    // keeps an object that stops showing an entity (its pool, a scene's hidden) and shows another through
                    // it, so Awake, Start and OnDestroy would not run again (PurrRunner.cs, Release and MakeFrom).
                    // For match-level spawn/destroy/show/hide, use Events.Spawned, Destroyed, Shown or Hidden.
                    Report(syntax.Identifier, "PCS0553", heardType.Name is "EarlySpawned" or "Enabled"
                        ? $"{char.ToUpperInvariant(kind[0])}{kind.Substring(1)} can't hear `Events.{heardType.Name}`. Use Unity's own `void OnEnable()`, with no attribute"
                          + (heardType.Name == "EarlySpawned" ? ", or hear `Events.Spawned` (spawned) or `Events.Shown` (spawned or joined late)." : ".")
                        : heardType.Name == "Disabled"
                        ? $"{char.ToUpperInvariant(kind[0])}{kind.Substring(1)} can't hear `Events.Disabled`. Use Unity's own `void OnDisable()`, with no attribute."
                        : $"`Events.{heardType.Name}` needs a static method: `[On<Events.{heardType.Name}>, Local] static void {m.Name}(Events.{heardType.Name} e, ref Hud hud)`.");
                    return;
                }
                view.Event = heardType;
                view.Verified = Has(m, "Verified");
                if (TouchHeard(heardType) == VelocityComputed && (view.Verified || m.Parameters.Any(p => Has(p, "Verified"))))
                {
                    Report(syntax.Identifier, "PCS0553", $"`{m.Name}` runs every frame, as this machine shows the match, so there is nothing confirmed to wait for. Remove [Verified].");
                    return;
                }
            }
            for (int i = 0; i < m.Parameters.Length; i++)
            {
                var p = m.Parameters[i];
                var at = syntax.ParameterList.Parameters[i];
                string by = p.RefKind == RefKind.In ? "in " : "";
                if (view.Changed && changedInfo != null)
                {
                    int vpIdx = changedInfo.ValueParams.FindIndex(vp => Same(vp, p));
                    if (vpIdx >= 0)
                    {
                        string role = changedInfo.ValueParams.Count == 1 ? "changed_new" : (vpIdx == 0 ? "changed_old" : "changed_new");
                        view.Takes.Add(by + role);
                        continue;
                    }
                }
                if (view.Heard && i == 0 && IsEvent(p.Type))
                {
                    if (!Same(p.Type, heardType) || p.RefKind == RefKind.Ref || p.RefKind == RefKind.Out)
                    {
                        Report(at, "PCS0553", $"`{m.Name}` hears `{EventDisplay(heardType)}`, so its event parameter must be `{EventDisplay(heardType)} {p.Name}`, by value or `in`.");
                        return;
                    }
                    view.Verified |= Has(p, "Verified");
                    view.Takes.Add(by + "event");
                    continue;
                }
                string what = null;
                if (p.RefKind == RefKind.None || p.RefKind == RefKind.In)
                {
                    if (IsIdentity(p.Type))
                        what = "identity";
                    else if (p.Type is INamedTypeSymbol named && IsEntityType(named))
                        what = "entity";
                    else if (IsViewOwn(p.Type))
                        what = "own";
                    else if (p.Type.IsValueType && IsComponent(p.Type) && !Has(p, "Previous"))
                        what = Has(p, "Verified") ? "verified component" : "component";
                    else if (p.Type.IsValueType && IsSingleton(p.Type) && !Has(p, "Previous"))
                        what = Has(p, "Verified") ? "verified singleton" : "singleton";
                    if (what != null && Has(p, "Verified") && !what.StartsWith("verified ", StringComparison.Ordinal))
                        what = null;
                }
                if (what == null)
                {
                    Report(at, "PCS0553", ViewParameterError(p, m));
                    return;
                }
                view.Takes.Add(by + what);
            }
            if (!OwnUnchanged(syntax, m) || !PlainViewBody(syntax, m, kind))
                return;
            if (view.Changed)
            {
                EmbedTap(view.ChangedEvent, view.Verified, Qualified(m.ContainingType));
            }
            else if (view.Heard)
            {
                if (IsPurrApi(view.Event) && EmbeddedEvents.Contains(view.Event.Name))
                    EmbedTap(view.Event.Name, view.Verified, EntityLifecycleEvents.Contains(view.Event.Name) ? Qualified(m.ContainingType) : null);
                else
                    EmbedNote(heardType);
                if (TouchHeard(view.Event) != VelocityComputed) // (every frame's, with what the frame shows)
                    HeardNow(syntax, m, view);
            }
            plainViews.Add(view);
        }

        // A static [View]: plain C# that Unity's runner calls, as a static [Simulate] or a [View, Native] is handed what it
        // takes: once a frame where it takes only singletons, and once for each entity that has what it names (its
        // components, a simulated class, [With] and [Without], [WithOwnership]), which filter as they do there. What it
        // can't be handed is what no view can (a write of the match's own state), or what plain C# isn't shown yet.
        void StaticPlainEntry(MethodDeclarationSyntax syntax, IMethodSymbol m)
        {
            string kind = "a static [View]";
            if (m.ReturnsVoid == m.IsAsync)
            {
                Report(syntax.ReturnType, "PCS0553", $"`{m.Name}` is {kind}, so it returns `void`, or waits as `static async PurrTask {m.Name}(...)`.");
                return;
            }
            if (m.IsGenericMethod || m.ContainingType.IsGenericType)
            {
                Report(syntax.Identifier, "PCS0553", $"`{m.Name}` is {kind}, so it can't have type parameters. Name the types it works on.");
                return;
            }
            var view = new PlainView { Method = m, Syntax = syntax };
            // [With] and [Without], as a static [Simulate]'s: a component (a scene's is one) or a simulated class
            foreach (var word in new[] { "With", "Without" })
            {
                foreach (var a in Attributes(m, word))
                {
                    var t = a.AttributeClass.IsGenericType ? a.AttributeClass.TypeArguments[0] as INamedTypeSymbol
                        : a.ConstructorArguments.Length == 1 ? a.ConstructorArguments[0].Value as INamedTypeSymbol : null;
                    if (t == null)
                        continue;
                    if (IsGodotHost && !IsIdentity(t))
                    {
                        Report(a.ApplicationSyntaxReference.GetSyntax(), "PCS0553", $"Godot [View] filters need a simulated node. Use [View, Native] to filter by `{t.Name}`.");
                        return;
                    }
                    if (!IsComponent(t) && !Implements(t, "IScene") && !IsIdentity(t))
                    {
                        Report(a.ApplicationSyntaxReference.GetSyntax(), "PCS0014", $"[{word}] needs a component, a scene or a simulated class, and `{t.Name}` is none of those. A component is a struct that implements IComponent.");
                        return;
                    }
                    if (a.NamedArguments.Any(n => n.Key == "Local" && n.Value.Value is bool b && b))
                    {
                        Report(a.ApplicationSyntaxReference.GetSyntax(), "PCS0553", $"[{word}<{t.Name}>(Local = true)] needs a native view: `[View, Native] static void {m.Name}(...)`.");
                        return;
                    }
                    (word == "With" ? view.With : view.Without).Add(t);
                }
            }
            if (Has(m, "WithOwnership")) view.Owned = true;
            if (Has(m, "WithoutOwnership")) view.Owned = false;
            for (int i = 0; i < m.Parameters.Length; i++)
            {
                var p = m.Parameters[i];
                var at = syntax.ParameterList.Parameters[i];
                if (IsGodotHost && (!IsIdentity(p.Type) && !(p.Type is INamedTypeSymbol entity && IsEntityType(entity))
                    || IsGodotNodeBase(p.Type) || Has(p, "Verified")))
                {
                    Report(at, "PCS0553", $"Godot [View] cannot bind `{p.Type.Name} {p.Name}`. Pass a concrete simulated node or use [View, Native] for data.");
                    return;
                }
                string by = p.RefKind == RefKind.In ? "in " : p.RefKind == RefKind.Ref ? "ref " : "";
                string why = null, what = null;
                if (Has(p, "Verified"))
                {
                    // What the server confirmed, read from the frame's confirmed packet: never written back
                    if (p.RefKind == RefKind.Ref || p.RefKind == RefKind.Out)
                        why = $"`[Verified] {p.Type.Name}` is read-only. Use `[Verified] in {p.Type.Name} {p.Name}`.";
                    else if (p.Type.IsValueType && IsComponent(p.Type))
                        what = "verified component";
                    else if (p.Type.IsValueType && IsSingleton(p.Type))
                        what = "verified singleton";
                    else
                        why = IsIdentity(p.Type)
                            ? $"[Verified] doesn't work on the simulated class `{p.Type.Name}`. Take a component as well: `[Verified] in Health health`."
                            : $"[Verified] needs a component or a singleton, and `{p.Type.Name}` is neither.";
                }
                else if (p.RefKind == RefKind.Out)
                    why = $"`{p.Name}` can't be `out` in a view. Keep the result in a [Local] field.";
                else if (p.RefKind == RefKind.Ref)
                {
                    // This machine's own singleton, or a match singleton's [Local] fields, are written back as plain C#
                    // writes them (PurrRunner.Set); the match's own fields no view changes
                    bool local = p.Type.IsValueType && IsSingleton(p.Type)
                        && (Has(p.Type, "Local") || p.Type.GetMembers().OfType<IFieldSymbol>().Any(f => !f.IsStatic && Has(f, "Local")));
                    var written = local ? MatchFieldWritten(syntax, p) : null;
                    if (local && written == null)
                        what = "singleton";
                    else
                        why = written != null
                            ? $"A view can't change `{written}`, which belongs to the match. Keep the result in a [Local] field of `{p.Type.Name}`, or in this machine's own singleton (`[Local] struct Hud : ISingleton`)."
                            : $"A view can't change `{p.Type.Name}`, which belongs to the match. Use `in`, and keep the result in a [Local] field or this machine's own singleton (`[Local] struct Hud : ISingleton`).";
                }
                else if (IsIdentity(p.Type))
                    what = "identity";
                else if (p.Type is INamedTypeSymbol named && IsEntityType(named))
                    what = "entity";
                else if (IsViewOwn(p.Type))
                    what = "own";
                else if (p.Type.IsValueType && IsComponent(p.Type))
                    what = "component";
                else if (p.Type.IsValueType && IsSingleton(p.Type))
                    what = "singleton";
                if (what == null)
                {
                    Report(at, "PCS0553", why ?? ViewParameterError(p, m));
                    return;
                }
                if (what == "component" || what == "verified component" || what == "identity" || what == "own")
                    view.Each = true;
                view.Takes.Add(by + what);
            }
            if (view.With.Count > 0)
                view.Each = true;
            // An entity handle or exclusion alone supplies no rows to iterate.
            if (!view.Each && (view.Takes.Any(t => t == "entity" || t == "in entity") || view.Without.Count > 0 || view.Owned != null))
            {
                Report(syntax.Identifier, "PCS0553", $"`{m.Name}` doesn't say which entities it runs for. Add a component (`in Health health`), a simulated class (`Enemy enemy`) or [With<Health>].");
                return;
            }
            if (!OwnUnchanged(syntax, m) || !PlainViewBody(syntax, m, kind))
                return;
            foreach (var t in view.With.Concat(view.Without).Where(t => !IsIdentity(t)))
                Reach(t);
            staticViews.Add(view);
        }

        // What of a match singleton `p` with [Local] fields the view writes that isn't one (`score.points`, or `score`
        // whole): null for none, and for this machine's own singleton, all of which is its own
        string MatchFieldWritten(MethodDeclarationSyntax syntax, IParameterSymbol p)
        {
            if (Has(p.Type, "Local"))
                return null;
            var model = ModelOf(syntax.SyntaxTree);
            foreach (var target in Writes(syntax))
            {
                ExpressionSyntax e = Strip(target), below = null;
                while (e is MemberAccessExpressionSyntax member)
                {
                    below = e;
                    e = Strip(member.Expression);
                }
                if (!(e is IdentifierNameSyntax root) || !SymbolEqualityComparer.Default.Equals(model.GetSymbolInfo(root).Symbol, p))
                    continue;
                if (below == null)
                    return p.Name; // The whole of it
                // `below` is the field under the singleton: `score.board.x` writes `board`
                if (model.GetSymbolInfo(below).Symbol is IFieldSymbol field && !Has(field, "Local"))
                    return p.Name + "." + field.Name;
            }
            return null;
        }

        // The static [View]s Unity's runner calls, for `<assembly>.identities.json`: each its class, as metadata names
        // it, its method, what it takes, and whether it runs for each entity, with its filters
        string StaticViewsKey(Func<string, string> path)
        {
            if (staticViews.Count == 0)
                return "";
            string Names(List<INamedTypeSymbol> types) => "[" + string.Join(", ", types.Select(t => Json(MetadataName(t)))) + "]";
            return ",\n  \"staticViews\": [" + string.Join(",", staticViews.Select(v =>
                "\n    { \"class\": " + Json(MetadataName(v.Method.ContainingType)) + ", \"method\": " + Json(v.Method.Name)
                + ", \"takes\": [" + string.Join(", ", v.Takes.Select(Json)) + "]"
                + (v.Each ? ", \"each\": true" : "")
                + (v.With.Count > 0 ? ", \"with\": " + Names(v.With) : "")
                + (v.Without.Count > 0 ? ", \"without\": " + Names(v.Without) : "")
                + (v.Owned != null ? ", \"owned\": " + (v.Owned == true ? "true" : "false") : "")
                + PassFacts(v.Method)
                + ", \"file\": " + Json(path(v.Syntax.SyntaxTree.FilePath))
                + ", \"line\": " + (v.Syntax.Identifier.GetLocation().GetLineSpan().StartLinePosition.Line + 1).ToString(CultureInfo.InvariantCulture) + " }")) + "\n  ]";
        }

        // The package's components a [View] or an [On<T>, Local] of a class is handed from its object: what plain C# reads
        // the match's body, character and animator through (Unity's own CharacterController the match doesn't move)
        static bool IsViewOwn(ITypeSymbol type) =>
            type != null && type.TypeKind == TypeKind.Class && IsKeptBody(type) && (!IsCharacterController(type) || IsPurrController(type));

        // A body the view is handed is read: a property set or a call that returns nothing (`rb.AddForce(...)`,
        // `rb.velocity = ...`) changes the match's body, which plain C# can't, and is said where it is written. (A
        // PurrAnimator's setters are this machine's own in a [View]; so is a wheel's mesh,
        // and `wheel.GetWorldPose(out p, out r)` returns nothing and only reads; a controller's `Move` says what it met, and an
        // agent's `SetDestination` whether it can go)
        bool OwnUnchanged(MethodDeclarationSyntax syntax, IMethodSymbol m)
        {
            var bodies = m.Parameters.Where(p => IsViewOwn(p.Type) && !IsPurrAnimator(p.Type)
                || IsGodotHost && (IsGodot3DBody(p.Type) || IsGodot2DBody(p.Type))).ToList();
            if (bodies.Count == 0)
                return true;
            var model = ModelOf(syntax.SyntaxTree);
            foreach (var node in syntax.DescendantNodes())
            {
                ExpressionSyntax target = node switch
                {
                    AssignmentExpressionSyntax set => set.Left,
                    InvocationExpressionSyntax call when model.GetSymbolInfo(call).Symbol is IMethodSymbol called
                        && (IsPurrController(called.ContainingType) || TellsAgent(called) || called.ReturnsVoid && (!IsWheel(called.ContainingType) || ChangesWheel(called))) => call.Expression,
                    _ => null,
                };
                if (!(Strip(target) is MemberAccessExpressionSyntax member) || member.Name.Identifier.Text == "wheelMesh" || !(model.GetSymbolInfo(Strip(member.Expression)).Symbol is IParameterSymbol p)
                    || !bodies.Any(b => SymbolEqualityComparer.Default.Equals(b, p)))
                    continue;
                if (IsGodotHost && !IsAgent(p.Type) && (node is InvocationExpressionSyntax
                    ? !(member.Name.Identifier.Text is "ApplyCentralImpulse" or "ApplyImpulse" or "ApplyTorqueImpulse"
                        or "ApplyCentralForce" or "ApplyForce" or "ApplyTorque" or "MoveAndSlide" or "SetCollisionLayerValue" or "SetCollisionMaskValue")
                    : !(member.Name.Identifier.Text is "LinearVelocity" or "AngularVelocity" or "Velocity" or "Position"
                        or "GlobalPosition" or "Rotation" or "RotationDegrees" or "GlobalRotation" or "GlobalRotationDegrees" or "Quaternion" or "CollisionLayer" or "CollisionMask" or "Monitoring"
                        or "ConstantLinearVelocity" or "ConstantAngularVelocity")))
                    continue;
                Report(node, "PCS0553", $"`{Brief(node)}` changes the match's {KeptNoun(p.Type)}, which a view can't do. Move it to a [Simulate] method (`[Simulate] void Tick({p.Type.Name} {p.Name})`), or send a [Command].");
                return false;
            }
            return true;
        }

        static string ViewParameterError(IParameterSymbol p, IMethodSymbol method)
        {
            if (p.RefKind == RefKind.Out || p.RefKind == RefKind.Ref)
                return $"`{p.Name}` can't be `{(p.RefKind == RefKind.Out ? "out" : "ref")}` in a view. Use `in`, and keep the result in a [Local] field.";
            if (Has(p, "Verified"))
                return $"[Verified] needs a component or a singleton, and `{p.Type.Name}` is neither. Use one, like `[Verified] in Score score`.";
            if (Has(p, "Previous"))
                return $"[Previous] needs a native view. Remove it from `{p.Name}`, or use a static [View, Native] method.";
            if (IsCharacterController(p.Type))
                return $"`{p.Type.Name} {p.Name}` is Unity's own here, not the simulated one. Put a PurrCharacterController on the object instead, and take `PurrCharacterController {p.Name}`.";
            return $"`{method.Name}` can't take `{p.Type.Name} {p.Name}`. Use a component or a singleton, by value or `in`, or make it a static [View, Native] method.";
        }

        static bool IsEntityType(INamedTypeSymbol type) => type.Name == "Entity" && type.ContainingNamespace?.ToDisplayString() == "PurrNet.Cheetah";

        // What the body asks of the simulation that plain C# can't: a send, a spawn, a change of an entity; and what
        // would leave Unity's objects other than the match has them (UnityChange). A write of the simulation's field is
        // said where every plain method's is (Plain, PlainWrites).
        bool PlainViewBody(MethodDeclarationSyntax syntax, IMethodSymbol m, string kind)
        {
            var model = ModelOf(syntax.SyntaxTree);
            foreach (var node in syntax.DescendantNodes())
            {
                // A scene change of Godot's, which would be this machine's alone (Godot.Scenes)
                if (node is InvocationExpressionSyntax sceneCall && GodotSceneChangeHere(sceneCall, model.GetSymbolInfo(sceneCall).Symbol as IMethodSymbol, kind) is string scene)
                {
                    Report(node, "PGC0009", scene);
                    return false;
                }
                if ((node is InvocationExpressionSyntax || node is AssignmentExpressionSyntax) && UnityChange(node, model, kind) is string unity)
                {
                    Report(node, "PCS0553", unity);
                    viewChangesSaid.Add(node);
                    return false;
                }
                // An IK goal set in an [On<T>, Local] method, which runs once: a [View]'s is this machine's own (Unity.Animator)
                if (node is InvocationExpressionSyntax set && AnimatorIKLocal(set, model, ViewKind(m), Has(m, "View")) is string ik)
                {
                    Report(node, "PCS0533", ik);
                    return false;
                }
                if ((node is MemberAccessExpressionSyntax || node is IdentifierNameSyntax id && !(id.Parent is MemberAccessExpressionSyntax ma && ma.Name == id))
                    && node is ExpressionSyntax clockExpr && IsMatchClock(model.GetSymbolInfo(clockExpr).Symbol))
                {
                    var clock = model.GetSymbolInfo(clockExpr).Symbol;
                    // Godot's `Match` hands plain C# the clock of the tick this machine shows (PurrGodotBridge)
                    if (IsGodotHost && !IsWritten(clockExpr))
                        continue;
                    if (IsWritten(clockExpr))
                        Report(clockExpr, "PCS0553", $"A view can't set `Match.{clock.Name}`. Set it in a [Simulate], [On<T>] or [Command] method. To change only this machine's time, use `{(IsGodotHost ? "Engine.TimeScale" : "Time.timeScale")}`.");
                    else
                    {
                        string localClock = MatchTimeCounterparts.Contains(clock.Name) ? $"`Time.{clock.Name}`" : "`Time.deltaTime` / `Time.time`";
                        Report(clockExpr, "PCS0553", $"`Match.{clock.Name}` isn't available in a view. For frame time use {localClock}. For tick time add the parameter `in PurrNet.Cheetah.Builtins.Time time`, or use a static [View, Native] method.");
                    }
                    return false;
                }
                if (!(node is InvocationExpressionSyntax call) || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol called))
                    continue;
                var original = (called.ReducedFrom ?? called).OriginalDefinition;
                if (original.MethodKind == MethodKind.DelegateInvoke || !(IsIdentityBase(original.ContainingType) || IsPurrApi(original)))
                    continue;
                bool local = original.ContainingType.Name == "Local" || original.ContainingType.Name == "EntityOperations" && original.Parameters.Length > 0 && original.Parameters[0].Type.Name == "LocalEntity";
                string change = original.Name switch
                {
                    "Finish" when IsMatchFinish(original) => "ends the match for everyone",
                    "Send" => "sends a match event",
                    "Spawn" => local ? "makes a local entity" : "makes an entity",
                    "AddComponent" or "RemoveComponent" => "changes the entity",
                    "SetGround" or "SetObstacle" or "RemoveObstacle" or "SetLinks" when IsPutOnObject(original) => "changes the entity",
                    "GiveOwnership" or "RemoveOwnership" => "changes the entity's owner",
                    "Add" or "Remove" when original.ContainingType.Name == "EntityOperations" => local ? "changes a local entity" : "changes an entity",
                    "Destroy" when original.Parameters.Length == 1 && original.Parameters[0].Type is INamedTypeSymbol t && IsEntityType(t) => "destroys an entity",
                    // A component struct's is this frame's rows, read in plain C#
                    "FindAll" when !(called.TypeArguments.Length == 1 && called.TypeArguments[0].IsValueType) => "loops over simulated entities",
                    _ => null,
                };
                if (change == null)
                    continue;
                // A [ViewCall] is called from the simulation's code, which does this itself (Identity.ViewCall)
                if (IsCalledView(m))
                {
                    Report(call, "PCS0553", $"`{Brief(call)}` {change}, which a [ViewCall] method can't do. Do it in simulated code, before the call of `{m.Name}`.");
                    return false;
                }
                // What makes it the simulation's local code: [Native] on a static view, a static one taking the class
                string mark = Has(m, "View") || !Has(m, "On") ? "[View, Native]" : $"[On<{EventDisplay(OnEventType(m))}>, Local]";
                string sought = called.TypeArguments.FirstOrDefault()?.Name;
                Report(call, "PCS0553", $"`{Brief(call)}` {change}, which {(m.IsStatic ? "a static [View]" : ViewKind(m))} can't do. "
                    + (local
                        ? (m.IsStatic ? $"Add [Native]: `[View, Native] static void {m.Name}(...)`." : $"Make it static: `{mark} static void {m.Name}({m.ContainingType.Name} {Lower(m.ContainingType.Name)}, ...)`.")
                        : original.Name == "FindAll"
                        ? (m.IsStatic ? $"Take the class as a parameter to run for each object (`[View] static void {m.Name}({sought ?? "T"} {Camel(sought ?? "t")}, ...)`), or add [Native]: `[View, Native] static void {m.Name}(...)`."
                            : $"Make it static: `{mark} static void {m.Name}(Query<...> ...)`.")
                        : "Move it to a [Simulate], [On<T>] or [Command] method."));
                return false;
            }
            return true;
        }

        // The lines a [View] or an [On<T>, Local] was refused for (UnityChange), which are said once (PlainCalls)
        readonly HashSet<SyntaxNode> viewChangesSaid = new HashSet<SyntaxNode>();

        // A Transform's places, and its calls that move it or change what it is under
        static readonly HashSet<string> TransformPlaces = new HashSet<string> { "position", "localPosition", "rotation", "localRotation", "eulerAngles", "localEulerAngles", "localScale", "parent", "forward", "up", "right" };
        static readonly HashSet<string> TransformMoves = new HashSet<string> { "Translate", "Rotate", "RotateAround", "LookAt", "SetPositionAndRotation", "SetLocalPositionAndRotation", "SetParent", "SetAsFirstSibling", "SetAsLastSibling", "SetSiblingIndex", "DetachChildren" };

        // What in a class's [View] or [On<T>, Local] would leave Unity's objects other than the match has them, with what to
        // write: a simulated object turned on or off (`gameObject.SetActive(false)`) or moved (`transform.position = ...`,
        // `other.transform.Rotate(...)`), a simulated class turned on or off (`enabled = false`), an object made from a
        // prefab of the simulation's (`Instantiate(enemyPrefab)`). Each is the match's, which Unity's runner writes
        // from it: an object of Unity's own that only shows is this machine's to change (SimulatedObject).
        // A lambda of View's says it too (Identity.View, ViewLine), with where to do it instead: `simulation`.
        string UnityChange(SyntaxNode node, CachedModel model, string view, string simulation = "a [Simulate], [On<T>] or [Command] method")
        {
            if (node is AssignmentExpressionSyntax set)
            {
                if (EnabledOf(set.Left, model) is INamedTypeSymbol script)
                    return $"`{Brief(set)}` turns the simulated `{script.Name}` on or off, which {view} can't do. Put it in {simulation}.";
                // An agent's, an obstacle's or a link's setting, through a field (one handed to the view is OwnUnchanged's)
                if (AgentHeld(set.Left) is INamedTypeSymbol agent
                    && (!IsTiles(agent) || Strip(set.Left) is MemberAccessExpressionSyntax its && TileMaps[agent.Name].Sets.ContainsKey(its.Name.Identifier.ValueText))) // (its color is the view's to set)
                    return $"`{Brief(set)}` changes the match's {KeptNoun(agent)}, which {view} can't do. Put it in {simulation}.";
                if (Strip(set.Left) is MemberAccessExpressionSyntax place && TransformPlaces.Contains(place.Name.Identifier.ValueText)
                    && model.GetSymbolInfo(place).Symbol is IPropertySymbol placed && IsUnity(placed.ContainingType) && placed.ContainingType.Name == "Transform" && SimulatedObject(place.Expression, model))
                    return Moved(set);
                return null;
            }
            var call = (InvocationExpressionSyntax)node;
            if (!(model.GetSymbolInfo(call).Symbol is IMethodSymbol called))
                return null;
            var method = (called.ReducedFrom ?? called).OriginalDefinition;
            // The cells of a Tilemap of the match's, through a field (Unity.Tilemaps)
            if (IsTilemap(method.ContainingType) && TileMaps["Tilemap"] is AgentWords tiles && tiles.Calls.ContainsKey(method.Name) && !tiles.Asks.Contains(method.Name)
                && ReceiverOf(call) is ExpressionSyntax map && model.GetSymbolInfo(Strip(map)).Symbol is IFieldSymbol cells && IsIdentity(cells.ContainingType) && FieldKind(cells) == "state")
                return $"`{Brief(call)}` changes the match's tilemap, which {view} can't do. Put it in {simulation}. For tiles that only show, use a Tilemap of their own.";
            if (TellsAgent(method) && AgentHeld(call.Expression) is INamedTypeSymbol told)
                return $"`{Brief(call)}` changes the match's {KeptNoun(told)}, which {view} can't do. Put it in {simulation}.";
            // A load of the match's scenes, which would be this machine's alone (Identity.Scenes)
            if (IsSceneLoad(method))
                return $"`{Brief(call)}` would change the scenes on this machine only, and {view} can't change the match's. Put it in {simulation}, or call a [Command] whose body loads it.";
            if (method.Name == "SetActive" && IsActiveMember(method) && SimulatedObject(ReceiverOf(call), model))
                return $"`{Brief(call)}` turns a simulated object on or off, which {view} can't do. Put it in {simulation}, or use an object that only shows (`public GameObject panel;`).";
            // ...or a method of the game's that does (Identity.Active.Helpers)
            if (TurnBelow(call, model) is TurnFound below)
                return $"`{Brief(call)}` turns a simulated object on or off (`{below.Written}`), which {view} can't do. Put it in {simulation}, or use an object that only shows (`public GameObject panel;`).";
            if (TransformMoves.Contains(method.Name) && IsUnity(method.ContainingType) && method.ContainingType.Name == "Transform" && SimulatedObject(ReceiverOf(call), model))
                return Moved(call);
            // (a [ViewCall]'s is said with where to do it instead: PlainDestroys; a `View(...)`'s of Unity's with its other
            // calls of the simulation's: SimulationCalls)
            if (view != "a [ViewCall] method" && (IsGodotHost || view != "`View(...)`") && DestroyedBy(call, model) is string gone)
                return $"`{Brief(WholeCall(call))}` destroys {gone}, which {view} can't do. Put it in {simulation}.";
            // Godot's `Crate.Instantiate<Crate>()`, whose node would be this machine's alone: as one kept in a [Local] field
            // is meant to be (`preview = Crate.Instantiate<Crate>()`)
            if (method.Name == "Instantiate" && IsGodotPackedScene(method.ContainingType))
            {
                var made = call.Parent is BinaryExpressionSyntax cast && cast.IsKind(SyntaxKind.AsExpression) ? model.GetTypeInfo(cast).Type
                    : call.Parent is CastExpressionSyntax typed ? model.GetTypeInfo(typed).Type : called.ReturnType;
                SyntaxNode value = call;
                while (value.Parent is ParenthesizedExpressionSyntax or CastExpressionSyntax || value.Parent is BinaryExpressionSyntax { RawKind: (int)SyntaxKind.AsExpression })
                    value = value.Parent;
                if (value.Parent is AssignmentExpressionSyntax { RawKind: (int)SyntaxKind.SimpleAssignmentExpression or (int)SyntaxKind.CoalesceAssignmentExpression } kept && kept.Right == value
                    && model.GetSymbolInfo(Strip(kept.Left)).Symbol is ISymbol here && Has(here, "Local"))
                    return null;
                if (IsIdentity(made))
                    return $"`{Brief(call)}` makes a simulated scene (`{Describe(made)}` is a simulated class), which {view} can't do. Put it in {simulation}, or use a scene with no simulated class.";
                // (a `View(...)`'s is said with the other values it reads: Identity.Shown)
                return view == "`View(...)`" ? null : Sources(ReceiverOf(call), model).Where(GodotSceneChanged).Select(scene => GodotSceneChangedWords(scene, view)).FirstOrDefault();
            }
            if (method.Name == "Instantiate" && IsMaking(method) && call.ArgumentList.Arguments.Count > 0)
            {
                var given = Strip(call.ArgumentList.Arguments[0].Expression);
                var type = model.GetTypeInfo(given).Type;
                string what = IsIdentity(type) ? $"`{Describe(type)}` is a simulated class"
                    : IsPrefabValue(given, model) ? $"simulated code spawns `{given}`"
                    : SimulatedObject(given, model) ? $"`{given}` is a simulated object"
                    : null;
                if (what != null)
                    return $"`{Brief(call)}` spawns a simulated prefab ({what}), which {view} can't do. Put it in {simulation}, or use a prefab with no simulated class.";
            }
            return null;

            // The agent, the obstacle or the link of the match's that a field of a simulated class names, whose member this is
            INamedTypeSymbol AgentHeld(ExpressionSyntax written) =>
                Strip(written) is MemberAccessExpressionSyntax its && model.GetSymbolInfo(its).Symbol is ISymbol member && (member is IMethodSymbol ? member.ContainingType : AgentTypeOf(its, member, model)) is INamedTypeSymbol type
                    && model.GetSymbolInfo(Strip(its.Expression)).Symbol is IFieldSymbol held && IsIdentity(held.ContainingType) && FieldKind(held) == "state" ? type : null;

            string Moved(SyntaxNode at) =>
                $"`{Brief(at)}` moves a simulated object, which {view} can't do. Put it in {simulation}, or move a child that only shows (`public Transform model;`).";
        }

        // Whether plain C# names a simulated object's own GameObject or Transform: its class's (`gameObject`,
        // `transform`), another simulated class's (`other.transform`), one the simulation's code names (`lid`,
        // Identity.Objects), or one through another (`lid.gameObject`, `gameObject.transform`). One only plain C# names
        // (`public Transform model;`, a child that only shows) is Unity's own. (IsEntityValue takes any Transform as an
        // entity's, which in the simulation's code it is.)
        bool SimulatedObject(ExpressionSyntax e, CachedModel m)
        {
            e = e == null ? null : Strip(e);
            if (e == null || !IsEntityObject(m.GetTypeInfo(e).Type))
                return false;
            switch (m.GetSymbolInfo(e).Symbol)
            {
                case IPropertySymbol own when (own.Name == "gameObject" || own.Name == "transform") && IsUnity(own.ContainingType):
                    var of = ReceiverOf(e);
                    return of == null || of is ThisExpressionSyntax || of is BaseExpressionSyntax
                        ? IsIdentity(m.GetEnclosingSymbol(e.SpanStart)?.ContainingType)
                        : IsIdentity(m.GetTypeInfo(of).Type) || SimulatedObject(of, m);
                case IFieldSymbol field:
                    return objectFields.Contains(field);
                case IPropertySymbol property:
                    return objectFields.Contains(property) || HandedField(property) is IFieldSymbol handed && objectFields.Contains(handed);
            }
            return false;
        }

        // An [On<T>, Local] reads the class's fields as this frame shows them, and the event is a few ticks back by then
        // where the server confirmed it first: a hint at the first field it reads, which says to carry it (Q1, the
        // owner's: the plain reading, and this)
        void HeardNow(MethodDeclarationSyntax syntax, IMethodSymbol m, PlainView view)
        {
            var model = ModelOf(syntax.SyntaxTree);
            var read = new List<string>();
            SyntaxNode first = null;
            foreach (var name in syntax.Body?.Under<IdentifierNameSyntax>() ?? syntax.ExpressionBody?.Under<IdentifierNameSyntax>() ?? Enumerable.Empty<IdentifierNameSyntax>())
            {
                if (name.Parent is MemberAccessExpressionSyntax through && through.Name == name && !(through.Expression is ThisExpressionSyntax))
                    continue;
                if (!(model.GetSymbolInfo(name).Symbol is IFieldSymbol field) || field.IsStatic || !Same(field.ContainingType, m.ContainingType) || FieldKind(field) != "state")
                    continue;
                // A field it sets is no field it reads
                if (name.Parent is AssignmentExpressionSyntax set && set.Left == name && set.IsKind(SyntaxKind.SimpleAssignmentExpression))
                    continue;
                first ??= name;
                if (!read.Contains(field.Name))
                    read.Add(field.Name);
            }
            if (first == null)
                return;
            string these = Listed(read);
            Report(first, "PCS0925", $"`{m.Name}` may read {these} a few ticks after `{view.Event.Name}` happened. If you need the value from that moment, put it in a field of `{view.Event.Name}` and set it where the event is sent.");
        }

        // The class's methods Unity's runner calls, for `<assembly>.identities.json`
        string ViewsKey(INamedTypeSymbol type, Func<string, string> path, SyntaxTree script)
        {
            var mine = plainViews.Where(v => Same(v.Method.ContainingType, type)).ToList();
            if (mine.Count == 0)
                return "";
            return ",\n      \"views\": [" + string.Join(", ", mine.Select(v =>
                "{ \"method\": " + Json(v.Method.Name) + ", \"kind\": " + (v.Changed ? "\"changed\"" : v.Heard ? "\"heard\"" : "\"view\"")
                + (v.Changed ? ", \"event\": " + Json(v.ChangedEvent) + (v.Verified ? ", \"verified\": true" : "")
                    : v.Heard ? ", \"event\": " + Json(MetadataName((INamedTypeSymbol)v.Event)) + (v.Verified ? ", \"verified\": true" : "") : "")
                + ", \"takes\": [" + string.Join(", ", v.Takes.Select(Json)) + "]"
                + (v.Heard || v.Changed ? "" : PassFacts(v.Method))
                + (v.Syntax.SyntaxTree == script ? "" : ", \"file\": " + Json(path(v.Syntax.SyntaxTree.FilePath)))
                + ", \"line\": " + (v.Syntax.Identifier.GetLocation().GetLineSpan().StartLinePosition.Line + 1).ToString(CultureInfo.InvariantCulture) + " }")) + "]";
        }

        // The tap of one of Purr's own events a handler or plain-C# subscription hears, as it is heard or as it is
        // confirmed. Per-entity lifecycle events may carry a `with <Component>` filter so only matching entities record
        // the event; without one (e.g. PurrEvents.Subscribe<Events.Spawned>), all match entities are tapped.
        void EmbedTap(string name, bool verified, string component = null)
        {
            string asm = inProject ? ShownAssembly() + "_" : "";
            string safeName = name.Replace('<', '_').Replace('>', '_').Replace('.', '_');
            string compSuffix = string.IsNullOrEmpty(component) ? "" : "_" + component.Replace('.', '_');
            string tapName = "PurrEmbed_" + asm + safeName + compSuffix + (verified ? "_Verified" : "");
            string filter = string.IsNullOrEmpty(component) ? "" : "with " + component;
            helpers["event " + tapName] =
                $"// What purrc --embed hears for the C# that hears `{name}` on this machine ([On<T>, Local])\n"
                + $"[Embed]\nlocal event({(verified ? "verified " : "")}{name} heard) {tapName}({filter}) {{ }}\n";
        }

        // ...and that such C# hears an event of the game's own wherever in the match it's sent, which purrc --embed taps
        // already: in a split world the other regions tell this machine of the ones said here (check_embed_attribute). They
        // tell it of each event of a .purr file's with nothing said (shard_event_of_csharp), whose type is the struct
        // simulated code sends (PurrNet.Cheetah.Game) or in Unity the class plain C# hears it as (PurrNet.Cheetah.Authoring)
        void EmbedNote(INamedTypeSymbol type)
        {
            if (IsPurrApi(type) || IsGenerated(type) || NamespaceUnder(type.ContainingNamespace, AuthoringSpace) || Has(type, "Local") || TouchHeard(type) != null || type.IsGenericType || !IsEvent(type))
                return;
            string name = Qualified(type), tapName = "PurrEmbed_" + (inProject ? ShownAssembly() + "_" : "") + name.Replace("_", "__").Replace('.', '_');
            helpers["event " + tapName] =
                $"// C# of the game hears `{name}` on this machine ([On<T>, Local] or PurrEvents.Subscribe<T>)\n"
                + $"[Embed]\n{(IsDev(type) ? "dev " : "")}local event({name} heard) {tapName}() {{ }}\n";
        }

        // Every event this assembly can name, for a `PurrEvents.Subscribe<T>` whose T is only known as it runs
        void EmbedNotes()
        {
            void In(INamespaceOrTypeSymbol space)
            {
                cancel.ThrowIfCancellationRequested();
                foreach (var member in space.GetMembers())
                {
                    if (!(member is INamespaceOrTypeSymbol inner) || inner is INamedTypeSymbol named && !compilation.IsSymbolAccessibleWithin(named, compilation.Assembly)
                            && !Same(named.ContainingAssembly, compilation.Assembly))
                        continue;
                    if (inner is INamedTypeSymbol { IsValueType: true } type && IsEvent(type))
                        EmbedNote(type);
                    else
                        In(inner);
                }
            }
            In(compilation.Assembly.GlobalNamespace);
            foreach (var assembly in compilation.SourceModule.ReferencedAssemblySymbols)
            {
                if (Array.IndexOf(GameCode.PackageAssemblies, assembly.Name) < 0
                    && assembly.Modules.Any(module => module.ReferencedAssemblies.Any(r => r.Name == "PurrNet.Cheetah.Api")))
                    In(assembly.GlobalNamespace);
            }
        }

        // Plain-C# subscriptions (`PurrEvents.Subscribe<T>`, `identity.Subscribe<T>` and `component.Subscribe<T>`): emits [Embed] taps for
        // built-in Purr events so purrc --embed forwards them to the view packet, and refuses events that aren't
        // tapped (Enabled, Disabled, EarlySpawned, [Local] events, etc.). Runs across all trees even in assemblies
        // with no SimulatedIdentity classes (e.g. a UI-only assembly).
        void ScanSubscriptions()
        {
            foreach (var tree in GameTrees("Subscribe"))
            {
                var root = tree.GetRoot();
                CachedModel m = null;
                foreach (var call in root.Under<InvocationExpressionSyntax>())
                {
                    var callee = call.Expression as SimpleNameSyntax ?? (call.Expression as MemberAccessExpressionSyntax)?.Name;
                    if (callee == null || callee.Identifier.ValueText != "Subscribe")
                        continue;
                    m ??= ModelOf(tree);
                    if (!(m.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                        continue;
                    var original = (method.ReducedFrom ?? method).OriginalDefinition;
                    bool isPurrs = IsPurr(original.ContainingType, "PurrEvents"), isComponent = isPurrs && OnPurrComponent(method);
                    bool isGlobal = isPurrs && !isComponent;
                    bool isEntity = isComponent || !isGlobal && IsIdentityBase(original.ContainingType);
                    if (!isGlobal && !isEntity || method.TypeArguments.Length != 1)
                        continue;
                    // Calls inside lowered (simulated) code are refused in Lowerer.Expressions.cs; plain C# and
                    // View(() => ...) lambdas are scanned here.
                    var enclosing = m.GetEnclosingSymbol(call.SpanStart) as IMethodSymbol;
                    if (enclosing != null && lowered.Contains(enclosing.OriginalDefinition) && !InViewLambda(call, m))
                        continue;
                    if (!(method.TypeArguments[0] is INamedTypeSymbol eventType))
                    {
                        if (isGlobal)
                            EmbedNotes();
                        continue;
                    }

                    // Determine whether predicted, verified, or both taps are needed from the `verified` argument.
                    bool needPredicted = true, needVerified = false;
                    ArgumentSyntax verifiedArg = null;
                    foreach (var arg in call.ArgumentList.Arguments)
                    {
                        var param = ParameterOf(arg, method);
                        if (param?.Name == "verified")
                        {
                            verifiedArg = arg;
                            break;
                        }
                    }
                    if (verifiedArg != null)
                    {
                        var val = m.GetConstantValue(verifiedArg.Expression);
                        if (val.HasValue && val.Value is bool b)
                        {
                            needPredicted = !b;
                            needVerified = b;
                        }
                        else
                        {
                            // Runtime boolean: emit both predicted and verified taps so either value works.
                            needPredicted = true;
                            needVerified = true;
                        }
                    }

                    if (IsPurrApi(eventType))
                    {
                        if (EmbeddedEvents.Contains(eventType.Name))
                        {
                            string component = null;
                            if (isEntity && EntityLifecycleEvents.Contains(eventType.Name))
                            {
                                var receiver = isComponent && method.ReducedFrom == null
                                    ? call.ArgumentList.Arguments.FirstOrDefault(a => ParameterOf(a, method)?.Ordinal == 0)?.Expression : ReceiverOf(call);
                                INamedTypeSymbol targetType = receiver == null || receiver is ThisExpressionSyntax || receiver is BaseExpressionSyntax
                                    ? enclosing?.ContainingType
                                    : m.GetTypeInfo(receiver).Type as INamedTypeSymbol;
                                if (isComponent)
                                    component = PurrComponentName(targetType);
                                else if (targetType != null && IsIdentity(targetType))
                                    component = Qualified(targetType);
                            }
                            if (needPredicted)
                                EmbedTap(eventType.Name, false, component);
                            if (needVerified)
                                EmbedTap(eventType.Name, true, component);
                        }
                        else if (TouchHeard(eventType) == null)
                        {
                            string why = eventType.Name == "Enabled"
                                ? "`Subscribe` can't hear `Events.Enabled`. Use Unity's own `void OnEnable()`, or subscribe to `Events.Shown` or `Events.Spawned`."
                                : eventType.Name == "Disabled"
                                    ? "`Subscribe` can't hear `Events.Disabled`. Use Unity's own `void OnDisable()`, or subscribe to `Events.Hidden` or `Events.Destroyed`."
                                    : eventType.Name == "EarlySpawned"
                                        ? "`Subscribe` can't hear `Events.EarlySpawned`. Use Unity's own `void OnEnable()`, or subscribe to `Events.Spawned` (spawned) or `Events.Shown` (spawned or joined late)."
                                        : $"`Subscribe` can't hear `Events.{eventType.Name}` yet. Use a static `[On<Events.{eventType.Name}>, Local]` method.";
                            Report(call, "PCS0553", why);
                        }
                    }
                    else if (Has(eventType, "Local"))
                    {
                        Report(call, "PCS0553", $"`Subscribe` can't hear `{eventType.Name}`, because it's a `[Local]` event. Remove `[Local]` from the event, or use a static `[On<{eventType.Name}>, Local]` method.");
                    }
                    else if (isGlobal)
                    {
                        EmbedNote(eventType);
                    }
                }
            }
        }
    }
}
