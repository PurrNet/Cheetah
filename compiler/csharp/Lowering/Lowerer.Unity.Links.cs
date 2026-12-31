// The links that the match's agents go over, in simulated code: Unity's own NavMeshLink (and its older OffMeshLink) is the
// Navigation package's Link, which purr baked from the object's (compiler/cli/unity_links.inc), and is reached as an agent is
// (Unity.Agents). What code makes with `Navigation.SetLinks` is a list of UnityLink, which has the settings and the defaults of
// Unity's component, and what an agent says of the one it's on (`agent.currentOffMeshLinkData`) is the package's LinkCrossing.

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
        // The members of both of Unity's components, whose names differ a little. A link that isn't `activated` is one the package
        // has as closed, and `enabled` is its own
        static AgentWords LinkWords() => new AgentWords
        {
            Component = "Navigation.Link", Made = "Link",
            Fields = new Dictionary<string, string>(StringComparer.Ordinal)
            {
                ["enabled"] = "info.enabled", ["activated"] = "info.closed", ["startPoint"] = "info.start", ["endPoint"] = "info.end",
                ["bidirectional"] = "info.bothWays", ["biDirectional"] = "info.bothWays", ["autoUpdate"] = "info.follows", ["autoUpdatePositions"] = "info.follows",
            },
            Keeps = new Dictionary<string, (string, string)>(StringComparer.Ordinal) { ["activated"] = ("!{0}", "!({0})") },
            Reads = new Dictionary<string, string>(StringComparer.Ordinal)
            {
                ["width"] = "{0}.info.width", ["costModifier"] = "Navigation.LinkCostOf({0}.info)", ["costOverride"] = "Navigation.LinkCostOf({0}.info)",
                ["area"] = "Navigation.LinkAreaOf({0}.info)", ["occupied"] = "Navigation.LinkBusy({1})",
                ["startTransform"] = "{0}.info.startOf", ["endTransform"] = "{0}.info.endOf",
                ["agentTypeID"] = NavMeshNames + ".AgentTypeID({0}.info.agent)",
            },
            Sets = new Dictionary<string, string>(StringComparer.Ordinal)
            {
                ["width"] = "UnityLinkWidth({0}.info, {2})", ["costModifier"] = "Navigation.SetLinkCost({0}.info, {2})", ["costOverride"] = "Navigation.SetLinkCost({0}.info, {2})",
                ["area"] = "Navigation.SetLinkArea({0}.info, {2})", ["startTransform"] = "{0}.info.startOf = {2}", ["endTransform"] = "{0}.info.endOf = {2}",
                ["agentTypeID"] = "{0}.info.agent = " + NavMeshNames + ".AgentType({2})",
            },
            Calls = new Dictionary<string, string>(StringComparer.Ordinal) { ["UpdateLink"] = "Navigation.UpdateLink({0})", ["UpdatePositions"] = "Navigation.UpdateLink({0})" },
        };

        static bool IsLink(ITypeSymbol type) =>
            type is INamedTypeSymbol { Name: "NavMeshLink" } link && NamespaceEquals(link.ContainingNamespace, "Unity.AI.Navigation")
            || type is INamedTypeSymbol { Name: "OffMeshLink" } old && NamespaceEquals(old.ContainingNamespace, "UnityEngine.AI");

        static bool IsLinkEnd(ISymbol member) => member.Name is "startTransform" or "endTransform";

        // The object an end is set to, or none
        string LinkEnd(ExpressionSyntax given) => ObjectEntity(given) ?? EntityText(given);

        // `Navigation.Link`, one that code makes, and `Navigation.OffMeshLinkData`, what an agent says of one
        // (Godot's has a `StartPosition`)
        static bool IsMadeLink(ITypeSymbol type) =>
            type is INamedTypeSymbol { Name: "Link", ContainingType: INamedTypeSymbol of } link && IsNavigationType(of) && !link.GetMembers("startPoint").IsEmpty;

        static bool IsLinkData(ITypeSymbol type) => type is INamedTypeSymbol { Name: "OffMeshLinkData", ContainingType: INamedTypeSymbol of } && IsNavigationType(of);

        static bool IsOffMeshLinkType(ITypeSymbol type) =>
            type is INamedTypeSymbol { Name: "OffMeshLinkType", TypeKind: TypeKind.Enum } kind && NamespaceEquals(kind.ContainingNamespace, "UnityEngine.AI");

        // `!value`, for what the package has the other way around, as short as the value allows
        string Unless(ExpressionSyntax value, string text)
        {
            if (model.GetConstantValue(value) is { HasValue: true, Value: bool known })
                return known ? "false" : "true";
            value = Strip(value);
            return value is PrefixUnaryExpressionSyntax not && not.IsKind(SyntaxKind.LogicalNotExpression) ? Expression(not.Operand)
                : value is IdentifierNameSyntax || value is MemberAccessExpressionSyntax || value is InvocationExpressionSyntax ? text.StartsWith("!", StringComparison.Ordinal) ? text.Substring(1) : "!" + text
                : "!(" + text + ")";
        }

        // What a set of `member` calls that the package doesn't have
        void LinkHelpers(string member, bool written)
        {
            if (member == "width" && written)
                UnityLinkWidth();
            navMeshNames |= member == "agentTypeID";
        }

        // (a whole number in the versions of Unity's package before its 2.0)
        static string LinkCostRead(ISymbol symbol, string read) =>
            symbol is IPropertySymbol { Name: "costModifier", Type: { SpecialType: SpecialType.System_Int32 } } ? "int(" + read + ")" : read;

        string UnityLinkWidth() => Use("UnityLinkWidth",
            "// A link's width: one with none joins ground as far from its ends as its walkers are wide, and a wide one what it's over\n" +
            "void UnityLinkWidth(mut Navigation.LinkInfo link, float width)\n" +
            "{\n" +
            "    link.width = Math.Max(width, 0);\n" +
            "    link.reach = width > 0 ? 0 : -1;\n" +
            "}\n");

        // ---- What the project has by a number and by a name ----

        // The agent types and the areas, by the Navigation window: an agent type is its name in the package, and its number in
        // Unity's own component. Declared by the build from the project's settings (compiler/cli/unity_navmeshes.inc), and, where the
        // C# is a folder's, by the lowering, of those that every project starts with
        const string NavMeshNames = "UnityEngine.NavMeshNames";
        bool navMeshNames;

        string NavMeshNamesFacts() => navMeshNames ? ",\n  \"navigation_names\": true" : "";

        string NavMeshNamesDeclarations() => !navMeshNames ? "" :
            "\n// The agent types and the areas of a new project's Navigation window, by their numbers and their names\n" +
            "namespace " + NavMeshNames + "\n{\n" +
            "    string AgentType(int id)\n    {\n        return id == 0 ? \"\" : $\"{id}\";\n    }\n\n" +
            "    int AgentTypeID(string name)\n    {\n        return name == \"\" || name == \"Humanoid\" ? 0 : -1;\n    }\n\n" +
            "    int Area(string name)\n    {\n        return name == \"Walkable\" ? 0 : name == \"Not Walkable\" ? 1 : name == \"Jump\" ? 2 : -1;\n    }\n}\n";

        // `NavMesh.GetAreaFromName("Jump")`. Null for any other
        string NavMeshNameAsked(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!IsUnityNavMesh(method.ContainingType) || method.Name != "GetAreaFromName" || call.ArgumentList.Arguments.Count != 1)
                return null;
            navMeshNames = true;
            return NavMeshNames + ".Area(" + Expression(call.ArgumentList.Arguments[0].Expression) + ")";
        }

        // ---- One that code makes ----

        string UnityLink() => Use("UnityLink",
            "// A link that code makes, with the settings and the defaults of Unity's NavMeshLink\n" +
            "struct UnityLink\n" +
            "{\n" +
            "    bool enabled = true;\n" +
            "    bool activated = true;\n" +
            "    float3 startPoint = float3(0, 0, -2.5);\n" +
            "    float3 endPoint = float3(0, 0, 2.5);\n" +
            "    Entity startTransform;\n" +
            "    Entity endTransform;\n" +
            "    float width;\n" +
            "    float costModifier = -1;\n" +
            "    bool bidirectional = true;\n" +
            "    bool autoUpdate;\n" +
            "    int area;\n" +
            "    string agentType;\n" +
            "}\n");

        // `new Navigation.Link { startPoint = here, endPoint = there }`
        string LinkCreation(BaseObjectCreationExpressionSyntax creation)
        {
            var fields = new List<string>();
            foreach (var init in creation.Initializer?.Expressions ?? default)
            {
                if (!(init is AssignmentExpressionSyntax { Left: IdentifierNameSyntax id } set) || !(model.GetSymbolInfo(id).Symbol is ISymbol member))
                {
                    Report(init, "PCS0142", "Set fields by name here: `field = value`.");
                    continue;
                }
                fields.Add(member.Name + " = " + (IsLinkEnd(member) ? LinkEnd(set.Right) : Expression(set.Right)));
            }
            return UnityLink() + (fields.Count == 0 ? " { }" : " { " + string.Join(", ", fields) + " }");
        }

        string UnityLinkInfo()
        {
            UnityLink();
            UnityLinkWidth();
            return Use("UnityLinkInfo",
                "// ...as the Navigation package has it: one agent goes over it at a time\n" +
                "Navigation.LinkInfo UnityLinkInfo(UnityLink link)\n" +
                "{\n" +
                "    mut var info = Navigation.LinkInfo\n" +
                "    {\n" +
                "        enabled = link.enabled, closed = !link.activated, start = link.startPoint, end = link.endPoint, startOf = link.startTransform, endOf = link.endTransform,\n" +
                "        bothWays = link.bidirectional, follows = link.autoUpdate, everyAgent = false, agent = link.agentType, rise = -1, single = true, sized = false,\n" +
                "    };\n" +
                "    UnityLinkWidth(info, link.width);\n" +
                "    Navigation.SetLinkArea(info, link.area);\n" +
                "    Navigation.SetLinkCost(info, link.costModifier);\n" +
                "    return info;\n" +
                "}\n");
        }

        string UnitySetLinks()
        {
            UnityLinkInfo();
            return Use("UnitySetLinks",
                "// Navigation.SetLinks: an object's links from code, all of them at once\n" +
                "void UnitySetLinks(Entity on, List<UnityLink> links)\n" +
                "{\n" +
                "    mut List<Navigation.LinkInfo> all = [];\n" +
                "    foreach (var link in links) all.Add(UnityLinkInfo(link));\n" +
                "    Navigation.SetLinks(on, all);\n" +
                "}\n");
        }

        // `gameObject.AddComponent<NavMeshLink>()`, which Unity takes any number of times. Null for any other type
        string LinkAdded(InvocationExpressionSyntax call, ExpressionSyntax receiver, ITypeSymbol type)
        {
            if (!IsLink(type))
                return null;
            AsksFor(type);
            UnityLinkInfo();
            // (the older one is from one object to another, and starts with neither)
            string link = UnityLink() + (type.Name == "OffMeshLink" ? " { startPoint = default, endPoint = default }" : " { }");
            Use("UnityLinkAdded",
                "// AddComponent<NavMeshLink>(). A second of an object's is an entity of its own under it, as a scene's is\n" +
                "Entity<Navigation.Link> UnityLinkAdded(World world, Entity on, UnityLink link)\n" +
                "{\n" +
                "    if (!world.Has<Navigation.Link>(on))\n" +
                "    {\n" +
                "        on.Add(Navigation.Link { info = UnityLinkInfo(link) });\n" +
                "        return Entity<Navigation.Link>(on);\n" +
                "    }\n" +
                "    var more = Spawn(Navigation.Link { info = UnityLinkInfo(link), of = on }, Transform);\n" +
                "    more.SetParent(on, false);\n" +
                "    return more;\n" +
                "}\n", "AddComponent<" + type.Name + ">()");
            return "UnityLinkAdded(" + TheWorld(call) + ", " + On(receiver) + ", " + link + ")";
        }

        // ---- The object one is on ----

        // The object of what an expression names (`x.gameObject`, `x.transform`, `x.GetComponent<T>()`): the entity itself, but for a
        // link, which may be the second of its object
        string ObjectText(ExpressionSyntax e) => IsLinkOfAny(e, code) ? UnityLinkObject() + "(" + TheWorld(e) + ", " + EntityText(e) + ")" : EntityText(e);

        // Whether a link may be another's than its own entity's: any that isn't the one its own object has
        bool IsLinkOfAny(ExpressionSyntax e, Facts f) =>
            e != null && IsLink(ModelFor(f).GetTypeInfo(e).Type) && !(ModelFor(f).GetSymbolInfo(e).Symbol is ITypeSymbol) && HeldOf(e, f)?.Kind == Hold.Reference;

        string UnityLinkObject() => Use("UnityLinkObject",
            "// The object a link of Unity's is on (its `gameObject`, its `transform`, its components): its own entity, but for a second\n" +
            "// link of an object, which is an entity of its own\n" +
            "Entity UnityLinkObject(World world, Entity link)\n" +
            "{\n" +
            "    Entity of = world.Get<Navigation.Link>(link).of;\n" +
            "    return of != default ? of : link;\n" +
            "}\n");

        // ...which asks the World
        void LinkObjectFacts(Facts f, ISymbol symbol, ExpressionSyntax receiver)
        {
            if (receiver == null || symbol == null || symbol.IsStatic || symbol.ContainingType is not INamedTypeSymbol owner || !IsUnity(owner) || owner.Name != "Component" && owner.Name != "Object")
                return;
            if (IsLinkOfAny(receiver, f))
                Raise(ref f.World, Access.Read);
        }

        // ---- What an agent says of the one it's on ----

        // `data.owner as NavMeshLink`: Unity's `owner` is any object, and the match's is a link already, or none. (`is` is ClassTest's,
        // Identity.Inherit.) Null for any other
        string LinkAs(BinaryExpressionSyntax b) =>
            b.IsKind(SyntaxKind.AsExpression) && IsLink(model.GetTypeInfo(b.Left).Type) && Same(model.GetTypeInfo(b.Left).Type, model.GetTypeInfo(b.Right).Type) ? Expression(b.Left) : null;

        string LinkDataMember(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            string by = Expression(m.Expression);
            switch (symbol.Name)
            {
                case "valid": return by + ".any";
                case "activated": return "Navigation.LinkOpen(" + by + ")";
                case "linkType": return by + ".kind";
                case "startPos": return by + ".entry";
                case "endPos": return by + ".exit";
                case "owner": return UnityLinkOwner() + "(" + by + ")";
            }
            return null;
        }

        string UnityLinkOwner() => Use("UnityLinkOwner",
            "// The component of Unity's that an agent's link is: none for one that a bake or Navigation.SetLinks made\n" +
            "Entity<Navigation.Link> UnityLinkOwner(Navigation.LinkCrossing by)\n" +
            "{\n" +
            "    return Entity<Navigation.Link>(by.index < 0 && by.surface < 0 ? by.link : default);\n" +
            "}\n");
    }
}
