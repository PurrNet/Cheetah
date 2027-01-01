// Unity's object that is off: `gameObject.SetActive(false)`,
// `activeSelf`, `activeInHierarchy`, and what an object that is off is left out of.
//
// An object that is off is an entity like any other, with every field it had, which the code still reads, changes
// and calls the methods of. Two components with no fields say it is off: UnityEngine.InactiveSelf while its own flag
// is off (`activeSelf` is false), and UnityEngine.Inactive while it is off in the scene (`activeInHierarchy` is
// false). The second is a component an entity moves for, so a [Simulate] or [View] method of an identity, which says
// `without UnityEngine.Inactive`, runs for the objects that are on and costs nothing a row for those that are off:
// the archetype decides, as for any filter. The first is [Sparse], a mark in the entity's row, as it filters nothing.
//
// The turns are written only where the assembly's simulated code turns an object off, moves one under another or asks
// whether one is off. Where it does, the facts file says `"active": true`, and the bake keeps an object saved off in the
// match, off (compiler/cli/unity_active.inc). What leaves an object that is off out is written in every assembly of a Unity
// project (`LeavesOff`), as another assembly can turn one off, and the bake keeps one saved off that a simulated field
// is set to: a filter by a component no entity has costs nothing (the C is the same). A folder's C# that turns nothing
// off has none.

using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        const string InactiveSelfComponent = "UnityEngine.InactiveSelf", InactiveComponent = "UnityEngine.Inactive";

        // An object never woken: saved off in a scene or a prefab, and not turned on since. Unity sends it no `Awake`,
        // `OnEnable` or `Start` until it is (the bake gives it the mark, compiler/cli/unity_active.inc)
        const string UnawokenComponent = "UnityEngine.Unawoken";

        // An object that is off in a game that turns none on: what Unity's messages of an assembly that turns nothing
        // off leave out. Where another assembly turns objects, they run as the object is made: this assembly's code
        // hears no turn that would send them later.
        const string DormantComponent = "UnityEngine.Dormant";

        // What a turn sends the entity, just before the change that turns it: so its handlers see it as it was
        const string EnablingEvent = "UnityEngine.Enabling", DisablingEvent = "UnityEngine.Disabling";

        // Whether the assembly's simulated code turns an object off, by a SetActive or a change of parent, or asks whether
        // one is (`Actives`)
        bool switchable;

        // Whether an object can be off where this code runs, so that it leaves them out: `switchable`, or one assembly of
        // a Unity project's
        bool LeavesOff => switchable || HearsNoTurns;

        // ...one that turns nothing off itself (Godot has no such state)
        bool HearsNoTurns => !switchable && inProject && !IsGodotHost;

        // ...and what its messages leave out there; empty for a folder's C#
        string DormantFilter => HearsNoTurns ? ", without " + DormantComponent : "";

        // In a game whose code turns nothing off, a clip may (compiler/cli/unity_clip_match.inc), which is known as the scenes
        // are baked, after the C#. So what hears such a turn is there where the bake's Purr has this word, and in any other
        // game the code is as it was
        const string ClipsTurn = "#if PACKAGE_NAMED_ClipTurns", ClipsTurnEnd = "#endif";

        bool HearsClips(string message) => HearsNoTurns && (message == "OnEnable" || message == "OnDisable");

        // ...and what it turns them: on (`SetActive(true)`), off (`SetActive(false)`), or either (a value, a new parent)
        bool turnsOn, turnsOff;

        static bool IsActiveMember(ISymbol member) =>
            member != null && (member.Name == "SetActive" || member.Name == "activeSelf" || member.Name == "activeInHierarchy")
            && member.ContainingType?.Name == "GameObject" && IsUnity(member.ContainingType);

        // Whether the code turns objects off: a `SetActive`, an `activeSelf` or an `activeInHierarchy` of an entity
        // (a GameObject the simulation keeps, Identity.Objects) in a method the simulation can reach. One of Unity's
        // own object (`gameOver.SetActive(true)`, a panel only shown lines and plain C# name) is Unity's as before,
        // and turns nothing of the match off. Once the GameObjects that are entities are known (after `Objects`).
        static readonly string[] ActiveWords = { "SetActive", "activeSelf", "activeInHierarchy", "enabled", "isActiveAndEnabled" };

        // Whether a line is in a method the simulation never runs. Asked before the line is bound, which binds all of
        // its method: most files that turn objects on are plain C#.
        static bool UnreachedMethod(SyntaxNode at, CachedModel m, HashSet<ISymbol> reached) =>
            at.Ancestors().OfType<MethodDeclarationSyntax>().FirstOrDefault() is MethodDeclarationSyntax declared && !(m.GetDeclaredSymbol(declared) is IMethodSymbol method && reached.Contains(method.OriginalDefinition));

        void Actives()
        {
            HandedAgain(); // (Identity.Active.Handed)
            var reached = ReachedOnce();
            foreach (var tree in GameTrees(ActiveWords))
            {
                bool objects = MayHave(tree, "SetActive") || MayHave(tree, "activeSelf") || MayHave(tree, "activeInHierarchy");
                bool scripts = MayHave(tree, "enabled") || MayHave(tree, "isActiveAndEnabled");
                var m = ModelOf(tree);
                if (scripts)
                    Scripts(m, reached); // ...and a script's `enabled` (Identity.Enabled)
                if (!objects)
                    continue;
                foreach (var name in m.Named("SetActive").Concat(m.Named("activeSelf")).Concat(m.Named("activeInHierarchy")).OfType<IdentifierNameSyntax>())
                {
                    // `thing.SetActive(false)`, or `thing?.SetActive(false)`
                    if (!(name.Parent is ExpressionSyntax access) || !(access is MemberBindingExpressionSyntax || access is MemberAccessExpressionSyntax of && of.Name == name)
                        || UnreachedMethod(name, m, reached) || !IsActiveMember(m.GetSymbolInfo(access).Symbol) || !IsEntityValue(ReceiverOf(access), m))
                        continue;
                    switchable = true;
                    if (name.Identifier.ValueText != "SetActive" || !(access.Parent is InvocationExpressionSyntax call) || call.Expression != access || call.ArgumentList.Arguments.Count != 1)
                        continue;
                    var known = m.GetConstantValue(call.ArgumentList.Arguments[0].Expression);
                    bool constant = known.HasValue && known.Value is bool;
                    turnsOn |= !constant || (bool)known.Value;
                    turnsOff |= !constant || !(bool)known.Value;
                }
            }
            ParentTurns(reached); // ...and what a change of parent turns (Identity.Active.Children)
            if (LeavesOff)
                InactiveUnknown(reached);
            if (!switchable)
                return;
            ChildrenTurns(reached); // Whether turns go down to what is under the object (Identity.Active.Children)
            // Unity stops every coroutine of an object turned off: each keeps a count of its stops (Identity.Stops)
            foreach (var s in stoppings.Values)
                s.TurnedOff = turnsOff;
        }

        // Whether a turn on is heard: by an [On<T>] `Awake`, `OnEnable` or `Start` of an identity's, which Unity sends
        // an object turned on (`Awake` and `Start` only the first time). The turn sends nothing where nothing hears it.
        bool EnablingHeard => turnsOn && (enablingHeard ?? (enablingHeard = MessagesHeard("Awake", "OnEnable", "Start")).Value);

        // ...and a turn off: by an [On<T>] `OnDisable`, or a class with coroutines, which Unity stops
        bool DisablingHeard => turnsOff && (disablingHeard ?? (disablingHeard = MessagesHeard("OnDisable") || IdentityTypes().Any(t => StoppingOf(t).Coroutines.Count > 0)).Value);

        bool? enablingHeard, disablingHeard;

        IEnumerable<INamedTypeSymbol> IdentityTypes()
        {
            var seen = new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default);
            foreach (var tree in GameTrees())
            {
                var m = ModelOf(tree);
                foreach (var declared in tree.Declared<ClassDeclarationSyntax>())
                    if (m.GetDeclaredSymbol(declared) is INamedTypeSymbol type && IsIdentity(type) && seen.Add(type))
                        yield return type;
            }
        }

        bool MessagesHeard(params string[] messages) =>
            IdentityTypes().Any(t => t.GetMembers().OfType<IMethodSymbol>().Any(m => !m.IsAbstract && Has(m, "On") && MessageOf(m) is string message && messages.Contains(message)));

        // ---- Turning an object off and on ----

        // `x.SetActive(false);` of an entity, or `x?.SetActive(false);`: a statement of its own, written by `ActiveStatement`.
        bool IsActiveStatement(ExpressionSyntax e) => IsEnabledStatement(e) || ParentMoved(e, out _) ||
            code != null && switchable && (e as InvocationExpressionSyntax ?? (e as ConditionalAccessExpressionSyntax)?.WhenNotNull) is InvocationExpressionSyntax call && model.GetSymbolInfo(call).Symbol is IMethodSymbol method
            && method.Name == "SetActive" && IsActiveMember(method) && call.ArgumentList.Arguments.Count == 1 && IsEntityValue(ReceiverOf(call), model);

        // The object is off from the end of the tick, as a component added is: its own flag, and its place in the
        // scene (no object is under another yet, so the two are one). Reads in the tick still see it as it was. Where
        // something hears it, the entity is sent the turn first, in the same queue: its handlers run at their turn
        // as the object then is, so `OnDisable` runs only for one that was on, and once however often it is turned.
        bool ActiveStatement(ExpressionSyntax e, int depth)
        {
            if (!IsActiveStatement(e))
                return false;
            if (IsEnabledStatement(e)) // `x.enabled = false;` (Identity.Enabled)
            {
                EnabledStatement((AssignmentExpressionSyntax)e, depth);
                return true;
            }
            if (ParentMoved(e, out var moved)) // `x.SetParent(p);`, where turns go down (Identity.Active.Children)
            {
                ParentMovedStatement(e, moved, depth);
                return true;
            }
            // `x?.SetActive(false);`: where there is an entity (Lowerer.Maybe.cs)
            if (e is ConditionalAccessExpressionSyntax asked && !localCode)
            {
                var named = Named(asked.Expression);
                if (named == null || named.Read != null)
                {
                    if (named == null)
                        RefuseAt(e, "PCS0132", $"`?.` isn't supported in this statement. Use `if ({asked.Expression} != null) ...` and replace `?.` with `.`.");
                    return true;
                }
                if (named.There != null)
                {
                    Line(depth, "if (" + named.There + ")");
                    Line(depth, "{");
                    depth += 1;
                }
                Turn((InvocationExpressionSyntax)asked.WhenNotNull, depth);
                if (named.There != null)
                    Line(depth - 1, "}");
                return true;
            }
            var call = e as InvocationExpressionSyntax ?? (InvocationExpressionSyntax)((ConditionalAccessExpressionSyntax)e).WhenNotNull;
            if (localCode)
            {
                RefuseAt(call, "PCS0510", "A [View] method can't turn an object on or off. Do it in a [Simulate], [On<T>] or [Command] method.");
                return true;
            }
            Turn(call, depth);
            return true;
        }

        void Turn(InvocationExpressionSyntax call, int depth)
        {
            string entity = On(ReceiverOf(call));
            var given = call.ArgumentList.Arguments[0].Expression;
            var known = model.GetConstantValue(given);
            bool? on = known.HasValue && known.Value is bool b ? b : (bool?)null;
            // An entity worked out by code (a call's) is worked out once, and so is one of two (`(raised ? up : down).SetActive(true)`)
            if ((on != false && EnablingHeard || on != true && DisablingHeard || childrenTurn || Strip(ReceiverOf(call)) is ConditionalExpressionSyntax) && !IsPath(entity))
            {
                string local = FreshLocal(call, "turned");
                code.Taken.Add(local);
                Line(depth, "var " + local + " = " + entity + ";");
                entity = local;
            }
            if (on.HasValue)
            {
                foreach (var line in Turned(entity, on.Value))
                    Line(depth, line);
            }
            else
            {
                var lit = Turned(entity, true);
                var unlit = Turned(entity, false);
                if (lit.Count == 1 && unlit.Count == 1)
                    Line(depth, "if (" + Expression(given) + ") " + lit[0] + " else " + unlit[0]);
                else
                {
                    Line(depth, "if (" + Expression(given) + ")");
                    Line(depth, "{");
                    foreach (var line in lit)
                        Line(depth + 1, line);
                    Line(depth, "}");
                    Line(depth, "else");
                    Line(depth, "{");
                    foreach (var line in unlit)
                        Line(depth + 1, line);
                    Line(depth, "}");
                }
            }
            // ...and where objects are under others, what is under it, and it turned on, as the tick ends (Identity.Active.Children)
            if (childrenTurn)
                Line(depth, SettleLine(entity));
        }

        // A turn's lines: what hears it is sent it, then the components come or go. Turned on, the object is woken.
        // Where objects are under others, a turn is its own flag alone, and the rest is worked out as the tick ends,
        // where whether an object above it is off is known, and an object turned off is told after what is under it,
        // as Unity's OnDisable comes after its children's (Identity.Active.Children).
        List<string> Turned(string entity, bool on)
        {
            var lines = new List<string>();
            if (childrenTurn)
            {
                lines.Add(entity + (on ? ".Remove(" : ".Add(") + InactiveSelfComponent + ");");
                return lines;
            }
            if (on ? EnablingHeard : DisablingHeard)
                lines.Add(entity + ".Send(" + (on ? EnablingEvent : DisablingEvent) + " { });");
            string bodies = string.Concat(OffComponents().Select(c => ", " + c)); // Its body out of the physics (Identity.Active.Physics)
            string held = HoldsStarts ? ", " + UnstartedComponent : ""; // Its Start held back, made off at once (Identity.Active.Pool)
            lines.Add(on ? entity + ".Remove(" + InactiveSelfComponent + ", " + InactiveComponent + ", " + UnawokenComponent + held + bodies + ");"
                : entity + ".Add(" + InactiveSelfComponent + ", " + InactiveComponent + bodies + ");");
            return lines;
        }

        static bool IsPath(string text) =>
            text.Length > 0 && (char.IsLetter(text[0]) || text[0] == '_') && text.All(c => char.IsLetterOrDigit(c) || c == '_' || c == '.');

        // `SetActive` of an entity anywhere but a statement of its own (`x?.SetActive(false)`, a lambda's value).
        string ActiveCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!switchable || method.Name != "SetActive" || !IsActiveMember(method) || !IsEntityValue(ReceiverOf(call), model))
                return null;
            return RefuseAt(call, "PCS0510", $"Call `SetActive` on its own line: `{ReceiverOf(call)}.SetActive(...);`");
        }

        // `x.activeSelf` and `x.activeInHierarchy` of an entity: whether it has the component that says it is off,
        // as the World has it (a `SetActive` earlier in the tick is seen from the next). Null for any other member.
        string ActiveProperty(ExpressionSyntax at, ISymbol symbol)
        {
            if (EnabledProperty(at) is string enabled) // ...and a script's `enabled` (Identity.Enabled)
                return enabled;
            if (!switchable || !(symbol is IPropertySymbol) || !IsActiveMember(symbol) || !(ReceiverOf(at) is ExpressionSyntax receiver) || !IsEntityValue(receiver, model))
                return null;
            return "!" + OffAsked(at, symbol.Name == "activeSelf" ? InactiveSelfComponent : InactiveComponent, receiver);
        }

        // ...and `!x.activeSelf`, which is whether it has it.
        string ActiveNegated(PrefixUnaryExpressionSyntax u)
        {
            if (!(switchable || switchedScripts.Count > 0) || !u.IsKind(SyntaxKind.LogicalNotExpression)
                || !(Strip(u.Operand) is ExpressionSyntax read && (read is MemberAccessExpressionSyntax || read is IdentifierNameSyntax))
                || !(ActiveProperty(read, model.GetSymbolInfo(read).Symbol) is string on) || !on.StartsWith("!", StringComparison.Ordinal))
                return null;
            return on.Substring(1);
        }

        // What a method's code asks for to do the above: its own entity, for a `SetActive` of it.
        void ActiveAsked(Facts f, InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (switchable && method.Name == "SetActive" && IsActiveMember(method) && SelfEntity(ReceiverOf(call), f) && IsEntityValue(ReceiverOf(call), f.Model))
                f.Entity = true;
        }

        // ...and the World, for an `activeSelf` or an `activeInHierarchy` (and its own entity, for its own).
        bool ActiveFacts(Facts f, ExpressionSyntax node, ISymbol symbol, ExpressionSyntax receiver)
        {
            if (EnabledFacts(f, node, receiver)) // ...and a script's `enabled` (Identity.Enabled)
                return true;
            if (!switchable || !(symbol is IPropertySymbol) || !IsActiveMember(symbol) || receiver == null || !IsEntityValue(receiver, f.Model))
                return false;
            if (SelfEntity(receiver, f))
                Asks(f, Access.Read);
            else
                f.World = Max(f.World, Access.Read);
            return true;
        }

        // ---- What an object that is off is left out of ----

        // An identity's [Simulate] and [View] methods: Unity runs no `Update` of an object that is off. Its messages:
        // no `Awake` or `OnEnable` of one made off (Unity sends them as it is first turned on), no `OnDisable` of one
        // destroyed off (it had one as it was turned off), and no `OnDestroy` of one never woken. A copy that hears a
        // turn on asks in its first line whether the object is off (`ActivePrelude`), with the World, as a filter on
        // the entities that can be off would have purrc say it never runs of each class nothing turns off.
        IEnumerable<string> ActiveFilters(string kind)
        {
            if (code?.Identity == null)
                yield break;
            if (LeavesOff && (kind == "system" || kind == "view"))
                yield return "without " + InactiveComponent;
            if (HearsNoTurns && kind == "event" && turning == Turning.None && code.Method != null && MessageOf(code.Method) is "Awake" or "OnEnable" or "OnDisable" or "OnDestroy")
                yield return (HearsClips(MessageOf(code.Method)) ? "\n" + ClipsTurn + "\n    without " + InactiveComponent + ",\n" + ClipsTurnEnd + "\n    " : "") + "without " + DormantComponent;
            if (HearsNoTurns && kind == "event" && turning == Turning.DisableOff)
                yield return "without " + InactiveComponent;
            if (switchable && kind == "event" && turning != Turning.AwakeOn && turning != Turning.EnableOn)
            {
                switch (MessageOf(code.Method))
                {
                    case "Awake": case "OnEnable": case "OnDisable":
                        yield return "without " + InactiveComponent;
                        break;
                    case "OnDestroy":
                        yield return "without " + UnawokenComponent;
                        break;
                }
            }
            // ...and a `Start`, which hears `Spawned` (Identity.Messages): of an object made on (a turn starts the others,
            // `StartsFilters`). One of a class under its own whose own `Start` runs instead is left out by the filters
            // of the region it is written for, as for any message (Identity.Inherit, RegionFilters)
            if (kind == "event" && turning == Turning.None && code.Method != null && Has(code.Method, "On") && MessageOf(code.Method) == "Start")
                foreach (var filter in StartsFilters(code.Method.ContainingType))
                    yield return filter;
            // ...and of a script that is off (Identity.Enabled)
            foreach (var filter in ScriptFilters(kind))
                yield return filter;
            if (kind == "event" && (turning == Turning.AwakeOn || turning == Turning.EnableOn || turning == Turning.ScriptOn) && code.World == Access.None)
                yield return "World " + code.WorldName;
            if (StartHeldWorld(kind) || ScriptStartWorld(kind)) // ...and a Start that asks whether it is off (Identity.Active.Children, Identity.Enabled)
                yield return "World " + code.WorldName;
        }

        // ---- Unity's messages of an object turned on and off ----

        // The copy of a message's [On<T>] method being written: one that hears a turn (`ActiveCopies`), or a `Start`'s,
        // which hears the start a turn sends (Identity.Messages, Starts)
        enum Turning { None, AwakeOn, EnableOn, DisableOff, ScriptOn, ScriptOff, StartOn }

        Turning turning;

        // ...and the switched lineage whose turn a script's copy hears (Identity.Enabled)
        INamedTypeSymbol turningScript;

        // Whether the copy's first line is still to be written (`ActivePrelude`)
        bool turningPrelude;

        // After a message's [On<T>] method: its copy for an object turned on (`Awake`, `OnEnable`) or off (`OnDisable`),
        // the same body under the turn's event. Unity sends `Awake` once, as an object is first on, so that copy runs
        // only for one never woken (made off), and `OnEnable` for one that was off.
        void ActiveCopies(MethodDeclarationSyntax syntax, IMethodSymbol method, string message)
        {
            if (turning != Turning.None || code?.Identity == null || code.Heard)
                return;
            var copies = new List<Turning>();
            if (switchable && (message == "Awake" || message == "OnEnable") && EnablingHeard)
                copies.Add(message == "Awake" ? Turning.AwakeOn : Turning.EnableOn);
            if (switchable && message == "OnDisable" && DisablingHeard)
                copies.Add(Turning.DisableOff);
            if (HearsClips(message))
                copies.Add(message == "OnEnable" ? Turning.EnableOn : Turning.DisableOff);
            // ...and for its script turned on or off (Identity.Enabled)
            var script = CodeScript;
            if (script != null && message == "OnEnable" && scriptsOn.Contains(script))
                copies.Add(Turning.ScriptOn);
            if (script != null && message == "OnDisable" && scriptsOff.Contains(script))
                copies.Add(Turning.ScriptOff);
            // ...and a `Start`'s, for an object a turn starts, after the turn's `Awake` and `OnEnable` (Identity.Messages)
            if (message == "Start" && StartTurns(method.ContainingType))
                copies.Add(Turning.StartOn);
            foreach (var copy in copies)
            {
                turning = copy;
                turningScript = script;
                turningPrelude = true;
                output.Append('\n');
                if (HearsClips(message))
                    Line(0, ClipsTurn);
                Entry(syntax, method, "event");
                if (HearsClips(message))
                    Line(0, ClipsTurnEnd);
            }
            turning = Turning.None;
            turningScript = null;
            turningPrelude = false;
        }

        // The copies of a method, as the identities file lists them with it for whoever reads a schedule
        IEnumerable<string> TurnedNames(Facts f)
        {
            if (f.Heard || !Has(f.Method, "On"))
                yield break;
            var root = ScriptRoot(f.Method.ContainingType.OriginalDefinition);
            bool on = scriptsOn.Contains(root), off = scriptsOff.Contains(root);
            switch (MessageOf(f.Method))
            {
                case "Awake":
                    if (switchable && EnablingHeard)
                        yield return QualifiedMethod(f.Method) + "_TurnedOn";
                    break;
                case "OnEnable":
                    if (switchable && EnablingHeard)
                        yield return QualifiedMethod(f.Method) + "_TurnedOn";
                    if (on)
                        yield return QualifiedMethod(f.Method) + "_Enabled";
                    break;
                case "Start":
                    if (StartTurns(f.Method.ContainingType))
                        yield return QualifiedMethod(f.Method) + "_TurnedOn";
                    if (switchable && EnablingHeard)
                        yield return StartSender(f.Method) + "_TurnedOn";
                    if (on)
                        yield return StartSender(f.Method) + "_Enabled";
                    break;
                case "OnDisable":
                    if (switchable && DisablingHeard)
                        yield return QualifiedMethod(f.Method) + "_TurnedOff";
                    if (off)
                        yield return QualifiedMethod(f.Method) + "_Disabled";
                    break;
            }
        }

        // A copy's name, beside its method's: `Greeter_OnEnable_TurnedOn`
        string TurningName(string name) => turning == Turning.None ? name
            : name + (turning == Turning.DisableOff ? "_TurnedOff" : turning == Turning.ScriptOn ? "_Enabled" : turning == Turning.ScriptOff ? "_Disabled" : "_TurnedOn");

        // ...the event it hears in place of `EarlySpawned`, `Spawned` or `Destroyed`
        string TurningTrigger(string trigger)
        {
            if (turning == Turning.None || trigger == null)
                return trigger;
            if (turning == Turning.StartOn) // `Spawned` holds nothing, and its copy reads nothing (MessageTrigger)
                return StartEvent(code.Method.ContainingType);
            int at = trigger.IndexOf(' ');
            string heard = turning == Turning.DisableOff ? DisablingEvent : turning == Turning.ScriptOn ? ScriptWord(turningScript, "Enabling")
                : turning == Turning.ScriptOff ? ScriptWord(turningScript, "Disabling") : EnablingEvent;
            return heard + (at < 0 ? "" : trigger.Substring(at));
        }

        // ...and what it waits for: the copies of what its method waits for (`OnEnable` after `Awake`)
        string TurningOrder(string after) => turning == Turning.None || after == null ? after
            : turning == Turning.ScriptOn || turning == Turning.ScriptOff || HearsNoTurns ? null : TurnedAfter(after, "_TurnedOn");

        static string TurnedAfter(string after, string suffix)
        {
            const string open = "[After(", close = ")]";
            var names = after.Substring(open.Length, after.Length - open.Length - close.Length).Split(new[] { ", " }, StringSplitOptions.None);
            return open + string.Join(", ", names.Select(n => n + suffix)) + close;
        }

        // A copy's first line, where it hears a turn on: an object never woken wakes (`Awake`), and one that was off is
        // enabled (`OnEnable`); the turn of one that was on already runs neither.
        void ActivePrelude(SyntaxNode syntax, int depth)
        {
            StartHeldPrelude(syntax, depth); // A Start of an object off as it would start (Identity.Active.Children)
            ScriptStartPrelude(syntax, depth); // ...and of a script that is (Identity.Enabled)
            if (!turningPrelude)
                return;
            turningPrelude = false;
            if (turning == Turning.AwakeOn || turning == Turning.EnableOn)
                Line(depth, "if (!" + code.WorldName + ".Has<" + (turning == Turning.AwakeOn ? UnawokenComponent : InactiveComponent) + ">(this)) return;");
            // ...and its script enabled, where it was off (Identity.Enabled)
            if (turning == Turning.ScriptOn)
                Line(depth, "if (!" + code.WorldName + ".Has<" + ScriptWord(turningScript, "Disabled") + ">(this)) return;");
        }

        // A class's `Start` runs for an object made on, as `Spawned` comes (these filters), and its copy for one turned
        // on that was never woken, after its `Awake` and `OnEnable` (`ActiveStarts` sends it): Unity starts an object
        // before its first frame on. A script that is off starts as it is first enabled (Identity.Enabled): until then
        // it has its class's Unstarted, which an object turned on gives one off that was never woken. Where a `Start`
        // held back asks in its first line whether the object is off (Identity.Active.Children, StartHeld), it asks
        // that in place of the filter: a turn of an object above it can come between its making and its `Spawned`, and
        // one the filter left out would have nothing to say it never started. And not for one a turn started before its
        // `Spawned` came: saved off, and turned on as it was made.
        IEnumerable<string> StartsFilters(INamedTypeSymbol type)
        {
            if (StartTurns(type))
                yield return "without " + StartSentMark(type);
            if (switchable && !(ChildrenHoldStarts && HoldsStarts))
                yield return "without " + InactiveComponent;
            if (HearsNoTurns)
                yield return "without " + DormantComponent;
            if (HoldsStarts)
                yield return "without " + UnstartedComponent;
            // (one that can be enabled again asks in its first lines: Identity.Enabled, ScriptStartPrelude)
            if (SwitchedRoot(type) is INamedTypeSymbol root && !scriptsOn.Contains(root))
                yield return "without " + ScriptWord(root, "Disabled");
        }

        INamedTypeSymbol SwitchedRoot(INamedTypeSymbol type) => switchedScripts.Count > 0 && switchedScripts.Contains(ScriptRoot(type.OriginalDefinition)) ? ScriptRoot(type.OriginalDefinition) : null;

        void ActiveStarts(INamedTypeSymbol type, string sender, string started, string filters)
        {
            const string world = "world";
            var root = SwitchedRoot(type);
            string mark = "this.Add(" + StartSentMark(type) + ");", send = "this.Send(" + started + " { });";
            if (switchable && EnablingHeard)
            {
                string name = sender + "_TurnedOn";
                identityNames.Add(name);
                if (After(type, "Awake", "OnEnable") is string after)
                    Line(0, TurnedAfter(after, "_TurnedOn"));
                Line(0, "event(" + EnablingEvent + ") " + name + "(with " + ComponentName(type) + filters + ", World " + world + ")");
                Line(0, "{");
                if (root == null)
                {
                    Line(1, "if (" + NeverStarted(world) + ")");
                    Line(1, "{");
                    Line(2, mark);
                    Line(2, send);
                    Line(1, "}");
                }
                else
                {
                    string disabled = ScriptWord(root, "Disabled"), unstarted = ScriptWord(root, "Unstarted");
                    Line(1, "if (" + world + ".Has<" + disabled + ">(this))");
                    Line(1, "{");
                    Line(2, "if (" + NeverStarted(world) + ") this.Add(" + unstarted + ");");
                    Line(1, "}");
                    Line(1, "else if (" + NeverStarted(world) + " || " + world + ".Has<" + unstarted + ">(this))");
                    Line(1, "{");
                    Line(2, "this.Remove(" + unstarted + ");");
                    Line(2, mark);
                    Line(2, send);
                    Line(1, "}");
                }
                Line(0, "}");
                output.Append('\n');
            }
            // ...and one that starts as its script is first enabled, after its `OnEnable`
            if (root != null && scriptsOn.Contains(root))
            {
                string name = sender + "_Enabled", unstarted = ScriptWord(root, "Unstarted");
                identityNames.Add(name);
                if (After(type, "OnEnable") is string after)
                    Line(0, TurnedAfter(after, "_Enabled"));
                Line(0, "event(" + ScriptWord(root, "Enabling") + ") " + name + "(with " + ComponentName(type) + filters + (switchable ? ", without " + InactiveComponent : DormantFilter) + ", World " + world + ")");
                Line(0, "{");
                Line(1, "if (" + world + ".Has<" + unstarted + ">(this))");
                Line(1, "{");
                Line(2, "this.Remove(" + unstarted + ");");
                Line(2, mark);
                Line(2, send);
                Line(1, "}");
                Line(0, "}");
                output.Append('\n');
            }
        }

        // Unity stops every coroutine of an object turned off, as `StopAllCoroutines` does: a class with coroutines
        // counts each one's stops (Identity.Stops), and a turn off adds one to each, after the class's `OnDisable`.
        void ActiveCoroutines(INamedTypeSymbol type)
        {
            if (!switchable || !DisablingHeard || !turnedOffWritten.Add(type))
                return;
            var s = StoppingOf(type);
            if (s.Coroutines.Count == 0)
                return;
            string name = MessageName(type, "TurnedOff");
            identityNames.Add(name);
            here = type.Locations.FirstOrDefault(l => l.IsInSource) ?? here; // The class's own: no method of it says this
            output.Append('\n');
            Line(0, "// Unity stops every coroutine of an object turned off");
            if (After(type, "OnDisable") is string after)
                Line(0, TurnedAfter(after, "_TurnedOff"));
            Line(0, "event(" + DisablingEvent + ") " + name + "(mut " + ComponentName(type) + " of, without " + InactiveComponent + ")");
            Line(0, "{");
            foreach (var method in s.Coroutines)
                Line(1, "of." + s.Stopped_(method) + " += 1;");
            Line(0, "}");
        }

        readonly HashSet<INamedTypeSymbol> turnedOffWritten = new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default);

        // Whether some search does, where the code turns nothing off: the bake then keeps the objects saved off in the match
        // for it to find (the facts' `"findsOff"`, compiler/cli/unity_referenced.inc)
        bool findsOff;

        // Whether a search finds the objects that are off too: `FindObjectsOfType<T>(true)`,
        // `FindObjectsByType<T>(FindObjectsInactive.Include, ...)`, and the forms that give one. Unity's others,
        // FindAll<T>() and the searches by a tag find the objects that are on. Where nothing is ever off (a folder's
        // C# that turns nothing off), every search is one.
        bool FindsInactive(InvocationExpressionSyntax call, CachedModel m)
        {
            if (!LeavesOff || call == null || !(m.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                return false;
            foreach (var argument in call.ArgumentList.Arguments)
            {
                var parameter = ParameterOf(argument, method);
                if (parameter == null)
                    continue;
                var value = m.GetConstantValue(argument.Expression);
                if (parameter.Type.SpecialType == SpecialType.System_Boolean && parameter.Name == "includeInactive")
                    return FindsOff(value.HasValue && value.Value is bool include && include);
                if (parameter.Type.Name == "FindObjectsInactive" && IsUnity(parameter.Type as INamedTypeSymbol))
                    return FindsOff(value.HasValue && Convert.ToInt64(value.Value) == 1);
            }
            return false;
        }

        bool FindsOff(bool finds)
        {
            findsOff |= finds;
            return finds;
        }

        // ...as a loop's source has it: the search at the start of a chain, or the loop's own.
        bool SourceFindsInactive(ExpressionSyntax source, CachedModel m) =>
            LeavesOff && FoundSource(ChainOf(source, m) is LinqChain chain && chain.End == null ? chain.Source : source, m, out _, out _) is InvocationExpressionSyntax call
            && FindsInactive(call, m);

        // A search whose inclusion of the objects that are off is worked out while the game runs, in a method the
        // simulation reaches: refused, as the query it goes through is made when the code is compiled. Where nothing
        // is ever off, every search is one, and nothing is said.
        void InactiveUnknown(HashSet<ISymbol> reached)
        {
            foreach (var tree in GameTrees(SearchWords))
            {
                var m = ModelOf(tree);
                foreach (var call in tree.All<InvocationExpressionSyntax>())
                {
                    if (CalledName(call) is string called && !SearchWords.Contains(called) || !SimulationMay(call) || !(m.GetSymbolInfo(call).Symbol is IMethodSymbol method) || SearchOf(method) != Search.First && SearchOf(method) != Search.All)
                        continue;
                    var declared = call.Ancestors().OfType<MethodDeclarationSyntax>().FirstOrDefault();
                    if (declared != null && !(m.GetDeclaredSymbol(declared) is IMethodSymbol within && reached.Contains(within.OriginalDefinition)))
                        continue;
                    foreach (var argument in call.ArgumentList.Arguments)
                    {
                        var parameter = ParameterOf(argument, method);
                        if (parameter == null || m.GetConstantValue(argument.Expression).HasValue)
                            continue;
                        if (parameter.Type.SpecialType == SpecialType.System_Boolean && parameter.Name == "includeInactive" || parameter.Type.Name == "FindObjectsInactive" && IsUnity(parameter.Type as INamedTypeSymbol))
                            Report(argument, "PCS0538", $"`{argument.Expression}` must be a fixed value, like `true` or `FindObjectsInactive.Include`. To choose while the game runs, test `{argument.Expression}` and write one search for each.");
                    }
                }
            }
        }

        // A query's filter for the objects that are off, where it leaves them out.
        string InactiveQueryFilter(FoundQuery query) => LeavesOff && !query.Inactive ? ", without " + InactiveComponent : "";

        // ...and the name a query that finds them too has beside one that doesn't.
        static string InactiveLabel(FoundQuery query) => query.Inactive ? "OnOrOff" : "";

        // ---- What is declared ----

        // The components, where the C# is a folder's; in a Unity project the build writes the same once, for every
        // assembly whose facts say `"active": true`. An event only where a turn sends it: one declared that nothing
        // sends is a warning where another program hears every event (purrc --embed's taps).
        string ActiveDeclarations()
        {
            if (!switchable)
                return "";
            // ([TickEnd]: a turn on is the component taken away, which all code sees at the tick's end, so a turn off is as late)
            var text = new StringBuilder();
            text.Append("\n// Unity's objects that are off: an entity has InactiveSelf while `activeSelf` is false, and Inactive while\n");
            text.Append("// `activeInHierarchy` is (what Unity runs no method of); Unawoken while it was never on (Unity sent it no\n");
            text.Append("// Awake). A turn sends it Enabling or Disabling where Unity's messages hear them\n");
            text.Append("namespace UnityEngine\n{\n");
            text.Append("    [Sparse, TickEnd] component InactiveSelf { }\n");
            text.Append("    [TickEnd] component Inactive { }\n");
            text.Append("    [Sparse] component Unawoken { }\n");
            if (HoldsStarts) // ...and one made off at once, its Start held back until it is on (Identity.Active.Pool)
                text.Append("    [Sparse, TickEnd] component Unstarted { }\n");
            if (EnablingHeard)
                text.Append("    event Enabling { }\n");
            if (DisablingHeard)
                text.Append("    event Disabling { }\n");
            text.Append(ChildrenDeclarations()); // ...and what works out what is under an object (Identity.Active.Children)
            text.Append("}\n");
            return text.ToString();
        }

        // The facts file's keys: the build declares the components and keeps an object saved off, off, and declares the
        // events the turns send.
        string ActiveFacts() => !switchable ? HearsNoTurns ? ",\n  \"leavesOff\": true" + (MessagesHeard("OnEnable") ? ",\n  \"hearsEnabling\": true" : "")
            + (MessagesHeard("OnDisable") ? ",\n  \"hearsDisabling\": true" : "") + (findsOff ? ",\n  \"findsOff\": true" : "") : "" : ",\n  \"active\": true" + (EnablingHeard ? ",\n  \"enabling\": true" : "")
            + (DisablingHeard ? ",\n  \"disabling\": true" : "") + (HoldsStarts ? ",\n  \"unstarted\": true" : "") + SettleFacts();
    }
}
