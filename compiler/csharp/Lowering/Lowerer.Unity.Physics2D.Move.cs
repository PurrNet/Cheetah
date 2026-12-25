// A Rigidbody2D sent to a place over a step in simulated code:
// `rb.MovePosition(p)`, `rb.MoveRotation(angle)` and `rb.MovePositionAndRotation(p, angle)` of the object's own body set
// its Box2D.Target, which the package's step spends as Unity's 2D does: the body, kinematic or dynamic, is given the
// speeds that take it there over the step and gets back the ones it had once the step has taken it. A kinematic one is
// put there to the bit, carrying what rides it and pushing what's in its way; a dynamic one is where the step took it,
// pulled by gravity and stopped by what's in its way. A MovePosition and a MoveRotation in one tick are one target. The
// angle is Unity's degrees, or a rotation's turn about z, as the Body's radians. Unity.Physics.Move is 3D's: the same,
// where Unity's 3D puts a dynamic body there as the step starts.
//
// - The class needs the Target on its object (identities.json's `requires`), which the build writes after its body's
//   (unity_physics.inc, physics2d_write): it's there from the object's start, set when the code sends the body, so an
//   object of a class that never sends its body has none and pays nothing, and one that does moves to no other
//   archetype for it.
// - The method that sends it runs before the step, where FixedUpdate runs before Unity's 2D physics':
//   the step of the same tick takes it there.
// - Another object's body (`target.MovePosition(p)`, `hit.rigidbody`), and the own one looked up in the middle of a
//   method: its Target, set in an Edit (Unity.Physics.Beside), which a game whose code does it to another gives every body.
// - The Target is named, not looked into: where the build's C# has none yet, a stand-in of its name is bound, as 3D's.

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
        // The Rigidbody2D's members that send it to a place over a step
        static readonly HashSet<string> Rigidbody2DMoves = new HashSet<string>(StringComparer.Ordinal) { "MovePosition", "MoveRotation", "MovePositionAndRotation" };

        // The Box2D package's Target: the build's C#'s, or where it has none yet, the stand-in
        INamedTypeSymbol bodyTarget2D;

        INamedTypeSymbol BodyTarget2D => bodyTarget2D ??= compilation.GetTypeByMetadataName(BodyTarget2DName) ?? BodyTarget2DStandIn.Value;

        const string BodyTarget2DName = "PurrNet.Cheetah.Game.Box2D.Target";

        // A struct of the Target's name and nothing else, in a compilation of its own, made once
        static readonly Lazy<INamedTypeSymbol> BodyTarget2DStandIn = new Lazy<INamedTypeSymbol>(() =>
            CSharpCompilation.Create("PurrNet.Cheetah.Game.StandIn2D",
                    new[] { CSharpSyntaxTree.ParseText("namespace PurrNet.Cheetah.Game.Box2D { public struct Target { } }") })
                .GetTypeByMetadataName(BodyTarget2DName));

        static bool IsBodyTarget2D(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.Name == "Target" && n.ContainingNamespace?.ToDisplayString() == "PurrNet.Cheetah.Game.Box2D";

        // The facts of a send: the object's own body's Target, written and needed (the body itself isn't read: what the
        // package reads of it, it reads at the step); another's, through the World
        void Rigidbody2DMoveFacts(Facts f, InvocationExpressionSyntax call)
        {
            var own = BoundOf(ReceiverOf(call), f);
            if (own == null || !IsRigidbody2D(own.Type))
            {
                BesideBodyFacts(f, ReceiverOf(call), BodyTarget2D, Access.Write, "sendsEveryBody2D");
                return;
            }
            var target = f.Bind(BodyTarget2D, true, call, f.Method);
            target.Use = Access.Write;
        }

        // `rb.MovePosition(p)`, `rb.MoveRotation(angle)`, `rb.MovePositionAndRotation(p, angle)`: the body's Target set
        string Rigidbody2DMove(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var receiver = ReceiverOf(call);
            string name = method.Name;
            var arguments = call.ArgumentList.Arguments;
            if (arguments.Any(a => a.NameColon != null) || arguments.Count != method.Parameters.Length)
                return RefuseAt(call, "PCS0533", $"`{name}` can't use argument names in simulated code. Pass them in order.");
            string target = BesideOf(receiver, call, BodyTarget2D, true, "Target");
            if (target == null)
                return "default";
            // An angle in Unity's degrees, or a rotation whose turn about z is the body's, as the Body's radians
            string Angle(int at) => method.Parameters[at].Type.SpecialType == SpecialType.System_Single
                ? "Math.Radians(" + Expression(arguments[at].Expression) + ")"
                : UnityAngle2D() + "(" + Expression(arguments[at].Expression) + ")";
            switch (name)
            {
                case "MovePosition":
                    return UnityMovePosition2D() + "(" + target + ", " + Expression(arguments[0].Expression) + ")";
                case "MoveRotation":
                    return UnityMoveRotation2D() + "(" + target + ", " + Angle(0) + ")";
                default:
                    return UnityMovePositionAndRotation2D() + "(" + target + ", " + Expression(arguments[0].Expression) + ", " + Angle(1) + ")";
            }
        }

        // ---- Helpers, written once into the output ----

        string UnityMovePosition2D() => Use("UnityMovePosition2D",
            "// Unity's Rigidbody2D.MovePosition: where the body is to be after the next step (Box2D.Target), which gives it\n" +
            "// the speed that takes it there and gives it back the one it had after\n" +
            "void UnityMovePosition2D(mut Box2D.Target target, float2 position)\n" +
            "{\n" +
            "    target.position = position;\n" +
            "    target.moves = true;\n" +
            "}\n");

        string UnityMoveRotation2D() => Use("UnityMoveRotation2D",
            "// Unity's Rigidbody2D.MoveRotation: how the body is to be turned after the next step, in radians, the same way\n" +
            "void UnityMoveRotation2D(mut Box2D.Target target, float angle)\n" +
            "{\n" +
            "    target.angle = angle;\n" +
            "    target.turns = true;\n" +
            "}\n");

        string UnityMovePositionAndRotation2D() => Use("UnityMovePositionAndRotation2D",
            "// Unity's Rigidbody2D.MovePositionAndRotation: both\n" +
            "void UnityMovePositionAndRotation2D(mut Box2D.Target target, float2 position, float angle)\n" +
            "{\n" +
            "    target.position = position;\n" +
            "    target.angle = angle;\n" +
            "    target.moves = true;\n" +
            "    target.turns = true;\n" +
            "}\n");
    }
}
