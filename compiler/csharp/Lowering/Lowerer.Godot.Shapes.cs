// One collision shape of a body, turned off and on, moved and resized by a Godot .NET game's simulated C#: `Deck.Disabled = true`,
// `Deck.Position += up`, `((BoxShape3D)Deck.Shape).Size = size`, `Deck` a [Export] field that holds a CollisionShape3D,
// CollisionShape2D or CollisionPolygon2D, or `GetNode<CollisionShape3D>("Deck")`.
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

        // A shape, a ray (Lowerer.Godot.Rays.cs), an obstacle or a region (Lowerer.Godot.Obstacles.cs), or a layer of tiles (Lowerer.Godot.Tiles.cs), found by its node's path from the class's own:
        // `GetNode<CollisionShape3D>("Door")`. The class's component has a field for each path, which the build fills with
        // the scene's (purr_build_csharp.gd)
        sealed class GodotShapePath
        {
            public INamedTypeSymbol Of;
            public string Path, Field, Kind; // "shape", "ray", or the type of any other
            public SyntaxNode At;
            public bool Readied; // (`Field` is one of the class's own, which its _Ready sets to this)
        }

        List<GodotShapePath> godotShapePaths;
        bool godotShapesNamed;

        // Whether the call finds one of those by its path: `GetNode<T>` of one
        static bool IsGodotShapeSearch(IMethodSymbol method) =>
            method != null && method.Name is "GetNode" or "GetNodeOrNull" && IsGodot(method.ContainingType)
            && method.TypeArguments.Length == 1 && (IsGodotShape(method.TypeArguments[0]) || IsGodotRay(method.TypeArguments[0]) || IsGodotGround(method.TypeArguments[0]) || IsGodotLayer(method.TypeArguments[0]));

        static bool GodotFlatShape(ITypeSymbol type) => type.Name.EndsWith("2D", StringComparison.Ordinal);

        // The paths simulated code finds shapes and rays by, each once a class
        List<GodotShapePath> GodotShapePaths()
        {
            if (godotShapePaths != null)
                return godotShapePaths;
            godotShapePaths = new List<GodotShapePath>();
            var spelled = new[] { "CollisionShape3D", "CollisionShape2D", "CollisionPolygon2D", "RayCast3D", "RayCast2D", GodotObstacle, GodotRegion, GodotLayer };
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
                        || GodotShapePathOf(call, m) is not string path)
                        continue;
                    if (GodotReadied(call, m) is IFieldSymbol held)
                    {
                        if (!godotShapePaths.Any(p => p.Readied && Same(p.Of, held.ContainingType) && p.Field == held.Name))
                            godotShapePaths.Add(new GodotShapePath { Of = held.ContainingType, Path = path, At = call, Kind = GodotFinds(call, m), Field = held.Name, Readied = true });
                        continue;
                    }
                    if (UnreachedMethod(name, m, ReachedOnce()))
                        continue;
                    var type = call.Ancestors().OfType<ClassDeclarationSyntax>().FirstOrDefault();
                    if (type == null || !(m.GetDeclaredSymbol(type) is INamedTypeSymbol of) || !IsIdentity(of))
                        continue;
                    string kind = GodotFinds(call, m), named = kind is GodotObstacle ? "obstacle" : kind is GodotRegion ? "region" : kind is GodotLayer ? "tilemap" : kind;
                    if (!godotShapePaths.Any(p => !p.Readied && Same(p.Of, of) && p.Path == path && p.Kind == kind))
                        godotShapePaths.Add(new GodotShapePath { Of = of, Path = path, At = call, Kind = kind,
                            Field = "godot_" + named + "_" + godotShapePaths.Count(p => !p.Readied && Same(p.Of, of) && p.Kind == kind) });
                }
            }
            return godotShapePaths;
        }

        // `wall = GetNode<NavigationObstacle3D>("Wall");` in the class's _Ready, as Godot's own code has it: the field the match
        // has it in from the start. Not one the Inspector sets
        static IFieldSymbol GodotReadied(InvocationExpressionSyntax call, CachedModel m) =>
            call.Parent is AssignmentExpressionSyntax { RawKind: (int)SyntaxKind.SimpleAssignmentExpression } set && set.Right == call
            && (set.Parent is ArrowExpressionClauseSyntax arrow ? arrow.Parent : set.Parent is ExpressionStatementSyntax line ? line.Parent?.Parent : null)
                is MethodDeclarationSyntax { Identifier: { ValueText: "_Ready" }, ParameterList: { Parameters: { Count: 0 } } } ready
            && m.GetSymbolInfo(Strip(set.Left)).Symbol is IFieldSymbol { IsStatic: false } field && !IsExported(field) && IsIdentity(field.ContainingType)
            && m.GetDeclaredSymbol(ready) is IMethodSymbol of && Same(of.ContainingType, field.ContainingType) ? field : null;

        // Whether what's written there is such a field, by that line
        bool GodotReadies(ExpressionSyntax target) =>
            IsGodotHost && target.Parent is AssignmentExpressionSyntax set && set.Left == target && GodotShapePaths().Any(p => p.Readied && p.At == set.Right);

        // `GetNode<T>(...)` of the code's own node, not another's
        static bool GodotOwnSearch(InvocationExpressionSyntax call) =>
            ReceiverOf(call) is not ExpressionSyntax receiver || Strip(receiver) is ThisExpressionSyntax or BaseExpressionSyntax;

        static string GodotShapePathOf(InvocationExpressionSyntax call, CachedModel m) =>
            call.ArgumentList.Arguments.Count == 1 && m.GetConstantValue(call.ArgumentList.Arguments[0].Expression) is { HasValue: true, Value: string path } ? path : null;

        static string GodotFinds(InvocationExpressionSyntax call, CachedModel m) =>
            !(m.GetSymbolInfo(call).Symbol is IMethodSymbol { TypeArguments: { Length: 1 } found }) ? "shape" : IsGodotRay(found[0]) ? "ray" : IsGodotGround(found[0]) || IsGodotLayer(found[0]) ? found[0].Name : "shape";

        // The fields of a class's component that hold those it finds by their paths
        List<string> GodotShapeFields(INamedTypeSymbol type) =>
            !IsGodotHost ? new List<string>()
            : GodotShapePaths().Where(p => !p.Readied && Same(p.Of, type)).Select(p => "Entity " + p.Field + "; // " + p.Path).ToList();

        // ...and what the build is told of them, to fill each: its path from the node, and the line that has it
        string GodotShapesKey(INamedTypeSymbol type, Func<string, string> path) =>
            GodotPathsKey("shapes", type, false, path) + GodotPathsKey("rays", type, true, path);

        string GodotPathsKey(string key, INamedTypeSymbol type, bool ray, Func<string, string> path)
        {
            if (!IsGodotHost)
                return "";
            var its = GodotShapePaths().Where(p => p.Kind == "shape" != ray && Same(p.Of, type)).ToList();
            return its.Count == 0 ? "" : "      \"" + key + "\": [" + string.Join(", ", its.Select(p =>
            {
                var at = p.At.GetLocation().GetLineSpan();
                return "{ \"name\": " + Json(p.Field) + ", \"path\": " + Json(p.Path) + ", \"file\": " + Json(path(at.Path)) + ", \"line\": " + (at.StartLinePosition.Line + 1)
                    + (p.Kind is GodotObstacle or GodotRegion or GodotLayer ? ", \"type\": " + Json(p.Kind) : "") + " }";
            })) + "],\n";
        }

        // Whether simulated code can reach a shape: the match keeps whether each such one is disabled, and a character
        // can have none on
        bool GodotShapesReached() =>
            godotShapesNamed || GodotShapePaths().Any(p => p.Kind == "shape")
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
        bool GodotLearnShapeSearch(Facts f, InvocationExpressionSyntax call)
        {
            if (!IsGodotShapeSearch(f.Model.GetSymbolInfo(call).Symbol as IMethodSymbol)) // (as it's called: with its type)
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
            string kind = GodotFinds(call, m);
            return GodotShapePaths().FirstOrDefault(p => !p.Readied && Same(p.Of, of) && p.Path == path && p.Kind == kind);
        }

        string GodotShapeSearch(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            string shape = method.TypeArguments[0].Name;
            var (id, named) = GodotFinds(call, model) switch { "ray" => ("PGC0013", "Ground"), GodotObstacle => ("PGC0097", "Wall"), GodotRegion => ("PGC0097", "Way"), GodotLayer => ("PGC0207", "Ground"), _ => ("PGC0012", "Door") };
            if (!GodotOwnSearch(call))
                return RefuseAt(call, id, $"`{method.Name}` finds a {shape} under this script's own node only. Give the other node's class a `[Export] public {shape}` field and read that, or a method that sets it.");
            if (GodotShapePathOf(call, model) == null)
                return RefuseAt(call, id, $"Write the path of the {shape} there: `GetNode<{shape}>(\"{named}\")`. To choose one as the game runs, hold them in a field: `[Export] public {shape}[] {named}s`.");
            var found = GodotShapeFound(call, model);
            string on = found == null || code?.Self == null ? null : OwnerName(found.Of);
            return on == null
                ? RefuseAt(call, id, $"`GetNode<{shape}>` needs a method of a simulated class that runs for its own node.")
                : on + "." + found.Field;
        }

        string GodotShapeUnknown(SyntaxNode at, string name, string shape) =>
            RefuseAt(at, "PGC0012", $"`{name}` of a {shape} isn't part of the match: simulated code reads and sets its `Disabled`, its `Position` and the size of its `Shape` (`((BoxShape3D)shape.Shape).Size`). Set anything else in the scene, or give the body two shapes and swap which one is disabled.");

        // ---- Where a shape is and how large: `Position`, and the Shape resource it has ----

        // A Shape resource's classes, by the kind of one the match can size (Godot.ShapeSize.kind in packages/godot/shapes.purr)
        static readonly Dictionary<string, int> GodotShapeKinds = new Dictionary<string, int>(StringComparer.Ordinal)
        {
            ["Shape3D"] = 0, ["Shape2D"] = 0, ["BoxShape3D"] = 1, ["RectangleShape2D"] = 1, ["SphereShape3D"] = 2, ["CircleShape2D"] = 2,
            ["CapsuleShape3D"] = 3, ["CapsuleShape2D"] = 3, ["CylinderShape3D"] = 4, ["SegmentShape2D"] = 5,
        };

        static bool IsGodotShapeResource(ITypeSymbol type) => type != null && GodotShapeKinds.ContainsKey(type.Name) && IsGodot(type);

        // The Shape of a node's an expression names, and not one the code made (`new BoxShape3D()`, which a query takes): the
        // node's `Shape`, a cast of it, a local that holds it and what `is BoxShape3D box` names. What names it, or null
        static ExpressionSyntax GodotHeldShape(ExpressionSyntax e, CachedModel m)
        {
            e = Strip(e);
            if (!IsGodotShapeResource(m.GetTypeInfo(e).Type))
                return null;
            switch (e)
            {
                case MemberAccessExpressionSyntax member:
                    return member.Name.Identifier.ValueText == "Shape" && IsGodotShape(m.GetTypeInfo(member.Expression).Type) ? e : null;
                case CastExpressionSyntax cast:
                    return GodotHeldShape(cast.Expression, m) != null ? e : null;
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.AsExpression):
                    return GodotHeldShape(b.Left, m) != null ? e : null;
                case IdentifierNameSyntax name when m.GetSymbolInfo(name).Symbol is ILocalSymbol local:
                    var made = local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax();
                    if (made is VariableDeclaratorSyntax { Initializer: { } first })
                        return made.Span.End <= e.SpanStart && GodotHeldShape(first.Value, m) != null ? e : null;
                    return made is SingleVariableDesignationSyntax && made.Ancestors().OfType<IsPatternExpressionSyntax>().FirstOrDefault() is IsPatternExpressionSyntax test
                        && GodotHeldShape(test.Expression, m) != null ? e : null;
            }
            return null;
        }

        // ...as the entity of that node, which is none where the Shape is of another class. Null for any other expression
        string GodotShapeOf(ExpressionSyntax e)
        {
            if (!IsGodotHost || code == null || GodotHeldShape(e, model) == null)
                return null;
            switch (Strip(e))
            {
                case MemberAccessExpressionSyntax member: return EntityText(member.Expression);
                case CastExpressionSyntax cast: return GodotShapeAs(cast, cast.Expression, cast.Type);
                case BinaryExpressionSyntax b: return GodotShapeAs(b, b.Left, b.Right);
                case IdentifierNameSyntax name:
                    var made = model.GetSymbolInfo(name).Symbol.DeclaringSyntaxReferences[0].GetSyntax();
                    return made is VariableDeclaratorSyntax ? name.Identifier.ValueText : GodotShapeOf(made.Ancestors().OfType<IsPatternExpressionSyntax>().First().Expression);
            }
            return null;
        }

        string GodotShapeAs(SyntaxNode at, ExpressionSyntax shape, SyntaxNode type)
        {
            int kind = model.GetTypeInfo(type).Type is ITypeSymbol to && GodotShapeKinds.TryGetValue(to.Name, out int its) ? its : 0;
            return kind == 0 ? GodotShapeOf(shape) : "Godot.ShapeAs(" + TheWorld(at) + ", " + GodotShapeOf(shape) + ", " + kind + ")";
        }

        // `Deck.Shape is BoxShape3D box`, `box is not null`. Null for any other test
        string GodotShapeTest(ExpressionSyntax test)
        {
            if (!IsGodotHost || code == null)
                return null;
            var asked = test is IsPatternExpressionSyntax p ? p.Expression : test is BinaryExpressionSyntax { RawKind: (int)SyntaxKind.IsExpression } b ? b.Left : null;
            if (asked == null || GodotHeldShape(asked, model) == null)
                return null;
            var pattern = (test as IsPatternExpressionSyntax)?.Pattern;
            bool not = pattern is UnaryPatternSyntax;
            if (pattern is UnaryPatternSyntax u)
                pattern = u.Pattern;
            if (pattern is ConstantPatternSyntax none && IsNull(none.Expression))
                return GodotShapeOf(asked) + (not ? " != default" : " == default");
            var type = pattern == null ? model.GetTypeInfo(((BinaryExpressionSyntax)test).Right).Type : ClassOf(pattern, model);
            if (type == null || !GodotShapeKinds.TryGetValue(type.Name, out int kind))
                return RefuseAt(test, "PGC0012", $"The match knows a shape's `Shape` as one of {string.Join(", ", GodotShapeKinds.Keys.Where(k => GodotShapeKinds[k] != 0 && k.EndsWith("2D", StringComparison.Ordinal) == (type == null || type.Name.EndsWith("2D", StringComparison.Ordinal))))}.");
            return (kind == 0 ? GodotShapeOf(asked) : "Godot.ShapeAs(" + TheWorld(test) + ", " + GodotShapeOf(asked) + ", " + kind + ")") + (not ? " == default" : " != default");
        }

        // `var box = (BoxShape3D)Deck.Shape;`: the local holds the node. Null for any other declaration
        string GodotShapeLocal(VariableDeclaratorSyntax local)
        {
            if (local.Initializer == null || !(GodotShapeOf(local.Initializer.Value) is string shape))
                return null;
            return "Entity " + local.Identifier.ValueText + " = " + shape + ";";
        }

        // A member of a shape's or of its Shape's that the match reads and sets: what does each, and its type in Purr
        (string Get, string Set, string Type)? GodotShapeSize(MemberAccessExpressionSyntax m, CachedModel of)
        {
            var type = of.GetTypeInfo(m.Expression).Type;
            string name = m.Name.Identifier.ValueText;
            string vector = type == null || !type.Name.EndsWith("2D", StringComparison.Ordinal) ? "float3" : "float2";
            if (IsGodotShape(type))
                return name == "Position" ? ("Godot.ShapePositionOf", "Godot.SetShapePosition", vector) : ((string, string, string)?)null;
            if (GodotHeldShape(m.Expression, of) == null)
                return null;
            return name switch
            {
                "Size" => ("Godot.SizeOf", "Godot.SetShapeSize", vector),
                "Radius" => ("Godot.RadiusOf", "Godot.SetShapeRadius", "float"),
                "Height" => ("Godot.HeightOf", "Godot.SetShapeHeight", "float"),
                "A" => ("Godot.EndAOf", "Godot.SetShapeEndA", "float2"),
                "B" => ("Godot.EndBOf", "Godot.SetShapeEndB", "float2"),
                _ => ((string, string, string)?)null,
            };
        }

        string GodotShapeEntity(MemberAccessExpressionSyntax m) => IsGodotShape(model.GetTypeInfo(m.Expression).Type) ? EntityText(m.Expression) : GodotShapeOf(m.Expression);

        // `box.Size`, read; null for what isn't a node's Shape's
        string GodotShapeSizeRead(ExpressionSyntax at)
        {
            if (!IsGodotHost || code == null || !(at is MemberAccessExpressionSyntax m) || GodotHeldShape(m.Expression, model) == null)
                return null;
            if (!(GodotShapeSize(m, model) is (string get, _, _)))
                return RefuseAt(m, "PGC0012", $"`{m.Name}` of a {model.GetTypeInfo(m.Expression).Type.Name} isn't part of the match: simulated code reads and sets the `Size` of a box or a rectangle, the `Radius` of a sphere, a circle, a capsule or a cylinder, the `Height` of the last two, and a segment's `A` and `B`.");
            return IsWritten(m) ? RefuseAt(m, "PGC0012", $"Set `{m}` in its own statement: `{m} = ...;`") : get + "(" + TheWorld(m) + ", " + GodotShapeEntity(m) + ")";
        }

        // `box.Size = v;`, `Deck.Position += v;`, `ball.Radius++;`, each a statement of its own. Null for any other
        string GodotShapeSizeSet(ExpressionSyntax written)
        {
            var target = written is AssignmentExpressionSyntax a ? a.Left
                : written is PostfixUnaryExpressionSyntax post && (post.IsKind(SyntaxKind.PostIncrementExpression) || post.IsKind(SyntaxKind.PostDecrementExpression)) ? post.Operand
                : written is PrefixUnaryExpressionSyntax pre && (pre.IsKind(SyntaxKind.PreIncrementExpression) || pre.IsKind(SyntaxKind.PreDecrementExpression)) ? pre.Operand : null;
            if (!IsGodotHost || code == null || target == null || !(Strip(target) is MemberAccessExpressionSyntax m) || !(GodotShapeSize(m, model) is (string get, string set, string type)))
                return null;
            if (ParallelEditRefused(written, "Godot.CollisionShape"))
                return "";
            return MemberSet(written, m, () => get, () => set, type, GodotShapeEntity(m));
        }

        // The facts of a node's Shape named, or a member of one. False for a Shape the code made
        static bool GodotLearnHeldShape(Facts f, SyntaxNode node)
        {
            if (!(node is MemberAccessExpressionSyntax m) || GodotHeldShape(m.Expression, f.Model) == null)
                return false;
            f.World = Max(f.World, IsWritten(m) ? Access.Write : Access.Read);
            return true;
        }

        // A shape's member read. A write that is no statement of its own ends here too
        string GodotShapeMember(ExpressionSyntax m, string name, ITypeSymbol of, string shape)
        {
            if (name == "Position" && !IsWritten(m))
                return "Godot.ShapePositionOf(" + TheWorld(m) + ", " + shape + ")";
            if (name != "Disabled" && name != "Position")
                return GodotShapeUnknown(m, name, of.Name);
            return IsWritten(m)
                ? RefuseAt(m, "PGC0012", $"Set `{m}` whole, in a statement of its own: `{m} = {(name == "Position" ? "..." : "true")};`.")
                : TheWorld(m) + ".Get<Godot.CollisionShape>(" + shape + ").disabled";
        }

        // `Deck.Disabled = value;`. Null for any other assignment
        string GodotShapeAssignment(AssignmentExpressionSyntax a)
        {
            if (GodotShapeSizeSet(a) is string sized)
                return sized;
            if (!IsGodotHost || code == null || !(Strip(a.Left) is MemberAccessExpressionSyntax left) || !IsGodotShape(model.GetTypeInfo(left.Expression).Type))
                return null;
            var of = model.GetTypeInfo(left.Expression).Type;
            string name = left.Name.Identifier.ValueText;
            if (name == "Shape")
                return RefuseAt(a, "PGC0012", $"Simulated code can't give a {of.Name} another `Shape`. Set the size of the one it has (`((BoxShape3D){left}).Size = ...;`), or give the body two shapes and swap which one is disabled.");
            if (name == "Disabled" && !a.IsKind(SyntaxKind.SimpleAssignmentExpression)) // `Deck.Disabled |= hit;`
                return ParallelEditRefused(a, "Godot.CollisionShape") ? "" : MemberSet(a, left, () => "Godot.DisabledOf", () => "Godot.DisableShape", "bool", EntityText(left.Expression));
            if (name != "Disabled" || !IsStatementOfItsOwn(a))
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
