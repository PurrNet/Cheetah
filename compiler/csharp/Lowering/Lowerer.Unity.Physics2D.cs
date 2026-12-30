// The match's 2D body in simulated code, the package's PurrRigidbody2D, which has Unity's Rigidbody2D's members: the
// code's own entity's body, which purr baked from the object's PurrRigidbody2D into the Box2D package's Body
// (compiler/cli/unity_physics2d.inc). `GetComponent<PurrRigidbody2D>()` is that Body, handed to the method as a
// component is; its members are the Body's fields, or worked out of them (Unity's angles are degrees, the Body's
// radians); what it can't be is refused with why and what to write. A method that changes it runs before the
// package's step, as FixedUpdate runs before Unity's 2D physics', unless it says where it runs. The 3D's body is
// Lowerer.Unity.Physics.cs, which this follows; Unity's own Rigidbody2D is refused (Unity.Physics.Own).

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
        const string Rigidbody2DComponent = "Box2D.Body";

        // The simulation's 2D body as code names it: the package's PurrRigidbody2D (TwinOf). Unity's own Rigidbody2D is
        // Unity's physics', refused where the code names one (Unity.Physics.Own)
        static bool IsRigidbody2D(ITypeSymbol type) => TwinOf(type) == "Rigidbody2D";

        // Unity's RigidbodyType2D, which the simulation's code keeps as the package's BodyType: the same three names
        static bool IsRigidbodyType2D(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "RigidbodyType2D" && n.TypeKind == TypeKind.Enum && IsUnity(n);

        // ...and its RigidbodyConstraints2D, a number of Unity's bits as Unity numbers them (Freeze Position X 1, Y 2,
        // Freeze Rotation 4), which the Body keeps as its two locks and `fixedRotation` (UnityConstrain2D)
        static bool IsRigidbodyConstraints2D(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "RigidbodyConstraints2D" && n.TypeKind == TypeKind.Enum && IsUnity(n);

        // The Box2D package's Body as C# sees it (dev.purrnet.cheetah.generated's), which a Spawn makes for a Rigidbody2D
        static bool IsBody2D(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "Body" && n.TypeKind == TypeKind.Struct && n.ContainingNamespace?.Name == "Box2D";

        // The members that are a field of the Body, read and written as it
        static readonly Dictionary<string, string> Rigidbody2DFields = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["linearVelocity"] = "velocity", ["velocity"] = "velocity",
            ["linearVelocityX"] = "velocity.x", ["velocityX"] = "velocity.x",
            ["linearVelocityY"] = "velocity.y", ["velocityY"] = "velocity.y",
            ["position"] = "position",
            ["linearDamping"] = "linearDamping", ["drag"] = "linearDamping",
            ["angularDamping"] = "angularDamping", ["angularDrag"] = "angularDamping",
            ["gravityScale"] = "gravityScale",
            ["freezeRotation"] = "fixedRotation",
        };

        // The members that are a field of the Body in another unit: Unity's are degrees, the Body's radians
        static readonly Dictionary<string, string> Rigidbody2DDegrees = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["rotation"] = "angle", ["angularVelocity"] = "spin",
        };

        // ...the rest that lower...
        static readonly HashSet<string> Rigidbody2DMapped = new HashSet<string>(StringComparer.Ordinal)
        {
            "bodyType", "isKinematic", "collisionDetectionMode", "sleepMode", "constraints", "simulated", "centerOfMass", "worldCenterOfMass",
            "AddForce", "AddForceX", "AddForceY", "AddRelativeForce", "AddRelativeForceX", "AddRelativeForceY", "AddTorque",
            "SetRotation", "Sleep", "WakeUp", "IsSleeping", "IsAwake",
            "GetPoint", "GetRelativePoint", "GetVector", "GetRelativeVector",
            "MovePosition", "MoveRotation", "MovePositionAndRotation",
            "AddForceAtPosition", "GetPointVelocity", "GetRelativePointVelocity",
            "IsTouching", "IsTouchingLayers", "GetContacts", "OverlapPoint", "ClosestPoint", "Distance", "Cast", "Overlap", "OverlapCollider",
        };

        const string NotAQuery2D = "isn't supported in simulated code yet.";

        // ...and each that is refused, with why and what to write.
        static readonly Dictionary<string, string> Rigidbody2DRefused = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["useAutoMass"] = "can't be used in simulated code yet. Set it in the Inspector. When it's off, code can set `mass`.",
            ["useFullKinematicContacts"] = "can't be used in simulated code yet. Remove this line.",
            ["includeLayers"] = "isn't supported in simulated code yet.",
            ["excludeLayers"] = "isn't supported in simulated code yet.",
            ["sharedMaterial"] = "can't be used in simulated code. Set a collider's material instead: `GetComponent<Collider2D>().sharedMaterial = ice;`.",
            ["interpolation"] = "isn't needed here. Simulated objects are always interpolated, so remove this line.",
            ["attachedColliderCount"] = "isn't supported in simulated code yet.",
            ["totalForce"] = "isn't supported in simulated physics. Store the forces you add in a field.",
            ["totalTorque"] = "isn't supported in simulated physics. Store the torques you add in a field.",
            ["localToWorldMatrix"] = "isn't supported in simulated code. Use `rb.GetRelativePoint(point)` or `rb.GetRelativeVector(vector)`.",
            ["GetAttachedColliders"] = NotAQuery2D,
            [".ctor"] = "can't be created in simulated code. Add a PurrRigidbody2D to the object in the Inspector.",
        };

        string Rigidbody2DRefusal(SyntaxNode at, string name, string why) =>
            RefuseAt(at, "PCS0533", $"`PurrRigidbody2D.{name}` {why}");

        // `rb.interpolation = RigidbodyInterpolation2D.Interpolate;`, as Unity's tutorials write it in Awake: how Unity
        // shows the body between its steps, which the runner does for every simulated object itself, so the line is
        // nothing (Facts.Consumed), and nothing of the body is read or written in it (KeptLines). A statement of its own,
        // of a value with no call in it; any other use is refused (Rigidbody2DRefused)
        void InterpolationSets2D(Facts f)
        {
            if (f.Identity == null)
                return;
            foreach (var node in Seen(f))
            {
                if (!(node is ExpressionStatementSyntax line) || !(Strip(line.Expression) is AssignmentExpressionSyntax set) || !set.IsKind(SyntaxKind.SimpleAssignmentExpression)
                    || !(Strip(set.Left) is MemberAccessExpressionSyntax m) || !(f.Model.GetSymbolInfo(m).Symbol is IPropertySymbol p) || p.Name != "interpolation"
                    || !IsRigidbody2D(p.ContainingType)
                    || set.Right.DescendantNodesAndSelf().Any(n => n is InvocationExpressionSyntax || n is AssignmentExpressionSyntax || n is ObjectCreationExpressionSyntax
                        || n is PrefixUnaryExpressionSyntax u && (u.IsKind(SyntaxKind.PreIncrementExpression) || u.IsKind(SyntaxKind.PreDecrementExpression))
                        || n is PostfixUnaryExpressionSyntax))
                    continue;
                f.Consumed.Add(line);
                f.KeptLines.Add(line);
            }
        }

        // The Body a Rigidbody2D is: the code's own entity's, which it is handed (a local of
        // `GetComponent<Rigidbody2D>()`, the call itself, or a field that keeps it), or another entity's through a
        // reference, as an Edit's block names it or a copy read through the World (Unity.Physics.Kept, BodyHeld); null,
        // said, for any other, and for a change through a reference that isn't a statement of its own
        string Rigidbody2DOn(ExpressionSyntax receiver, SyntaxNode at, bool changes = false)
        {
            if (code != null && receiver != null && BoundOf(receiver, code) is Bound bound && IsRigidbody2D(bound.Type))
                return Expression(receiver);
            if (BodyHeld(receiver, at, changes, out bool refused) is string held)
                return held;
            if (refused)
                return null;
            RefuseAt(at, "PCS0533", receiver == null || code == null
                ? "Use `GetComponent<PurrRigidbody2D>()` in a method that runs for its entity."
                : $"Simulated code can't use `{receiver}` here. Use `GetComponent<PurrRigidbody2D>()` for this entity, or a reference for another, like `other.GetComponentInParent<PurrRigidbody2D>()`.");
            return null;
        }

        // `rb.linearVelocity`, `rb.rotation`, `rb.bodyType`: read, or written as a field of the Body. Null for what
        // isn't a Rigidbody2D's.
        string Rigidbody2DProperty(ExpressionSyntax m, ISymbol symbol)
        {
            if (!IsRigidbody2D(symbol.ContainingType))
                return m is MemberAccessExpressionSyntax access ? Physics2DMember(access, symbol) : null;
            string name = symbol.Name;
            if (Rigidbody2DRefused.TryGetValue(name, out var why))
                return Rigidbody2DRefusal(m, name, why);
            if (Rigidbody2DCenters.Contains(name) && IsWritten(m))
                return Rigidbody2DRefusal(m, name, CenterOfMassSet2D);
            // Its mass and inertia, its Weight's (Unity.Physics2D.Weight)
            if (Rigidbody2DWeights.Contains(name))
                return Weight2DRead(m, name);
            string body = Rigidbody2DOn(ReceiverOf(m), m, IsWritten(m));
            if (body == null)
                return "default";
            if (name == "rewind")
                return body + ".rewind";
            if (Rigidbody2DFields.TryGetValue(name, out var field))
                return body + "." + field;
            if (Rigidbody2DCenters.Contains(name))
                return Rigidbody2DCenterRead(body, name == "worldCenterOfMass");
            if (IsWritten(m))
                return RefuseAt(m, "PCS0533", $"Set all of `{m}` at once: `{m} = ...;`");
            if (Rigidbody2DDegrees.TryGetValue(name, out var radians))
                return "Math.Degrees(" + body + "." + radians + ")";
            switch (name)
            {
                case "bodyType":
                    return body + ".type";
                case "isKinematic":
                    return "(" + body + ".type == Box2D.BodyType.Kinematic)";
                case "collisionDetectionMode":
                    return Rigidbody2DRefusal(m, name, "can't be read in simulated code. Keep the mode you set in a field and read that.");
                case "sleepMode":
                    return Rigidbody2DRefusal(m, name, "can't be read in simulated code. Keep the mode you set in a field and read that.");
                case "constraints":
                    return UnityConstraints2D() + "(" + body + ")";
                case "simulated":
                    // Out of the physics, keeping its speeds, while the Body is paused (the Box2D package's Body)
                    return "!" + body + ".paused";
            }
            return Rigidbody2DRefusal(m, name, "has no simulated version.");
        }

        // `rb.rotation = degrees`, `rb.bodyType = type`, `rb.isKinematic = value`, a mode set: what the Body keeps of
        // each. Null for any other assignment.
        string Rigidbody2DAssignment(AssignmentExpressionSyntax a)
        {
            // A collider's `enabled` (Unity.Physics2D.Colliders)
            if (Collider2DSwitch(a) is string switched)
                return switched;
            // ...and a one-way platform turned (Unity.Physics2D.Platform)
            if (PlatformSet(a) is string turned)
                return turned;
            // ...its material and offset (Unity.Physics2D.Materials)
            if (Collider2DShapeSet(a) is string shaped)
                return shaped;
            // Its mass or inertia set (Unity.Physics2D.Weight)
            if (Weight2DAssignment(a) is string weighed)
                return weighed;
            if (!(Strip(a.Left) is MemberAccessExpressionSyntax m) || !(model.GetSymbolInfo(m).Symbol is IPropertySymbol property) || !IsRigidbody2D(property.ContainingType)
                || property.Name == "rewind" || Rigidbody2DFields.ContainsKey(property.Name) || Rigidbody2DRefused.ContainsKey(property.Name))
                return null;
            if (Rigidbody2DCenters.Contains(property.Name))
                return Rigidbody2DRefusal(m, property.Name, CenterOfMassSet2D);
            string body = Rigidbody2DOn(m.Expression, m, true);
            if (body == null)
                return "default";
            // An angle or a turning speed: Unity's degrees, the Body's radians. Adding degrees adds their radians, and
            // a scale is the same of either
            if (Rigidbody2DDegrees.TryGetValue(property.Name, out var radians))
            {
                if (!(a.Parent is ExpressionStatementSyntax || IsChainLine(a)))
                    return RefuseAt(a, "PCS0533", $"Set `{m}` in its own statement: `{m} = ...;`");
                string field = body + "." + radians;
                string value = Expression(a.Right);
                switch (a.Kind())
                {
                    case SyntaxKind.SimpleAssignmentExpression:
                        return field + " = Math.Radians(" + value + ")";
                    case SyntaxKind.AddAssignmentExpression:
                    case SyntaxKind.SubtractAssignmentExpression:
                        return field + " " + a.OperatorToken.Text + " Math.Radians(" + value + ")";
                    case SyntaxKind.MultiplyAssignmentExpression:
                    case SyntaxKind.DivideAssignmentExpression:
                        return field + " " + a.OperatorToken.Text + " " + value;
                }
                return RefuseAt(a, "PCS0533", $"`{a.OperatorToken.Text}` isn't supported for `{m}`. Write `{m} = ...;`.");
            }
            // The constraints, any number of Unity's bits: the Body's locks and `fixedRotation` (UnityConstrain2D), and
            // `|=`, `&=` and `^=` of what it has
            if (property.Name == "constraints")
            {
                if (!(a.Parent is ExpressionStatementSyntax || IsChainLine(a)))
                    return RefuseAt(a, "PCS0533", $"Set `{m}` in its own statement: `{m} = ...;`");
                string value = Expression(a.Right);
                switch (a.Kind())
                {
                    case SyntaxKind.SimpleAssignmentExpression:
                        return UnityConstrain2D() + "(" + body + ", " + value + ")";
                    case SyntaxKind.OrAssignmentExpression:
                    case SyntaxKind.AndAssignmentExpression:
                    case SyntaxKind.ExclusiveOrAssignmentExpression:
                        return UnityConstrain2D() + "(" + body + ", " + UnityConstraints2D() + "(" + body + ") " + a.OperatorToken.Text.TrimEnd('=') + " (" + value + "))";
                }
                return RefuseAt(a, "PCS0533", $"Set `{m}` with `=`, `|=`, `&=` or `^=`: `{m} = ...;`");
            }
            if (!a.IsKind(SyntaxKind.SimpleAssignmentExpression))
                return RefuseAt(a, "PCS0533", $"Set all of `{m}` at once: `{m} = ...;`");
            switch (property.Name)
            {
                case "bodyType":
                    // The package's BodyType has Unity's three names (Lowerer.Types.cs, Lowerer.Expressions.cs)
                    BodyType2DSet(a.Right); // (Unity.Physics.OwnBody)
                    return body + ".type = " + Expression(a.Right);
                case "isKinematic":
                    if (!(a.Parent is ExpressionStatementSyntax || IsChainLine(a)))
                        return RefuseAt(a, "PCS0533", $"Set `{m}` in its own statement: `{m} = ...;`");
                    return body + ".type = " + UnityKinematic2D() + "(" + Expression(a.Right) + ")";
                case "simulated":
                    if (!(a.Parent is ExpressionStatementSyntax || IsChainLine(a)))
                        return RefuseAt(a, "PCS0533", $"Set `{m}` in its own statement: `{m} = ...;`");
                    return body + ".paused = !(" + Expression(a.Right) + ")";
            }
            if (!(a.Parent is ExpressionStatementSyntax || IsChainLine(a)))
                return RefuseAt(a, "PCS0533", $"Set `{m}` in its own statement: `{m} = ...;`");
            // A mode: a constant where it's set, as what the Body keeps of it is settled when the code is compiled
            var said = model.GetConstantValue(Strip(a.Right));
            var type = model.GetTypeInfo(Strip(a.Right)).Type;
            if (!said.HasValue || type == null || type.TypeKind != TypeKind.Enum)
            {
                string example = property.Name == "collisionDetectionMode" ? "CollisionDetectionMode2D.Continuous" : "RigidbodySleepMode2D.NeverSleep";
                return RefuseAt(a.Right, "PCS0533", $"Write the value directly: `{m} = {example};`");
            }
            long value2 = Convert.ToInt64(said.Value);
            switch (property.Name)
            {
                case "collisionDetectionMode":
                    // Box2D sweeps every fast body against what doesn't move, as Discrete is in Unity's own 2D physics
                    // too; a bullet against what moves, as Continuous is (the bake's pick, unity_physics2d.inc)
                    return body + ".bullet = " + (value2 == 1 ? "true" : "false");
                case "sleepMode":
                    // Never Sleep: no speed is slow enough. Start Awake and Start Asleep are how it starts, which a
                    // body set so now has done: it falls asleep at the package's speed, as the bake's are
                    return body + ".sleepSpeed = " + (value2 == 0 ? "0" : "0.05");
            }
            return null;
        }

        // A Rigidbody2D's method. Null for what isn't a Rigidbody2D's.
        string Rigidbody2DCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!IsRigidbody2D(method.ContainingType))
                return Physics2DCall(call, method);
            // IsTouching, IsTouchingLayers, GetContacts (Unity.Physics2D.Touches)
            if (TouchQuery2D(call, method) is string touched)
                return touched;
            string name = method.Name;
            if (Rigidbody2DRefused.TryGetValue(name, out var why))
                return Rigidbody2DRefusal(call, name, why);
            if (!Rigidbody2DMapped.Contains(name))
                return Rigidbody2DRefusal(call, name, "has no simulated version.");
            if (Rigidbody2DMoves.Contains(name))
                return Rigidbody2DMove(call, method);
            string body = Rigidbody2DOn(ReceiverOf(call), call, ChangesBody2D(method));
            if (body == null)
                return "default";
            var arguments = call.ArgumentList.Arguments;
            var parameters = method.Parameters;
            if (arguments.Any(a => a.NameColon != null) || arguments.Count > parameters.Length)
                return RefuseAt(call, "PCS0533", $"`{name}` can't use argument names in simulated code. Pass them in order.");
            if (Rigidbody2DPoints.Contains(name))
                return Rigidbody2DAtPoint(call, method, body);
            switch (name)
            {
                case "Sleep":
                    return body + ".asleep = true";
                case "WakeUp":
                    return body + ".asleep = false";
                case "IsSleeping":
                    return body + ".asleep";
                case "IsAwake":
                    return "!" + body + ".asleep";
                case "SetRotation":
                    // Degrees, or a rotation whose turn about z is the body's, as the package reads a Transform's
                    return body + ".angle = " + (parameters[0].Type.SpecialType == SpecialType.System_Single
                        ? "Math.Radians(" + Expression(arguments[0].Expression) + ")"
                        : UnityAngle2D() + "(" + Expression(arguments[0].Expression) + ")");
                // A point or a direction from the body's own axes to the world's, and back: its position and angle,
                // which Unity's take too (not its center of mass)
                case "GetRelativePoint":
                    return "(" + body + ".position + " + UnityRotate2D() + "(" + body + ".angle, " + Expression(arguments[0].Expression) + "))";
                case "GetPoint":
                    return UnityRotate2D() + "(-" + body + ".angle, (" + Expression(arguments[0].Expression) + ") - " + body + ".position)";
                case "GetRelativeVector":
                    return UnityRotate2D() + "(" + body + ".angle, " + Expression(arguments[0].Expression) + ")";
                case "GetVector":
                    return UnityRotate2D() + "(-" + body + ".angle, " + Expression(arguments[0].Expression) + ")";
            }
            // AddForce, AddRelativeForce and their X and Y, AddTorque: a vector, a number on an axis, or a torque, and
            // a mode
            string value = Expression(arguments[0].Expression);
            string vector = name.EndsWith("X", StringComparison.Ordinal) ? "float2(" + value + ", 0)"
                : name.EndsWith("Y", StringComparison.Ordinal) ? "float2(0, " + value + ")" : value;
            string mode = ForceMode2DOf(call, method);
            if (mode == null)
                return "default";
            bool torque = name == "AddTorque";
            if (name.StartsWith("AddRelative", StringComparison.Ordinal))
                vector = UnityRotate2D() + "(" + body + ".angle, " + vector + ")";
            // Force over the step, or an impulse at once: the Body's impulse, which the package gives it at the next
            // step, once (its mass divides it, and its inertia a torque's), and wakes it; a Kinematic or a Static body
            // takes none, as Unity's. A torque is the package's radians, as Unity's own 2D physics takes it
            string impulse = body + "." + (torque ? "turn" : "impulse");
            if (mode == "Force")
                return impulse + " += (" + vector + ") * " + code.TimeName + ".dt";
            return impulse + " += " + vector;
        }

        // The ForceMode2D a call says (Force where it says none), or null, said, where it isn't a constant
        string ForceMode2DOf(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var parameters = method.Parameters;
            int at = parameters.Length - 1;
            if (parameters.Length == 0 || parameters[at].Type.Name != "ForceMode2D" || call.ArgumentList.Arguments.Count <= at)
                return "Force";
            var said = call.ArgumentList.Arguments[at].Expression;
            if (model.GetSymbolInfo(Strip(said)).Symbol is IFieldSymbol mode && mode.ContainingType?.Name == "ForceMode2D" && IsUnity(mode.ContainingType))
                return mode.Name;
            RefuseAt(said, "PCS0533", "Write the ForceMode2D directly in the call, like `ForceMode2D.Impulse`.");
            return null;
        }

        // What a method's facts take of a Rigidbody2D's call: the Body it changes or reads, and the tick's length for a
        // force over the step (Identity.Facts, Call)
        void Rigidbody2DFacts(Facts f, InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!IsRigidbody2D(method.ContainingType) || !Rigidbody2DMapped.Contains(method.Name))
                return;
            if (Rigidbody2DMoves.Contains(method.Name))
            {
                Rigidbody2DMoveFacts(f, call);
                return;
            }
            // A push at a point or a point's speed takes the center of mass, which the package's world has (Unity.Physics2D.Points)
            if (Rigidbody2DPoints.Contains(method.Name))
                Raise(ref f.Physics2D, Access.Read);
            var bound = BoundOf(ReceiverOf(call), f);
            bool reads = ReadsBody2D(method);
            if (bound != null)
                bound.Use = Max(bound.Use, reads ? Access.Read : Access.Write);
            else
                BodyReached(f, call, method);
            if (method.Name.StartsWith("Add", StringComparison.Ordinal))
            {
                var parameters = method.Parameters;
                int at = parameters.Length - 1;
                bool moded = parameters.Length > 0 && parameters[at].Type.Name == "ForceMode2D" && call.ArgumentList.Arguments.Count > at;
                string mode = !moded ? "Force" : (f.Model.GetSymbolInfo(Strip(call.ArgumentList.Arguments[at].Expression)).Symbol as IFieldSymbol)?.Name;
                // A tick's worth of it, by the tick's own length (`time.dt`): the step's, which a match's time scale
                // doesn't change, where `Time.deltaTime` is scaled (Identity.TimeScale)
                if (mode == "Force")
                    f.UsesTick = true;
            }
        }

        // Unity's constraints as the Body keeps them, and back
        string UnityConstrain2D() => Use("UnityConstrain2D",
            "// Unity's Rigidbody2D.constraints as the body's locks: Freeze Position X (1) and Y (2), and Freeze Rotation (4). An\n" +
            "// axis frozen stops along it at once, as Unity's reads it.\n" +
            "void UnityConstrain2D(mut Box2D.Body body, int constraints)\n" +
            "{\n" +
            "    body.lockPositionX = (constraints & 1) != 0;\n" +
            "    body.lockPositionY = (constraints & 2) != 0;\n" +
            "    body.fixedRotation = (constraints & 4) != 0;\n" +
            "    if (body.lockPositionX) body.velocity.x = 0;\n" +
            "    if (body.lockPositionY) body.velocity.y = 0;\n" +
            "    if (body.fixedRotation) body.spin = 0;\n" +
            "}\n");

        string UnityConstraints2D() => Use("UnityConstraints2D",
            "// ...and the body's locks as Unity's Rigidbody2D.constraints.\n" +
            "int UnityConstraints2D(Box2D.Body body)\n" +
            "{\n" +
            "    mut int constraints = 0;\n" +
            "    if (body.lockPositionX) constraints |= 1;\n" +
            "    if (body.lockPositionY) constraints |= 2;\n" +
            "    if (body.fixedRotation) constraints |= 4;\n" +
            "    return constraints;\n" +
            "}\n");

        // A field of Unity's RigidbodyType2D: refused, as the bake writes a field's enum by Unity's numbers, which the
        // package's BodyType has in another order (Lowerer.Types.cs). Its name in code otherwise
        string RigidbodyType2DName(INamedTypeSymbol type, SyntaxNode at) =>
            namingField ? TypeRefused(type, at, "A RigidbodyType2D field isn't supported yet. Use a `bool` like `public bool kinematic;` and set `rb.bodyType` from it.") : "Box2D.BodyType";

        // Unity's 0, `default(RigidbodyType2D)`, which is the package's Static
        const string NoType2D = "Box2D.BodyType.Dynamic";

        // ---- Helpers, written once into the output ----

        string UnityKinematic2D() => Use("UnityKinematic2D",
            "// Unity's Rigidbody2D.isKinematic as the body's type: Kinematic, or Dynamic, as Unity's sets it. A body made\n" +
            "// Kinematic goes on at the speed it had, as Unity's 2D one does.\n" +
            "Box2D.BodyType UnityKinematic2D(bool kinematic)\n" +
            "{\n" +
            "    if (kinematic)\n" +
            "    {\n" +
            "        return Box2D.BodyType.Kinematic;\n" +
            "    }\n" +
            "    return Box2D.BodyType.Dynamic;\n" +
            "}\n");

        string UnityRotate2D() => Use("UnityRotate2D",
            "// A direction turned by an angle in radians, counterclockwise: from a 2D body's own axes to the world's.\n" +
            "float2 UnityRotate2D(float angle, float2 v)\n" +
            "{\n" +
            "    float c = Math.Cos(angle);\n" +
            "    float s = Math.Sin(angle);\n" +
            "    return float2(c * v.x - s * v.y, s * v.x + c * v.y);\n" +
            "}\n");

        string UnityAngle2D() => Use("UnityAngle2D",
            "// A rotation's turn about z, in radians from -pi to pi, as the Box2D package reads a Transform's.\n" +
            "float UnityAngle2D(quaternion rotation)\n" +
            "{\n" +
            "    var q = rotation.value;\n" +
            "    var sign = q.w < 0 ? -1.0 : 1.0;\n" +
            "    return 2 * Math.Atan2(q.z * sign, q.w * sign);\n" +
            "}\n");

        // Every public member of Unity's Rigidbody2D (the stand-in written from Unitys' own) is mapped or refused with
        // its reason: what a newer Unity adds, and what a table here names that Rigidbody2D doesn't have, is listed.
        public static IReadOnlyList<string> Rigidbody2DCoverage(Compilation compilation)
        {
            var problems = new List<string>();
            var rigidbody = compilation.GetTypeByMetadataName("UnityEngine.Rigidbody2D");
            if (rigidbody == null)
            {
                problems.Add("UnityEngine.Rigidbody2D isn't referenced");
                return problems;
            }
            var members = new HashSet<string>(rigidbody.GetMembers().Where(m => m.DeclaredAccessibility == Accessibility.Public && !m.IsImplicitlyDeclared
                && !(m is IMethodSymbol method && method.MethodKind != MethodKind.Ordinary && method.MethodKind != MethodKind.Constructor)).Select(m => m.Name), StringComparer.Ordinal);
            foreach (var name in members.OrderBy(n => n, StringComparer.Ordinal))
            {
                bool mapped = Rigidbody2DFields.ContainsKey(name) || Rigidbody2DDegrees.ContainsKey(name) || Rigidbody2DMapped.Contains(name) || Rigidbody2DWeights.Contains(name);
                if (mapped == Rigidbody2DRefused.ContainsKey(name))
                    problems.Add(mapped ? $"Rigidbody2D.{name} is both mapped and refused" : $"Rigidbody2D.{name} is neither mapped nor refused with a reason");
            }
            foreach (var name in Rigidbody2DFields.Keys.Concat(Rigidbody2DDegrees.Keys).Concat(Rigidbody2DMapped).Concat(Rigidbody2DWeights).Concat(Rigidbody2DRefused.Keys).Where(n => !members.Contains(n)).OrderBy(n => n, StringComparer.Ordinal))
                problems.Add($"Rigidbody2D.{name} is in the lowering's table, and Unity's Rigidbody2D has none");
            return problems;
        }
    }
}
