// A 2D body (the package's PurrRigidbody2D) the simulation's code keeps or is handed, as a PurrRigidbody is
// (Unity.Physics.Kept, which does the work for both: IsKeptBody takes either). One a class keeps from its own object
// is the entity's own Box2D.Body; any other is a reference to the entity that has the body, an `Entity<Box2D.Body>`,
// read through the World and changed in an Edit. What is 2D's alone is here: which of a PurrRigidbody2D's calls change
// it, and the pair of helpers the reference is found with (another object's `GetComponent<PurrRigidbody2D>()`, a
// collider's `GetComponentInParent<PurrRigidbody2D>()`).

using System;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // Whether a call of a Rigidbody2D's changes it, which through a reference is an Edit of its own (Kept,
        // ChangesBody): a push, a turn set, a sleep or a wake, and not a question (`IsAwake`, `GetRelativePoint`) nor a
        // send to a place, which is the own body's Target's (Unity.Physics2D.Move) and refused of another's
        static bool ChangesBody2D(IMethodSymbol method) =>
            IsRigidbody2D(method.ContainingType) && Rigidbody2DMapped.Contains(method.Name) && !Rigidbody2DMoves.Contains(method.Name) && !ReadsBody2D(method);

        // ...and whether it's a question of the body, which reads it: `IsAwake`, `GetRelativePoint`, and the questions of
        // its shapes (`OverlapPoint`, `ClosestPoint`, `Distance`; Unity.Physics2D.Shapes), their cast (`Cast`; .Casts) and
        // what overlaps them (`Overlap`, `OverlapCollider`; .Touches)
        static bool ReadsBody2D(IMethodSymbol method) =>
            method.Name.StartsWith("Is", StringComparison.Ordinal) || method.Name.StartsWith("Get", StringComparison.Ordinal) || Shapes2D.Contains(method.Name)
            || method.Name == "Cast" || Overlaps2D.Contains(method.Name);


        // ---- Helpers, written once into the output ----

        // A Static one is told from scenery's by the bake's mark (Unity.Physics.OwnBody)
        string Rigidbody2DOf(ITypeSymbol type)
        {
            asksBodies2D = true;
            return Use("UnityRigidbody2DOn", said: "GetComponent<Purr" + PhysicsName(type) + ">()", code:
                "// Unity's GetComponent<Rigidbody2D>() of an object: its entity, where it has a body of its own (one that moves, or a\n" +
                "// Static one the object is marked as having), and none where it has none or is scenery.\n" +
                "Entity<Box2D.Body> UnityRigidbody2DOn(World world, Entity entity)\n" +
                "{\n" +
                "    if (world.TryGet<Box2D.Body>(entity, out var body) && (body.type != Box2D.BodyType.Static || world.Has<Box2D.OwnBody>(entity)))\n" +
                "        return Entity<Box2D.Body>(entity);\n" +
                "    return default;\n" +
                "}\n");
        }

        string Rigidbody2DOfCollider(ITypeSymbol type)
        {
            Rigidbody2DOf(type);
            return Use("UnityRigidbody2D", said: ".attachedRigidbody", code:
                "// Unity's Rigidbody2D of a collider (Collider2D.attachedRigidbody, ContactPoint2D.rigidbody): the entity of the\n" +
                "// body the collider is on, its own or, for a part, the body's, where that body moves; none for scenery.\n" +
                "Entity<Box2D.Body> UnityRigidbody2D(World world, Entity collider)\n" +
                "{\n" +
                "    if (world.TryGet<Box2D.Part>(collider, out var part)) return UnityRigidbody2DOn(world, part.of);\n" +
                "    return UnityRigidbody2DOn(world, collider);\n" +
                "}\n");
        }
    }
}
