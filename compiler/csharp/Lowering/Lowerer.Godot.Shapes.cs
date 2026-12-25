// One collision shape of a body, turned off and on by a Godot .NET game's simulated C#: `Deck.Disabled = true`, `Deck` a
// [Export] field that holds a CollisionShape3D, CollisionShape2D or CollisionPolygon2D, or `GetNode<CollisionShape3D>("Deck")`.
// GDScript's do the same (godot/addons/purr/build/purr_lower_shape.gd): a shape code can reach
// is an entity of its own, a Part of its body, with a Godot.CollisionShape (packages/godot/shapes.purr); any other stays
// its body's.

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
        static bool IsGodotShape(ITypeSymbol type) =>
            type?.Name is "CollisionShape3D" or "CollisionShape2D" or "CollisionPolygon2D" && IsGodot(type);

        // A type that holds a shape, or several
        static bool HoldsGodotShape(ITypeSymbol type) =>
            type is IArrayTypeSymbol array ? HoldsGodotShape(array.ElementType)
            : IsGodotShape(type) || type is INamedTypeSymbol named && named.TypeArguments.Any(HoldsGodotShape);

        // A shape found by its node's path from the class's own: `GetNode<CollisionShape3D>("Door")`. The class's
        // component has a field for each path, which the build fills with the scene's (purr_build_csharp.gd)
        sealed class GodotShapePath
        {
            public INamedTypeSymbol Of;
            public string Path, Field;
            public SyntaxNode At;
        }

        List<GodotShapePath> godotShapePaths;
        bool godotShapesNamed;

        // Whether the call finds a shape by its path: `GetNode<T>` of one
        static bool IsGodotShapeSearch(IMethodSymbol method) =>
            method != null && method.Name is "GetNode" or "GetNodeOrNull" && IsGodot(method.ContainingType)
            && method.TypeArguments.Length == 1 && IsGodotShape(method.TypeArguments[0]);

        static bool GodotFlatShape(ITypeSymbol type) => type.Name.EndsWith("2D", StringComparison.Ordinal);

        // The paths simulated code finds shapes by, each once a class
        List<GodotShapePath> GodotShapePaths()
        {
            if (godotShapePaths != null)
                return godotShapePaths;
            godotShapePaths = new List<GodotShapePath>();
            var spelled = new[] { "CollisionShape3D", "CollisionShape2D", "CollisionPolygon2D" };
            foreach (var tree in GameTrees(new HashSet<string>(spelled, StringComparer.Ordinal)))
            {
                CachedModel m = null;
                foreach (var name in tree.All<GenericNameSyntax>())
                {
                    if (!(name.Identifier.ValueText is "GetNode" or "GetNodeOrNull"))
                        continue;
                    m ??= ModelOf(tree);
                    var call = name.Parent as InvocationExpressionSyntax ?? name.Parent?.Parent as InvocationExpressionSyntax;
                    if (call == null || !IsGodotShapeSearch(m.GetSymbolInfo(call).Symbol as IMethodSymbol) || !GodotOwnSearch(call)
                        || GodotShapePathOf(call, m) is not string path || UnreachedMethod(name, m, ReachedOnce()))
                        continue;
                    var type = call.Ancestors().OfType<ClassDeclarationSyntax>().FirstOrDefault();
                    if (type == null || !(m.GetDeclaredSymbol(type) is INamedTypeSymbol of) || !IsIdentity(of))
                        continue;
                    if (!godotShapePaths.Any(p => Same(p.Of, of) && p.Path == path))
                        godotShapePaths.Add(new GodotShapePath { Of = of, Path = path, At = call, Field = "godot_shape_" + godotShapePaths.Count(p => Same(p.Of, of)) });
                }
            }
            return godotShapePaths;
        }

        // `GetNode<T>(...)` of the code's own node, not another's
        static bool GodotOwnSearch(InvocationExpressionSyntax call) =>
            ReceiverOf(call) is not ExpressionSyntax receiver || Strip(receiver) is ThisExpressionSyntax or BaseExpressionSyntax;

        static string GodotShapePathOf(InvocationExpressionSyntax call, CachedModel m) =>
            call.ArgumentList.Arguments.Count == 1 && m.GetConstantValue(call.ArgumentList.Arguments[0].Expression) is { HasValue: true, Value: string path } ? path : null;

        // The fields of a class's component that hold the shapes it finds by their paths
        List<string> GodotShapeFields(INamedTypeSymbol type) =>
            !IsGodotHost ? new List<string>()
            : GodotShapePaths().Where(p => Same(p.Of, type)).Select(p => "Entity " + p.Field + "; // " + p.Path).ToList();

        // ...and what the build is told of them, to fill each: its path from the node, and the line that has it
        string GodotShapesKey(INamedTypeSymbol type, Func<string, string> path)
        {
            if (!IsGodotHost)
                return "";
            var its = GodotShapePaths().Where(p => Same(p.Of, type)).ToList();
            return its.Count == 0 ? "" : "      \"shapes\": [" + string.Join(", ", its.Select(p =>
            {
                var at = p.At.GetLocation().GetLineSpan();
                return "{ \"name\": " + Json(p.Field) + ", \"path\": " + Json(p.Path) + ", \"file\": " + Json(path(at.Path)) + ", \"line\": " + (at.StartLinePosition.Line + 1) + " }";
            })) + "],\n";
        }

        // Whether simulated code can reach a shape: the match keeps whether each such one is disabled, and a character
        // can have none on
        bool GodotShapesReached() =>
            godotShapesNamed || GodotShapePaths().Count > 0
            || objectFields.Any(f => HoldsGodotShape(f is IFieldSymbol field ? field.Type : (f as IPropertySymbol)?.Type));

        // The facts of a shape's member named, or a method of one called. False for any other
        bool GodotLearnShape(Facts f, ITypeSymbol of, bool written)
        {
            if (!IsGodotShape(of))
                return false;
            godotShapesNamed = true;
            f.World = Max(f.World, written ? Access.Write : Access.Read);
            return true;
        }

        // `GetNode<CollisionShape3D>("Door")`: the field of the class's component that has it
        bool GodotLearnShapeSearch(Facts f, InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!IsGodotShapeSearch(method))
                return false;
            if (GodotShapeFound(call, f.Model) is GodotShapePath found && OwnerBound(f, found.Of, call) is Bound own)
                own.Use = Max(own.Use, Access.Read);
            return true;
        }

        GodotShapePath GodotShapeFound(InvocationExpressionSyntax call, CachedModel m)
        {
            if (!GodotOwnSearch(call) || !(GodotShapePathOf(call, m) is string path)
                || !(call.Ancestors().OfType<ClassDeclarationSyntax>().FirstOrDefault() is ClassDeclarationSyntax type) || !(m.GetDeclaredSymbol(type) is INamedTypeSymbol of))
                return null;
            return GodotShapePaths().FirstOrDefault(p => Same(p.Of, of) && p.Path == path);
        }

        string GodotShapeSearch(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            string shape = method.TypeArguments[0].Name;
            if (!GodotOwnSearch(call))
                return RefuseAt(call, "PGC0012", $"`{method.Name}` finds a {shape} under this script's own node only. Give the other node's class a `[Export] public {shape}` field and read that, or a method that sets it.");
            if (GodotShapePathOf(call, model) == null)
                return RefuseAt(call, "PGC0012", $"Write the path of the {shape} there: `GetNode<{shape}>(\"Door\")`. To choose one as the game runs, hold them in a field: `[Export] public {shape}[] Doors`.");
            var found = GodotShapeFound(call, model);
            string on = found == null || code?.Self == null ? null : OwnerName(found.Of);
            return on == null
                ? RefuseAt(call, "PGC0012", $"`GetNode<{shape}>` needs a method of a simulated class that runs for its own node.")
                : on + "." + found.Field;
        }

        string GodotShapeUnknown(SyntaxNode at, string name, string shape) =>
            RefuseAt(at, "PGC0012", $"`{name}` of a {shape} isn't part of the match: simulated code reads and sets its `Disabled`. Set the shape's size and place in the scene, or give the body two shapes and swap which one is disabled.");

        // A shape's member read. A write that is no statement of its own ends here too
        string GodotShapeMember(ExpressionSyntax m, string name, ITypeSymbol of, string shape)
        {
            if (name != "Disabled")
                return GodotShapeUnknown(m, name, of.Name);
            return IsWritten(m)
                ? RefuseAt(m, "PGC0012", $"Set `{m}` whole, in a statement of its own: `{m} = true;`.")
                : TheWorld(m) + ".Get<Godot.CollisionShape>(" + shape + ").disabled";
        }

        // `Deck.Disabled = value;`. Null for any other assignment
        string GodotShapeAssignment(AssignmentExpressionSyntax a)
        {
            if (!IsGodotHost || code == null || !(Strip(a.Left) is MemberAccessExpressionSyntax left) || !IsGodotShape(model.GetTypeInfo(left.Expression).Type))
                return null;
            var of = model.GetTypeInfo(left.Expression).Type;
            string name = left.Name.Identifier.ValueText;
            if (name != "Disabled" || !a.IsKind(SyntaxKind.SimpleAssignmentExpression) || !IsStatementOfItsOwn(a))
                return name == "Disabled" ? RefuseAt(a, "PGC0012", $"Set `{left}` whole, in a statement of its own: `{left} = true;`.") : GodotShapeUnknown(left, name, of.Name);
            return GodotShapeSet(a, left.Expression, a.Right);
        }

        string GodotShapeSet(SyntaxNode at, ExpressionSyntax shape, ExpressionSyntax value) =>
            ParallelEditRefused(at, "Godot.CollisionShape") ? ""
            : "Godot.DisableShape(" + TheWorld(at) + ", " + EntityText(shape) + ", " + Expression(value) + ")";

        // A shape's method: `SetDeferred("disabled", value)` is the assignment, as the match's step is after the code either
        // way. Any other is Godot's own
        string GodotShapeCall(InvocationExpressionSyntax call, IMethodSymbol method, ExpressionSyntax receiver)
        {
            var of = model.GetTypeInfo(receiver).Type;
            if (method.Name != "SetDeferred")
                return GodotShapeUnknown(call, method.Name + "()", of.Name);
            var given = call.ArgumentList.Arguments;
            var named = given.Count == 2 ? Strip(given[0].Expression) : null;
            bool disabled = named != null && (model.GetConstantValue(named) is { HasValue: true, Value: "disabled" }
                || named is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Disabled" } } } property && property.Expression.ToString().EndsWith("PropertyName", StringComparison.Ordinal));
            if (!disabled || model.GetTypeInfo(given[1].Expression).Type?.SpecialType != SpecialType.System_Boolean || !(call.Parent is ExpressionStatementSyntax or ArrowExpressionClauseSyntax))
                return RefuseAt(call, "PGC0012", $"Simulated code sets only a shape's `Disabled`: `{receiver}.SetDeferred({of.Name}.PropertyName.Disabled, true);`.");
            return GodotShapeSet(call, receiver, given[1].Expression);
        }
    }
}
