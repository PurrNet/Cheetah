// State machines (`StateMachine<T, TState>`): lowers to packages/statemachines (`StateMachines.Machine`).
// The state is the class's own enum field; the machine, a hidden field beside it in the class's component, keeps
// which state was entered last and when. `Machine.Run(this)` becomes a function of one `machine` statement, each state's
// code a call of the class's method handed what it needs (the leaves' frame, shared with behavior trees). What is wrong
// with its states is purrc's to say (compiler/src/state_forms.inc).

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
        sealed class StateMachineInfo
        {
            public IFieldSymbol Field;              // the static readonly StateMachine<T, TState>
            public INamedTypeSymbol AgentType;      // T
            public INamedTypeSymbol StateType;      // TState
            public IFieldSymbol StateField;         // T's field that holds the state
            public string MachineField;             // the hidden field in T's component
            public string RunName;
            // The states in the order given: the enum's member, each method (null: none) and where it is given
            public readonly List<(IFieldSymbol Member, IMethodSymbol Enter, IMethodSymbol Simulate, IMethodSymbol Exit, SyntaxNode At)> States =
                new List<(IFieldSymbol, IMethodSymbol, IMethodSymbol, IMethodSymbol, SyntaxNode)>();
            public IEnumerable<IMethodSymbol> Leaves =>
                States.SelectMany(s => new[] { s.Enter, s.Simulate, s.Exit }).Where(m => m != null).Distinct(SymbolEqualityComparer.Default).Cast<IMethodSymbol>();
            public bool Used;     // run somewhere: its Run is written
        }

        bool stateMachinesDiscovered;
        readonly Dictionary<IFieldSymbol, StateMachineInfo> stateMachines = new Dictionary<IFieldSymbol, StateMachineInfo>(SymbolEqualityComparer.Default);

        static bool IsStateMachineType(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.Name == "StateMachine" && n.TypeArguments.Length == 2 && IsPurrApi(n);

        const string StateMachineError = "PCS0700";

        // The names of what a state machine is asked, by which a call of one is told from any other before it is bound
        HashSet<string> stateMachineMethods;
        HashSet<string> StateMachineMethods() => stateMachineMethods ??= new HashSet<string>(
            compilation.GetTypesByMetadataName("PurrNet.Cheetah.StateMachine`2").SelectMany(type => type.GetMembers()).OfType<IMethodSymbol>().Select(method => method.Name), StringComparer.Ordinal);

        void DiscoverStateMachines()
        {
            if (stateMachinesDiscovered) return;
            stateMachinesDiscovered = true;
            foreach (var tree in GameTreesOf("StateMachine"))
            {
                var m = ModelOf(tree);
                foreach (var fieldDecl in tree.Declared<FieldDeclarationSyntax>())
                {
                    foreach (var variable in fieldDecl.Declaration.Variables)
                    {
                        if (!(m.GetDeclaredSymbol(variable) is IFieldSymbol field) || !IsStateMachineType(field.Type)) continue;
                        var type = (INamedTypeSymbol)field.Type;
                        if (!field.IsStatic || !field.IsReadOnly)
                        {
                            Report(variable.Identifier, StateMachineError, $"Make `{field.Name}` `static readonly`: a `StateMachine<{type.TypeArguments[0].Name}, {type.TypeArguments[1].Name}>` is the class's one table of states, and each object's state is its own field.");
                            continue;
                        }
                        if (!(type.TypeArguments[0] is INamedTypeSymbol agent) || !IsIdentity(agent))
                        {
                            Report(variable.Identifier, StateMachineError, $"`StateMachine<{type.TypeArguments[0].Name}, ...>` needs a simulated script as its first type argument, like `StateMachine<Guard, Guard.State>`.");
                            continue;
                        }
                        if (!Same(field.ContainingType, agent))
                        {
                            Report(variable.Identifier, StateMachineError, $"Declare `{field.Name}` in `{agent.Name}`, the script whose states it runs: what it keeps of each object is `{agent.Name}`'s own, by the machine's name.");
                            continue;
                        }
                        var own = agent.GetMembers(field.Name + "_Run").FirstOrDefault();
                        if (own != null)
                        {
                            Report(variable.Identifier, StateMachineError, $"`{agent.Name}.{own.Name}` has the name of `{field.Name}`'s own function in the match. Rename the method or the machine.");
                            continue;
                        }
                        if (variable.Initializer?.Value == null)
                        {
                            Report(variable.Identifier, StateMachineError, $"Give `{field.Name}` its states: `StateMachine<{agent.Name}, {type.TypeArguments[1].Name}>.Of(g => g.state).State({type.TypeArguments[1].Name}.X, simulate: g => g.X())`.");
                            continue;
                        }
                        var info = new StateMachineInfo
                        {
                            Field = field,
                            AgentType = agent,
                            StateType = type.TypeArguments[1] as INamedTypeSymbol,
                            MachineField = "purrMachine_" + field.Name,
                            RunName = field.ContainingType.Name + "_" + field.Name + "_Run",
                        };
                        if (ParseStateMachine(m, variable.Initializer.Value, info))
                            stateMachines[field] = info;
                    }
                }
            }
        }

        // `StateMachine<T, S>.Of(g => g.state).State(S.A, simulate: g => g.A())...`, read from the inside out
        bool ParseStateMachine(CachedModel m, ExpressionSyntax expr, StateMachineInfo info)
        {
            expr = Strip(expr);
            if (!(expr is InvocationExpressionSyntax call) || !(m.GetSymbolInfo(call).Symbol is IMethodSymbol method)
                || !IsStateMachineType(method.ContainingType))
            {
                Report(expr, StateMachineError, $"Build `{info.Field.Name}` in one expression: `StateMachine<{info.AgentType.Name}, {info.StateType?.Name}>.Of(g => g.state)`, then `.State(...)` for each state.");
                return false;
            }
            var args = call.ArgumentList.Arguments;
            if (method.Name == "Of")
            {
                var body = args.Count == 1 ? LambdaBody(args[0].Expression) : null;
                if (body is MemberAccessExpressionSyntax access && Strip(access.Expression) is IdentifierNameSyntax
                    && m.GetSymbolInfo(access).Symbol is IFieldSymbol stateField && !stateField.IsStatic
                    && Same(stateField.ContainingType, info.AgentType) && Same(stateField.Type, info.StateType))
                {
                    if (IsLocalMember(stateField))
                    {
                        Report(access, StateMachineError, $"`{stateField.Name}` is [Local], kept on this machine only, so a state machine can't run on it. Remove [Local] from `{stateField.Name}`.");
                        return false;
                    }
                    info.StateField = stateField;
                    return true;
                }
                if (body is MemberAccessExpressionSyntax inherited && m.GetSymbolInfo(inherited).Symbol is IFieldSymbol above
                    && !above.IsStatic && !Same(above.ContainingType, info.AgentType))
                {
                    Report(inherited, StateMachineError, $"`{above.Name}` is `{above.ContainingType.Name}`'s: declare the machine on `{above.ContainingType.Name}`, where `{above.Name}` is declared, with its states' methods. A machine, its field and its methods belong to one script.");
                    return false;
                }
                Report(args.Count == 1 ? (SyntaxNode)args[0] : call, StateMachineError, $"`Of` takes the field that holds the state, like `g => g.state`: a field of `{info.AgentType.Name}` of type `{info.StateType?.Name}`.");
                return false;
            }
            if (method.Name == "State" && call.Expression is MemberAccessExpressionSyntax on)
            {
                if (!ParseStateMachine(m, on.Expression, info)) return false;
                IFieldSymbol member = null;
                IMethodSymbol enter = null, simulate = null, exit = null;
                for (int i = 0; i < args.Count; i++)
                {
                    var name = args[i].NameColon?.Name.Identifier.ValueText ?? (i == 0 ? "state" : i == 1 ? "enter" : i == 2 ? "simulate" : "exit");
                    if (name == "state")
                    {
                        if (m.GetSymbolInfo(Strip(args[i].Expression)).Symbol is IFieldSymbol f && f.HasConstantValue && Same(f.ContainingType, info.StateType))
                        {
                            member = f;
                            continue;
                        }
                        Report(args[i], StateMachineError, $"Name the state as a member of `{info.StateType?.Name}`, like `{info.StateType?.Name}.{info.StateType?.MemberNames.FirstOrDefault(n => !n.StartsWith(".", StringComparison.Ordinal)) ?? "Idle"}`.");
                        return false;
                    }
                    if (Strip(args[i].Expression) is LiteralExpressionSyntax nothing && nothing.IsKind(SyntaxKind.NullLiteralExpression))
                        continue;
                    var called = StateMethod(m, args[i].Expression, info);
                    if (called == null)
                    {
                        var body = LambdaBody(args[i].Expression);
                        if (body is BlockSyntax one && one.Statements.Count == 1 && one.Statements[0] is ExpressionStatementSyntax only) body = only.Expression;
                        if (body is InvocationExpressionSyntax up && m.GetSymbolInfo(up).Symbol is IMethodSymbol upper && !upper.IsStatic
                            && upper.Parameters.Length == 0 && !Same(upper.ContainingType, info.AgentType) && IsIdentity(upper.ContainingType))
                            Report(args[i], StateMachineError, $"`{upper.Name}` is `{upper.ContainingType.Name}`'s: declare the machine on `{upper.ContainingType.Name}`, with its field and its states' methods, or give `{info.AgentType.Name}` a method of its own that calls it.");
                        else
                            Report(args[i], StateMachineError, $"A state's `{name}` must call a method of `{info.AgentType.Name}` that takes no parameters, like `g => g.Chase()`.");
                        return false;
                    }
                    if (called.IsVirtual || called.IsAbstract || called.IsOverride)
                    {
                        Report(args[i], StateMachineError, $"`{called.Name}` is virtual: a state runs `{info.AgentType.Name}`'s own `{called.Name}`, so an override in a script under `{info.AgentType.Name}` wouldn't run. Make `{called.Name}` non-virtual.");
                        return false;
                    }
                    if (name == "enter") enter = called;
                    else if (name == "simulate") simulate = called;
                    else exit = called;
                }
                if (member == null) return false;
                info.States.Add((member, enter, simulate, exit, args[0]));
                return true;
            }
            Report(call, StateMachineError, $"`{method.Name}` isn't part of building a state machine. Use `Of(g => g.state)`, then `.State(...)` for each state.");
            return false;
        }

        static bool Derives(INamedTypeSymbol type, INamedTypeSymbol from)
        {
            for (var at = type.BaseType; at != null; at = at.BaseType)
                if (SymbolEqualityComparer.Default.Equals(at, from)) return true;
            return false;
        }

        static CSharpSyntaxNode LambdaBody(ExpressionSyntax e) => Strip(e) switch
        {
            SimpleLambdaExpressionSyntax simple => simple.Body,
            ParenthesizedLambdaExpressionSyntax paren when paren.ParameterList.Parameters.Count == 1 => paren.Body,
            _ => null,
        };

        IMethodSymbol StateMethod(CachedModel m, ExpressionSyntax e, StateMachineInfo info)
        {
            var body = LambdaBody(e);
            if (body is BlockSyntax block && block.Statements.Count == 1 && block.Statements[0] is ExpressionStatementSyntax only)
                body = only.Expression;
            if (body is InvocationExpressionSyntax call && call.ArgumentList.Arguments.Count == 0
                && m.GetSymbolInfo(call).Symbol is IMethodSymbol method && !method.IsStatic && method.Parameters.Length == 0
                && Same(method.ContainingType, info.AgentType) && call.Expression is MemberAccessExpressionSyntax
                && method.DeclaringSyntaxReferences.Length > 0)
                return method;
            return null;
        }

        StateMachineInfo StateMachineOf(ExpressionSyntax receiver, CachedModel m)
        {
            if (receiver == null) return null;
            return m.GetSymbolInfo(Strip(receiver)).Symbol is IFieldSymbol field && stateMachines.TryGetValue(field, out var info) ? info : null;
        }

        // The hidden field each machine of the class keeps in its component (Identity.cs, the component's fields)
        List<(string Text, SyntaxNode At)> StateMachineFields(INamedTypeSymbol type)
        {
            DiscoverStateMachines();
            var lines = new List<(string, SyntaxNode)>();
            foreach (var info in stateMachines.Values.Where(i => Same(i.AgentType, type)).OrderBy(i => i.MachineField, StringComparer.Ordinal))
            {
                lines.Add(("StateMachines.Machine " + info.MachineField + ";", info.Field.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax()));
            }
            return lines;
        }

        // What the study learns of a call (Identity.Facts, Call)
        void StateMachineNoteCall(Facts f, InvocationExpressionSyntax call, IMethodSymbol method, CachedModel m)
        {
            if (f == null || !IsStateMachineType(method.ContainingType) || !(call.Expression is MemberAccessExpressionSyntax on)) return;
            var info = StateMachineOf(on.Expression, m);
            if (info == null || f.Self == null || call.ArgumentList.Arguments.Count != 1
                || !SelfEntity(call.ArgumentList.Arguments[0].Expression, f))
                return;
            switch (method.Name)
            {
                case "Run":
                    info.Used = true;
                    Raise(ref f.Self.Use, Access.Write);
                    f.Time = true;
                    foreach (var leaf in info.Leaves)
                    {
                        Learn(leaf);
                        f.Calls.Add(new CallSite { Node = call, Callee = leaf, Receiver = f.Self });
                    }
                    break;
                case "Restart":
                    Raise(ref f.Self.Use, Access.Write);
                    break;
                case "TicksIn":
                    Raise(ref f.Self.Use, Access.Read);
                    f.Time = true;
                    break;
            }
        }

        // `Machine.Run(this)`, `Machine.Restart(this)`, `Machine.TicksIn(this)` (Expressions, Call)
        string StateMachineCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!IsStateMachineType(method.ContainingType)) return null;
            if (method.Name == "Of" || method.Name == "State")
            {
                Report(call, StateMachineError, "Build a state machine only in its `static readonly` field's initializer.");
                return "default";
            }
            var info = call.Expression is MemberAccessExpressionSyntax on ? StateMachineOf(on.Expression, model) : null;
            if (info == null)
            {
                Report(call, StateMachineError, $"Call `StateMachine.{method.Name}` on the class's `static readonly StateMachine<T, TState>` field, like `Machine.{method.Name}(this)`.");
                return "default";
            }
            if (code?.Self != null && !Same(code.Self.Type, info.AgentType) && code.Self.Type is INamedTypeSymbol under
                && Derives(under, info.AgentType))
            {
                Report(call, StateMachineError, $"`{info.Field.Name}` is `{info.AgentType.Name}`'s: call `{info.Field.Name}.{method.Name}(this)` in `{info.AgentType.Name}`'s own methods, which `{under.Name}` runs as its own.");
                return "default";
            }
            if (code?.Self == null || call.ArgumentList.Arguments.Count != 1 || !SelfEntity(call.ArgumentList.Arguments[0].Expression, code)
                || !Same(code.Self.Type, info.AgentType))
            {
                Report(call, StateMachineError, $"`{info.Field.Name}.{method.Name}` runs for the object whose code calls it: pass `this`, from a method of `{info.AgentType.Name}`. To change another object's state, set its `{info.StateField?.Name}` field.");
                return "default";
            }
            string self = code.Self.Name;
            switch (method.Name)
            {
                case "Run":
                {
                    info.Used = true; // only a machine that runs has a Run of its own written
                    foreach (var leaf in info.Leaves)
                        Reach(leaf);
                    var args = new List<string> { self, code.TimeName };
                    args.AddRange(LeafUnionArgs(StateMachineUnion(info), call));
                    return StateMachineName(info, info.RunName) + "(" + string.Join(", ", args) + ")";
                }
                case "Restart":
                    return self + "." + info.MachineField + ".Restart()";
                case "TicksIn":
                    return self + "." + info.MachineField + ".TicksIn(" + code.TimeName + ".tick)";
            }
            return null;
        }

        // What every state's methods need, and the object's own component to change, whatever they need of it
        BehaviorLeafUnion StateMachineUnion(StateMachineInfo info)
        {
            var u = ComputeLeafUnion(info.Leaves);
            u.SelfUse = Access.None; // handed first, as `mut`
            return u;
        }

        string StateMachineName(StateMachineInfo info, string name)
        {
            var of = SpaceOf(info.Field.ContainingType);
            return string.IsNullOrEmpty(of) || of == space ? name : of + "." + name;
        }

        void EmitStateMachines()
        {
            foreach (var info in stateMachines.Values)
            {
                if (!info.Used) continue;
                Into(SpaceOf(info.Field.ContainingType));
                Reach(info.StateType);
                string stateType = Reference(info.StateType);
                var frame = LeafFrameOf(StateMachineUnion(info), info.AgentType,
                    new List<string> { "mut " + ComponentName(info.AgentType) + " purrSelf", "Time purrTime" });
                if (output.Length > 0) output.Append('\n');
                var declared = info.Field.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax();
                From(declared);
                Line(0, $"void {info.RunName}({string.Join(", ", frame.Params)})");
                Line(0, "{");
                Line(1, $"machine (purrSelf.{info.MachineField}, purrSelf.{info.StateField.Name}, purrTime.tick)");
                Line(1, "{");
                foreach (var state in info.States)
                {
                    From(state.At);
                    string line = $"case {stateType}.{state.Member.Name}:";
                    if (state.Enter != null) line += " enter " + LeafCall(state.Enter, frame) + ";";
                    if (state.Simulate != null) line += " simulate " + LeafCall(state.Simulate, frame) + ";";
                    if (state.Exit != null) line += " exit " + LeafCall(state.Exit, frame) + ";";
                    Line(2, line);
                }
                From(declared);
                Line(1, "}");
                Line(0, "}");
            }
        }
    }
}
