// What a Rigidbody2D's members work out of where its weight is centered, which Box2D has and the Body doesn't keep:
// the package's Physics answers it as it answers a
// query, of the world the last step left (box2d.purr, LocalCenterOf, CenterOf), so the method is handed `Box2D.Physics`
// to read. Unity.Physics.Points is 3D's, with the same names.
//
// - `rb.AddForceAtPosition(force, point[, mode])`: the push, and the turn it makes about the center of mass, into the
//   Body's impulses, which the package gives it at the step, divided by its mass and inertia (Force: a tick's worth).
// - `rb.GetPointVelocity(point)`, `rb.GetRelativePointVelocity(point)`: the speed of a point that turns with the body.
// - `rb.centerOfMass` (in the body's own frame), `rb.worldCenterOfMass` read: where Box2D centers the body's weight.
//
// Each formula is Unity 6's as measured. Each is of the object's own body or of another's
// through a reference (Unity.Physics2D.Kept), as AddForce is: a push of another's is a change, in an Edit of its own;
// the rest are reads.

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // The Rigidbody2D's methods worked out of its center of mass
        static readonly HashSet<string> Rigidbody2DPoints = new HashSet<string>(StringComparer.Ordinal)
        {
            "AddForceAtPosition", "GetPointVelocity", "GetRelativePointVelocity",
        };

        // ...its properties that are
        static readonly HashSet<string> Rigidbody2DCenters = new HashSet<string>(StringComparer.Ordinal) { "centerOfMass", "worldCenterOfMass" };

        const string CenterOfMassSet2D = "is read-only in simulated code. The collider shapes decide it.";

        // `rb.centerOfMass` (in the body's own frame) or `rb.worldCenterOfMass` read
        string Rigidbody2DCenterRead(string body, bool world) =>
            code == null ? "default" : code.Physics2DName + "." + (world ? "CenterOf" : "LocalCenterOf") + "(" + body + ")";

        // One of Rigidbody2DPoints, of the Body `body`
        string Rigidbody2DAtPoint(InvocationExpressionSyntax call, IMethodSymbol method, string body)
        {
            string name = method.Name;
            var arguments = call.ArgumentList.Arguments;
            var parameters = method.Parameters;
            string physics = code.Physics2DName;
            // ...each but the ForceMode2D, which says what the call is lowered to (ForceMode2DOf)
            var given = arguments.Where((a, i) => parameters[i].Type.Name != "ForceMode2D").Select(a => Expression(a.Expression)).ToList();
            switch (name)
            {
                case "GetPointVelocity":
                    return UnityPointVelocity2D() + "(" + body + ", " + physics + ", " + given[0] + ")";
                case "GetRelativePointVelocity":
                    return UnityPointVelocity2D() + "(" + body + ", " + physics + ", " + body + ".position + " + UnityRotate2D() + "(" + body + ".angle, " + given[0] + "))";
            }
            string mode = ForceMode2DOf(call, method);
            if (mode == null)
                return "default";
            // Force over the step: a tick's worth of it, at once (as AddForce's)
            string push = mode == "Force" ? "(" + given[0] + ") * " + code.TimeName + ".dt" : given[0];
            return UnityPushAt2D() + "(" + body + ", " + physics + ", " + push + ", " + given[1] + ")";
        }

        // ---- Helpers, written once into the output ----

        string UnityPushAt2D() => Use("UnityPushAt2D",
            "// Unity's Rigidbody2D.AddForceAtPosition with ForceMode2D.Impulse (Force: a tick's worth): the push at the body's\n" +
            "// center of mass, and the turn it makes about it, which the package gives the body at the next step, divided by\n" +
            "// its mass and its inertia, and wakes it; a kinematic or a static body takes none, as Unity's.\n" +
            "void UnityPushAt2D(mut Box2D.Body body, Box2D.Physics physics, float2 push, float2 point)\n" +
            "{\n" +
            "    float2 arm = point - physics.CenterOf(body);\n" +
            "    body.impulse += push;\n" +
            "    body.turn += arm.x * push.y - arm.y * push.x;\n" +
            "}\n");

        string UnityPointVelocity2D() => Use("UnityPointVelocity2D",
            "// Unity's Rigidbody2D.GetPointVelocity: how fast a point that turns with the body goes, by the body's speed and its\n" +
            "// spin about its center of mass.\n" +
            "float2 UnityPointVelocity2D(Box2D.Body body, Box2D.Physics physics, float2 point)\n" +
            "{\n" +
            "    float2 arm = point - physics.CenterOf(body);\n" +
            "    return body.velocity + float2(-arm.y, arm.x) * body.spin;\n" +
            "}\n");
    }
}
