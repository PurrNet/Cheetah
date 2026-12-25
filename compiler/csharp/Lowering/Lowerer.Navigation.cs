// Deterministic navigation mesh (`Navigation.NavMesh`, `Navigation.PathStatus`) lowering:
// lowers to packages/navigation (`Navigation.NavMesh`, `Navigation.PathStatus`).

using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {

        static bool IsNavigationType(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.Name == "Navigation" && IsPurrApi(n);

        static bool IsNavigationNavMesh(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.Name == "NavMesh" && n.ContainingType != null && IsNavigationType(n.ContainingType);

        static bool IsNavigationPathStatus(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.Name == "PathStatus" && n.ContainingType != null && IsNavigationType(n.ContainingType);

        static bool ChangesNavigationNavMesh(IMethodSymbol method) =>
            method != null && !method.IsStatic && IsNavigationNavMesh(method.ContainingType)
            && method.Name == "Build";

        bool NavigationArgumentChanged(ArgumentSyntax arg)
        {
            if (arg.Parent?.Parent is not InvocationExpressionSyntax call)
                return false;
            var m = ModelOf(call).GetSymbolInfo(call).Symbol as IMethodSymbol;
            if (m == null || !IsNavigationNavMesh(m.ContainingType) || m.Name != "FindPath")
                return false;
            var args = call.ArgumentList.Arguments;
            return args.Count >= 3 && args[args.Count - 1] == arg;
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
            return null;
        }

        string NavigationMember(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            if (IsNavigationPathStatus(symbol.ContainingType))
            {
                return "Navigation.PathStatus." + symbol.Name;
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
            return null;
        }

        string NavigationCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var owner = method.ContainingType;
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
                    if (args.Count == 2)
                        return receiver + ".Nearest(" + Expression(args[0].Expression) + ", -1, " + Argument(args[1]) + ")";
                    if (args.Count == 3)
                        return receiver + ".Nearest(" + Expression(args[0].Expression) + ", " + Expression(args[1].Expression) + ", " + Argument(args[2]) + ")";
                    break;
                case "FindPath":
                    if (args.Count == 3)
                        return receiver + ".FindPath(" + Expression(args[0].Expression) + ", " + Expression(args[1].Expression) + ", -1, " + Expression(args[2].Expression) + ")";
                    if (args.Count == 4)
                        return receiver + ".FindPath(" + Expression(args[0].Expression) + ", " + Expression(args[1].Expression) + ", " + Expression(args[2].Expression) + ", " + Expression(args[3].Expression) + ")";
                    break;
                case "Raycast":
                    if (args.Count == 3)
                        return receiver + ".Raycast(" + Expression(args[0].Expression) + ", " + Expression(args[1].Expression) + ", -1, " + Argument(args[2]) + ")";
                    if (args.Count == 4)
                        return receiver + ".Raycast(" + Expression(args[0].Expression) + ", " + Expression(args[1].Expression) + ", " + Expression(args[2].Expression) + ", " + Argument(args[3]) + ")";
                    break;
            }
            return null;
        }
    }
}
