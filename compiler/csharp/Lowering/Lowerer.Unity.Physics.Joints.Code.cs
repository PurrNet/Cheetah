// Unity's joints in simulated code: reached, made, changed and destroyed by the code, as purr
// unity bakes them from a scene (compiler/cli/unity_joints.inc). A joint is an entity of its own under its object's,
// with the Box3D package's Joint, holding the object's body as `b` and its connected body, or the world, as `a`, and the
// one type's settings that does what Unity's kind does. In the simulation's code a joint (a HingeJoint, any Joint) is
// that entity, an Entity: `GetComponent<HingeJoint>()` is the object's first joint of the kind, found among what is
// under it; each member is read through the World and changed in it, by a helper written once into the output, and
// `Destroy(joint)` destroys the entity. `AddComponent<HingeJoint>()` makes one, and the lines right after it that set
// it (`joint.connectedBody = ...;`) are folded into its making: the joint is made at the end of the tick, as an entity
// is, from Unity's defaults and those lines, so nothing of the tick reads one half made. A joint to the world is to a
// static body of the joint's own entity, which a joint the code makes always has, and which purr unity gives every
// joint a game's code connects elsewhere (`"jointsReconnected"`). A joint is measured where the code reads or sets
// what breaks it (`"jointsMeasured"`).

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // ---- Types ----

        // A joint of the match's as code names it: the package's own of one of Unity's kinds (PurrJoint, PurrHingeJoint:
        // TwinOf), which has Unity's members and is lowered by Unity's names (PhysicsName). Unity's own Joint is Unity's
        // physics', refused where the code names one (Unity.Physics.Own)
        static bool IsUnityJoint(ITypeSymbol type)
        {
            for (var t = type as INamedTypeSymbol; t != null; t = t.BaseType)
                if (TwinOf(t) == "Joint")
                    return true;
            return false;
        }

        // The kinds the simulation makes, each its helpers' name and the package's settings component (Joint's is any)
        static readonly Dictionary<string, string> JointKinds = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["Joint"] = null, ["HingeJoint"] = "Box3D.RevoluteJoint", ["FixedJoint"] = "Box3D.WeldJoint",
            ["CharacterJoint"] = "Box3D.SphericalJoint", ["SpringJoint"] = "Box3D.DistanceJoint", ["ConfigurableJoint"] = null,
        };

        // ...and the values Unity's joints take and give, each a struct of the simulation's
        static readonly Dictionary<string, string> JointValues = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["JointLimits"] = "UnityJointLimits", ["JointMotor"] = "UnityJointMotor", ["SoftJointLimit"] = "UnitySoftJointLimit",
            ["JointSpring"] = "UnityJointSpring", ["SoftJointLimitSpring"] = "UnitySoftJointLimitSpring", ["JointDrive"] = "UnityJointDrive",
        };

        // ...and the enums, each Unity's number
        static readonly HashSet<string> JointEnums = new HashSet<string>(StringComparer.Ordinal) { "ConfigurableJointMotion", "RotationDriveMode", "JointProjectionMode" };

        static bool IsJointValue(ITypeSymbol type) => type is INamedTypeSymbol n && IsUnity(n) && JointValues.ContainsKey(n.Name);

        // A joint is its entity; a value of one, the simulation's struct; an enum, its number. Null for any other type
        string JointTypeName(INamedTypeSymbol type)
        {
            if (IsUnityJoint(type))
                return "Entity";
            if (!IsUnity(type))
                return null;
            if (JointValues.ContainsKey(type.Name))
                return JointValueType(type.Name);
            return JointEnums.Contains(type.Name) ? "int" : null;
        }

        // `new JointLimits { min = -30, max = 30 }`: the simulation's struct, Unity's defaults where it says none. Null
        // for any other type
        string JointCreation(BaseObjectCreationExpressionSyntax creation, INamedTypeSymbol type)
        {
            if (IsUnityJoint(type))
                return RefuseAt(creation, "PCS0533", type.Name == "PurrConfigurableJoint"
                    ? "A `PurrConfigurableJoint` can't be created in simulated code. Add it in the Inspector, or spawn a prefab that has it."
                    : $"Create a joint with `gameObject.AddComponent<{type.Name}>()`, not `new {type.Name}()`.");
            if (!IsJointValue(type))
                return null;
            if (creation.ArgumentList != null && creation.ArgumentList.Arguments.Count > 0)
                return RefuseAt(creation, "PCS0141", $"Create a {type.Name} with named fields: `new {type.Name} {{ ... }}`.");
            var parts = new List<string>();
            foreach (var given in creation.Initializer?.Expressions ?? default)
            {
                if (!(given is AssignmentExpressionSyntax set) || !(set.Left is IdentifierNameSyntax part))
                    return RefuseAt(given, "PCS0141", $"Create a {type.Name} with named fields: `new {type.Name} {{ ... }}`.");
                if (JointPartIgnored(type.Name, part.Identifier.ValueText, set) is string ignored)
                    return RefuseAt(set, "PCS0533", ignored);
                parts.Add(part.Identifier.ValueText + " = " + Expression(set.Right));
            }
            return JointValueType(type.Name) + (parts.Count == 0 ? " { }" : " { " + string.Join(", ", parts) + " }");
        }

        // A part of a joint's value the simulation keeps and never acts on, set to what would act in Unity
        // (`limits.bounciness = 0.5f`, `motor.freeSpin = true`): a line that would do nothing, with why and what to
        // write. The value the simulation does act as (a bounciness of 0, `freeSpin = false`) is kept. Null otherwise
        string JointPartIgnored(string type, string part, AssignmentExpressionSyntax set)
        {
            bool bounce = part == "bounciness" && (type == "JointLimits" || type == "SoftJointLimit");
            bool spin = part == "freeSpin" && type == "JointMotor";
            if (!bounce && !spin)
                return null;
            var value = set != null && set.IsKind(SyntaxKind.SimpleAssignmentExpression) ? model.GetConstantValue(set.Right) : default;
            if (value.HasValue && (bounce ? value.Value is IConvertible number && Convert.ToDouble(number, CultureInfo.InvariantCulture) == 0 : value.Value is false))
                return null;
            return bounce
                ? $"`{type}.bounciness` would do nothing: simulated joint limits are always hard and never bounce. Remove this line, or set it to 0."
                : "`JointMotor.freeSpin` would do nothing: the simulated motor brakes as well as drives. Remove this line, or set it to false.";
        }

        // ---- What the code names a joint by ----

        // The kind of joint a call asks for (`GetComponent<HingeJoint>()`), or null
        static string JointAsked(IMethodSymbol method) =>
            method.TypeArguments.Length == 1 && IsUnityJoint(method.TypeArguments[0]) && JointKinds.ContainsKey(PhysicsName(method.TypeArguments[0])) ? PhysicsName(method.TypeArguments[0]) : null;

        // GetComponent, HasComponent and TryGetComponent of a joint, the object's own or another's: its first of the kind
        // (any kind for Joint and ConfigurableJoint), the entity under the object's; none where it has none. Null for any
        // other type
        string JointComponent(InvocationExpressionSyntax call, IMethodSymbol method, ExpressionSyntax receiver)
        {
            var api = ApiOf(method);
            if (api != Api.GetComponent && api != Api.HasComponent && api != Api.TryGetComponent || method.TypeArguments.Length != 1 || !IsUnityJoint(method.TypeArguments[0]))
                return null;
            string kind = JointAsked(method);
            string on = receiver == null ? "" : receiver + ".";
            if (kind == null)
                return RefuseAt(call, "PCS0510", $"`{method.TypeArguments[0].Name}` has no simulated version. Use PurrFixedJoint, PurrHingeJoint, PurrSpringJoint, PurrCharacterJoint or PurrConfigurableJoint.");
            if (api == Api.TryGetComponent)
                return RefuseAt(call, "PCS0504", $"Check a joint against null instead: `var joint = {on}GetComponent<{method.TypeArguments[0].Name}>(); if (joint != null) ...`");
            string entity = receiver == null || SelfEntity(receiver, code) ? OwnEntity(call) : EntityText(receiver);
            string found = JointHelper(JointFinder(kind)) + "(" + TheWorld(call) + ", " + entity + ")";
            return api == Api.HasComponent ? "(" + found + " != default)" : found;
        }

        // `Destroy(joint)`: its entity, and the static body of its own with it; the step after holds nothing, as Unity's
        // gone at the end of its frame. Null for anything else
        string JointDestroyed(InvocationExpressionSyntax call)
        {
            var arguments = call.ArgumentList.Arguments;
            if (arguments.Count == 0 || !IsUnityJoint(model.GetTypeInfo(arguments[0].Expression).Type))
                return null;
            if (arguments.Count == 2)
                return RefuseAt(call, "PCS0512", $"`Destroy` can't take a delay for a joint. Use a coroutine: `IEnumerator Let() {{ yield return new WaitForSeconds(seconds); Destroy({arguments[0].Expression}); }}`, started with `StartCoroutine(Let());`.");
            return OrNone(arguments[0].Expression, Operand(arguments[0].Expression)) + ".Destroy()";
        }

        // The object a joint is on, which it moves (its `b`): what `joint.gameObject`, `joint.transform` and
        // `joint.GetComponent<T>()` reach. Null for what is no joint
        string JointEntityText(ExpressionSyntax e)
        {
            if (!IsUnityJoint(model.GetTypeInfo(e).Type) || model.GetSymbolInfo(e).Symbol is ITypeSymbol)
                return null;
            return JointHelper("UnityJointObject") + "(" + TheWorld(e) + ", " + Expression(e) + ")";
        }

        // `joint == null`, `joint != other`: whether the joint is there (one broken or destroyed isn't, as Unity's
        // destroyed component equals null), and whether two are one. Null for any other comparison
        string JointCompare(BinaryExpressionSyntax b)
        {
            bool left = IsUnityJoint(model.GetTypeInfo(b.Left).Type), right = IsUnityJoint(model.GetTypeInfo(b.Right).Type);
            if (!left && !right || !b.IsKind(SyntaxKind.EqualsExpression) && !b.IsKind(SyntaxKind.NotEqualsExpression))
                return null;
            bool equal = b.IsKind(SyntaxKind.EqualsExpression);
            if (NamesNone(b.Left) || NamesNone(b.Right))
            {
                string there = JointThere(Expression(NamesNone(b.Left) ? b.Right : b.Left), b);
                return equal ? "!" + there : there;
            }
            return Expression(b.Left) + " " + b.OperatorToken.Text + " " + Expression(b.Right);
        }

        // ...and one where a bool goes (`if (joint)`)
        string JointThere(string joint, SyntaxNode at) => TheWorld(at) + ".Has<Box3D.Joint>(" + joint + ")";

        // ---- Members ----

        // Each member of Unity's joints the simulation has, by `Type.member`: read, set, or both (the setters are in
        // JointSetters), a joint made with `AddComponent` taking those in the lines after it (JointFolded)
        static readonly HashSet<string> JointMapped = new HashSet<string>(StringComparer.Ordinal)
        {
            "Joint.anchor", "Joint.axis", "Joint.connectedAnchor", "Joint.autoConfigureConnectedAnchor", "Joint.connectedBody",
            "Joint.breakForce", "Joint.breakTorque", "Joint.currentForce", "Joint.currentTorque", "Joint.enableCollision",
            "HingeJoint.angle", "HingeJoint.velocity", "HingeJoint.useLimits", "HingeJoint.limits", "HingeJoint.useMotor", "HingeJoint.motor",
            "HingeJoint.useSpring", "HingeJoint.spring", "HingeJoint.useAcceleration",
            "SpringJoint.spring", "SpringJoint.damper", "SpringJoint.minDistance", "SpringJoint.maxDistance", "SpringJoint.tolerance",
            "CharacterJoint.swingAxis", "CharacterJoint.lowTwistLimit", "CharacterJoint.highTwistLimit", "CharacterJoint.swing1Limit", "CharacterJoint.swing2Limit",
            // ...and the values' parts, each a field of the simulation's struct
            "JointLimits.min", "JointLimits.max", "JointLimits.bounciness", "JointLimits.bounceMinVelocity", "JointLimits.contactDistance",
            "JointMotor.targetVelocity", "JointMotor.force", "JointMotor.freeSpin",
            "SoftJointLimit.limit", "SoftJointLimit.bounciness", "SoftJointLimit.contactDistance",
            "JointSpring.spring", "JointSpring.damper", "JointSpring.targetPosition",
            "SoftJointLimitSpring.spring", "SoftJointLimitSpring.damper",
            "JointDrive.positionSpring", "JointDrive.positionDamper", "JointDrive.maximumForce", "JointDrive.useAcceleration",
            // ...and a ConfigurableJoint's drives (Lowerer.Unity.Physics.Joints.Drives.cs)
            "ConfigurableJoint.targetRotation", "ConfigurableJoint.targetPosition", "ConfigurableJoint.targetVelocity", "ConfigurableJoint.targetAngularVelocity",
            "ConfigurableJoint.rotationDriveMode", "ConfigurableJoint.xDrive", "ConfigurableJoint.yDrive", "ConfigurableJoint.zDrive",
            "ConfigurableJoint.angularXDrive", "ConfigurableJoint.angularYZDrive", "ConfigurableJoint.slerpDrive",
        };

        const string ConfigurableRefused = "can't be used in simulated code. Set it in the Inspector. Code can only change a configurable joint's drives.";
        const string JointLimitSpringsSaid = "isn't supported. Simulated joint limits are always hard.";
        const string JointProjection = "isn't needed in simulated physics. Remove this line.";

        // ...and each the simulation has nothing for, with why and what to write
        static readonly Dictionary<string, string> JointRefused = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["Joint.massScale"] = "isn't supported in simulated physics. Remove this line.",
            ["Joint.connectedMassScale"] = "isn't supported in simulated physics. Remove this line.",
            ["Joint.enablePreprocessing"] = "isn't supported in simulated physics. Remove this line.",
            ["Joint.autoConfigureConnectedOrientation"] = "isn't supported in simulated physics. Joint orientation is always set automatically.",
            ["Joint.connectedOrientation"] = "isn't supported in simulated physics. Joint orientation is always set automatically.",
            ["Joint..ctor"] = "can't be created with `new`. Use `gameObject.AddComponent<PurrHingeJoint>()`.",
            ["HingeJoint.extendedLimits"] = "isn't supported in simulated physics. Hinge limits stop at 178 degrees either way.",
            ["HingeJoint..ctor"] = "can't be created with `new`. Use `gameObject.AddComponent<PurrHingeJoint>()`.",
            ["FixedJoint..ctor"] = "can't be created with `new`. Use `gameObject.AddComponent<PurrFixedJoint>()`.",
            ["SpringJoint..ctor"] = "can't be created with `new`. Use `gameObject.AddComponent<PurrSpringJoint>()`.",
            ["CharacterJoint.twistLimitSpring"] = JointLimitSpringsSaid,
            ["CharacterJoint.swingLimitSpring"] = JointLimitSpringsSaid,
            ["CharacterJoint.enableProjection"] = JointProjection,
            ["CharacterJoint.projectionAngle"] = JointProjection,
            ["CharacterJoint.projectionDistance"] = JointProjection,
            ["CharacterJoint..ctor"] = "can't be created with `new`. Use `gameObject.AddComponent<PurrCharacterJoint>()`.",
            ["ConfigurableJoint..ctor"] = "can't be created in simulated code. Add a PurrConfigurableJoint in the Inspector.",
        };

        // A ConfigurableJoint's own members, every one as ConfigurableRefused says but its drives
        static string JointRefusal(string key) =>
            JointRefused.TryGetValue(key, out var why) ? why : key.StartsWith("ConfigurableJoint.", StringComparison.Ordinal) && !IsJointDriveMember(key) ? ConfigurableRefused : null;

        static bool IsJointMember(ISymbol symbol) =>
            symbol?.ContainingType is INamedTypeSymbol owner && (IsUnity(owner) ? IsUnityJoint(owner) || JointValues.ContainsKey(owner.Name) || JointEnums.Contains(owner.Name) : IsUnityJoint(owner));

        // A member of a joint's (`hinge.angle`, `joint.connectedBody`) or of a value's (`limits.min`), read. One set as a
        // statement of its own is JointAssignment's. (`joint.gameObject` and `joint.transform` are its object's, as the
        // identity's spelling reaches them through JointEntityText.) Null for any other member
        string JointMember(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            var owner = symbol?.ContainingType;
            if (owner == null)
                return null;
            if (!IsJointMember(symbol))
                return null;
            if (symbol is IFieldSymbol constant && constant.HasConstantValue)
                return Convert.ToString(constant.ConstantValue, CultureInfo.InvariantCulture);
            string key = KeyOf(owner, symbol), said = owner.Name + "." + symbol.Name;
            if (JointRefusal(key) is string why)
                return RefuseAt(m, "PCS0533", $"`{said}` {why}");
            if (!JointMapped.Contains(key))
                return RefuseAt(m, "PCS0533", $"`{said}` has no simulated version.");
            // A value's part, read or set where it is
            if (JointValues.ContainsKey(owner.Name))
            {
                if (IsWritten(m) && JointPartIgnored(owner.Name, symbol.Name, m.Parent as AssignmentExpressionSyntax) is string ignored)
                    return RefuseAt(m.Parent, "PCS0533", ignored);
                return Operand(m.Expression) + "." + symbol.Name;
            }
            if (IsWritten(m))
                return RefuseAt(m, "PCS0533", $"Set `{m}` in its own statement: `{m} = ...;`");
            if (code == null)
                return RefuseAt(m, "PCS0521", "A joint can't be read here. Read it inside a method, not in a property, operator or constant.");
            string joint = Expression(m.Expression), world = code.WorldName;
            switch (key)
            {
                case "Joint.anchor": return JointHelper("UnityJointAnchor") + "(" + world + ", " + joint + ")";
                case "Joint.connectedAnchor": return JointHelper("UnityJointConnectedAnchor") + "(" + world + ", " + joint + ")";
                case "Joint.axis": return JointHelper("UnityJointAxis") + "(" + world + ", " + joint + ")";
                case "CharacterJoint.swingAxis": return JointHelper("UnityJointSwingAxis") + "(" + world + ", " + joint + ")";
                case "Joint.autoConfigureConnectedAnchor": return "!" + world + ".Has<" + JointHelper("UnityAnchorKept") + ">(" + joint + ")";
                case "Joint.connectedBody": return JointHelper("UnityJointConnected") + "(" + world + ", " + joint + ")";
                case "Joint.breakForce": return JointHelper("UnityJointBreakForce") + "(" + world + ", " + joint + ")";
                case "Joint.breakTorque": return JointHelper("UnityJointBreakTorque") + "(" + world + ", " + joint + ")";
                case "Joint.currentForce": return world + ".Get<Box3D.Measured>(" + joint + ").force";
                case "Joint.currentTorque": return world + ".Get<Box3D.Measured>(" + joint + ").torque";
                case "Joint.enableCollision": return world + ".Get<Box3D.Joint>(" + joint + ").collideConnected";
                case "HingeJoint.angle": return JointHelper("UnityHingeAngle") + "(" + world + ", " + joint + ")";
                case "HingeJoint.velocity": return JointHelper("UnityHingeVelocity") + "(" + world + ", " + joint + ")";
                case "HingeJoint.useLimits": return world + ".Get<Box3D.RevoluteJoint>(" + joint + ").enableLimit";
                case "HingeJoint.useMotor": return world + ".Get<Box3D.RevoluteJoint>(" + joint + ").enableMotor";
                case "HingeJoint.limits": return JointHelper("UnityHingeLimits") + "(" + world + ", " + joint + ")";
                case "HingeJoint.motor": return JointHelper("UnityHingeMotor") + "(" + world + ", " + joint + ")";
                case "CharacterJoint.lowTwistLimit": return JointHelper("UnityTwistLimit") + "(" + world + ", " + joint + ", true)";
                case "CharacterJoint.highTwistLimit": return JointHelper("UnityTwistLimit") + "(" + world + ", " + joint + ", false)";
                case "CharacterJoint.swing1Limit":
                case "CharacterJoint.swing2Limit": return JointHelper("UnitySwingLimit") + "(" + world + ", " + joint + ")";
                case "HingeJoint.useSpring": return JointHelper("UnityHingeUseSpring") + "(" + world + ", " + joint + ")";
                case "HingeJoint.spring": return JointHelper("UnityHingeSpring") + "(" + world + ", " + joint + ")";
                case "HingeJoint.useAcceleration": return world + ".Get<" + JointHelper("UnityJointSprung") + ">(" + joint + ").acceleration";
                // A SpringJoint's, as Unity has them (UnityJointSprung, which every SpringJoint has where the code reaches one)
                case "SpringJoint.spring":
                case "SpringJoint.damper":
                case "SpringJoint.minDistance":
                case "SpringJoint.maxDistance":
                case "SpringJoint.tolerance": return world + ".Get<" + JointHelper("UnityJointSprung") + ">(" + joint + ")." + symbol.Name;
            }
            if (IsJointDriveMember(key))
                return JointDriveRead(symbol.Name, world, joint);
            return RefuseAt(m, "PCS0533", $"`{said}` has no simulated version.");
        }

        // A member's key as the tables name it: the type that declares it (Joint's own for every kind's), by Unity's
        // name, which one of the package's own is keyed by too (PurrHingeJoint.useMotor is "HingeJoint.useMotor")
        static string KeyOf(INamedTypeSymbol owner, ISymbol symbol) => PhysicsName(owner) + "." + symbol.Name;

        // What each member set is, of a joint that's there: the helper that sets it (JointHelper), handed the World, the
        // joint and the value. Null for one that isn't set
        static string JointSetter(string key) => key switch
        {
            "Joint.anchor" => "UnityJointSetAnchor",
            "Joint.connectedAnchor" => "UnityJointSetConnectedAnchor",
            "Joint.axis" => "UnityJointSetAxis",
            "CharacterJoint.swingAxis" => "UnityJointSetSwingAxis",
            "Joint.autoConfigureConnectedAnchor" => "UnityJointSetAutoAnchor",
            "Joint.connectedBody" => "UnityJointConnect",
            "Joint.breakForce" => "UnityJointSetBreakForce",
            "Joint.breakTorque" => "UnityJointSetBreakTorque",
            "Joint.enableCollision" => "UnityJointSetCollision",
            "HingeJoint.useLimits" => "UnityHingeSetUseLimits",
            "HingeJoint.limits" => "UnityHingeSetLimits",
            "HingeJoint.useMotor" => "UnityHingeSetUseMotor",
            "HingeJoint.motor" => "UnityHingeSetMotor",
            "CharacterJoint.lowTwistLimit" => "UnitySetLowTwist",
            "CharacterJoint.highTwistLimit" => "UnitySetHighTwist",
            "CharacterJoint.swing1Limit" => "UnitySetSwingLimit",
            "CharacterJoint.swing2Limit" => "UnitySetSwingLimit",
            "HingeJoint.useSpring" => "UnityHingeSetUseSpring",
            "HingeJoint.spring" => "UnityHingeSetSpring",
            "HingeJoint.useAcceleration" => "UnityHingeSetUseAcceleration",
            "SpringJoint.spring" => "UnitySpringSetSpring",
            "SpringJoint.damper" => "UnitySpringSetDamper",
            "SpringJoint.minDistance" => "UnitySpringSetMinDistance",
            "SpringJoint.maxDistance" => "UnitySpringSetMaxDistance",
            "SpringJoint.tolerance" => "UnitySpringSetTolerance",
            _ => IsJointDriveMember(key) ? JointDriveSetter(key.Substring("ConfigurableJoint.".Length)) : null,
        };

        // `joint.member = value;` of a joint that's there: its helper, in a statement of its own, before the package's
        // step. Null for any other assignment
        string JointAssignment(AssignmentExpressionSyntax a)
        {
            if (!(Strip(a.Left) is MemberAccessExpressionSyntax m) || !(model.GetSymbolInfo(m).Symbol is IPropertySymbol property) || !IsUnityJoint(property.ContainingType))
                return null;
            string key = KeyOf(property.ContainingType, property);
            if (JointRefusal(key) != null || !JointMapped.Contains(key))
                return null; // (refused where the member is lowered)
            string setter = JointSetter(key);
            if (setter == null)
                return RefuseAt(m, "PCS0533", $"`{property.ContainingType.Name}.{property.Name}` is read-only.");
            if (!a.IsKind(SyntaxKind.SimpleAssignmentExpression) || !IsStatementOfItsOwn(a))
                return RefuseAt(a, "PCS0533", $"Set all of `{m}` at once, in its own statement: `{m} = ...;`");
            if (code == null)
                return RefuseAt(m, "PCS0521", "A joint can't be changed here. Change it inside a method, not in a property, operator or constant.");
            if (MadeThisTick(m.Expression) is string made)
                return RefuseAt(a, "PCS0533", made);
            return JointHelper(setter) + "(" + code.WorldName + ", " + Expression(m.Expression) + ", " + (property.Name == "connectedBody" ? JointBodyValue(a.Right) : Expression(a.Right)) + ")";
        }

        // ---- What a method's facts take of them ----

        // GetComponent<HingeJoint>() and AddComponent<HingeJoint>() ask the World, and AddComponent makes the joint
        // through it. True for those
        bool JointAsked(Facts f, IMethodSymbol method)
        {
            var api = ApiOf(method);
            if (method.TypeArguments.Length != 1 || !IsUnityJoint(method.TypeArguments[0]))
                return false;
            if (api == Api.GetComponent || api == Api.HasComponent || api == Api.TryGetComponent)
                Asks(f, Access.Read);
            else if (api == Api.AddComponent)
                Asks(f, Access.Read);
            else
                return false;
            return true;
        }

        // A member of a joint read asks the World, and one set changes it: the method then runs before the package's step,
        // where Unity's FixedUpdate runs before PhysX's. True for those
        bool JointFacts(Facts f, ExpressionSyntax node, ISymbol symbol)
        {
            var owner = symbol?.ContainingType;
            if (owner == null || !IsUnity(owner) && !IsUnityJoint(owner))
                return false;
            bool component = IsUnity(owner) && (owner.Name == "Component" || owner.Name == "Object") && node is MemberAccessExpressionSyntax of && IsUnityJoint(f.Model.GetTypeInfo(of.Expression).Type);
            if (!component && !IsUnityJoint(owner))
                return false;
            bool set = !component && IsWritten(node);
            // A line folded into a joint's making sets the value it's made of, not the World (JointStatement)
            if (set && node.Ancestors().OfType<StatementSyntax>().FirstOrDefault() is StatementSyntax line && IsFoldedLine(line, f.Model))
                return true;
            Asks(f, set ? Access.Write : Access.Read);
            return true;
        }

        // ---- AddComponent<HingeJoint>(), and the lines after it that set it ----

        // The members a joint is made with from the lines right after its AddComponent, each the field of
        // UnityJointMade it sets and how the value goes there
        static readonly Dictionary<string, (string Field, string Part)> JointFolded = new Dictionary<string, (string, string)>(StringComparer.Ordinal)
        {
            ["Joint.connectedBody"] = ("connectedBody", null), ["Joint.anchor"] = ("anchor", null), ["Joint.connectedAnchor"] = ("connectedAnchor", null),
            ["Joint.autoConfigureConnectedAnchor"] = ("autoConfigureConnectedAnchor", null), ["Joint.axis"] = ("axis", null),
            ["Joint.breakForce"] = ("breakForce", null), ["Joint.breakTorque"] = ("breakTorque", null), ["Joint.enableCollision"] = ("enableCollision", null),
            ["HingeJoint.useLimits"] = ("useLimits", null), ["HingeJoint.limits"] = ("limits", null), ["HingeJoint.useMotor"] = ("useMotor", null), ["HingeJoint.motor"] = ("motor", null),
            ["CharacterJoint.swingAxis"] = ("swingAxis", null), ["CharacterJoint.lowTwistLimit"] = ("lowTwist", "limit"), ["CharacterJoint.highTwistLimit"] = ("highTwist", "limit"),
            ["CharacterJoint.swing1Limit"] = ("swing", "limit"), ["CharacterJoint.swing2Limit"] = ("swing", "limit"),
            ["HingeJoint.useSpring"] = ("useSpring", null), ["HingeJoint.spring"] = ("spring", null), ["HingeJoint.useAcceleration"] = ("useAcceleration", null),
            ["SpringJoint.spring"] = ("stiffness", null), ["SpringJoint.damper"] = ("damper", null), ["SpringJoint.minDistance"] = ("minDistance", null),
            ["SpringJoint.maxDistance"] = ("maxDistance", null), ["SpringJoint.tolerance"] = ("tolerance", null),
        };

        // The kinds `AddComponent` makes: the others are refused with what to do
        static readonly HashSet<string> JointsMade = new HashSet<string>(StringComparer.Ordinal) { "FixedJoint", "HingeJoint", "CharacterJoint", "SpringJoint" };

        // The statements folded into a joint's making, which are written there and nothing where they are
        readonly HashSet<StatementSyntax> jointFolded = new HashSet<StatementSyntax>();

        // `AddComponent<HingeJoint>()` where it isn't a statement the joint's lines follow (JointStatement): made with
        // Unity's defaults. Null for any other type
        string JointAdded(InvocationExpressionSyntax call, IMethodSymbol method, ExpressionSyntax receiver)
        {
            if (method.TypeArguments.Length != 1 || !IsUnityJoint(method.TypeArguments[0]))
                return null;
            string kind = JointMaking(call, method);
            if (kind == null)
                return "default";
            return JointHelper("UnityAdd" + kind) + "(" + TheWorld(call) + ", " + JointMadeType() + " { on = " + JointObjectOf(receiver, call) + " })";
        }

        // The kind an AddComponent makes, or null, said, for one the simulation doesn't make yet
        string JointMaking(SyntaxNode at, IMethodSymbol method)
        {
            string kind = PhysicsName(method.TypeArguments[0]), said = method.TypeArguments[0].Name;
            if (JointsMade.Contains(kind))
                return kind;
            if (kind == "ConfigurableJoint")
                RefuseAt(at, "PCS0533", $"`{said}` can't be added during a match. Add it in the Inspector, or spawn a prefab that has it.");
            else
                RefuseAt(at, "PCS0510", $"`AddComponent<{said}>()` can't add this joint. Use `PurrHingeJoint`, `PurrFixedJoint`, `PurrSpringJoint` or `PurrCharacterJoint`.");
            return null;
        }

        // `var joint = gameObject.AddComponent<HingeJoint>();` (or `joint = ...;`, a local or a field), and the
        // statements right after it that set one of its members JointFolded has, given values that don't name it: one
        // value of Unity's defaults, those set on it, and the joint made of it. True for those statements, each folded
        // one written with the first
        bool JointStatement(StatementSyntax s, int depth)
        {
            if (jointFolded.Contains(s))
                return true;
            if (code == null || !(MadeJoint(s, model) is (ISymbol target, InvocationExpressionSyntax call, IMethodSymbol method)))
                return false;
            string kind = JointMaking(call, method);
            if (kind == null)
                return true;
            var folded = FoldedAfter(s, target, model).ToList();
            string made = UniqueLocal(target.Name + "Made");
            Line(depth, "mut var " + made + " = " + JointMadeType() + " { on = " + JointObjectOf(ReceiverOf(call), call) + " };");
            foreach (var next in folded)
            {
                var set = (AssignmentExpressionSyntax)Strip(((ExpressionStatementSyntax)next).Expression);
                var member = (MemberAccessExpressionSyntax)Strip(set.Left);
                var property = (IPropertySymbol)model.GetSymbolInfo(member).Symbol;
                From(next);
                var (field, part) = JointFolded[KeyOf(property.ContainingType, property)];
                string value = property.Name == "connectedBody" ? JointBodyValue(set.Right) : Expression(set.Right);
                Line(depth, made + "." + field + " = " + (part == null ? value : "(" + value + ")." + part) + ";");
                jointFolded.Add(next);
            }
            From(s);
            // `var joint = ...`, `joint = ...`, `this.joint = ...`: the joint named, where anything names it after its lines
            string written = "";
            if (s is LocalDeclarationStatementSyntax declared)
                written = UsedPast(s, folded, target) ? "var " + declared.Declaration.Variables[0].Identifier.ValueText + " = " : "";
            else
                written = Expression(((AssignmentExpressionSyntax)Strip(((ExpressionStatementSyntax)s).Expression)).Left) + " = ";
            Line(depth, written + JointHelper("UnityAdd" + kind) + "(" + code.WorldName + ", " + made + ");");
            return true;
        }

        // A statement that makes a joint and names it (`var joint = gameObject.AddComponent<HingeJoint>();`, `joint =
        // ...;` of a local or a field): what it names, and the AddComponent. Null for any other
        static (ISymbol, InvocationExpressionSyntax, IMethodSymbol)? MadeJoint(StatementSyntax s, CachedModel m)
        {
            ExpressionSyntax value;
            ISymbol target;
            switch (s)
            {
                case LocalDeclarationStatementSyntax d when d.Declaration.Variables.Count == 1 && d.Declaration.Variables[0].Initializer != null:
                    value = d.Declaration.Variables[0].Initializer.Value;
                    target = m.GetDeclaredSymbol(d.Declaration.Variables[0]);
                    break;
                case ExpressionStatementSyntax e when Strip(e.Expression) is AssignmentExpressionSyntax a && a.IsKind(SyntaxKind.SimpleAssignmentExpression)
                                                       && (Strip(a.Left) is IdentifierNameSyntax || Strip(a.Left) is MemberAccessExpressionSyntax self && Strip(self.Expression) is ThisExpressionSyntax):
                    value = a.Right;
                    target = m.GetSymbolInfo(Strip(a.Left)).Symbol;
                    break;
                default:
                    return null;
            }
            if (!(target is ILocalSymbol || target is IFieldSymbol) || !(Strip(value) is InvocationExpressionSyntax call) || !(m.GetSymbolInfo(call).Symbol is IMethodSymbol method)
                || ApiOf(method) != Api.AddComponent || method.TypeArguments.Length != 1 || !IsUnityJoint(method.TypeArguments[0]))
                return null;
            return (target, call, method);
        }

        // Whether `line` is one folded into a joint's making: one of the lines right after it that set it
        static bool IsFoldedLine(StatementSyntax line, CachedModel m)
        {
            if (!(line.Parent is BlockSyntax block))
                return false;
            for (int i = block.Statements.IndexOf(line) - 1; i >= 0; i--)
                if (MadeJoint(block.Statements[i], m) is (ISymbol target, _, _))
                    return FoldedAfter(block.Statements[i], target, m).Contains(line);
                else if (!(block.Statements[i] is ExpressionStatementSyntax))
                    return false;
            return false;
        }

        // Whether a local a joint was made into is named after the lines folded into its making
        bool UsedPast(StatementSyntax s, List<StatementSyntax> folded, ISymbol target)
        {
            var body = s.Ancestors().FirstOrDefault(n => n is BaseMethodDeclarationSyntax || n is LocalFunctionStatementSyntax || n is AnonymousFunctionExpressionSyntax || n is AccessorDeclarationSyntax);
            return (body ?? s.Parent).Under<IdentifierNameSyntax>()
                .Any(n => n.SpanStart > s.Span.End && !folded.Any(f => f.Span.Contains(n.Span)) && Same(model.GetSymbolInfo(n).Symbol, target));
        }

        // A Rigidbody a joint is connected to, as its entity: none for null
        string JointBodyValue(ExpressionSyntax e) => IsNull(e) ? "default" : IsKeptBody(model.GetTypeInfo(e).Type) ? EntityText(e) : Expression(e);

        // The statements after `s` in its block that set a member of `target` a joint is made with, to a value that
        // doesn't name it, up to the first that doesn't
        static IEnumerable<StatementSyntax> FoldedAfter(StatementSyntax s, ISymbol target, CachedModel m)
        {
            if (!(s.Parent is BlockSyntax block))
                yield break;
            for (int i = block.Statements.IndexOf(s) + 1; i < block.Statements.Count; i++)
            {
                var next = block.Statements[i];
                if (!(next is ExpressionStatementSyntax line) || !(Strip(line.Expression) is AssignmentExpressionSyntax set) || !set.IsKind(SyntaxKind.SimpleAssignmentExpression)
                    || !(Strip(set.Left) is MemberAccessExpressionSyntax member) || !Same(m.GetSymbolInfo(Strip(member.Expression)).Symbol, target)
                    || !(m.GetSymbolInfo(member).Symbol is IPropertySymbol property) || !IsUnityJoint(property.ContainingType)
                    || !JointFolded.ContainsKey(KeyOf(property.ContainingType, property))
                    || set.Right.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>().Any(n => Same(m.GetSymbolInfo(n).Symbol, target)))
                    yield break;
                yield return next;
            }
        }

        // Where `e` names a joint this method made earlier in the tick, a line before it and no `yield` between, past the
        // lines folded into its making: why setting it here does nothing, and what to write. Null for any other
        string MadeThisTick(ExpressionSyntax e)
        {
            var target = model.GetSymbolInfo(Strip(e)).Symbol;
            if (!(target is ILocalSymbol || target is IFieldSymbol))
                return null;
            var body = e.Ancestors().FirstOrDefault(n => n is BaseMethodDeclarationSyntax || n is LocalFunctionStatementSyntax || n is AnonymousFunctionExpressionSyntax);
            if (body == null)
                return null;
            // ...in the block the joint is made in, after it: a line the same run of the method comes to (a line of
            // another branch may be in another tick, and is left to it)
            var before = body.Under<StatementSyntax>().Where(st => st.SpanStart < e.SpanStart).ToList();
            var making = before.LastOrDefault(st => MadeJoint(st, model) is (ISymbol made, _, _) && Same(made, target) && st.Parent is BlockSyntax block && block.Span.Contains(e.Span));
            if (making == null || before.Any(st => st.SpanStart > making.SpanStart && st is YieldStatementSyntax))
                return null;
            return $"Set `{Strip(e)}` right after its `AddComponent`, before any other line: `var joint = gameObject.AddComponent<PurrHingeJoint>(); joint.connectedBody = body; joint.anchor = ...;`";
        }

        // A local's name for the helper value, not one in the method already
        string UniqueLocal(string name)
        {
            var taken = new HashSet<string>(code.Method?.DeclaringSyntaxReferences.SelectMany(r => r.GetSyntax().DescendantNodes()).OfType<VariableDeclaratorSyntax>().Select(v => v.Identifier.ValueText) ?? Enumerable.Empty<string>(), StringComparer.Ordinal);
            string unique = name;
            for (int i = 2; taken.Contains(unique); i++)
                unique = name + i.ToString(CultureInfo.InvariantCulture);
            return unique;
        }

        // ---- Whether the game's code measures its joints, and connects them elsewhere ----

        bool? jointsMeasured, jointsReconnected, jointsSprung;

        // Its code reads or sets what breaks a joint (`breakForce`, `breakTorque`, `currentForce`, `currentTorque`): purr
        // unity measures every joint (Box3D.Measured), and AddComponent makes each measured
        bool JointsMeasured() => jointsMeasured ??= NamesJointMember("breakForce", "breakTorque", "currentForce", "currentTorque");

        // ...and sets `connectedBody` of a joint already made: purr unity gives every joint a static body of its own, the
        // world's. A line folded into an AddComponent's making isn't one: a joint the code makes has its body anyway
        bool JointsReconnected() => jointsReconnected ??= NamesJointMember("connectedBody");

        // ...and reads or sets a spring, a hinge's (its useAcceleration too) or a SpringJoint's, or makes a SpringJoint: purr
        // unity gives every hinge and SpringJoint Unity's numbers of its spring (UnityJointSprung) and the package's drive
        // that pulls by them (Box3D.JointDrive), which UnityJointSprungSet sets together
        bool JointsSprung() => jointsSprung ??= NamesJointMember("useSpring", "spring", "damper", "minDistance", "maxDistance", "tolerance", "useAcceleration")
            || AddsJoint("SpringJoint");

        // Whether the game's code adds a joint of the kind (`AddComponent<SpringJoint>()`)
        bool AddsJoint(string kind)
        {
            foreach (var tree in GameTrees("AddComponent"))
            {
                var m = ModelOf(tree);
                foreach (var name in tree.All<GenericNameSyntax>())
                    if (name.Identifier.ValueText == "AddComponent" && name.TypeArgumentList.Arguments.Count == 1
                        && m.GetTypeInfo(name.TypeArgumentList.Arguments[0]).Type is INamedTypeSymbol type && PhysicsName(type) == kind && IsUnityJoint(type))
                        return true;
            }
            return false;
        }

        bool NamesJointMember(params string[] names)
        {
            foreach (var tree in GameTrees(names))
            {
                var m = ModelOf(tree);
                foreach (var name in tree.All<IdentifierNameSyntax>())
                    if (Array.IndexOf(names, name.Identifier.ValueText) >= 0 && m.GetSymbolInfo(name).Symbol is IPropertySymbol p && IsUnityJoint(p.ContainingType)
                        && (p.Name != "connectedBody" || Reconnects(name, m)))
                        return true;
            }
            return false;
        }

        // A set of `connectedBody` of a joint already made, not one of the lines its AddComponent's making folds in
        bool Reconnects(IdentifierNameSyntax name, CachedModel m)
        {
            var e = name.Parent is MemberAccessExpressionSyntax access && access.Name == name ? access : (ExpressionSyntax)name;
            return IsWritten(e) && !(e.Parent is AssignmentExpressionSyntax set && set.Left == e && set.Parent is ExpressionStatementSyntax line && IsFoldedLine(line, m));
        }

        // The facts' line that says so, to the bake (Identity, the assembly's facts). Unity's numbers of a spring or a drive
        // are asked for where the match's code declares what holds them: one that a plain script or a [View] alone reaches
        // declares none, and the bake would give the joints a component that isn't there
        string JointFacts() => (JointsMeasured() ? ",\n  \"jointsMeasured\": true" : "") + (JointsReconnected() ? ",\n  \"jointsReconnected\": true" : "")
            + (helpers.ContainsKey("UnityJointSprung") ? ",\n  \"jointsSprung\": true" : "") + (helpers.ContainsKey("UnityJointDriven") ? ",\n  \"jointsDriven\": true" : "");

        // ---- A joint kept in a field ----

        // A field of an identity typed as a joint: its entity, a field of the component, which the code gives it. One
        // Unity saves, which the Inspector may give a joint, is refused where it's declared: purr unity doesn't take a
        // joint the Inspector names yet. Null for any other field
        string JointFieldKind(ISymbol member, ITypeSymbol type, bool report)
        {
            if (!IsUnityJoint(type))
                return null;
            if (report && member is IFieldSymbol field && Serialized(field, null))
                Report(member.Locations[0], "PCS0533", $"`{member.Name}` can't be set from the Inspector yet. Make it private or [NonSerialized], and set it in `Awake`: `{member.Name} = GetComponent<{type.Name}>();`.");
            return IsLocalMember(member) ? "local" : "state";
        }

        // ---- Coverage ----

        // Every public member of Unity's joints and their values (the stand-in written from Unitys' own) is mapped or
        // refused with its reason: what a newer Unity adds, and what a table names that Unity has none of, is listed
        public static IReadOnlyList<string> JointCoverage(Compilation compilation)
        {
            var problems = new List<string>();
            foreach (var typeName in JointKinds.Keys.Concat(JointValues.Keys))
            {
                var type = compilation.GetTypeByMetadataName("UnityEngine." + typeName);
                if (type == null)
                {
                    problems.Add($"UnityEngine.{typeName} isn't referenced");
                    continue;
                }
                var members = type.GetMembers().Where(m => m.DeclaredAccessibility == Accessibility.Public && !m.IsImplicitlyDeclared
                    && !(m is IMethodSymbol method && method.MethodKind != MethodKind.Ordinary && method.MethodKind != MethodKind.Constructor)).Select(m => typeName + "." + m.Name).Distinct();
                foreach (var key in members.OrderBy(k => k, StringComparer.Ordinal))
                {
                    bool mapped = JointMapped.Contains(key), refused = JointRefusal(key) != null;
                    if (mapped == refused && !(key.EndsWith("..ctor", StringComparison.Ordinal) && JointValues.ContainsKey(typeName)))
                        problems.Add(mapped ? $"{key} is both mapped and refused" : $"{key} is neither mapped nor refused with a reason");
                }
            }
            return problems;
        }
    }
}
