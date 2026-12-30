// Unity's `enabled` of a script: `enabled = false` on
// an identity, its own or another object's through a reference, and the reads of it.
//
// A script that is off is a component like any other, with every field it had, which code still reads and changes.
// A tag of its class says it is off, `Mover_Disabled`, which the class's [Simulate] and [View] methods leave out, as
// an object's Inactive is left out (Identity.Active): the archetype decides, at no cost a row. Unity runs no `Update`
// of a script that is off, and still its `Awake` (once its object is on), its touches, and the other scripts and the
// physics of its object. A turn of it is heard as an object's is: the entity is sent the class's `Mover_Enabling`
// or `Mover_Disabling` just before the tag comes or goes, which copies of its `OnEnable` and `OnDisable` hear, and
// a script never started (saved off, Unity's `Start` waits for its first enable) has `Mover_Unstarted` until it is.
//
// One tag for a class and the classes under it (Identity.Inherit): an entity has one component of each lineage. It is
// all written only for a class whose `enabled` the simulated code reads or writes: a game that never does has the
// text and the bytes it had. Where it is, the identities file names the tags (`"disabled"`), and the bake gives
// them to a script saved off (compiler/cli/unity_active.inc).

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // The classes, at the top of their lineage, whose `enabled` the simulated code reads or writes...
        readonly HashSet<INamedTypeSymbol> switchedScripts = new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default);

        // ...turns on (`enabled = true`, or a value), and turns off (`enabled = false`, or a value)
        readonly HashSet<INamedTypeSymbol> scriptsOn = new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default);
        readonly HashSet<INamedTypeSymbol> scriptsOff = new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default);

        // Behaviour's `enabled`, and `isActiveAndEnabled`, which is whether its object is on too
        static bool IsEnabledMember(ISymbol member) =>
            member is IPropertySymbol && (member.Name == "enabled" || member.Name == "isActiveAndEnabled") && member.ContainingType?.Name == "Behaviour" && IsUnity(member.ContainingType);

        // The identity whose `enabled` (or `isActiveAndEnabled`) an expression is: `enabled`, `this.enabled`,
        // `other.enabled`, `other?.enabled`, `GetComponent<Mover>().enabled`. Null for any other, and for a script of Unity's own or
        // plain C#'s.
        static INamedTypeSymbol EnabledOf(ExpressionSyntax e, CachedModel m)
        {
            if (e == null)
                return null;
            while (e is ParenthesizedExpressionSyntax p)
                e = p.Expression;
            if (e is IdentifierNameSyntax id && id.Parent is MemberAccessExpressionSyntax over && over.Name == id)
                e = over;
            if (e.Parent is MemberBindingExpressionSyntax asked)
                e = asked;
            if (!IsEnabledMember(m.GetSymbolInfo(e).Symbol))
                return null;
            var type = e is MemberAccessExpressionSyntax || e is MemberBindingExpressionSyntax ? m.GetTypeInfo(ReceiverOf(e)).Type as INamedTypeSymbol
                : e is IdentifierNameSyntax ? m.GetEnclosingSymbol(e.SpanStart)?.ContainingType : null;
            return type != null && IsIdentity(type) ? type.OriginalDefinition : null;
        }

        static INamedTypeSymbol ScriptRoot(INamedTypeSymbol type) => Lineage(type).Last();

        // The switched class at the top of the lineage of the identity whose `enabled` an expression is, or null
        INamedTypeSymbol SwitchedScript(ExpressionSyntax e, CachedModel m) =>
            switchedScripts.Count > 0 && EnabledOf(e, m) is INamedTypeSymbol type && switchedScripts.Contains(ScriptRoot(type)) ? ScriptRoot(type) : null;

        // Whether the code reads or writes a script's `enabled` (in `Actives`, with the objects' own): an identity's,
        // in a method the simulation can reaches.
        void Scripts(CachedModel m, HashSet<ISymbol> reached)
        {
            foreach (var name in m.Named("enabled").Concat(m.Named("isActiveAndEnabled")).OfType<IdentifierNameSyntax>())
            {
                if (UnreachedMethod(name, m, reached) || !(EnabledOf(name, m) is INamedTypeSymbol type))
                    continue;
                var root = ScriptRoot(type);
                switchedScripts.Add(root);
                // ...whose object is asked whether it is on too, as `activeInHierarchy` asks
                if (name.Identifier.ValueText == "isActiveAndEnabled")
                    switchable = true;
                ExpressionSyntax at = name.Parent is MemberAccessExpressionSyntax access && access.Name == name ? access : name;
                while (at.Parent is ParenthesizedExpressionSyntax p)
                    at = p;
                if (!(at.Parent is AssignmentExpressionSyntax set) || set.Left != at || !set.IsKind(SyntaxKind.SimpleAssignmentExpression))
                    continue;
                var known = m.GetConstantValue(ChainEnd(set.Right));
                bool constant = known.HasValue && known.Value is bool;
                if (!constant || (bool)known.Value)
                    scriptsOn.Add(root);
                if (!constant || !(bool)known.Value)
                    scriptsOff.Add(root);
            }
        }

        // The names of a switched class's tags and events: `Mover_Disabled`, where code in the current namespace names
        // them, and in the identities file
        string ScriptWord(INamedTypeSymbol root, string word)
        {
            var of = SpaceOf(root);
            return of.Length == 0 || of == space ? MessageName(root, word) : of + "." + MessageName(root, word);
        }

        static string QualifiedScriptWord(INamedTypeSymbol root, string word)
        {
            var of = SpaceOf(root);
            return of.Length == 0 ? MessageName(root, word) : of + "." + MessageName(root, word);
        }

        IEnumerable<INamedTypeSymbol> ScriptClasses(INamedTypeSymbol root) => Inherits ? Subtree(root) : new List<INamedTypeSymbol> { root };

        // Whether a script's turn on is heard, by an [On<T>] `OnEnable` or `Start` of its lineage, and its turn off, by an
        // [On<T>] `OnDisable`: the turn sends nothing where nothing hears it.
        bool ScriptHeard(INamedTypeSymbol root, bool on) =>
            (on ? scriptsOn : scriptsOff).Contains(root) && ScriptClasses(root).Any(t => t.GetMembers().OfType<IMethodSymbol>().Any(m =>
                !m.IsAbstract && Has(m, "On") && MessageOf(m) is string message && (on ? message == "OnEnable" || message == "Start" : message == "OnDisable")));

        // The switched lineage the code's identity is of, or null
        INamedTypeSymbol CodeScript => code?.Identity is INamedTypeSymbol type ? SwitchedRoot(type) : null;

        // ---- Turning a script off and on ----

        // `x.enabled = false;` of an identity: a statement of its own, written by `EnabledStatement`.
        bool IsEnabledStatement(ExpressionSyntax e) =>
            code != null && e is AssignmentExpressionSyntax set && set.IsKind(SyntaxKind.SimpleAssignmentExpression) && SwitchedScript(set.Left, model) != null;

        // The script is off from the end of the tick, as a component added is; reads in the tick still see it as it
        // was. Where something hears it, the entity is sent the turn first, in the same queue, as an object's turn is.
        void EnabledStatement(AssignmentExpressionSyntax set, int depth)
        {
            if (localCode)
            {
                RefuseAt(set, "PCS0510", "A [View] method can't turn a script on or off. Do it in a [Simulate], [On<T>] or [Command] method.");
                return;
            }
            var root = SwitchedScript(set.Left, model);
            var target = set.Left;
            while (target is ParenthesizedExpressionSyntax p)
                target = p.Expression;
            string entity = On(target is MemberAccessExpressionSyntax access ? access.Expression : null);
            var known = model.GetConstantValue(ChainEnd(set.Right));
            bool? on = known.HasValue && known.Value is bool b ? b : (bool?)null;
            if ((on != false && ScriptHeard(root, true) || on != true && ScriptHeard(root, false)) && !IsPath(entity))
            {
                string local = FreshLocal(set, "script");
                code.Taken.Add(local);
                Line(depth, "var " + local + " = " + entity + ";");
                entity = local;
            }
            if (on.HasValue)
            {
                foreach (var line in ScriptTurned(root, entity, on.Value))
                    Line(depth, line);
                return;
            }
            var lit = ScriptTurned(root, entity, true);
            var unlit = ScriptTurned(root, entity, false);
            string given = Expression(set.Right);
            if (lit.Count == 1 && unlit.Count == 1)
            {
                Line(depth, "if (" + given + ") " + lit[0] + " else " + unlit[0]);
                return;
            }
            Line(depth, "if (" + given + ")");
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

        List<string> ScriptTurned(INamedTypeSymbol root, string entity, bool on)
        {
            var lines = new List<string>();
            if (ScriptHeard(root, on))
                lines.Add(entity + ".Send(" + ScriptWord(root, on ? "Enabling" : "Disabling") + " { });");
            lines.Add(entity + (on ? ".Remove(" : ".Add(") + ScriptWord(root, "Disabled") + ");");
            return lines;
        }

        // `enabled` and `x.enabled` read: whether the entity has its class's tag, as the World has it. A write
        // anywhere but a statement of its own (`enabled ^= true`, `a = enabled = b`) is refused. Null for any other.
        string EnabledProperty(ExpressionSyntax at)
        {
            if (!(SwitchedScript(at, model) is INamedTypeSymbol root))
                return null;
            SyntaxNode outer = at;
            while (outer.Parent is ParenthesizedExpressionSyntax)
                outer = outer.Parent;
            if (outer.Parent is AssignmentExpressionSyntax set && set.Left == outer)
                return RefuseAt(set, "PCS0510", set.IsKind(SyntaxKind.SimpleAssignmentExpression)
                    ? $"Turn the script on or off on its own line: `{at} = ...;`"
                    : $"Turn the script on or off on its own line: `{at} = {Flipped(set, at)};`");
            var receiver = ReceiverOf(at);
            string enabled = "!" + OffAsked(at, ScriptWord(root, "Disabled"), receiver);
            if (model.GetSymbolInfo(at).Symbol?.Name == "isActiveAndEnabled")
                return "(!" + OffAsked(at, InactiveComponent, receiver) + " && " + enabled + ")";
            return enabled;
        }

        // Whether an entity has a component that says it or a script of it is off: its own as it is, and another's
        // through a reference to an entity that has that component (`Entity<UnityEngine.Inactive>(other)`), whose
        // lookup is the test and costs nothing more. Through its own class's reference purrc refuses the read where
        // no entity of that class is ever off, which a scene saved with none off makes so, and the code can't see.
        string OffAsked(SyntaxNode at, string component, ExpressionSyntax receiver)
        {
            string entity = On(receiver);
            if (receiver != null && !SelfEntity(receiver, code))
                entity = "Entity<" + component + ">(" + entity + ")";
            return TheWorld(at) + ".Has<" + component + ">(" + entity + ")";
        }

        static string Flipped(AssignmentExpressionSyntax set, ExpressionSyntax at) =>
            set.IsKind(SyntaxKind.ExclusiveOrAssignmentExpression) ? (set.Right.IsKind(SyntaxKind.TrueLiteralExpression) ? "!" + at : at + " != " + set.Right)
            : set.IsKind(SyntaxKind.AndAssignmentExpression) ? at + " && " + set.Right
            : set.IsKind(SyntaxKind.OrAssignmentExpression) ? at + " || " + set.Right : "...";

        // What a method's code asks for to do the above: its own entity for a turn of its own script, the World for
        // a read (and its own entity, for its own).
        bool EnabledFacts(Facts f, ExpressionSyntax node, ExpressionSyntax receiver)
        {
            if (SwitchedScript(node, f.Model) == null)
                return false;
            SyntaxNode outer = node is IdentifierNameSyntax id && id.Parent is MemberAccessExpressionSyntax over && over.Name == id ? over : node;
            while (outer.Parent is ParenthesizedExpressionSyntax)
                outer = outer.Parent;
            bool own = receiver == null || SelfEntity(receiver, f);
            if (outer.Parent is AssignmentExpressionSyntax set && set.Left == outer && set.IsKind(SyntaxKind.SimpleAssignmentExpression))
            {
                f.Entity |= own;
                f.Alters = true;
            }
            else if (own)
                Asks(f, Access.Read);
            else
                f.World = Max(f.World, Access.Read);
            return true;
        }

        // ---- What a script that is off is left out of ----

        // The filter of the code's method where its script can be off: its [Simulate] and [View] methods, and the
        // messages a script that is off hears none of. `Awake` and `OnDestroy` it hears as its object does.
        IEnumerable<string> ScriptFilters(string kind)
        {
            if (!(CodeScript is INamedTypeSymbol root))
                yield break;
            string tag = "without " + ScriptWord(root, "Disabled");
            if (kind == "system" || kind == "view")
                yield return tag;
            if (kind != "event")
                yield break;
            switch (turning)
            {
                case Turning.EnableOn: case Turning.DisableOff: case Turning.ScriptOff:
                    yield return tag;
                    yield break;
                case Turning.AwakeOn: case Turning.ScriptOn:
                    yield break;
            }
            if (MessageOf(code.Method) is string message && (message == "OnEnable" || message == "OnDisable"))
                yield return tag;
        }

        // ---- A Start of a script that is off as it would start ----

        // Unity starts a script before its first frame on. One turned off before its `Spawned` came (`enabled = false;`
        // in its Awake, or on the line after it was made) never started, so where a script can be enabled again its
        // class's Start asks in its first lines whether it is off, and marks it Unstarted as one saved off is: it starts
        // as it is first enabled (ActiveStarts). It sends itself that start too, for one whose turn on was asked for
        // already and came with nothing to say it never started: the copy finds it on, or leaves it held back.
        INamedTypeSymbol HeldScript() =>
            WritesStart() && SwitchedRoot(code.Method.ContainingType) is INamedTypeSymbol root && scriptsOn.Contains(root) ? root : null;

        void ScriptStartPrelude(SyntaxNode syntax, int depth)
        {
            if (!(HeldScript() is INamedTypeSymbol root) || !WritesStart(syntax))
                return;
            string world = code.WorldName, unstarted = ScriptWord(root, "Unstarted");
            Line(depth, "if (" + world + ".Has<" + ScriptWord(root, "Disabled") + ">(this))");
            Line(depth, "{");
            if (turning == Turning.StartOn)
                Line(depth + 1, "this.Add(" + unstarted + ");");
            else
            {
                Line(depth + 1, "if (!" + world + ".Has<" + unstarted + ">(this))");
                Line(depth + 1, "{");
                Line(depth + 2, "this.Add(" + unstarted + ");");
                Line(depth + 2, "this.Send(" + StartEvent(code.Method.ContainingType) + " { });");
                Line(depth + 1, "}");
            }
            Line(depth + 1, "return;");
            Line(depth, "}");
            if (turning == Turning.StartOn)
                Line(depth, "this.Remove(" + unstarted + ");");
        }

        // ...with the World, where the method has none of its own
        bool ScriptStartWorld(string kind) => kind == "event" && HeldScript() != null && code.World == Access.None;

        // ---- What is declared ----

        // After a class's component, where it is the top of a switched lineage: its tags and the events of its turns.
        void ScriptDeclarations(INamedTypeSymbol type)
        {
            var original = type.OriginalDefinition;
            if (!switchedScripts.Contains(original) || BaseIdentity(original) != null)
                return;
            string name = original.Name;
            // ...and the events of its turns where they are sent: only where its messages hear them (ScriptHeard), as one
            // declared that nothing sends is a warning where another program hears every event (purrc --embed's taps)
            var sent = new List<string>();
            if (ScriptHeard(original, true))
                sent.Add(MessageName(original, "Enabling"));
            if (ScriptHeard(original, false))
                sent.Add(MessageName(original, "Disabling"));
            output.Append('\n');
            Line(0, $"// Unity's `enabled` of a {name}: {MessageName(original, "Disabled")} while it is false, which its [Simulate] and [View] methods");
            Line(0, $"// leave out; {MessageName(original, "Unstarted")} while it was never on (Unity sent it no `Start`)");
            if (sent.Count > 0)
                Line(0, $"// A turn sends it {string.Join(" or ", sent)}, which its messages hear");
            Line(0, "[TickEnd] component " + MessageName(original, "Disabled") + " { }");
            Line(0, "[Sparse, TickEnd] component " + MessageName(original, "Unstarted") + " { }");
            foreach (var turn in sent)
                Line(0, "event " + turn + " { }");
        }

        // The identities file's key for a class whose script can be off: the tags the bake gives one saved off.
        string ScriptFacts(INamedTypeSymbol type)
        {
            var root = ScriptRoot(type.OriginalDefinition);
            if (!switchedScripts.Contains(root))
                return "";
            return ",\n      \"disabled\": [" + Json(QualifiedScriptWord(root, "Disabled")) + ", " + Json(QualifiedScriptWord(root, "Unstarted")) + "]";
        }
    }
}
