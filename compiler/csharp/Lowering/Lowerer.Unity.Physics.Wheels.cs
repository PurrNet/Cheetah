// The match's wheel in simulated code, the package's PurrWheelCollider, which has Unity's WheelCollider's members: the
// Box3D package's Wheel, which purr baked from the object's PurrWheelCollider (compiler/cli/unity_physics.inc). The code's
// own object's (`GetComponent<PurrWheelCollider>()`) is that component, handed to the method as a component is; any other
// (a field the Inspector or the code fills, a list of them, what a search gives) is a reference to the entity that has
// it, an `Entity<Box3D.Wheel>`, read through the World and changed in an Edit, as a PurrRigidbody the code keeps is
// (Unity.Physics.Kept, which takes both).
//
// - What drives a wheel (`motorTorque`, `brakeTorque`, `steerAngle`) and what it is (`mass`, `suspensionSpring`, its
//   frictions) are fields of the Wheel, held to what Unity holds them to where Unity does. `radius`,
//   `suspensionDistance` and `forceAppPointDistance` are the object's, sized by its scale in the Wheel, and `center` is
//   from the object, where the Wheel's is from its body.
// - `rpm`, `rotationSpeed`, `isGrounded`, `sprungMass` and `GetGroundHit` are what the last step left. `GetWorldPose` is
//   the wheel's place for its body's place now (Box3D.WheelPose).
// - A method that changes a wheel runs before the step, as FixedUpdate runs before PhysX's.
// - A WheelFrictionCurve is the package's WheelFriction, a WheelHit a struct of the output's, and the suspension's spring
//   the joints' UnityJointSpring.
// - What a Collider has and a wheel does nothing with is refused, with what to write.
//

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
        const string WheelComponent = "Box3D.Wheel";

        // The match's wheel as code names it, the package's PurrWheelCollider. Unity's own WheelCollider is Unity's
        // physics', refused where the code names one (Unity.Physics.Own)
        static bool IsWheel(ITypeSymbol type) => TwinOf(type) == "WheelCollider";

        // The Box3D package's Wheel as C# sees it (dev.purrnet.cheetah.generated's), which a Spawn makes for one
        static bool IsPackageWheel(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "Wheel" && n.TypeKind == TypeKind.Struct && n.ContainingNamespace?.Name == "Box3D";

        static bool IsWheelHit(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "WheelHit" && IsUnity(n);

        static bool IsWheelFriction(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "WheelFrictionCurve" && IsUnity(n);

        // A WheelHit is the output's struct, a WheelFrictionCurve the package's. Null for any other type
        string WheelTypeName(INamedTypeSymbol type) => IsWheelHit(type) ? UnityWheelHit() : IsWheelFriction(type) ? "Box3D.WheelFriction" : null;

        // ---- Members ----

        // The members that are a field of the Wheel, read and written as it...
        static readonly Dictionary<string, string> WheelFields = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["motorTorque"] = "motorTorque", ["brakeTorque"] = "brakeTorque", ["suspensionExpansionLimited"] = "expansionLimited", ["enabled"] = "enabled",
        };

        // ...those that Unity holds to a range, each the field and its range (null where that side has none)...
        static readonly Dictionary<string, (string Field, string Least, string Most)> WheelHeld = new Dictionary<string, (string, string, string)>(StringComparer.Ordinal)
        {
            ["steerAngle"] = ("steerAngle", "-360", "360"), ["mass"] = ("mass", "0.00001", null), ["wheelDampingRate"] = ("dampingRate", "0.001", null),
        };

        // ...and the rest that lower (`enabled` is the component's own member, whose Behaviour's isn't the match's)
        static readonly HashSet<string> WheelMapped = new HashSet<string>(StringComparer.Ordinal)
        {
            "radius", "suspensionDistance", "forceAppPointDistance", "center", "suspensionSpring", "forwardFriction", "sidewaysFriction", "excludeLayers",
            "rotationSpeed", "sprungMass",
            "GetGroundHit", "GetWorldPose", "ConfigureVehicleSubsteps", "ResetSprungMasses",
        };

        // What the last step left, which code reads and doesn't set, as in Unity
        static readonly HashSet<string> WheelLeft = new HashSet<string>(StringComparer.Ordinal) { "rpm", "isGrounded", "attachedRigidbody" };

        // The methods that change the wheel, each an Edit where the wheel is another entity's
        static readonly HashSet<string> WheelChanges = new HashSet<string>(StringComparer.Ordinal) { "ConfigureVehicleSubsteps", "ResetSprungMasses" };

        const string WheelNotSolid = "isn't supported in simulated code. A wheel is a ray down to the ground: nothing touches it, and no query finds it.";

        // ...and each that is refused, with why and what to write: a Collider's, which a wheel's ray does nothing with
        static readonly Dictionary<string, string> WheelRefused = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            [".ctor"] = "can't be created with `new`. Add a PurrWheelCollider to the object in the Inspector.",
            ["wheelMesh"] = "is what this machine shows, so simulated code can't use it. Use it in a [View] method.",
            ["includeLayers"] = "would do nothing: a wheel stands on every layer that `excludeLayers` doesn't leave out. Remove this line.",
            ["layerOverridePriority"] = "would do nothing: a wheel stands on every layer that `excludeLayers` doesn't leave out. Remove this line.",
            ["isTrigger"] = "isn't supported in simulated code. A wheel can't be a trigger: it is a ray down to the ground, and nothing touches it.",
            ["contactOffset"] = WheelNotSolid, ["providesContacts"] = WheelNotSolid, ["hasModifiableContacts"] = WheelNotSolid,
            ["ClosestPoint"] = WheelNotSolid, ["ClosestPointOnBounds"] = WheelNotSolid, ["Raycast"] = WheelNotSolid,
        };

        string WheelRefusal(SyntaxNode at, string name, string why) => RefuseAt(at, "PCS0533", $"`PurrWheelCollider.{name}` {why}");

        // The Wheel a PurrWheelCollider is: the code's own entity's, which it is handed, or another's through a reference,
        // which `changes` changes; null, said, for any other
        string WheelOn(ExpressionSyntax receiver, SyntaxNode at, bool changes = false)
        {
            if (code != null && receiver != null && BoundOf(receiver, code) is Bound bound && IsWheel(bound.Type))
                return Expression(receiver);
            if (BodyHeld(receiver, at, changes, out bool refused) is string held)
                return held;
            if (!refused)
                RefuseAt(at, "PCS0533", receiver == null || code == null
                    ? "Use `GetComponent<PurrWheelCollider>()` in a method that runs for its entity."
                    : $"Simulated code can't use `{receiver}` here. Use `GetComponent<PurrWheelCollider>()` for this entity, or a reference for another, like a `public PurrWheelCollider` field.");
            return null;
        }

        // ...the entity it's on
        string WheelEntity(ExpressionSyntax receiver) => BoundOf(receiver, code) != null ? OwnEntity(receiver) : EntityText(receiver);

        // ...and a value worked out of the World for it
        string WheelAsked(string helper, ExpressionSyntax receiver) => helper + "(" + TheWorld(receiver) + ", " + WheelEntity(receiver) + ")";

        // `wheel.motorTorque`, `hit.sidewaysSlip`, `curve.stiffness`: read, or written as the field it is. Null for what is
        // neither a wheel's nor a value's of one's
        string WheelProperty(ExpressionSyntax m, ISymbol symbol)
        {
            if (WheelValueMember(m, symbol) is string value)
                return value;
            if (symbol == null || symbol.IsStatic || !IsWheel(symbol.ContainingType))
                return null;
            string name = symbol.Name;
            if (WheelRefused.TryGetValue(name, out var why))
                return WheelRefusal(m, name, why);
            if (code == null)
                return RefuseAt(m, "PCS0521", "A wheel can't be read here. Read it inside a method, not in a property, operator or constant.");
            // The body it holds up: its object's own, or the one its object is a part of
            if (name == "attachedRigidbody")
                return BodyOfCollider(((IPropertySymbol)symbol).Type) + "(" + TheWorld(m) + ", " + WheelEntity(ReceiverOf(m)) + ")";
            string wheel = WheelOn(ReceiverOf(m), m, IsWritten(m));
            if (wheel == null)
                return "default";
            if (WheelFields.TryGetValue(name, out var field))
                return wheel + "." + field;
            if (IsWritten(m))
                return RefuseAt(m, "PCS0533", $"Set `{m}` in its own statement: `{m} = ...;`");
            if (WheelHeld.TryGetValue(name, out var held))
                return wheel + "." + held.Field;
            switch (name)
            {
                case "radius":
                case "suspensionDistance":
                case "forceAppPointDistance":
                    return UnityWheelUnscaled() + "(" + wheel + "." + name + ", " + WheelAsked(UnityWheelScale(), ReceiverOf(m)) + ")";
                case "center": return UnityWheelCenter() + "(" + WheelAsked(UnityWheelFrame(), ReceiverOf(m)) + ", " + wheel + ".center)";
                case "suspensionSpring": return UnityWheelSpring() + "(" + wheel + ")";
                case "forwardFriction":
                case "sidewaysFriction": return wheel + "." + name;
                case "excludeLayers": return "int(~" + wheel + ".mask)";
                case "rotationSpeed": return "Math.Degrees(" + wheel + ".spin)";
                case "rpm": return "(" + wheel + ".spin * 9.549296)"; // (Radians a second: 60 / 2 pi)
                case "sprungMass": return wheel + ".sprungMass";
                case "isGrounded": return wheel + ".grounded";
            }
            return WheelRefusal(m, name, "has no simulated version.");
        }

        // `hit.point`, `hit.collider`, `friction.stiffness`: a part of one of a wheel's values, read or set where it is
        string WheelValueMember(ExpressionSyntax m, ISymbol symbol)
        {
            if (symbol == null || symbol.IsStatic || !IsWheelHit(symbol.ContainingType) && !IsWheelFriction(symbol.ContainingType))
                return null;
            WheelTypeName(symbol.ContainingType);
            return Operand(ReceiverOf(m)) + "." + symbol.Name;
        }

        // `new WheelFrictionCurve { stiffness = 2 }`, `new WheelHit()`: the struct, its parts as they're given. Null for any
        // other type
        string WheelCreation(BaseObjectCreationExpressionSyntax creation, INamedTypeSymbol type)
        {
            if (!IsWheelHit(type) && !IsWheelFriction(type))
                return null;
            // Unity's `new WheelFrictionCurve()` is all zeros, where the package's struct has Unity's forward curve
            var parts = new Dictionary<string, string>(StringComparer.Ordinal);
            var order = new List<string>();
            if (IsWheelFriction(type))
                foreach (var name in new[] { "extremumSlip", "extremumValue", "asymptoteSlip", "asymptoteValue", "stiffness" })
                {
                    parts[name] = "0";
                    order.Add(name);
                }
            if (creation.Initializer != null)
                foreach (var given in creation.Initializer.Expressions)
                {
                    if (!(given is AssignmentExpressionSyntax set) || !(set.Left is IdentifierNameSyntax part))
                        return RefuseAt(given, "PCS0141", $"Create a {type.Name} with named fields: `new {type.Name} {{ ... }}`.");
                    string name = part.Identifier.ValueText;
                    if (!parts.ContainsKey(name))
                        order.Add(name);
                    parts[name] = Expression(set.Right);
                }
            return WheelTypeName(type) + (order.Count == 0 ? " { }" : " { " + string.Join(", ", order.Select(n => n + " = " + parts[n])) + " }");
        }

        // `wheel.radius = value`, `wheel.steerAngle += turn`: what the Wheel keeps of it. Null for any other assignment, and
        // for a member that is a field, set as one
        string WheelAssignment(AssignmentExpressionSyntax a)
        {
            if (!(Strip(a.Left) is MemberAccessExpressionSyntax m) || !(model.GetSymbolInfo(m).Symbol is IPropertySymbol property) || !IsWheel(property.ContainingType))
                return null;
            string name = property.Name;
            if (code == null || WheelRefused.ContainsKey(name) || WheelLeft.Contains(name) || WheelFields.ContainsKey(name))
                return null; // Refused, or set as the field it is, where the member is lowered
            string wheel = WheelOn(m.Expression, m, true);
            if (wheel == null)
                return "default";
            string worked = CompoundOperator(a);
            bool number = property.Type.SpecialType == SpecialType.System_Single;
            if (!a.IsKind(SyntaxKind.SimpleAssignmentExpression) && (worked == null || !number && name != "center"))
                return RefuseAt(a, "PCS0533", $"Set all of `{m}` at once: `{m} = ...;`");
            if (!IsStatementOfItsOwn(a))
                return RefuseAt(a, "PCS0533", $"Set `{m}` in its own statement: `{m} = ...;`");
            // What it's set to, of what it was where the line works it out of that
            string To(string was) => worked == null ? Expression(a.Right) : was + " " + worked + " (" + Expression(a.Right) + ")";
            if (WheelHeld.TryGetValue(name, out var held))
            {
                string to = wheel + "." + held.Field;
                return to + " = " + (held.Most == null ? "Math.Max(" + To(to) + ", " + held.Least + ")" : "Math.Clamp(" + To(to) + ", " + held.Least + ", " + held.Most + ")");
            }
            switch (name)
            {
                case "radius":
                case "suspensionDistance":
                case "forceAppPointDistance":
                {
                    string scale = WheelAsked(UnityWheelScale(), m.Expression), to = wheel + "." + name;
                    string was = worked == null ? null : UnityWheelUnscaled() + "(" + to + ", " + scale + ")";
                    return to + " = " + (name == "forceAppPointDistance" ? "(" + To(was) + ")" : "Math.Max(" + To(was) + ", 0)") + " * " + scale;
                }
                case "center":
                {
                    string frame = WheelAsked(UnityWheelFrame(), m.Expression), to = wheel + ".center";
                    string was = worked == null ? null : UnityWheelCenter() + "(" + frame + ", " + to + ")";
                    return to + " = Math.Transform(" + frame + ", " + To(was) + ")";
                }
                case "suspensionSpring":
                    return UnityWheelSetSpring() + "(" + wheel + ", " + Expression(a.Right) + ")";
                case "forwardFriction":
                case "sidewaysFriction":
                    return wheel + "." + name + " = " + Expression(a.Right);
                case "excludeLayers":
                    return wheel + ".mask = ~(long(" + Expression(a.Right) + ") & 0xFFFFFFFFL)";
                case "rotationSpeed":
                    return wheel + ".spin = Math.Radians(" + To("Math.Degrees(" + wheel + ".spin)") + ")";
                case "sprungMass":
                    return "Box3D.SetSprungMass(" + wheel + ", " + To(wheel + ".sprungMass") + ")";
            }
            return WheelRefusal(m, name, "has no simulated version.");
        }

        // A wheel's method. Null for what isn't a wheel's
        string WheelCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!IsWheel(method.ContainingType))
                return null;
            string name = method.Name;
            if (WheelRefused.TryGetValue(name, out var why))
                return WheelRefusal(call, name, why);
            if (!WheelMapped.Contains(name))
                return WheelRefusal(call, name, "has no simulated version.");
            if (code == null)
                return RefuseAt(call, "PCS0521", $"`{name}` can't be called here. Call it inside a method, not in a property, operator or constant.");
            var receiver = ReceiverOf(call);
            string wheel = WheelOn(receiver, call, WheelChanges.Contains(name));
            if (wheel == null)
                return "default";
            var arguments = call.ArgumentList.Arguments;
            if (arguments.Any(a => a.NameColon != null) || arguments.Count != method.Parameters.Length)
                return RefuseAt(call, "PCS0533", $"`{name}` can't use argument names in simulated code. Pass them in order.");
            switch (name)
            {
                case "GetGroundHit":
                    return UnityWheelGround() + "(" + code.PhysicsName + ", " + wheel + ", " + Argument(arguments[0]) + ")";
                case "GetWorldPose":
                    return UnityWheelPose() + "(" + TheWorld(call) + ", " + WheelEntity(receiver) + ", " + wheel + ", " + Argument(arguments[0]) + ", " + Argument(arguments[1]) + ")";
                case "ConfigureVehicleSubsteps":
                    return "Box3D.ConfigureWheels(" + wheel + ", " + string.Join(", ", arguments.Select(a => Expression(a.Expression))) + ")";
                default:
                    return "Box3D.ShareWeight(" + wheel + ")";
            }
        }

        // Whether a call changes the wheel it's called on, which through a reference is an Edit of its own (ChangesBody)
        static bool ChangesWheel(IMethodSymbol method) => IsWheel(method.ContainingType) && WheelChanges.Contains(method.Name);

        // ---- What a method's facts take of a wheel (Identity.Facts) ----

        // Whether a member needs where the wheel's object is in the World, whoever's wheel it is
        static bool WheelAsksWorld(string member) => member == "radius" || member == "suspensionDistance" || member == "forceAppPointDistance" || member == "center" || member == "GetWorldPose" || member == "attachedRigidbody";

        void WheelFacts(Facts f, InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!IsWheel(method.ContainingType) || !WheelMapped.Contains(method.Name))
                return;
            var receiver = ReceiverOf(call);
            if (BoundOf(receiver, f) is Bound bound && IsWheel(bound.Type))
                bound.Use = Max(bound.Use, WheelChanges.Contains(method.Name) ? Access.Write : Access.Read);
            else
                BodyReached(f, call, method);
            if (method.Name == "GetGroundHit")
                Raise(ref f.Physics, Access.Read);
            if (WheelAsksWorld(method.Name))
                WheelAsksFacts(f, receiver);
        }

        // ...the World, and the code's own entity where the wheel is its own
        void WheelAsksFacts(Facts f, ExpressionSyntax receiver)
        {
            Raise(ref f.World, Access.Read);
            f.Entity |= HeldOf(receiver, f)?.Kind is Hold.Own or Hold.Lookup;
        }

        // ...a member read or set: the wheel the method is handed, and the World where its object's place or scale is
        // asked. True where it is one of the method's own wheel (a reference's is a reference's: Identity.References)
        bool WheelMemberFacts(Facts f, ExpressionSyntax node, ISymbol symbol, ExpressionSyntax receiver)
        {
            if (!(symbol is IPropertySymbol) || !IsWheel(symbol.ContainingType))
                return false;
            if (WheelAsksWorld(symbol.Name))
                WheelAsksFacts(f, receiver);
            if (!(BoundOf(receiver, f) is Bound bound) || !IsWheel(bound.Type))
                return false;
            if (symbol.Name != "attachedRigidbody")
                bound.Use = Max(bound.Use, IsWritten(node) ? Access.Write : Access.Read);
            return true;
        }

        // ---- Searches ----

        // `FindObjectsOfType<PurrWheelCollider>()`, a PurrAnimator's, a CharacterController's, and their family (IsBodySearch): the entities that
        // have one, in the order the simulation keeps its entities, each a reference; the first, or how many there are
        // (`.Length`, no list)
        string KeptAloneSearch(FoundQuery query, string name, string entity, bool first, bool counted)
        {
            string rows = "query (with " + QueryComponent(query) + ") rows", unitys = IsWheel(query.Type) ? "WheelCollider" : IsCar(query.Type) ? "PurrCar" : IsPurrAnimator(query.Type) ? "Animator" : IsUnitysOwn(query.Type) || IsTiles(query.Type) || IsController2D(query.Type) ? query.Type.Name : IsAgent(query.Type) ? query.Type.Name.Substring("Purr".Length) : "CharacterController", noun = KeptNoun(query.Type);
            string one = (noun is "animator" or "agent" or "obstacle" ? "an " : "a ") + noun;
            helpers[name] = counted
                ? $"// Unity's FindObjectsOfType<{unitys}>().Length: how many entities have {one}\n" +
                  $"int {name}({rows})\n" +
                  "{\n" +
                  "    mut var count = 0;\n" +
                  "    foreach (var row in rows)\n" +
                  "        count += 1;\n" +
                  "    return count;\n" +
                  "}\n"
                : first
                ? $"// Unity's FindObjectOfType<{unitys}>(): the first entity that has {one}, in the order the simulation keeps\n" +
                  "// its entities; none where there is none\n" +
                  $"{entity} {name}({rows})\n" +
                  "{\n" +
                  $"    mut {entity} found = default;\n" +
                  "    foreach (var row in rows)\n" +
                  "    {\n" +
                  "        found = row.entity;\n" +
                  "        break;\n" +
                  "    }\n" +
                  "    return found;\n" +
                  "}\n"
                : $"// Unity's FindObjectsOfType<{unitys}>(): every entity that has {one}, in the order the simulation keeps its\n" +
                  "// entities: a list made where it is asked for\n" +
                  $"List<{entity}> {name}({rows})\n" +
                  "{\n" +
                  $"    mut List<{entity}> found = [];\n" +
                  "    foreach (var row in rows)\n" +
                  "        found.Add(row.entity);\n" +
                  "    return found;\n" +
                  "}\n";
            return name + "(" + query.Name + ")";
        }

        // ---- Helpers, written once into the output ----

        string UnityWheelHit() => Use("UnityWheelHit",
            "// Unity's WheelHit: what a wheel stands on, as the last step left it\n" +
            "struct UnityWheelHit\n" +
            "{\n" +
            "    Entity collider;\n" +
            "    float3 point;\n" +
            "    float3 normal;\n" +
            "    float3 forwardDir;\n" +
            "    float3 sidewaysDir;\n" +
            "    float force;\n" +
            "    float forwardSlip;\n" +
            "    float sidewaysSlip;\n" +
            "}\n");

        string UnityWheelGround()
        {
            UnityWheelHit();
            return Use("UnityWheelGround",
                "// Unity's WheelCollider.GetGroundHit: whether the wheel stands on something, and what\n" +
                "bool UnityWheelGround(Box3D.Physics physics, Box3D.Wheel wheel, out UnityWheelHit hit)\n" +
                "{\n" +
                "    bool stands = physics.GroundOf(wheel, out var ground);\n" +
                "    hit = UnityWheelHit { collider = ground.part, point = ground.point, normal = ground.normal, forwardDir = ground.forward,\n" +
                "                          sidewaysDir = ground.sideways, force = ground.force, forwardSlip = ground.forwardSlip, sidewaysSlip = ground.sidewaysSlip };\n" +
                "    return stands;\n" +
                "}\n");
        }

        string UnityWheelPose()
        {
            UnityTurn();
            return Use("UnityWheelPose",
                "// Unity's WheelCollider.GetWorldPose: where the wheel is and how it's turned, for where its body is now; its\n" +
                "// object's place, where nothing holds it\n" +
                "void UnityWheelPose(World world, Entity entity, Box3D.Wheel wheel, out float3 pos, out quaternion quat)\n" +
                "{\n" +
                "    Entity on = world.TryGet<Box3D.Part>(entity, out var part) ? part.of : entity;\n" +
                "    if (world.TryGet<Box3D.Body>(on, out var body))\n" +
                "    {\n" +
                "        Box3D.WheelPose(wheel, body.position, body.rotation, out pos, out quat);\n" +
                "        return;\n" +
                "    }\n" +
                "    pos = world.LocalToWorld(entity).c3.xyz;\n" +
                "    quat = UnityTurn(world.ParentTurn(entity), world.ParentFlips(entity), world.TryGet<Transform>(entity, out var own) ? own.localRotation : quaternion.identity);\n" +
                "}\n");
        }

        string UnityWheelScale()
        {
            UnityTurn();
            UnityLossyScale();
            return Use("UnityWheelScale",
                "// How large a wheel's object is in the world along its suspension, which Unity sizes its radius and its travel by\n" +
                "float UnityWheelScale(World world, Entity wheel)\n" +
                "{\n" +
                "    if (!world.TryGet<Transform>(wheel, out var at)) return 1;\n" +
                "    return Math.Abs(UnityLossyScale(world.ParentToWorld(wheel), UnityTurn(world.ParentTurn(wheel), world.ParentFlips(wheel), at.localRotation), at.localRotation, at.localScale).y);\n" +
                "}\n");
        }

        string UnityWheelUnscaled() => Use("UnityWheelUnscaled",
            "// A length of a wheel's, as its object has it (UnityWheelScale)\n" +
            "float UnityWheelUnscaled(float length, float scale)\n" +
            "{\n" +
            "    return scale == 0 ? 0 : length / scale;\n" +
            "}\n");

        string UnityWheelFrame()
        {
            UnityTurn();
            UnityLossyScale();
            return Use("UnityWheelFrame",
                "// What takes a point of a wheel's object into its body's frame, where the Wheel has its center: up from the object to\n" +
                "// the body's, and by the size that is in the world. By each object's own place, so it's the same wherever the car is.\n" +
                "float4x4 UnityWheelFrame(World world, Entity wheel)\n" +
                "{\n" +
                "    Entity body = world.TryGet<Box3D.Part>(wheel, out var part) ? part.of : wheel;\n" +
                "    mut var frame = float4x4.identity;\n" +
                "    mut Entity at = wheel;\n" +
                "    for (var above = 0; above < 64 && at != body && world.TryGet<Transform>(at, out var own); above += 1)\n" +
                "    {\n" +
                "        frame = Math.Mul(float4x4.TRS(own.localPosition, own.localRotation, own.localScale), frame);\n" +
                "        at = world.Parent(at);\n" +
                "    }\n" +
                "    if (!world.TryGet<Transform>(body, out var placed)) return frame;\n" +
                "    float3 scale = UnityLossyScale(world.ParentToWorld(body), UnityTurn(world.ParentTurn(body), world.ParentFlips(body), placed.localRotation), placed.localRotation, placed.localScale);\n" +
                "    return Math.Mul(float4x4.TRS(float3(0, 0, 0), quaternion.identity, scale), frame);\n" +
                "}\n");
        }

        string UnityWheelCenter() => Use("UnityWheelCenter",
            "// Unity's WheelCollider.center: the wheel's, from its object (UnityWheelFrame)\n" +
            "float3 UnityWheelCenter(float4x4 frame, float3 center)\n" +
            "{\n" +
            "    return Math.Transform(Math.Inverse(frame), center);\n" +
            "}\n");

        string UnityWheelSpring()
        {
            JointValueType("JointSpring");
            return Use("UnityWheelSpring",
                "// Unity's WheelCollider.suspensionSpring\n" +
                "UnityJointSpring UnityWheelSpring(Box3D.Wheel wheel)\n" +
                "{\n" +
                "    return UnityJointSpring { spring = wheel.spring, damper = wheel.damper, targetPosition = wheel.targetPosition };\n" +
                "}\n");
        }

        string UnityWheelSetSpring()
        {
            JointValueType("JointSpring");
            return Use("UnityWheelSetSpring",
                "// Unity's WheelCollider.suspensionSpring, set\n" +
                "void UnityWheelSetSpring(mut Box3D.Wheel wheel, UnityJointSpring spring)\n" +
                "{\n" +
                "    wheel.spring = Math.Max(spring.spring, 0);\n" +
                "    wheel.damper = Math.Max(spring.damper, 0);\n" +
                "    wheel.targetPosition = Math.Clamp(spring.targetPosition, 0, 1);\n" +
                "}\n");
        }

        // Every public member of Unity's WheelCollider and of the Collider it is one of (the stand-ins written from Unitys'
        // own) is mapped or refused with its reason: what a newer Unity adds, and what a table here names that it doesn't
        // have, is listed.
        public static IReadOnlyList<string> WheelCoverage(Compilation compilation)
        {
            var problems = new List<string>();
            var wheel = compilation.GetTypeByMetadataName("UnityEngine.WheelCollider");
            if (wheel == null)
            {
                problems.Add("UnityEngine.WheelCollider isn't referenced");
                return problems;
            }
            var members = new HashSet<string>(new[] { wheel, wheel.BaseType }.SelectMany(t => t.GetMembers()).Where(m => m.DeclaredAccessibility == Accessibility.Public && !m.IsImplicitlyDeclared
                && !(m is IMethodSymbol method && method.MethodKind != MethodKind.Ordinary && method.MethodKind != MethodKind.Constructor)).Select(m => m.Name), StringComparer.Ordinal);
            var mapped = new HashSet<string>(WheelFields.Keys.Concat(WheelHeld.Keys).Concat(WheelMapped).Concat(WheelLeft), StringComparer.Ordinal);
            foreach (var name in members.OrderBy(n => n, StringComparer.Ordinal))
                if (mapped.Contains(name) == WheelRefused.ContainsKey(name))
                    problems.Add(mapped.Contains(name) ? $"WheelCollider.{name} is both mapped and refused" : $"WheelCollider.{name} is neither mapped nor refused with a reason");
            foreach (var name in mapped.Concat(WheelRefused.Keys).Where(n => n != "wheelMesh" && n != ".ctor" && !members.Contains(n)).OrderBy(n => n, StringComparer.Ordinal)) // (`wheelMesh` is the package's own)
                problems.Add($"WheelCollider.{name} is in the lowering's table, and Unity's WheelCollider has none");
            return problems;
        }
    }
}
