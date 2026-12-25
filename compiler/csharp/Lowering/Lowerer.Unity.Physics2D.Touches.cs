// Unity's 2D touch questions in simulated code: `IsTouching`, `IsTouchingLayers` and `GetContacts` of a Rigidbody2D, of
// a Collider2D and of Physics2D, the ground check of every 2D platformer tutorial (`rb.IsTouchingLayers(groundLayers)`)
// and its family. Each asks the Box2D package's world as the last step left it, as Unity's ask its own: what touches a
// collider or a body (Physics.Touches: a shape with points, or a trigger from either side, each with its layers) and
// where (Physics.Touching: a trigger's touch has no points, as in Unity). `GetContacts` fills the caller's array up to
// its length, or makes the caller's list what it found, and gives how many, as Unity's; the array or the list is the
// caller's own (`mut`, Collections.Methods, CollectionArgumentChanged). A method that asks is handed the package's
// Physics, as one that queries is (Unity.Physics2D.Queries), and runs before the step. A form with a ContactFilter2D
// keeps the touches the filter keeps: a trigger's where it keeps triggers, by the other's layer, and by the normal of a
// touch's points (Unity.Physics2D.Filters).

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
        // The touch questions, of a Rigidbody2D, a Collider2D and Physics2D
        static readonly HashSet<string> Touches2D = new HashSet<string>(StringComparer.Ordinal) { "IsTouching", "IsTouchingLayers", "GetContacts" };

        // ...and what overlaps a collider or a body where it is (Overlap, and OverlapCollider, its name before Unity 6)
        static readonly HashSet<string> Overlaps2D = new HashSet<string>(StringComparer.Ordinal) { "Overlap", "OverlapCollider" };

        static bool IsTouchQuery2D(IMethodSymbol method) =>
            method != null && (Touches2D.Contains(method.Name) || Overlaps2D.Contains(method.Name) && !IsUnityPhysics2DOverlap(method))
            && (IsRigidbody2D(method.ContainingType) || IsUnityPhysics2D(method.ContainingType) || IsCollider2DItself(method.ContainingType));

        // Physics2D has OverlapCollider of a collider, and no Overlap
        static bool IsUnityPhysics2DOverlap(IMethodSymbol method) => IsUnityPhysics2D(method.ContainingType) && method.Name != "OverlapCollider";

        // An Overlap from a place and an angle, of the collider somewhere else, which is refused
        static bool OverlapsElsewhere2D(IMethodSymbol method) =>
            Overlaps2D.Contains(method.Name) && method.Parameters.Any(p => p.Type.Name == "Vector2");

        // An array or a list a 2D question of Unity's fills, the caller's: GetContacts', Overlap's and a collider's and
        // a body's casts' (CollectionArgumentChanged; Unity.Physics2D.Casts), but a cast or an overlap from somewhere
        // else, which is refused
        static bool Fills2D(IMethodSymbol method, int at) =>
            ((method.Name == "GetContacts" || Overlaps2D.Contains(method.Name) && !OverlapsElsewhere2D(method)) && IsTouchQuery2D(method)
                || IsCastQuery2D(method) && !CastsElsewhere2D(method)) && at >= 0 && at < method.Parameters.Length
            && IsBuffer2D(method.Parameters[at].Type);

        static bool IsBuffer2D(ITypeSymbol type) => type is IArrayTypeSymbol || type is INamedTypeSymbol n && n.IsGenericType && n.Name == "List";

        // ---- What a method's facts take of it ----

        // A touch question, a question of a shape (Unity.Physics2D.Shapes) and a cast of one (.Casts), reads the package's
        // world. True for a
        // Collider2D's and Physics2D's, which are nothing else of the method's; a Rigidbody2D's body is Rigidbody2DFacts',
        // and the body Physics2D's is handed (`Physics2D.GetContacts(GetComponent<Rigidbody2D>(), contacts)`,
        // `Physics2D.ClosestPoint(point, rb)`) is read as a body's own call reads it
        bool TouchQueryFacts2D(Facts f, ExpressionSyntax node, ISymbol symbol)
        {
            if (!(symbol is IMethodSymbol method) || !IsTouchQuery2D(method) && !IsShapeQuery2D(method) && !IsCastQuery2D(method))
                return false;
            Raise(ref f.Physics2D, Access.Read);
            if (IsRigidbody2D(method.ContainingType))
                return false;
            var handed = method.Parameters.FirstOrDefault(p => IsRigidbody2D(p.Type));
            if (IsUnityPhysics2D(method.ContainingType) && handed != null
                && (node.Parent as InvocationExpressionSyntax ?? node) is InvocationExpressionSyntax call
                && call.ArgumentList.Arguments.FirstOrDefault(a => SymbolEqualityComparer.Default.Equals(ParameterOf(a, method), handed)) is ArgumentSyntax given)
            {
                var asker = given.Expression;
                if (BoundOf(asker, f) is Bound bound)
                    bound.Use = Max(bound.Use, Access.Read);
                else if (HeldOf(asker, f) is Held held && held.Kind == Hold.Reference)
                    Reached(f, held, Access.Read);
            }
            return true;
        }

        // ---- Calls ----

        // `rb.IsTouching(collider)`, `collider.IsTouchingLayers(mask)`, `Physics2D.GetContacts(collider, contacts)`: what
        // the package's world says of it. Null for any other call
        string TouchQuery2D(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            // OverlapPoint, ClosestPoint and Distance of a collider's shape (Unity.Physics2D.Shapes)
            if (ShapeQuery2D(call, method) is string shape)
                return shape;
            // Cast and Raycast of a collider, Cast of a body (Unity.Physics2D.Casts)
            if (CastQuery2D(call, method) is string cast)
                return cast;
            if (!IsTouchQuery2D(method))
                return null;
            var owner = method.ContainingType;
            string key = owner.Name + "." + method.Name;
            var parameters = method.Parameters;
            var arguments = call.ArgumentList.Arguments;
            // Each parameter's argument, named or in its place; none where it is left to its default
            ExpressionSyntax given(int at) => at < parameters.Length ? arguments.FirstOrDefault(a => SymbolEqualityComparer.Default.Equals(ParameterOf(a, method), parameters[at]))?.Expression : null;
            if (code == null)
                return RefuseAt(call, "PCS0521", $"`{key}` can't be called here. Call it inside a method, not in a property, operator or constant.");
            // Who asks: a body, or a collider; Physics2D's names it first
            bool statics = IsUnityPhysics2D(owner);
            var asker = statics ? given(0) : ReceiverOf(call);
            int next = statics ? 1 : 0;
            bool body = statics ? IsRigidbody2D(parameters[0].Type) : IsRigidbody2D(owner);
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
            // Overlap: the colliders that overlap it where it is, those a ContactFilter2D keeps where one is given
            if (Overlaps2D.Contains(method.Name))
            {
                if (OverlapsElsewhere2D(method))
                    return RefuseAt(call, "PCS0533", $"`{key}` can't take a position and angle in simulated code yet. Use `Overlap(filter, results)`.");
                int into = Array.FindLastIndex(parameters.ToArray(), p => IsBuffer2D(p.Type));
                string kept = ContactFilter2DArgument(call, method) ?? UnityNoFilter2D() + "()";
                return UnityOverlap2D(body) + "(" + physics + ", " + who + ", " + kept + ", " + Expression(given(into)) + ", "
                    + (parameters[into].Type is IArrayTypeSymbol ? "true" : "false") + ")";
            }
            // A ContactFilter2D: the touches it keeps, of the other collider where one is named (Unity.Physics2D.Filters)
            if (ContactFilter2DArgument(call, method) is string filter)
            {
                int named = Array.FindIndex(parameters.ToArray(), next, p => IsCollider2D(p.Type));
                string other = named >= 0 ? Expression(given(named)) : "default";
                if (method.Name == "IsTouching")
                    return (body ? UnityTouchFiltered2D("UnityBodyTouchingFiltered2D") : UnityTouchFiltered2D("UnityTouchingFiltered2D")) + "(" + physics + ", " + who + ", " + other + ", " + filter + ")";
                int at = Array.FindLastIndex(parameters.ToArray(), p => IsBuffer2D(p.Type));
                var kept = parameters[at].Type;
                bool keptPoints = IsContactPoint2D(kept is IArrayTypeSymbol k ? k.ElementType : ((INamedTypeSymbol)kept).TypeArguments[0]);
                string name = keptPoints ? (body ? "UnityBodyContactsFiltered2D" : "UnityContactsFiltered2D") : (body ? "UnityBodyCollidersFiltered2D" : "UnityCollidersFiltered2D");
                return UnityTouchFiltered2D(name) + "(" + physics + ", " + who + ", " + other + ", " + filter + ", " + Expression(given(at)) + ", " + (kept is IArrayTypeSymbol ? "true" : "false") + ")";
            }
            switch (method.Name)
            {
                case "IsTouching":
                    return (body ? UnityBodyTouching2D() : UnityTouching2D()) + "(" + physics + ", " + who + ", " + Expression(given(next)) + ")";
                case "IsTouchingLayers":
                    // Every layer where it says none, as Unity's (Physics2D.AllLayers)
                    string layers = given(next) is ExpressionSyntax mask ? Expression(mask) : "-1";
                    return (body ? UnityBodyTouchingLayers2D() : UnityTouchingLayers2D()) + "(" + physics + ", " + who + ", " + layers + ")";
            }
            // GetContacts: the points where it touches, or the colliders it touches, into the caller's array or list
            var buffer = parameters[next].Type;
            bool array = buffer is IArrayTypeSymbol;
            var element = buffer is IArrayTypeSymbol a ? a.ElementType : ((INamedTypeSymbol)buffer).TypeArguments[0];
            bool points = IsContactPoint2D(element);
            string helper = points ? (body ? UnityBodyContacts2D() : UnityContacts2DOf()) : (body ? UnityBodyColliders2D() : UnityColliders2DOf());
            return helper + "(" + physics + ", " + who + ", " + Expression(given(next)) + ", " + (array ? "true" : "false") + ")";
        }

        // ---- Helpers, written once into the output ----

        // The touch questions with a ContactFilter2D, of a collider and of a body (`$ASKER$` and `$asker$` in each text)
        static readonly Dictionary<string, (bool body, string text)> TouchesFiltered2D = new Dictionary<string, (bool, string)>(StringComparer.Ordinal)
        {
            ["UnityTouchingFiltered2D"] = (false, TouchingFiltered2DText),
            ["UnityBodyTouchingFiltered2D"] = (true, TouchingFiltered2DText),
            ["UnityContactsFiltered2D"] = (false, ContactsFiltered2DText),
            ["UnityBodyContactsFiltered2D"] = (true, ContactsFiltered2DText),
            ["UnityCollidersFiltered2D"] = (false, CollidersFiltered2DText),
            ["UnityBodyCollidersFiltered2D"] = (true, CollidersFiltered2DText),
        };

        const string TouchingFiltered2DText =
            "// Unity's IsTouching with a ContactFilter2D, of a $what$: whether it touches a collider the filter keeps (that one,\n" +
            "// where it names one), as the last step left them.\n" +
            "bool $name$(Box2D.Physics physics, $ASKER$, Entity other, UnityContactFilter2D filter)\n" +
            "{\n" +
            "    if (!physics.Touches($asker$, out var touches)) return false;\n" +
            "    physics.Touching($asker$, out var points);\n" +
            "    foreach (var touch in touches)\n" +
            "    {\n" +
            "        if ((other == default || touch.otherPart == other) && UnityFilterKeepsTouch2D(filter, touch, points)) return true;\n" +
            "    }\n" +
            "    return false;\n" +
            "}\n";

        const string ContactsFiltered2DText =
            "// Unity's GetContacts of a $what$'s points with a ContactFilter2D: where it touches what the filter keeps (that\n" +
            "// collider, where it names one), into the caller's array or list.\n" +
            "int $name$(Box2D.Physics physics, $ASKER$, Entity other, UnityContactFilter2D filter, mut List<UnityContactPoint2D> into, bool array)\n" +
            "{\n" +
            "    mut List<UnityContactPoint2D> found = [];\n" +
            "    physics.Touches($asker$, out var touches);\n" +
            "    if (physics.Touching($asker$, out var points))\n" +
            "    {\n" +
            "        foreach (var point in points)\n" +
            "        {\n" +
            "            if ((other == default || point.otherPart == other) && UnityFilterKeepsPoint2D(filter, point, touches)) found.Add(UnityContactPointOf2D(point));\n" +
            "        }\n" +
            "    }\n" +
            "    return UnityFillContacts2D(found, into, array);\n" +
            "}\n";

        const string CollidersFiltered2DText =
            "// Unity's GetContacts of the colliders a $what$ touches, with a ContactFilter2D: those the filter keeps, into the\n" +
            "// caller's array or list.\n" +
            "int $name$(Box2D.Physics physics, $ASKER$, Entity other, UnityContactFilter2D filter, mut List<Entity> into, bool array)\n" +
            "{\n" +
            "    physics.Touches($asker$, out var touches);\n" +
            "    physics.Touching($asker$, out var points);\n" +
            "    mut List<Box2D.Touch> kept = [];\n" +
            "    foreach (var touch in touches)\n" +
            "    {\n" +
            "        if ((other == default || touch.otherPart == other) && UnityFilterKeepsTouch2D(filter, touch, points)) kept.Add(touch);\n" +
            "    }\n" +
            "    return UnityFillColliders2D(kept, into, array);\n" +
            "}\n";

        string UnityTouchFiltered2D(string name)
        {
            var (body, text) = TouchesFiltered2D[name];
            if (text == ContactsFiltered2DText)
            {
                UnityFilterKeepsPoint2D();
                UnityFillContacts2D();
                UnityContactPointOf2D();
            }
            else
                UnityFilterKeepsTouch2D();
            if (text == CollidersFiltered2DText)
                UnityFillColliders2D();
            return Use(name, text.Replace("$name$", name).Replace("$what$", body ? "body" : "collider")
                .Replace("$ASKER$", body ? "Box2D.Body body" : "Entity collider").Replace("$asker$", body ? "body" : "collider"));
        }

        // Unity's Collider2D.Overlap and Rigidbody2D.Overlap: what overlaps or touches it, with Unity's skin, but none of
        // its own body's colliders, as the filter keeps them, into the caller's array or list
        string UnityOverlap2D(bool body)
        {
            UnityFilterKeepsOverlap2D();
            UnityFillColliders2D();
            string name = body ? "UnityBodyOverlap2D" : "UnityOverlap2D";
            return Use(name,
                "// Unity's " + (body ? "Rigidbody2D" : "Collider2D") + ".Overlap: the colliders that overlap the " + (body ? "body's colliders" : "collider") + " or touch " + (body ? "them" : "it") + " where " + (body ? "they are" : "it is") + ",\n" +
                "// a polygon's and an edge's outline with Unity's skin, but none of its own body's, those a ContactFilter2D keeps,\n" +
                "// into the caller's array or list.\n" +
                "int " + name + "(Box2D.Physics physics, " + (body ? "Box2D.Body body" : "Entity collider") + ", UnityContactFilter2D filter, mut List<Entity> into, bool array)\n" +
                "{\n" +
                "    physics.Overlaps(" + (body ? "body" : "collider") + ", out var found, " + Skin2D + ");\n" +
                "    mut List<Box2D.Touch> kept = [];\n" +
                "    foreach (var each in found)\n" +
                "    {\n" +
                "        if (UnityFilterKeepsOverlap2D(filter, each)) kept.Add(each);\n" +
                "    }\n" +
                "    return UnityFillColliders2D(kept, into, array);\n" +
                "}\n");
        }

        string UnityTouching2D() => Use("UnityTouching2D",
            "// Unity's Collider2D.IsTouching and Physics2D.IsTouching: whether a collider touches another, as the last step\n" +
            "// left them: with points, or one a trigger the other is in.\n" +
            "bool UnityTouching2D(Box2D.Physics physics, Entity collider, Entity other)\n" +
            "{\n" +
            "    if (other == default || !physics.Touches(collider, out var touches)) return false;\n" +
            "    foreach (var touch in touches)\n" +
            "    {\n" +
            "        if (touch.otherPart == other) return true;\n" +
            "    }\n" +
            "    return false;\n" +
            "}\n");

        string UnityBodyTouching2D() => Use("UnityBodyTouching2D",
            "// Unity's Rigidbody2D.IsTouching: whether any of a body's colliders touches the collider.\n" +
            "bool UnityBodyTouching2D(Box2D.Physics physics, Box2D.Body body, Entity other)\n" +
            "{\n" +
            "    if (other == default || !physics.Touches(body, out var touches)) return false;\n" +
            "    foreach (var touch in touches)\n" +
            "    {\n" +
            "        if (touch.otherPart == other) return true;\n" +
            "    }\n" +
            "    return false;\n" +
            "}\n");

        string UnityTouchingLayers2D() => Use("UnityTouchingLayers2D",
            "// Unity's Collider2D.IsTouchingLayers and Physics2D.IsTouchingLayers: whether a collider touches one on the\n" +
            "// layers (a trigger's included), as the last step left them.\n" +
            "bool UnityTouchingLayers2D(Box2D.Physics physics, Entity collider, int layers)\n" +
            "{\n" +
            "    if (!physics.Touches(collider, out var touches)) return false;\n" +
            "    foreach (var touch in touches)\n" +
            "    {\n" +
            "        if ((touch.layers & long(layers)) != 0) return true;\n" +
            "    }\n" +
            "    return false;\n" +
            "}\n");

        string UnityBodyTouchingLayers2D() => Use("UnityBodyTouchingLayers2D",
            "// Unity's Rigidbody2D.IsTouchingLayers: whether any of a body's colliders touches one on the layers.\n" +
            "bool UnityBodyTouchingLayers2D(Box2D.Physics physics, Box2D.Body body, int layers)\n" +
            "{\n" +
            "    if (!physics.Touches(body, out var touches)) return false;\n" +
            "    foreach (var touch in touches)\n" +
            "    {\n" +
            "        if ((touch.layers & long(layers)) != 0) return true;\n" +
            "    }\n" +
            "    return false;\n" +
            "}\n");

        string UnityFillContacts2D()
        {
            UnityContactPoint2DType();
            return Use("UnityFillContacts2D",
                "// How Unity's GetContacts fills the caller's: an array up to its length, a list made what was found; how\n" +
                "// many it holds.\n" +
                "int UnityFillContacts2D(List<UnityContactPoint2D> found, mut List<UnityContactPoint2D> into, bool array)\n" +
                "{\n" +
                "    if (!array)\n" +
                "    {\n" +
                "        into.Clear();\n" +
                "        foreach (var each in found) into.Add(each);\n" +
                "        return found.count;\n" +
                "    }\n" +
                "    int count = Math.Min(found.count, into.count);\n" +
                "    for (int i = 0; i < count; i++) into[i] = found[i];\n" +
                "    return count;\n" +
                "}\n");
        }

        string UnityFillColliders2D() => Use("UnityFillColliders2D",
            "// The same of colliders: each that touches, once, in the order the package gives them.\n" +
            "int UnityFillColliders2D(List<Box2D.Touch> touches, mut List<Entity> into, bool array)\n" +
            "{\n" +
            "    mut List<Entity> found = [];\n" +
            "    foreach (var touch in touches)\n" +
            "    {\n" +
            "        mut bool seen = false;\n" +
            "        foreach (var each in found) seen = seen || each == touch.otherPart;\n" +
            "        if (!seen) found.Add(touch.otherPart);\n" +
            "    }\n" +
            "    if (!array)\n" +
            "    {\n" +
            "        into.Clear();\n" +
            "        foreach (var each in found) into.Add(each);\n" +
            "        return found.count;\n" +
            "    }\n" +
            "    int count = Math.Min(found.count, into.count);\n" +
            "    for (int i = 0; i < count; i++) into[i] = found[i];\n" +
            "    return count;\n" +
            "}\n");

        string UnityContactPointOf2D()
        {
            UnityContactPoint2DType();
            return Use("UnityContactPointOf2D",
                "// A point the package gives as Unity's ContactPoint2D: `collider` the other's, `otherCollider` this one's.\n" +
                "UnityContactPoint2D UnityContactPointOf2D(Box2D.TouchPoint point)\n" +
                "{\n" +
                "    return UnityContactPoint2D { point = point.point, normal = point.normal, separation = point.separation, normalImpulse = point.impulse,\n" +
                "                                 collider = point.otherPart, otherCollider = point.part };\n" +
                "}\n");
        }

        string UnityContacts2DOf()
        {
            UnityFillContacts2D();
            UnityContactPointOf2D();
            return Use("UnityContacts2DOf",
                "// Unity's Collider2D.GetContacts and Physics2D.GetContacts of a collider's points: where it touches others, as\n" +
                "// the last step left them (a trigger's touch has none), into the caller's array or list.\n" +
                "int UnityContacts2DOf(Box2D.Physics physics, Entity collider, mut List<UnityContactPoint2D> into, bool array)\n" +
                "{\n" +
                "    mut List<UnityContactPoint2D> found = [];\n" +
                "    if (physics.Touching(collider, out var points))\n" +
                "    {\n" +
                "        foreach (var point in points) found.Add(UnityContactPointOf2D(point));\n" +
                "    }\n" +
                "    return UnityFillContacts2D(found, into, array);\n" +
                "}\n");
        }

        string UnityBodyContacts2D()
        {
            UnityFillContacts2D();
            UnityContactPointOf2D();
            return Use("UnityBodyContacts2D",
                "// Unity's Rigidbody2D.GetContacts and Physics2D.GetContacts of a body's points: where any of its colliders\n" +
                "// touches others.\n" +
                "int UnityBodyContacts2D(Box2D.Physics physics, Box2D.Body body, mut List<UnityContactPoint2D> into, bool array)\n" +
                "{\n" +
                "    mut List<UnityContactPoint2D> found = [];\n" +
                "    if (physics.Touching(body, out var points))\n" +
                "    {\n" +
                "        foreach (var point in points) found.Add(UnityContactPointOf2D(point));\n" +
                "    }\n" +
                "    return UnityFillContacts2D(found, into, array);\n" +
                "}\n");
        }

        string UnityColliders2DOf()
        {
            UnityFillColliders2D();
            return Use("UnityColliders2DOf",
                "// Unity's Collider2D.GetContacts and Physics2D.GetContacts of the colliders a collider touches (a trigger's\n" +
                "// included), into the caller's array or list.\n" +
                "int UnityColliders2DOf(Box2D.Physics physics, Entity collider, mut List<Entity> into, bool array)\n" +
                "{\n" +
                "    physics.Touches(collider, out var touches);\n" +
                "    return UnityFillColliders2D(touches, into, array);\n" +
                "}\n");
        }

        string UnityBodyColliders2D()
        {
            UnityFillColliders2D();
            return Use("UnityBodyColliders2D",
                "// Unity's Rigidbody2D.GetContacts and Physics2D.GetContacts of the colliders any of a body's touches.\n" +
                "int UnityBodyColliders2D(Box2D.Physics physics, Box2D.Body body, mut List<Entity> into, bool array)\n" +
                "{\n" +
                "    physics.Touches(body, out var touches);\n" +
                "    return UnityFillColliders2D(touches, into, array);\n" +
                "}\n");
        }
    }
}
