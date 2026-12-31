// Deterministic navigation's lowering, to packages/navigation: a NavMesh code makes (`Navigation.NavMesh`,
// `Navigation.PathStatus`), and those baked in the engine's editor (`Navigation.FindPath`, `Navigation.For("Large").Nearest`),
// which are calls of the package's functions: what those need of the match, purrc hands them from each caller. Each call that
// asks a baked one is a fact for the bake (`"navigation"`), which has the match's NavMeshes in the build only where one does,
// and says a call no NavMesh of the match answers.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {

        static bool IsNavigationType(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.Name == "Navigation" && IsPurrApi(n);

        static bool IsNavigationNavMesh(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.Name == "NavMesh" && n.ContainingType != null && IsNavigationType(n.ContainingType);

        static bool IsUnityNavMesh(INamedTypeSymbol type) => type?.Name == "NavMesh" && NamespaceEquals(type.ContainingNamespace, "UnityEngine.AI");

        static bool IsNavigationPathStatus(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.Name == "PathStatus" && n.ContainingType != null && IsNavigationType(n.ContainingType);

        static bool IsNavigationAgentType(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.Name == "AgentType" && n.ContainingType != null && IsNavigationType(n.ContainingType);

        // Whether a method asks the NavMeshes baked in the editor: Navigation's own, or an agent type's
        static bool AsksBakedNavMesh(IMethodSymbol method) =>
            method != null && method.Name != "For" && !IsPutOnObject(method) && (IsNavigationType(method.ContainingType) || IsNavigationAgentType(method.ContainingType));

        static bool ChangesNavigationNavMesh(IMethodSymbol method) =>
            method != null && !method.IsStatic && IsNavigationNavMesh(method.ContainingType)
            && method.Name == "Build";

        bool NavigationArgumentChanged(ArgumentSyntax arg)
        {
            if (arg.Parent?.Parent is not InvocationExpressionSyntax call)
                return false;
            var m = ModelOf(call).GetSymbolInfo(call).Symbol as IMethodSymbol;
            return m != null && (IsNavigationNavMesh(m.ContainingType) || AsksBakedNavMesh(m)) && m.Name == "FindPath"
                && NavigationArguments(call, m)[m.Parameters.Length - 1] == arg;
        }

        // A call's arguments in the order of its method's parameters, as one named (`mask: Road`) may stand anywhere
        static ArgumentSyntax[] NavigationArguments(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var given = new ArgumentSyntax[method.Parameters.Length];
            var args = call.ArgumentList.Arguments;
            for (int i = 0; i < args.Count; i++)
            {
                int at = args[i].NameColon == null ? i : method.Parameters.FirstOrDefault(p => p.Name == args[i].NameColon.Name.Identifier.ValueText)?.Ordinal ?? -1;
                if (at >= 0 && at < given.Length)
                    given[at] = args[i];
            }
            return given;
        }

        // `from, to, mask, corners` of a FindPath, a Nearest or a Raycast, as Purr's functions take them: -1, every area,
        // where the mask isn't given. A path's corners made in the call (`new List<Vector3>()`) are ones nothing reads, so
        // what is asked is the status alone. Null where C# has an error of its own.
        string NavigationHanded(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var args = NavigationArguments(call, method);
            if (args.Any(a => a == null))
                return null;
            int points = method.Name == "Nearest" ? 1 : 2;
            var handed = args.Take(points).Select(a => Expression(a.Expression)).ToList();
            handed.Add(args.Length > points + 1 ? Expression(args[points].Expression) : "-1");
            var filled = args[args.Length - 1];
            if (method.Name != "FindPath")
            {
                string found = Argument(filled);
                handed.Add(filled.NameColon == null ? found : found.Substring(found.IndexOf(": ", StringComparison.Ordinal) + 2)); // in its place now
            }
            else if (!(Strip(filled.Expression) is BaseObjectCreationExpressionSyntax))
                handed.Add(Expression(filled.Expression));
            return string.Join(", ", handed);
        }

        string NavigationTypeName(INamedTypeSymbol named)
        {
            if (IsNavigationNavMesh(named))
            {
                return "Navigation.NavMesh";
            }
            if (IsNavigationPathStatus(named))
            {
                return "Navigation.PathStatus";
            }
            if (IsNavigationAgentType(named))
            {
                return "Navigation.AgentType";
            }
            if (IsGodotObstacleValue(named)) // (Godot.Obstacles)
            {
                godotGroundNamed.Add(GodotObstacle);
                return "Godot.Obstacle";
            }
            if (IsGodotLinkValue(named))
            {
                godotGroundNamed.Add(GodotLink);
                return "Navigation.LinkInfo";
            }
            if (IsMadeObstacle(named)) // (Unity.Agents)
            {
                return "Navigation.Obstacle";
            }
            if (IsMadeLink(named)) // (Unity.Links)
            {
                return UnityLink();
            }
            if (IsLinkData(named))
            {
                return "Navigation.LinkCrossing";
            }
            if (IsObstacleAvoidanceType(named) || IsNavMeshObstacleShape(named) || IsOffMeshLinkType(named))
            {
                return "int";
            }
            return null;
        }

        string NavigationCreation(BaseObjectCreationExpressionSyntax creation, INamedTypeSymbol type)
        {
            if (IsNavigationNavMesh(type))
            {
                var inits = creation.Initializer?.Expressions ?? default;
                if (inits.Count == 0)
                    return "Navigation.NavMesh { }";
                var fields = new System.Collections.Generic.List<string>();
                foreach (var init in inits)
                {
                    if (init is AssignmentExpressionSyntax a && a.Left is IdentifierNameSyntax id)
                    {
                        string mapped = id.Identifier.ValueText switch
                        {
                            "Vertices" or "vertices" => "vertices",
                            "Indices" or "indices" => "indices",
                            "Areas" or "areas" => "areas",
                            "Costs" or "costs" => "costs",
                            "Built" or "built" => "built",
                            _ => id.Identifier.ValueText,
                        };
                        fields.Add(mapped + " = " + Expression(a.Right));
                    }
                    else
                    {
                        Report(init, "PCS0142", "Set fields by name here: `field = value`.");
                    }
                }
                return fields.Count == 0 ? "Navigation.NavMesh { }" : "Navigation.NavMesh { " + string.Join(", ", fields) + " }";
            }
            return IsMadeObstacle(type) ? ObstacleCreation(creation) : IsMadeLink(type) ? LinkCreation(creation) : GodotObstacleMade(creation, type);
        }

        // `new Navigation.Obstacle { size = door, carving = true }`: what it isn't given is as Unity's NavMeshObstacle has it, and
        // as the package's. One size for every shape, so where it's given, the package's function says it in each
        string ObstacleCreation(BaseObjectCreationExpressionSyntax creation)
        {
            var words = Agents["NavMeshObstacle"];
            var fields = new List<string>();
            var sizes = new List<(string Name, string Value)>();
            foreach (var init in creation.Initializer?.Expressions ?? default)
            {
                if (!(init is AssignmentExpressionSyntax { Left: IdentifierNameSyntax id } set) || !(model.GetSymbolInfo(id).Symbol is ISymbol member))
                {
                    Report(init, "PCS0142", "Set fields by name here: `field = value`.");
                    continue;
                }
                string value = Expression(set.Right);
                if (words.Fields.TryGetValue(member.Name, out var field))
                    fields.Add(field + " = " + (words.Keeps.ContainsKey(member.Name) ? AgentKept(words, member, set.Right, value) : value));
                else
                    sizes.Add((member.Name, value));
            }
            string made = fields.Count == 0 ? "Navigation.Obstacle { }" : "Navigation.Obstacle { " + string.Join(", ", fields) + " }";
            foreach (var (name, value) in sizes)
                made = UnityObstacleSized(name) + "(" + made + ", " + value + ")";
            return made;
        }

        string UnityObstacleSized(string member)
        {
            string set = char.ToUpperInvariant(member[0]) + member.Substring(1), name = "UnityObstacle" + set;
            return Use(name,
                $"// An obstacle given its {member}: it has one size, whatever its shape\n" +
                $"Navigation.Obstacle {name}(Navigation.Obstacle given, {(member == "size" ? "float3" : "float")} {member})\n" +
                "{\n" +
                "    mut var made = given;\n" +
                $"    Navigation.SetObstacle{set}(made, {member});\n" +
                "    return made;\n" +
                "}\n");
        }

        string NavigationMember(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            if (IsNavigationPathStatus(symbol.ContainingType))
            {
                return "Navigation.PathStatus." + symbol.Name;
            }
            if (IsMadeObstacle(symbol.ContainingType))
            {
                return AgentProperty(m, symbol);
            }
            if (IsMadeLink(symbol.ContainingType))
            {
                return Expression(m.Expression) + "." + symbol.Name;
            }
            if (IsLinkData(symbol.ContainingType))
            {
                return LinkDataMember(m, symbol);
            }
            // A quality, a shape and a kind of link of Unity's (Unity.Agents), and `NavMesh.AllAreas`, are Unity's numbers for them
            bool unitys = IsUnityNavMesh(symbol.ContainingType);
            if (symbol is IFieldSymbol { HasConstantValue: true } number && (unitys || IsObstacleAvoidanceType(number.ContainingType) || IsNavMeshObstacleShape(number.ContainingType) || IsOffMeshLinkType(number.ContainingType)))
            {
                return Convert.ToInt32(number.ConstantValue, CultureInfo.InvariantCulture).ToString(CultureInfo.InvariantCulture);
            }
            if (unitys && symbol is IPropertySymbol)
            {
                return RefuseAt(m, "PCS0510", NavigationWords(symbol.ContainingType, $"`NavMesh.{symbol.Name}`", symbol.Name));
            }
            if (IsNavigationNavMesh(symbol.ContainingType))
            {
                string field = symbol.Name switch
                {
                    "Vertices" or "vertices" => "vertices",
                    "Indices" or "indices" => "indices",
                    "Areas" or "areas" => "areas",
                    "Costs" or "costs" => "costs",
                    "Built" or "built" => "built",
                    _ => null,
                };
                if (field != null)
                    return Expression(m.Expression) + "." + field;
            }
            return (IsGodotObstacleValue(symbol.ContainingType) || IsGodotLinkValue(symbol.ContainingType)) && GodotGroundSettings(symbol.ContainingType).TryGetValue(symbol.Name, out string its)
                ? Expression(m.Expression) + "." + its : null;
        }

        string NavigationCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var owner = method.ContainingType;
            if (IsNavigationType(owner) && method.Name == "For")
            {
                // Kept, to be asked later: the name is said here
                AsksNavigation(call, NavigationAgentNamed(call, out string kept), "Navigation.For");
                return "Navigation.AgentType { name = " + kept + " }";
            }
            if (GodotObstacleGiven(call, method) is string given)
                return given;
            if (IsPutOnObject(method))
            {
                var on = ArgumentFor(call, method, 0);
                string entity = code != null && SelfEntity(on, code) ? OwnEntity(call) : OrNone(on, EntityText(on));
                if (method.Name == "RemoveObstacle")
                    return entity + ".Remove(Navigation.Obstacle)";
                if (method.Name == "SetObstacle")
                    return "Navigation.SetObstacle(" + entity + ", " + Expression(ArgumentFor(call, method, 1)) + ")";
                if (method.Name == "SetLinks")
                    return UnitySetLinks() + "(" + entity + ", " + Expression(ArgumentFor(call, method, 1)) + ")";
                groundBy.Add(NavigationAsker(call));
                // (of who walks it)
                string walkers = string.Concat(NavigationArguments(call, method).Skip(2).Select((of, i) => of == null ? "" : (i == 0 ? ", radius: " : ", step: ") + Expression(of.Expression)));
                return "Navigation.SetGround(" + entity + ", " + Expression(ArgumentFor(call, method, 1)) + walkers + ")";
            }
            if (AsksBakedNavMesh(method))
                return BakedNavigationCall(call, method);
            if (NavMeshNameAsked(call, method) is string area) // (Unity.Links)
                return area;
            if (!IsNavigationNavMesh(owner) || call.Expression is not MemberAccessExpressionSyntax onNav)
                return null;
            var args = call.ArgumentList.Arguments;
            if (method.IsStatic && method.Name == "FromMesh" && args.Count == 1)
                return "Navigation.FromMesh(" + Expression(args[0].Expression) + ")";
            string receiver = Expression(onNav.Expression);
            switch (method.Name)
            {
                case "TriangleCount":
                    return receiver + ".TriangleCount()";
                case "Build":
                    return receiver + ".Build()";
                case "Nearest":
                case "FindPath":
                case "Raycast":
                    return NavigationHanded(call, method) is string handed ? receiver + "." + method.Name + "(" + handed + ")" : null;
            }
            return null;
        }

        // ---- The ground code gives an object, the obstacle and the links ----

        readonly List<INamedTypeSymbol> groundBy = new List<INamedTypeSymbol>(); // Whose code gives an object ground (NavigationAsker), so a call that asks the baked NavMeshes may walk that alone

        static bool IsPutOnObject(IMethodSymbol method) => method.Name is "SetGround" or "SetObstacle" or "RemoveObstacle" or "SetLinks" && IsNavigationType(method.ContainingType);

        // `Navigation.SetGround(this, mesh)`: the entity the method runs for (Identity.Facts, Call)
        void NavigationCallFacts(Facts f, InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!IsPutOnObject(method))
                return;
            asksForObstacles |= method.Name == "SetObstacle" && !IsGodotHost; // (a hole is cut for who walks the NavMesh, so the bake says how large that is)
            asksForLinks |= method.Name == "SetLinks" && !IsGodotHost; // (...and how wide they are and how high they step)
            if (ArgumentFor(call, method, 0) is ExpressionSyntax on && SelfEntity(on, f))
                f.Entity = true;
        }

        // ---- The NavMeshes baked in the editor ----

        sealed class NavigationAsk
        {
            public string Agent; // The agent type it names, "" for the project's first, null for one only the running game knows
            public string Said;
            public INamedTypeSymbol By; // The simulated class that asks, of an object of the match's; null for what runs without one
            public SyntaxNode At;
        }

        readonly HashSet<INamedTypeSymbol> madeInCode = new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default); // `Spawn(new Guard())`: those the match may have with no scene that has one

        // Whose object asks. A static method's callers may be any, and another class's code is whoever's has it
        INamedTypeSymbol NavigationAsker(SyntaxNode at)
        {
            for (var inside = ModelOf(at).GetEnclosingSymbol(at.SpanStart); inside != null; inside = inside.ContainingSymbol)
            {
                if (inside is INamedTypeSymbol type)
                    return IsIdentity(type) ? type : null;
                if (inside.IsStatic && !(inside is IMethodSymbol { MethodKind: MethodKind.LocalFunction or MethodKind.AnonymousFunction }))
                    return null;
            }
            return null;
        }

        readonly List<NavigationAsk> navigationAsks = new List<NavigationAsk>();

        // `Navigation.FindPath(from, to, corners)`: `Navigation.BakedPath("", from, to, -1, corners)`
        string BakedNavigationCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            string agent = "\"\"", name = "", said = "Navigation.";
            if (IsNavigationAgentType(method.ContainingType))
            {
                var on = call.Expression is MemberAccessExpressionSyntax m ? Strip(m.Expression) : null;
                if (on == null)
                    return null;
                if (on is InvocationExpressionSyntax made && ModelOf(made).GetSymbolInfo(made).Symbol is IMethodSymbol by && by.Name == "For" && IsNavigationType(by.ContainingType))
                {
                    name = NavigationAgentNamed(made, out agent);
                }
                else
                {
                    agent = Expression(on) + ".name";
                    name = null;
                }
                said = name != null ? "Navigation.For(" + SymbolDisplay.FormatLiteral(name, true) + ")." : Brief(on) + ".";
            }
            AsksNavigation(call, name, said + method.Name);
            string purr = method.Name == "Nearest" ? "BakedNearest" : method.Name == "Raycast" ? "BakedRaycast" : "BakedPath";
            return NavigationHanded(call, method) is string handed ? "Navigation." + purr + "(" + agent + ", " + handed + ")" : null;
        }

        // The agent type a `Navigation.For(...)` names, null for one only the running game knows, and what it is in Purr
        string NavigationAgentNamed(InvocationExpressionSyntax made, out string purr)
        {
            var type = made.ArgumentList.Arguments[0].Expression;
            purr = Expression(type);
            return ModelOf(type).GetConstantValue(type) is { HasValue: true, Value: string value } ? value : null;
        }

        void AsksNavigation(SyntaxNode at, string agent, string said)
        {
            if (!navigationAsks.Any(a => a.At.Span == at.Span && a.At.SyntaxTree == at.SyntaxTree)) // A method lowered twice asks once
                navigationAsks.Add(new NavigationAsk { Agent = agent, Said = said, By = NavigationAsker(at), At = at });
        }

        // The facts file's asks, as the bake reads them. `class`: the one a scene of the match has to have for its code to run
        // (PurrBuildNavigation.gd's `on`), null for code that runs whatever the scenes have
        string NavigationFacts(Func<string, string> path)
        {
            var json = new StringBuilder();
            if (asksForAgents)
                json.Append(",\n  \"navigation_agents\": true"); // The match's agents walk them (Unity.Agents)
            if (asksForObstacles)
                json.Append(",\n  \"navigation_obstacles\": true"); // ...and the code turns what they go around
            if (asksForLinks)
                json.Append(",\n  \"navigation_links\": true"); // ...or over
            if (asksForTiles)
                json.Append(",\n  \"tilemaps\": true"); // The match has the scenes' tilemaps (Unity.Tilemaps)
            json.Append(VelocitiesFacts(path));
            json.Append(GodotGroundFacts()); // ...and the obstacles, regions and links code has (Godot.Obstacles)
            json.Append(GodotTileFacts(path)); // ...and that it has layers of tiles, with what it asks of one (Godot.Tiles)
            if (groundBy.Count > 0)
                json.Append(",\n  \"navigation_ground\": [").Append(string.Join(", ", groundBy.Select(BakedFor).Distinct().OrderBy(by => by, StringComparer.Ordinal).Select(by => by == "" ? "null" : Json(by)))).Append("]"); // ...or the ground the code makes, so one that isn't baked is no fault
            if (navigationAsks.Count == 0)
                return json.ToString();
            json.Append(",\n  \"navigation\": [");
            for (int i = 0; i < navigationAsks.Count; i++)
            {
                var ask = navigationAsks[i];
                var span = ask.At.GetLocation().GetLineSpan();
                string by = BakedFor(ask.By);
                json.Append(i == 0 ? "\n" : ",\n").Append("    { \"agent\": ").Append(ask.Agent == null ? "null" : Json(ask.Agent)).Append(", \"said\": ").Append(Json(ask.Said))
                    .Append(", \"file\": ").Append(Json(path(span.Path))).Append(", \"line\": ").Append((span.StartLinePosition.Line + 1).ToString(CultureInfo.InvariantCulture))
                    .Append(", \"class\": ").Append(by == "" ? "null" : Json(by)).Append(" }");
            }
            return json.Append("\n  ]").ToString();
        }

        // The class a scene of the match has to have for this one's code to run, "" where it runs whatever the scenes have
        string BakedFor(INamedTypeSymbol asker) => asker == null || madeInCode.Any(made => IsUnder(made, asker)) ? "" : Qualified(asker);
    }
}
