// A Rigidbody2D's mass and inertia in simulated code:
// `rb.mass` and `rb.inertia`, read and set, kept in the Box2D package's Weight, which the package's system
// gives Box2D before each step where it has anything else (box2d.purr, Weigh), so a mass set outlives Box2D working one
// out of the colliders again, and a snapshot, a rollback and a joining client have it with the match.
//
// - Of the object's own body: its class needs the Weight on its object (identities.json's `requires`), which the build
//   writes with the Inspector's Mass, or the colliders' with Use Auto Mass, and their inertia for each kilogram as Box2D
//   works it out (unity_physics2d.inc): a read is right in the tick the object is made, before Box2D has its body. An
//   object of a class whose code names neither has none and pays nothing.
// - Of another object's body (`collision.rigidbody.mass`, `other.attachedRigidbody.inertia`, a Rigidbody2D kept in a
//   field): the build can't tell which objects that may be, so a game whose code does gives every Rigidbody2D a Weight
//   (the facts' "weighsEveryBody2D"), and only such a game. It's read through the World and set in an Edit of the Weight.
// - A read is Unity's 6000.0's as measured: the mass is the Weight's, or with
//   Use Auto Mass its colliders'; the inertia is none for a body that isn't Dynamic, the one set where it's set, none
//   where its turn is locked, else its colliders' made as heavy as the body, or 1 where nothing solid weighs anything.
//   Box2D's numbers are of the world the last step left (Box2D.Physics, ShapesWeightOf), so the method is handed the
//   package's world to read, as a query's is.
// - A set is clamped as Unity's: from a ten-thousandth to a million; a value that isn't a number, or is infinite,
//   changes nothing, nor does a mass set with Use Auto Mass. The method that sets either runs before the step,
//   so this tick's step moves the body by it.
// - The system that gives Box2D each Weight is the package's (box2d.purr, Weigh), and nothing of it is declared here: one
//   of the game's inside the physics stage that reads Body would order the game's systems written above it that write a
//   Body before it, between Enter and the step, where what they write is lost (packages/box2d/test/weight_speeds_test.c).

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
        // The Rigidbody2D's members kept in its Weight
        static readonly HashSet<string> Rigidbody2DWeights = new HashSet<string>(StringComparer.Ordinal) { "mass", "inertia" };

        static bool IsWeight2D(ISymbol symbol) => symbol is IPropertySymbol p && IsRigidbody2D(p.ContainingType) && Rigidbody2DWeights.Contains(p.Name);

        // Whether any code names another object's body's mass or inertia, which gives every Rigidbody2D a Weight
        bool weighsHanded2D;

        // The Box2D package's Weight: the build's C#'s, or where it has none yet, the stand-in (as Target's)
        INamedTypeSymbol bodyWeight2D;

        INamedTypeSymbol BodyWeight2D => bodyWeight2D ??= compilation.GetTypeByMetadataName(BodyWeight2DName) ?? BodyWeight2DStandIn.Value;

        const string BodyWeight2DName = "PurrNet.Cheetah.Game.Box2D.Weight";

        static readonly Lazy<INamedTypeSymbol> BodyWeight2DStandIn = new Lazy<INamedTypeSymbol>(() =>
            CSharpCompilation.Create("PurrNet.Cheetah.Game.WeightStandIn2D",
                    new[] { CSharpSyntaxTree.ParseText("namespace PurrNet.Cheetah.Game.Box2D { public struct Weight { } }") })
                .GetTypeByMetadataName(BodyWeight2DName));

        static bool IsBodyWeight2D(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.Name == "Weight" && n.ContainingNamespace?.ToDisplayString() == "PurrNet.Cheetah.Game.Box2D";

        // Another entity's Weight, as a reference to its body names it; and the own entity's, beside a body the code looks up
        // (`if (TryGetComponent(out PurrRigidbody2D rb)) rb.mass = 2;`), which its objects may not have: through the World too
        Held WeightHeld2D(Held body) => BesideBody(body, BodyWeight2D);

        // The body whose mass or inertia `place` is, where it isn't one the method is handed: a reference to another
        // entity's, or the own one looked up. Null for any other
        Held WeighedHeld2D(ExpressionSyntax place, Facts f)
        {
            place = Strip(place);
            if (!(place is MemberAccessExpressionSyntax || place is MemberBindingExpressionSyntax) || !IsWeight2D(ModelFor(f).GetSymbolInfo(place).Symbol))
                return null;
            return HeldOf(ReceiverOf(place), f) is Held held && (held.Kind is Hold.Reference or Hold.Lookup || held.Kind == Hold.Own && held.Bound == null) && IsRigidbody2D(held.Type) ? held : null;
        }

        // ---- What a method's facts take of it ----

        // `x.mass` or `x.inertia`, read, set, or both: the own body's Weight, needed by the class and handed to the method,
        // and for a read the body and the package's world; another's, through the World. True for either member
        bool Weight2DFacts(Facts f, ExpressionSyntax node, ISymbol symbol)
        {
            if (!IsWeight2D(symbol))
                return false;
            var receiver = ReceiverOf(node);
            bool set = IsWritten(node);
            bool read = !(node.Parent is AssignmentExpressionSyntax a && a.Left == node && a.IsKind(SyntaxKind.SimpleAssignmentExpression));
            if (BoundOf(receiver, f) is Bound own && IsRigidbody2D(own.Type))
            {
                var weight = f.Bind(BodyWeight2D, true, node, f.Method);
                weight.Use = Max(weight.Use, set ? Access.Write : Access.Read);
                if (read)
                {
                    own.Use = Max(own.Use, Access.Read);
                    Raise(ref f.Physics2D, Access.Read);
                }
                return true;
            }
            if (WeighedHeld2D(node as ExpressionSyntax, f) is Held held)
            {
                weighsHanded2D = true;
                f.Entity |= held.Kind != Hold.Reference;
                if (read)
                {
                    if (held.Kind == Hold.Lookup)
                        f.Lookups[held.Variable].Read = true;
                    else if (held.Kind == Hold.Reference)
                        Reached(f, held, Access.Read);
                    Reached(f, WeightHeld2D(held), Access.Read);
                    Raise(ref f.Physics2D, Access.Read);
                }
            }
            return true;
        }

        // ...and where one is set: the own body's Weight is written (and nothing of the body), another's in an Edit of
        // its own. True for either member
        bool Weight2DWritten(Facts f, ExpressionSyntax target)
        {
            if (!(Strip(target) is MemberAccessExpressionSyntax m) || !IsWeight2D(f.Model.GetSymbolInfo(m).Symbol))
                return false;
            if (WeighedHeld2D(m, f) is Held held)
                Reached(f, WeightHeld2D(held), Access.Write);
            return true;
        }

        // The Weight an assignment through a reference changes, which its Edit is of (Identity.References, WriteOf)
        Held Weight2DTarget(ExpressionSyntax left) =>
            code != null && WeighedHeld2D(left, code) is Held held && !held.Previous ? WeightHeld2D(held) : null;

        // ---- Lowering ----

        // The Weight a Rigidbody2D's mass and inertia are kept in: the own body's, handed to the method, or another's
        // through a reference, the name an Edit's block has it under or a copy read through the World. Null, said, for
        // any other, and for a change through a reference that isn't a statement of its own
        string Weight2DOf(ExpressionSyntax m, bool changes)
        {
            var receiver = ReceiverOf(m);
            if (code != null && BoundOf(receiver, code) is Bound own && IsRigidbody2D(own.Type))
                return code.Find(BodyWeight2D)?.Name ?? "default";
            if (code != null && WeighedHeld2D(m, code) is Held body)
            {
                var held = WeightHeld2D(body);
                var edit = EditingOf(held);
                if (changes && edit == null)
                {
                    RefuseAt(m, "PCS0528", held.Previous
                        ? BodyBefore(receiver, m)
                        : $"Change `{LastName(m)}` of another entity's PurrRigidbody2D in its own statement: `{m} = ...;`. Put the value in a local first.");
                    return null;
                }
                int names = editNames;
                string text = ReferenceComponent(held, m);
                if (edit == null && names == editNames)
                    text = Hoisted(text, receiver, (LastName(body.Variable == null ? body.Entity : NamedBy(receiver)) ?? "other") + "Weight");
                return text;
            }
            // Any other: what Rigidbody2DOn says of it
            Rigidbody2DOn(receiver, m, changes);
            return null;
        }

        // `rb.mass`, `rb.inertia` read
        string Weight2DRead(ExpressionSyntax m, string name)
        {
            if (IsWritten(m))
                return RefuseAt(m, "PCS0533", $"Set `{m}` in its own statement, with `=`, `+=`, `-=`, `*=` or `/=`: `{m} = {m} + 1;`");
            string weight = Weight2DOf(m, false);
            if (weight == null)
                return "default";
            string body = Rigidbody2DOn(ReceiverOf(m), m);
            return body == null ? "default" : Weight2DValue(name, body, weight);
        }

        string Weight2DValue(string name, string body, string weight) =>
            (name == "mass" ? UnityMass2D() : UnityInertia2D()) + "(" + body + ", " + weight + ", " + code.Physics2DName + ")";

        // `rb.mass = value`, `rb.inertia *= 2`: the Weight set, a statement of its own. Null for any other assignment
        string Weight2DAssignment(AssignmentExpressionSyntax a)
        {
            if (!(Strip(a.Left) is MemberAccessExpressionSyntax m) || !(model.GetSymbolInfo(m).Symbol is IPropertySymbol property) || !IsWeight2D(property))
                return null;
            // (as the tick started it can't be set at all, whatever statement it is in)
            if (code != null && HeldOf(m.Expression, code) is Held before && before.Kind == Hold.Reference && before.Previous)
                return RefuseAt(m, "PCS0528", BodyBefore(m.Expression, m));
            if (!(a.Parent is ExpressionStatementSyntax || IsChainLine(a)))
                return RefuseAt(a, "PCS0533", $"Set `{m}` in its own statement: `{m} = ...;`");
            bool simple = a.IsKind(SyntaxKind.SimpleAssignmentExpression);
            if (!simple && !a.IsKind(SyntaxKind.AddAssignmentExpression) && !a.IsKind(SyntaxKind.SubtractAssignmentExpression)
                && !a.IsKind(SyntaxKind.MultiplyAssignmentExpression) && !a.IsKind(SyntaxKind.DivideAssignmentExpression))
                return RefuseAt(a, "PCS0533", $"Set `{m}` with `=`, `+=`, `-=`, `*=` or `/=`: `{m} = ...;`");
            string weight = Weight2DOf(m, true);
            if (weight == null)
                return "default";
            string value = Expression(a.Right);
            if (!simple)
            {
                string body = Rigidbody2DOn(m.Expression, m);
                if (body == null)
                    return "default";
                value = Weight2DValue(property.Name, body, weight) + " " + a.OperatorToken.Text.TrimEnd('=') + " (" + value + ")";
            }
            return (property.Name == "mass" ? UnitySetMass2D() : UnitySetInertia2D()) + "(" + weight + ", " + value + ")";
        }

        // ---- Helpers, written once into the output ----

        string UnityMass2D() => Use("UnityMass2D",
            "// Unity's Rigidbody2D.mass, read: the body's Weight's, or with Use Auto Mass a Dynamic body's colliders', as Box2D works\n" +
            "// it out of them, and 1 where they weigh nothing. Before Box2D has the body (the tick it's made), what the build\n" +
            "// worked out of them.\n" +
            "float UnityMass2D(Box2D.Body body, Box2D.Weight weight, Box2D.Physics physics)\n" +
            "{\n" +
            "    if (!weight.automatic || body.type != Box2D.BodyType.Dynamic)\n" +
            "    {\n" +
            "        return weight.mass;\n" +
            "    }\n" +
            "    float3 shapes = physics.ShapesWeightOf(body);\n" +
            "    if (shapes.z == 0)\n" +
            "    {\n" +
            "        return weight.mass;\n" +
            "    }\n" +
            "    return shapes.x > 0 ? shapes.x : 1;\n" +
            "}\n");

        string UnityInertia2D()
        {
            UnityMass2D();
            return Use("UnityInertia2D",
                "// Unity's Rigidbody2D.inertia, read: none for a body that isn't Dynamic; the Weight's where it's set; none where the\n" +
                "// body's turn is locked; else its colliders', as Box2D works it out of them, made as heavy as the body, and 1 where\n" +
                "// nothing solid weighs anything. Before Box2D has the body (the tick it's made), what the build worked out of its\n" +
                "// colliders for each kilogram.\n" +
                "float UnityInertia2D(Box2D.Body body, Box2D.Weight weight, Box2D.Physics physics)\n" +
                "{\n" +
                "    if (body.type != Box2D.BodyType.Dynamic)\n" +
                "    {\n" +
                "        return 0;\n" +
                "    }\n" +
                "    if (weight.inertia > 0 && weight.inertia <= 3.4028235E+38)\n" +
                "    {\n" +
                "        return weight.inertia;\n" +
                "    }\n" +
                "    if (body.fixedRotation)\n" +
                "    {\n" +
                "        return 0;\n" +
                "    }\n" +
                "    float mass = UnityMass2D(body, weight, physics);\n" +
                "    float3 shapes = physics.ShapesWeightOf(body);\n" +
                "    if (shapes.z == 0)\n" +
                "    {\n" +
                "        return weight.inertiaPerKilogram > 0 ? mass * weight.inertiaPerKilogram : 1;\n" +
                "    }\n" +
                "    if (shapes.y == 0)\n" +
                "    {\n" +
                "        return 1;\n" +
                "    }\n" +
                "    return mass == shapes.x ? shapes.y : shapes.y * (mass / shapes.x);\n" +
                "}\n");
        }

        string UnitySetMass2D() => Use("UnitySetMass2D",
            "// Unity's Rigidbody2D.mass, set: kept in the body's Weight, which Box2D is given before the step (Box2D.Weigh), from a\n" +
            "// ten-thousandth of a kilogram to a million, as Unity's clamps it. One that isn't a number or is infinite changes\n" +
            "// nothing, nor does any with Use Auto Mass, as in Unity.\n" +
            "void UnitySetMass2D(mut Box2D.Weight weight, float mass)\n" +
            "{\n" +
            "    if (weight.automatic || !(Math.Abs(mass) <= 3.4028235E+38))\n" +
            "    {\n" +
            "        return;\n" +
            "    }\n" +
            "    weight.mass = Math.Clamp(mass, 0.0001, 1000000);\n" +
            "}\n");

        string UnitySetInertia2D() => Use("UnitySetInertia2D",
            "// Unity's Rigidbody2D.inertia, set: kept in the body's Weight, which Box2D is given before the step (Box2D.Weigh),\n" +
            "// from a ten-thousandth to a million, as Unity's clamps it, through changes of its mass and colliders. One that isn't a\n" +
            "// number or is infinite changes nothing, as in Unity.\n" +
            "void UnitySetInertia2D(mut Box2D.Weight weight, float inertia)\n" +
            "{\n" +
            "    if (!(Math.Abs(inertia) <= 3.4028235E+38))\n" +
            "    {\n" +
            "        return;\n" +
            "    }\n" +
            "    weight.inertia = Math.Clamp(inertia, 0.0001, 1000000);\n" +
            "}\n");

        // The facts file's: whether any code names another object's body's mass or inertia
        string Weigh2DFacts() => weighsHanded2D ? ",\n  \"weighsEveryBody2D\": true" : "";
    }
}
