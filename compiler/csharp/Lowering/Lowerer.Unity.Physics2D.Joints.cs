// The package's 2D joints in simulated code (PurrHingeJoint2D and the others: Runtime/Api/PurrJoint2D.cs), reached,
// read, changed and destroyed as Unity's Joint2D is, under Unity's names. A joint is the entity purr unity bakes it
// into (compiler/cli/unity_joints2d.inc): an entity under its object's, with the Box2D package's Joint, whose `a` is the
// object's own body and `b` its Connected Rigid Body or, with none, a static body of the joint's own entity, and the
// one type's settings that does what Unity's kind does. In the simulation's code a joint is that entity, an Entity:
// `GetComponent<PurrHingeJoint2D>()` is the object's first joint of the kind, found among what is under it; each member
// is read through the World and changed in it, by a helper written once into the output, and `Destroy(joint)` destroys
// the entity. What Box2D's joints don't carry, or the code can't change yet, is refused with why and what to write.

using System;
using System.Collections.Generic;
using System.Globalization;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // ---- Types ----

        // One of the package's 2D joints, any kind (its base PurrJoint2D, PurrAnchoredJoint2D too)
        static bool IsJoint2D(ITypeSymbol type)
        {
            for (var t = type as INamedTypeSymbol; t != null; t = t.BaseType)
                if (PurrNamed(t, Twins2D) != null)
                    return true;
            return false;
        }

        // Each kind's settings component, which the finder asks for (the bases: any joint)
        static readonly Dictionary<string, string> Joint2DSettings = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["Joint2D"] = null, ["AnchoredJoint2D"] = null, ["HingeJoint2D"] = "Box2D.RevoluteJoint", ["FixedJoint2D"] = "Box2D.WeldJoint",
            ["DistanceJoint2D"] = "Box2D.DistanceJoint", ["SpringJoint2D"] = "Box2D.DistanceJoint", ["SliderJoint2D"] = "Box2D.PrismaticJoint",
            ["WheelJoint2D"] = "Box2D.WheelJoint", ["FrictionJoint2D"] = "Box2D.MotorJoint",
        };

        // ...and the values Unity's 2D joints take and give, each a struct of the simulation's
        static readonly Dictionary<string, string> Joint2DValues = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["JointMotor2D"] = "UnityJointMotor2D", ["JointAngleLimits2D"] = "UnityJointAngleLimits2D",
            ["JointTranslationLimits2D"] = "UnityJointTranslationLimits2D", ["JointSuspension2D"] = "UnityJointSuspension2D",
        };

        static bool IsJoint2DValue(ITypeSymbol type) => type is INamedTypeSymbol n && IsUnity(n) && Joint2DValues.ContainsKey(n.Name);

        // A 2D joint is its entity; a value of one, the simulation's struct. Null for any other type
        string Joint2DTypeName(INamedTypeSymbol type) =>
            IsJoint2D(type) ? "Entity" : IsJoint2DValue(type) ? Joint2DHelper(Joint2DValues[type.Name]) : null;

        // `new JointMotor2D { motorSpeed = 90 }`: the simulation's struct, Unity's defaults where it says none. Null for any
        // other type
        string Joint2DCreation(BaseObjectCreationExpressionSyntax creation, INamedTypeSymbol type)
        {
            if (IsJoint2D(type))
                return RefuseAt(creation, "PCS0533", $"`new {type.Name}()` isn't supported in simulated code. Add the {type.Name} in the Inspector, or spawn a prefab that has one.");
            if (!IsJoint2DValue(type))
                return null;
            if (creation.ArgumentList != null && creation.ArgumentList.Arguments.Count > 0)
                return RefuseAt(creation, "PCS0141", $"Create a {type.Name} with named fields: `new {type.Name} {{ ... }}`.");
            var parts = new List<string>();
            foreach (var given in creation.Initializer?.Expressions ?? default)
            {
                if (!(given is AssignmentExpressionSyntax set) || !(set.Left is IdentifierNameSyntax part))
                    return RefuseAt(given, "PCS0141", $"Create a {type.Name} with named fields: `new {type.Name} {{ ... }}`.");
                parts.Add(part.Identifier.ValueText + " = " + Expression(set.Right));
            }
            return Joint2DHelper(Joint2DValues[type.Name]) + (parts.Count == 0 ? " { }" : " { " + string.Join(", ", parts) + " }");
        }

        // ---- What the code names a joint by ----

        // GetComponent and HasComponent of a 2D joint, the object's own or another's: its first of the kind (any kind for
        // PurrJoint2D and PurrAnchoredJoint2D), the entity under the object's; none where it has none. Null for any other
        // type
        string Joint2DComponent(InvocationExpressionSyntax call, IMethodSymbol method, ExpressionSyntax receiver)
        {
            var api = ApiOf(method);
            if (api != Api.GetComponent && api != Api.HasComponent && api != Api.TryGetComponent || method.TypeArguments.Length != 1 || !IsJoint2D(method.TypeArguments[0]))
                return null;
            string kind = PurrNamed(method.TypeArguments[0], Twins2D), on = receiver == null ? "" : receiver + ".";
            if (api == Api.TryGetComponent)
                return RefuseAt(call, "PCS0504", $"Check a joint against null instead: `var joint = {on}GetComponent<{method.TypeArguments[0].Name}>(); if (joint != null) ...`");
            string entity = receiver == null || SelfEntity(receiver, code) ? OwnEntity(call) : EntityText(receiver);
            string found = Joint2DHelper(Joint2DFinder(kind)) + "(" + TheWorld(call) + ", " + entity + ")";
            return api == Api.HasComponent ? "(" + found + " != default)" : found;
        }

        // `AddComponent<PurrHingeJoint2D>()`: refused with what to write. Null for any other type
        string Joint2DAdded(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (method.TypeArguments.Length != 1 || !IsJoint2D(method.TypeArguments[0]))
                return null;
            string said = method.TypeArguments[0].Name;
            return RefuseAt(call, "PCS0533", $"A 2D joint can't be added in simulated code yet. Add the {said} in the Inspector or on a prefab, then change it with `GetComponent<{said}>()`.");
        }

        // `Destroy(joint)`: its entity, and the static body of its own with it. Null for anything else
        string Joint2DDestroyed(InvocationExpressionSyntax call)
        {
            var arguments = call.ArgumentList.Arguments;
            if (arguments.Count == 0 || !IsJoint2D(model.GetTypeInfo(arguments[0].Expression).Type))
                return null;
            if (arguments.Count == 2)
                return RefuseAt(call, "PCS0512", $"`Destroy` can't take a delay for a joint. Use a coroutine: `IEnumerator Let() {{ yield return new WaitForSeconds(seconds); Destroy({arguments[0].Expression}); }}`, started with `StartCoroutine(Let());`.");
            return OrNone(arguments[0].Expression, Operand(arguments[0].Expression)) + ".Destroy()";
        }

        // The object a joint is on (its `a`): what `joint.gameObject`, `joint.transform` and `joint.GetComponent<T>()`
        // reach. Null for what is no 2D joint
        string Joint2DEntityText(ExpressionSyntax e)
        {
            if (!IsJoint2D(model.GetTypeInfo(e).Type) || model.GetSymbolInfo(e).Symbol is ITypeSymbol)
                return null;
            return Joint2DHelper("UnityJoint2DObject") + "(" + TheWorld(e) + ", " + Expression(e) + ")";
        }

        // `joint == null`, `joint != other`: whether the joint is there (one broken or destroyed isn't), and whether two
        // are one. Null for any other comparison
        string Joint2DCompare(BinaryExpressionSyntax b)
        {
            bool left = IsJoint2D(model.GetTypeInfo(b.Left).Type), right = IsJoint2D(model.GetTypeInfo(b.Right).Type);
            if (!left && !right || !b.IsKind(SyntaxKind.EqualsExpression) && !b.IsKind(SyntaxKind.NotEqualsExpression))
                return null;
            bool equal = b.IsKind(SyntaxKind.EqualsExpression);
            if (NamesNone(b.Left) || NamesNone(b.Right))
            {
                string there = Joint2DThere(Expression(NamesNone(b.Left) ? b.Right : b.Left), b);
                return equal ? "!" + there : there;
            }
            return Expression(b.Left) + " " + b.OperatorToken.Text + " " + Expression(b.Right);
        }

        // ...and one where a bool goes (`if (hinge)`)
        string Joint2DThere(string joint, SyntaxNode at) => TheWorld(at) + ".Has<Box2D.Joint>(" + joint + ")";

        // ---- Members ----

        // Each member read, by `Kind.member` (the kind that declares it, by Unity's name), and the Purr it reads, `{0}`
        // the World and `{1}` the joint
        static readonly Dictionary<string, string> Joint2DReads = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["Joint2D.connectedBody"] = "UnityJoint2DConnected({0}, {1})",
            ["Joint2D.attachedRigidbody"] = "Entity<Box2D.Body>({0}.Get<Box2D.Joint>({1}).a)",
            ["Joint2D.enableCollision"] = "{0}.Get<Box2D.Joint>({1}).collideConnected",
            ["Joint2D.enabled"] = "{0}.Get<Box2D.Joint>({1}).enabled",
            ["Joint2D.breakForce"] = "UnityJoint2DBreakForce({0}, {1})",
            ["Joint2D.breakTorque"] = "UnityJoint2DBreakTorque({0}, {1})",
            ["Joint2D.reactionForce"] = "{0}.Get<Box2D.Joint>({1}).force",
            ["Joint2D.reactionTorque"] = "{0}.Get<Box2D.Joint>({1}).torque",
            ["HingeJoint2D.useMotor"] = "{0}.Get<Box2D.RevoluteJoint>({1}).enableMotor",
            ["HingeJoint2D.motor"] = "UnityHinge2DMotor({0}, {1})",
            ["HingeJoint2D.useLimits"] = "{0}.Get<Box2D.RevoluteJoint>({1}).enableLimit",
            ["HingeJoint2D.limits"] = "UnityHinge2DLimits({0}, {1})",
            ["HingeJoint2D.jointAngle"] = "UnityJoint2DAngle({0}, {1})",
            ["HingeJoint2D.jointSpeed"] = "UnityJoint2DSpeed({0}, {1})",
            ["HingeJoint2D.referenceAngle"] = "UnityJoint2DReference({0}, {1})",
            ["SliderJoint2D.useMotor"] = "{0}.Get<Box2D.PrismaticJoint>({1}).enableMotor",
            ["SliderJoint2D.motor"] = "UnitySlider2DMotor({0}, {1})",
            ["SliderJoint2D.useLimits"] = "{0}.Get<Box2D.PrismaticJoint>({1}).enableLimit",
            ["SliderJoint2D.limits"] = "UnitySlider2DLimits({0}, {1})",
            ["SliderJoint2D.jointTranslation"] = "UnityJoint2DTranslation({0}, {1})",
            ["SliderJoint2D.jointSpeed"] = "UnityJoint2DLinearSpeed({0}, {1})",
            ["SliderJoint2D.referenceAngle"] = "UnityJoint2DReference({0}, {1})",
            ["WheelJoint2D.useMotor"] = "{0}.Get<Box2D.WheelJoint>({1}).enableMotor",
            ["WheelJoint2D.motor"] = "UnityWheel2DMotor({0}, {1})",
            ["WheelJoint2D.suspension"] = "UnityWheel2DSuspension({0}, {1})",
            ["WheelJoint2D.jointTranslation"] = "UnityJoint2DTranslation({0}, {1})",
            ["WheelJoint2D.jointLinearSpeed"] = "UnityJoint2DLinearSpeed({0}, {1})",
            ["WheelJoint2D.jointSpeed"] = "UnityJoint2DSpeed({0}, {1})",
            ["WheelJoint2D.jointAngle"] = "UnityWheel2DAngle({0}, {1})",
            ["DistanceJoint2D.distance"] = "{0}.Get<Box2D.DistanceJoint>({1}).length",
            ["DistanceJoint2D.maxDistanceOnly"] = "UnityDistance2DRope({0}, {1})",
            ["SpringJoint2D.distance"] = "{0}.Get<Box2D.DistanceJoint>({1}).length",
            ["SpringJoint2D.frequency"] = "{0}.Get<Box2D.DistanceJoint>({1}).hertz",
            ["SpringJoint2D.dampingRatio"] = "{0}.Get<Box2D.DistanceJoint>({1}).dampingRatio",
            ["FixedJoint2D.frequency"] = "{0}.Get<Box2D.WeldJoint>({1}).angularHertz",
            ["FixedJoint2D.dampingRatio"] = "{0}.Get<Box2D.WeldJoint>({1}).angularDampingRatio",
            ["FixedJoint2D.referenceAngle"] = "UnityJoint2DReference({0}, {1})",
            ["FrictionJoint2D.maxForce"] = "{0}.Get<Box2D.MotorJoint>({1}).maxVelocityForce",
            ["FrictionJoint2D.maxTorque"] = "{0}.Get<Box2D.MotorJoint>({1}).maxVelocityTorque",
        };

        // ...and each set, its helper, handed the World, the joint and the value. A member read and not set is Unity's
        // read-only one
        static readonly Dictionary<string, string> Joint2DSetters = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["Joint2D.connectedBody"] = "UnityJoint2DConnect", ["Joint2D.enableCollision"] = "UnityJoint2DSetCollision",
            ["Joint2D.enabled"] = "UnityJoint2DSetEnabled", ["Joint2D.breakForce"] = "UnityJoint2DSetBreakForce", ["Joint2D.breakTorque"] = "UnityJoint2DSetBreakTorque",
            ["HingeJoint2D.useMotor"] = "UnityHinge2DSetUseMotor", ["HingeJoint2D.motor"] = "UnityHinge2DSetMotor",
            ["HingeJoint2D.useLimits"] = "UnityHinge2DSetUseLimits", ["HingeJoint2D.limits"] = "UnityHinge2DSetLimits",
            ["SliderJoint2D.useMotor"] = "UnitySlider2DSetUseMotor", ["SliderJoint2D.motor"] = "UnitySlider2DSetMotor",
            ["SliderJoint2D.useLimits"] = "UnitySlider2DSetUseLimits", ["SliderJoint2D.limits"] = "UnitySlider2DSetLimits",
            ["WheelJoint2D.useMotor"] = "UnityWheel2DSetUseMotor", ["WheelJoint2D.motor"] = "UnityWheel2DSetMotor", ["WheelJoint2D.suspension"] = "UnityWheel2DSetSuspension",
            ["DistanceJoint2D.distance"] = "UnityDistance2DSetDistance", ["DistanceJoint2D.maxDistanceOnly"] = "UnityDistance2DSetRope",
            ["SpringJoint2D.distance"] = "UnitySpring2DSetDistance", ["SpringJoint2D.frequency"] = "UnitySpring2DSetFrequency", ["SpringJoint2D.dampingRatio"] = "UnitySpring2DSetDampingRatio",
            ["FixedJoint2D.frequency"] = "UnityFixed2DSetFrequency", ["FixedJoint2D.dampingRatio"] = "UnityFixed2DSetDampingRatio",
            ["FrictionJoint2D.maxForce"] = "UnityFriction2DSetForce", ["FrictionJoint2D.maxTorque"] = "UnityFriction2DSetTorque",
        };

        const string Joint2DPlaced = "can't be used in simulated code yet. Set it in the Inspector.";
        const string Joint2DLimitState = "isn't supported in simulated code. Compare with the limits: `hinge.jointAngle >= hinge.limits.max`.";
        const string Joint2DMotorPush = "isn't supported in simulated code. Use `reactionTorque`, or `reactionForce` for a slider.";

        // ...and each the simulation has nothing for, with why and what to write
        static readonly Dictionary<string, string> Joint2DRefused = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["AnchoredJoint2D.anchor"] = Joint2DPlaced, ["AnchoredJoint2D.connectedAnchor"] = Joint2DPlaced,
            ["AnchoredJoint2D.autoConfigureConnectedAnchor"] = Joint2DPlaced, ["HingeJoint2D.useConnectedAnchor"] = Joint2DPlaced,
            ["SliderJoint2D.angle"] = "can't be used in simulated code yet. Set it in the Inspector.",
            ["SliderJoint2D.autoConfigureAngle"] = "can't be used in simulated code. Set it in the Inspector.",
            ["DistanceJoint2D.autoConfigureDistance"] = "can't be used in simulated code. Set `distance` instead.",
            ["SpringJoint2D.autoConfigureDistance"] = "can't be used in simulated code. Set `distance` instead.",
            ["Joint2D.breakAction"] = "can't be used in simulated code. Set it in the Inspector.",
            ["Joint2D.GetReactionForce"] = "can't use a custom time step in simulated code. Read `reactionForce`.",
            ["Joint2D.GetReactionTorque"] = "can't use a custom time step in simulated code. Read `reactionTorque`.",
            ["HingeJoint2D.limitState"] = Joint2DLimitState, ["SliderJoint2D.limitState"] = Joint2DLimitState,
            ["HingeJoint2D.GetMotorTorque"] = Joint2DMotorPush, ["WheelJoint2D.GetMotorTorque"] = Joint2DMotorPush, ["SliderJoint2D.GetMotorForce"] = Joint2DMotorPush,
        };

        // The key of a member of a 2D joint (its kind by Unity's name and the member), `enabled` and `isActiveAndEnabled`
        // (Behaviour's) as the joint's own. Null for any other member
        string Joint2DKey(ExpressionSyntax of, ISymbol symbol)
        {
            var owner = symbol?.ContainingType;
            if (owner == null)
                return null;
            if (PurrNamed(owner, Twins2D) is string kind)
                return kind + "." + symbol.Name;
            if (symbol is IPropertySymbol && (symbol.Name == "enabled" || symbol.Name == "isActiveAndEnabled") && owner.Name == "Behaviour" && IsUnity(owner)
                && of != null && IsJoint2D(model.GetTypeInfo(of).Type))
                return "Joint2D.enabled";
            return null;
        }

        // A member of a 2D joint (`hinge.jointAngle`, `joint.connectedBody`) or of a value's (`motor.motorSpeed`), read. One
        // set as a statement of its own is Joint2DAssignment's. Null for any other member
        string Joint2DMember(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            var owner = symbol?.ContainingType;
            if (owner == null)
                return null;
            // A value's part, read or set where it is
            if (IsUnity(owner) && Joint2DValues.ContainsKey(owner.Name))
                return symbol is IPropertySymbol ? Operand(m.Expression) + "." + symbol.Name : null;
            if (!(Joint2DKey(m.Expression, symbol) is string key))
                return null;
            string said = owner.Name + "." + symbol.Name;
            if (Joint2DRefused.TryGetValue(key, out var why))
                return RefuseAt(m, "PCS0533", $"`{said}` {why}");
            if (!Joint2DReads.TryGetValue(key, out var read))
                return symbol is IMethodSymbol ? null : RefuseAt(m, "PCS0533", $"`{said}` has no simulated version.");
            if (IsWritten(m))
                return RefuseAt(m, "PCS0533", $"Set all of `{m}` at once, in its own statement: `{m} = ...;`");
            if (code == null)
                return RefuseAt(m, "PCS0521", "A joint can't be read here. Read it inside a method, not in a property, operator or constant.");
            int open = read.IndexOf('(');
            if (open > 0 && read.StartsWith("Unity", StringComparison.Ordinal))
                Joint2DHelper(read.Substring(0, open));
            return string.Format(CultureInfo.InvariantCulture, read, code.WorldName, Expression(m.Expression));
        }

        // A method of a 2D joint called (`joint.GetReactionForce(dt)`): refused with what to write. Null for any other call
        string Joint2DCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!(call.Expression is MemberAccessExpressionSyntax m) || PurrNamed(method.ContainingType, Twins2D) == null)
                return null;
            string key = PurrNamed(method.ContainingType, Twins2D) + "." + method.Name;
            return RefuseAt(call, "PCS0533", $"`{method.ContainingType.Name}.{method.Name}` " + (Joint2DRefused.TryGetValue(key, out var why) ? why : "has no simulated version."));
        }

        // `joint.member = value;` of a joint that's there: its helper, in a statement of its own, before the package's
        // step. Null for any other assignment
        string Joint2DAssignment(AssignmentExpressionSyntax a)
        {
            if (!(Strip(a.Left) is MemberAccessExpressionSyntax m) || !(model.GetSymbolInfo(m).Symbol is IPropertySymbol property) || !(Joint2DKey(m.Expression, property) is string key))
                return null;
            if (Joint2DRefused.ContainsKey(key) || !Joint2DReads.ContainsKey(key))
                return null; // (refused where the member is lowered)
            if (!Joint2DSetters.TryGetValue(key, out var setter))
                return RefuseAt(m, "PCS0533", $"`{property.ContainingType.Name}.{property.Name}` is read-only.");
            if (!a.IsKind(SyntaxKind.SimpleAssignmentExpression) || !IsStatementOfItsOwn(a))
                return RefuseAt(a, "PCS0533", $"Set all of `{m}` at once, in its own statement: `{m} = ...;`");
            if (code == null)
                return RefuseAt(m, "PCS0521", "A joint can't be changed here. Change it inside a method, not in a property, operator or constant.");
            string value = property.Name == "connectedBody" ? (IsNull(a.Right) ? "default" : IsKeptBody(model.GetTypeInfo(a.Right).Type) ? EntityText(a.Right) : Expression(a.Right)) : Expression(a.Right);
            return Joint2DHelper(setter) + "(" + code.WorldName + ", " + Expression(m.Expression) + ", " + value + ")";
        }

        // ---- What a method's facts take of them ----

        // GetComponent<PurrHingeJoint2D>() asks the World. True for that
        bool Joint2DAsked(Facts f, IMethodSymbol method)
        {
            var api = ApiOf(method);
            if (method.TypeArguments.Length != 1 || !IsJoint2D(method.TypeArguments[0]))
                return false;
            if (api == Api.GetComponent || api == Api.HasComponent || api == Api.TryGetComponent || api == Api.AddComponent)
            {
                Asks(f, Access.Read);
                f.Alters |= api == Api.AddComponent;
                return true;
            }
            return false;
        }

        // A member of a 2D joint read asks the World, and one set changes it: the method then runs before the package's
        // step, where Unity's FixedUpdate runs before its 2D physics'. True for those
        bool Joint2DFacts(Facts f, ExpressionSyntax node, ISymbol symbol)
        {
            var owner = symbol?.ContainingType;
            if (owner == null)
                return false;
            var of = node is MemberAccessExpressionSyntax access ? access.Expression : null;
            bool component = IsUnity(owner) && (owner.Name == "Component" || owner.Name == "Object") && of != null && IsJoint2D(f.Model.GetTypeInfo(of).Type);
            bool member = PurrNamed(owner, Twins2D) != null
                || symbol is IPropertySymbol && (symbol.Name == "enabled" || symbol.Name == "isActiveAndEnabled") && owner.Name == "Behaviour" && IsUnity(owner) && of != null && IsJoint2D(f.Model.GetTypeInfo(of).Type);
            if (!component && !member)
                return false;
            bool set = member && IsWritten(node);
            Asks(f, set ? Access.Write : Access.Read);
            return true;
        }

        // ---- A joint kept in a field ----

        // A field of an identity typed as a 2D joint: its entity, a field of the component, which the code gives it. One
        // Unity saves is refused where it's declared, as a 3D joint's is. Null for any other field
        string Joint2DFieldKind(ISymbol member, ITypeSymbol type, bool report)
        {
            if (!IsJoint2D(type))
                return null;
            if (report && member is IFieldSymbol field && Serialized(field, null))
                Report(member.Locations[0], "PCS0533", $"`{member.Name}` can't be set from the Inspector yet. Make it private or [NonSerialized], and set it as the object spawns: `[On<Events.EarlySpawned>] void OnEarlySpawned() {{ {member.Name} = GetComponent<{type.Name}>(); }}`.");
            return IsLocalMember(member) ? "local" : "state";
        }
    }
}
