// Long work on a worker thread: `[Worker] static PurrTask<T> BuildMesh(ChunkInput input)`,
// whose body is written as Purr's `[Embed] local worker`, so it runs on the game's
// native worker threads on copies of what it is passed. It is started by its call, `await BuildMesh(input)`: in plain
// C# (a [View], an [On<T>, Local], a MonoBehaviour) the package starts the native worker, and in a native view the
// call is Purr's own. What is said here:
//
//   - PCS0597: what a [Worker] can't be, take, give or reach, itself or through what it calls;
//   - PCS0598: a worker started where it can't be: in simulated code, in another worker, or not awaited in a native
//     view;
//   - PCS0026: [Local] on a method that is no [On<T>]: a field's word, and a method is this machine's by what runs it.

using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.RegularExpressions;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // The worker whose body is being written: a call of another worker in it is refused
        IMethodSymbol workerBody;

        // The [Worker] methods whose rules were said: nothing is written of them, and their calls are `default`
        readonly HashSet<IMethodSymbol> workersRefused = new HashSet<IMethodSymbol>(SymbolEqualityComparer.Default);

        internal static bool IsWorker(IMethodSymbol method) =>
            method != null && Has(method, "Worker") && IsPurr(Attribute(method, "Worker").AttributeClass, "WorkerAttribute");

        // `task.With(WorkerPriority.Urgent)` and `task.Cancel()`, of a worker's call
        static bool IsTaskMember(IMethodSymbol method, string name) =>
            method != null && method.Name == name && !method.IsStatic && IsPurr(method.ContainingType, "PurrTask");

        // The type a value is taken as where it is written. A [Worker]'s `return mesh;` gives its task's value: C# makes
        // the task of it, and Purr's worker returns the value itself.
        ITypeSymbol ConvertedTo(TypeInfo info) =>
            workerBody != null && info.ConvertedType != null && IsPurr(info.ConvertedType, "PurrTask") && IsTask(info.ConvertedType, out var given) && given != null ? given : info.ConvertedType;

        // The priority its mark says, as Purr writes it: null for none, which is normal
        static string WorkerPriorityOf(IMethodSymbol worker)
        {
            var mark = Attribute(worker, "Worker");
            if (mark == null || mark.ConstructorArguments.Length == 0 || mark.ConstructorArguments[0].Value == null)
                return null;
            int level = System.Convert.ToInt32(mark.ConstructorArguments[0].Value);
            return level == 1 ? "WorkerPriority.Urgent" : level == 2 ? "WorkerPriority.Background" : null;
        }

        // Every [Worker] of the game is written, called from simulated code or not: plain C# starts it by its name
        // (Run, before what is reached is written). And a [Local] on a method that is no entry.
        void Workers()
        {
            foreach (var tree in GameTrees())
            {
                CachedModel m = null;
                foreach (var syntax in tree.All<MethodDeclarationSyntax>())
                {
                    if (syntax.AttributeLists.Count == 0)
                        continue;
                    m ??= ModelOf(tree);
                    if (!(m.GetDeclaredSymbol(syntax) is IMethodSymbol method))
                        continue;
                    if (IsWorker(method))
                    {
                        if (Worker(syntax, method))
                            Reach(method);
                        else
                            workersRefused.Add(method.OriginalDefinition);
                    }
                    else if (Has(method, "Local") && Attribute(method, "Local") is AttributeData local && IsPurr(local.AttributeClass, "LocalAttribute")
                             && !MethodMarks.Any(k => Has(method, k)) && !method.IsOverride)
                    {
                        Report(syntax.Identifier, "PCS0026", $"[Local] goes on a field or on an [On<T>] method, and `{method.Name}` is neither. Remove it: a method a [View] or an [On<T>, Local] method calls already runs on this machine alone.");
                    }
                }
            }
        }

        // Whether the worker is one that can be written
        bool Worker(MethodDeclarationSyntax syntax, IMethodSymbol method)
        {
            string name = method.Name;
            if (MethodMarks.FirstOrDefault(k => Has(method, k)) is string mark)
            {
                Report(syntax.Identifier, "PCS0597", $"`{name}` can't be both [Worker] and [{mark}]. Move the long work to a [Worker] method of its own, and await it in the [{mark}] method.");
                return false;
            }
            if (!method.IsStatic)
            {
                Report(syntax.Identifier, "PCS0597", $"`{name}` is a [Worker], so it must be static. Make it `static`, and pass it the fields it reads.");
                return false;
            }
            if (method.IsGenericMethod || method.ContainingType.IsGenericType)
            {
                Report(syntax.Identifier, "PCS0597", $"`{name}` is a [Worker], so it can't have type parameters. Write it with specific types.");
                return false;
            }
            if (method.IsAsync)
            {
                Report(syntax.ReturnType, "PCS0597", $"`{name}` is a [Worker], so it can't wait. Remove `async` and return the value itself; `await {name}(...)` waits for it.");
                return false;
            }
            if (!IsTask(method.ReturnType, out var result) || IsEnumerator(method.ReturnType) || result == null)
            {
                string returned = method.ReturnsVoid || IsTask(method.ReturnType, out _) ? "its result" : Describe(method.ReturnType);
                Report(syntax.ReturnType, "PCS0597", method.ReturnsVoid || IsTask(method.ReturnType, out _)
                    ? $"`{name}` is a [Worker], so it must return its result: `static PurrTask<Result> {name}(...)`. It works on copies, so nothing else it does is kept."
                    : $"`{name}` is a [Worker], so it must return `PurrTask<{returned}>`: `static PurrTask<{returned}> {name}(...)`. Its `return` lines stay as they are, and `await {name}(...)` gives the {returned}.");
                return false;
            }
            for (int i = 0; i < method.Parameters.Length; i++)
            {
                var p = method.Parameters[i];
                if (p.RefKind != RefKind.None)
                {
                    Report(syntax.ParameterList.Parameters[i], "PCS0597", $"`{name}` is a [Worker], so `{p.Name}` can't be `{p.RefKind.ToString().ToLowerInvariant()}`. Take it by value, and return what changes.");
                    return false;
                }
                if (p.Name == "priority")
                {
                    Report(syntax.ParameterList.Parameters[i], "PCS0597", $"`{name}` is a [Worker], so it can't have a parameter named `priority`. Rename it; a call's priority is `{name}(...).With(WorkerPriority.Urgent)`.");
                    return false;
                }
                if (NotCopied(p.Type) is ITypeSymbol bad)
                {
                    Report(syntax.ParameterList.Parameters[i], "PCS0597", $"`{name}` is a [Worker], so it can't take `{Describe(p.Type)} {p.Name}`{Through(p.Type, bad)}. Pass it the values it needs: numbers, text, structs, arrays, lists, dictionaries and sets.");
                    return false;
                }
            }
            if (NotCopied(result) is ITypeSymbol given)
            {
                Report(syntax.ReturnType, "PCS0597", $"`{name}` is a [Worker], so it can't return `{Describe(result)}`{Through(result, given)}. Return values: numbers, text, structs, arrays, lists, dictionaries and sets.");
                return false;
            }
            // Godot has no step after the compiler's: what starts the worker for a call is a class beside the game's
            // (Generator.GodotCommands.cs), which names these types
            if (IsGodotHost && Generator.HiddenWorker(method) is string hidden)
            {
                Report(syntax.Identifier, "PCS0597", $"`{name}` is a [Worker], and `{hidden}` is private or protected, so its calls can't start it on a worker thread. Make `{hidden}` internal or public; `{name}` itself may stay private.");
                return false;
            }
            return !WorkerReaches(syntax, method, method, new HashSet<IMethodSymbol>(SymbolEqualityComparer.Default));
        }

        string Through(ITypeSymbol type, ITypeSymbol bad) => SymbolEqualityComparer.Default.Equals(type, bad) ? "" : $", which holds `{Describe(bad)}`";

        // The part of a type a worker can't have a copy of, or null: a class, a delegate, an interface, a pointer,
        // Unity's native memory
        static ITypeSymbol NotCopied(ITypeSymbol type, HashSet<ITypeSymbol> inside = null)
        {
            if (type.SpecialType == SpecialType.System_String || type.TypeKind == TypeKind.Enum)
                return null;
            if (type is IArrayTypeSymbol array)
                return NotCopied(array.ElementType, inside);
            if (!(type is INamedTypeSymbol named))
                return type;
            if (IsCollection(type, "List") || IsCollection(type, "Dictionary") || IsCollection(type, "HashSet"))
                return named.TypeArguments.Select(a => NotCopied(a, inside)).FirstOrDefault(bad => bad != null);
            if (!type.IsValueType || type.IsRefLikeType || NamespaceUnder(type.ContainingNamespace, "Unity.Collections"))
                return type;
            if (type.SpecialType != SpecialType.None && type.SpecialType != SpecialType.System_Nullable_T)
                return null;
            inside ??= new HashSet<ITypeSymbol>(SymbolEqualityComparer.Default);
            if (!inside.Add(type))
                return null;
            return named.TypeArguments.Where(_ => named.OriginalDefinition.SpecialType == SpecialType.System_Nullable_T)
                .Concat(named.GetMembers().OfType<IFieldSymbol>().Where(f => !f.IsStatic).Select(f => f.Type))
                .Select(t => NotCopied(t, inside)).FirstOrDefault(bad => bad != null);
        }

        // What `body`, the worker's own or a method's it calls, names that a worker hasn't: it has what it is passed and
        // nothing of Unity's or of the match. The first of a body is said, where it is written. True where one was.
        bool WorkerReaches(SyntaxNode body, IMethodSymbol method, IMethodSymbol worker, HashSet<IMethodSymbol> seen)
        {
            if (!seen.Add(method))
                return false;
            var m = ModelOf(body.SyntaxTree);
            string who = Same(method, worker) ? $"`{worker.Name}` is a [Worker]" : $"The [Worker] method `{worker.Name}` calls `{method.Name}`";
            foreach (var node in body.DescendantNodes())
            {
                if (!(node is SimpleNameSyntax || node is BaseObjectCreationExpressionSyntax))
                    continue;
                var symbol = m.GetSymbolInfo(node).Symbol;
                if (!(symbol is IFieldSymbol || symbol is IPropertySymbol || symbol is IMethodSymbol || symbol is IEventSymbol) || symbol.ContainingType == null || node.FirstAncestorOrSelf<AttributeSyntax>() != null)
                    continue;
                if (symbol is IMethodSymbol reduced)
                    symbol = (reduced.ReducedFrom ?? reduced).OriginalDefinition;
                var at = node is SimpleNameSyntax && node.Parent is MemberAccessExpressionSyntax member && member.Name == node ? member : node;
                if (symbol is IMethodSymbol other && IsWorker(other))
                {
                    Report(at, "PCS0597", $"{who}, so it can't start the worker `{other.Name}`: a worker runs to its end without waiting. Move what both need to a plain static method, and call that.");
                    return true;
                }
                string why = WorkerCantUse(symbol);
                if (why != null)
                {
                    Report(at, "PCS0597", $"{who}, so it can't use `{Brief(at)}`: {why}");
                    return true;
                }
                foreach (var called in symbol is IPropertySymbol property ? new[] { property.GetMethod, property.SetMethod } : new[] { symbol as IMethodSymbol })
                {
                    var written = called?.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax();
                    if (written != null && called.MethodKind != MethodKind.LocalFunction && WorkerReaches(written, called, worker, seen)) // (a local function is in this body)
                        return true;
                }
            }
            return false;
        }

        // The classes of the API that are the match itself, which a worker runs beside
        static readonly HashSet<string> MatchApi = new HashSet<string> { "Match", "Session", "Time", "Input", "Events", "Commands", "Entity", "Player", "Scene" };

        // Why no worker may use a field, a property or a method, with what to do, or null where it may
        static string WorkerCantUse(ISymbol symbol)
        {
            var type = symbol.ContainingType;
            if (symbol is IFieldSymbol field && field.IsStatic && !field.IsConst && !field.IsReadOnly
                || symbol is IPropertySymbol property && property.IsStatic && property.SetMethod != null && property.DeclaringSyntaxReferences.Length > 0)
                return "a worker has only what it is passed, and a static field that changes is the match's. Pass its value in, or make it `readonly`.";
            for (var b = type; b != null; b = b.BaseType)
                if (IsUnity(b) && b.Name == "Object" && !(symbol.IsStatic && symbol.DeclaringSyntaxReferences.Length > 0))
                    return "Unity's objects only work on Unity's own thread. Read what you need before you start the worker, and use its result after the `await`.";
            if (InUnity(type) && type.TypeKind == TypeKind.Class && symbol.IsStatic && type.Name != "Debug")
                return "it only works on Unity's own thread. Read what you need before you start the worker, and pass it in.";
            if (!symbol.IsStatic && IsIdentity(type) && symbol.DeclaringSyntaxReferences.Length > 0)
                return "it is the match's, and a worker runs beside it on copies. Read what you need before you start the worker, and pass it in.";
            if ((symbol is IMethodSymbol || symbol is IPropertySymbol) && IsPurrApi(symbol) && type.TypeKind == TypeKind.Class && MatchApi.Contains(type.Name))
                return "it is part of the match, and a worker runs beside it. Read what you need before you start the worker, and pass it in.";
            return null;
        }

        // ---- This machine's lowered code that waits ----

        // The name a binding is handed under: the last word of `mut Flock flock`, `query (mut Boid boid) every`
        static string BoundName(string binding) => binding.Substring(binding.LastIndexOf(' ') + 1);

        // A name beside `name` that the game hasn't: `Boids_Calm_Body`
        string Beside(IMethodSymbol method, string name, string word)
        {
            string one = name + "_" + word;
            for (int n = 2; names.ContainsKey(space + "/" + one) || names.ContainsKey(SpaceOf(method) + "/" + one); n++)
                one = name + "_" + word + n;
            names[space + "/" + one] = method;
            return one;
        }

        // A static [View, Native] or [On<T>, Local] that waits. Neither a view nor a handler of this machine's waits in
        // Purr, so its body is a task they start, handed what they were. A handler starts one for each event it hears.
        // A view isn't run again until its task is done: it keeps the task, in a singleton of this machine's own, one
        // for each entity where the view runs for entities, which the entity's end takes out.
        void WaitingEntry(MethodDeclarationSyntax syntax, IMethodSymbol method, string kind, string head, List<string> list,
            IParameterSymbol handled, ITypeSymbol heard, OnChangedInfo changed)
        {
            string name = TurningName(ViewName(method));
            var asked = list.FirstOrDefault(b => b.StartsWith("query (", StringComparison.Ordinal));
            if (asked != null)
            {
                Report(syntax.Identifier, "PCS0598", $"`{method.Name}` waits, and the rows of `{BoundName(asked)}` change while it does, so it can't be handed them. "
                    + $"Copy what it needs of them into a singleton in a [View, Native] that doesn't wait, and take the singleton here.");
                return;
            }
            var taken = new List<string>(list.Where(b => !IsFilter(b)));
            var passed = taken.Select(BoundName).ToList();
            if (changed != null)
            {
                for (int i = 0; i < changed.ValueParams.Count; i++)
                {
                    taken.Insert(i, TypeName(changed.ValueParams[i].Type, syntax) + " " + changed.ValueParams[i].Name);
                    passed.Insert(i, i == 0 && changed.ValueParams.Count == 2 ? "purrChange.old" : "purrChange.value");
                }
            }
            else if (handled != null && heard != null && Reads(syntax, handled))
            {
                taken.Insert(0, Reference(heard) + " " + handled.Name);
                passed.Insert(0, handled.Name);
            }
            head = head.Replace("async event(", "event(");
            string body = Beside(method, name, "Body");
            // The entity it runs for is the entry's `this`, which a function has none of: handed, under its name
            waitingEntity = entityParameter != null;
            if (waitingEntity && syntax.Under<IdentifierNameSyntax>().Any(id => id.Identifier.ValueText == entityParameter.Name && Same(model.GetSymbolInfo(id).Symbol, entityParameter)))
            {
                taken.Add("Entity " + entityParameter.Name);
                passed.Add("this");
            }
            Line(0, $"// What `{method.ContainingType.Name}.{method.Name}` does, which waits: `{name}`, below, starts it");
            Line(0, "async void " + body + "(" + string.Join(", ", taken) + ")");
            try
            {
                Body(syntax, 0);
            }
            finally
            {
                waitingEntity = false;
            }
            output.Append('\n');
            string start = body + "(" + string.Join(", ", passed) + ")";
            if (kind != "view")
            {
                Line(0, head + " " + name + "(" + string.Join(", ", list) + ")");
                Line(0, "{");
                Line(1, start + ";");
                Line(0, "}");
                return;
            }
            // Whether it runs for entities: it takes one, a component of theirs, or a filter
            var components = method.Parameters.Where(p => IsComponentType(p.Type) && !IsSingleton(p.Type)).ToList();
            bool each = entityParameter != null || list.Any(IsFilter) || components.Count > 0 || code != null && (code.Self != null || code.Transform != Access.None);
            string waits = Beside(method, name, "Waits");
            Line(0, "local singleton " + waits + " { " + (each ? "Map<Entity, LocalTask> tasks;" : "LocalTask task;") + " }");
            output.Append('\n');
            Line(0, head + " " + name + "(" + string.Join(", ", list.Concat(new[] { "mut " + waits + " purrWaits" })) + ")");
            Line(0, "{");
            if (!each)
            {
                Line(1, "if (purrWaits.task.isRunning) return;");
                Line(1, "purrWaits.task = " + start + ";");
                Line(0, "}");
                return;
            }
            Line(1, "if (purrWaits.tasks.TryGet(this, out var purrTask) && purrTask.isRunning) return;");
            Line(1, "purrWaits.tasks[this] = " + start + ";");
            Line(0, "}");
            output.Append('\n');
            // ...and an entity that ends takes its task out, so the singleton holds those of the entities there are
            var those = list.Where(b => !IsFilter(b)).Select(b => Regex.Replace(b, @"^(mut |local |verified |previous )+", "")).Where(b => IsRowBinding(b, method)).Select(b => "with " + b.Substring(0, b.LastIndexOf(' '))).Concat(list.Where(IsFilter)).Distinct().ToList();
            Line(0, "local event(Destroyed) " + Beside(method, name, "Gone") + "(" + string.Join(", ", those.Concat(new[] { "mut " + waits + " purrWaits" })) + ")");
            Line(0, "{");
            Line(1, "purrWaits.tasks.Remove(this);");
            Line(0, "}");
        }

        bool waitingEntity; // In the body of a static entry that waits, which names its entity as a function does

        static bool IsFilter(string binding) => binding.StartsWith("with ", StringComparison.Ordinal) || binding.StartsWith("without ", StringComparison.Ordinal);

        // Whether a binding of an entry's is a component of the entities it runs for, not a singleton or the like
        bool IsRowBinding(string binding, IMethodSymbol method)
        {
            string name = BoundName(binding), type = binding.Substring(0, binding.LastIndexOf(' '));
            if (type == "Transform" || code?.Self != null && name == code.Self.Name)
                return true;
            return method.Parameters.Any(p => p.Name == name && IsComponentType(p.Type) && !IsSingleton(p.Type))
                || code != null && code.Components.Any(c => c.Name == name);
        }

        // The field a class keeps for each of its [View, Native] methods that wait: its entity's task, while it waits
        static string WaitsField(IMethodSymbol view) => "purrWaits" + view.Name;

        List<string> WaitingFields(INamedTypeSymbol type)
        {
            var lines = new List<string>();
            foreach (var view in type.GetMembers().OfType<IMethodSymbol>().Where(m => m.IsAsync && NativeEach(m)))
            {
                lines.Add($"// What `{view.Name}` waits for: a view that waits isn't run again until it is done");
                lines.Add("local LocalTask " + WaitsField(view) + ";");
            }
            return lines;
        }

        // Whether lowered code is this machine's here: a view, a local handler, and what only they call
        bool LocalHere => localCode || code != null && code.Local && !code.Match;

        // A task kept in a variable of lowered code is Purr's handle: `PurrTask<int> task = Count(cells);`
        string KeptTask(INamedTypeSymbol task, SyntaxNode at) =>
            at?.Parent is VariableDeclarationSyntax declared && declared.Parent is LocalDeclarationStatementSyntax && IsTask(task, out var given)
                ? (LocalHere ? "LocalTask" : "Task") + (given == null ? "" : "<" + TypeName(given, at) + ">")
                : null;

        // A call of a worker in lowered code, `Chunk_BuildMesh(input, priority: WorkerPriority.Urgent)`, or what is said of
        // one that can't be here. `with` is the priority its `.With(...)` says, already written. Null for a call of
        // anything else.
        string WorkerCall(InvocationExpressionSyntax call, IMethodSymbol method, string with = null)
        {
            if (!IsWorker(method))
                return null;
            if (workerBody != null)
                return RefuseAt(call, "PCS0597", $"`{workerBody.Name}` is a [Worker], so it can't start the worker `{method.Name}`: a worker runs to its end without waiting. Move what both need to a plain static method, and call that.");
            if (!(localCode || code != null && code.Local && !code.Match))
                return RefuseAt(call, "PCS0598", $"Simulated code can't start the worker `{method.Name}`, because every machine would finish it at a different time. Await it in a [View] or an [On<T>, Local] method, and send a [Command] with what it made if the match needs it.");
            if (workersRefused.Contains(method.OriginalDefinition))
                return "default";
            Reach(method);
            var arguments = string.Join(", ", CallArguments(call, method));
            string priority = with ?? WorkerPriorityOf(method);
            if (priority != null)
                arguments = arguments.Length == 0 ? "priority: " + priority : arguments + ", priority: " + priority;
            return Reference(method) + "(" + arguments + ")";
        }
    }
}
