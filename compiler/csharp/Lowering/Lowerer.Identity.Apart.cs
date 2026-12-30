// A line of simulated code that reaches Unity's objects or plain C# is an error, PCS0548, that says where it goes:
// simulated code holds the simulation only, and what a machine shows is written apart, inline in `View(() => ...)`
// (Identity.View), in a `[View]` method or in an `[On<T>, Local]` handler (Identity.Views). Nothing is taken out of the
// simulation for the developer. The quick fix and the porter wrap the line where it stands
// (CodeFixes/FixOffers.cs, View; compiler/csharp/Porter, Porter.Views.cs).
//
// Two kinds of line are still shown lines: a raise of a C# event,
// a delegate or a UnityEvent, whose listeners are the simulation's and this machine's both; and a line the
// Inspector decides (Identity.Effects, 13s).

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
        // Whether a line raises a C# event, a delegate or a UnityEvent, or sets what one calls (`onDeath = new
        // UnityEvent();`, `onDone = Finish;`): the simulation calls the methods its own code subscribed there, and the
        // shown line the rest (Identity.Events). The porter leaves such a line as it is (Porter.Views.cs)
        public static bool IsRaise(SyntaxNode line, SemanticModel model) => IsRaise(line, new CachedModel(model));

        internal static bool IsRaise(SyntaxNode line, CachedModel model) =>
            line.DescendantNodesAndSelf().Any(node =>
                node is InvocationExpressionSyntax call && model.GetSymbolInfo(call).Symbol is IMethodSymbol method
                    && (method.MethodKind == MethodKind.DelegateInvoke || method.Name == "Invoke" && RaisedUnityEvent(method.ContainingType))
                || node is AssignmentExpressionSyntax set && set.IsKind(SyntaxKind.SimpleAssignmentExpression)
                    && model.GetTypeInfo(set.Left).Type is INamedTypeSymbol listed && (listed.TypeKind == TypeKind.Delegate || RaisedUnityEvent(listed)));

        // A type of Unity's named UnityEvent..., or one made from it
        static bool RaisedUnityEvent(INamedTypeSymbol type)
        {
            for (var t = type; t != null; t = t.BaseType)
                if (InUnity(t) && t.Name.StartsWith("UnityEvent", StringComparison.Ordinal))
                    return true;
            return false;
        }

        // What PCS0548 says of a line: what it reaches, and where to write it. For a set (a Unity object's member, a
        // `Set...` call), a [View] method first: a View and a handler each run once, which a player who joins later never
        // hears. Whether the object should follow the class's fields all the time is the developer's to know (a lamp lit
        // while `open`, or one that turns red at a hit), so the words ask it. In an [On<T>] method, a handler of the same
        // event on this machine; and always the wrap where it stands.
        string Apart(Facts f, ShownLine line)
        {
            var m = f.Model;
            var node = line.Node;
            string brief = Brief(node);
            // The Input System's actions: no wrap makes them the simulation's (InputActionWords)
            if (InputActionWords(node, m, $"`{brief}` reaches") is string actions)
                return actions;
            // In a helper that changes the match too, the two are what is wrong; and a helper that is the engine's is said
            // where it is called, with what it uses (Identity.Helpers)
            if (BothSides(f) is Helper both)
                return Mixes(f.Method, node, m, ChangesCause(both)) + UnityAnimatorWords(node, m) + TileWords(node, m) + TurnedFieldWords(node, m);
            if (EngineAsked(node, m) is (Helper engines, var called))
                return CallsEngine(engines, node, called, false);
            string asked = Brief(FirstAsked(node, m));
            if (IsGodotHost && GodotElsewhereWords((node as ExpressionStatementSyntax)?.Expression ?? node, m) is string elsewhere)
                return elsewhere;
            // A class of the game's that the simulation could keep but for what is in it: that is what is wrong
            if (FirstAsked(node, m).DescendantNodesAndSelf().OfType<ExpressionSyntax>().Select(e => PlainClass(m.GetTypeInfo(e).Type)).FirstOrDefault(c => c != null && IsPlainClass(c) && !UnderEngines(c) && WhyNotData(c) != null) is INamedTypeSymbol kept)
                return ClassRefused(kept) + $" Where `{asked}` only shows something, write it in a `View(() => ...)`.";
            if (IsGodotHost && GodotNavigationWords(node, m, asked) is string navigation)
                return navigation;
            if (IsGodotHost && GodotScenesHeldWords(node, m) is string scenes)
                return scenes;
            string who = EngineWho(node, m);
            string wrapped = node is ExpressionStatementSyntax statement ? $"View(() => {Brief(statement.Expression)});"
                : node is ExpressionSyntax body ? $"View(() => {Brief(body)})"
                : "View(() => { ... });";
            bool set = SetOrRaise(node, m, out bool raise) != null && !raise;
            string said = $"Simulated code can't use {who} (`{asked}`). "
                + (set ? "If it should always match the class's fields, move it to a `[View]` method, which runs every frame, so players who join later see it too. "
                    + $"To show it only when this line runs, write `{wrapped}`" : $"Write `{wrapped}`");
            if (Has(f.Method, "On") && !Has(f.Method, "Local") && OnEventType(f.Method) is INamedTypeSymbol heard)
            {
                string name = HandlerName(heard.Name);
                if (f.Method.ContainingType.GetMembers(name).Any())
                    name += "Local";
                var p = f.Method.Parameters.FirstOrDefault(x => Same(x.Type, heard));
                string param = p != null ? $"{EventDisplay(heard)} {p.Name}" : "";
                said += $", or move it to `[On<{EventDisplay(heard)}>, Local] void {name}({param})`";
            }
            said += "." + UnityAnimatorWords(node, m) // Unity's Animator: the wrap is for one only shown, and the match's is PurrAnimator (Unity.Animator)
                + TileWords(node, m); // ...and an engine's tiles, whose colliders it leaves (Unity.Tilemaps)
            if (!f.Entry && Callers(f) is string callers)
                said += $" `{f.Method.Name}` is simulated code because {callers}." + HelperWords(f.Method, set);
            return said + TurnedFieldWords(node, m); // (Identity.Active.Helpers)
        }

        // A class with one of the engine's or .NET's above it: Godot's `SignalName` in each node, a MonoBehaviour
        static bool UnderEngines(INamedTypeSymbol type)
        {
            for (var at = type.BaseType; at != null && at.SpecialType != SpecialType.System_Object; at = at.BaseType)
                if (at.DeclaringSyntaxReferences.Length == 0)
                    return true;
            return false;
        }

        // What PCS0548 says of the helper a line is in, where the whole method may be this machine's: the mark makes each call
        // of it the View (Identity.ViewCall). With a set in it (`set`) it may be a [View] itself, which runs every frame
        // whatever its callers asked first, and nothing calls. An override is what the method it overrides is marked.
        static string HelperWords(IMethodSymbol helper, bool set)
        {
            if (helper.MethodKind != MethodKind.Ordinary || !helper.ReturnsVoid || helper.IsAsync || helper.IsGenericMethod || helper.IsOverride)
                return "";
            string words = $" If `{helper.Name}` only shows things, mark it `[ViewCall]` and its calls become Views.";
            if (set && helper.Parameters.Length == 0)
                words += " If everything in it should run every frame, remove its calls and make it a `[View]` method instead.";
            return words;
        }

        // The methods of the game's that call this one, by name: "`Hurt` calls it", "`Hurt` and `OnTick` call it". Asked
        // as a method is sorted, before the study knows who reaches whom: the calls as written
        string Callers(Facts f)
        {
            var names = new SortedSet<string>(StringComparer.Ordinal);
            string called = f.Method.Name;
            foreach (var tree in GameTrees(called))
            {
                CachedModel model = null;
                foreach (var call in tree.All<InvocationExpressionSyntax>())
                {
                    var name = call.Expression as SimpleNameSyntax ?? (call.Expression as MemberAccessExpressionSyntax)?.Name;
                    if (name?.Identifier.ValueText != called || !(call.FirstAncestorOrSelf<MethodDeclarationSyntax>() is MethodDeclarationSyntax caller) || caller == f.Syntax)
                        continue;
                    model ??= ModelOf(tree);
                    if (SymbolEqualityComparer.Default.Equals((model.GetSymbolInfo(call).Symbol as IMethodSymbol)?.OriginalDefinition, f.Method.OriginalDefinition))
                        names.Add(caller.Identifier.ValueText);
                }
            }
            return names.Count == 0 ? null : $"{Listed(names)} call{(names.Count == 1 ? "s" : "")} it";
        }
    }
}
