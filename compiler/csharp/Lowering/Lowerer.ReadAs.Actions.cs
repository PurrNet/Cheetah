// A callback of an Input System's action, subscribed in the simulation's code (`jump.performed += OnJump;` in an
// [On<Events.Spawned>] method), read as the C# it stands for: a field that says the
// object listens, and a [Simulate] method, the class's first, that calls the handler in a tick the action performed
// in, for the input of the object's owner. So the subscription is the match's state, as a C# event's is
// (Identity.Events), `-=` takes it off, and nothing here is new to the lowering: the reads are Identity.Actions'.
//
//     bool jumpPerformed;
//     [Simulate] void InputCallbacks() { if (jumpPerformed && <jump performed>) OnJump(<context>); }
//
// What a callback is handed is a value here, `PurrActionContext`: the action's value as it performed, and which of
// the three it was. A subscription in plain C# (`OnEnable`, a [View]) is Unity's own and is left as it is.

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
        const string ContextStruct = "PurrActionContext";

        static readonly HashSet<string> CallbackNames = new HashSet<string>(StringComparer.Ordinal) { "started", "performed", "canceled" };

        // `jump.performed += OnJump` and `-=`, by their names
        static bool MayBeCallback(SyntaxNode n) => n is AssignmentExpressionSyntax set && (set.IsKind(SyntaxKind.AddAssignmentExpression) || set.IsKind(SyntaxKind.SubtractAssignmentExpression))
            && set.Left is MemberAccessExpressionSyntax on && CallbackNames.Contains(on.Name.Identifier.ValueText);

        static bool IsCallback(SyntaxNode n, CachedModel m) => MayBeCallback(n) && m.GetSymbolInfo(((AssignmentExpressionSyntax)n).Left).Symbol is IEventSymbol e && IsActionType(e.ContainingType);

        static bool IsContext(ITypeSymbol type) => type?.Name == "CallbackContext" && IsActionType(type.ContainingType);

        // What the code a callback runs reads of what it is handed
        sealed class ContextRead
        {
            public readonly List<Rewrite> Changes = new List<Rewrite>();
            public readonly List<IMethodSymbol> Handed = new List<IMethodSymbol>(); // The methods it is handed on to
            public ITypeSymbol Value;
            public bool Button, Any;
            public string Why;
        }

        // One handler of an action's in a class
        sealed class HeardBy
        {
            public string Event, Field, Call;       // `performed`, `jumpPerformed`, `OnJump`
            public bool Takes;                      // The call hands the context on
            public ITypeSymbol Value;
            public bool Button;
            public AssignmentExpressionSyntax At;
        }

        sealed class HeardAction
        {
            public string Action, Name;             // The action as the code names it, and a name made of that
            public readonly List<HeardBy> Handlers = new List<HeardBy>();
        }

        static SentMessages CallbacksAsReads(Reading reading)
        {
            var (compilation, cancel) = (reading.Compilation, reading.Cancel);
            if (compilation.GetTypeByMetadataName("PurrNet.Cheetah.ActionCallbacks") == null || !compilation.SyntaxTrees.Any(t => !IsShownTree(t) && MayHaveAny(t, CallbackNames) && t.All<AssignmentExpressionSyntax>().Any(MayBeCallback)))
                return null;
            var planner = reading.Planner();
            var rewrites = new Dictionary<SyntaxTree, List<Rewrite>>();
            planner.Callbacks(rewrites, cancel);
            return Rewritten(compilation, rewrites, cancel);
        }

        void Callbacks(Dictionary<SyntaxTree, List<Rewrite>> rewrites, CancellationToken cancel)
        {
            var reached = ReachedOnce();
            var classes = new Dictionary<ClassDeclarationSyntax, Dictionary<string, HeardAction>>();
            var taking = new Dictionary<IMethodSymbol, ContextRead>(SymbolEqualityComparer.Default); // The methods handed a context
            SyntaxTree context = null;
            var writes = new Dictionary<ClassDeclarationSyntax, Rewrite>();
            var used = new HashSet<string>(StringComparer.Ordinal);
            foreach (var tree in GameTrees(CallbackNames))
                foreach (var set in tree.All<AssignmentExpressionSyntax>().Where(MayBeCallback))
                {
                    var m = ModelOf(tree);
                    if (!IsCallback(set, m) || !SimulationSubscribes(set, m, reached) || CallbackRefused(set, m) != null)
                        continue; // Unity's own, or refused where the lowering meets it
                    var on = (MemberAccessExpressionSyntax)set.Left;
                    var inside = set.FirstAncestorOrSelf<ClassDeclarationSyntax>();
                    var type = m.GetDeclaredSymbol(inside) as INamedTypeSymbol;
                    var path = ActionPathOf(on.Expression, m);
                    if (!classes.TryGetValue(inside, out var listened))
                    {
                        classes[inside] = listened = new Dictionary<string, HeardAction>(StringComparer.Ordinal);
                        writes[inside] = new Rewrite(new TextSpan(inside.OpenBraceToken.Span.End, 0));
                    }
                    string unique(string wanted)
                    {
                        string name = wanted;
                        for (int n = 2; !used.Add(type.ToDisplayString() + "." + name) || MemberNamed(type, name); n++)
                            name = wanted + n;
                        return name;
                    }
                    string text = ActionWritten(on.Expression, m), what = path.Lines + path.Text;
                    if (!listened.TryGetValue(what, out var action))
                        listened[what] = action = new HeardAction { Action = text, Name = Capitalize(ActionLastName(on.Expression, m)) };
                    var handed = Strip(set.Right);
                    var method = handed is AnonymousFunctionExpressionSyntax ? null : SubscribedMethod(handed, m);
                    string call = method?.Name;
                    // A lambda is another each time it is written: `-=` of one takes nothing off, in C# as here
                    var handler = method == null ? null : action.Handlers.FirstOrDefault(h => h.Event == on.Name.Identifier.ValueText && h.Call == call);
                    if (handler == null)
                    {
                        handler = new HeardBy { Event = on.Name.Identifier.ValueText, At = set, Call = call };
                        handler.Field = unique(Camel(action.Name) + Capitalize(handler.Event));
                        action.Handlers.Add(handler);
                        writes[inside].Write(" bool " + handler.Field + ";", set.Span);
                        if (method != null)
                        {
                            Taken(method, taking);
                            handler.Takes = true;
                        }
                        else
                            LambdaCalled((AnonymousFunctionExpressionSyntax)handed, handler, unique(action.Name + Capitalize(handler.Event)), writes[inside], m, taking);
                    }
                    Add(rewrites, tree, new Rewrite(set.Span).Write(handler.Field + " = " + (set.IsKind(SyntaxKind.AddAssignmentExpression) ? "true" : "false"), set.Span));
                }
            if (classes.Count == 0)
                return;
            // Each method handed a context takes the simulation's
            foreach (var pair in taking)
                foreach (var declared in pair.Key.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<MethodDeclarationSyntax>())
                {
                    foreach (var parameter in declared.ParameterList.Parameters)
                        if (IsContext(((IParameterSymbol)ModelOf(declared).GetDeclaredSymbol(parameter)).Type))
                            Add(rewrites, declared.SyntaxTree, new Rewrite(parameter.Type.Span).Write("global::" + ContextStruct, parameter.Type.Span));
                    foreach (var change in pair.Value.Changes)
                        Add(rewrites, declared.SyntaxTree, change);
                }
            foreach (var pair in classes)
            {
                context = context ?? pair.Key.SyntaxTree;
                var type = (INamedTypeSymbol)ModelOf(pair.Key).GetDeclaredSymbol(pair.Key);
                string name = "InputCallbacks";
                for (int n = 2; !used.Add(type.ToDisplayString() + "." + name) || MemberNamed(type, name); n++)
                    name = "InputCallbacks" + n;
                // Heard only for objects a player owns where the class says so of any of its methods: most subscribe as
                // they spawn, before a spawner gives them their owner, so the subscribing method alone can't say it
                bool owned = Owned(type);
                writes[pair.Key].Write(" [global::PurrNet.Cheetah.Simulate" + (owned ? ", global::PurrNet.Cheetah.With<global::PurrNet.Cheetah.Owner>" : "") + "] void " + name + "() { ", pair.Value.Values.First().Handlers[0].At.Span);
                foreach (var action in pair.Value.Values)
                {
                    // As they happen: one canceled and begun again since the last tick (a stick through its middle) is
                    // canceled first, so what it does now is what the handlers saw last
                    bool both = action.Handlers.Any(h => h.Event == "canceled") && action.Handlers.Any(h => h.Event != "canceled");
                    if (both)
                        Fired(writes[pair.Key], action, "canceled", " && " + Asked("Active", action), taking);
                    Fired(writes[pair.Key], action, "started", "", taking);
                    Fired(writes[pair.Key], action, "performed", "", taking);
                    Fired(writes[pair.Key], action, "canceled", both ? " && !" + Asked("Active", action) : "", taking);
                }
                writes[pair.Key].Write("}");
                Add(rewrites, pair.Key.SyntaxTree, writes[pair.Key]);
            }
            Add(rewrites, context, new Rewrite(new TextSpan(context.GetText(cancel).Length, 0),
                "\npublic struct " + ContextStruct + " { public global::UnityEngine.Vector3 value; public bool pressed, started, performed, canceled; }\n"));
        }

        static bool Owned(INamedTypeSymbol type)
        {
            for (var t = type; t != null; t = t.BaseType)
                if (t.GetMembers().OfType<IMethodSymbol>().Any(WithOwner))
                    return true;
            return false;
        }

        static bool WithOwner(IMethodSymbol method) => method.GetAttributes().Any(a => a.AttributeClass is INamedTypeSymbol { Name: "With" or "WithAttribute" } with && IsApiSpace(with.ContainingNamespace) && with.TypeArguments.Any(t => t.Name == "Owner" && IsApiSpace(t.ContainingNamespace)));

        static bool MemberNamed(INamedTypeSymbol type, string name)
        {
            for (var t = type; t != null; t = t.BaseType)
                if (t.GetMembers(name).Length > 0)
                    return true;
            return false;
        }

        static string Asked(string what, HeardAction action) => "global::PurrNet.Cheetah.ActionCallbacks." + what + "(" + action.Action + ")";

        // The lines that call the handlers of one of an action's events
        void Fired(Rewrite to, HeardAction action, string named, string also, Dictionary<IMethodSymbol, ContextRead> taking)
        {
            foreach (var h in action.Handlers.Where(h => h.Event == named))
            {
                var read = h.Value;
                bool button = h.Button;
                if (h.Takes && !(Strip(h.At.Right) is AnonymousFunctionExpressionSyntax) && SubscribedMethod(Strip(h.At.Right), ModelOf(h.At)) is IMethodSymbol method)
                    (read, button) = ReadThrough(method, taking);
                string handed = "";
                if (h.Takes)
                {
                    handed = "new global::" + ContextStruct + " { " + named + " = true";
                    // A canceled action's value is zero, as Unity's is
                    if (read != null && named != "canceled")
                    {
                        string value = "global::PurrNet.Cheetah.ActionCallbacks.Value<" + Whole(read) + ">(" + action.Action + ")";
                        handed += ", value = " + (ActionPurr(read) is "float" or "int" ? "new global::UnityEngine.Vector3(" + value + ", 0f, 0f)" : ActionPurr(read) == "float2" ? "(global::UnityEngine.Vector3)" + value : value);
                    }
                    if (button && named != "canceled")
                        handed += ", pressed = " + action.Action + ".IsPressed()";
                    handed += " }";
                }
                to.Write("if (" + h.Field + " && " + Asked(Capitalize(named), action) + also + ") " + h.Call + "(" + handed + "); ", h.At.Span);
            }
        }

        // What a method and those it hands its context on to read of it
        (ITypeSymbol Value, bool Button) ReadThrough(IMethodSymbol method, Dictionary<IMethodSymbol, ContextRead> taking)
        {
            ITypeSymbol value = null;
            bool button = false;
            var seen = new HashSet<IMethodSymbol>(SymbolEqualityComparer.Default);
            var next = new Stack<IMethodSymbol>();
            next.Push(method);
            while (next.Count > 0)
            {
                var at = next.Pop();
                if (!seen.Add(at) || !taking.TryGetValue(at, out var read))
                    continue;
                value = value ?? read.Value;
                button |= read.Button;
                foreach (var on in read.Handed)
                    next.Push(on);
            }
            return (value, button);
        }

        void Taken(IMethodSymbol method, Dictionary<IMethodSymbol, ContextRead> taking)
        {
            method = method.OriginalDefinition;
            if (taking.ContainsKey(method) || !(method.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is MethodDeclarationSyntax declared))
                return;
            var read = taking[method] = ContextReads(declared, ModelOf(declared));
            foreach (var on in read.Handed)
                Taken(on, taking);
        }

        // A lambda's lines as a method of the class's
        void LambdaCalled(AnonymousFunctionExpressionSyntax lambda, HeardBy handler, string name, Rewrite to, CachedModel m, Dictionary<IMethodSymbol, ContextRead> taking)
        {
            var read = ContextReads(lambda, m);
            handler.Call = name;
            handler.Takes = read.Any;
            (handler.Value, handler.Button) = (read.Value, read.Button);
            foreach (var on in read.Handed)
            {
                Taken(on, taking);
                var (value, button) = ReadThrough(on, taking);
                handler.Value = handler.Value ?? value;
                handler.Button |= button;
            }
            string parameter = (m.GetSymbolInfo(lambda).Symbol as IMethodSymbol)?.Parameters.FirstOrDefault()?.Name;
            to.Write(" void " + name + "(" + (read.Any ? "global::" + ContextStruct + " " + parameter : "") + ") ", lambda.Span);
            if (lambda.Body is BlockSyntax)
            {
                CopyWith(to, lambda.Body.Span, read.Changes);
                return;
            }
            to.Write("{ ");
            CopyWith(to, lambda.Body.Span, read.Changes);
            to.Write("; }");
        }

        // What `code` (a handler, or a method handed the context on) reads of its context, with each read's own text
        ContextRead ContextReads(SyntaxNode code, CachedModel m)
        {
            var read = new ContextRead();
            var body = code is AnonymousFunctionExpressionSyntax lambda ? lambda.Body : (SyntaxNode)((MethodDeclarationSyntax)code).Body ?? ((MethodDeclarationSyntax)code).ExpressionBody;
            foreach (var id in body?.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>() ?? Enumerable.Empty<IdentifierNameSyntax>())
            {
                if (!(m.GetSymbolInfo(id).Symbol is IParameterSymbol parameter) || !IsContext(parameter.Type))
                    continue;
                read.Any = true;
                if (id.Parent is ArgumentSyntax argument && argument.Parent?.Parent is InvocationExpressionSyntax given && m.GetSymbolInfo(given).Symbol is IMethodSymbol handed
                    && handed.DeclaringSyntaxReferences.Length > 0 && !handed.IsGenericMethod)
                {
                    read.Handed.Add(handed.OriginalDefinition);
                    continue;
                }
                if (!(id.Parent is MemberAccessExpressionSyntax asked) || asked.Expression != id)
                {
                    read.Why = read.Why ?? $"`{id}` can only be read here, not kept. Keep its value, like `{id}.ReadValue<Vector2>()`.";
                    continue;
                }
                var call = asked.Parent as InvocationExpressionSyntax;
                switch (asked.Name.Identifier.ValueText)
                {
                    case "started": case "performed": case "canceled":
                        continue;
                    case "ReadValueAsButton" when call != null:
                        read.Button = true;
                        read.Changes.Add(new Rewrite(call.Span).Write(id + ".pressed", call.Span));
                        continue;
                    case "ReadValue" when call != null && m.GetSymbolInfo(call).Symbol is IMethodSymbol { TypeArguments: { Length: 1 } types }:
                        if (ActionPurr(types[0]) == null)
                            read.Why = read.Why ?? $"Simulated code can read an action as a `float`, `int`, `Vector2` or `Vector3`, not as `{Describe(types[0])}`." + (types[0].SpecialType == SpecialType.System_Boolean ? $" For a button, use `{id}.ReadValueAsButton()`." : "");
                        read.Value = read.Value ?? types[0];
                        read.Changes.Add(new Rewrite(call.Span).Write(ActionPurr(types[0]) switch { "float" => id + ".value.x", "int" => "((int)" + id + ".value.x)", "float2" => "((global::UnityEngine.Vector2)" + id + ".value)", _ => id + ".value" }, call.Span));
                        continue;
                    case "phase":
                        read.Why = read.Why ?? $"`{id}.phase` isn't available in simulated code. Use `{id}.started`, `{id}.performed` or `{id}.canceled`.";
                        continue;
                    case "time": case "startTime": case "duration":
                        read.Why = read.Why ?? $"`{id}.{asked.Name}` is this machine's clock. Count ticks instead, in a [Simulate] method while `IsPressed()`.";
                        continue;
                    default:
                        read.Why = read.Why ?? $"`{id}.{asked.Name}` is only on this player's machine. Simulated code can read its value and whether it `started`, `performed` or was `canceled`.";
                        continue;
                }
            }
            return read;
        }

        // Why a callback subscribed in the simulation's code can't be the match's, for its refusal; null for one that is
        string CallbackRefused(AssignmentExpressionSyntax set, CachedModel m)
        {
            var on = (MemberAccessExpressionSyntax)set.Left;
            if (ActionPathOf(on.Expression, m).Why is string why)
                return why;
            var type = set.FirstAncestorOrSelf<ClassDeclarationSyntax>() is ClassDeclarationSyntax inside ? m.GetDeclaredSymbol(inside) as INamedTypeSymbol : null;
            var around = set.FirstAncestorOrSelf<MethodDeclarationSyntax>();
            if (type == null || !IsIdentity(type) || around == null || around.Modifiers.Any(SyntaxKind.StaticKeyword))
                return "Subscribe in a method of the object's own class.";
            if (!(set.Parent is ExpressionStatementSyntax || set.Parent is ArrowExpressionClauseSyntax) || set.Ancestors().TakeWhile(a => a != around).Any(a => a is AnonymousFunctionExpressionSyntax || a is LocalFunctionStatementSyntax))
                return $"Write it on a line of its own in `{around.Identifier.ValueText}`.";
            var handed = Strip(set.Right);
            if (handed is AnonymousFunctionExpressionSyntax lambda)
            {
                var captured = lambda.Body.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>().FirstOrDefault(id => !NamesArgument(id) && m.GetSymbolInfo(id).Symbol is ISymbol held && (held is ILocalSymbol || held is IParameterSymbol { IsThis: false })
                    && !held.DeclaringSyntaxReferences.Any(r => r.SyntaxTree == lambda.SyntaxTree && lambda.Span.Contains(r.Span)));
                if (captured != null)
                    return $"A callback runs in later ticks, so it can't use the local `{captured}`. Keep it in a field.";
                return ContextReads(lambda, m).Why;
            }
            var method = SubscribedMethod(handed, m);
            if (method == null || !(handed is IdentifierNameSyntax || handed is MemberAccessExpressionSyntax { Expression: ThisExpressionSyntax _ }) || method.IsGenericMethod
                || !(method.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is MethodDeclarationSyntax declared) || Entries.Any(k => Has(method, k)))
                return "Use a method of this class (`+= OnJump;`) or a lambda written here.";
            return ContextReads(declared, ModelOf(declared)).Why;
        }

        HashSet<IMethodSymbol> callbackHandlers;

        // Whether simulated code subscribes a method to an action: where that is refused, the subscription says why, and
        // the method nothing more
        bool HandlesAction(IMethodSymbol method)
        {
            if (callbackHandlers == null)
            {
                callbackHandlers = new HashSet<IMethodSymbol>(SymbolEqualityComparer.Default);
                var reached = ReachedOnce();
                foreach (var tree in GameTrees(CallbackNames))
                    foreach (var set in tree.All<AssignmentExpressionSyntax>().Where(MayBeCallback))
                        if (IsCallback(set, ModelOf(tree)) && SimulationSubscribes(set, ModelOf(tree), reached) && SubscribedMethod(set.Right, ModelOf(tree)) is IMethodSymbol handler)
                            callbackHandlers.Add(handler);
            }
            return callbackHandlers.Contains(method.OriginalDefinition);
        }

        // The action as the code names it, a local by what it was given
        string ActionWritten(ExpressionSyntax action, CachedModel m)
        {
            var e = Strip(action);
            var locals = e.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>().Where(id => m.GetSymbolInfo(id).Symbol is ILocalSymbol).ToList();
            string text = e.ToString();
            foreach (var id in locals.OrderByDescending(id => id.SpanStart))
                if (ActionLocalValue((ILocalSymbol)m.GetSymbolInfo(id).Symbol) is ExpressionSyntax given)
                    text = text.Substring(0, id.SpanStart - e.SpanStart) + "(" + ActionWritten(given, ModelOf(given)) + ")" + text.Substring(id.Span.End - e.SpanStart);
            return OneSpaced(text);
        }

        // The name an action goes by: `Jump` of `controls.Player.Jump`, `fire` of `fire.action`, "Move" of FindAction("Move")
        static string ActionLastName(ExpressionSyntax action, CachedModel m)
        {
            string name = null;
            switch (Strip(action))
            {
                case MemberAccessExpressionSyntax access when access.Name.Identifier.ValueText == "action": return ActionLastName(access.Expression, m);
                case MemberAccessExpressionSyntax access: name = access.Name.Identifier.ValueText; break;
                case IdentifierNameSyntax id: name = id.Identifier.ValueText; break;
                case InvocationExpressionSyntax call when call.ArgumentList.Arguments.Count > 0: name = m.GetConstantValue(call.ArgumentList.Arguments[0].Expression).Value as string; break;
                case ElementAccessExpressionSyntax element: name = m.GetConstantValue(element.ArgumentList.Arguments[0].Expression).Value as string; break;
            }
            name = new string((name ?? "action").Substring((name ?? "action").LastIndexOf('/') + 1).Where(c => char.IsLetterOrDigit(c) || c == '_').ToArray()).TrimStart('_');
            return name.Length == 0 || char.IsDigit(name[0]) ? "action" + name : name;
        }
    }
}
