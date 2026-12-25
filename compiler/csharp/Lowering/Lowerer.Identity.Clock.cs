// Unity's clock, as the match's: what runs later runs in the match's time, in a task the match holds (a snapshot has
// it, rollback takes it back, a player who joins gets it). A coroutine (`IEnumerator` made with `yield`) is an async
// function, statement for statement: each `yield` is a wait, `StartCoroutine(M())` the call that starts it (its
// value Purr's `Task`, which `StopCoroutine` cancels). `Invoke(nameof(M), seconds)` sends the entity an event of the
// method's own whose handler waits and calls it, `InvokeRepeating` one that calls it again and again, and
// `Destroy(gameObject, seconds)` an event of the world's whose handler waits and destroys. Nothing here is in purrc
// or the runtime: Purr's tasks are what a developer would write by hand.

using System;
using System.Collections.Generic;
using System.Linq;
using System.Threading;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // A test or HUD can be the only code in its assembly. It bypasses lowering entirely.
        public static IEnumerable<KeyValuePair<Location, string>> PlainClockUses(Compilation compilation, CancellationToken cancel)
        {
            if (DetectHost(compilation) == SimulationHost.Godot)
                yield break;
            var copy = compilation.Clone();
            foreach (var use in PlainClockUses(copy.SyntaxTrees, tree => copy.GetSemanticModel(tree), null, cancel))
                yield return use;
        }

        static IEnumerable<KeyValuePair<Location, string>> PlainClockUses(IEnumerable<SyntaxTree> sources,
            Func<SyntaxTree, CachedModel> modelOf, Lowerer lowering, CancellationToken cancel)
        {
            // Avoid binding common names like t, time and tick in unrelated method bodies.
            // A global alias or static import can make Match available without naming it in this file.
            bool global = sources.Any(t => t.GetCompilationUnitRoot(cancel).Usings.Any(u => u.GlobalKeyword.RawKind != 0
                && (u.Alias != null || u.StaticKeyword.RawKind != 0)));
            foreach (var tree in sources)
            {
                cancel.ThrowIfCancellationRequested();
                if (!global && !MayHave(tree, "Match"))
                    continue;
                CachedModel m = null;
                foreach (var id in tree.All<IdentifierNameSyntax>())
                {
                    string name = id.Identifier.ValueText;
                    if (!MatchClockNames.Contains(name) || char.IsUpper(name[0]))
                        continue;
                    m ??= modelOf(tree);
                    var symbol = m.GetSymbolInfo(id, cancel).Symbol;
                    if (!IsMatchClock(symbol) || !IsPurrApi(symbol) || InNameOf(id)
                        || lowering != null && lowering.ClockHandled(id, m))
                        continue;
                    string fix = name == "tick"
                        ? "During a match, use `PurrRunner.current.status.predictedTick` or `PurrRunner.current.status.verifiedTick`."
                        : $"For this machine's clock use `UnityEngine.Time.{(name == "dt" ? "deltaTime" : name == "t" ? "time" : name)}`. For match time, use a [Simulate] method.";
                    var at = id.Parent is MemberAccessExpressionSyntax access && access.Name == id ? (SyntaxNode)access : id;
                    yield return new KeyValuePair<Location, string>(at.GetLocation(), $"`Match.{name}` isn't available in plain C#. {fix}");
                }
            }
        }

        // Entry points (including views) have their own clock rules. Helpers and getters can
        // only be classified after WriteReached has followed the simulation's calls.
        bool ClockHandled(IdentifierNameSyntax id, CachedModel m)
        {
            var owner = id.FirstAncestorOrSelf<AccessorDeclarationSyntax>() is AccessorDeclarationSyntax accessor
                ? m.GetDeclaredSymbol(accessor) : Writer(id, m);
            var method = owner as IMethodSymbol ?? (owner as IPropertySymbol)?.GetMethod;
            // A value type's constructor and properties are checked with the type. A getter
            // refused where simulated code names it already has a diagnostic there.
            if (method?.ContainingType is INamedTypeSymbol type && type.IsValueType && queued.Contains(type.OriginalDefinition)
                && (method.MethodKind == MethodKind.Constructor || method.AssociatedSymbol is IPropertySymbol))
                return true;
            if (method?.AssociatedSymbol is IPropertySymbol property &&
                (staticCode.ContainsKey(property) || propertiesJudged.TryGetValue(property, out var reason) && reason != null))
                return true;
            return method != null && (lowered.Contains(method.OriginalDefinition) || queued.Contains(method.OriginalDefinition) || madeCalls.Contains(method)
                || Entries.Any(k => Has(method, k)) && !(Has(method, "Command") && Has(method, "Local")));
        }

        // Unity waits a frame where it is asked to wait no time, and the simulation's frame is the tick
        const string OneTick = "await Wait.Ticks(1);";
        // ...and `WaitForFixedUpdate` for a tick with the fixed step, on whose side the coroutine goes on (Identity.TimeScale)
        const string OneStep = "await Wait.Steps(1);";

        const string Waits = "Use `yield return null`, `new WaitForSeconds(seconds)`, `new WaitUntil(() => ready)`, another coroutine (`yield return Other();`) or what `StartCoroutine` returned.";

        static bool IsEnumerator(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.Name == "IEnumerator" && !n.IsGenericType && n.ContainingNamespace?.ToDisplayString() == "System.Collections";

        // What `StartCoroutine` returns: Purr's `Task`, a handle of the task started
        static bool IsCoroutineHandle(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "Coroutine" && IsUnity(n);

        // Whether a method's code waits: `async`, or a coroutine
        static bool IsWaiting(IMethodSymbol method) => method.IsAsync || IsEnumerator(method.ReturnType);

        static IEnumerable<YieldStatementSyntax> Yields(SyntaxNode body) =>
            body.DescendantNodes(n => !(n is AnonymousFunctionExpressionSyntax) && !(n is LocalFunctionStatementSyntax)).OfType<YieldStatementSyntax>();

        // A coroutine is lowered where it makes what it returns, with `yield`. One that hands on another's
        // (`IEnumerator Fade() => FadeTo(0);`) has no statement to lower: said, with what to write.
        bool CoroutineKept(MethodDeclarationSyntax syntax, IMethodSymbol method)
        {
            if (!IsEnumerator(method.ReturnType) || Yields(syntax).Any())
                return true;
            // Refused here, so nothing more is said of it as plain C#
            lowered.Add(method.OriginalDefinition);
            Report(syntax.ReturnType, "PCS0116", $"`{method.Name}` returns an IEnumerator but never yields. Wait for the other coroutine with `yield return Other();`, or make the method `void`.");
            return false;
        }

        // ---- yield ----

        // A `yield` as the lines it is: one wait, or the test that guards it. Null where it is refused (said, once:
        // a statement that is one line is asked for first as that line).
        readonly HashSet<YieldStatementSyntax> yieldsRefused = new HashSet<YieldStatementSyntax>();

        List<string> Yielded(YieldStatementSyntax y)
        {
            if (yieldsRefused.Contains(y))
                return null;
            var lines = YieldedLines(y);
            if (lines == null)
                yieldsRefused.Add(y);
            return lines;
        }

        List<string> YieldedLines(YieldStatementSyntax y)
        {
            var inside = y.Ancestors().FirstOrDefault(a => a is BaseMethodDeclarationSyntax || a is AnonymousFunctionExpressionSyntax || a is LocalFunctionStatementSyntax || a is AccessorDeclarationSyntax);
            if (!(inside is MethodDeclarationSyntax method && model.GetDeclaredSymbol(method) is IMethodSymbol symbol && IsEnumerator(symbol.ReturnType)))
            {
                Report(y, "PCS0116", "Iterators aren't supported in simulated code. Build a `List<T>` and return it. (A coroutine returns `IEnumerator`.)");
                return null;
            }
            if (y.IsKind(SyntaxKind.YieldBreakStatement))
                return new List<string> { "return;" };
            var value = Strip(y.Expression);
            // `yield return null;`, and any number: the next frame, which is the next tick
            if (value.IsKind(SyntaxKind.NullLiteralExpression) || value.IsKind(SyntaxKind.DefaultLiteralExpression) || value.IsKind(SyntaxKind.NumericLiteralExpression))
                return new List<string> { OneTick };
            var type = model.GetTypeInfo(value).Type as INamedTypeSymbol;
            // `yield return wait;` of a wait kept: a field's is the one it was made with, a local's its seconds
            value = KeptWait(value, model) ?? value;
            if (IsWaitForSeconds(type) && !(value is BaseObjectCreationExpressionSyntax) && model.GetSymbolInfo(value).Symbol is ILocalSymbol or IParameterSymbol)
                return Seconds(value);
            if (value is BaseObjectCreationExpressionSyntax made && type != null && IsUnity(type))
            {
                var arguments = made.ArgumentList == null ? new List<ExpressionSyntax>() : made.ArgumentList.Arguments.Select(a => a.Expression).ToList();
                switch (type.Name)
                {
                    case "WaitForSeconds" when arguments.Count == 1:
                        return Seconds(arguments[0]);
                    case "WaitForFixedUpdate":
                        return new List<string> { OneStep };
                    case "WaitUntil" when arguments.Count == 1:
                    case "WaitWhile" when arguments.Count == 1:
                    {
                        if (!(Strip(arguments[0]) is LambdaExpressionSyntax lambda && lambda.Body is ExpressionSyntax test))
                        {
                            Report(arguments[0], "PCS0508", $"Write `{type.Name}`'s test as a lambda of one expression: `yield return new {type.Name}(() => {(type.Name == "WaitUntil" ? "ready" : "busy")});`");
                            return null;
                        }
                        // Unity tests at once and then every frame: so does the loop
                        string condition = Condition(test);
                        if (type.Name == "WaitUntil")
                            condition = Strip(test) is IdentifierNameSyntax || Strip(test) is MemberAccessExpressionSyntax || Strip(test) is InvocationExpressionSyntax ? "!" + condition : "!(" + condition + ")";
                        return new List<string> { "while (" + condition + ") " + OneTick };
                    }
                    case "WaitForSecondsRealtime" when arguments.Count == 1: // The ticks' own time, whatever the match's scale (Identity.TimeScale)
                        return new List<string> { "await Wait.UnscaledSeconds(" + Expression(arguments[0]) + ");" };
                    case "WaitForEndOfFrame":
                        Report(value, "PCS0508", "`WaitForEndOfFrame` isn't supported in simulated code. Use `yield return null;` to wait a tick.");
                        return null;
                }
                Report(value, "PCS0508", $"`{type.Name}` isn't supported in simulated code. {Waits}");
                return null;
            }
            if (value is InvocationExpressionSyntax call && model.GetSymbolInfo(call).Symbol is IMethodSymbol called)
            {
                // Another coroutine, run to its end here: awaited, in this task's own frame
                if (IsEnumerator(called.ReturnType) && called.DeclaringSyntaxReferences.Length > 0)
                    return new List<string> { "await " + Expression(call) + ";" };
                if (IsUnity(called.ContainingType) && called.Name == "StartCoroutine")
                {
                    string started = Started(call, awaited: true);
                    if (started == null)
                        return null;
                    if (!KeepsStarted())
                        return new List<string> { "await " + started + ";" };
                    // A coroutine of its own, as Unity's is, where a stop can tell (Identity.Stops, KeepsStarted)
                    string kept = FreshLocal(y, "started");
                    return new List<string> { "{", "    Task " + kept + " = " + started + ";", "    await " + kept + ";", "}" };
                }
            }
            if (IsCoroutineHandle(type))
                return new List<string> { "await " + Expression(value) + ";" };
            // A scene's load, or the operation kept of one: the tick after it (Identity.Scenes)
            if (IsAsyncOperation(type))
                return SceneYield(value);
            if (type != null && IsUnity(type) && type.Name.StartsWith("Wait", StringComparison.Ordinal))
            {
                Report(value, "PCS0508", type.Name == "WaitForSeconds" && model.GetSymbolInfo(value).Symbol is IFieldSymbol
                    ? $"`{value}` can be kept in a field only where the field is made with a constant: `readonly WaitForSeconds {value} = new WaitForSeconds(0.5f);`. Otherwise yield a new one: `yield return new WaitForSeconds(seconds);`"
                    : $"Create the wait where you yield it: `yield return new {type.Name}({(type.Name == "WaitForSeconds" ? "seconds" : type.Name == "WaitUntil" || type.Name == "WaitWhile" ? "() => ..." : "")});`");
                return null;
            }
            Report(value, "PCS0508", $"A simulated coroutine can't wait for `{value}`. {Waits}");
            return null;
        }

        // A coroutine whose first statement is a wait purrc is sure of: `yield return null;`, a number, `default`,
        // `new WaitForFixedUpdate()`, and `new WaitForSeconds(t)` or `WaitForSecondsRealtime` of any time (a tick at
        // least). Its first step, which runs inside the call that starts it, goes through none of its queries,
        // so the call passes none of them, and the method that starts it reads nothing of those entities for its sake:
        // the task finds its rows itself once it has waited.
        // Not a `WaitUntil` or `WaitWhile` (a loop that may not run once), nor `yield return Other();`.
        bool WaitsFirst(IMethodSymbol method)
        {
            if (method == null || !IsStoppable(method) || !(method.DeclaringSyntaxReferences[0].GetSyntax() is MethodDeclarationSyntax syntax)
                    || syntax.Body == null || syntax.Body.Statements.Count == 0
                    || !(syntax.Body.Statements[0] is YieldStatementSyntax first) || !first.IsKind(SyntaxKind.YieldReturnStatement))
                return false;
            var value = Strip(first.Expression);
            if (value.IsKind(SyntaxKind.NullLiteralExpression) || value.IsKind(SyntaxKind.DefaultLiteralExpression) || value.IsKind(SyntaxKind.NumericLiteralExpression))
                return true;
            var m = ModelOf(first);
            value = KeptWait(value, m) ?? value;
            if (value.SyntaxTree != first.SyntaxTree)
                m = ModelOf(value);
            if (!(value is BaseObjectCreationExpressionSyntax made) || !(m.GetTypeInfo(value).Type is INamedTypeSymbol type) || !IsUnity(type))
                return false;
            return type.Name == "WaitForFixedUpdate" || (type.Name == "WaitForSeconds" || type.Name == "WaitForSecondsRealtime") && made.ArgumentList?.Arguments.Count == 1;
        }

        static bool IsWaitForSeconds(ITypeSymbol type) => type?.Name == "WaitForSeconds" && IsUnity(type as INamedTypeSymbol);

        // `static readonly WaitForSeconds beat = new WaitForSeconds(0.5f);`: the wait a field is made with, where nothing
        // gives the field another and its seconds are a constant, so it is the same made at each yield (which Unity's
        // code keeps it from doing to make no garbage). Null for anything else.
        ExpressionSyntax KeptWait(ExpressionSyntax value, CachedModel m)
        {
            if (!(m.GetSymbolInfo(value).Symbol is IFieldSymbol field) || !(IsWaitForSeconds(field.Type) || field.Type.Name == "WaitForFixedUpdate" && IsUnity(field.Type as INamedTypeSymbol))
                || !(field.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax { Initializer: not null } declared)
                || !(Strip(declared.Initializer.Value) is BaseObjectCreationExpressionSyntax made))
                return null;
            var arguments = made.ArgumentList?.Arguments ?? default;
            if (arguments.Count > 0 && !ModelOf(made).GetConstantValue(arguments[0].Expression).HasValue)
                return null;
            if (!field.IsReadOnly && field.ContainingType.DeclaringSyntaxReferences.Any(part => part.GetSyntax().Under<AssignmentExpressionSyntax>()
                    .Any(set => (Strip(set.Left) as SimpleNameSyntax ?? (Strip(set.Left) as MemberAccessExpressionSyntax)?.Name)?.Identifier.ValueText == field.Name && Same(ModelOf(set).GetSymbolInfo(set.Left).Symbol, field))))
                return null;
            return made;
        }

        // `new WaitForSeconds(t)`: the match's seconds, as whole ticks, which follow the match's time scale. A tick at
        // least, whatever the number, as Unity waits a frame at least: `Wait.Seconds` does
        List<string> Seconds(ExpressionSyntax seconds) => new List<string> { "await Wait.Seconds(" + Expression(seconds) + ");" };

        // A name nothing the code can name has: `wanted`, with a number where that's taken.
        string FreshLocal(SyntaxNode at, string wanted)
        {
            string name = wanted;
            var member = at.Ancestors().OfType<MemberDeclarationSyntax>().First();
            for (int n = 2; member.DescendantTokens().Any(t => t.IsKind(SyntaxKind.IdentifierToken) && t.ValueText == name)
                || model.LookupSymbols(at.SpanStart, name: name).Length > 0 || code != null && code.Taken.Contains(name); n++)
                name = wanted + n;
            return name;
        }

        void Yield(YieldStatementSyntax y, int depth)
        {
            var lines = Yielded(y);
            if (lines == null)
                return;
            // In a coroutine a name stops (Identity.Stops), each wait is followed by the test that ends it
            string stopped = y.IsKind(SyntaxKind.YieldBreakStatement) ? null : StoppedCheck();
            foreach (var line in lines)
            {
                // ...and a loop that tests each tick ends inside
                if (stopped != null && line.StartsWith("while (", StringComparison.Ordinal) && line.EndsWith(") " + OneTick, StringComparison.Ordinal))
                {
                    Line(depth, line.Substring(0, line.Length - OneTick.Length - 1));
                    Line(depth, "{");
                    Line(depth + 1, OneTick);
                    Line(depth + 1, stopped);
                    Line(depth, "}");
                    stopped = null;
                    continue;
                }
                Line(depth, line);
            }
            if (stopped != null)
                Line(depth, stopped);
        }

        // ---- StartCoroutine, StopCoroutine ----

        // `StartCoroutine(M(arguments))` is the call of M: an async function's call starts its task, which runs until
        // it first waits inside the code that started it, as Unity's does. Null where it is refused (said).
        string Started(InvocationExpressionSyntax call, bool awaited = false)
        {
            var receiver = ReceiverOf(call);
            if (code == null)
            {
                RefuseAt(call, "PCS0508", "A coroutine can only be started in a method of a simulated class: `StartCoroutine(M());`");
                return null;
            }
            // By a name written where it starts (`StartCoroutine(nameof(Flash))`, `StartCoroutine("Blink", 2)`): the call of
            // that coroutine, which a stop by the name finds (Identity.Stops)
            if (StartedName(model, call) != null)
                return StartByName(call, awaited);
            var arguments = call.ArgumentList.Arguments;
            var routine = arguments.Count == 1 ? Strip(arguments[0].Expression) : null;
            if (!(routine is InvocationExpressionSyntax inner && model.GetSymbolInfo(inner).Symbol is IMethodSymbol method && IsEnumerator(method.ReturnType) && method.DeclaringSyntaxReferences.Length > 0))
            {
                bool byName = arguments.Count > 0 && model.GetTypeInfo(arguments[0].Expression).Type?.SpecialType == SpecialType.System_String;
                RefuseAt(call, "PCS0508", byName
                        ? "`StartCoroutine` needs a fixed coroutine name. Use `StartCoroutine(M());`."
                        : "Call the coroutine where you start it, `StartCoroutine(M());`. It can't be kept in a variable first.");
                return null;
            }
            // Whose coroutine it is (the object `StartCoroutine` is called on) and whose code it runs (the object its
            // method is called on): the simulation's task runs with the fields of the entity it belongs to, so the
            // two are one object
            bool mine = receiver == null || Strip(receiver) is ThisExpressionSyntax;
            var innerReceiver = ReceiverOf(inner);
            bool runsMine = innerReceiver == null || Strip(innerReceiver) is ThisExpressionSyntax;
            if (!mine || !runsMine)
                return AnothersStart(call, receiver, inner, innerReceiver, method, mine, runsMine, awaited);
            if (!awaited)
                StartHint(call, method);
            return Expression(inner);
        }

        // A [Simulate] method that starts tasks runs for one entity after another: its tasks run in the order they
        // start, until each first waits. Whether it does is the schedule's to say, not a rule known here: the hint
        // asks, so it is said where the schedule gives that reason for the method and nowhere else, and goes by
        // itself the day a method that starts a task keeps its threads. Its words say what the schedule says and what
        // this line does, and promise nothing of the method's other lines. `other` names the object the task is of
        // where it is another's.
        void StartHint(InvocationExpressionSyntax call, IMethodSymbol method, string other = null)
        {
            if (!RunBySystem() || IsWaiting(code.Method))
                return;
            // A function a method calls is not what the schedule names: its callers are
            string kept = code.Entry ? $"`{code.Said}`" : $"the methods that call `{code.Said}`";
            string send = other == null ? $"`{EntityWord}.Send(" : $"`{other}.{EntityWord}.Send(";
            string heard = other == null ? "" : $" in `{method.ContainingType.Name}`";
            ReportThread(call, "PCS0915", $"Starting `{method.Name}` here keeps {kept} on one thread. If many entities start one in a tick, send an event instead ({send}new {method.Name}Asked());`) and make it `[On<{method.Name}Asked>] IEnumerator {method.Name}({method.Name}Asked asked)`{heard}.", asks: StartKeeps);
        }

        // `other.StartCoroutine(other.Flash())`: a coroutine of another object, which is that object's in Unity (it
        // ends with that object, and that object's StopAllCoroutines stops it). It is the task started for another
        // entity: the statement is an Edit of the
        // other's entity (Identity.References, WriteOf: `ChangedOn`), and the coroutine's call in its block is handed
        // the component the Edit changes, so the task is that entity's and its first step runs here, inside this
        // call, as Unity's does. Null where it is refused (said): a coroutine started for one object with another's
        // code, waited for here, or started inside a larger expression.
        string AnothersStart(InvocationExpressionSyntax call, ExpressionSyntax receiver, InvocationExpressionSyntax inner, ExpressionSyntax innerReceiver, IMethodSymbol method, bool mine, bool runsMine, bool awaited)
        {
            string name = method.Name;
            if (mine)
            {
                RefuseAt(call, "PCS0508", $"`StartCoroutine({inner})` starts `{innerReceiver}`'s coroutine on this object. Use `{innerReceiver}.StartCoroutine({inner});`.");
                return null;
            }
            if (runsMine)
            {
                RefuseAt(call, "PCS0508", $"`{receiver}.StartCoroutine({inner})` starts this object's coroutine on `{receiver}`. Use `StartCoroutine({inner});`, or start one of `{receiver}`'s own.");
                return null;
            }
            var held = HeldOf(receiver, code);
            var runs = HeldOf(innerReceiver, code);
            bool same = held != null && runs != null && (SameKey(held, runs) || Strip(receiver).ToString() == Strip(innerReceiver).ToString());
            if (!same || held.Kind != Hold.Reference || held.Previous)
            {
                RefuseAt(call, "PCS0508", held != null && held.Previous
                    ? $"`{receiver}` is the object as the tick started, which can't start a coroutine. Use `{Strip(receiver).ToString().Replace(".Previous()", "")}.StartCoroutine(...)`."
                    : $"`{receiver}.StartCoroutine({inner})` starts another object's coroutine. Start its own: `{receiver}.StartCoroutine({receiver}.{name}(...));`");
                return null;
            }
            if (awaited)
            {
                RefuseAt(call, "PCS0508", $"This coroutine can't run `{receiver}`'s `{name}` itself. Start it, then wait for it: `routine = {receiver}.StartCoroutine({inner}); yield return routine;`, with a `Coroutine routine;` field.");
                return null;
            }
            if (EditingOf(held) == null)
            {
                RefuseAt(call, "PCS0508", $"Put `{receiver}.StartCoroutine({inner});` on its own line, or keep what it returns in a `Coroutine routine;` field: `routine = {receiver}.StartCoroutine({inner});`");
                return null;
            }
            StartHint(call, method, Strip(receiver).ToString());
            return Expression(inner);
        }

        // The object `other.StartCoroutine(other.Flash())` starts a coroutine of, and `other.CancelInvoke()` moves the
        // counts of (Identity.Stops), a reference: the statement (or the assignment that keeps its `Coroutine`) is an
        // Edit of that entity (Identity.References, WriteOf). Null for any other expression.
        Held ChangedOn(ExpressionSyntax e)
        {
            if (code == null || !(Strip(e) is InvocationExpressionSyntax call) || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method)
                || method.Name != "StartCoroutine" && method.Name != "CancelInvoke" || !IsUnity(method.ContainingType))
                return null;
            var receiver = ReceiverOf(call);
            if (receiver == null || Strip(receiver) is ThisExpressionSyntax)
                return null;
            var held = HeldOf(receiver, code);
            return held != null && held.Kind == Hold.Reference && !held.Previous ? held : null;
        }

        // The methods whose tasks are started for another entity (`TaskForAnother`)
        readonly HashSet<IMethodSymbol> startedForAnother = new HashSet<IMethodSymbol>(SymbolEqualityComparer.Default);

        // What the study takes of a coroutine, or a method that starts one, called for another object
        // (Identity.Facts, `Reach`): the call is in an Edit of that entity, whose component it is handed, so the
        // method is handed its component to change (`mut`: an Edit whose block only reads is purrc's warning, and a
        // task's start needs the component by its name); and so is each coroutine and starter it calls for its own
        // entity, which passes the same component on down to the start. A class none of whose coroutines is started
        // for another object is handed what it was.
        bool TaskForAnother(Facts f, CallSite site, Facts callee, Held through)
        {
            if (callee.Self == null || callee.Entry || callee.Method.MethodKind != MethodKind.Ordinary)
                return false;
            bool another = through != null && through.Kind != Hold.Own && site.Node != null;
            bool down = site.Receiver != null && site.Receiver == f.Self && startedForAnother.Contains(f.Method.OriginalDefinition);
            if (!another && !down || !IsEnumerator(callee.Method.ReturnType) && !StartsTasks(callee.Method))
                return false;
            bool changed = startedForAnother.Add(callee.Method.OriginalDefinition);
            // A coroutine takes its Transform and its other components from the entity too, so one that only reads them
            // is handed them the same way: by an Edit of each, listed with its own component's. What starts it hands on
            // the same (`Reach` raises a method's to what it calls)
            if (IsEnumerator(callee.Method.ReturnType))
            {
                if (callee.Transform != Access.None)
                    changed |= Raise(ref callee.Transform, Access.Write);
                foreach (var part in callee.Components.Where(b => b.Parameter == null && b.Use != Access.None))
                    changed |= Raise(ref part.Use, Access.Write);
            }
            return Raise(ref callee.Self.Use, Access.Write) || changed;
        }

        // A coroutine, or a method that starts one, called for another object (Identity.Entities, `ThroughCall`):
        // `target.TakeDamage(3)`, the coroutine of `target.StartCoroutine(target.Flash())`. Its task is the other
        // object's, as Unity's is: the statement is an Edit of that entity (Identity.References, WriteOf), and the
        // call in its block is handed the component the Edit changes, which starts the task for that entity
        // ("A function starts a task with its component
        // parameter"). The method and each coroutine it starts are handed their component `mut` for it (Facts,
        // `TaskForAnother`). Null where the call is that; what is said, with what to write, where it can't be.
        string TaskThroughRefused(SyntaxNode call, IMethodSymbol original, Held held, ExpressionSyntax receiver, string name, string owner)
        {
            bool routine = IsEnumerator(original.ReturnType);
            if (!routine && (original.MethodKind != MethodKind.Ordinary || !StartsTasks(original)))
                return null;
            SyntaxNode at = call;
            while (at.Parent is ParenthesizedExpressionSyntax)
                at = at.Parent;
            if (routine && at.Parent is YieldStatementSyntax)
                return RefuseAt(call, "PCS0508", $"This coroutine can't run `{receiver}`'s `{name}` itself. Start it, then wait for it: `routine = {receiver}.StartCoroutine({receiver}.{name}(...)); yield return routine;`, with a `Coroutine routine;` field.");
            if (held.Kind == Hold.Reference && held.Previous)
                return RefuseAt(call, "PCS0508", $"`{name}` {(routine ? "is" : "starts")} a coroutine, and `{receiver}` is the object as the tick started, which can't start one. Call it on the current object.");
            if (held.Kind != Hold.Reference)
                return RefuseAt(call, "PCS0508", $"`{name}` {(routine ? "is" : "starts")} a coroutine, and `{receiver}` is only a component. Call it on a field, a local or a parameter that holds the object (`target.{name}(...)`), or in a `foreach` over `FindAll<{owner}>()`.");
            if (EditingOf(held) == null)
                return RefuseAt(call, "PCS0508", $"`{name}` {(routine ? "is" : "starts")} a coroutine on another entity. Call `{receiver}.{name}(...)` on its own line{(routine ? "" : ", then read the result")}.");
            return null;
        }

        // purrc's reason for a per-entity method that starts tasks, by its first words (parallel.c,
        // system_one_thread: "it changes text or lists and starts tasks, which run in the order they start")
        const string StartKeeps = "it changes text or lists and starts tasks";

        // Whether the code being lowered is run by a [Simulate] method, for its entities on threads: one, or a method
        // one calls (a handler, a command and a view run for one entity at a time already)
        bool RunBySystem()
        {
            if (code.Entry)
                return Has(code.Method, "Simulate");
            var seen = new HashSet<IMethodSymbol>(SymbolEqualityComparer.Default);
            bool reaches(Facts from) => from.Calls.Any(site => Same(site.Callee, code.Method)
                || seen.Add(site.Callee) && facts.TryGetValue(site.Callee, out var callee) && reaches(callee));
            return facts.Values.Where(f => f.Entry && Has(f.Method, "Simulate")).ToList().Any(reaches);
        }

        // A plain method that starts a coroutine, or calls one that does (`void Hurt() { hp -= 1; StartCoroutine(Flash()); }`).
        // It is a plain function: purrc starts a task with a function's component parameter, and the task is the
        // entity's that component is of,
        // so `Hurt(reloader)` from a system starts its entity's and `Hurt(target)` in an Edit of another starts that
        // one's. A method that returns a value may start one.
        readonly Dictionary<IMethodSymbol, bool> starters = new Dictionary<IMethodSymbol, bool>(SymbolEqualityComparer.Default);

        bool StartsTasks(IMethodSymbol method)
        {
            method = (method.ReducedFrom ?? method).OriginalDefinition;
            if (starters.TryGetValue(method, out var known))
                return known;
            var seen = new HashSet<IMethodSymbol>(SymbolEqualityComparer.Default);
            bool starts(IMethodSymbol m)
            {
                m = (m.ReducedFrom ?? m).OriginalDefinition;
                if (starters.TryGetValue(m, out var settled))
                    return settled;
                if (!seen.Add(m) || !(Known(m) is Facts f) || f.Entry || IsWaiting(m))
                    return false;
                return f.Starts || f.Calls.Select(site => site.Callee).ToList().Any(starts);
            }
            return starters[method] = starts(method);
        }

        // A stop in the comparison handed to a sort (`items.Sort((a, b) => { StopCoroutine(...); ... })`, a key of
        // `OrderBy`): purrc lets a comparison end no task nor change anything ("a comparison can't end a task: it
        // says whether its first element goes before the second, as often and in whatever order the sort asks"),
        // which is said here in C#'s words. `IsInvoking` only reads, and is let through. Null where the call is in
        // no sort's comparison.
        string StopInSort(InvocationExpressionSyntax call, string word) =>
            SortOf(call) is string name
                ? RefuseAt(call, "PCS0508", $"`{Short(call)}` can't be called in `{name}`'s comparison. {(word == "CancelInvoke" ? "Cancel" : "Stop")} before or after the sort.")
                : null;

        // The sort whose comparison a call is in: null for none.
        static string SortOf(SyntaxNode call)
        {
            foreach (var lambda in call.Ancestors().OfType<LambdaExpressionSyntax>())
            {
                if (!(lambda.Parent is ArgumentSyntax argument && argument.Parent?.Parent is InvocationExpressionSyntax sort
                    && sort.Expression is MemberAccessExpressionSyntax access))
                    continue;
                string name = access.Name.Identifier.ValueText;
                if (name == "Sort" || name == "OrderBy" || name == "OrderByDescending" || name == "ThenBy" || name == "ThenByDescending")
                    return name;
            }
            return null;
        }

        // A task that is a function's is handed the match as a handler's is (purrc: an async function takes the World),
        // so a coroutine and a method that starts one reach another entity as any method does: through
        // the hidden `World` every method that reaches one is given (HiddenParameters), which its caller passes on. What
        // such a coroutine reaches before its first `yield` is the reach of the method that starts it, and what it
        // reaches after is its task's (purrc --schedule says which of each).

        // Whether a call of a coroutine is one Unity runs: started (`StartCoroutine(M())`), or waited for
        // (`yield return M();`). Called any other way, C# makes the coroutine's object and runs none of its code.
        bool CoroutineRuns(InvocationExpressionSyntax call)
        {
            SyntaxNode at = call;
            while (at.Parent is ParenthesizedExpressionSyntax)
                at = at.Parent;
            if (at.Parent is YieldStatementSyntax)
                return true;
            return at.Parent is ArgumentSyntax argument && argument.Parent?.Parent is InvocationExpressionSyntax outer
                && model.GetSymbolInfo(outer).Symbol is IMethodSymbol starter && IsUnity(starter.ContainingType) && (starter.Name == "StartCoroutine" || starter.Name == "StopCoroutine");
        }

        // What is said of a call no task can be started by. Null where the call is right.
        string TaskCallRefused(InvocationExpressionSyntax call, IMethodSymbol original)
        {
            if (IsEnumerator(original.ReturnType) && original.DeclaringSyntaxReferences.Length > 0 && !CoroutineRuns(call))
                return RefuseAt(call, "PCS0508", $"`{original.Name}` is a coroutine. Start it with `StartCoroutine({original.Name}(...));`, or wait for it in another one with `yield return {original.Name}(...);`.");
            return null;
        }

        // `StopCoroutine(routine)`: the task is cancelled. One that ended, or a `null`, is no error in Purr.
        string Stopped(InvocationExpressionSyntax call)
        {
            if (StopInSort(call, "StopCoroutine") is string inSort)
                return inSort;
            var arguments = call.ArgumentList.Arguments;
            var routine = arguments.Count == 1 ? Strip(arguments[0].Expression) : null;
            if (routine != null && IsCoroutineHandle(model.GetTypeInfo(routine).Type))
                return Expression(routine) + ".Cancel()";
            // By its name: every one of that name this entity has running (Identity.Stops)
            if (routine != null && (model.GetConstantValue(routine).Value is string || model.GetTypeInfo(routine).Type?.SpecialType == SpecialType.System_String))
                return StoppedByName(call);
            string made = routine is InvocationExpressionSyntax again && model.GetSymbolInfo(again).Symbol is IMethodSymbol method && IsEnumerator(method.ReturnType) ? method.Name : null;
            return RefuseAt(call, "PCS0508", made != null
                ? $"`StopCoroutine({made}(...))` stops nothing, because it creates a new coroutine. Use `StopCoroutine(nameof({made}));`."
                : "`StopCoroutine` needs the method's name (`StopCoroutine(nameof(M));`) or what `StartCoroutine` returned (`routine = StartCoroutine(M());`, then `StopCoroutine(routine);`).");
        }

        // ---- Invoke, InvokeRepeating ----

        // A method called later: the event its entity is sent, and the handler that waits and calls it
        sealed class LaterCall
        {
            public INamedTypeSymbol Type;
            public IMethodSymbol Method;
            public bool Repeats;
            public string Event, Handler;
            public Location From;
        }

        readonly List<LaterCall> laterCalls = new List<LaterCall>();

        // The methods an `Invoke` names: what each needs of its entity, the class needs
        readonly HashSet<IMethodSymbol> invokedLater = new HashSet<IMethodSymbol>(SymbolEqualityComparer.Default);

        // The method `Invoke(nameof(M), seconds)` names, on the class whose method calls it. Null with why where it
        // names none the simulation can call.
        static IMethodSymbol InvokedMethod(CachedModel m, INamedTypeSymbol type, InvocationExpressionSyntax call, out string why)
        {
            why = null;
            var arguments = call.ArgumentList.Arguments;
            string word = (m.GetSymbolInfo(call).Symbol as IMethodSymbol)?.Name ?? "Invoke";
            if (arguments.Count == 0 || !(m.GetConstantValue(arguments[0].Expression).Value is string name))
            {
                why = $"`{word}` needs a fixed method name: `{word}(nameof(M), ...)`.";
                return null;
            }
            var named = type.GetMembers(name).OfType<IMethodSymbol>().Where(c => c.MethodKind == MethodKind.Ordinary && !c.IsStatic).ToList();
            var method = named.FirstOrDefault(c => c.Parameters.Length == 0 && !c.IsGenericMethod);
            if (method == null)
            {
                why = named.Count == 0
                    ? $"`{type.Name}` has no method `void {name}()` for `{word}` to call."
                    : $"`{word}` can only call a method with no parameters. Write `void {name}Later() => {name}(...);` and name that.";
                return null;
            }
            if (Entries.Any(k => Has(method, k)))
            {
                why = $"`{name}` is a [{Entries.First(k => Has(method, k))}] method, which only the simulation calls. Move the code into another method and name that.";
                return null;
            }
            if (IsEnumerator(method.ReturnType))
            {
                why = $"`{name}` is a coroutine. Start it with `StartCoroutine({name}());` and wait inside it.";
                return null;
            }
            return method;
        }

        // What the facts take of an `Invoke`: the code sends its own entity an event, and the method named is the
        // simulation's code as the caller is.
        void InvokeAsked(Facts f, InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!IsUnity(method.ContainingType) || method.ContainingType.Name != "MonoBehaviour" || f.Identity == null)
                return;
            if (method.Name == "StartCoroutine")
                f.Starts = true;
            StoppingAsked(f, call, method);
            if (method.Name != "Invoke" && method.Name != "InvokeRepeating")
                return;
            var receiver = ReceiverOf(call);
            if (receiver != null && !(Strip(receiver) is ThisExpressionSyntax))
                return;
            var target = InvokedMethod(f.Model, f.Identity, call, out _);
            if (target == null)
                return;
            f.Entity = true;
            f.Later.Add(target);
            invokedLater.Add(target);
        }

        // `Invoke(nameof(M), seconds)` and `InvokeRepeating(nameof(M), seconds, every)`: the entity is sent an event
        // of the method's own, handled at the end of the tick by a task that waits and calls it. The task is the
        // entity's (it ends with it, as Unity's ends with the object), and sending keeps a [Simulate] method on
        // every thread, where starting a task would not.
        string InvokedLater(InvocationExpressionSyntax call, IMethodSymbol unity)
        {
            bool repeats = unity.Name == "InvokeRepeating";
            var receiver = ReceiverOf(call);
            if (code?.Identity == null || receiver != null && !(Strip(receiver) is ThisExpressionSyntax))
                return RefuseAt(call, "PCS0508", $"`{unity.Name}` only works on this object. Send the other entity an event instead (`other.{EntityWord}.Send(new Woken());`), and handle it in its [On<Woken>] method.");
            var target = InvokedMethod(model, code.Identity, call, out var why);
            if (target == null)
                return RefuseAt(call, "PCS0508", why);
            // What runs later is a task, which is handed no player's devices (Identity.Input)
            if (Known(target) is Facts invoked && (invoked.Devices && invoked.DevicesParameter == null || invoked.Screen && invoked.InputParameter == null))
                return RefuseAt(call, "PCS0510", $"`{target.Name}` {(invoked.Devices ? "reads player input" : "uses the player's camera and screen")}, so `{unity.Name}` can't run it later. Read it in a [Simulate] method and store it in a field.");
            if (Known(target) is Facts invokedRewind && invokedRewind.ViewTime && invokedRewind.ViewTimeParameter == null)
                return RefuseAt(call, "PCS0510", $"`{target.Name}` uses the owning player's view time, so `{unity.Name}` can't run it later. Rewind in a [Simulate] method.");
            var later = laterCalls.FirstOrDefault(l => Same(l.Method, target) && l.Repeats == repeats);
            if (later == null)
            {
                later = new LaterCall
                {
                    Type = code.Identity, Method = target, Repeats = repeats, From = call.GetLocation(),
                    Event = MessageName(code.Identity, target.Name + (repeats ? "_Repeated" : "_Invoked")),
                    Handler = MessageName(code.Identity, target.Name + (repeats ? "_Repeat" : "_Invoke")),
                };
                laterCalls.Add(later);
            }
            Reach(target);
            var arguments = call.ArgumentList.Arguments;
            string value(string parameter) => arguments.FirstOrDefault(a => ParameterOf(a, unity)?.Name == parameter) is ArgumentSyntax given ? Expression(given.Expression) : "0";
            // In a class that cancels, the call carries the count of cancels as it is now (Identity.Stops)
            string asked = AskedCount(code.Identity, target);
            return code.Own + ".Send(" + later.Event + " { seconds = " + value("time") + (repeats ? ", every = " + value("repeatRate") : "") + (asked == null ? "" : ", asked = " + asked) + " })";
        }

        // The events and handlers of the methods called later, written once each after everything they call is known:
        // the handler is handed what the method is, under the method's own names.
        void LaterCalls()
        {
            foreach (var later in laterCalls)
            {
                var known = Known(later.Method);
                if (known == null || identitiesRefused.Contains(later.Type))
                    continue;
                here = later.From;
                Into(SpaceOf(later.Type), later.Type);
                var bindings = HiddenParameters(known);
                // The handler's entity is `this`: no binding of it (the statics and the queries come after it)
                if (known.Entity)
                    bindings.Remove("Entity " + known.EntityName);
                // What is above the entity is no binding either: the handler asks its World, as every method the
                // simulation runs does (Identity.Places), and hands the method the matrix
                string above = null;
                if (known.AboveHanded)
                {
                    int at = bindings.IndexOf("float4x4 " + known.AboveName);
                    bindings.RemoveAt(at);
                    if (known.World == Access.None)
                        bindings.Insert(at, "World " + known.WorldName);
                    above = known.WorldName + ".ParentToWorld(this)";
                }
                var passed = HiddenNames(known, "this", above);
                string sent = "invoked";
                for (int n = 2; known.Taken.Contains(sent); n++)
                    sent = "invoked" + n;
                // In a class that cancels (Identity.Stops), the handler compares the count it was sent with the
                // component's once it has waited, and takes one from those waiting where the class asks IsInvoking
                var stopping = StoppingOf(later.Type);
                bool counted = stopping.Cancels && stopping.Fields.ContainsKey(later.Method.Name);
                bool used = known.Self != null && known.Self.Use != Access.None;
                string own = used ? known.Self.Name : null;
                if (counted)
                {
                    string component = ComponentName(later.Type);
                    bool changes = stopping.Invoking && !later.Repeats;
                    if (used)
                    {
                        if (changes && known.Self.Use != Access.Write)
                            bindings[bindings.IndexOf(component + " " + own)] = "mut " + component + " " + own;
                    }
                    else
                    {
                        // The name the method's own component has where it uses it, which here it doesn't
                        own = known.Self?.Name;
                        for (int n = 1; own == null || own == sent; n++)
                        {
                            string name = char.ToLowerInvariant(later.Type.Name[0]) + later.Type.Name.Substring(1) + (n == 1 ? "" : n.ToString());
                            if (!known.Taken.Contains(name) && !IsLanguages(name) && name != sent)
                                own = name;
                        }
                        bindings.Add((changes ? "mut " : "") + component + " " + own);
                    }
                }
                // A method that reads nothing of its class still runs for the entities that have it
                else if (!used)
                    bindings.Add("with " + ComponentName(later.Type));
                string ended = counted ? "if (" + sent + ".asked != " + own + "." + stopping.Cancelled(later.Method.Name) + ") return;" : null;
                identityNames.Add(later.Event);
                identityNames.Add(later.Handler);
                if (output.Length > 0)
                    output.Append('\n');
                Line(0, "event " + later.Event);
                Line(0, "{");
                Line(1, "float seconds;");
                if (later.Repeats)
                    Line(1, "float every;");
                if (counted)
                    Line(1, "int asked;");
                Line(0, "}");
                output.Append('\n');
                here = later.Method.Locations.FirstOrDefault(l => l.IsInSource) ?? later.From; // It's the method called that this is
                Line(0, "async event(" + later.Event + " " + sent + ") " + later.Handler + "(" + string.Join(", ", bindings) + ")");
                here = later.From;
                Line(0, "{");
                Line(1, "await Wait.Seconds(" + sent + ".seconds);");
                if (ended != null)
                    Line(1, ended);
                if (counted && stopping.Invoking && !later.Repeats)
                    Line(1, own + "." + stopping.Waiting(later.Method.Name) + " -= 1;");
                string called = Reference(later.Method) + "(" + string.Join(", ", passed) + ");";
                if (later.Repeats)
                {
                    Line(1, "while (true)");
                    Line(1, "{");
                    Line(2, called);
                    Line(2, "await Wait.Seconds(" + sent + ".every);");
                    if (ended != null)
                        Line(2, ended);
                    Line(1, "}");
                }
                else
                {
                    Line(1, called);
                }
                Line(0, "}");
            }
        }

        // What a method is handed with no parameter written, by its own names: what the handler written for it passes.
        static List<string> HiddenNames(Facts callee, string entity, string above)
        {
            var list = new List<string>();
            if (callee.Transform != Access.None)
                list.Add(callee.TransformName);
            if (callee.Self != null && callee.Self.Use != Access.None)
                list.Add(callee.Self.Name);
            foreach (var component in callee.Components.Where(b => b.Parameter == null && b.Use != Access.None))
                list.Add(component.Name);
            if (callee.Time && callee.TimeParameter == null)
                list.Add(callee.TimeName);
            if (PhysicsHanded(callee))
                list.Add(callee.PhysicsName);
            if (Physics2DHanded(callee))
                list.Add(callee.Physics2DName);
            if (callee.World != Access.None && callee.WorldParameter == null)
                list.Add(callee.WorldName);
            if (callee.Entity)
                list.Add(entity);
            if (callee.AboveHanded)
                list.Add(above);
            // The statics it uses and the queries its loops go through, which the handler is handed as it is
            // (Identity.Statics: SharedParameters, in that order)
            foreach (var owner in callee.Statics.Keys.OrderBy(Qualified, StringComparer.Ordinal))
                list.Add(callee.StaticsNames[owner]);
            foreach (var query in callee.Queries)
                list.Add(query.Name);
            return list;
        }

        // The handlers written for a class's methods called later, as the identities file lists them: each under the
        // method it calls, which is what a schedule's reader wrote.
        IEnumerable<(string Purr, IMethodSymbol Method)> LaterHandlers(INamedTypeSymbol type)
        {
            foreach (var later in laterCalls.Where(l => Same(l.Type, type)))
            {
                var of = SpaceOf(later.Type);
                yield return (of.Length == 0 ? later.Handler : of + "." + later.Handler, later.Method);
            }
        }

        // ---- Destroy(object, seconds) ----

        const string DestroyLater = "UnityDestroyLater";

        // Unity's `Destroy(gameObject, seconds)`: the world is sent the entity and the time, and a task of the
        // world's own waits and destroys it. It is no task of the entity that asked, as Unity's isn't: a bullet's
        // effect outlives the bullet that asked for it to go. An entity already gone by then is destroyed by nothing.
        string DestroyedLater(string entity, ExpressionSyntax seconds)
        {
            helpers[DestroyLater] =
                "// Unity's Destroy(object, seconds): the entity is destroyed once the match's time has passed, whoever asked\n" +
                "event UnityDestroyAfter\n{\n    Entity entity;\n    float seconds;\n}\n\n" +
                "async event(UnityDestroyAfter after) " + DestroyLater + "()\n{\n" +
                "    if (after.seconds > 0) await Wait.Seconds(after.seconds);\n" +
                "    after.entity.Destroy();\n}\n";
            return "Send(UnityDestroyAfter { entity = " + entity + ", seconds = " + Expression(seconds) + " })";
        }
    }
}
