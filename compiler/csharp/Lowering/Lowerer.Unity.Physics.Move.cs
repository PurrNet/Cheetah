// A Rigidbody sent to a place over a step in simulated code:
// `rb.MovePosition(p)`, `rb.MoveRotation(q)` and `rb.Move(p, q)` of the object's own body set its Box3D.Target, which
// the package's step spends: a kinematic body goes there over the step, as fast as that takes, carrying what rides it
// and pushing what's in its way, and is left there with no speed, as Unity's is; any other is put there as the step
// starts, as Unity's MovePosition puts a dynamic one. A MovePosition and a MoveRotation in one tick are one target.
//
// - The class needs the Target on its object (identities.json's `requires`), which the build writes after its body's
//   (unity_physics.inc, physics_write): it's there from the object's start, set when the code sends the body, so an
//   object of a class that never sends its body has none and pays nothing, and one that does moves to no other
//   archetype for it.
// - The method that sends it runs before the step, where FixedUpdate runs before PhysX's: the step of
//   the same tick takes it there.
// - Another object's body (`target.MovePosition(p)`, `hit.rigidbody`), and the own one looked up in the middle of a
//   method: its Target, set in an Edit (Unity.Physics.Beside), which a game whose code does it to another gives every body.
// - The Target is named, not looked into: where the build's C# has none yet, a stand-in of its name is bound. Unity's
//   compile of a project comes before the build that writes the package's structs into dev.purrnet.cheetah.generated,
//   the first time and the first after the package gained the Target; a Rigidbody's Body is named the same way, from
//   Unity's own type. A game with no Box3D is told by purrc, as for every other member.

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
        // The Rigidbody's members that send it to a place over a step
        static readonly HashSet<string> RigidbodyMoves = new HashSet<string>(StringComparer.Ordinal) { "MovePosition", "MoveRotation", "Move" };

        // The Box3D package's Target: the build's C#'s, or where it has none yet, the stand-in
        INamedTypeSymbol bodyTarget;

        INamedTypeSymbol BodyTarget => bodyTarget ??= compilation.GetTypeByMetadataName(BodyTargetName) ?? BodyTargetStandIn.Value;

        const string BodyTargetName = "PurrNet.Cheetah.Game.Box3D.Target";

        // A struct of the Target's name and nothing else, in a compilation of its own, made once
        static readonly Lazy<INamedTypeSymbol> BodyTargetStandIn = new Lazy<INamedTypeSymbol>(() =>
            CSharpCompilation.Create("PurrNet.Cheetah.Game.StandIn",
                    new[] { CSharpSyntaxTree.ParseText("namespace PurrNet.Cheetah.Game.Box3D { public struct Target { } }") })
                .GetTypeByMetadataName(BodyTargetName));

        static bool IsBodyTarget(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.Name == "Target" && n.ContainingNamespace?.ToDisplayString() == "PurrNet.Cheetah.Game.Box3D";

        // The facts of a send: the object's own body's Target, written and needed (the body itself isn't read: what the
        // package reads of it, it reads at the step); another's, through the World
        void RigidbodyMoveFacts(Facts f, InvocationExpressionSyntax call)
        {
            var own = BoundOf(ReceiverOf(call), f);
            if (own == null || !IsRigidbody(own.Type))
            {
                BesideBodyFacts(f, ReceiverOf(call), BodyTarget, Access.Write, "sendsEveryBody");
                return;
            }
            var target = f.Bind(BodyTarget, true, call, f.Method);
            target.Use = Access.Write;
        }

        // `rb.MovePosition(p)`, `rb.MoveRotation(q)`, `rb.Move(p, q)`: the body's Target set
        string RigidbodyMove(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var receiver = ReceiverOf(call);
            string name = method.Name;
            var arguments = call.ArgumentList.Arguments;
            if (arguments.Any(a => a.NameColon != null) || arguments.Count != method.Parameters.Length)
                return RefuseAt(call, "PCS0533", $"`{name}` can't use argument names in simulated code. Pass them in order.");
            string target = BesideOf(receiver, call, BodyTarget, true, "Target");
            if (target == null)
                return "default";
            switch (name)
            {
                case "MovePosition":
                    return UnityMovePosition() + "(" + target + ", " + Expression(arguments[0].Expression) + ")";
                case "MoveRotation":
                    return UnityMoveRotation() + "(" + target + ", " + Expression(arguments[0].Expression) + ")";
                default:
                    return UnityMove() + "(" + target + ", " + Expression(arguments[0].Expression) + ", " + Expression(arguments[1].Expression) + ")";
            }
        }

        // ---- Helpers, written once into the output ----

        string UnityMovePosition() => Use("UnityMovePosition",
            "// Unity's Rigidbody.MovePosition: where the body is to be after the next step (Box3D.Target), which takes a\n" +
            "// kinematic one there over the step and puts any other there as it starts\n" +
            "void UnityMovePosition(mut Box3D.Target target, float3 position)\n" +
            "{\n" +
            "    target.position = position;\n" +
            "    target.moves = true;\n" +
            "}\n");

        string UnityMoveRotation() => Use("UnityMoveRotation",
            "// Unity's Rigidbody.MoveRotation: how the body is to be turned after the next step, the same way\n" +
            "void UnityMoveRotation(mut Box3D.Target target, quaternion rotation)\n" +
            "{\n" +
            "    target.rotation = rotation;\n" +
            "    target.turns = true;\n" +
            "}\n");

        string UnityMove() => Use("UnityMove",
            "// Unity's Rigidbody.Move: both\n" +
            "void UnityMove(mut Box3D.Target target, float3 position, quaternion rotation)\n" +
            "{\n" +
            "    target.position = position;\n" +
            "    target.rotation = rotation;\n" +
            "    target.moves = true;\n" +
            "    target.turns = true;\n" +
            "}\n");
    }
}
