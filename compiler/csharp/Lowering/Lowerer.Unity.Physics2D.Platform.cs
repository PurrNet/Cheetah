// Unity's PlatformEffector2D in the simulation's code: `effector.rotationalOffset = 180;`, the drop-through (and
// `= 0` back), and each other member the Inspector shows (PlatformMembers), read and set, of any object's. The platform
// is the Box2D package's OneWay, which the build writes from the Inspector (unity_physics2d.inc, physics2d_one_way), and
// the package asks it again of each touch, so a body standing on the platform falls through from the next step, as
// Unity's does. A class that uses it needs its object's UnityPlatformEffector2D (the members as Unity has them, and its
// object's turn on its body), which the build writes beside the OneWay, each set works the OneWay out of again, and the
// build refuses where the effector isn't one the entity's shapes have; where the game's code turns another object's, every
// platform has it (turnsEveryPlatform2D). The effector is a GetComponent, a local or a field, as a collider is
// (Unity.Physics2D.Colliders).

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
        // What a class's object needs where its code turns its own platform: the component the bake writes beside its
        // OneWay (unity_physics2d.inc, PHYSICS2D_PLATFORM_NEED)
        const string PlatformNeed = "UnityPlatformEffector2D";

        static bool IsPlatformEffector2D(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "PlatformEffector2D" && IsUnity(n);

        // Unity's Effector2D or a kind of it, as what a member is of
        static bool IsEffector2D(ITypeSymbol type)
        {
            for (var t = type as INamedTypeSymbol; t != null; t = t.BaseType)
                if (t.Name == "Effector2D" && IsUnity(t))
                    return true;
            return false;
        }

        // `x.member` of a PlatformEffector2D, any member of its own, of Effector2D's or Behaviour's (`enabled`): its name.
        // Null where `x` is no PlatformEffector2D
        static string PlatformMemberName(MemberAccessExpressionSyntax m, CachedModel model) =>
            model.GetSymbolInfo(m).Symbol is IPropertySymbol p && model.GetTypeInfo(m.Expression).Type is ITypeSymbol of && IsPlatformEffector2D(of) ? p.Name : null;

        // ---- GetComponent<PlatformEffector2D>() ----

        // The object's own: its entity. Another's, and a test of one: the entity where the build gave it an effector, or
        // none. Null for another type
        string PlatformComponent(InvocationExpressionSyntax call, IMethodSymbol method, ExpressionSyntax receiver)
        {
            var api = ApiOf(method);
            if (api != Api.GetComponent && api != Api.HasComponent && api != Api.TryGetComponent || method.TypeArguments.Length != 1 || !IsEffector2D(method.TypeArguments[0]))
                return null;
            var type = method.TypeArguments[0];
            if (!IsPlatformEffector2D(type))
                return RefuseAt(call, "PCS0510", $"`{type.Name}` isn't supported in simulated code yet. Only a PlatformEffector2D can be used there.");
            bool own = receiver == null || SelfEntity(receiver, code);
            if (own && api == Api.GetComponent && !(call.Parent is BinaryExpressionSyntax))
                return OwnEntity(call);
            return PartAsked(call, method, PlatformOn(), own ? OwnEntity(call) : EntityText(receiver));
        }

        // ---- Its members ----

        // What the simulation has of a PlatformEffector2D, all of Unity's own members of it and Effector2D's, with Unity's
        // names and defaults, as UnityPlatformEffector2D has them: a member, its type, and what a set value is kept to
        static readonly (string name, string type, string kept)[] PlatformMembers =
        {
            ("rotationalOffset", "float", "UnityPlatformDegrees(value, -359.9999, 359.9999, had.rotationalOffset)"),
            ("surfaceArc", "float", "UnityPlatformDegrees(value, 0, 360, had.surfaceArc)"),
            ("sideArc", "float", "UnityPlatformDegrees(value, 0, 180, had.sideArc)"),
            ("useOneWay", "bool", null),
            ("useOneWayGrouping", "bool", null),
            ("useSideFriction", "bool", null),
            ("useSideBounce", "bool", null),
            ("useColliderMask", "bool", null),
            ("colliderMask", "int", null),
            ("enabled", "bool", null),
        };

        static bool PlatformHas(string name, out string type, out string kept)
        {
            foreach (var each in PlatformMembers)
            {
                if (each.name != name)
                    continue;
                (type, kept) = (each.type, each.kept);
                return true;
            }
            (type, kept) = (null, null);
            return false;
        }

        // `effector.surfaceArc`, read: as the Inspector set it or code since. A member that is none of the effector's own is
        // refused. Null where `m` is no PlatformEffector2D's
        string PlatformMember(MemberAccessExpressionSyntax m)
        {
            string name = PlatformMemberName(m, model);
            if (name == null)
                return null;
            if (!PlatformHas(name, out _, out _))
                return RefuseAt(m, "PCS0533", PlatformOtherWords(m, name));
            // (one set as a statement of its own is PlatformSet's)
            if (IsWritten(m))
                return RefuseAt(m, "PCS0533", $"Set `{m}` in its own statement: `{m} = ...;`");
            return PlatformOfHelper() + "(" + TheWorld(m) + ", " + Expression(m.Expression) + ")." + name;
        }

        static string PlatformOtherWords(MemberAccessExpressionSyntax m, string name) =>
            $"`{m}` can't be used in simulated code. Of a PlatformEffector2D the simulation has `" + string.Join("`, `", PlatformMembers.Select(x => x.name)) + "`.";

        // `effector.rotationalOffset = degrees;`, or `+=`, `-=`, `*=`, `/=` of a number and `|=`, `&=`, `^=` of the mask (the
        // member read, then set), a statement of its own: the platform is so from the next step. Null for any other assignment
        string PlatformSet(AssignmentExpressionSyntax a)
        {
            if (!(Strip(a.Left) is MemberAccessExpressionSyntax m) || PlatformMemberName(m, model) is not string name)
                return null;
            if (!PlatformHas(name, out string type, out string kept))
                return RefuseAt(a, "PCS0533", PlatformOtherWords(m, name));
            string by = (a.Kind(), type) switch
            {
                (SyntaxKind.SimpleAssignmentExpression, _) => "",
                (SyntaxKind.AddAssignmentExpression, "float") => "+",
                (SyntaxKind.SubtractAssignmentExpression, "float") => "-",
                (SyntaxKind.MultiplyAssignmentExpression, "float") => "*",
                (SyntaxKind.DivideAssignmentExpression, "float") => "/",
                (SyntaxKind.OrAssignmentExpression, "int") => "|",
                (SyntaxKind.AndAssignmentExpression, "int") => "&",
                (SyntaxKind.ExclusiveOrAssignmentExpression, "int") => "^",
                _ => null,
            };
            if (by == null || !IsStatementOfItsOwn(a))
                return RefuseAt(a, "PCS0533", $"Set `{m}` in its own statement: `{m} = ...;`");
            string platform = Expression(m.Expression), world = TheWorld(a);
            string value = by == "" ? Expression(a.Right) : PlatformOfHelper() + "(" + world + ", " + platform + ")." + name + " " + by + " (" + Expression(a.Right) + ")";
            return PlatformSetHelper(name, type, kept) + "(" + world + ", " + platform + ", " + value + ")";
        }

        // ---- What a method's facts take of it ----

        // GetComponent<PlatformEffector2D>() asks the World. True where the call is one of an effector
        bool PlatformAsked(Facts f, InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var api = ApiOf(method);
            if (api != Api.GetComponent && api != Api.HasComponent && api != Api.TryGetComponent || method.TypeArguments.Length != 1 || !IsEffector2D(method.TypeArguments[0]))
                return false;
            Asks(f, Access.Read);
            // (whether another object has one is the build's to say, and so which one this names)
            if (api != Api.GetComponent || !SelfEntity(ReceiverOf(call), f))
                everyBody.Add("turnsEveryPlatform2D");
            return true;
        }

        // A member read asks the World, set changes it: the method then runs before Box2D's step, and either
        // way its class needs its object's UnityPlatformEffector2D (Collider2DNeeds), or every platform has one. Use Collider
        // Mask set may give the platform its layer's row of the matrix back, which UnityEngine.LayerColliders does. True for
        // any member of a PlatformEffector2D
        bool PlatformFacts(Facts f, ExpressionSyntax node)
        {
            if (!(node is MemberAccessExpressionSyntax m) || PlatformMemberName(m, f.Model) is not string name)
                return false;
            bool set = IsWritten(m);
            Asks(f, set ? Access.Write : Access.Read);
            if (PlatformHas(name, out _, out _))
                f.Platforms2D |= PartNeeds(f, m.Expression, "turnsEveryPlatform2D");
            if (set && name == "useColliderMask")
                objectLayers = layersSet = true;
            return true;
        }

        // ---- Helpers, written once into the output ----

        string PlatformType() => Use(PlatformNeed,
            "// Unity's PlatformEffector2D of an object some code changes or reads: its members as Unity has them, `turn` its\n" +
            "// object's turn on its body in radians, by which the platform's up is turned too, and `group` its number among its\n" +
            "// body's effectors, by which its colliders let a body through as one (Box2D.OneWay.group). The build writes it from the\n" +
            "// Inspector beside the entity's Box2D.OneWay.\n" +
            "component UnityPlatformEffector2D\n" +
            "{\n" +
            "    float rotationalOffset;\n" +
            "    float surfaceArc = 180;\n" +
            "    float sideArc = 1;\n" +
            "    float turn;\n" +
            "    int colliderMask = -1;\n" +
            "    int group = 1;\n" +
            "    bool useOneWay = true;\n" +
            "    bool useOneWayGrouping;\n" +
            "    bool useSideFriction;\n" +
            "    bool useSideBounce;\n" +
            "    bool useColliderMask = true;\n" +
            "    bool enabled = true;\n" +
            "}\n");

        // Another's, or a test of one: the entity the build gave the effector
        string PlatformOn()
        {
            PlatformType();
            return Use("UnityPlatformOn", said: "GetComponent<PlatformEffector2D>()", code:
                "// Unity's GetComponent<PlatformEffector2D>() of an object: its entity, where it has one, or none\n" +
                "Entity UnityPlatformOn(World world, Entity entity)\n" +
                "{\n" +
                "    return world.Has<UnityPlatformEffector2D>(entity) ? entity : default;\n" +
                "}\n");
        }

        string PlatformOfHelper()
        {
            PlatformType();
            return Use("UnityPlatformOf", said: "PlatformEffector2D", code:
                "// Unity's PlatformEffector2D of an object, its members as the Inspector set them or code since; none's are a new one's\n" +
                "UnityPlatformEffector2D UnityPlatformOf(World world, Entity platform)\n" +
                "{\n" +
                "    Expected(platform);\n" +
                "    return world.TryGet<UnityPlatformEffector2D>(platform, out var effector) ? effector : UnityPlatformEffector2D { };\n" +
                "}\n");
        }

        // UnityPlatform<Member>: the member set, where it changes, and the platform's colliders made so
        string PlatformSetHelper(string name, string type, string kept)
        {
            PlatformType();
            if (kept != null)
                Use("UnityPlatformDegrees",
                    "// A PlatformEffector2D's angle as Unity takes one: held between its least and its most; a NaN or an infinity\n" +
                    "// changes nothing\n" +
                    "float UnityPlatformDegrees(float value, float least, float most, float had)\n" +
                    "{\n" +
                    "    return Math.Abs(value) <= 3.4028235E+38 ? Math.Min(Math.Max(value, least), most) : had;\n" +
                    "}\n");
            bool mask = name == "colliderMask" || name == "useColliderMask";
            string shapes = mask ? PlatformMaskHelper(name == "useColliderMask") : PlatformShapesHelper();
            string helper = "UnityPlatform" + char.ToUpperInvariant(name[0]) + name.Substring(1);
            return Use(helper, said: "PlatformEffector2D." + name, code:
                "// Unity's PlatformEffector2D." + name + " set: the platform is so from the next step, which asks it again of each touch\n" +
                "void " + helper + "(mut World world, Entity platform, " + type + " value)\n" +
                "{\n" +
                "    Expected(platform);\n" +
                "    if (!world.TryGet<UnityPlatformEffector2D>(platform, out var had))\n" +
                "    {\n" +
                "        return;\n" +
                "    }\n" +
                (kept == null ? "" : "    float kept = " + kept + ";\n") +
                "    if (had." + name + " == " + (kept == null ? "value" : "kept") + ")\n" +
                "    {\n" +
                "        return;\n" +
                "    }\n" +
                "    world.Edit<UnityPlatformEffector2D>(platform, changed)\n" +
                "    {\n" +
                "        changed." + name + " = " + (kept == null ? "value" : "kept") + ";\n" +
                "    }\n" +
                "    " + shapes + "(world, platform);\n" +
                "}\n");
        }

        // What `each` does to every one-way collider of a platform: the object's own, then each the build made a part of its own
        static string EachOneWay(string each) =>
            "    if (world.Has<Box2D.OneWay>(platform))\n" +
            "    {\n" +
            "        " + each + "(world, platform, UnityPlatformOf(world, platform));\n" +
            "    }\n" +
            "    Entity none = default;\n" +
            "    for (mut var at = world.FirstChild(platform); at != none; at = world.NextSibling(at))\n" +
            "    {\n" +
            "        if (world.Has<UnityColliderPart>(at) && world.Has<Box2D.OneWay>(at))\n" +
            "        {\n" +
            "            " + each + "(world, at, UnityPlatformOf(world, platform));\n" +
            "        }\n" +
            "    }\n";

        string PlatformShapesHelper()
        {
            PlatformOfHelper();
            UnityColliderPart();
            Use("UnityPlatformShape",
                "// A one-way collider as its PlatformEffector2D says, as the build bakes one (Box2D.OneWay, in radians): solid from\n" +
                "// everywhere where Use One Way is off or the effector is, its sides' friction and bounce kept where that is\n" +
                "void UnityPlatformShape(mut World world, Entity collider, UnityPlatformEffector2D effector)\n" +
                "{\n" +
                "    bool oneWay = effector.enabled && effector.useOneWay;\n" +
                "    world.Edit<Box2D.OneWay>(collider, shape)\n" +
                "    {\n" +
                "        shape.angle = Math.Radians(effector.rotationalOffset) + effector.turn;\n" +
                "        shape.arc = Math.Radians(oneWay ? effector.surfaceArc : 360);\n" +
                "        shape.sideArc = Math.Radians(effector.sideArc);\n" +
                "        shape.sideFriction = !effector.enabled || effector.useSideFriction;\n" +
                "        shape.sideBounce = !effector.enabled || effector.useSideBounce;\n" +
                "        shape.group = oneWay && effector.useOneWayGrouping ? effector.group : 0;\n" +
                "    }\n" +
                "}\n");
            return Use("UnityPlatformShapes",
                "// Each one-way collider of a platform's as its PlatformEffector2D says. The Box2D package writes the OneWay to the\n" +
                "// shapes before the step and asks it again of each touch, so a body standing on a platform turned a half turn falls\n" +
                "// through, as Unity's does, and is held again from where the platform is turned back.\n" +
                "void UnityPlatformShapes(mut World world, Entity platform)\n" +
                "{\n" + EachOneWay("UnityPlatformShape") + "}\n");
        }

        // `rows`: the code may turn Use Collider Mask off, which gives the collider its layer's row of the matrix
        // (UnityEngine.LayerColliders, which the build writes where the facts say a layer is set)
        string PlatformMaskHelper(bool rows)
        {
            PlatformOfHelper();
            UnityColliderPart();
            string use = "        world.Edit<Box2D.CollisionFilter>(collider, filter)\n" +
                "        {\n" +
                "            filter.category |= 0x100000000L;\n" +
                "            filter.mask = (long(effector.colliderMask) & 0xFFFFFFFFL) | 0x100000000L;\n" +
                "            filter.layered = false;\n" +
                "        }\n";
            string each = rows ? "UnityPlatformMaskUsed" : "UnityPlatformMask";
            if (rows)
                UnityLayer();
            Use(each,
                "// A one-way collider's filter as its PlatformEffector2D's Collider Mask says: it meets the mask's layers, whatever the\n" +
                "// Layer Collision Matrix says of them, by a category every 2D collider's mask has (bit 32, past Unity's layers)" +
                (rows ? ". With\n// Use Collider Mask off it meets what its layer does\n" : "\n") +
                "void " + each + "(mut World world, Entity collider, UnityPlatformEffector2D effector)\n" +
                "{\n" +
                "    if (!world.Has<Box2D.CollisionFilter>(collider))\n" +
                "    {\n" +
                "        return;\n" +
                "    }\n" +
                "    if (effector.useColliderMask)\n" +
                "    {\n" + use +
                "    }\n" +
                (rows ? "    else\n" +
                "    {\n" +
                "        world.Edit<Box2D.CollisionFilter>(collider, filter)\n" +
                "        {\n" +
                "            filter.category &= 0xFFFFFFFFL;\n" +
                "        }\n" +
                "        UnityEngine.LayerColliders(world, collider, UnityLayer(world, " + UnityPartObject() + "(world, collider)));\n" +
                "    }\n" : "") +
                "}\n");
            return Use(each + "s",
                "// ...of each one-way collider of a platform's\n" +
                "void " + each + "s(mut World world, Entity platform)\n" +
                "{\n" + EachOneWay(each) + "}\n");
        }
    }
}
