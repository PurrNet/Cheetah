// The match's NavMesh agent in simulated code, the package's PurrNavMeshAgent: the Navigation package's Agent, which purr baked
// from the object's PurrNavMeshAgent (compiler/cli/unity_navmeshes.inc). The code's own object's is that component, handed to
// the method as a component is, and any other a reference to the entity that has it, an `Entity<Navigation.Agent>`
// (Unity.Physics.Kept, which takes both).
//
// A setting is the field of the Agent by the same name. What it's told (`SetDestination`, `Warp`) and what it works out
// (`remainingDistance`, `steeringTarget`) are the package's functions, which take the agent, and where they need its place, the
// entity it's on: what else those need of the match, purrc hands them from each caller.

using System;
using System.Collections.Generic;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        const string AgentComponent = "Navigation.Agent";

        static bool IsAgent(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "PurrNavMeshAgent" && IsPurrApi(n);

        // The Navigation package's Agent as C# sees it (dev.purrnet.cheetah.generated's), which a Spawn makes for one
        static bool IsPackageAgent(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "Agent" && n.TypeKind == TypeKind.Struct && n.ContainingNamespace?.Name == "Navigation";

        // The members that are a field of the Agent, read and set as it
        static readonly Dictionary<string, string> AgentFields = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["enabled"] = "enabled", ["speed"] = "speed", ["angularSpeed"] = "angularSpeed", ["acceleration"] = "acceleration",
            ["stoppingDistance"] = "stoppingDistance", ["autoBraking"] = "autoBraking", ["baseOffset"] = "baseOffset", ["radius"] = "radius",
            ["height"] = "height", ["updatePosition"] = "updatePosition", ["updateRotation"] = "updateRotation", ["isStopped"] = "stopped",
            ["velocity"] = "velocity",
        };

        // ...those read from it, `{0}` being the agent and `{1}` the entity it's on
        static readonly Dictionary<string, string> AgentReads = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["areaMask"] = "{0}.way.mask", ["agentType"] = "{0}.way.type", ["desiredVelocity"] = "{0}.desired", ["hasPath"] = "{0}.way.route.any",
            ["pathPending"] = "false", ["pathStatus"] = "Navigation.StatusOf({0})", ["remainingDistance"] = "Navigation.Remaining({0})",
            ["corners"] = "Navigation.CornersOf({0})", ["isOnNavMesh"] = "Navigation.IsOnGround({0}, {1})", ["destination"] = "Navigation.Destination({0}, {1})",
            ["steeringTarget"] = "Navigation.SteeringTarget({0}, {1})", ["nextPosition"] = "Navigation.NextPosition({0}, {1})",
            ["pathEndPosition"] = "Navigation.PathEnd({0}, {1})",
        };

        // ...and what a set of those that take one is, `{2}` being the value
        static readonly Dictionary<string, string> AgentSets = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["areaMask"] = "Navigation.SetMask({0}.way, {2})", ["agentType"] = "Navigation.SetType({0}.way, {2})",
            ["destination"] = "Navigation.SetDestination({0}, {1}, {2})", ["nextPosition"] = "Navigation.SetPosition({0}, {1}, {2})",
        };

        // Its methods, each of which changes it
        static readonly Dictionary<string, string> AgentCalls = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["SetDestination"] = "Navigation.SetDestination({0}, {1}, {2})", ["ResetPath"] = "Navigation.ResetPath({0})",
            ["Warp"] = "Navigation.Warp({0}, {1}, {2})", ["Move"] = "Navigation.Move({0}, {1}, {2})",
        };

        static bool AgentTakesEntity(string text) => text.Contains("{1}");

        static bool IsAgentProperty(ISymbol symbol) => symbol is IPropertySymbol && !symbol.IsStatic && IsAgent(symbol.ContainingType);

        static bool ChangesAgent(IMethodSymbol method) => IsAgent(method.ContainingType) && AgentCalls.ContainsKey(method.Name);

        // The Agent a PurrNavMeshAgent is: the code's own entity's, which it is handed, or another's through a reference, which
        // `changes` changes; null, said, for any other
        string AgentOn(ExpressionSyntax receiver, SyntaxNode at, bool changes)
        {
            if (code == null)
            {
                RefuseAt(at, "PCS0521", "An agent can't be used here. Use it inside a method, not in a property, operator or constant.");
                return null;
            }
            if (receiver != null && BoundOf(receiver, code) is Bound bound && IsAgent(bound.Type))
                return Expression(receiver);
            if (BodyHeld(receiver, at, changes, out bool refused) is string held)
                return held;
            if (!refused)
                RefuseAt(at, "PCS0533", receiver == null
                    ? "Use `GetComponent<PurrNavMeshAgent>()` in a method that runs for its entity."
                    : $"Simulated code can't use `{receiver}` here. Use `GetComponent<PurrNavMeshAgent>()` for this entity, or a reference for another, like a `public PurrNavMeshAgent` field.");
            return null;
        }

        // What a member or a call is in Purr: null, said, where the agent as it was is asked what only the ground as it is now
        // says
        string AgentText(string text, string agent, ExpressionSyntax receiver, SyntaxNode at, string value = null)
        {
            if (!AgentTakesEntity(text))
                return string.Format(text, agent, null, value);
            var held = HeldOf(receiver, code);
            if (held?.Previous == true)
                return RefuseAt(at, "PCS0515", $"`{receiver}` is the agent from the start of the tick, which has no place in the world. Drop `.Previous()` for the current value.");
            return string.Format(text, agent, held != null ? EntityOf(held, at) : OwnEntity(at), value);
        }

        // `agent.speed`, `agent.remainingDistance`: read, or a setting set where it is. Null for what isn't an agent's
        string AgentProperty(ExpressionSyntax m, ISymbol symbol)
        {
            if (!IsAgentProperty(symbol))
                return null;
            string name = symbol.Name;
            bool written = IsWritten(m);
            if (AgentFields.TryGetValue(name, out var field))
                return AgentOn(ReceiverOf(m), m, written) is string on ? on + "." + field : "default";
            if (!AgentReads.TryGetValue(name, out var read))
                return RefuseAt(m, "PCS0533", $"`PurrNavMeshAgent.{name}` has no simulated version.");
            if (written)
                return RefuseAt(m, "PCS0533", AgentSets.ContainsKey(name) ? $"Set `{m}` in its own statement: `{m} = ...;`" : $"`PurrNavMeshAgent.{name}` is read-only.");
            return AgentOn(ReceiverOf(m), m, false) is string agent ? AgentText(read, agent, ReceiverOf(m), m) : "default";
        }

        // `agent.destination = place;`, `agent.areaMask |= 1 << 3;`: set through the package's function. Null for any other
        string AgentAssignment(AssignmentExpressionSyntax a)
        {
            if (!(Strip(a.Left) is MemberAccessExpressionSyntax m) || !IsAgentProperty(model.GetSymbolInfo(m).Symbol) || !AgentSets.TryGetValue(m.Name.Identifier.ValueText, out var set))
                return null;
            if (!IsStatementOfItsOwn(a))
                return RefuseAt(a, "PCS0533", $"Set `{m}` in its own statement: `{m} = ...;`");
            string worked = CompoundOperator(a) ?? (a.Kind() is SyntaxKind.OrAssignmentExpression or SyntaxKind.AndAssignmentExpression or SyntaxKind.ExclusiveOrAssignmentExpression
                ? a.OperatorToken.Text.TrimEnd('=') : null);
            if (worked == null && !a.IsKind(SyntaxKind.SimpleAssignmentExpression))
                return RefuseAt(a, "PCS0533", $"Set all of `{m}` at once: `{m} = ...;`");
            string agent = AgentOn(m.Expression, m, true);
            if (agent == null)
                return "default";
            string value = worked == null ? Expression(a.Right) : AgentText(AgentReads[m.Name.Identifier.ValueText], agent, m.Expression, m) + " " + worked + " " + Operand(a.Right);
            return AgentText(set, agent, m.Expression, m, value);
        }

        // `agent.SetDestination(place)`. Null for what isn't an agent's
        string AgentCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!IsAgent(method.ContainingType) || method.IsStatic || !AgentCalls.TryGetValue(method.Name, out var text))
                return null;
            var receiver = ReceiverOf(call);
            string value = method.Parameters.Length > 0 ? Expression(ArgumentFor(call, method, 0)) : null;
            // Another's told where it isn't a statement of its own (`if (dog.SetDestination(home)) ...`): by its entity, in place
            if (code != null && receiver != null && BoundOf(receiver, code) == null && HeldOf(receiver, code) is Held held && held.Kind == Hold.Reference
                && !held.Previous && EditingOf(held) == null && editing.Count == 0 && !method.ReturnsVoid)
            {
                if (ParallelEditRefused(call, AgentComponent))
                    return "default";
                return AgentToldHelper(method.Name) + "(" + TheWorld(call) + ", " + EntityOf(held, call) + ", " + value + ")";
            }
            return AgentOn(receiver, call, true) is string agent ? AgentText(text, agent, receiver, call, value) : "default";
        }

        string AgentToldHelper(string name) => Use("Agent" + name,
            $"// {name} of another entity's agent, and what it says\n" +
            $"bool Agent{name}(mut World world, Entity<{AgentComponent}> entity, float3 to)\n" +
            "{\n" +
            "    mut bool did = false;\n" +
            $"    world.Edit<{AgentComponent}>(entity, agent)\n" +
            "    {\n" +
            $"        did = Navigation.{name}(agent, entity, to);\n" +
            "    }\n" +
            "    return did;\n" +
            "}\n", said: "PurrNavMeshAgent." + name);

        // ---- Facts ----

        // What a method's facts take of an agent's call: the Agent it changes, and the entity it's on (Identity.Facts, Call)
        void AgentCallFacts(Facts f, InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!ChangesAgent(method))
                return;
            asksForAgents = true;
            var receiver = ReceiverOf(call);
            if (BoundOf(receiver, f) is Bound bound && IsAgent(bound.Type))
                bound.Use = Access.Write;
            else
                BodyReached(f, call, method);
            AgentEntityFacts(f, AgentCalls[method.Name], receiver);
        }

        // ...a member read or set. True where it is one of the method's own agent (a reference's is a reference's:
        // Identity.References)
        bool AgentMemberFacts(Facts f, ExpressionSyntax node, ISymbol symbol, ExpressionSyntax receiver)
        {
            if (!IsAgentProperty(symbol))
                return false;
            asksForAgents = true;
            bool written = IsWritten(node);
            if (AgentReads.TryGetValue(symbol.Name, out var read))
                AgentEntityFacts(f, written && AgentSets.TryGetValue(symbol.Name, out var set) ? set : read, receiver);
            if (!(BoundOf(receiver, f) is Bound bound) || !IsAgent(bound.Type))
                return false;
            bound.Use = Max(bound.Use, written ? Access.Write : Access.Read);
            return true;
        }

        void AgentEntityFacts(Facts f, string text, ExpressionSyntax receiver) =>
            f.Entity |= AgentTakesEntity(text) && (BoundOf(receiver, f) != null || HeldOf(receiver, f)?.Kind is Hold.Own or Hold.Lookup);

        bool asksForAgents; // The game's code uses agents, so the match has those of its scenes and the NavMeshes they walk (Navigation, NavigationFacts)
    }
}
