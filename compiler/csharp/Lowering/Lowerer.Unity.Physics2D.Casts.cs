// Unity's casts of a collider's own shape in simulated code: `Cast` of a Collider2D (its shapes moved along a direction
// from where they are, its body's other colliders passed over unless `ignoreSiblingColliders` is false) and of a
// Rigidbody2D (every collider it has), and `Raycast` of a Collider2D (a ray from the middle of its bounds, passing over
// itself alone). Each asks the Box2D package's world as the last step left it, as Unity's ask its own (box2d.purr:
// Physics.CastAll and RaycastAll of an entity and a body), meets triggers and every layer but where a ray's mask says,
// and fills the caller's array up to its length with the hits, nearest first, giving how many, as Unity's do; the array
// is the caller's own (`mut`, Collections.Methods, CollectionArgumentChanged). A hit is a RaycastHit2D as Physics2D's
// casts give one (Unity.Physics2D.Queries): its centroid the body's place moved along to where it met, its point the
// middle of where the faces meet (measured of Unity's), and its fraction the
// distance's share of the one asked, or the distance itself where none was (Unity's `Mathf.Infinity`). A method that
// asks is handed the package's Physics, as one that queries is, and runs before the step. A form with a ContactFilter2D
// meets triggers where it keeps them and the layers it keeps, and keeps the hits whose normal it keeps
// (Unity.Physics2D.Filters). The forms with a place and an angle, and with depths, are refused with what to write.

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // A collider's and a body's casts: `Cast` of each, `Raycast` of a collider (Physics2D's are its queries)
        static bool IsCastQuery2D(IMethodSymbol method) =>
            method != null && (method.Name == "Cast" && (IsRigidbody2D(method.ContainingType) || IsCollider2DItself(method.ContainingType))
                               || method.Name == "Raycast" && IsCollider2DItself(method.ContainingType));

        // ...whose form casts from a place and at an angle it is handed, which is refused
        static bool CastsElsewhere2D(IMethodSymbol method) => method.Parameters.Any(p => p.Name == "position" || p.Name == "angle");

        // ---- Calls ----

        // `collider.Cast(direction, hits, distance)`, `rb.Cast(direction, hits)`, `collider.Raycast(direction, hits,
        // distance, layerMask)`: how many hits the package's world gives, into the caller's array. Null for any other call
        string CastQuery2D(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!IsCastQuery2D(method))
                return null;
            var owner = method.ContainingType;
            string key = owner.Name + "." + method.Name;
            var parameters = method.Parameters;
            bool body = IsRigidbody2D(owner);
            bool ray = method.Name == "Raycast";
            string plain = ray ? "Raycast(direction, hits, distance, layerMask)" : body ? "Cast(direction, hits, distance)" : "Cast(direction, hits, distance, ignoreSiblingColliders)";
            if (CastsElsewhere2D(method))
                return RefuseAt(call, "PCS0533", $"`{key}` can't cast from another position or angle in simulated code yet. Use `{plain}`, which casts from where it is.");
            var arguments = call.ArgumentList.Arguments;
            var given = new Dictionary<string, ArgumentSyntax>(StringComparer.Ordinal);
            foreach (var argument in arguments)
                if (ParameterOf(argument, method) is IParameterSymbol p)
                    given[p.Name.ToLowerInvariant()] = argument;
            string arg(string name) => given.TryGetValue(name.ToLowerInvariant(), out var a) ? Expression(a.Expression) : null;
            if (code == null)
                return RefuseAt(call, "PCS0521", $"`{key}` can't be called here. Call it inside a method, not in a property, operator or constant.");
            foreach (var said in given)
                if (SaysDepth2D(said.Key, said.Value, model))
                    return RefuseAt(said.Value, "PCS0533", $"`{key}` can't filter by depth in simulated code yet. Use `Physics2D.Raycast(origin, direction, distance, layerMask, minDepth, maxDepth)`.");
            string who;
            if (body)
            {
                who = Rigidbody2DOn(ReceiverOf(call), call);
                if (who == null)
                    return "default";
            }
            else
            {
                if (ReceiverOf(call) is not ExpressionSyntax asker)
                    return RefuseAt(call, "PCS0533", $"Call `{key}` on a collider: `collider.{method.Name}(...)`.");
                who = Expression(asker);
            }
            // Unity's Mathf.Infinity where it says no distance, the largest float (Unity.Math, Infinity)
            string distance = arg("distance") ?? LargestFloat;
            string into = arg("results");
            string array = parameters.First(p => p.Name == "results").Type is IArrayTypeSymbol ? "true" : "false";
            string physics = code.Physics2DName;
            // A ContactFilter2D: what it keeps (Unity.Physics2D.Filters)
            if (ContactFilter2DArgument(call, method) is string filter)
            {
                if (ray)
                    return UnityColliderRaycastFiltered2D() + "(" + physics + ", " + who + ", " + arg("direction") + ", " + distance + ", " + filter + ", " + into + ", " + array + ")";
                if (body)
                    return UnityBodyCastFiltered2D() + "(" + physics + ", " + who + ", " + arg("direction") + ", " + distance + ", " + filter + ", " + into + ", " + array + ")";
                return UnityColliderCastFiltered2D() + "(" + physics + ", " + who + ", " + arg("direction") + ", " + distance + ", " + (arg("ignoreSiblingColliders") ?? "true") + ", " + filter + ", " + into
                       + ", " + array + ")";
            }
            if (ray)
                return UnityColliderRaycast2D() + "(" + physics + ", " + who + ", " + arg("direction") + ", " + distance + ", " + (arg("layerMask") ?? "-1") + ", " + into + ", " + array + ")";
            if (body)
                return UnityBodyCast2D() + "(" + physics + ", " + who + ", " + arg("direction") + ", " + distance + ", " + into + ", " + array + ")";
            return UnityColliderCast2D() + "(" + physics + ", " + who + ", " + arg("direction") + ", " + distance + ", " + (arg("ignoreSiblingColliders") ?? "true") + ", " + into + ", " + array + ")";
        }

        // ---- Helpers, written once into the output ----

        string UnityFillHits2D()
        {
            UnityRaycastHit2D();
            return Use("UnityFillHits2D",
                "// How Unity's casts of a collider fill the caller's: an array up to its length, a list made what was found;\n" +
                "// how many it holds.\n" +
                "int UnityFillHits2D(List<UnityRaycastHit2D> found, mut List<UnityRaycastHit2D> into, bool array)\n" +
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

        string UnityShapeHit2D()
        {
            UnityRaycastHit2D();
            return Use("UnityShapeHit2D",
                "// What the package's cast of a collider's or a body's own shapes met as Unity's RaycastHit2D: the centroid is\n" +
                "// the body's place moved along to where it met, and the fraction the share of the distance asked, or where that\n" +
                "// was none (Mathf.Infinity) the distance itself, as Unity's. A cast that starts in a collider meets it there, its\n" +
                "// normal against the way.\n" +
                "UnityRaycastHit2D UnityShapeHit2D(Box2D.RayHit met, float2 from, float2 along, float reach, float distance)\n" +
                "{\n" +
                "    float gone = met.fraction * reach;\n" +
                "    mut var hit = UnityRaycastHit2D { entity = met.entity, part = met.part, point = met.point, normal = met.normal, centroid = from + along * gone, distance = gone,\n" +
                "                                      fraction = distance < " + LargestFloat + " ? gone / distance : gone };\n" +
                "    if (met.fraction == 0) hit.normal = -along;\n" +
                "    return hit;\n" +
                "}\n");
        }

        string UnityColliderCast2D()
        {
            UnityFillHits2D();
            UnityShapeHit2D();
            UnityQuery2D("UnityQueryAlong2D");
            UnityQuery2D("UnityQueryFilter2D");
            return Use("UnityColliderCast2D",
                "// Unity's Collider2D.Cast: every collider a collider's shapes meet moved `distance` along `direction` from where\n" +
                "// they are, nearest first, its body's others passed over where `ignoreSiblings`, into the caller's array.\n" +
                "int UnityColliderCast2D(Box2D.Physics physics, Entity collider, float2 direction, float distance, bool ignoreSiblings, mut List<UnityRaycastHit2D> into,\n" +
                "                        bool array)\n" +
                "{\n" +
                "    mut List<UnityRaycastHit2D> found = [];\n" +
                "    if (UnityQueryAlong2D(direction, distance, out var along, out var reach)\n" +
                "        && physics.CastAll(collider, along * reach, out var met, !ignoreSiblings, true, UnityQueryFilter2D(-1), " + Skin2D + "))\n" +
                "    {\n" +
                "        var from = physics.PlaceOf(collider);\n" +
                "        foreach (var each in met) found.Add(UnityShapeHit2D(each, from, along, reach, distance));\n" +
                "    }\n" +
                "    return UnityFillHits2D(found, into, array);\n" +
                "}\n");
        }

        string UnityBodyCast2D()
        {
            UnityFillHits2D();
            UnityShapeHit2D();
            UnityQuery2D("UnityQueryAlong2D");
            UnityQuery2D("UnityQueryFilter2D");
            return Use("UnityBodyCast2D",
                "// Unity's Rigidbody2D.Cast: every collider a body's colliders meet moved `distance` along `direction`, nearest\n" +
                "// first, into the caller's array.\n" +
                "int UnityBodyCast2D(Box2D.Physics physics, Box2D.Body body, float2 direction, float distance, mut List<UnityRaycastHit2D> into, bool array)\n" +
                "{\n" +
                "    mut List<UnityRaycastHit2D> found = [];\n" +
                "    if (UnityQueryAlong2D(direction, distance, out var along, out var reach)\n" +
                "        && physics.CastAll(body, along * reach, out var met, true, UnityQueryFilter2D(-1), " + Skin2D + "))\n" +
                "    {\n" +
                "        var from = physics.PlaceOf(body);\n" +
                "        foreach (var each in met) found.Add(UnityShapeHit2D(each, from, along, reach, distance));\n" +
                "    }\n" +
                "    return UnityFillHits2D(found, into, array);\n" +
                "}\n");
        }

        string UnityColliderCastFiltered2D()
        {
            UnityFillHits2D();
            UnityShapeHit2D();
            UnityFilterKeepsHit2D();
            UnityQuery2D("UnityQueryAlong2D");
            UnityQuery2D("UnityQueryFilter2D");
            return Use("UnityColliderCastFiltered2D",
                "// Unity's Collider2D.Cast with a ContactFilter2D: the same, of the colliders the filter keeps.\n" +
                "int UnityColliderCastFiltered2D(Box2D.Physics physics, Entity collider, float2 direction, float distance, bool ignoreSiblings, UnityContactFilter2D filter,\n" +
                "                                mut List<UnityRaycastHit2D> into, bool array)\n" +
                "{\n" +
                "    mut List<UnityRaycastHit2D> found = [];\n" +
                "    if (UnityQueryAlong2D(direction, distance, out var along, out var reach)\n" +
                "        && physics.CastAll(collider, along * reach, out var met, !ignoreSiblings, filter.useTriggers, UnityQueryFilter2D(filter.useLayerMask ? filter.layerMask : -1), " + Skin2D + "))\n" +
                "    {\n" +
                "        var from = physics.PlaceOf(collider);\n" +
                "        foreach (var each in met)\n" +
                "        {\n" +
                "            var hit = UnityShapeHit2D(each, from, along, reach, distance);\n" +
                "            if (UnityFilterKeepsHit2D(filter, hit)) found.Add(hit);\n" +
                "        }\n" +
                "    }\n" +
                "    return UnityFillHits2D(found, into, array);\n" +
                "}\n");
        }

        string UnityBodyCastFiltered2D()
        {
            UnityFillHits2D();
            UnityShapeHit2D();
            UnityFilterKeepsHit2D();
            UnityQuery2D("UnityQueryAlong2D");
            UnityQuery2D("UnityQueryFilter2D");
            return Use("UnityBodyCastFiltered2D",
                "// Unity's Rigidbody2D.Cast with a ContactFilter2D, the kinematic controller's of Unity's tutorials: the same, of\n" +
                "// the colliders the filter keeps.\n" +
                "int UnityBodyCastFiltered2D(Box2D.Physics physics, Box2D.Body body, float2 direction, float distance, UnityContactFilter2D filter, mut List<UnityRaycastHit2D> into,\n" +
                "                            bool array)\n" +
                "{\n" +
                "    mut List<UnityRaycastHit2D> found = [];\n" +
                "    if (UnityQueryAlong2D(direction, distance, out var along, out var reach)\n" +
                "        && physics.CastAll(body, along * reach, out var met, filter.useTriggers, UnityQueryFilter2D(filter.useLayerMask ? filter.layerMask : -1), " + Skin2D + "))\n" +
                "    {\n" +
                "        var from = physics.PlaceOf(body);\n" +
                "        foreach (var each in met)\n" +
                "        {\n" +
                "            var hit = UnityShapeHit2D(each, from, along, reach, distance);\n" +
                "            if (UnityFilterKeepsHit2D(filter, hit)) found.Add(hit);\n" +
                "        }\n" +
                "    }\n" +
                "    return UnityFillHits2D(found, into, array);\n" +
                "}\n");
        }

        string UnityColliderRaycastFiltered2D()
        {
            UnityFillHits2D();
            UnityFilterKeepsHit2D();
            UnityQuery2D("UnityQueryAlong2D");
            UnityQuery2D("UnityQueryFilter2D");
            UnityQuery2D("UnityRayHit2D");
            return Use("UnityColliderRaycastFiltered2D",
                "// Unity's Collider2D.Raycast with a ContactFilter2D: the same, of the colliders the filter keeps.\n" +
                "int UnityColliderRaycastFiltered2D(Box2D.Physics physics, Entity collider, float2 direction, float distance, UnityContactFilter2D filter,\n" +
                "                                   mut List<UnityRaycastHit2D> into, bool array)\n" +
                "{\n" +
                "    mut List<UnityRaycastHit2D> found = [];\n" +
                "    if (UnityQueryAlong2D(direction, distance, out var along, out var reach)\n" +
                "        && physics.RaycastAll(collider, along * reach, out var met, filter.useTriggers, UnityQueryFilter2D(filter.useLayerMask ? filter.layerMask : -1)))\n" +
                "    {\n" +
                "        var from = physics.MiddleOf(collider);\n" +
                "        foreach (var each in met)\n" +
                "        {\n" +
                "            mut var hit = UnityRayHit2D(each, from, along, reach);\n" +
                "            hit.fraction = distance < " + LargestFloat + " ? hit.distance / distance : hit.distance;\n" +
                "            if (UnityFilterKeepsHit2D(filter, hit)) found.Add(hit);\n" +
                "        }\n" +
                "    }\n" +
                "    return UnityFillHits2D(found, into, array);\n" +
                "}\n");
        }

        string UnityColliderRaycast2D()
        {
            UnityFillHits2D();
            UnityQuery2D("UnityQueryAlong2D");
            UnityQuery2D("UnityQueryFilter2D");
            UnityQuery2D("UnityRayHit2D");
            return Use("UnityColliderRaycast2D",
                "// Unity's Collider2D.Raycast: every collider on the layers a ray from the middle of a collider's bounds meets\n" +
                "// going `distance` along `direction`, nearest first, passing over that collider, into the caller's array; the\n" +
                "// fraction as a collider's cast gives it.\n" +
                "int UnityColliderRaycast2D(Box2D.Physics physics, Entity collider, float2 direction, float distance, int layers, mut List<UnityRaycastHit2D> into,\n" +
                "                           bool array)\n" +
                "{\n" +
                "    mut List<UnityRaycastHit2D> found = [];\n" +
                "    if (UnityQueryAlong2D(direction, distance, out var along, out var reach)\n" +
                "        && physics.RaycastAll(collider, along * reach, out var met, true, UnityQueryFilter2D(layers)))\n" +
                "    {\n" +
                "        var from = physics.MiddleOf(collider);\n" +
                "        foreach (var each in met)\n" +
                "        {\n" +
                "            mut var hit = UnityRayHit2D(each, from, along, reach);\n" +
                "            hit.fraction = distance < " + LargestFloat + " ? hit.distance / distance : hit.distance;\n" +
                "            found.Add(hit);\n" +
                "        }\n" +
                "    }\n" +
                "    return UnityFillHits2D(found, into, array);\n" +
                "}\n");
        }
    }
}
