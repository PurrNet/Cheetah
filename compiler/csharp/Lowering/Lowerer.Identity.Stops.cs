// Unity's `CancelInvoke`, `IsInvoking`, `StopAllCoroutines`, and `StartCoroutine` and `StopCoroutine` by a name: what
// code asks of the calls and coroutines an object started by their names, where `StopCoroutine(routine)` asks of one
// by what `StartCoroutine` returned.
//
// Unity's rule, which its own run pins (unity/Identities/Assets/Tests/Play/UnityStopsTests.cs): `StopCoroutine("Flash")`
// ends every `Flash` the script started by its name (`StartCoroutine("Flash")`, `StartCoroutine(nameof(Flash))`,
// `StartCoroutine("Flash", value)`) and nothing else: not one started as `StartCoroutine(Flash())`, nor one run in
// another's frame (`yield return Flash();`). Unity starts `IEnumerator Start()` by its name, so `StopCoroutine("Start")`
// ends it. `StopAllCoroutines()` ends every coroutine of the script however it was started, and none of another
// script's. A start by a name hands its value as Unity does, turned into the parameter's type: where C# widens it
// (`2` to a `float`), a `double` to a `float`, and a `float` or a `double` to an `int`, as C#'s cast does each
// (Unity's run pins them); left out of a coroutine that takes none. Two ways, each where it is right:
//
// - **A count in the component** (step 3c): a class whose code asks of its own has a count for each method it invokes
//   later and each of its coroutines a stop reaches, which a cancel or a stop adds one to. A later call carries the
//   count as it was when it was asked for, a coroutine keeps the count as it was when it started, and each compares
//   when it goes on: one whose count has moved ends there. `IsInvoking` reads a second count, of the calls waiting. It
//   costs a method no threads and works in a sharded game. `StopAllCoroutines` is always a count, and so is a stop by
//   a name of a coroutine only ever started by its name. Another object's `CancelInvoke` and `IsInvoking` are its
//   counts too, read and changed through the reference (an Edit).
// - **The tasks** (`Task.CancelAll(entity, Fn)`): another object's `StopCoroutine` by a name and
//   `StopAllCoroutines`, which no count of this class's can reach; and a stop by a name that a count gets wrong: of a
//   coroutine that waits for another in its frame (the one it waits for would run on), of one waited for by what
//   `StartCoroutine` returned (the one waiting would go on), and of one started both by its name and otherwise (the
//   count can't tell them apart: the starts by the name call a function of their own, `T_FlashByName`, whose tasks
//   the stop ends). A method that calls it runs on one thread, and it is refused in a sharded game.
//
// A stop by a name of a coroutine nothing starts by its name would do nothing, in Unity as here: it is refused
// (PCS0508), with what to write. A class that never asks, and no other's code asks of, has none of it: no field, no compare.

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
        // What a class's code asks by a name, and another class's of it, and the fields that answer it
        sealed class Stopping
        {
            public bool Cancels;       // CancelInvoke or IsInvoking: a count of cancels for each method invoked later
            public bool Invoking;      // IsInvoking: ...and a count of the calls waiting
            public bool StopsAll;      // StopAllCoroutines, by its own code
            public bool OthersStopAll; // ...by another object's code
            public bool TurnedOff;     // Its object turned off, which stops them all (Identity.Active)
            public readonly HashSet<string> StoppedByName = new HashSet<string>(StringComparer.Ordinal);    // StopCoroutine("M"), by its own code
            public readonly HashSet<string> OthersStopByName = new HashSet<string>(StringComparer.Ordinal); // ...by another object's code
            public readonly HashSet<string> Named = new HashSet<string>(StringComparer.Ordinal);   // Started by its name: StartCoroutine("M")
            public readonly HashSet<string> Plain = new HashSet<string>(StringComparer.Ordinal);   // ...and as a coroutine of its own otherwise: StartCoroutine(M()), an [On<T>] coroutine, another's start
            public readonly HashSet<string> InFrame = new HashSet<string>(StringComparer.Ordinal); // ...and in another's frame: yield return M();
            public readonly Dictionary<string, string> WaitsInFrame = new Dictionary<string, string>(StringComparer.Ordinal); // One that waits for another in its frame: that one
            public readonly HashSet<string> AwaitedByHandle = new HashSet<string>(StringComparer.Ordinal); // One waited for by `yield return StartCoroutine(nameof(M));`
            public bool WaitsForHandles; // One of its coroutines waits for what `StartCoroutine` returned, kept
            public readonly List<string> Invoked = new List<string>();    // The methods its code invokes later, by name, as written
            public readonly List<string> Coroutines = new List<string>(); // Its coroutines and [On<T>] coroutines, by name, as declared
            public readonly Dictionary<string, IMethodSymbol> Methods = new Dictionary<string, IMethodSymbol>(StringComparer.Ordinal); // ...their methods
            public readonly HashSet<string> ByTasks = new HashSet<string>(StringComparer.Ordinal); // Its own stops by the name end their tasks
            public readonly HashSet<string> Wrapped = new HashSet<string>(StringComparer.Ordinal); // Started by the name through a function of their own
            public readonly Dictionary<string, string> Fields = new Dictionary<string, string>(StringComparer.Ordinal);

            public string Cancelled(string method) => Fields[method] + "Cancels";
            public string Waiting(string method) => Fields[method] + "Waiting";
            public string Stopped_(string method) => Fields[method] + "Stops";

            // Whether another object's code stops a coroutine of the class
            public bool Stopped => OthersStopAll || OthersStopByName.Count > 0;

            // Whether `coroutine` keeps a count, which its stops add one to: each of a class that stops all of its own,
            // and one its own code stops by the name that is only ever started by the name, in no other's frame
            public bool Counted(string coroutine) =>
                StopsAll || TurnedOff || StoppedByName.Contains(coroutine) && Named.Contains(coroutine) && !ByTasks.Contains(coroutine);
        }

        readonly Dictionary<INamedTypeSymbol, Stopping> stoppings = new Dictionary<INamedTypeSymbol, Stopping>(SymbolEqualityComparer.Default);

        static readonly HashSet<string> StoppingWords = new HashSet<string>(StringComparer.Ordinal)
            { "CancelInvoke", "IsInvoking", "StopAllCoroutines", "StopCoroutine", "Invoke", "InvokeRepeating", "StartCoroutine" };

        // Read once, before anything of the class is written: its component has the counts.
        Stopping StoppingOf(INamedTypeSymbol type)
        {
            type = type.OriginalDefinition;
            if (stoppings.TryGetValue(type, out var known))
                return known;
            var s = stoppings[type] = new Stopping { TurnedOff = turnsOff };
            foreach (var member in type.GetMembers().OfType<IMethodSymbol>())
                if ((IsStoppable(member) || IsHeardCoroutine(member)) && !s.Coroutines.Contains(member.Name))
                {
                    s.Coroutines.Add(member.Name);
                    s.Methods[member.Name] = member;
                    // Unity starts `IEnumerator Start()`, a message of its own, by its name, which a stop by the name
                    // finds (its own run pins it); an [On<T>] coroutine of the game's event is started as
                    // `StartCoroutine(M())` was, which PCS0915's advice puts it in place of
                    if (IsHeardCoroutine(member))
                        (UnityMessages.Contains(member.Name) ? s.Named : s.Plain).Add(member.Name);
                }
            foreach (var reference in type.DeclaringSyntaxReferences)
            {
                var root = reference.GetSyntax();
                var m = ModelOf(root.SyntaxTree);
                foreach (var call in root.Under<InvocationExpressionSyntax>())
                {
                    string name = (call.Expression as IdentifierNameSyntax)?.Identifier.ValueText
                        ?? (call.Expression is MemberAccessExpressionSyntax access && access.Expression is ThisExpressionSyntax ? access.Name.Identifier.ValueText : null);
                    if (name == null || !StoppingWords.Contains(name))
                        continue;
                    if (!(m.GetSymbolInfo(call).Symbol is IMethodSymbol method) || !IsUnity(method.ContainingType) || method.ContainingType.Name != "MonoBehaviour")
                        continue;
                    switch (name)
                    {
                        case "CancelInvoke": s.Cancels = true; break;
                        case "IsInvoking": s.Cancels = s.Invoking = true; break;
                        case "StopAllCoroutines": s.StopsAll = true; break;
                        case "StopCoroutine":
                            if (StoppedName(m, call) is string stopped)
                                s.StoppedByName.Add(stopped);
                            break;
                        case "StartCoroutine":
                            if (StartedName(m, call) is string started)
                                s.Named.Add(started);
                            else if (call.ArgumentList.Arguments.Count == 1 && Strip(call.ArgumentList.Arguments[0].Expression) is InvocationExpressionSyntax made
                                && m.GetSymbolInfo(made).Symbol is IMethodSymbol routine && IsEnumerator(routine.ReturnType))
                                s.Plain.Add(routine.Name);
                            break;
                        default:
                            if (InvokedMethod(m, type, call, out _) is IMethodSymbol target && !s.Invoked.Contains(target.Name))
                                s.Invoked.Add(target.Name);
                            break;
                    }
                }
                // What its coroutines wait for: another in their frame (`yield return Inner();`), one started by its
                // name (`yield return StartCoroutine(nameof(Inner));`), or what `StartCoroutine` returned, kept
                foreach (var body in root.Under<MethodDeclarationSyntax>())
                {
                    if (!(m.GetDeclaredSymbol(body) is IMethodSymbol waiting) || !s.Coroutines.Contains(waiting.Name))
                        continue;
                    foreach (var y in Yields(body))
                    {
                        var waited = y.Expression == null ? null : Strip(y.Expression);
                        if (waited is InvocationExpressionSyntax inner && m.GetSymbolInfo(inner).Symbol is IMethodSymbol called)
                        {
                            if (IsUnity(called.ContainingType) && called.Name == "StartCoroutine")
                            {
                                if (StartedName(m, inner) is string handled)
                                    s.AwaitedByHandle.Add(handled);
                            }
                            else if (IsEnumerator(called.ReturnType) && Same(called.ContainingType, type) && s.Coroutines.Contains(called.Name))
                            {
                                if (!s.WaitsInFrame.ContainsKey(waiting.Name)) s.WaitsInFrame[waiting.Name] = called.Name;
                                s.InFrame.Add(called.Name);
                            }
                        }
                        else if (waited != null && IsCoroutineHandle(m.GetTypeInfo(waited).Type))
                            s.WaitsForHandles = true;
                    }
                }
            }
            // What another class's code asks of this one's, and starts of its coroutines
            if (OthersAsk().TryGetValue(type, out var asked))
            {
                s.Cancels |= asked.Cancels;
                s.Invoking |= asked.Invoking;
                s.OthersStopAll |= asked.StopsAll;
                s.OthersStopByName.UnionWith(asked.StopByName);
                s.Plain.UnionWith(asked.Started);
            }
            // A stop by a name that a count gets wrong ends the tasks: of one that waits for another in its frame, of
            // one waited for by what `StartCoroutine` returned, and of one run otherwise too (as a coroutine of its own,
            // or in another's frame); where it is started otherwise as a coroutine of its own, its starts by the name are
            // a function of their own, whose tasks the stops by the name end
            foreach (var coroutine in s.StoppedByName.Where(s.Named.Contains))
                if (CountNeeds(s, coroutine, "").Count > 0)
                    s.ByTasks.Add(coroutine);
            foreach (var coroutine in s.Named.Where(s.Plain.Contains))
                if (s.StoppedByName.Contains(coroutine) || s.OthersStopByName.Contains(coroutine))
                    s.Wrapped.Add(coroutine);
            // A field for each, under a name nothing of the class has
            foreach (var method in s.Invoked.Concat(s.Coroutines).Distinct().ToList())
            {
                string field = char.ToLowerInvariant(method[0]) + method.Substring(1);
                while (new[] { "Cancels", "Waiting", "Stops" }.Any(word => type.GetMembers(field + word).Length > 0))
                    field += "_";
                s.Fields[method] = field;
            }
            return s;
        }

        // What code anywhere asks of another object of a class (`other.CancelInvoke()`, `other.StopAllCoroutines()`),
        // and starts on one (`other.StartCoroutine(other.Flash())`), and whether any code stops a coroutine by what
        // `StartCoroutine` returned: read once from every file.
        sealed class AskedOfOthers
        {
            public bool Cancels, Invoking, StopsAll;
            public readonly HashSet<string> StopByName = new HashSet<string>(StringComparer.Ordinal);
            public readonly HashSet<string> Started = new HashSet<string>(StringComparer.Ordinal);
        }

        Dictionary<INamedTypeSymbol, AskedOfOthers> othersAsk;
        bool handlesStopped;

        Dictionary<INamedTypeSymbol, AskedOfOthers> OthersAsk()
        {
            if (othersAsk != null)
                return othersAsk;
            othersAsk = new Dictionary<INamedTypeSymbol, AskedOfOthers>(SymbolEqualityComparer.Default);
            var words = new[] { "CancelInvoke", "IsInvoking", "StopCoroutine", "StopAllCoroutines", "StartCoroutine" };
            foreach (var tree in compilation.SyntaxTrees.Where(t => MayHaveAny(t, words)))
            {
                CachedModel m = null;
                foreach (var call in tree.All<InvocationExpressionSyntax>())
                {
                    string name = call.Expression is MemberAccessExpressionSyntax named ? named.Name.Identifier.ValueText : (call.Expression as IdentifierNameSyntax)?.Identifier.ValueText;
                    if (!words.Contains(name))
                        continue;
                    if (m == null)
                        m = ModelOf(tree);
                    if (!(m.GetSymbolInfo(call).Symbol is IMethodSymbol method) || !IsUnity(method.ContainingType) || method.ContainingType.Name != "MonoBehaviour")
                        continue;
                    var arguments = call.ArgumentList.Arguments;
                    if (name == "StopCoroutine" && arguments.Count == 1 && IsCoroutineHandle(m.GetTypeInfo(arguments[0].Expression).Type))
                    {
                        handlesStopped = true;
                        continue;
                    }
                    if (!(call.Expression is MemberAccessExpressionSyntax access) || Strip(access.Expression) is ThisExpressionSyntax
                        || !(m.GetTypeInfo(access.Expression).Type is INamedTypeSymbol type) || !IsIdentity(type))
                        continue;
                    type = type.OriginalDefinition;
                    if (!othersAsk.TryGetValue(type, out var asked))
                        othersAsk[type] = asked = new AskedOfOthers();
                    switch (name)
                    {
                        case "CancelInvoke": asked.Cancels = true; break;
                        case "IsInvoking": asked.Cancels = asked.Invoking = true; break;
                        case "StopAllCoroutines": asked.StopsAll = true; break;
                        case "StopCoroutine":
                            if (StoppedName(m, call) is string stopped)
                                asked.StopByName.Add(stopped);
                            break;
                        case "StartCoroutine":
                            if (arguments.Count == 1 && Strip(arguments[0].Expression) is InvocationExpressionSyntax made && m.GetSymbolInfo(made).Symbol is IMethodSymbol routine)
                                asked.Started.Add(routine.Name);
                            break;
                    }
                }
            }
            return othersAsk;
        }

        // A coroutine a name stops: one of the class's own that `StartCoroutine` starts.
        static bool IsStoppable(IMethodSymbol method) =>
            method.MethodKind == MethodKind.Ordinary && !method.IsStatic && IsEnumerator(method.ReturnType) && method.DeclaringSyntaxReferences.Length > 0
            && !Entries.Any(k => Has(method, k));

        // ...and an [On<T>] method that is a coroutine (`[On<Events.Spawned>] IEnumerator Start()`), which its event starts: Unity starts
        // `IEnumerator Start()` by its name, and stops it with the rest by `StopAllCoroutines`; one made the [On<T>] of an
        // event in place of a `StartCoroutine(M())` (PCS0915's advice) is stopped as that was, by no name.
        bool IsHeardCoroutine(IMethodSymbol method) =>
            method.MethodKind == MethodKind.Ordinary && !method.IsStatic && IsEnumerator(method.ReturnType) && method.DeclaringSyntaxReferences.Length > 0
            && Has(method, "On") && !Has(method, "Local") && !(HeardEvent(method) is INamedTypeSymbol sent && NotHeard(method, sent) == null);

        // The name `StopCoroutine("Flash")` or `StopCoroutine(nameof(Flash))` gives: null for any other form.
        static string StoppedName(CachedModel m, InvocationExpressionSyntax call)
        {
            var arguments = call.ArgumentList.Arguments;
            return arguments.Count == 1 && m.GetConstantValue(arguments[0].Expression).Value is string name ? name : null;
        }

        // ...and the name `StartCoroutine("Flash")`, `StartCoroutine(nameof(Flash))` or `StartCoroutine("Flash", value)`
        // starts by
        static string StartedName(CachedModel m, InvocationExpressionSyntax call)
        {
            var arguments = call.ArgumentList.Arguments;
            return (arguments.Count == 1 || arguments.Count == 2) && m.GetConstantValue(arguments[0].Expression).Value is string name ? name : null;
        }

        // The component's fields for what is asked of its class by a name: none for a class nothing asks of.
        List<string> StoppingFields(INamedTypeSymbol type)
        {
            var lines = new List<string>();
            var s = StoppingOf(type);
            if (s.Cancels)
                foreach (var method in s.Invoked)
                {
                    lines.Add($"// CancelInvoke: how often `{method}`'s later calls were cancelled" + (s.Invoking ? ", and for IsInvoking how many wait" : ""));
                    lines.Add("int " + s.Cancelled(method) + ";");
                    if (s.Invoking)
                        lines.Add("int " + s.Waiting(method) + ";");
                }
            foreach (var method in s.Coroutines.Where(s.Counted))
            {
                bool byName = s.StoppedByName.Contains(method) && s.Named.Contains(method) && !s.ByTasks.Contains(method);
                var by = new[] { s.StopsAll ? "StopAllCoroutines" : null, byName ? "StopCoroutine by its name" : null, s.TurnedOff ? "its object turned off" : null };
                lines.Add($"// {string.Join(", ", by.Where(w => w != null))}: how often `{method}` was stopped");
                lines.Add("int " + s.Stopped_(method) + ";");
            }
            return lines;
        }

        // What the facts take of these: a cancel and a stop by a count change the class's own component, a stop by the
        // tasks names its entity, `IsInvoking` reads the component, and in a class that cancels an `Invoke` reads
        // the count it hands on (and adds one to those waiting). Another object's: through the reference. A start by
        // a name is the call of its coroutine (`StartedByName`).
        void StoppingAsked(Facts f, InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var receiver = ReceiverOf(call);
            if (receiver != null && !(Strip(receiver) is ThisExpressionSyntax))
            {
                OthersAsked(f, call, method, receiver);
                return;
            }
            if (f.Self == null)
                return;
            var s = StoppingOf(f.Identity);
            switch (method.Name)
            {
                case "CancelInvoke":
                    f.Self.Use = Access.Write;
                    break;
                case "StopAllCoroutines":
                    if (s.Coroutines.Any(s.Counted))
                        f.Self.Use = Access.Write;
                    break;
                case "StopCoroutine" when StoppedName(f.Model, call) is string named && s.Named.Contains(named):
                    if (s.ByTasks.Contains(named))
                        f.Entity = true;
                    else if (s.Counted(named))
                        f.Self.Use = Access.Write;
                    break;
                case "StartCoroutine":
                    StartedByName(f, call);
                    break;
                case "IsInvoking":
                    Reads(f);
                    break;
                case "Invoke": case "InvokeRepeating":
                    if (s.Invoking)
                        f.Self.Use = Access.Write;
                    else if (s.Cancels)
                        Reads(f);
                    break;
            }
        }

        // `other.CancelInvoke()` changes `other`'s counts and `other.IsInvoking()` reads them, through the World; a
        // stop by the tasks names `other`'s entity, which the reference is.
        void OthersAsked(Facts f, InvocationExpressionSyntax call, IMethodSymbol method, ExpressionSyntax receiver)
        {
            var held = HeldOf(receiver, f);
            if (held == null || held.Previous)
                return;
            if (held.Kind == Hold.Own || held.Kind == Hold.Lookup)
                f.Entity = true;
            if (held.Kind != Hold.Reference)
                return;
            switch (method.Name)
            {
                case "CancelInvoke":
                    f.World = Access.Write;
                    f.Edited.Add(held.Type);
                    break;
                case "IsInvoking":
                    f.World = Max(f.World, Access.Read);
                    break;
            }
        }

        static void Reads(Facts f)
        {
            if (f.Self.Use == Access.None)
                f.Self.Use = Access.Read;
        }

        // A coroutine stopped by its count reads it: so it is handed its component.
        void StoppableLearned(Facts f)
        {
            if (f.Self != null && f.Syntax != null && !f.Entry && IsStoppable(f.Method) && StoppingOf(f.Identity).Counted(f.Method.Name))
                Reads(f);
        }

        // ---- A start by a name ----

        // The coroutine `StartCoroutine("Flash")`, `StartCoroutine(nameof(Flash))` or `StartCoroutine("Flash", value)`
        // starts on this object: the class's own of that name that takes what is given, as Unity finds it while the
        // game runs (its own run pins it: a value of the parameter's type, or a number Unity turns into it, `2` or
        // `2.0` to a `float`, `2.7f` to an `int` as `2`; a value for a coroutine that takes none is left out; none for
        // one that takes one, and Unity fails to start it). Null with why where it names none.
        IMethodSymbol NamedCoroutine(CachedModel m, INamedTypeSymbol type, InvocationExpressionSyntax call, out string why)
        {
            why = null;
            var arguments = call.ArgumentList.Arguments;
            string name = StartedName(m, call);
            if (name == null)
                return null;
            var found = type.GetMembers(name).OfType<IMethodSymbol>().Where(IsStoppable).ToList();
            string written = Short(call);
            string Said(ITypeSymbol t) => t.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat);
            string A(ITypeSymbol t) => ("aeiou".IndexOf(Said(t)[0]) >= 0 ? "an `" : "a `") + Said(t) + "`";
            if (found.Count == 0)
            {
                var plain = type.GetMembers(name).OfType<IMethodSymbol>().FirstOrDefault(c => c.MethodKind == MethodKind.Ordinary && !IsEnumerator(c.ReturnType));
                var coroutines = string.Join(", ", type.GetMembers().OfType<IMethodSymbol>().Where(IsStoppable).Select(c => "`" + c.Name + "`").Distinct());
                why = AboveDeclares(type, name) is INamedTypeSymbol above
                    ? $"`{name}` is a coroutine of the base class `{above.Name}`, which can't be started by name from here. Add `protected void Start{name}() => StartCoroutine(nameof({name}));` to `{above.Name}` and call that."
                    : type.GetMembers(name).OfType<IMethodSymbol>().Any(IsHeardCoroutine)
                        ? $"`{name}` is an [On<T>] coroutine, which its event starts. Send the event, or start a separate coroutine here."
                        : plain != null
                            ? $"`{name}` isn't a coroutine: it returns `{Said(plain.ReturnType)}`, not `IEnumerator`. {(plain.Parameters.Length == 0 && plain.ReturnsVoid ? $"To call it later, use `Invoke(nameof({name}), seconds)`" : "Call it directly, or make it return `IEnumerator`")}."
                            : $"`{type.Name}` has no coroutine named `{name}` (a method that returns `IEnumerator`).{(coroutines.Length > 0 ? $" It has {coroutines}." : "")}";
                return null;
            }
            if (found.Count > 1)
            {
                why = $"`{type.Name}` has {found.Count} coroutines named `{name}`. Rename the one `{written}` should start.";
                return null;
            }
            var routine = found[0];
            int given = arguments.Count - 1;
            string keep = $"Start it by its call and keep the result in a field (`Coroutine routine;`): `routine = StartCoroutine({name}(...));`. Stop it with `StopCoroutine(routine);`.";
            if (routine.Parameters.Length > 1)
            {
                why = $"`{written}` can pass one value at most, and `{name}` takes {routine.Parameters.Length}. {keep}";
                return null;
            }
            if (routine.Parameters.Length == 1 && given == 0)
            {
                why = $"`{name}` needs {A(routine.Parameters[0].Type)}. Pass it: `StartCoroutine(nameof({name}), value)`.";
                return null;
            }
            // A value for one that takes none: Unity starts it with the value left out, which is said (StartByName)
            // where the value is a constant or a read, and works nothing out
            if (routine.Parameters.Length == 0 && given == 1 && !(m.GetConstantValue(arguments[1].Expression).HasValue || IsRead(m, arguments[1].Expression)))
            {
                why = $"`{name}` takes no value. Remove `{arguments[1].Expression}`: `StartCoroutine(nameof({name}))`.";
                return null;
            }
            if (given == 1 && routine.Parameters.Length == 1)
            {
                var value = arguments[1].Expression;
                var parameter = routine.Parameters[0];
                if (IsIdentity(parameter.Type) || parameter.RefKind != RefKind.None)
                {
                    why = $"`{name}` takes {(parameter.RefKind != RefKind.None ? "a `" + parameter.RefKind.ToString().ToLowerInvariant() + "` parameter" : "another object")}, which can't be passed when starting it by name. {keep}";
                    return null;
                }
                var handed = m.GetTypeInfo(value).Type;
                if (!Same(handed, parameter.Type) && !Converts(m, handed, parameter.Type))
                {
                    why = $"`{name}` takes {A(parameter.Type)}, and `{value}` {(handed == null ? "has no type" : "is " + A(handed))}. Pass {A(parameter.Type)}.";
                    return null;
                }
            }
            return routine;
        }

        // A read of a local, a parameter, a field or a property: what a value left out works out nothing of
        static bool IsRead(CachedModel m, ExpressionSyntax e) => Strip(e) switch
        {
            IdentifierNameSyntax id => m.GetSymbolInfo(id).Symbol is ILocalSymbol || m.GetSymbolInfo(id).Symbol is IParameterSymbol || m.GetSymbolInfo(id).Symbol is IFieldSymbol || m.GetSymbolInfo(id).Symbol is IPropertySymbol,
            MemberAccessExpressionSyntax a => m.GetSymbolInfo(a).Symbol is IFieldSymbol || m.GetSymbolInfo(a).Symbol is IPropertySymbol,
            _ => false,
        };

        // Whether a value of `from` handed to a coroutine started by its name, whose parameter is a `to`, is turned into
        // one as Unity turns it, by the lowering's cast (`float(x)`, `int(x)`): a number C# widens implicitly (`int` to
        // `float`, `float` to `double`), never to or from a `decimal`; a `double` to a `float`, rounded to the nearest
        // as C#'s cast rounds it; and a `float` or a `double` to an `int`, toward zero as C#'s cast goes (Unity's run
        // pins `2` and `2.0` reaching a `float` as `2f`, `2.7f` and `3.5` an `int` as 2 and 3, `-2.7f` as -2). Past
        // the `int`'s range Purr's `int(x)` keeps to its end, where C#'s cast says nothing sure. No other: what
        // Unity makes of a `long` for an `int` isn't pinned.
        static bool Converts(CachedModel m, ITypeSymbol from, ITypeSymbol to)
        {
            if (from == null || to == null || from.SpecialType == SpecialType.System_Decimal || to.SpecialType == SpecialType.System_Decimal)
                return false;
            if (from.SpecialType == SpecialType.System_Double && to.SpecialType == SpecialType.System_Single)
                return true;
            if ((from.SpecialType == SpecialType.System_Single || from.SpecialType == SpecialType.System_Double) && to.SpecialType == SpecialType.System_Int32)
                return true;
            var conversion = m.Compilation.ClassifyConversion(from, to);
            return conversion.IsNumeric && conversion.IsImplicit;
        }

        // The identity above `type` that declares a coroutine `name`, where `type` has none: null where none does.
        static INamedTypeSymbol AboveDeclares(INamedTypeSymbol type, string name)
        {
            if (type.GetMembers(name).OfType<IMethodSymbol>().Any(IsStoppable))
                return null;
            for (var above = BaseIdentity(type); above != null; above = BaseIdentity(above))
                if (above.GetMembers(name).OfType<IMethodSymbol>().Any(IsStoppable))
                    return above;
            return null;
        }

        // What the facts take of a start by a name on this object: the call of the coroutine, as `StartCoroutine(Flash())`
        // is (Identity.Facts, a call site with no call of its own written)
        void StartedByName(Facts f, InvocationExpressionSyntax call)
        {
            if (f.Identity == null || f.Self == null || StartedName(f.Model, call) == null)
                return;
            var routine = NamedCoroutine(f.Model, f.Identity, call, out _);
            if (routine == null)
                return;
            f.Calls.Add(new CallSite { Node = call, Callee = routine.OriginalDefinition, Receiver = f.Self });
        }

        // `StartCoroutine(nameof(Flash))` and `StartCoroutine(nameof(Blink), 2)` on this object: the call of the
        // coroutine, which a stop by the name finds. Where the class also starts it otherwise and a stop by the name
        // asks, the call of a function of its own that waits for it in its frame (`T_FlashByName`), whose tasks are
        // the ones the stop ends. Null where it is refused (said).
        string StartByName(InvocationExpressionSyntax call, bool awaited)
        {
            var receiver = ReceiverOf(call);
            string name = StartedName(model, call);
            if (receiver != null && !(Strip(receiver) is ThisExpressionSyntax))
            {
                RefuseAt(call, "PCS0508", $"`{receiver}`'s coroutine can't be started by name from here. Keep it in a field (`Coroutine routine;`): `routine = {receiver}.StartCoroutine({receiver}.{name}(...));`. Stop it with `{receiver}.StopCoroutine(routine);`.");
                return null;
            }
            if (code.Identity == null || code.Self == null)
            {
                RefuseAt(call, "PCS0508", "Start a coroutine from a method of a simulated class: `StartCoroutine(nameof(M))`.");
                return null;
            }
            var routine = NamedCoroutine(model, code.Identity, call, out string why);
            if (routine == null)
            {
                RefuseAt(call, "PCS0508", why);
                return null;
            }
            var original = routine.OriginalDefinition;
            Reach(original);
            var passed = HiddenArguments(Known(original), code.Self.Name, call);
            if (call.ArgumentList.Arguments.Count == 2)
            {
                var value = call.ArgumentList.Arguments[1].Expression;
                if (routine.Parameters.Length == 0)
                {
                    // A value that would go nowhere: refused, as a line that does less than it says
                    RefuseAt(value, "PCS0508", $"`{routine.Name}` takes no value, so `{value}` would go nowhere. Use `StartCoroutine(nameof({routine.Name}))`, or give `{routine.Name}` a parameter for it.");
                    return null;
                }
                else if (Same(model.GetTypeInfo(value).Type, routine.Parameters[0].Type))
                    passed.Add(Expression(value));
                else
                    // Turned into the parameter's type, as Unity turns it (`Converts`)
                    passed.Add(TypeName(routine.Parameters[0].Type, value) + "(" + Expression(value) + ")");
            }
            if (!awaited)
                StartHint(call, routine);
            var s = StoppingOf(code.Identity);
            return (s.Wrapped.Contains(routine.Name) ? ByNameFunction(code.Identity, original) : Reference(original)) + "(" + string.Join(", ", passed) + ")";
        }

        // The function of its own a coroutine started both by its name and otherwise is started through by its name: it
        // waits for the coroutine in its frame, so ending its tasks ends what the name started and nothing else.
        string ByNameFunction(INamedTypeSymbol type, IMethodSymbol coroutine)
        {
            string name = HelperName(type, coroutine.Name + "ByName");
            if (helpers.ContainsKey(name))
                return name;
            var at = coroutine.DeclaringSyntaxReferences[0].GetSyntax();
            string signature = Outside(() => Signature(coroutine, at));
            string own = PurrName(coroutine) + "(";
            int open = signature.IndexOf(own, StringComparison.Ordinal);
            int close = signature.LastIndexOf(')');
            string parameters = signature.Substring(open + own.Length, close - open - own.Length);
            // Each parameter's name is its last word, before a value it may be given. A coroutine that waits first is
            // handed none of its queries (Identity.Clock, `WaitsFirst`), and nor is this
            bool leaves = WaitsFirst(coroutine);
            var names = new List<string>();
            var kept = new List<string>();
            int depth = 0, from = 0;
            for (int i = 0; i <= parameters.Length; i++)
            {
                char c = i < parameters.Length ? parameters[i] : ',';
                if (c == '(' || c == '<' || c == '[')
                    depth++;
                else if (c == ')' || c == '>' || c == ']')
                    depth--;
                else if (c == ',' && depth == 0)
                {
                    string one = parameters.Substring(from, i - from);
                    if (leaves && one.Trim().StartsWith("query ", StringComparison.Ordinal))
                        one = "";
                    else if (one.Trim().Length > 0)
                        kept.Add(one.Trim());
                    int equals = one.IndexOf('=');
                    if (equals >= 0)
                        one = one.Substring(0, equals);
                    one = one.Trim();
                    if (one.Length > 0)
                        names.Add(one.Substring(one.LastIndexOf(' ') + 1));
                    from = i + 1;
                }
            }
            helpers[name] = $"// `{coroutine.Name}` started by its name (`StartCoroutine(nameof({coroutine.Name}))`): the tasks `StopCoroutine(nameof({coroutine.Name}))` ends\n" +
                signature.Substring(0, open) + name + "(" + string.Join(", ", kept) + ")" + signature.Substring(close + 1) + "\n{\n    await " + QualifiedMethod(coroutine) + "(" + string.Join(", ", names) + ");\n}\n";
            return name;
        }

        // A helper's name: the class's message name, with its namespace before it, as helpers are written after the
        // namespaces (Lowerer.Text) and two classes of one name may be in two
        static string HelperName(INamedTypeSymbol type, string word)
        {
            string of = SpaceOf(type);
            return (of.Length == 0 ? "" : of.Replace(".", "") + "_") + MessageName(type, word);
        }

        // What a helper names, named from outside every namespace: helpers are written after the namespaces (Lowerer.Text)
        T Outside<T>(Func<T> write)
        {
            string was = space;
            space = "";
            try
            {
                return write();
            }
            finally
            {
                space = was;
            }
        }

        // What is said of a stop by a name of a coroutine `type` never starts by its name
        string NothingStopped(InvocationExpressionSyntax call, string who, INamedTypeSymbol type, string name)
        {
            var stopping = StoppingOf(type);
            string of = who == null ? "" : who + ".";
            string field = char.ToLowerInvariant(name[0]) + name.Substring(1) + "Routine";
            // ...or start it by its name, where it can be: one value at most, a plain one
            var parameters = stopping.Methods.TryGetValue(name, out var routine) ? routine.Parameters : System.Collections.Immutable.ImmutableArray<IParameterSymbol>.Empty;
            bool nameable = parameters.Length <= 1 && parameters.All(p => !IsIdentity(p.Type) && p.RefKind == RefKind.None) && routine != null && !IsHeardCoroutine(routine);
            string started = parameters.Length == 0 ? $"StartCoroutine(nameof({name}))" : $"StartCoroutine(nameof({name}), {parameters[0].Name})";
            string byName = !nameable ? "" : who == null ? $" Or start it by name: `{started}`." : $" Or have `{type.Name}` start it by name: `{started}`.";
            return $"`{Short(call)}` does nothing, because `{type.Name}` never starts `{name}` by name. Keep the coroutine in a field (`Coroutine {field};`): `{field} = {of}StartCoroutine({of}{name}(...));`, then `{of}StopCoroutine({field});`.{byName}";
        }

        // ---- Whose: this object's, or another's ----

        // The class another object's call is of, and what holds it. Null with what is said where it can't be asked.
        INamedTypeSymbol OthersClass(InvocationExpressionSyntax call, ExpressionSyntax receiver, string word, out Held held)
        {
            held = HeldOf(receiver, code);
            var type = model.GetTypeInfo(receiver).Type as INamedTypeSymbol;
            if (code?.Identity == null || type == null || !IsIdentity(type) || held == null)
            {
                RefuseAt(call, "PCS0508", $"`{receiver}` isn't an object of a simulated class here. Call `{word}` on a field, a local or a parameter that is one (`target.{word}(...)`), or on this object.");
                return null;
            }
            if (held.Previous)
            {
                RefuseAt(call, "PCS0508", $"`{receiver}` is the object from the start of the tick, which can't be changed. Use `{Strip(receiver).ToString().Replace(".Previous()", "")}.{word}(...)`.");
                return null;
            }
            return type.OriginalDefinition;
        }

        // Whether a call names this object's own: said where it is in code of no simulated class.
        bool OwnAsked(InvocationExpressionSyntax call)
        {
            var receiver = ReceiverOf(call);
            return receiver == null || Strip(receiver) is ThisExpressionSyntax;
        }

        bool InClass(InvocationExpressionSyntax call, string name)
        {
            if (code?.Identity != null && code.Self != null)
                return true;
            RefuseAt(call, "PCS0508", $"`{name}` only works in a method of a simulated class. Move the call into one.");
            return false;
        }

        // A stop of a class under a class, or above one, that reaches past the class (Identity.Inherit): the coroutines
        // of an object are those of every class it is, each kept in its own class's part of it. Said, with what to
        // write, where the stop names a coroutine of the class above, or stops them all and another class of the line
        // has one. Null where it is the class's own.
        string KinRefused(InvocationExpressionSyntax call, INamedTypeSymbol type, string named, string who)
        {
            string written = Short(call);
            if (named != null)
            {
                if (!(AboveDeclares(type, named) is INamedTypeSymbol above))
                    return null;
                return RefuseAt(call, "PCS0508", $"`{named}` is a coroutine of the base class `{above.Name}`, which can't be stopped by name from here. Add `protected void Stop{named}() => StopCoroutine(nameof({named}));` to `{above.Name}` and call that{(who == null ? "" : $" on `{who}`")}.");
            }
            var kin = Lineage(type).Skip(1).Select(k => (k, "above")).Concat(Subtree(type).Skip(1).Select(k => (k, "under")))
                .FirstOrDefault(k => k.Item1.GetMembers().OfType<IMethodSymbol>().Any(c => IsStoppable(c) || IsHeardCoroutine(c)));
            if (kin.Item1 == null)
                return null;
            string coroutine = kin.Item1.GetMembers().OfType<IMethodSymbol>().First(c => IsStoppable(c) || IsHeardCoroutine(c)).Name;
            return RefuseAt(call, "PCS0508", $"`{written}` can't stop `{coroutine}`, a coroutine of `{kin.Item1.Name}`, which is {(kin.Item2 == "above" ? "a base class" : "a subclass")} of `{type.Name}`. In a method of `{kin.Item1.Name}`, start it with `StartCoroutine(nameof({coroutine}))` and stop it with `StopCoroutine(nameof({coroutine}))`.");
        }

        // A stop by the tasks, where it can't be: in a sharded game (an entity's tasks are in the shard that owns it),
        // in code this machine runs alone (a [View], an `[On<T>, Local]` method), which ends none of the match's tasks,
        // and of a class with classes under it, whose coroutine may run as one function for each (Identity.Inherit).
        // Said with what to write; null where it can be.
        string TasksRefused(InvocationExpressionSyntax call, string who, string coroutine, INamedTypeSymbol type, bool all = false)
        {
            string written = Short(call);
            string owner = type.Name;
            string field = char.ToLowerInvariant(coroutine[0]) + coroutine.Substring(1) + "Stops";
            string count = $"Count {(all ? "each coroutine's stops" : "the stops")} in `{owner}` instead: add `public int {field};` and do `{(who == null ? "" : who + ".")}{field} += 1;` here. In `{coroutine}`, start with `int stops = {field};` and write `if ({field} != stops) yield break;` after each `yield return`.";
            if (Shards())
                return RefuseAt(call, "PCS0508", $"`{written}` isn't supported in a sharded game yet. {count}");
            if (code != null && code.Local)
                return RefuseAt(call, "PCS0508", $"`{written}` changes the match, and this code runs on this machine only. Call it from a `[Command]` method and send that command here.");
            if (HasSubclasses(type))
                return RefuseAt(call, "PCS0508", $"`{written}` isn't supported yet when `{owner}` has subclasses (`{Subclasses[type][0].Name}`). {count}");
            return null;
        }

        // purrc's reason for a method that ends an entity's tasks (parallel.c: "it counts or ends an entity's tasks,
        // which the match keeps in the order they start")
        const string StopKeeps = "it counts or ends an entity's tasks";

        // A stop by the tasks in a method the simulation runs for its entities on threads: the hint asks the schedule,
        // as a start's does (Identity.Clock, StartHint), and says what keeps the threads, which is the count.
        // `nested` where it is this object's own coroutine, which a count gets wrong.
        void StopHint(InvocationExpressionSyntax call, string who, string coroutine, string owner, Stopping byName)
        {
            if (code == null || !RunBySystem() || IsWaiting(code.Method))
                return;
            string kept = code.Entry ? $"`{code.Said}`" : $"the methods that call `{code.Said}`";
            string field = char.ToLowerInvariant(coroutine[0]) + coroutine.Substring(1) + "Stops";
            string what = who == null ? $"`{coroutine}`" : $"`{who}`'s coroutines";
            var needs = byName == null ? new List<string>() : CountNeeds(byName, coroutine, field);
            string count = $"count the stops in `{owner}`: add `public int {field};` and do `{(who == null ? "" : who + ".")}{field} += 1;` here. In `{coroutine}`, start with `int stops = {field};` and write `if ({field} != stops) yield break;` after each `yield return`.";
            ReportThread(call, "PCS0915", $"Stopping {what} here keeps {kept} on one thread. That's fine for a few stops a tick. For many, {count}{string.Concat(needs.Select(n => " " + n))}", asks: StopKeeps);
        }

        // What a count of `coroutine`'s stops needs besides, for it to do what a stop by its name does (Unity's: every
        // one started by the name ends at once, and nothing else does), each with what to write; none where a count
        // alone does it. Of a class whose stops by the name end tasks (ByTasks), not empty.
        static List<string> CountNeeds(Stopping s, string coroutine, string field)
        {
            var needs = new List<string>();
            if (s.InFrame.Contains(coroutine) || s.Plain.Contains(coroutine))
                needs.Add($"The count also ends any `{coroutine}` that wasn't started by name. To keep those running, add a `bool counted` parameter, check `if (counted && {field} != stops) yield break;`, and pass `true` only where it was started by name.");
            if (s.WaitsInFrame.TryGetValue(coroutine, out var inner))
                needs.Add($"`{coroutine}` waits for `{inner}`, so pass it the count (`yield return {inner}(stops);`) and check the count after each wait there too.");
            if (s.AwaitedByHandle.Contains(coroutine) || s.WaitsForHandles)
                needs.Add($"Where code waits for {(s.AwaitedByHandle.Contains(coroutine) ? $"`{coroutine}` (`yield return StartCoroutine(nameof({coroutine}));`)" : "a started coroutine")}, check the count there too: `int at = {field};` before the wait and `if ({field} != at) yield break;` after it.");
            return needs;
        }

        // Whether the game is sharded: `[assembly: Settings(shards = true)]`.
        bool Shards()
        {
            foreach (var attribute in compilation.Assembly.GetAttributes().Where(a => a.AttributeClass?.Name == "SettingsAttribute" && IsApiSpace(a.AttributeClass.ContainingNamespace)))
                foreach (var named in attribute.NamedArguments)
                    if (named.Key == "shards" && named.Value.Value is bool shards)
                        return shards;
            return false;
        }

        // The method a name given to `CancelInvoke`, `IsInvoking` or `StopCoroutine` is: null where the call names
        // none (`CancelInvoke()`), and `refused` where it names one the class has no count for.
        string NamedMethod(InvocationExpressionSyntax call, string word, IReadOnlyList<string> known, string none, out bool refused)
        {
            refused = false;
            var arguments = call.ArgumentList.Arguments;
            if (arguments.Count == 0)
                return null;
            if (!(model.GetConstantValue(arguments[0].Expression).Value is string name))
            {
                refused = true;
                RefuseAt(call, "PCS0508", $"`{word}` needs a constant method name. Write `{word}(nameof(M))`.");
                return null;
            }
            if (!known.Contains(name))
            {
                refused = true;
                RefuseAt(call, "PCS0508", $"`{word}(\"{name}\")` {none.Replace("{name}", name)}");
                return null;
            }
            return name;
        }

        // ---- CancelInvoke, IsInvoking ----

        // `CancelInvoke()` and `CancelInvoke(nameof(M))`: the counts move on, and the calls waiting end where they
        // would have called. Another object's (`other.CancelInvoke()`) moves its counts, in an Edit of its entity.
        string Cancelled(InvocationExpressionSyntax call)
        {
            if (StopInSort(call, "CancelInvoke") is string inSort)
                return inSort;
            string of;
            INamedTypeSymbol type;
            var receiver = ReceiverOf(call);
            if (OwnAsked(call))
            {
                if (!InClass(call, "CancelInvoke"))
                    return "default";
                type = code.Identity;
                of = code.Self.Name;
            }
            else
            {
                type = OthersClass(call, receiver, "CancelInvoke", out var held);
                if (type == null)
                    return "default";
                if (held.Kind != Hold.Reference)
                    return RefuseAt(call, "PCS0508", $"`{receiver}` is another component of this object, so `CancelInvoke` can't be called on it here. Call it in a method of `{type.Name}`.");
                var edit = EditingOf(held);
                if (edit == null)
                    return RefuseAt(call, "PCS0508", $"`{receiver}.CancelInvoke(...)` must be its own statement. Put it on its own line.");
                of = edit.Name;
            }
            var s = StoppingOf(type);
            string name = type.Name;
            if (s.Invoked.Count == 0)
                return RefuseAt(call, "PCS0508", $"`CancelInvoke` has nothing to cancel, because `{name}` never uses `Invoke` or `InvokeRepeating`. Remove it. To stop a coroutine, use `StopCoroutine`.");
            string named = NamedMethod(call, "CancelInvoke", s.Invoked, $"has nothing to cancel, because `{name}` never calls `Invoke(nameof({{name}}), seconds)`. It invokes {string.Join(", ", s.Invoked.Select(n => "`" + n + "`"))}.", out bool refused);
            if (refused)
                return "default";
            var methods = named == null ? s.Invoked : new List<string> { named };
            string helper = HelperName(type, "CancelInvoke" + (named == null ? "" : "_" + named));
            var text = new System.Text.StringBuilder();
            text.Append("// Unity's CancelInvoke(" + (named == null ? "" : "nameof(" + named + ")") + "): a later call asked for before this ends where it would have called\n");
            text.Append("void " + helper + "(mut " + Outside(() => ComponentName(type)) + " of)\n{\n");
            foreach (var method in methods)
            {
                text.Append("    of." + s.Cancelled(method) + " += 1;\n");
                if (s.Invoking)
                    text.Append("    of." + s.Waiting(method) + " = 0;\n");
            }
            text.Append("}\n");
            helpers[helper] = text.ToString();
            return helper + "(" + of + ")";
        }

        // `IsInvoking()` and `IsInvoking(nameof(M))`: whether a later call waits. Another object's reads its counts.
        string Invoking(InvocationExpressionSyntax call)
        {
            string of;
            INamedTypeSymbol type;
            var receiver = ReceiverOf(call);
            if (OwnAsked(call))
            {
                if (!InClass(call, "IsInvoking"))
                    return "default";
                type = code.Identity;
                of = code.Self.Name;
            }
            else
            {
                type = OthersClass(call, receiver, "IsInvoking", out var held);
                if (type == null)
                    return "default";
                if (held.Kind != Hold.Reference)
                    return RefuseAt(call, "PCS0508", $"`{receiver}` is another component of this object, so `IsInvoking` can't be called on it here. Call it in a method of `{type.Name}`.");
                of = null;
                var s0 = StoppingOf(type);
                if (s0.Invoked.Count > 0)
                    of = ReferenceComponent(held, call);
            }
            var s = StoppingOf(type);
            if (s.Invoked.Count == 0)
                return "false";
            string named = NamedMethod(call, "IsInvoking", s.Invoked, $"is always false, because `{type.Name}` never calls `Invoke(nameof({{name}}), seconds)`. It invokes {string.Join(", ", s.Invoked.Select(n => "`" + n + "`"))}.", out bool refused);
            if (refused)
                return "default";
            if (named != null)
                return "(" + of + "." + s.Waiting(named) + " > 0)";
            if (s.Invoked.Count == 1)
                return "(" + of + "." + s.Waiting(s.Invoked[0]) + " > 0)";
            if (!OwnAsked(call))
            {
                // Read once: a copy of another's component is read through the World
                string helper = HelperName(type, "IsInvoking");
                helpers[helper] = "// Unity's IsInvoking(): whether a later call of any method waits\nbool " + helper + "(" + Outside(() => ComponentName(type)) + " of)\n{\n    return " +
                    string.Join(" || ", s.Invoked.Select(method => "of." + s.Waiting(method) + " > 0")) + ";\n}\n";
                return helper + "(" + of + ")";
            }
            return "(" + string.Join(" || ", s.Invoked.Select(method => of + "." + s.Waiting(method) + " > 0")) + ")";
        }

        // ---- StopAllCoroutines, StopCoroutine by a name ----

        // `StopAllCoroutines()`: every coroutine of the object, however it was started, ends where it next goes on (its
        // count: one that waits for another in its frame goes on there and ends, as the other does). Another object's:
        // by their tasks.
        string StoppedAll(InvocationExpressionSyntax call)
        {
            if (StopInSort(call, "StopAllCoroutines") is string inSort)
                return inSort;
            if (!OwnAsked(call))
                return OthersStopped(call, null);
            if (!InClass(call, "StopAllCoroutines"))
                return "default";
            var s = StoppingOf(code.Identity);
            if (KinRefused(call, code.Identity, null, null) is string kin)
                return kin;
            if (s.Coroutines.Count == 0)
                return RefuseAt(call, "PCS0508", $"`StopAllCoroutines` has nothing to stop, because `{code.Identity.Name}` has no coroutines (methods that return `IEnumerator`). Remove it. To cancel `Invoke` calls, use `CancelInvoke`.");
            string helper = HelperName(code.Identity, "StopAllCoroutines");
            var text = new System.Text.StringBuilder();
            text.Append("// Unity's StopAllCoroutines(): a coroutine started before this, however it was, ends where it next goes on\n");
            text.Append("void " + helper + "(mut " + Outside(() => ComponentName(code.Identity)) + " of)\n{\n");
            foreach (var method in s.Coroutines)
                text.Append("    of." + s.Stopped_(method) + " += 1;\n");
            text.Append("}\n");
            helpers[helper] = text.ToString();
            return helper + "(" + code.Self.Name + ")";
        }

        // `StopCoroutine(nameof(Flash))`: every `Flash` of this entity started by its name ends, where it next goes on
        // (its count) or here (its tasks). Another object's: by its tasks. One no start by the name reaches would do
        // nothing: refused, with what to write.
        string StoppedByName(InvocationExpressionSyntax call)
        {
            if (!OwnAsked(call))
            {
                var type = (model.GetTypeInfo(ReceiverOf(call)).Type as INamedTypeSymbol)?.OriginalDefinition;
                if (type == null || !IsIdentity(type))
                    return OthersStopped(call, null); // Refused there, in its words
                var others = StoppingOf(type);
                if (StoppedName(model, call) is string above && KinRefused(call, type, above, Strip(ReceiverOf(call)).ToString()) is string kin)
                    return kin;
                string word = NamedMethod(call, "StopCoroutine", others.Coroutines, $"has nothing to stop, because `{type.Name}` has no coroutine named `{{name}}` (a method that returns `IEnumerator`).{(others.Coroutines.Count > 0 ? " It has " + string.Join(", ", others.Coroutines.Select(n => "`" + n + "`")) + "." : "")}", out bool wrong);
                return wrong || word == null ? "default" : OthersStopped(call, word);
            }
            if (!InClass(call, "StopCoroutine"))
                return "default";
            var s = StoppingOf(code.Identity);
            if (StoppedName(model, call) is string declared && KinRefused(call, code.Identity, declared, null) is string kinOwn)
                return kinOwn;
            string named = NamedMethod(call, "StopCoroutine", s.Coroutines, $"has nothing to stop, because `{code.Identity.Name}` has no coroutine named `{{name}}` (a method that returns `IEnumerator`).{(s.Coroutines.Count > 0 ? " It has " + string.Join(", ", s.Coroutines.Select(n => "`" + n + "`")) + "." : "")}", out bool refused);
            if (refused || named == null)
                return "default";
            if (!s.Named.Contains(named))
                return RefuseAt(call, "PCS0508", NothingStopped(call, null, code.Identity, named));
            if (s.ByTasks.Contains(named))
            {
                if (TasksRefused(call, null, named, code.Identity) != null)
                    return "default";
                StopHint(call, null, named, code.Identity.Name, s);
                return "Task.CancelAll(" + OwnEntity(call) + ", " + (s.Wrapped.Contains(named) ? ByNameFunction(code.Identity, s.Methods[named]) : Reference(s.Methods[named])) + ")";
            }
            return code.Self.Name + "." + s.Stopped_(named) + " += 1";
        }

        // `other.StopCoroutine(nameof(Flash))` and `other.StopAllCoroutines()`: `other`'s tasks of each coroutine, by
        // its function, ended at the call (never `Task.CancelAll(entity)` of every task: that would end the entity's
        // later calls and another class's coroutines). A stop by a name ends those started by it: by the coroutine's
        // function, or the one its starts by the name go through. `named` is the coroutine, null for all of them.
        string OthersStopped(InvocationExpressionSyntax call, string named)
        {
            var receiver = ReceiverOf(call);
            string word = named == null ? "StopAllCoroutines" : "StopCoroutine";
            var type = OthersClass(call, receiver, word, out var held);
            if (type == null)
                return "default";
            string who = Strip(receiver).ToString();
            if (named == null && KinRefused(call, type, null, who) is string kin)
                return kin;
            var s = StoppingOf(type);
            if (named == null && s.Coroutines.Count == 0)
                return RefuseAt(call, "PCS0508", $"`{receiver}.StopAllCoroutines` has nothing to stop, because `{type.Name}` has no coroutines (methods that return `IEnumerator`). Remove it.");
            if (named != null && !s.Named.Contains(named))
                return RefuseAt(call, "PCS0508", NothingStopped(call, who, type, named));
            // Each function whose tasks end: named where the stop is, and from outside every namespace in a helper
            var ended = new List<(string here, string outside)>();
            foreach (var coroutine in named == null ? s.Coroutines : new List<string> { named })
            {
                if (named == null || !s.Wrapped.Contains(coroutine))
                    ended.Add((Reference(s.Methods[coroutine]), QualifiedMethod(s.Methods[coroutine])));
                if (s.Wrapped.Contains(coroutine))
                {
                    string wrapper = ByNameFunction(type, s.Methods[coroutine]);
                    ended.Add((wrapper, wrapper));
                }
            }
            if (TasksRefused(call, who, named ?? s.Coroutines[0], type, named == null) != null)
                return "default";
            StopHint(call, who, named ?? s.Coroutines[0], type.Name, named == null ? null : s);
            string entity = EntityText(receiver);
            if (ended.Count == 1)
                return "Task.CancelAll(" + entity + ", " + ended[0].here + ")";
            string helper = HelperName(type, "StopAllCoroutinesOf");
            var text = new System.Text.StringBuilder();
            text.Append("// Unity's other.StopAllCoroutines(): each coroutine of `" + type.Name + "` that `of` has running ends here\n");
            text.Append("void " + helper + "(Entity of)\n{\n");
            foreach (var function in ended)
                text.Append("    Task.CancelAll(of, " + function.outside + ");\n");
            text.Append("}\n");
            helpers[helper] = text.ToString();
            return helper + "(" + entity + ")";
        }

        // ---- Invoke's count, a coroutine's count ----

        // What an `Invoke` hands on in a class that cancels: the count as it is now, with one more waiting where
        // the class asks `IsInvoking`. Null in a class that never cancels.
        string AskedCount(INamedTypeSymbol type, IMethodSymbol target)
        {
            var s = StoppingOf(type);
            if (!s.Cancels || !s.Fields.ContainsKey(target.Name))
                return null;
            if (!s.Invoking)
                return code.Self.Name + "." + s.Cancelled(target.Name);
            string helper = HelperName(type, target.Name + "_Asked");
            helpers[helper] =
                $"// A later call of `{target.Name}` asked for: one more waits (IsInvoking), and it is handed the count of cancels as it is now\n" +
                "int " + helper + "(mut " + Outside(() => ComponentName(type)) + " of)\n{\n" +
                "    of." + s.Waiting(target.Name) + " += 1;\n" +
                "    return of." + s.Cancelled(target.Name) + ";\n}\n";
            return helper + "(" + code.Self.Name + ")";
        }

        // The line a coroutine stopped by its count starts with: the count as it is now. Null for any other code.
        string StopsKept(SyntaxNode body)
        {
            if (code == null || code.Self == null || code.Syntax == null)
                return null;
            bool heard = code.Entry && IsHeardCoroutine(code.Method);
            if (!heard && (code.Entry || !IsStoppable(code.Method)))
                return null;
            var s = StoppingOf(code.Identity);
            if (!s.Counted(code.Method.Name))
                return null;
            code.StopsLocal = FreshLocal(body, "stops");
            code.Taken.Add(code.StopsLocal);
            return "var " + code.StopsLocal + " = " + code.Self.Name + "." + s.Stopped_(code.Method.Name) + ";";
        }

        // The line after each of its waits: stopped since it started, it ends here. Null for any other code.
        string StoppedCheck() =>
            code?.StopsLocal == null ? null
                : "if (" + code.Self.Name + "." + StoppingOf(code.Identity).Stopped_(code.Method.Name) + " != " + code.StopsLocal + ") return;";

        // Whether `yield return StartCoroutine(Inner());` keeps what it started (`Task started = Inner(); await
        // started;`), where `await Inner();` would run it in this coroutine's frame. The two differ only where a stop
        // ends a task: Unity's started one is a coroutine of its own, which goes on when the one waiting for it is
        // ended, and which its own stop ends while the one waiting waits on. A count gets both right (the one waiting
        // goes on in its frame and ends after; `StopAllCoroutines` ends both), so a kept handle, which has a cost of its
        // own, is kept where a task is ended: a stop of the class's own by
        // its tasks, another object's, or a stop by what `StartCoroutine` returned anywhere in the game. Not in a
        // sharded game, which keeps no handle of a match task.
        bool KeepsStarted()
        {
            if (code?.Identity == null || code.Local || Shards())
                return false;
            var s = StoppingOf(code.Identity);
            OthersAsk();
            return s.ByTasks.Count > 0 || s.Stopped || handlesStopped;
        }
    }
}
