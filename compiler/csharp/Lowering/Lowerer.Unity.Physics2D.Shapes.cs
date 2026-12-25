// Unity's 2D questions of a collider's shape in simulated code: `OverlapPoint` of a Collider2D and a Rigidbody2D (whether
// a point is in it), `ClosestPoint` of the two and of Physics2D (the point of it nearest a point), and `Distance` of the
// two and of Physics2D (how far two colliders are: a ColliderDistance2D). Each asks the Box2D package's world as the
// last step left it, as Unity's ask its own (box2d.purr: Physics.Contains, ClosestPoint and Distance). A body's asks
// every collider it has, a collider's its own shapes. ClosestPoint and Distance grow polygons and edges by Unity's
// Default Contact Offset, 0.01, as Unity's own do, and OverlapPoint has no skin, as Unity's has none.
// A ColliderDistance2D is the package's Separation. A method that asks is handed the
// package's Physics, as one that queries is (Unity.Physics2D.Queries), and runs before the step. The forms that ask of
// a collider somewhere else (`Distance(thisPosition, thisAngle, collider, position, angle)`) are refused with what to
// write.

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // The questions of a shape, of a Rigidbody2D, a Collider2D and Physics2D (whose OverlapPoint is a query of every
        // collider, Unity.Physics2D.Queries)
        static readonly HashSet<string> Shapes2D = new HashSet<string>(StringComparer.Ordinal) { "OverlapPoint", "ClosestPoint", "Distance" };

        static bool IsShapeQuery2D(IMethodSymbol method) =>
            method != null && Shapes2D.Contains(method.Name)
            && (IsRigidbody2D(method.ContainingType) || IsCollider2DItself(method.ContainingType) || IsUnityPhysics2D(method.ContainingType) && method.Name != "OverlapPoint");

        static bool IsColliderDistance2D(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "ColliderDistance2D" && IsUnity(n);

        // Unity's Default Contact Offset (Project Settings > Physics 2D), its skin on polygons and edges, which its
        // ClosestPoint and Distance measure from, and where its casts say a shape met another
        const string Skin2D = "0.01";

        // The members of a ColliderDistance2D, the package's Separation's
        static readonly Dictionary<string, string> ColliderDistance2DFields = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["distance"] = "distance", ["pointA"] = "pointA", ["pointB"] = "pointB", ["normal"] = "normal", ["isOverlapped"] = "overlapped", ["isValid"] = "valid",
        };

        // ---- Calls ----

        // `collider.OverlapPoint(point)`, `rb.ClosestPoint(point)`, `Physics2D.Distance(a, b)`: what the package's world says
        // of it. Null for any other call
        string ShapeQuery2D(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!IsShapeQuery2D(method))
                return null;
            var owner = method.ContainingType;
            string key = owner.Name + "." + method.Name;
            bool statics = IsUnityPhysics2D(owner);
            var parameters = method.Parameters;
            if (method.Name == "Distance" && parameters.Any(p => p.Type.SpecialType == SpecialType.System_Single))
                return RefuseAt(call, "PCS0533", $"`{key}` can't take positions and angles in simulated code yet. Use `{(statics ? "Physics2D.Distance(colliderA, colliderB)" : "Distance(collider)")}`.");
            var arguments = call.ArgumentList.Arguments;
            ExpressionSyntax given(int at) => at < parameters.Length ? arguments.FirstOrDefault(a => SymbolEqualityComparer.Default.Equals(ParameterOf(a, method), parameters[at]))?.Expression : null;
            if (code == null)
                return RefuseAt(call, "PCS0521", $"`{key}` can't be called here. Call it inside a method, not in a property, operator or constant.");
            // Who is asked: a body, or a collider; Physics2D's ClosestPoint names it after the point, its Distance first
            int named = method.Name == "ClosestPoint" ? 1 : 0;
            var asker = statics ? given(named) : ReceiverOf(call);
            bool body = IsRigidbody2D(statics ? parameters[named].Type : owner);
            string who;
            if (body)
            {
                who = Rigidbody2DOn(asker, call);
                if (who == null)
                    return "default";
            }
            else
            {
                if (asker == null)
                    return RefuseAt(call, "PCS0533", $"Call `{key}` on a collider: `collider.{method.Name}(...)`.");
                who = Expression(asker);
            }
            string physics = code.Physics2DName;
            switch (method.Name)
            {
                case "OverlapPoint":
                    return physics + ".Contains(" + who + ", " + Expression(given(0)) + ")";
                case "ClosestPoint":
                    return physics + ".ClosestPoint(" + who + ", " + Expression(given(0)) + ", " + Skin2D + ")";
            }
            return physics + ".Distance(" + who + ", " + Expression(given(statics ? 1 : 0)) + ", " + Skin2D + ")";
        }

        // ---- ColliderDistance2D ----

        // What a member of a ColliderDistance2D is, read. Null for any other
        string ColliderDistance2DMember(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            if (!IsColliderDistance2D(symbol.ContainingType))
                return null;
            string key = "ColliderDistance2D." + symbol.Name;
            if (!ColliderDistance2DFields.TryGetValue(symbol.Name, out var field))
                return RefuseAt(m, "PCS0533", $"`{key}` has no simulated version.");
            if (IsWritten(m))
                return RefuseAt(m, "PCS0533", $"`{key}` is read-only. Copy it to a local first.");
            return Operand(m.Expression) + "." + field;
        }

        // `new ColliderDistance2D()`: one with nothing in it, as Unity's (not valid). Null for any other type
        string ColliderDistance2DCreation(BaseObjectCreationExpressionSyntax creation, INamedTypeSymbol type)
        {
            if (!IsColliderDistance2D(type))
                return null;
            if (creation.Initializer != null)
                return RefuseAt(creation.Initializer, "PCS0141", "A ColliderDistance2D's fields are read-only. Store your own values instead.");
            return "Box2D.Separation { }";
        }
    }
}
