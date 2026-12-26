// Unity's sweeps of a Rigidbody in simulated code: `rb.SweepTest(direction, out hit[, maxDistance[, triggers]])`, the
// first collider the body would meet moved along a direction, and `rb.SweepTestAll(...)`, every one of them. Each asks
// the Box3D package's world (box3d.purr, Physics.Cast and CastAll of a Body), so the method is handed `Box3D.Physics` to
// read, and starts where the body is now: a `rb.position` set above it counts, as in Unity. As Unity 6000.0.85f2 answers:
//
// - Every collider of the body is cast, those of objects under it and its own triggers too, but for a mesh that isn't
//   convex. What two of them meet is in SweepTestAll's twice.
// - It meets what the body's colliders collide with by the Layer Collision Matrix (Ignore Raycast's layer too), and
//   triggers unless `QueryTriggerInteraction.Ignore`.
// - What a collider is in or touches where it starts is passed by, by SweepTestAll too (BoxCastAll meets it).
//
// Unity gives SweepTestAll's hits in no order it says; here they're nearest first, as every All query's.

using System;
using System.Collections.Generic;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        static readonly HashSet<string> RigidbodySweeps = new HashSet<string>(StringComparer.Ordinal) { "SweepTest", "SweepTestAll" };

        // One of RigidbodySweeps, its arguments in any order by their names
        string RigidbodySweep(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            string body = RigidbodyOn(ReceiverOf(call), call);
            if (body == null)
                return "default";
            var given = new Dictionary<string, ArgumentSyntax>(StringComparer.Ordinal);
            foreach (var argument in call.ArgumentList.Arguments)
                if (ParameterOf(argument, method) is IParameterSymbol p)
                    given[p.Name.ToLowerInvariant()] = argument;
            if (!given.TryGetValue("direction", out var direction))
                return "default";
            string triggers = Triggers(given);
            if (triggers == null)
                return "default";
            string reach = given.TryGetValue("maxdistance", out var distance) ? Expression(distance.Expression) : QueryReach;
            string asked = "(" + code.PhysicsName + ", " + body + ", " + Expression(direction.Expression) + ", " + reach + ", " + triggers;
            if (method.Name == "SweepTestAll")
                return UnitySweepTestAll() + asked + ")";
            return UnitySweepTest() + asked + ", " + (given.TryGetValue("hitinfo", out var hit) ? "out " + Expression(hit.Expression) : "out _") + ")";
        }

        string UnitySweepTest()
        {
            UnityQuery("UnityQueryAlong");
            UnityQuery("UnityQueryHit");
            return Use("UnitySweepTest",
                "// Unity's Rigidbody.SweepTest: the first collider a body's own meet moved `distance` from where it is, passing\n" +
                "// what they start in.\n" +
                "bool UnitySweepTest(Box3D.Physics physics, Box3D.Body body, float3 direction, float distance, bool triggers, out UnityRaycastHit hit)\n" +
                "{\n" +
                "    hit = default;\n" +
                "    if (!UnityQueryAlong(direction, distance, out var along, out var reach)) return false;\n" +
                "    if (!physics.Cast(body, along * reach, out var met, triggers, false, true)) return false;\n" +
                "    hit = UnityQueryHit(met, reach);\n" +
                "    return true;\n" +
                "}\n");
        }

        string UnitySweepTestAll()
        {
            UnityQuery("UnityQueryAlong");
            UnityQuery("UnityQueryHit");
            return Use("UnitySweepTestAll",
                "// Unity's Rigidbody.SweepTestAll: every collider a body's own meet, nearest first, passing what they start in.\n" +
                "List<UnityRaycastHit> UnitySweepTestAll(Box3D.Physics physics, Box3D.Body body, float3 direction, float distance, bool triggers)\n" +
                "{\n" +
                "    if (!UnityQueryAlong(direction, distance, out var along, out var reach)) return [];\n" +
                "    physics.CastAll(body, along * reach, out var met, triggers, false, true);\n" +
                "    mut List<UnityRaycastHit> hits = [];\n" +
                "    foreach (var each in met) hits.Add(UnityQueryHit(each, reach));\n" +
                "    return hits;\n" +
                "}\n");
        }
    }
}
