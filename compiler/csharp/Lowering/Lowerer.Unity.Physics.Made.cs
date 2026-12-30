// What the lines right after an `Instantiate` set of the new object's body (`puck.isKinematic = true;`,
// Identity.Entities, SpawnSets): each is what it is made with, a field of the package's Body set over the prefab's, so a
// method that makes many goes on across threads. Only what comes out as the same line would once the body is there is
// taken. The rest (a push, a speed read back, a kinematic after a speed) is written where it is, and changes the body the
// new object will start with (made.h in purrc). Its agent's settings go the same way (Unity.Agents).

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // What of a new object isn't the game's own class, and those lines set as they do a class's fields
        static bool IsSetAsMade(ITypeSymbol type) => IsMovedBody(type) || IsAgent(type);

        // ...the one of them `target` is a member of: for an obstacle's `enabled` it isn't the type that declares it
        INamedTypeSymbol PartOfMade(ExpressionSyntax target, ISymbol member) => IsSetAsMade(member.ContainingType) ? member.ContainingType : AgentTypeOf(target, member, model);

        SetLater PartSetOfMade(INamedTypeSymbol of, ISymbol member, ExpressionSyntax value, StatementSyntax at, List<SetLater> before) =>
            IsAgent(of) ? AgentSetOfMade(of, member, value, at) : BodySetOfMade(member, value, at, before);

        // A member of a PurrRigidbody or a PurrRigidbody2D set to a value, as a set of its Body where it is made. Null
        // for one that isn't taken there. `before`: what the lines above it set.
        SetLater BodySetOfMade(ISymbol member, ExpressionSyntax value, StatementSyntax at, List<SetLater> before)
        {
            var body = member.ContainingType;
            SetLater kept(string field, System.Func<string, string> keeps = null) =>
                new SetLater { Component = body, Symbol = member, Field = field, Value = value, At = at, As = keeps ?? (text => text) };
            if (IsRigidbody2D(body))
                switch (member.Name)
                {
                    case "linearVelocity": case "velocity": return kept("velocity");
                    case "linearDamping": case "drag": return kept("linearDamping");
                    case "angularDamping": case "angularDrag": return kept("angularDamping");
                    case "gravityScale": return kept("gravityScale");
                    case "freezeRotation": return kept("fixedRotation");
                    case "angularVelocity": return kept("spin", text => "Math.Radians(" + text + ")");
                    case "isKinematic": return kept("type", text => UnityKinematic2D() + "(" + text + ")");
                    case "simulated": return kept("paused", text => "!(" + text + ")");
                    default: return null;
                }
            switch (member.Name)
            {
                case "linearVelocity": case "velocity": return kept("velocity");
                case "angularVelocity": return kept("angularVelocity");
                case "linearDamping": case "drag": return kept("linearDamping");
                case "angularDamping": case "angularDrag": return kept("angularDamping");
                case "useGravity": return kept("gravityScale", text => UnityGravityScale() + "(" + text + ")");
                case "mass": return kept("mass", text => UnityMass() + "(1, " + text + ")");
                case "isKinematic":
                    // Made kinematic, a body that wasn't stops: whether the prefab's was isn't known here, so a speed
                    // is set after it
                    bool stops = !(model.GetConstantValue(value) is { HasValue: true, Value: false });
                    if (stops && before.Any(s => s.As != null && (s.Field == "velocity" || s.Field == "angularVelocity")))
                        return null;
                    return kept("type", text => UnityMadeKinematic() + "(" + text + ")");
                default: return null;
            }
        }

        string UnityMadeKinematic() => Use("UnityMadeKinematic",
            "// Unity's Rigidbody.isKinematic as the type a body is made with.\n" +
            "Box3D.BodyType UnityMadeKinematic(bool kinematic)\n" +
            "{\n" +
            "    if (kinematic)\n" +
            "    {\n" +
            "        return Box3D.BodyType.Kinematic;\n" +
            "    }\n" +
            "    return Box3D.BodyType.Dynamic;\n" +
            "}\n");
    }
}
