// What the lines right after an `Instantiate` set of the new object's body (`puck.isKinematic = true;`,
// Identity.Entities, SpawnSets): the object is there once the tick ends, so each is what it is made with, a field of the
// package's Body set over the prefab's. Only what comes out as the same line would once the body is there is taken.
// The rest is told where it is written, as a push is, which is a step's. Its agent is set and sent the same way
// (Unity.Agents).

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        const string BodySetsOfMade = "`isKinematic`, `linearVelocity`, `angularVelocity`, `mass`, `useGravity`, `linearDamping` and `angularDamping`";
        const string BodySetsOfMade2D = "`isKinematic`, `linearVelocity`, `angularVelocity`, `gravityScale`, `simulated`, `freezeRotation`, `linearDamping` and `angularDamping`";

        // What of a new object isn't the game's own class, and those lines set as they do a class's fields
        static bool IsSetAsMade(ITypeSymbol type) => IsMovedBody(type) || IsAgent(type);

        SetLater PartSetOfMade(ISymbol member, ExpressionSyntax value, StatementSyntax at, List<SetLater> before) =>
            IsAgent(member.ContainingType) ? AgentSetOfMade(member, value, at) : BodySetOfMade(member, value, at, before);

        bool PartTooSoon(Held held, SyntaxNode at) => IsAgent(held.Type) ? AgentTooSoon(held, at) : BodyTooSoon(held.Entity, at);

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

        // The body of an object this tick made, read or changed otherwise: told, with what to write
        bool BodyTooSoon(ExpressionSyntax body, SyntaxNode at)
        {
            string said = Strip(body).ToString();
            var line = at.FirstAncestorOrSelf<StatementSyntax>();
            var set = (line as ExpressionStatementSyntax)?.Expression as AssignmentExpressionSyntax;
            string member = set != null && Strip(set.Left) is MemberAccessExpressionSyntax of ? of.Name.Identifier.ValueText : null;
            bool flat = IsRigidbody2D(model.GetTypeInfo(body).Type);
            string how = member == "isKinematic" ? "Set it right after `Instantiate`, before any velocity."
                : set != null && (CallsCode(set.Right) || Writes(set.Right).Any()) ? "Store the value in a local before `Instantiate`, then set it right after."
                : $"Right after `Instantiate`, set its values ({(flat ? BodySetsOfMade2D : BodySetsOfMade)}).";
            RefuseAt(at, "PCS0524", $"`{said}` spawns at the end of the tick, so its body can't be used here yet. {how} Do the rest in the object's own `[On<Events.EarlySpawned>] void OnEarlySpawned()`, or on a later tick.");
            return true;
        }
    }
}
