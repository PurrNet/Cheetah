// The match's agents in simulated code: Unity's PurrNavMeshAgent is the Navigation package's Agent, which purr baked from the
// object's (compiler/cli/unity_navmeshes.inc), and Godot's PurrNavigationAgent3D its Follower, from the node's
// (purr_build_navigation.gd). The code's own object's is that component, handed to the method as a component is, and any other
// a reference to the entity that has it, an `Entity<Navigation.Agent>` (Unity.Physics.Kept, which takes both). What agents go
    // around, Unity's own NavMeshObstacle, is the package's Obstacle and is reached the same way, as are the links they go over
    // (Unity.Links); so are Unity's Tilemap and Grid, the Tiles package's (their words: Unity.Tilemaps).
//
// A setting is a field of the component. What it's told (`SetDestination`, `Warp`) and what it works out
// (`remainingDistance`, `GetNextPathPosition()`) are the package's functions, which take the agent, and where they need its place,
// the entity it's on: what else those need of the match, purrc hands them from each caller.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // An engine's agent of the match's, by the type code has it as: its members in the package's words, `{0}` being the agent,
        // `{1}` the entity it's on, and `{2}` and those after it what is given
        sealed class AgentWords
        {
            public string Component, Made; // The package's, and its struct as C# sees it (dev.purrnet.cheetah.generated's), which a Spawn makes for one
            public Dictionary<string, string> Fields; // A field of the component, read and set as it
            public Dictionary<string, string> Reads; // ...what is read from it
            public Dictionary<string, string> Sets; // ...what a set of those that take one is
            public Dictionary<string, (string Read, string Kept)> Keeps = new Dictionary<string, (string, string)>(StringComparer.Ordinal); // A field above that isn't as C# has it: `{0}` read of it, and what it keeps of the `{0}` it's given
            public Dictionary<string, string> Calls; // Its methods
            public string[] Asks = Array.Empty<string>(), Looks = Array.Empty<string>(); // ...those that only read it, and those that ask it and may have it look for its way first: any other tells it something
            public Dictionary<string, string> Not; // What a member the match hasn't is used for in its place
        }

        static readonly Dictionary<string, AgentWords> Agents = new Dictionary<string, AgentWords>(StringComparer.Ordinal)
        {
            ["PurrNavMeshAgent"] = new AgentWords
            {
                Component = "Navigation.Agent", Made = "Agent",
                Fields = new Dictionary<string, string>(StringComparer.Ordinal)
                {
                    ["enabled"] = "enabled", ["speed"] = "speed", ["angularSpeed"] = "angularSpeed", ["acceleration"] = "acceleration",
                    ["stoppingDistance"] = "stoppingDistance", ["autoBraking"] = "autoBraking", ["baseOffset"] = "baseOffset", ["radius"] = "radius",
                    ["height"] = "height", ["updatePosition"] = "updatePosition", ["updateRotation"] = "updateRotation", ["isStopped"] = "stopped",
                    ["velocity"] = "velocity", ["obstacleAvoidanceType"] = "avoidance", ["avoidancePriority"] = "priority",
                    ["autoRepath"] = "way.repaths", ["autoTraverseOffMeshLink"] = "crossesLinks",
                },
                // (Unity's ObstacleAvoidanceType is its number in simulated code, as any enum of Unity's, and the package numbers
                // its Avoidance the same. A priority past either end is taken to it, as Unity does)
                Keeps = new Dictionary<string, (string, string)>(StringComparer.Ordinal)
                {
                    ["obstacleAvoidanceType"] = ("int({0})", "Navigation.Avoidance({0})"), ["avoidancePriority"] = ("{0}", "Math.Clamp({0}, 0, 99)"),
                },
                Reads = new Dictionary<string, string>(StringComparer.Ordinal)
                {
                    ["areaMask"] = "{0}.way.mask", ["agentType"] = "{0}.way.type", ["desiredVelocity"] = "{0}.desired", ["hasPath"] = "{0}.way.route.any",
                    ["pathPending"] = "false", ["isPathStale"] = "{0}.way.route.stale", ["pathStatus"] = "Navigation.StatusOf({0})", ["remainingDistance"] = "Navigation.Remaining({0})",
                    ["corners"] = "Navigation.CornersOf({0})", ["isOnNavMesh"] = "Navigation.IsOnGround({0}, {1})", ["destination"] = "Navigation.Destination({0}, {1})",
                    ["steeringTarget"] = "Navigation.SteeringTarget({0}, {1})", ["nextPosition"] = "Navigation.NextPosition({0}, {1})",
                    ["pathEndPosition"] = "Navigation.PathEnd({0}, {1})", ["isOnOffMeshLink"] = "Navigation.OnLink({0})",
                    ["currentOffMeshLinkData"] = "Navigation.LinkOf({0})", ["nextOffMeshLinkData"] = "Navigation.NextLink({0})",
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
                    ["CompleteOffMeshLink"] = "Navigation.CompleteLink({0}, {1})", ["ActivateCurrentOffMeshLink"] = "Navigation.CloseLink(Navigation.LinkOf({0}), {2})",
                },
                Asks = new[] { "ActivateCurrentOffMeshLink" }, // (it's the link's that it changes)
            },
            // No agent, and its code reaches it as one: the Box2D package's character, beside the object's PurrRigidbody2D
            [Controller2D] = new AgentWords
            {
                Component = "Box2D.CharacterController", Made = "CharacterController",
                Fields = new Dictionary<string, string>(StringComparer.Ordinal)
                {
                    ["slopeLimit"] = "slopeLimit", ["stickSpeed"] = "stickSpeed", ["gravityScale"] = "gravityScale", ["layerMask"] = "layerMask",
                    ["velocity"] = "velocity",
                },
                Reads = new Dictionary<string, string>(StringComparer.Ordinal)
                {
                    ["isGrounded"] = "{0}.isGrounded", ["groundNormal"] = "{0}.groundNormal", ["groundSpeed"] = "{0}.groundSpeed",
                },
                Sets = new Dictionary<string, string>(StringComparer.Ordinal),
                Calls = new Dictionary<string, string>(StringComparer.Ordinal) { ["SimpleMove"] = "Box2D.SimpleMove({0}, {2})" },
            },
            ["NavMeshLink"] = LinkWords(), ["OffMeshLink"] = LinkWords(), // What they go over (Unity.Links)
            // What agents go around: Unity's own component, which has the match's values
            ["NavMeshObstacle"] = new AgentWords
            {
                Component = "Navigation.Obstacle", Made = "Obstacle",
                Fields = new Dictionary<string, string>(StringComparer.Ordinal)
                {
                    ["enabled"] = "enabled", ["shape"] = "shape", ["center"] = "center", ["carving"] = "carves", ["carveOnlyStationary"] = "onlyStationary",
                    ["carvingMoveThreshold"] = "moveThreshold", ["carvingTimeToStationary"] = "timeToStationary",
                },
                // (Unity's NavMeshObstacleShape is its number in simulated code too)
                Keeps = new Dictionary<string, (string, string)>(StringComparer.Ordinal)
                {
                    ["shape"] = ("({0} == Navigation.ObstacleShape.Box ? 1 : 0)", "(({0}) == 1 ? Navigation.ObstacleShape.Box : Navigation.ObstacleShape.Round)"),
                },
                // (it has one size, whatever its shape, so each of these sets it for the others too)
                Reads = new Dictionary<string, string>(StringComparer.Ordinal)
                {
                    ["size"] = "{0}.size", ["radius"] = "{0}.radius", ["height"] = "{0}.height", ["velocity"] = "{0}.velocity",
                },
                Sets = new Dictionary<string, string>(StringComparer.Ordinal)
                {
                    ["size"] = "Navigation.SetObstacleSize({0}, {2})", ["radius"] = "Navigation.SetObstacleRadius({0}, {2})",
                    ["height"] = "Navigation.SetObstacleHeight({0}, {2})",
                },
                Calls = new Dictionary<string, string>(StringComparer.Ordinal),
            },
            // Godot's (godot/addons/purr/build/purr_lower_agent.gd has the same of GDScript's names)
            ["PurrNavigationAgent3D"] = new AgentWords
            {
                Component = "Navigation.Follower", Made = "Follower",
                Fields = new Dictionary<string, string>(StringComparer.Ordinal)
                {
                    ["PathDesiredDistance"] = "pathDesired", ["TargetDesiredDistance"] = "targetDesired", ["PathMaxDistance"] = "maxDistance",
                    ["PathHeightOffset"] = "heightOffset", ["MaxSpeed"] = "maxSpeed", ["Radius"] = "radius", ["Height"] = "height",
                    ["NeighborDistance"] = "sight.range", ["MaxNeighbors"] = "sight.most", ["TimeHorizonAgents"] = "sight.horizon",
                    ["TimeHorizonObstacles"] = "sight.obstacles",
                    ["AvoidancePriority"] = "priority", ["Use3DAvoidance"] = "volume", ["KeepYVelocity"] = "keepsHeight",
                },
                Reads = new Dictionary<string, string>(StringComparer.Ordinal)
                {
                    ["NavigationLayers"] = "{0}.way.mask", ["TargetPosition"] = "{0}.way.destination", ["Velocity"] = "{0}.velocity",
                    ["AvoidanceEnabled"] = "{0}.avoids", ["AvoidanceLayers"] = "{0}.layers", ["AvoidanceMask"] = "{0}.sight.mask",
                },
                Sets = new Dictionary<string, string>(StringComparer.Ordinal)
                {
                    ["NavigationLayers"] = "Navigation.SetMask({0}.way, {2})", ["TargetPosition"] = "Navigation.SetTarget({0}, {2})",
                    ["Velocity"] = "Navigation.SetVelocity({0}, {2})", ["AvoidanceEnabled"] = "Navigation.SetAvoids({0}, {2})",
                    ["AvoidanceLayers"] = "{0}.layers = {2}", ["AvoidanceMask"] = "{0}.sight.mask = {2}",
                },
                Calls = new Dictionary<string, string>(StringComparer.Ordinal)
                {
                    ["GetNextPathPosition"] = "Navigation.NextPlace({0}, {1})", ["IsNavigationFinished"] = "Navigation.Finished({0}, {1})",
                    ["IsTargetReachable"] = "Navigation.Reachable({0}, {1})", ["GetFinalPosition"] = "Navigation.LastPlace({0}, {1})",
                    ["GetCurrentNavigationPath"] = "Navigation.PathOf({0}, {1})", ["GetCurrentNavigationPathIndex"] = "Navigation.CornerOf({0}, {1})",
                    ["IsTargetReached"] = "{0}.reached", ["DistanceToTarget"] = "Navigation.ToTarget({0}, {1})",
                    ["GetNavigationLayerValue"] = "Navigation.Walks({0}.way, {2})", ["SetNavigationLayerValue"] = "Navigation.SetWalks({0}.way, {2}, {3})",
                    ["SetVelocityForced"] = "Navigation.ForceVelocity({0}, {2})",
                    ["GetAvoidanceLayerValue"] = "Navigation.HasLayer({0}.layers, {2})", ["SetAvoidanceLayerValue"] = "{0}.layers = Navigation.WithLayer({0}.layers, {2}, {3})",
                    ["GetAvoidanceMaskValue"] = "Navigation.HasLayer({0}.sight.mask, {2})", ["SetAvoidanceMaskValue"] = "{0}.sight.mask = Navigation.WithLayer({0}.sight.mask, {2}, {3})",
                },
                Asks = new[] { "IsTargetReached", "DistanceToTarget", "GetNavigationLayerValue", "GetAvoidanceLayerValue", "GetAvoidanceMaskValue" },
                Looks = new[] { "GetNextPathPosition", "IsNavigationFinished", "IsTargetReachable", "GetFinalPosition", "GetCurrentNavigationPath", "GetCurrentNavigationPathIndex" },
            },
        };

        const string Controller2D = "PurrCharacterController2D";

        static bool IsController2D(ITypeSymbol type) => type is INamedTypeSymbol { Name: Controller2D } n && IsPurrApi(n);

        static AgentWords AgentOf(ITypeSymbol type) => !(type is INamedTypeSymbol n) ? null : IsTiles(n) ? TileMaps[n.Name] : Agents.TryGetValue(n.Name, out var words) && (IsPurrApi(n) || IsUnitysOwn(n)) ? words : null;

        static bool IsAgent(ITypeSymbol type) => AgentOf(type) != null;

        // A component of Unity's own that's the match's: what agents go around, and what they go over
        static bool IsUnitysOwn(ITypeSymbol type) => IsNavMeshObstacle(type) || IsLink(type);

        static bool IsNavMeshObstacle(ITypeSymbol type) => type is INamedTypeSymbol { Name: "NavMeshObstacle" } n && NamespaceEquals(n.ContainingNamespace, "UnityEngine.AI");

        // ...and `Navigation.Obstacle`, one that code makes (Navigation.SetObstacle): a value, with the same members
        static bool IsMadeObstacle(ITypeSymbol type) =>
            type is INamedTypeSymbol { Name: "Obstacle", ContainingType: INamedTypeSymbol of } && IsNavigationType(of) && !IsGodotObstacleValue(type);

        static AgentWords AgentWordsOf(ITypeSymbol type) => AgentOf(type) ?? (IsMadeObstacle(type) ? Agents["NavMeshObstacle"] : null);

        // The type a member is an agent's by: the one that declares it, and for an obstacle's or a link's `enabled`, which in Unity
        // is any Behaviour's, or a Tilemap's `cellSize`, any GridLayout's, the one it's reached through. Null where it's no agent's
        static INamedTypeSymbol AgentTypeOf(ExpressionSyntax m, ISymbol symbol, CachedModel model)
        {
            if (!(symbol is IPropertySymbol) || symbol.IsStatic)
                return null;
            if (IsAgent(symbol.ContainingType) || IsMadeObstacle(symbol.ContainingType))
                return symbol.ContainingType;
            return (IsEnabledMember(symbol) || IsGridLayout(symbol.ContainingType)) && ReceiverOf(m) is ExpressionSyntax on && model.GetTypeInfo(on).Type is INamedTypeSymbol of
                && (IsUnitysOwn(of) || IsTiles(of)) ? of : null;
        }

        // ...and a method
        static INamedTypeSymbol AgentTypeOf(InvocationExpressionSyntax call, IMethodSymbol method, CachedModel model) =>
            method.IsStatic ? null : IsAgent(method.ContainingType) ? method.ContainingType
            : IsGridLayout(method.ContainingType) && ReceiverOf(call) is ExpressionSyntax on && model.GetTypeInfo(on).Type is INamedTypeSymbol of && IsTiles(of) ? of : null;

        static bool IsPackageAgent(ITypeSymbol type, ITypeSymbol agent) =>
            type is INamedTypeSymbol n && AgentOf(agent) is AgentWords words && n.Name == words.Made && n.TypeKind == TypeKind.Struct && words.Component == n.ContainingNamespace?.Name + "." + n.Name;

        static bool AgentTakesEntity(string text) => text.Contains("{1}");

        static bool ChangesAgent(IMethodSymbol method) =>
            AgentOf(method.ContainingType) is AgentWords words && words.Calls.ContainsKey(method.Name) && Array.IndexOf(words.Asks, method.Name) < 0;

        // ...and one that tells it something, which plain C# can't
        static bool TellsAgent(IMethodSymbol method) =>
            ChangesAgent(method) && Array.IndexOf(AgentOf(method.ContainingType).Looks, method.Name) < 0 || method.Name == "ActivateCurrentOffMeshLink" && IsAgent(method.ContainingType);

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
                    : name == GodotObstacle ? "For an obstacle that code makes, write `Navigation.SetObstacle(this, new Navigation.Obstacle { Radius = 1f });`."
                    : name == GodotLink ? "For a link that code makes, write `Navigation.SetLinks(this, new List<Navigation.Link> { new Navigation.Link { EndPosition = new Vector3(0, 0, -4) } });`."
                    : name == GodotRegion ? "For ground that code makes, write `Navigation.SetGround(this, Navigation.NavMesh.FromMesh(floor));`."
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
                + $"`[On<{heard}>] void {given}({(symbol.Name == "WaypointReached" ? heard + " at" : symbol.Name is "VelocityComputed" or "LinkReached" ? heard + " e" : "")})`.";
        }

        // The component a member's or a method's agent is: the code's own entity's, which it is handed, or another's through a
        // reference, which `changes` changes; null, said, for any other
        string AgentOn(ExpressionSyntax receiver, SyntaxNode at, ITypeSymbol asked, bool changes)
        {
            if (IsMadeObstacle(asked))
                return Expression(receiver);
            if (code == null)
            {
                RefuseAt(at, "PCS0521", $"{(IsLink(asked) || IsController2D(asked) ? "A" : "An")} {KeptNoun(asked)} can't be used here. Use it inside a method, not in a property, operator or constant.");
                return null;
            }
            if (receiver != null && BoundOf(receiver, code) is Bound bound && IsAgent(bound.Type))
                return Expression(receiver);
            if (BodyHeld(receiver, at, changes, out bool refused) is string held)
                return held;
            if (!refused)
            {
                string type = asked.Name;
                RefuseAt(at, "PCS0533", receiver == null
                    ? $"Use `GetComponent<{type}>()` in a method that runs for its entity."
                    : $"Simulated code can't use `{receiver}` here. Use `GetComponent<{type}>()` for this entity, or a reference for another, like a `{(IsGodotHost ? "[Export] public" : "public")} {type}` field.");
            }
            return null;
        }

        // What a member or a call is in Purr: null, said, where the agent as it was is asked what only the ground as it is now
        // says
        string AgentText(string text, string agent, ExpressionSyntax receiver, SyntaxNode at, params string[] given)
        {
            if (!AgentTakesEntity(text))
                return AgentFilled(text, agent, null, given);
            var held = HeldOf(receiver, code);
            if (held?.Previous == true)
                return RefuseAt(at, "PCS0515", $"`{receiver}` is the {KeptNoun(held.Type)} from the start of the tick, which has no place in the world. Drop `.Previous()` for the current value.");
            return AgentFilled(text, agent, held != null ? EntityOf(held, at) : OwnEntity(at), given);
        }

        static string AgentFilled(string text, string agent, string entity, IEnumerable<string> given) => string.Format(text, new object[] { agent, entity }.Concat(given).ToArray());

        // `agent.speed`, `agent.remainingDistance`: read, or a setting set where it is. Null for what isn't an agent's
        string AgentProperty(ExpressionSyntax m, ISymbol symbol)
        {
            if (!(AgentTypeOf(m, symbol, model) is INamedTypeSymbol type))
                return null;
            string name = symbol.Name, said = type.Name + "." + name;
            var words = AgentWordsOf(type);
            bool written = IsWritten(m);
            if (name == "isActiveAndEnabled") // (Behaviour's, which an obstacle and a link of Unity's have)
                return RefuseAt(m, "PCS0533", $"`{said}` has no simulated version. Ask both: `{ReceiverOf(m)}.enabled && {ReceiverOf(m)}.gameObject.activeInHierarchy`.");
            if (words.Fields.TryGetValue(name, out var field))
            {
                bool keeps = words.Keeps.TryGetValue(name, out var kept);
                if (keeps && written) // (one of its own is AgentAssignment's or AgentStep's)
                    return RefuseAt(m, "PCS0533", $"Set `{m}` in its own statement: `{m} = ...;`");
                return !(AgentOn(ReceiverOf(m), m, type, written) is string on) ? "default" : keeps ? string.Format(kept.Read, on + "." + field) : on + "." + field;
            }
            LinkHelpers(name, written);
            if (!words.Reads.TryGetValue(name, out var read))
                return RefuseAt(m, "PCS0533", $"`{said}` has no simulated version." + AgentInstead(words, name));
            if (written)
                return RefuseAt(m, "PCS0533", words.Sets.ContainsKey(name) ? $"Set `{m}` in its own statement: `{m} = ...;`"
                    : IsNavMeshObstacle(type) ? $"`{said}` can't be set in simulated code. The match works it out from how the object moves, so remove this line." : $"`{said}` is read-only.");
            return AgentOn(ReceiverOf(m), m, type, false) is string agent ? AgentText(LinkCostRead(symbol, read), agent, ReceiverOf(m), m) : "default";
        }

        // `agent.destination = place;`, `agent.areaMask |= 1 << 3;`: set through the package's function. Null for any other
        string AgentAssignment(AssignmentExpressionSyntax a)
        {
            if (!(Strip(a.Left) is MemberAccessExpressionSyntax m) || !(model.GetSymbolInfo(m).Symbol is ISymbol symbol) || !(AgentTypeOf(m, symbol, model) is INamedTypeSymbol type)
                || !(AgentWordsOf(type) is AgentWords words))
                return null;
            bool keeps = words.Keeps.TryGetValue(symbol.Name, out var kept);
            string field = keeps ? "{0}." + words.Fields[symbol.Name] : null;
            if (!words.Sets.TryGetValue(symbol.Name, out var set) && !keeps)
                return null;
            if (!IsStatementOfItsOwn(a))
                return RefuseAt(a, "PCS0533", $"Set `{m}` in its own statement: `{m} = ...;`");
            string worked = CompoundOperator(a) ?? (a.Kind() is SyntaxKind.OrAssignmentExpression or SyntaxKind.AndAssignmentExpression or SyntaxKind.ExclusiveOrAssignmentExpression
                ? a.OperatorToken.Text.TrimEnd('=') : null);
            if (worked == null && !a.IsKind(SyntaxKind.SimpleAssignmentExpression))
                return RefuseAt(a, "PCS0533", $"Set all of `{m}` at once: `{m} = ...;`");
            string agent = AgentOn(m.Expression, m, type, true);
            if (agent == null)
                return "default";
            if (symbol.Name == "Velocity" && IsGodotHost)
                SaysHowItGoes("wants", a, m.Expression);
            bool layers = IsGodotLayers(symbol);
            LinkHelpers(symbol.Name, true);
            string value = worked == null ? layers ? GodotLayerInt(a.Right) : IsLinkEnd(symbol) ? LinkEnd(a.Right) : Expression(a.Right)
                : AgentText(keeps ? string.Format(kept.Read, field) : words.Reads[symbol.Name], agent, m.Expression, m) + " " + worked + " " + (layers ? "(" + GodotLayerInt(a.Right) + ")" : Operand(a.Right));
            if (keeps)
                return string.Format(field, agent) + " = " + (worked == null ? AgentKept(words, symbol, a.Right, value) : string.Format(kept.Kept, value));
            return AgentText(set, agent, m.Expression, m, value);
        }

        // `agent.avoidancePriority++;`. Null for any other step
        string AgentStep(ExpressionSyntax step)
        {
            var operand = step is PostfixUnaryExpressionSyntax post && (post.IsKind(SyntaxKind.PostIncrementExpression) || post.IsKind(SyntaxKind.PostDecrementExpression)) ? post.Operand
                : step is PrefixUnaryExpressionSyntax pre && (pre.IsKind(SyntaxKind.PreIncrementExpression) || pre.IsKind(SyntaxKind.PreDecrementExpression)) ? pre.Operand : null;
            if (operand == null || !(step.Parent is ExpressionStatementSyntax) || !(Strip(operand) is MemberAccessExpressionSyntax m) || !(model.GetSymbolInfo(m).Symbol is ISymbol symbol)
                || !(AgentTypeOf(m, symbol, model) is INamedTypeSymbol type))
                return null;
            var words = AgentWordsOf(type);
            bool keeps = words.Keeps.TryGetValue(symbol.Name, out var kept);
            if (!words.Sets.TryGetValue(symbol.Name, out var set) && !keeps)
                return null;
            if (!(AgentOn(m.Expression, m, type, true) is string agent))
                return "default";
            LinkHelpers(symbol.Name, true);
            string by = step.IsKind(SyntaxKind.PostIncrementExpression) || step.IsKind(SyntaxKind.PreIncrementExpression) ? " + 1" : " - 1";
            if (!keeps)
                return AgentText(set, agent, m.Expression, m, AgentText(words.Reads[symbol.Name], agent, m.Expression, m) + by);
            string field = agent + "." + words.Fields[symbol.Name];
            return field + " = " + string.Format(kept.Kept, string.Format(kept.Read, field) + by);
        }

        // What a setting that Keeps is made of `text`, `value` in Purr: as short as what is known of it allows. A priority known to
        // be past either end is said
        string AgentKept(AgentWords words, ISymbol member, ExpressionSyntax value, string text)
        {
            if (member.Name == "activated")
                return Unless(value, text);
            var known = AgentValues(value).Select(v => (At: v, Is: model.GetConstantValue(v))).ToList();
            bool all = known.All(k => k.Is.HasValue && k.Is.Value is int);
            if (member.Name == "avoidancePriority")
            {
                foreach (var one in known)
                    if (one.Is.HasValue && one.Is.Value is int number && (number < 0 || number > 99))
                        return RefuseAt(one.At, "PCS0533", $"An agent's `avoidancePriority` can't be {number}. Use a number from 0, who matters most, to 99.");
                if (all)
                    return text;
            }
            else if (member.Name == "shape")
            {
                if (all && known.Count == 1)
                    return ObstacleShapeOf((int)known[0].Is.Value);
            }
            else if (all && known.Count == 1 && (int)known[0].Is.Value is >= 0 and <= 4 and int of)
                return "Navigation.Avoidance." + new[] { "None", "Low", "Medium", "Good", "High" }[of];
            return string.Format(words.Keeps[member.Name].Kept, text);
        }

        // Unity's Capsule, 0, stands upright as the package's Round does
        static string ObstacleShapeOf(int unitys) => "Navigation.ObstacleShape." + (unitys == 1 ? "Box" : "Round");

        // What a value can come to: each side of a `?:` and each arm of a `switch`
        static IEnumerable<ExpressionSyntax> AgentValues(ExpressionSyntax value) => Strip(value) switch
        {
            ConditionalExpressionSyntax either => AgentValues(either.WhenTrue).Concat(AgentValues(either.WhenFalse)),
            SwitchExpressionSyntax arms => arms.Arms.SelectMany(arm => AgentValues(arm.Expression)),
            ExpressionSyntax one => new[] { one },
        };

        // Unity's ObstacleAvoidanceType, Unity's number for each in simulated code
        static bool IsObstacleAvoidanceType(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.Name == "ObstacleAvoidanceType" && n.TypeKind == TypeKind.Enum && NamespaceEquals(n.ContainingNamespace, "UnityEngine.AI");

        // ...and its NavMeshObstacleShape
        static bool IsNavMeshObstacleShape(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.Name == "NavMeshObstacleShape" && n.TypeKind == TypeKind.Enum && NamespaceEquals(n.ContainingNamespace, "UnityEngine.AI");

        static string AgentInstead(AgentWords words, string member) => words.Not != null && words.Not.TryGetValue(member, out var instead) ? " " + instead : "";

        // `agent.SetDestination(place)`. Null for what isn't an agent's
        string AgentCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!(AgentTypeOf(call, method, model) is INamedTypeSymbol type))
                return null;
            var words = AgentOf(type);
            if (!words.Calls.TryGetValue(method.Name, out var text))
                return words.Not != null && method.MethodKind == MethodKind.Ordinary ? RefuseAt(call, "PCS0533", $"`{type.Name}.{method.Name}` has no simulated version." + AgentInstead(words, method.Name)) : null;
            text = TileCallText(call, method, text);
            var receiver = ReceiverOf(call);
            var given = method.Parameters.Select((_, i) => Expression(ArgumentFor(call, method, i))).ToArray();
            if (method.Name == "ActivateCurrentOffMeshLink")
                given[0] = Unless(ArgumentFor(call, method, 0), given[0]);
            bool changes = ChangesAgent(method);
            godotAvoidsSet |= method.Name == "SetAvoidanceMaskValue";
            godotLayersSet |= method.Name == "SetNavigationLayerValue";
            if (method.Name == "SetVelocityForced")
                SaysHowItGoes("goes", call, receiver);
            // Another's told where it isn't a statement of its own (`if (dog.SetDestination(home)) ...`): by its entity, in place
            if (changes && code != null && receiver != null && BoundOf(receiver, code) == null && HeldOf(receiver, code) is Held held && held.Kind == Hold.Reference
                && !held.Previous && EditingOf(held) == null && editing.Count == 0 && !method.ReturnsVoid)
            {
                if (ParallelEditRefused(call, words.Component))
                    return "default";
                return AgentToldHelper(method, words, text, call) + "(" + string.Join(", ", new[] { TheWorld(call), EntityOf(held, call) }.Concat(given)) + ")";
            }
            return AgentOn(receiver, call, type, changes) is string agent ? AgentText(text, agent, receiver, call, given) : "default";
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
                $"        said = {AgentFilled(text, "agent", "entity", method.Parameters.Select(p => p.Name))};\n" +
                "    }\n" +
                "    return said;\n" +
                "}\n", said: method.ContainingType.Name + "." + method.Name);
        }

        // ---- How a node of Godot's is to go: Events.VelocityComputed ----

        const string VelocityComputed = "Navigation.VelocityComputed"; // The struct of the package's that what hears it is handed

        // `[On<Events.VelocityComputed>] void Safe(Events.VelocityComputed e)` hears no event: it is a tick of its own, run for each
        // agent whose code said how its node wants to go, once the agents have gone around each other and before the physics.
        // So it may do what a [Simulate] method may
        static bool HearsVelocity(IMethodSymbol method) =>
            method != null && Has(method, "On") && !Has(method, "Local") && TouchHeard(OnEventType(method) ?? method.Parameters.FirstOrDefault(p => IsEvent(p.Type))?.Type) == VelocityComputed;

        // Run by the simulation as a [Simulate] method is: for its entities on threads
        static bool RunsAsTick(IMethodSymbol method) => method != null && (Has(method, "Simulate") || HearsVelocity(method));

        INamedTypeSymbol GodotAgent => compilation.GetTypeByMetadataName("PurrNet.Cheetah.PurrNavigationAgent3D");

        // The agent of its own node, which it is handed whatever its code asks of it
        void VelocityFacts(Facts f)
        {
            if (!HearsVelocity(f.Method) || !(GodotAgent is INamedTypeSymbol agent))
                return;
            var bound = f.Bind(agent, true, f.Syntax, f.Method);
            bound.Use = Max(bound.Use, Access.Read);
        }

        // The lines its body starts with, and its event no parameter of it. False, said, for one that can't be heard so
        bool VelocityHanded(MethodDeclarationSyntax syntax, IMethodSymbol method, List<IParameterSymbol> parameters)
        {
            if (EventMismatched(method, OnEventType(method), parameters, out var handled))
                return false;
            if (Has(method, "Verified") || handled != null && Has(handled, "Verified"))
            {
                Report(syntax.Identifier, "PCS0519", $"`{method.Name}` runs in the tick itself, so there is nothing confirmed to wait for. Remove [Verified].");
                return false;
            }
            string agent = code.Find(GodotAgent).Name;
            touchPrelude = new List<string> { $"if (!Navigation.Computed({agent})) return;" };
            if (handled != null && Reads(syntax, handled))
                touchPrelude.Add($"{VelocityComputed} {handled.Name} = {VelocityComputed} {{ safeVelocity = {agent}.safe }};");
            if (handled != null)
                parameters.Remove(handled);
            SaysHowItGoes("hears", syntax, null, method);
            return true;
        }

        // Where it runs in the tick (Identity.Late, TickOrder)
        void VelocityOrder()
        {
            Line(0, "[Tick]");
            if (PhysicsStageTargets() is string physics)
                Line(0, "[Before(" + physics + ")]");
            Line(0, "[After(Navigation.AvoidanceStages.Solve)]");
        }

        // What code says of how its own agent's node goes, or the method that hears it, for the build, which knows which nodes
        // have an agent and which classes (purr_build_navigation.gd, _unheard): null for another entity's agent
        sealed class VelocitySaid
        {
            public string Does; public SyntaxNode At; public string Name; public List<string> Classes; public bool Sure;
        }

        readonly List<VelocitySaid> velocitiesSaid = new List<VelocitySaid>();

        void SaysHowItGoes(string does, SyntaxNode at, ExpressionSyntax receiver, IMethodSymbol heardBy = null)
        {
            if (code == null || receiver != null && BoundOf(receiver, code) == null || velocitiesSaid.Any(v => v.At.Span == at.Span && v.At.SyntaxTree == at.SyntaxTree))
                return;
            var taken = code.Method.Parameters.Where(p => IsIdentity(p.Type)).ToList();
            velocitiesSaid.Add(new VelocitySaid
            {
                Does = does, At = at, Name = heardBy?.Name ?? "",
                Classes = (code.Identity != null ? new[] { code.Identity } : taken.Select(p => (INamedTypeSymbol)p.Type)).Select(Qualified).Distinct().ToList(),
                // (a static method may take more of a node than a class and an agent, or be a helper that any calls)
                Sure = code.Identity != null || code.Entry && !Filters(code.Method).Any() && code.Method.Parameters.All(p => IsIdentity(p.Type) || IsOwnParameter(p)),
            });
        }

        string VelocitiesFacts(Func<string, string> path) => velocitiesSaid.Count == 0 ? "" : ",\n  \"agent_velocities\": [" + string.Join(",", velocitiesSaid.Select(v =>
        {
            var at = (v.At is MethodDeclarationSyntax method ? method.Identifier.GetLocation() : v.At.GetLocation()).GetLineSpan();
            return "\n    { \"does\": " + Json(v.Does) + ", \"classes\": [" + string.Join(", ", v.Classes.Select(Json)) + "], \"name\": " + Json(v.Name) + ", \"sure\": " + (v.Sure ? "true" : "false")
                + ", \"file\": " + Json(path(at.Path)) + ", \"line\": " + (at.StartLinePosition.Line + 1).ToString(CultureInfo.InvariantCulture)
                + ", \"col\": " + (at.StartLinePosition.Character + 1).ToString(CultureInfo.InvariantCulture) + " }";
        })) + "\n  ]";

        // ---- One just made ----

        // A setting of the agent of an object this tick makes, as a field of the agent it is made with (Unity.Physics.Made).
        // Null for a member that isn't taken there: it's asked or told where it is written, as any other's agent is (made.h
        // in purrc), so one that's sent has its path on the next line
        SetLater AgentSetOfMade(INamedTypeSymbol type, ISymbol member, ExpressionSyntax value, StatementSyntax at)
        {
            var words = AgentOf(type);
            bool keeps = words.Keeps.ContainsKey(member.Name);
            // (a field of a struct in it, `way.repaths`, is set where it's written)
            return words.Fields.TryGetValue(member.Name, out var field) && field.IndexOf('.') < 0
                ? new SetLater { Component = type, Symbol = member, Field = field, Value = value, At = at, As = text => keeps ? AgentKept(words, member, value, text) : text } : null;
        }

        // ---- Facts ----

        // What a method's facts take of an agent's call: the agent it asks or changes, and the entity it's on (Identity.Facts, Call)
        void AgentCallFacts(Facts f, InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!(AgentTypeOf(call, method, f.Model) is INamedTypeSymbol type) || !AgentOf(type).Calls.TryGetValue(method.Name, out var text))
                return;
            AsksFor(type);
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
            if (!(AgentTypeOf(node, symbol, f.Model) is INamedTypeSymbol type) || !IsAgent(type))
                return false;
            AsksFor(type);
            bool written = IsWritten(node);
            godotAvoidsSet |= written && symbol.Name is "AvoidanceEnabled" or "Use3DAvoidance" or "AvoidanceMask"; // (whom it goes around)
            godotLayersSet |= written && symbol.Name == "NavigationLayers"; // (...and where it walks)
            var words = AgentOf(type);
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
        bool asksForObstacles; // ...or what they go around
        bool asksForLinks; // ...or over

        void AsksFor(ITypeSymbol type)
        {
            if (IsTiles(type))
                asksForTiles = true;
            else if (IsNavMeshObstacle(type))
                asksForObstacles = true;
            else if (IsLink(type))
                asksForLinks = true;
            else if (!IsController2D(type))
                asksForAgents = true;
        }
    }
}
