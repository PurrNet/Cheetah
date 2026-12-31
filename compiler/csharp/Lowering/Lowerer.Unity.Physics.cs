// The match's body in simulated code, the package's PurrRigidbody, which has Unity's Rigidbody's members: the code's
// own entity's body, which purr baked from the object's PurrRigidbody into the Box3D package's Body
// (compiler/cli/unity_physics.inc). `GetComponent<PurrRigidbody>()` is that Body, handed to the method as a component
// is; its members are the Body's fields, or worked out of them; what it can't be is refused with why and what to
// write. A method that changes it runs before the package's step, as FixedUpdate runs before PhysX's, unless it says
// where it runs. Unity's own Rigidbody is Unity's physics', refused (Unity.Physics.Own).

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
        const string RigidbodyComponent = "Box3D.Body";

        // The simulation's body as code names it: the package's PurrRigidbody, the component on the object. Unity's own
        // Rigidbody is Unity's physics', which the match has none of: refused where the code names one (Unity.Physics.Own)
        static bool IsRigidbody(ITypeSymbol type) => TwinOf(type) == "Rigidbody";

        // The package's own components that are the match's bodies, joints and wheels: its body, its 2D body and its joints
        // (unity/dev.purrnet.cheetah/Runtime/Api). Each is named Purr before Unity's name and has Unity's members
        // under Unity's names, so each is lowered by the tables that name Unity's.
        static readonly HashSet<string> Twins = new HashSet<string>(StringComparer.Ordinal)
        {
            "Rigidbody", "Rigidbody2D", "Joint", "HingeJoint", "FixedJoint", "SpringJoint", "CharacterJoint", "ConfigurableJoint", "WheelCollider",
        };

        // ...and its 2D joints, which have their own tables (Unity.Physics2D.Joints)
        static readonly HashSet<string> Twins2D = new HashSet<string>(StringComparer.Ordinal)
        {
            "Joint2D", "AnchoredJoint2D", "HingeJoint2D", "FixedJoint2D", "DistanceJoint2D", "SpringJoint2D", "SliderJoint2D", "WheelJoint2D", "FrictionJoint2D",
        };

        static string PurrNamed(ITypeSymbol type, HashSet<string> among) =>
            type is INamedTypeSymbol n && n.Name.StartsWith("Purr", StringComparison.Ordinal) && among.Contains(n.Name.Substring(4))
            && NamespaceEquals(n.ContainingNamespace, "PurrNet.Cheetah") ? n.Name.Substring(4) : null;

        // One of the package's joints, 3D or 2D
        static bool IsAnyJoint(ITypeSymbol type) => IsUnityJoint(type) || IsJoint2D(type);

        // Unity's name of the type one of them stands for (`HingeJoint` for PurrHingeJoint), or null for any other type
        static string TwinOf(ITypeSymbol type) => PurrNamed(type, Twins);

        // A type of the physics by the name the tables have it under: Unity's, for Unity's own and for the package's
        static string PhysicsName(ITypeSymbol type) => TwinOf(type) ?? type.Name;

        // What is said of one of the package's joints asked for as no single component of its object is (a
        // GetComponentInChildren, AddComponent of a 2D base): null for any other type
        static string TwinJointWords(ITypeSymbol type) => !IsAnyJoint(type) ? null
            : $"`{type.Name}` can only be found on one object. Use `GetComponent<{type.Name}>()` or `other.GetComponent<{type.Name}>()`.";

        // The package's Body as C# sees it (dev.purrnet.cheetah.generated's), which a Spawn makes for a Rigidbody
        static bool IsBody(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "Body" && n.TypeKind == TypeKind.Struct && n.ContainingNamespace?.Name == "Box3D";

        // A component a Spawn makes that is the one an identity needs, as another type: the Body for a Rigidbody, the
        // package's CharacterController for Unity's (Unity.Controller)
        static bool StandsFor(ITypeSymbol made, ITypeSymbol needed) => IsRigidbody(needed) && IsBody(made) || IsRigidbody2D(needed) && IsBody2D(made)
                                                                       || IsCharacterController(needed) && IsPackageController(made)
                                                                       || IsWheel(needed) && IsPackageWheel(made) // (Unity.Physics.Wheels)
                                                                       || IsCar(needed) && IsPackageCar(made) // (Unity.Physics.Cars)
                                                                       || IsPurrAnimator(needed) && IsAnimated(made) // (Unity.Animator)
                                                                       || IsPackageAgent(made, needed); // (Unity.Agents)

        // What a Spawn writes to make what an identity needs
        static string SpawnedAs(ITypeSymbol needed) => IsRigidbody(needed) ? "PurrNet.Cheetah.Game.Box3D.Body" : IsRigidbody2D(needed) ? "PurrNet.Cheetah.Game.Box2D.Body"
            : IsWheel(needed) ? "PurrNet.Cheetah.Game.Box3D.Wheel" : IsCar(needed) ? "PurrNet.Cheetah.Game.Box3D.Car" : IsCharacterController(needed) ? "PurrNet.Cheetah.Game.Box3D.CharacterController" : IsPurrAnimator(needed) ? "PurrNet.Cheetah.Game.Animator.Animated" : AgentOf(needed) is AgentWords agent ? "PurrNet.Cheetah.Game." + agent.Component : WrittenAs(needed);

        // A type as the game's code can write it: by its name where its namespace is one a game's file uses (none,
        // Unity's, the API's), else in full: a package's component (`PurrNet.Cheetah.Game.Box3D.Target`, which a
        // MoveRotation needs beside the body) is in no namespace the file names, and its name alone wouldn't compile
        static string WrittenAs(ITypeSymbol type)
        {
            string space = type.ContainingNamespace == null || type.ContainingNamespace.IsGlobalNamespace ? "" : type.ContainingNamespace.ToDisplayString();
            return space == "" || space == "UnityEngine" || space == "PurrNet.Cheetah" ? type.Name : type.ToDisplayString();
        }

        // The members that are a field of the Body, read and written as it
        static readonly Dictionary<string, string> RigidbodyFields = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["linearVelocity"] = "velocity", ["velocity"] = "velocity", ["angularVelocity"] = "angularVelocity",
            ["position"] = "position", ["rotation"] = "rotation",
            ["linearDamping"] = "linearDamping", ["drag"] = "linearDamping",
            ["angularDamping"] = "angularDamping", ["angularDrag"] = "angularDamping",
            ["automaticCenterOfMass"] = "automaticCenterOfMass",
        };

        // ...the rest that lower...
        static readonly HashSet<string> RigidbodyMapped = new HashSet<string>(StringComparer.Ordinal)
        {
            "isKinematic", "useGravity", "collisionDetectionMode", "mass", "centerOfMass", "constraints", "freezeRotation", "maxAngularVelocity",
            "AddForce", "AddRelativeForce", "AddTorque", "AddRelativeTorque", "Sleep", "WakeUp", "IsSleeping", "ResetCenterOfMass",
            "MovePosition", "MoveRotation", "Move",
            "AddForceAtPosition", "AddExplosionForce", "GetPointVelocity", "GetRelativePointVelocity", "ClosestPointOnBounds", "worldCenterOfMass",
            "SweepTest", "SweepTestAll",
        };

        const string Inertia = "isn't supported in simulated code. The collider shapes and mass decide it.";
        const string NoSpeedLimit = "isn't supported in simulated code. Limit the speed in a [Simulate] method: `if (rb.linearVelocity.magnitude > top) rb.linearVelocity = rb.linearVelocity.normalized * top;`.";

        // ...and each that is refused, with why and what to write.
        static readonly Dictionary<string, string> RigidbodyRefused = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["SetDensity"] = "does nothing. Set `rb.mass` instead.",
            ["inertiaTensor"] = Inertia, ["inertiaTensorRotation"] = Inertia, ["automaticInertiaTensor"] = Inertia, ["ResetInertiaTensor"] = Inertia,
            ["detectCollisions"] = "isn't supported in simulated code yet. Use a collider with Is Trigger instead.",
            ["includeLayers"] = OneCollidersLayers,
            ["excludeLayers"] = OneCollidersLayers,
            ["interpolation"] = "isn't needed. Simulated objects are always interpolated, so remove this line.",
            ["maxLinearVelocity"] = NoSpeedLimit,
            ["SetMaxAngularVelocity"] = "is an old name in Unity. Set `rb.maxAngularVelocity` instead.",
            ["maxDepenetrationVelocity"] = "isn't supported in simulated physics. Remove this line.",
            ["sleepThreshold"] = "isn't supported in simulated physics. Call `rb.Sleep()` to put the body to sleep.",
            ["solverIterations"] = "isn't supported in simulated physics. Remove this line.",
            ["solverVelocityIterations"] = "isn't supported in simulated physics. Remove this line.",
            ["GetAccumulatedForce"] = "isn't supported in simulated physics. Store the forces you add in a field.",
            ["GetAccumulatedTorque"] = "isn't supported in simulated physics. Store the torques you add in a field.",
            ["PublishTransform"] = "isn't needed in simulated code. Read `rb.position` instead.",
            [".ctor"] = "can't be created in simulated code. Add a PurrRigidbody to the object in the Inspector.",
        };

        string RigidbodyRefusal(SyntaxNode at, string name, string why) =>
            RefuseAt(at, "PCS0533", $"`PurrRigidbody.{name}` {why}");

        // The Body a Rigidbody is: the code's own entity's, which it is handed (a local of `GetComponent<Rigidbody>()`,
        // the call itself, a field that keeps it), or another entity's through a reference, which `changes` changes
        // (Unity.Physics.Kept); null, said, for any other
        string RigidbodyOn(ExpressionSyntax receiver, SyntaxNode at, bool changes = false)
        {
            if (code != null && receiver != null && BoundOf(receiver, code) is Bound bound && IsRigidbody(bound.Type))
                return Expression(receiver);
            if (BodyHeld(receiver, at, changes, out bool refused) is string held)
                return held;
            if (refused)
                return null;
            RefuseAt(at, "PCS0533", receiver == null || code == null
                ? "Use `GetComponent<PurrRigidbody>()` in a method that runs for its entity."
                : $"Simulated code can't use `{receiver}` here. Use `GetComponent<PurrRigidbody>()` for this entity, or a reference for another, like `other.GetComponentInParent<PurrRigidbody>()`.");
            return null;
        }

        // `rb.linearVelocity`, `rb.isKinematic`: read, or written as a field of the Body. Null for what isn't a
        // Rigidbody's.
        string RigidbodyProperty(ExpressionSyntax m, ISymbol symbol)
        {
            if (!IsRigidbody(symbol.ContainingType))
                return m is MemberAccessExpressionSyntax access ? PhysicsMember(access, symbol) : null;
            string name = symbol.Name;
            if (RigidbodyRefused.TryGetValue(name, out var why))
                return RigidbodyRefusal(m, name, why);
            // Its constraints, kept in its BodySettings (Unity.Physics.Constraints)
            if (RigidbodyLocks.Contains(name))
                return ConstraintsRead(m, name);
            string body = RigidbodyOn(ReceiverOf(m), m, IsWritten(m));
            if (body == null)
                return "default";
            if (name == "rewind")
                return body + ".rewind";
            if (RigidbodyFields.TryGetValue(name, out var field))
                return body + "." + field;
            if (IsWritten(m))
                return RefuseAt(m, "PCS0533", $"Set all of `{m}` at once: `{m} = ...;`");
            switch (name)
            {
                case "isKinematic":
                    return "(" + body + ".type == Box3D.BodyType.Kinematic)";
                case "useGravity":
                    return "(" + body + ".gravityScale != 0)";
                case "mass":
                    return body + ".mass";
                case "centerOfMass":
                    return RigidbodyCenterRead(body, false);
                case "worldCenterOfMass":
                    return RigidbodyCenterRead(body, true);
                case "maxAngularVelocity":
                    return SpinLimitRead(body);
                case "collisionDetectionMode":
                    return RigidbodyRefusal(m, name, "can't be read in simulated code. Keep the mode you set in a field and read that.");
            }
            return RigidbodyRefusal(m, name, "has no simulated version.");
        }

        // `rb.isKinematic = value`, `rb.useGravity = value`, `rb.collisionDetectionMode = mode`: what the Body keeps of
        // each. Null for any other assignment.
        string RigidbodyAssignment(AssignmentExpressionSyntax a)
        {
            if (PhysicsAssignment(a) is string ray)
                return ray;
            if (KeptBodyAssigned(a) is string kept)
                return kept;
            // Its constraints set (Unity.Physics.Constraints)
            if (ConstraintsAssignment(a) is string locked)
                return locked;
            if (!(Strip(a.Left) is MemberAccessExpressionSyntax m) || !(model.GetSymbolInfo(m).Symbol is IPropertySymbol property) || !IsRigidbody(property.ContainingType)
                || property.Name == "rewind" || RigidbodyFields.ContainsKey(property.Name) || RigidbodyRefused.ContainsKey(property.Name))
                return null;
            string body = RigidbodyOn(m.Expression, m, true);
            if (body == null)
                return "default";
            // `rb.mass *= 2`: the mass worked out of the body's, and kept as Unity keeps one it is given. So its top spin
            bool worked = (property.Name == "mass" || property.Name == "maxAngularVelocity") && CompoundOperator(a) != null;
            if (!a.IsKind(SyntaxKind.SimpleAssignmentExpression) && !worked)
                return RefuseAt(a, "PCS0533", $"Set all of `{m}` at once: `{m} = ...;`");
            if (!IsStatementOfItsOwn(a))
                return RefuseAt(a, "PCS0533", $"Set `{m}` in its own statement: `{m} = ...;`");
            switch (property.Name)
            {
                case "mass":
                    return body + ".mass = " + UnityMass() + "(" + body + ".mass, " + (worked ? body + ".mass " + CompoundOperator(a) + " (" + Expression(a.Right) + ")" : Expression(a.Right)) + ")";
                case "maxAngularVelocity":
                    return body + ".maxAngularVelocity = " + SpinLimitGiven(a, worked ? SpinLimitRead(body) : null);
                case "centerOfMass":
                    return UnityCenterOfMass() + "(" + body + ", " + Expression(a.Right) + ")";
                case "isKinematic":
                    return UnityKinematic() + "(" + body + ", " + Expression(a.Right) + ")";
                case "useGravity":
                    return body + ".gravityScale = " + UnityGravityScale() + "(" + Expression(a.Right) + ")";
                case "collisionDetectionMode":
                {
                    // Box3D sweeps every fast body against what doesn't move, as Continuous asks of PhysX; a bullet
                    // against what moves too, as Continuous Dynamic does (the bake's pick, unity_physics.inc)
                    var mode = model.GetSymbolInfo(Strip(a.Right)).Symbol as IFieldSymbol;
                    if (mode == null || mode.ContainingType?.Name != "CollisionDetectionMode")
                        return RefuseAt(a.Right, "PCS0533", $"Write the mode directly: `{m} = CollisionDetectionMode.ContinuousDynamic;`");
                    return body + ".bullet = " + (mode.Name == "ContinuousDynamic" ? "true" : "false");
                }
            }
            return null;
        }

        // How fast a body may spin, read: its own limit, or else the world's (Box3D.Physics.SpinLimitOf)
        string SpinLimitRead(string body) => code == null ? "default" : code.PhysicsName + ".SpinLimitOf(" + body + ")";

        // ...and what `a` sets one to, worked out of what it `was` for `*=` and the like. Unity takes a negative one as if it had no
        // sign, and the package as none said
        string SpinLimitGiven(AssignmentExpressionSyntax a, string was)
        {
            string value = Expression(a.Right);
            if (was != null)
                return "Math.Abs(" + was + " " + CompoundOperator(a) + " (" + value + "))";
            var constant = model.GetConstantValue(a.Right);
            return constant.HasValue && constant.Value is IConvertible number && !(number is string) && number.ToDouble(System.Globalization.CultureInfo.InvariantCulture) >= 0
                ? value : "Math.Abs(" + value + ")";
        }

        // `+`, `-`, `*` or `/` of `x += y` and the rest; null for any other assignment
        static string CompoundOperator(AssignmentExpressionSyntax a)
        {
            switch (a.Kind())
            {
                case SyntaxKind.AddAssignmentExpression:
                case SyntaxKind.SubtractAssignmentExpression:
                case SyntaxKind.MultiplyAssignmentExpression:
                case SyntaxKind.DivideAssignmentExpression:
                    return a.OperatorToken.Text.TrimEnd('=');
            }
            return null;
        }

        // Whether an assignment is a statement of its own: one, or what a method that gives nothing is
        // (`void Heavier() => rb.mass = 2;`), or a chain's, each of which is written as one (`a.mass = b.mass = 2;`)
        static bool IsStatementOfItsOwn(AssignmentExpressionSyntax a) =>
            a.Parent is ExpressionStatementSyntax || IsChainLine(a)
            || a.Parent is ArrowExpressionClauseSyntax arrow && arrow.Parent is MethodDeclarationSyntax method && method.ReturnType is PredefinedTypeSyntax returned && returned.Keyword.IsKind(SyntaxKind.VoidKeyword);

        // A Rigidbody's method. Null for what isn't a Rigidbody's.
        string RigidbodyCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!IsRigidbody(method.ContainingType))
                return PhysicsCall(call, method);
            string name = method.Name;
            if (RigidbodyRefused.TryGetValue(name, out var why))
                return RigidbodyRefusal(call, name, why);
            if (!RigidbodyMapped.Contains(name))
                return RigidbodyRefusal(call, name, "has no simulated version.");
            if (RigidbodyMoves.Contains(name))
                return RigidbodyMove(call, method);
            if (RigidbodyPoints.Contains(name))
                return RigidbodyAtPoint(call, method);
            if (RigidbodySweeps.Contains(name))
                return RigidbodySweep(call, method);
            string body = RigidbodyOn(ReceiverOf(call), call, ChangesBody(method));
            if (body == null)
                return "default";
            var arguments = call.ArgumentList.Arguments;
            var parameters = method.Parameters;
            if (arguments.Any(a => a.NameColon != null) || arguments.Count != parameters.Length)
                return RefuseAt(call, "PCS0533", $"`{name}` can't use argument names in simulated code. Pass them in order.");
            switch (name)
            {
                case "Sleep":
                    return body + ".asleep = true";
                case "WakeUp":
                    return body + ".asleep = false";
                case "IsSleeping":
                    return body + ".asleep";
                case "ResetCenterOfMass":
                    return body + ".automaticCenterOfMass = true";
            }
            // AddForce, AddRelativeForce, AddTorque, AddRelativeTorque: a vector or its three numbers, and a mode
            bool parts = parameters[0].Type.SpecialType == SpecialType.System_Single;
            string vector = parts ? "float3(" + string.Join(", ", arguments.Take(3).Select(a => Expression(a.Expression))) + ")" : Expression(arguments[0].Expression);
            string mode = ForceModeOf(call, method);
            if (mode == null)
                return "default";
            if (name.StartsWith("AddRelative", StringComparison.Ordinal))
                vector = "Math.Rotate(" + body + ".rotation, " + vector + ")";
            bool torque = name.EndsWith("Torque", StringComparison.Ordinal);
            string impulse = body + "." + (torque ? "angularImpulse" : "impulse");
            string velocity = body + "." + (torque ? "angularVelocity" : "velocity");
            // Force and torque over the step, or at once: the Body's impulse, which the package gives it at the next
            // step, once (Unity's mass and inertia divide it), and wakes it; a kinematic body takes none, as Unity's.
            // Acceleration and a change of speed: its velocity, which no mass divides, but a kinematic body's
            switch (mode)
            {
                case "Force":
                    return impulse + " += (" + vector + ") * " + code.TimeName + ".dt";
                case "Impulse":
                    return impulse + " += " + vector;
                case "Acceleration":
                    return velocity + " += " + UnityPushed() + "(" + body + ".type, (" + vector + ") * " + code.TimeName + ".dt)";
                default:
                    return velocity + " += " + UnityPushed() + "(" + body + ".type, " + vector + ")";
            }
        }

        // The ForceMode a call says (Force where it says none), or null, said, where it isn't a constant
        string ForceModeOf(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var parameters = method.Parameters;
            if (parameters.Length == 0 || parameters[parameters.Length - 1].Type.Name != "ForceMode")
                return "Force";
            var said = call.ArgumentList.Arguments[parameters.Length - 1].Expression;
            if (model.GetSymbolInfo(Strip(said)).Symbol is IFieldSymbol mode && mode.ContainingType?.Name == "ForceMode" && IsUnity(mode.ContainingType))
                return mode.Name;
            RefuseAt(said, "PCS0533", "Write the ForceMode directly in the call, like `ForceMode.Impulse`.");
            return null;
        }

        // What a method's facts take of a Rigidbody's call: the Body it changes or reads, and the tick's length for a
        // force or an acceleration over the step (Identity.Facts, Call)
        void RigidbodyFacts(Facts f, InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!IsRigidbody(method.ContainingType) || !RigidbodyMapped.Contains(method.Name))
                return;
            if (RigidbodyMoves.Contains(method.Name))
            {
                RigidbodyMoveFacts(f, call);
                return;
            }
            var bound = BoundOf(ReceiverOf(call), f);
            if (bound != null)
                bound.Use = Max(bound.Use, RigidbodyReads.Contains(method.Name) ? Access.Read : Access.Write);
            else
                BodyReached(f, call, method);
            if (method.Name.StartsWith("Add", StringComparison.Ordinal))
            {
                var parameters = method.Parameters;
                bool moded = parameters.Length > 0 && parameters[parameters.Length - 1].Type.Name == "ForceMode";
                string mode = !moded ? "Force" : (f.Model.GetSymbolInfo(Strip(call.ArgumentList.Arguments.Last().Expression)).Symbol as IFieldSymbol)?.Name;
                // A tick's worth of it, by the tick's own length (`time.dt`): the step's, which a match's time scale
                // doesn't change, where `Time.deltaTime` is scaled (Identity.TimeScale)
                if (mode == "Force" || mode == "Acceleration")
                    f.UsesTick = true;
            }
            // ...and what is worked out of where Box3D centers its weight or how far its shapes reach (Unity.Physics.Points),
            // or asked of the world with its shapes (Unity.Physics.Sweeps)
            if (RigidbodyPoints.Contains(method.Name) || RigidbodySweeps.Contains(method.Name))
                Raise(ref f.Physics, Access.Read);
        }

        // In a Unity project, the step of each physics package the build has is named by two stages the build declares
        // (compiler/cli/unity_physics.inc, layer_steps) where the facts say the lowered text names them
        // (`"physicsSteps": true`): each is the package's own stages where the build has the package, and a stage with
        // nothing in it where it hasn't. One assembly's code can't know which packages the project's assets and other
        // assemblies bring, and a package's name written here would bring that package into the build: a game with no
        // collider had the whole of Box3D for one `gameObject.layer = n`. A system that sets an object's layer names them
        // (TickLine), and one marked `[Before(Stages.Physics)]` or `[After(Stages.Physics)]` is where it says (TickOrder).
        const string ProjectPhysicsSteps = "UnityEngine.PhysicsStep3D.Step, UnityEngine.PhysicsStep2D.Step";

        bool physicsStepsNamed;

        string PhysicsSteps()
        {
            physicsStepsNamed = true;
            return ProjectPhysicsSteps;
        }

        // ---- Helpers, written once into the output ----

        string UnityPushed() => Use("UnityPushed",
            "// What a push that no mass divides (Unity's ForceMode.Acceleration and VelocityChange) changes of a body's\n" +
            "// velocity: nothing of a kinematic or a static one's, as Unity's.\n" +
            "float3 UnityPushed(Box3D.BodyType type, float3 change)\n" +
            "{\n" +
            "    if (type == Box3D.BodyType.Dynamic)\n" +
            "    {\n" +
            "        return change;\n" +
            "    }\n" +
            "    return float3(0, 0, 0);\n" +
            "}\n");

        string UnityKinematic() => Use("UnityKinematic",
            "// Unity's Rigidbody.isKinematic as the body's type, a Rigidbody being never static. A body made kinematic\n" +
            "// stops, as Unity's does, where the package's would go on at the speed it had; one that is already goes on\n" +
            "// at the speed the code gives it.\n" +
            "void UnityKinematic(mut Box3D.Body body, bool kinematic)\n" +
            "{\n" +
            "    if (!kinematic)\n" +
            "    {\n" +
            "        body.type = Box3D.BodyType.Dynamic;\n" +
            "        return;\n" +
            "    }\n" +
            "    if (body.type != Box3D.BodyType.Kinematic)\n" +
            "    {\n" +
            "        body.velocity = float3(0, 0, 0);\n" +
            "        body.angularVelocity = float3(0, 0, 0);\n" +
            "    }\n" +
            "    body.type = Box3D.BodyType.Kinematic;\n" +
            "}\n");

        string UnityMass() => Use("UnityMass",
            "// Unity's Rigidbody.mass, set: kept from 1e-7 to 1e9 kilograms, as Unity keeps it (the package's 0 is what the\n" +
            "// shapes' densities make it, and an infinity is the nearer end), and left as it was for a NaN, which no step\n" +
            "// of a body takes.\n" +
            "float UnityMass(float was, float mass)\n" +
            "{\n" +
            "    if (mass != mass)\n" +
            "    {\n" +
            "        return was;\n" +
            "    }\n" +
            "    if (mass < 0.0000001)\n" +
            "    {\n" +
            "        return 0.0000001;\n" +
            "    }\n" +
            "    if (mass > 1000000000)\n" +
            "    {\n" +
            "        return 1000000000;\n" +
            "    }\n" +
            "    return mass;\n" +
            "}\n");

        string UnityCenterOfMass() => Use("UnityCenterOfMass",
            "// Unity's Rigidbody.centerOfMass, set: the body's weight centered there, from where it is in its own frame, and\n" +
            "// no longer where its shapes put it, as Unity's automaticCenterOfMass is then false.\n" +
            "void UnityCenterOfMass(mut Box3D.Body body, float3 center)\n" +
            "{\n" +
            "    body.centerOfMass = center;\n" +
            "    body.automaticCenterOfMass = false;\n" +
            "}\n");

        string UnityGravityScale() => Use("UnityGravityScale",
            "// Unity's Rigidbody.useGravity as the body's gravity scale: the match's gravity, or none.\n" +
            "float UnityGravityScale(bool pulled)\n" +
            "{\n" +
            "    if (pulled)\n" +
            "    {\n" +
            "        return 1;\n" +
            "    }\n" +
            "    return 0;\n" +
            "}\n");

        // Every public member of Unity's Rigidbody (the stand-in written from Unitys' own) is mapped or refused with
        // its reason: what a newer Unity adds, and what a table here names that Rigidbody doesn't have, is listed.
        public static IReadOnlyList<string> RigidbodyCoverage(Compilation compilation)
        {
            var problems = new List<string>();
            var rigidbody = compilation.GetTypeByMetadataName("UnityEngine.Rigidbody");
            if (rigidbody == null)
            {
                problems.Add("UnityEngine.Rigidbody isn't referenced");
                return problems;
            }
            var members = new HashSet<string>(rigidbody.GetMembers().Where(m => m.DeclaredAccessibility == Accessibility.Public && !m.IsImplicitlyDeclared
                && !(m is IMethodSymbol method && method.MethodKind != MethodKind.Ordinary && method.MethodKind != MethodKind.Constructor)).Select(m => m.Name), StringComparer.Ordinal);
            foreach (var name in members.OrderBy(n => n, StringComparer.Ordinal))
            {
                bool mapped = RigidbodyFields.ContainsKey(name) || RigidbodyMapped.Contains(name);
                if (mapped == RigidbodyRefused.ContainsKey(name))
                    problems.Add(mapped ? $"Rigidbody.{name} is both mapped and refused" : $"Rigidbody.{name} is neither mapped nor refused with a reason");
            }
            foreach (var name in RigidbodyFields.Keys.Concat(RigidbodyMapped).Concat(RigidbodyRefused.Keys).Where(n => !members.Contains(n)).OrderBy(n => n, StringComparer.Ordinal))
                problems.Add($"Rigidbody.{name} is in the lowering's table, and Unity's Rigidbody has none");
            return problems;
        }
    }
}
