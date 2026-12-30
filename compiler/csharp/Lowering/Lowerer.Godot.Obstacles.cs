// A NavigationObstacle3D and a NavigationRegion3D that a Godot .NET game's simulated C# reads and sets: `Wall.AffectNavigationMesh
// = shut;`, `Wall` a [Export] field that holds one, or `GetNode<NavigationObstacle3D>("Wall")` (Lowerer.Godot.Shapes.cs finds each
// by its path); and the obstacle that code gives a node, a `Navigation.Obstacle` (`Navigation.SetObstacle`). GDScript's do the
// same (godot/addons/purr/build/purr_lower_obstacle.gd): each node is an entity of the match, under what its node is under, with
// a Godot.NavigationObstacle or a Godot.NavigationRegion (packages/godot/obstacles.purr).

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
        const string GodotObstacle = "NavigationObstacle3D", GodotRegion = "NavigationRegion3D";

        static bool IsGodotGround(ITypeSymbol type) => type?.Name is GodotObstacle or GodotRegion && IsGodot(type);

        // The value `Navigation.SetObstacle` takes. (Unity's has a `radius`)
        static bool IsGodotObstacleValue(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.Name == "Obstacle" && n.ContainingType != null && IsNavigationType(n.ContainingType) && !n.GetMembers("Radius").IsEmpty;

        // An obstacle's members, a node's and a value's: the package's fields
        static readonly Dictionary<string, string> GodotObstacleSettings = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["Radius"] = "radius", ["Height"] = "height", ["Vertices"] = "vertices", ["Velocity"] = "velocity", ["AvoidanceEnabled"] = "avoidance_enabled",
            ["AvoidanceLayers"] = "avoidance_layers", ["Use3DAvoidance"] = "use_3d_avoidance", ["AffectNavigationMesh"] = "affect_navigation_mesh",
            ["CarveNavigationMesh"] = "carve_navigation_mesh",
        };

        // ...and a region's
        static readonly Dictionary<string, string> GodotRegionSettings = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["Enabled"] = "enabled", ["NavigationLayers"] = "navigation_layers",
        };

        // What a layer's number is asked and set by
        static readonly Dictionary<string, string> GodotGroundLayers = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["GetAvoidanceLayerValue"] = "OnAvoidanceLayer", ["SetAvoidanceLayerValue"] = "SetAvoidanceLayer",
            ["GetNavigationLayerValue"] = "OnNavigationLayer", ["SetNavigationLayerValue"] = "SetNavigationLayer",
        };

        // What's changed of an obstacle that leaves the ground it was baked into as it was
        static readonly HashSet<string> GodotLeaves = new HashSet<string>(StringComparer.Ordinal)
        {
            "AffectNavigationMesh", "Radius", "Height", "Vertices", "Position", "GlobalPosition", "Rotation", "GlobalRotation", "RotationDegrees",
            "GlobalRotationDegrees", "Quaternion", "Basis", "GlobalBasis", "Transform", "GlobalTransform", "Scale",
        };

        static Dictionary<string, string> GodotGroundSettings(ITypeSymbol of) => of.Name == GodotRegion ? GodotRegionSettings : GodotObstacleSettings;

        // For the build, which has what code may reach (purr_build_navigation.gd): the types it names, the fields whose obstacles it
        // changes, and whether it changes whom an agent goes around
        readonly HashSet<string> godotGroundNamed = new HashSet<string>(StringComparer.Ordinal), godotGroundChanged = new HashSet<string>(StringComparer.Ordinal);
        bool godotAvoidsSet;

        string GodotGroundUnknown(SyntaxNode at, string name, ITypeSymbol of)
        {
            bool region = of.Name == GodotRegion, call = name.EndsWith("()", StringComparison.Ordinal);
            string bare = name.Replace("()", "").Replace("Get", "").Replace("Set", "");
            string more = bare is "NavigationMap" or "Rid" or "RegionRid"
                ? " The match has no maps and no RIDs: " + (region ? "agents walk every region whose `NavigationLayers` they have." : "each obstacle is in the way on every ground it stands on.")
                : region && bare is "NavigationMesh" or "BakeNavigationMesh" or "TravelCost" or "EnterCost" or "UseEdgeConnections"
                ? " The match has the region as it was baked in the editor, and code can set its `Enabled` and `NavigationLayers`."
                    + (bare.EndsWith("Mesh", StringComparison.Ordinal) ? " For ground that code makes, write `Navigation.SetGround(this, Navigation.NavMesh.FromMesh(floor))`." : "")
                : " Simulated code can read and set its `" + string.Join("`, `", GodotGroundSettings(of).Keys) + "`.";
            return RefuseAt(at, "PGC0097", $"`{name}` of a {of.Name} isn't part of the match.{more}");
        }

        string GodotGroundCreated(SyntaxNode at, ITypeSymbol of) =>
            RefuseAt(at, "PGC0097", $"`new {of.Name}` makes a node that the match hasn't got. " + (of.Name == GodotRegion ? "For ground that code makes, write `Navigation.SetGround(this, Navigation.NavMesh.FromMesh(floor));`."
                : "For an obstacle that code makes, write `Navigation.SetObstacle(this, new Navigation.Obstacle { Radius = 1f });`."));

        // The facts of a member of one named, or a method of one called. False for what any node has (its place)
        bool GodotLearnGround(Facts f, ISymbol symbol, ExpressionSyntax receiver, SyntaxNode at)
        {
            if (receiver == null || !IsGodotGround(f.Model.GetTypeInfo(receiver).Type))
                return false;
            bool writes = symbol is IMethodSymbol method ? method.Name.StartsWith("Set", StringComparison.Ordinal) : IsWritten(at);
            if (writes && GodotLeaves.Contains(symbol.Name) || symbol.Name is "QueueFree" or "Reparent" or "Translate" or "Rotate" or "RotateY" or "LookAt")
                GodotGroundChanges(f, receiver);
            if (!IsGodotGround(symbol.ContainingType))
                return false;
            godotGroundNamed.Add(symbol.ContainingType.Name);
            f.World = Max(f.World, writes ? Access.Write : Access.Read);
            return true;
        }

        // Code that changes an obstacle a field holds, so that the ground it was baked into isn't right any more: the build looks at
        // what the scenes set that field to
        void GodotGroundChanges(Facts f, ExpressionSyntax receiver)
        {
            receiver = Strip(receiver);
            if (receiver is InvocationExpressionSyntax search && GodotShapeFound(search, f.Model) is GodotShapePath found)
                godotGroundChanged.Add(Qualified(found.Of) + "." + found.Field);
            if (receiver is ElementAccessExpressionSyntax element)
                receiver = Strip(element.Expression);
            if (f.Model.GetSymbolInfo(receiver).Symbol is ISymbol field && field is IFieldSymbol or IPropertySymbol && IsIdentity(field.ContainingType))
                godotGroundChanged.Add(Qualified(field.ContainingType) + "." + field.Name);
        }

        // A member of one read. A write that is no statement of its own ends here too. Null for what any node has
        string GodotGroundMember(ExpressionSyntax m, ISymbol symbol, string ground)
        {
            var of = symbol.ContainingType;
            if (!IsGodotGround(of))
                return null;
            if (!GodotGroundSettings(of).TryGetValue(symbol.Name, out string field))
                return GodotGroundUnknown(m, symbol.Name, of);
            if (IsWritten(m))
                return symbol.Name == "Vertices" ? GodotVerticesCopied(m, m) : RefuseAt(m, "PGC0097", $"Set `{m}` in its own statement: `{m} = ...;`");
            return (of.Name == GodotRegion ? "Godot.RegionOf(" : "Godot.ObstacleOf(") + TheWorld(m) + ", " + ground + ")." + field;
        }

        string GodotVerticesCopied(SyntaxNode at, ExpressionSyntax of) =>
            RefuseAt(at, "PGC0097", $"`{of}` hands out a copy, so this changes nothing of the obstacle. Change an array of your own and set that: `{of} = corners;`.");

        // A method of one called. Null for one any node has
        string GodotGroundCall(InvocationExpressionSyntax call, IMethodSymbol method, ExpressionSyntax receiver)
        {
            if (!IsGodotGround(method.ContainingType))
                return null;
            if (!GodotGroundLayers.TryGetValue(method.Name, out string asks))
                return GodotGroundUnknown(call, method.Name + "()", method.ContainingType);
            if (!method.ReturnsVoid)
                return "Godot." + asks + "(" + TheWorld(call) + ", " + EntityText(receiver) + ", " + Expression(ArgumentFor(call, method, 0)) + ")";
            if (ParallelEditRefused(call, GodotGroundComponent(method.ContainingType)))
                return "";
            return "Godot." + asks + "(" + TheWorld(call) + ", " + EntityText(receiver) + ", " + Expression(ArgumentFor(call, method, 0)) + ", " + Expression(ArgumentFor(call, method, 1)) + ")";
        }

        static string GodotGroundComponent(ITypeSymbol of) => "Godot." + of.Name.Substring(0, of.Name.Length - 2);

        // `Wall.AffectNavigationMesh = shut;`, `Wall.AvoidanceLayers |= 4;`, each a statement of its own. False for any other assignment
        bool GodotGroundWritten(AssignmentExpressionSyntax a, SyntaxNode at, int depth)
        {
            var left = Strip(a.Left);
            // (`Wall.Vertices[0] = corner`, `Wall.Vertices[0].X = 1f`: of the array the property hands out)
            var corner = (left is MemberAccessExpressionSyntax axis ? Strip(axis.Expression) : left) as ElementAccessExpressionSyntax;
            bool part = corner != null && Strip(corner.Expression) is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Vertices" } } };
            if (part)
                left = Strip(corner.Expression);
            if (!(left is MemberAccessExpressionSyntax m) || !(model.GetSymbolInfo(m).Symbol is IPropertySymbol set) || !IsGodotGround(set.ContainingType))
                return false;
            string op = a.OperatorToken.Text, line = null;
            if (!GodotGroundSettings(set.ContainingType).TryGetValue(set.Name, out string field))
                line = GodotGroundUnknown(m, set.Name, set.ContainingType) + ";";
            else if (part)
                line = GodotVerticesCopied(a, m) + ";";
            else if (IsGodotLayers(set) ? !(op is "=" or "|=" or "&=" or "^=") : !(set.Name is "Radius" or "Height" or "Velocity") && op != "=")
                line = RefuseAt(a, "PGC0097", $"Set all of `{m}` at once: `{m} = ...;`") + ";";
            if (line == null)
            {
                string component = GodotGroundComponent(set.ContainingType);
                if (ParallelEditRefused(a, component))
                    return true;
                string ground = EntityText(m.Expression), edit = Fresh("purrEd"), value = IsGodotLayers(set) ? GodotLayerInt(a.Right) : Expression(a.Right), before = "";
                if (value.Contains("Godot.ObstacleOf(") || value.Contains("Godot.RegionOf(")) // (what's edited isn't asked in its Edit)
                {
                    string given = Fresh("purrGiven");
                    before = $"var {given} = {value}; ";
                    value = given;
                }
                line = $"{TheWorld(a)}.Edit<{component}>({ground}, {edit}) {{ {edit}.{(set.ContainingType.Name == GodotRegion ? "" : "shape.")}{field} {op} {value}; }}";
                if (before != "")
                    line = "{ " + before + line + " }";
            }
            From(at);
            Line(depth, line);
            return true;
        }

        // ---- An obstacle that code gives a node ----

        static bool IsSetObstacle(IMethodSymbol method) => method.Name is "SetObstacle" or "RemoveObstacle" && IsNavigationType(method.ContainingType);

        // `Navigation.SetObstacle(this, new Navigation.Obstacle { Radius = 1f })`, `Navigation.RemoveObstacle(this)`. Null for any other
        string GodotObstacleGiven(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!IsGodotHost || !IsSetObstacle(method))
                return null;
            godotGroundNamed.Add(GodotObstacle);
            var on = ArgumentFor(call, method, 0);
            string entity = code != null && SelfEntity(on, code) ? OwnEntity(call) : OrNone(on, EntityText(on));
            return method.Name == "RemoveObstacle" ? "Godot.RemoveObstacle(" + entity + ")" : "Godot.SetObstacle(" + entity + ", " + Expression(ArgumentFor(call, method, 1)) + ")";
        }

        string GodotObstacleMade(BaseObjectCreationExpressionSyntax creation, INamedTypeSymbol type) => !IsGodotObstacleValue(type) ? null
            : "Godot.Obstacle { " + string.Concat((creation.Initializer?.Expressions ?? default).OfType<AssignmentExpressionSyntax>().Select((set, i) =>
                (i == 0 ? "" : ", ") + (GodotObstacleSettings.TryGetValue(set.Left.ToString(), out string field) ? field : set.Left.ToString()) + " = "
                    + (IsGodotLayers(model.GetSymbolInfo(set.Left).Symbol) ? GodotLayerInt(set.Right) : Expression(set.Right)))) + " }";

        // What a game whose code has these says once so that the packages have what they're made of (PurrLowerObstacle.said): a
        // package leaves out what no game's own Purr names, a comment too
        void GodotEmitGround()
        {
            var its = (godotGroundNamed.Contains(GodotObstacle) ? new[] { "Obstacle" } : new string[0])
                .Concat(godotGroundNamed.Contains(GodotRegion) ? new[] { "NavigationRegion", "SetLayers" } : new string[0]).ToList();
            if (its.Count > 0)
                helpers["godot ground"] = "// (The packages have " + string.Join(" and ", its) + " where a game's own Purr says so)\n" +
                    "const int GodotWalks = int(Navigation.PathStatus.Complete);\n";
        }

        // ...and what the build is told
        string GodotGroundFacts()
        {
            string list(string key, HashSet<string> its) => its.Count == 0 ? "" : ",\n  \"" + key + "\": [" + string.Join(", ", its.OrderBy(one => one, StringComparer.Ordinal).Select(Json)) + "]";
            return list("navigation_named", godotGroundNamed) + list("navigation_changes", godotGroundChanged) + (godotAvoidsSet ? ",\n  \"navigation_avoids\": true" : "");
        }
    }
}
