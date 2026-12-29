// The match's agents in simulated code: Unity's PurrNavMeshAgent is the Navigation package's Agent, which purr baked from the
// object's (compiler/cli/unity_navmeshes.inc), and Godot's PurrNavigationAgent3D its Follower, from the node's
// (purr_build_navigation.gd). The code's own object's is that component, handed to the method as a component is, and any other
// a reference to the entity that has it, an `Entity<Navigation.Agent>` (Unity.Physics.Kept, which takes both).
//
// A setting is a field of the component. What it's told (`SetDestination`, `Warp`) and what it works out
// (`remainingDistance`, `GetNextPathPosition()`) are the package's functions, which take the agent, and where they need its place,
// the entity it's on: what else those need of the match, purrc hands them from each caller.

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
        // An engine's agent of the match's, by the type code has it as: its members in the package's words, `{0}` being the agent,
        // `{1}` the entity it's on, and `{2}` and `{3}` what is given
        sealed class AgentWords
        {
            public string Component, Made; // The package's, and its struct as C# sees it (dev.purrnet.cheetah.generated's), which a Spawn makes for one
            public string Goes, Sends, Sent; // The property and the method that send it somewhere, and the field that says where to of one that isn't there yet
            public Dictionary<string, string> Fields; // A field of the component, read and set as it
            public Dictionary<string, string> Reads; // ...what is read from it
            public Dictionary<string, string> Sets; // ...what a set of those that take one is
            public Dictionary<string, string> Calls; // Its methods
            public string[] Asks = Array.Empty<string>(), Looks = Array.Empty<string>(); // ...those that only read it, and those that ask it and may have it look for its way first: any other tells it something
        }

        static readonly Dictionary<string, AgentWords> Agents = new Dictionary<string, AgentWords>(StringComparer.Ordinal)
        {
            ["PurrNavMeshAgent"] = new AgentWords
            {
                Component = "Navigation.Agent", Made = "Agent", Goes = "destination", Sends = "SetDestination", Sent = "sent",
                Fields = new Dictionary<string, string>(StringComparer.Ordinal)
                {
                    ["enabled"] = "enabled", ["speed"] = "speed", ["angularSpeed"] = "angularSpeed", ["acceleration"] = "acceleration",
                    ["stoppingDistance"] = "stoppingDistance", ["autoBraking"] = "autoBraking", ["baseOffset"] = "baseOffset", ["radius"] = "radius",
                    ["height"] = "height", ["updatePosition"] = "updatePosition", ["updateRotation"] = "updateRotation", ["isStopped"] = "stopped",
                    ["velocity"] = "velocity",
                },
                Reads = new Dictionary<string, string>(StringComparer.Ordinal)
                {
                    ["areaMask"] = "{0}.way.mask", ["agentType"] = "{0}.way.type", ["desiredVelocity"] = "{0}.desired", ["hasPath"] = "{0}.way.route.any",
                    ["pathPending"] = "false", ["pathStatus"] = "Navigation.StatusOf({0})", ["remainingDistance"] = "Navigation.Remaining({0})",
                    ["corners"] = "Navigation.CornersOf({0})", ["isOnNavMesh"] = "Navigation.IsOnGround({0}, {1})", ["destination"] = "Navigation.Destination({0}, {1})",
                    ["steeringTarget"] = "Navigation.SteeringTarget({0}, {1})", ["nextPosition"] = "Navigation.NextPosition({0}, {1})",
                    ["pathEndPosition"] = "Navigation.PathEnd({0}, {1})",
                },
                Sets = new Dictionary<string, string>(StringComparer.Ordinal)
                {
                    ["areaMask"] = "Navigation.SetMask({0}.way, {2})", ["agentType"] = "Navigation.SetType({0}.way, {2})",
                    ["destination"] = "Navigation.SetDestination({0}, {1}, {2})", ["nextPosition"] = "Navigation.SetPosition({0}, {1}, {2})",
                },
                Calls = new Dictionary<string, string>(StringComparer.Ordinal)
                {
                    ["SetDestination"] = "Navigation.SetDestination({0}, {1}, {2})", ["ResetPath"] = "Navigation.ResetPath({0})",
                    ["Warp"] = "Navigation.Warp({0}, {1}, {2})", ["Move"] = "Navigation.Move({0}, {1}, {2})",
                },
            },
            // Godot's (godot/addons/purr/build/purr_lower_agent.gd has the same of GDScript's names)
            ["PurrNavigationAgent3D"] = new AgentWords
            {
                Component = "Navigation.Follower", Made = "Follower",
                Fields = new Dictionary<string, string>(StringComparer.Ordinal)
                {
                    ["PathDesiredDistance"] = "pathDesired", ["TargetDesiredDistance"] = "targetDesired", ["PathMaxDistance"] = "maxDistance",
                    ["PathHeightOffset"] = "heightOffset",
                },
                Reads = new Dictionary<string, string>(StringComparer.Ordinal)
                {
                    ["NavigationLayers"] = "{0}.way.mask", ["TargetPosition"] = "{0}.way.destination",
                },
                Sets = new Dictionary<string, string>(StringComparer.Ordinal)
                {
                    ["NavigationLayers"] = "Navigation.SetMask({0}.way, {2})", ["TargetPosition"] = "Navigation.SetTarget({0}, {2})",
                },
                Calls = new Dictionary<string, string>(StringComparer.Ordinal)
                {
                    ["GetNextPathPosition"] = "Navigation.NextPlace({0}, {1})", ["IsNavigationFinished"] = "Navigation.Finished({0}, {1})",
                    ["IsTargetReachable"] = "Navigation.Reachable({0}, {1})", ["GetFinalPosition"] = "Navigation.LastPlace({0}, {1})",
                    ["GetCurrentNavigationPath"] = "Navigation.PathOf({0}, {1})", ["GetCurrentNavigationPathIndex"] = "Navigation.CornerOf({0}, {1})",
                    ["IsTargetReached"] = "{0}.reached", ["DistanceToTarget"] = "Navigation.ToTarget({0}, {1})",
                    ["GetNavigationLayerValue"] = "Navigation.Walks({0}.way, {2})", ["SetNavigationLayerValue"] = "Navigation.SetWalks({0}.way, {2}, {3})",
                },
                Asks = new[] { "IsTargetReached", "DistanceToTarget", "GetNavigationLayerValue" },
                Looks = new[] { "GetNextPathPosition", "IsNavigationFinished", "IsTargetReachable", "GetFinalPosition", "GetCurrentNavigationPath", "GetCurrentNavigationPathIndex" },
            },
        };

        static AgentWords AgentOf(ITypeSymbol type) => type is INamedTypeSymbol n && Agents.TryGetValue(n.Name, out var words) && IsPurrApi(n) ? words : null;

        static bool IsAgent(ITypeSymbol type) => AgentOf(type) != null;

        static bool IsPackageAgent(ITypeSymbol type, ITypeSymbol agent) =>
            type is INamedTypeSymbol n && n.Name == AgentOf(agent)?.Made && n.TypeKind == TypeKind.Struct && n.ContainingNamespace?.Name == "Navigation";

        static bool AgentTakesEntity(string text) => text.Contains("{1}");

        static bool IsAgentProperty(ISymbol symbol) => symbol is IPropertySymbol && !symbol.IsStatic && IsAgent(symbol.ContainingType);

        static bool ChangesAgent(IMethodSymbol method) =>
            AgentOf(method.ContainingType) is AgentWords words && words.Calls.ContainsKey(method.Name) && Array.IndexOf(words.Asks, method.Name) < 0;

        // ...and one that tells it something, which plain C# can't
        static bool TellsAgent(IMethodSymbol method) => ChangesAgent(method) && Array.IndexOf(AgentOf(method.ContainingType).Looks, method.Name) < 0;

        // What simulated code is told of Godot's own navigation, which `said` reaches: the match's words for it. Null for any other
        static string GodotNavigationWords(SyntaxNode line, CachedModel m, string said)
        {
            string name = line.DescendantNodesAndSelf().OfType<ExpressionSyntax>().Select(e => m.GetSymbolInfo(e).Symbol is ISymbol s ? (s as ITypeSymbol ?? s.ContainingType) : null)
                .FirstOrDefault(t => t != null && IsGodot(t) && t.Name.StartsWith("Navigation", StringComparison.Ordinal))?.Name;
            if (name == null)
                return null;
            return $"Simulated code can't use Godot's own navigation (`{said}`), which every machine would work out differently. "
                + (name.EndsWith("2D", StringComparison.Ordinal) ? "The match's is 3D: for a 2D game, keep a `Navigation.NavMesh` that code makes in a field, and ask it with `ground.FindPath(from, to, corners)`."
                    : name == "NavigationAgent3D" ? "Put a PurrNavigationAgent3D, which has the same members, under this node in its place, and write `PurrNavigationAgent3D` here."
                    : name == "NavigationObstacle3D" ? "The match's agents don't go around obstacles. Bake the NavigationRegion3D around what doesn't move."
                    : "Ask the baked regions with `Navigation.FindPath(Position, goal, corners)`, `Navigation.Nearest` or `Navigation.Raycast`, or have a PurrNavigationAgent3D tell the way.");
        }

        // `agent.TargetReached += Arrived;` in simulated code: Godot's signal reaches this machine's own code alone, and the
        // match has an event of the same name. Null for any other
        static string AgentSignalWords(ExpressionSyntax e, ISymbol symbol)
        {
            if (!(symbol is IEventSymbol) || !IsAgent(symbol.ContainingType))
                return null;
            string heard = "Events." + symbol.Name, given = e.Parent is AssignmentExpressionSyntax { Right: IdentifierNameSyntax method } ? method.Identifier.ValueText : "On" + symbol.Name;
            return $"`{symbol.ContainingType.Name}.{symbol.Name}` is heard on this machine alone, by code outside the simulation. In simulated code, hear it with a method of the agent's own node: "
                + $"`[On<{heard}>] void {given}({(symbol.Name == "WaypointReached" ? heard + " at" : "")})`.";
        }

        // The component a member's or a method's agent is: the code's own entity's, which it is handed, or another's through a
        // reference, which `changes` changes; null, said, for any other
        string AgentOn(ExpressionSyntax receiver, SyntaxNode at, ISymbol asked, bool changes)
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
            {
                string type = asked.ContainingType.Name;
                RefuseAt(at, "PCS0533", receiver == null
                    ? $"Use `GetComponent<{type}>()` in a method that runs for its entity."
                    : $"Simulated code can't use `{receiver}` here. Use `GetComponent<{type}>()` for this entity, or a reference for another, like a `{(IsGodotHost ? "[Export] public" : "public")} {type}` field.");
            }
            return null;
        }

        // What a member or a call is in Purr: null, said, where the agent as it was is asked what only the ground as it is now
        // says
        string AgentText(string text, string agent, ExpressionSyntax receiver, SyntaxNode at, string value = null, string second = null)
        {
            if (!AgentTakesEntity(text))
                return string.Format(text, agent, null, value, second);
            var held = HeldOf(receiver, code);
            if (held?.Previous == true)
                return RefuseAt(at, "PCS0515", $"`{receiver}` is the agent from the start of the tick, which has no place in the world. Drop `.Previous()` for the current value.");
            return string.Format(text, agent, held != null ? EntityOf(held, at) : OwnEntity(at), value, second);
        }

        // `agent.speed`, `agent.remainingDistance`: read, or a setting set where it is. Null for what isn't an agent's
        string AgentProperty(ExpressionSyntax m, ISymbol symbol)
        {
            if (!IsAgentProperty(symbol))
                return null;
            string name = symbol.Name, said = symbol.ContainingType.Name + "." + name;
            var words = AgentOf(symbol.ContainingType);
            bool written = IsWritten(m);
            if (words.Fields.TryGetValue(name, out var field))
                return AgentOn(ReceiverOf(m), m, symbol, written) is string on ? on + "." + field : "default";
            if (!words.Reads.TryGetValue(name, out var read))
                return RefuseAt(m, "PCS0533", $"`{said}` has no simulated version.");
            if (written)
                return RefuseAt(m, "PCS0533", words.Sets.ContainsKey(name) ? $"Set `{m}` in its own statement: `{m} = ...;`" : $"`{said}` is read-only.");
            return AgentOn(ReceiverOf(m), m, symbol, false) is string agent ? AgentText(read, agent, ReceiverOf(m), m) : "default";
        }

        // `agent.destination = place;`, `agent.areaMask |= 1 << 3;`: set through the package's function. Null for any other
        string AgentAssignment(AssignmentExpressionSyntax a)
        {
            if (!(Strip(a.Left) is MemberAccessExpressionSyntax m) || !(model.GetSymbolInfo(m).Symbol is ISymbol symbol) || !IsAgentProperty(symbol)
                || !(AgentOf(symbol.ContainingType) is AgentWords words) || !words.Sets.TryGetValue(symbol.Name, out var set))
                return null;
            if (!IsStatementOfItsOwn(a))
                return RefuseAt(a, "PCS0533", $"Set `{m}` in its own statement: `{m} = ...;`");
            string worked = CompoundOperator(a) ?? (a.Kind() is SyntaxKind.OrAssignmentExpression or SyntaxKind.AndAssignmentExpression or SyntaxKind.ExclusiveOrAssignmentExpression
                ? a.OperatorToken.Text.TrimEnd('=') : null);
            if (worked == null && !a.IsKind(SyntaxKind.SimpleAssignmentExpression))
                return RefuseAt(a, "PCS0533", $"Set all of `{m}` at once: `{m} = ...;`");
            string agent = AgentOn(m.Expression, m, symbol, true);
            if (agent == null)
                return "default";
            bool layers = IsGodotLayers(symbol);
            string value = worked == null ? layers ? GodotLayerInt(a.Right) : Expression(a.Right)
                : AgentText(words.Reads[symbol.Name], agent, m.Expression, m) + " " + worked + " " + (layers ? "(" + GodotLayerInt(a.Right) + ")" : Operand(a.Right));
            return AgentText(set, agent, m.Expression, m, value);
        }

        // `agent.SetDestination(place)`. Null for what isn't an agent's
        string AgentCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (method.IsStatic || !(AgentOf(method.ContainingType) is AgentWords words) || !words.Calls.TryGetValue(method.Name, out var text))
                return null;
            var receiver = ReceiverOf(call);
            var given = method.Parameters.Select((_, i) => Expression(ArgumentFor(call, method, i))).ToArray();
            bool changes = ChangesAgent(method);
            // Another's told where it isn't a statement of its own (`if (dog.SetDestination(home)) ...`): by its entity, in place
            if (changes && code != null && receiver != null && BoundOf(receiver, code) == null && HeldOf(receiver, code) is Held held && held.Kind == Hold.Reference
                && !held.Previous && EditingOf(held) == null && editing.Count == 0 && !method.ReturnsVoid)
            {
                if (JustMade(held, call))
                    return "default";
                if (ParallelEditRefused(call, words.Component))
                    return "default";
                return AgentToldHelper(method, words, text, call) + "(" + string.Join(", ", new[] { TheWorld(call), EntityOf(held, call) }.Concat(given)) + ")";
            }
            return AgentOn(receiver, call, method, changes) is string agent
                ? AgentText(text, agent, receiver, call, given.ElementAtOrDefault(0), given.ElementAtOrDefault(1)) : "default";
        }

        string AgentToldHelper(IMethodSymbol method, AgentWords words, string text, SyntaxNode at)
        {
            string type = TypeName(method.ReturnType, at);
            var takes = method.Parameters.Select(p => ", " + TypeName(p.Type, at) + " " + p.Name).ToArray();
            return Use("Agent" + method.Name,
                $"// {method.Name} of another entity's agent, and what it says\n" +
                $"{type} Agent{method.Name}(mut World world, Entity entity{string.Concat(takes)})\n" +
                "{\n" +
                $"    mut {type} said = default;\n" +
                $"    world.Edit<{words.Component}>(entity, agent)\n" +
                "    {\n" +
                $"        said = {string.Format(text, "agent", "entity", method.Parameters.ElementAtOrDefault(0)?.Name, method.Parameters.ElementAtOrDefault(1)?.Name)};\n" +
                "    }\n" +
                "    return said;\n" +
                "}\n", said: method.ContainingType.Name + "." + method.Name);
        }

        // ---- One just made ----

        // A setting of the agent of an object this tick makes, or where it's to go, as a field of the agent it is made with
        // (Unity.Physics.Made). Null for a member that isn't taken there
        SetLater AgentSetOfMade(ISymbol member, ExpressionSyntax value, StatementSyntax at)
        {
            var words = AgentOf(member.ContainingType);
            string field = words.Fields.TryGetValue(member.Name, out var own) ? own : member.Name == words.Goes ? words.Sent : null;
            return field == null ? null : new SetLater { Component = member.ContainingType, Symbol = member, Field = field, Value = value, At = at, As = text => text };
        }

        // `agent.SetDestination(goal);`
        SetLater AgentSentAsMade(InvocationExpressionSyntax call, IMethodSymbol method, StatementSyntax at)
        {
            var words = AgentOf(method.ContainingType);
            return words?.Sent == null || method.Name != words.Sends ? null
                : new SetLater { Component = method.ContainingType, Symbol = method, Field = words.Sent, Value = ArgumentFor(call, method, 0), At = at, As = text => text };
        }

        // It read or told otherwise: told, with what to write
        bool AgentTooSoon(Held held, SyntaxNode at)
        {
            var words = AgentOf(held.Type);
            string said = Strip(held.Entity).ToString();
            var line = (at.FirstAncestorOrSelf<StatementSyntax>() as ExpressionStatementSyntax)?.Expression;
            SyntaxNode given = line is AssignmentExpressionSyntax set ? set.Right : (line as InvocationExpressionSyntax)?.ArgumentList;
            string how = given != null && (CallsCode(given) || Writes(given).Any()) ? "Store the value in a local before `Instantiate`, then use it right after."
                : words.Sent == null ? "" : $"Right after `Instantiate`, set its settings (`{said}.speed = 5;`) and send it (`{said}.{words.Sends}(goal);`).";
            RefuseAt(at, "PCS0524", $"`{said}` spawns at the end of the tick, so its agent can't be used here yet. {how}{(how.Length > 0 ? " " : "")}Do the rest in the object's own `[On<Events.EarlySpawned>] void OnEarlySpawned()`, or on a later tick.");
            return true;
        }

        // ---- Facts ----

        // What a method's facts take of an agent's call: the agent it asks or changes, and the entity it's on (Identity.Facts, Call)
        void AgentCallFacts(Facts f, InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!(AgentOf(method.ContainingType) is AgentWords words) || !words.Calls.TryGetValue(method.Name, out var text))
                return;
            asksForAgents = true;
            var receiver = ReceiverOf(call);
            if (BoundOf(receiver, f) is Bound bound && IsAgent(bound.Type))
                bound.Use = Max(bound.Use, ChangesAgent(method) ? Access.Write : Access.Read);
            else
                BodyReached(f, call, method);
            AgentEntityFacts(f, text, receiver);
        }

        // ...a member read or set. True where it is one of the method's own agent (a reference's is a reference's:
        // Identity.References)
        bool AgentMemberFacts(Facts f, ExpressionSyntax node, ISymbol symbol, ExpressionSyntax receiver)
        {
            if (!IsAgentProperty(symbol))
                return false;
            asksForAgents = true;
            bool written = IsWritten(node);
            var words = AgentOf(symbol.ContainingType);
            if (words.Reads.TryGetValue(symbol.Name, out var read))
                AgentEntityFacts(f, written && words.Sets.TryGetValue(symbol.Name, out var set) ? set : read, receiver);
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
