// A RayCast3D or a RayCast2D that a Godot .NET game's simulated C# asks: `Ground.IsColliding()`, `Ground` a [Export] field
// that holds one, or `GetNode<RayCast3D>("Ground")` (Lowerer.Godot.Shapes.cs finds both a shape and a ray by a path).
// GDScript's do the same (godot/addons/purr/build/purr_lower_ray.gd): one that code names is an entity of the match, under
// what its node is under, with a Godot.RayCast (packages/godot/rays.purr); any other stays this machine's.

using System;
using System.Collections.Generic;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        static bool IsGodotRay(ITypeSymbol type) => type?.Name is "RayCast3D" or "RayCast2D" && IsGodot(type);

        // What code reads and sets of one: the component's field
        static readonly Dictionary<string, string> GodotRaySettings = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["Enabled"] = "enabled", ["TargetPosition"] = "target", ["CollisionMask"] = "mask", ["ExcludeParent"] = "excludeParent",
            ["CollideWithAreas"] = "areas", ["CollideWithBodies"] = "bodies", ["HitFromInside"] = "inside",
        };

        // What it met: what reads it
        static readonly Dictionary<string, string> GodotRayMet = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["IsColliding"] = "Godot.RayOf({0}, {1}).met", ["GetCollisionPoint"] = "Godot.RayOf({0}, {1}).point",
            ["GetCollisionNormal"] = "Godot.RayOf({0}, {1}).normal", ["GetCollider"] = "Godot.ColliderOf({0}, {1})",
        };

        const string GodotRayHas = "Simulated code can call `ForceRaycastUpdate()`, `IsColliding()`, `GetCollisionPoint()`, `GetCollisionNormal()` and `GetCollider()`, and set `Enabled`, `TargetPosition`, `CollisionMask`, `ExcludeParent`, `CollideWithAreas`, `CollideWithBodies` and `HitFromInside`.";

        string GodotRayUnknown(SyntaxNode at, string name) =>
            RefuseAt(at, "PGC0013", $"`{name}` of a RayCast isn't part of the match. {GodotRayHas}"
                + (name.Contains("Exception") ? " To pass a body by, give it a collision layer that the ray's `CollisionMask` leaves out." : ""));

        // The facts of a ray's own member named. False for any other, and for what any node has (its place)
        static bool GodotLearnRay(Facts f, SyntaxNode node, ISymbol symbol, ExpressionSyntax receiver)
        {
            if (receiver == null || !IsGodotRay(symbol.ContainingType))
                return false;
            f.World = Max(f.World, IsWritten(node) ? Access.Write : Access.Read);
            return true;
        }

        // ...or a method of one called. One that looks at once is told where the code has put its own node, which the World
        // doesn't have until the method is done
        bool GodotLearnRayCall(Facts f, IMethodSymbol method, ExpressionSyntax receiver, SyntaxNode at)
        {
            if (receiver == null || !IsGodotRay(method.ContainingType))
                return false;
            if (method.Name != "ForceRaycastUpdate")
            {
                f.World = Max(f.World, Access.Read);
                return true;
            }
            f.World = Access.Write;
            if (method.ContainingType.Name == "RayCast2D") Raise(ref f.Physics2D, Access.Read);
            else Raise(ref f.Physics, Access.Read);
            if (f.Identity == null || GodotIsComponent(f.Identity))
                return true;
            f.Entity = true;
            if (IsGodot3DBody(f.Identity)) f.GodotBody3D = Max(f.GodotBody3D, Access.Read);
            else if (IsGodot2DBody(f.Identity)) f.GodotBody2D = Max(f.GodotBody2D, Access.Read);
            else if (!f.Entry) // A method the simulation runs has its own Transform where it, or one it calls, sets it
            {
                f.Transform = Max(f.Transform, Access.Read);
                godotPlaces.Add((f.Identity, f, at));
            }
            return true;
        }

        // A SimulatedComponent, whose entity is the node's that it's on
        static bool GodotIsComponent(ITypeSymbol type)
        {
            for (var t = type; t != null; t = t.BaseType)
                if (t.Name == "SimulatedComponent" && IsGodotNodeBase(t))
                    return true;
            return false;
        }

        // A ray's own member read. A write that is no statement of its own ends here too. Null for what any node has
        string GodotRayMember(ExpressionSyntax m, ISymbol symbol, string ray)
        {
            if (!IsGodotRay(symbol.ContainingType))
                return null;
            if (!GodotRaySettings.TryGetValue(symbol.Name, out string field))
                return GodotRayUnknown(m, symbol.Name);
            if (IsWritten(m))
                return RefuseAt(m, "PGC0013", $"Set `{m}` in its own statement: `{m} = ...;`");
            string read = "Godot.RayOf(" + TheWorld(m) + ", " + ray + ")." + field;
            return field == "mask" ? "int(" + read + ")" : read;
        }

        // A ray's own method. Null for one any node has
        string GodotRayCall(InvocationExpressionSyntax call, IMethodSymbol method, ExpressionSyntax receiver)
        {
            if (!IsGodotRay(method.ContainingType))
                return null;
            if (GodotRayMet.TryGetValue(method.Name, out string read))
                return string.Format(read, TheWorld(call), EntityText(receiver));
            if (method.Name != "ForceRaycastUpdate")
                return GodotRayUnknown(call, method.Name + "()");
            if (ParallelEditRefused(call, "Godot.RayCast"))
                return "";
            bool body = code.GodotBody3D != Access.None || code.GodotBody2D != Access.None;
            string own = code.Identity == null && !code.HasThis || code.Identity != null && GodotIsComponent(code.Identity) || !body && code.Transform == Access.None
                ? "" : ", " + OwnEntity(call) + ", " + (body ? "body" : code.TransformName);
            return "Godot.UpdateRay(" + TheWorld(call) + ", " + (method.ContainingType.Name == "RayCast2D" ? code.Physics2DName : code.PhysicsName) + ", " + EntityText(receiver) + own + ")";
        }

        // `Ground.TargetPosition = v;`, `Ground.CollisionMask |= 4;`, each a statement of its own. False for any other assignment
        bool GodotRayWritten(AssignmentExpressionSyntax a, SyntaxNode at, int depth)
        {
            if (!(Strip(a.Left) is MemberAccessExpressionSyntax m) || !(model.GetSymbolInfo(m).Symbol is IPropertySymbol set) || !IsGodotRay(set.ContainingType))
                return false;
            string op = a.OperatorToken.Text;
            string line = null;
            if (!GodotRaySettings.TryGetValue(set.Name, out string field))
                line = GodotRayUnknown(m, set.Name) + ";";
            else if (field == "mask" ? !(op is "=" or "|=" or "&=" or "^=") : field != "target" && op != "=")
                line = RefuseAt(a, "PGC0013", $"Set all of `{m}` at once: `{m} = ...;`") + ";";
            if (line == null)
            {
                if (ParallelEditRefused(a, "Godot.RayCast"))
                    return true;
                string ray = EntityText(m.Expression), world = TheWorld(a);
                if (field == "enabled")
                    line = $"Godot.EnableRay({world}, {ray}, {Expression(a.Right)});";
                else
                {
                    string edit = Fresh("purrEd"), change = $"{edit}.{field} {op} {(field == "mask" ? "" : Expression(a.Right))}";
                    if (field == "mask")
                    {
                        string bits = GodotQueryMask(a.Right);
                        change = $"{edit}.mask = " + (op == "=" ? bits : $"{edit}.mask {op.TrimEnd('=')} ({bits})");
                    }
                    line = $"{world}.Edit<Godot.RayCast>({ray}, {edit}) {{ {change}; }}";
                }
            }
            From(at);
            Line(depth, line);
            return true;
        }

        // `Ground.IsColliding()` in this machine's own code: Godot's local physics answers it, not the match
        bool GodotRayRead(ExpressionSyntax receiver, CachedModel m)
        {
            receiver = Strip(receiver);
            if (receiver is InvocationExpressionSyntax search)
                return m.GetSymbolInfo(search).Symbol is IMethodSymbol by && IsGodotShapeSearch(by) && GodotShapeFound(search, m) != null;
            if (receiver is ElementAccessExpressionSyntax element)
                receiver = Strip(element.Expression);
            var held = m.GetSymbolInfo(receiver).Symbol;
            return held is IFieldSymbol or IPropertySymbol && !held.IsStatic && IsIdentity(held.ContainingType) && FieldKind(held) == "state";
        }
    }
}
