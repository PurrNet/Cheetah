// What a Rigidbody's members work out of where its weight is centered and how far its colliders reach, which Box3D has
// and the Body doesn't keep: the package's
// Physics answers them as it answers a query, of the world the last step left (box3d.purr, LocalCenterOf, CenterOf,
// ExtentOf, Explosion), so the method is handed `Box3D.Physics` to read.
//
// - `rb.AddExplosionForce(force, at, radius[, upwards[, mode]])`: the push of the blast and the point it's given at, as
//   Unity 6 gives them (each part measured), given there as AddForceAtPosition gives one.
// - `rb.AddForceAtPosition(force, point[, mode])`: the push, and the turn it makes about the center of mass, into the
//   Body's impulses (Force, Impulse), which the package gives it at the step, divided by its mass and inertia, or into
//   its velocities (Acceleration, VelocityChange), which nothing divides, as PhysX gives a torque in those modes.
// - `rb.GetPointVelocity(point)`, `rb.GetRelativePointVelocity(point)`: the speed of a point that turns with the body.
// - `rb.ClosestPointOnBounds(point)`: the point clamped to the box around the body's shapes.
// - `rb.worldCenterOfMass`, `rb.centerOfMass` read: where Box3D centers the body's weight, or code did.
//
// Each is of the object's own body or of another's through a reference (Unity.Physics.Kept), as AddForce is: a push of
// another's is a change, in an Edit of its own; the rest are reads.

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // The Rigidbody's methods worked out of its center of mass or its bounds
        static readonly HashSet<string> RigidbodyPoints = new HashSet<string>(StringComparer.Ordinal)
        {
            "AddForceAtPosition", "AddExplosionForce", "GetPointVelocity", "GetRelativePointVelocity", "ClosestPointOnBounds",
        };

        // ...its properties that are
        static readonly HashSet<string> RigidbodyCenters = new HashSet<string>(StringComparer.Ordinal) { "centerOfMass", "worldCenterOfMass" };

        // The Rigidbody's methods that read it and change nothing
        static readonly HashSet<string> RigidbodyReads = new HashSet<string>(StringComparer.Ordinal)
        {
            "IsSleeping", "GetPointVelocity", "GetRelativePointVelocity", "ClosestPointOnBounds", "SweepTest", "SweepTestAll",
        };

        // `rb.centerOfMass` (in the body's own frame) or `rb.worldCenterOfMass` read
        string RigidbodyCenterRead(string body, bool world) =>
            code == null ? "default" : code.PhysicsName + "." + (world ? "CenterOf" : "LocalCenterOf") + "(" + body + ")";

        // One of RigidbodyPoints
        string RigidbodyAtPoint(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            string name = method.Name;
            string body = RigidbodyOn(ReceiverOf(call), call, !RigidbodyReads.Contains(name));
            if (body == null)
                return "default";
            var arguments = call.ArgumentList.Arguments;
            if (arguments.Any(a => a.NameColon != null) || arguments.Count != method.Parameters.Length)
                return RefuseAt(call, "PCS0533", $"`{name}` can't use argument names in simulated code. Pass them in order.");
            string physics = code.PhysicsName;
            // ...each but the ForceMode, which says what the call is lowered to (ForceModeOf)
            var parameters = method.Parameters;
            var given = arguments.Where((a, i) => parameters[i].Type.Name != "ForceMode").Select(a => Expression(a.Expression)).ToList();
            switch (name)
            {
                case "GetPointVelocity":
                    return UnityPointVelocity() + "(" + body + ", " + physics + ", " + given[0] + ")";
                case "GetRelativePointVelocity":
                    return UnityPointVelocity() + "(" + body + ", " + physics + ", " + body + ".position + Math.Rotate(" + body + ".rotation, " + given[0] + "))";
                case "ClosestPointOnBounds":
                    return UnityClosestPointOnBounds() + "(" + body + ", " + physics + ", " + given[0] + ")";
            }
            string mode = ForceModeOf(call, method);
            if (mode == null)
                return "default";
            // Force and Acceleration over the step: a tick's worth of it, at once (as AddForce's)
            bool overStep = mode == "Force" || mode == "Acceleration";
            bool speed = mode == "Acceleration" || mode == "VelocityChange";
            if (name == "AddForceAtPosition")
            {
                string push = overStep ? "(" + given[0] + ") * " + code.TimeName + ".dt" : given[0];
                return (speed ? UnitySpeedAt() : UnityPushAt()) + "(" + body + ", " + physics + ", " + push + ", " + given[1] + ")";
            }
            // AddExplosionForce: the blast's force a tick's worth where it's over the step, which its push is in step with
            string force = overStep ? "(" + given[0] + ") * " + code.TimeName + ".dt" : given[0];
            string upwards = arguments.Count > 3 ? given[3] : "0";
            return (speed ? UnityExplodeSpeed() : UnityExplode()) + "(" + body + ", " + physics + ", " + force + ", " + given[1] + ", " + given[2] + ", " + upwards + ")";
        }

        // ---- Helpers, written once into the output ----

        string UnityPushAt() => Use("UnityPushAt",
            "// Unity's Rigidbody.AddForceAtPosition with ForceMode.Impulse (Force: a tick's worth): the push at the body's\n" +
            "// center of mass, and the turn it makes about it, which the package gives the body at the next step, divided by\n" +
            "// its mass and its inertia, and wakes it; a kinematic or a static body takes none, as Unity's.\n" +
            "void UnityPushAt(mut Box3D.Body body, Box3D.Physics physics, float3 push, float3 point)\n" +
            "{\n" +
            "    body.impulse += push;\n" +
            "    body.angularImpulse += Math.Cross(point - physics.CenterOf(body), push);\n" +
            "}\n");

        string UnitySpeedAt()
        {
            UnityPushed();
            return Use("UnitySpeedAt",
                "// ...with ForceMode.VelocityChange (Acceleration: a tick's worth): the change of the body's speed and of its\n" +
                "// spin, which no mass and no inertia divides, as PhysX gives a torque in those modes; nothing of a kinematic or a\n" +
                "// static body's.\n" +
                "void UnitySpeedAt(mut Box3D.Body body, Box3D.Physics physics, float3 change, float3 point)\n" +
                "{\n" +
                "    body.velocity += UnityPushed(body.type, change);\n" +
                "    body.angularVelocity += UnityPushed(body.type, Math.Cross(point - physics.CenterOf(body), change));\n" +
                "}\n");
        }

        string UnityExplode()
        {
            UnityPushAt();
            return Use("UnityExplode",
                "// Unity's Rigidbody.AddExplosionForce with ForceMode.Impulse (Force: a tick's worth): the package's push of the\n" +
                "// blast, as Unity gives it, at the point it gives it; nothing where the body is farther than the radius.\n" +
                "void UnityExplode(mut Box3D.Body body, Box3D.Physics physics, float force, float3 at, float radius, float upwards)\n" +
                "{\n" +
                "    if (physics.Explosion(body, force, at, radius, upwards, out var push, out var point)) UnityPushAt(body, physics, push, point);\n" +
                "}\n");
        }

        string UnityExplodeSpeed()
        {
            UnitySpeedAt();
            return Use("UnityExplodeSpeed",
                "// ...with ForceMode.VelocityChange (Acceleration: a tick's worth).\n" +
                "void UnityExplodeSpeed(mut Box3D.Body body, Box3D.Physics physics, float force, float3 at, float radius, float upwards)\n" +
                "{\n" +
                "    if (physics.Explosion(body, force, at, radius, upwards, out var push, out var point)) UnitySpeedAt(body, physics, push, point);\n" +
                "}\n");
        }

        string UnityPointVelocity() => Use("UnityPointVelocity",
            "// Unity's Rigidbody.GetPointVelocity: how fast a point that turns with the body goes, by the body's speed and its\n" +
            "// spin about its center of mass. A kinematic one turns about where it is, and its speed is of that.\n" +
            "float3 UnityPointVelocity(Box3D.Body body, Box3D.Physics physics, float3 point)\n" +
            "{\n" +
            "    if (body.type == Box3D.BodyType.Kinematic && body.stepType == Box3D.BodyType.Kinematic)\n" +
            "    {\n" +
            "        return body.velocity + Math.Cross(body.angularVelocity, point - body.position);\n" +
            "    }\n" +
            "    return body.velocity + Math.Cross(body.angularVelocity, point - physics.CenterOf(body));\n" +
            "}\n");

        string UnityClosestPointOnBounds() => Use("UnityClosestPointOnBounds",
            "// Unity's Rigidbody.ClosestPointOnBounds: the point nearest to `point` in the box around the body's colliders,\n" +
            "// `point` itself where it's inside.\n" +
            "float3 UnityClosestPointOnBounds(Box3D.Body body, Box3D.Physics physics, float3 point)\n" +
            "{\n" +
            "    Box3D.Extent box = physics.ExtentOf(body);\n" +
            "    return Math.Clamp(point, box.low, box.high);\n" +
            "}\n");
    }
}
