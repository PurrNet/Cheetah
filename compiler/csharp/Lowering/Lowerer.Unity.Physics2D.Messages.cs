// Unity's 2D collision and trigger messages in simulated code, once marked: `[On<Events.Touched2D>] void
// OnCollisionEnter2D(Collision2D collision)` and `OnCollisionExit2D` hear the Box2D package's Touched and Parted where neither shape is a sensor, and
// `[On<Events.Touched2D>] void OnTriggerEnter2D(Collider2D other)` and `OnTriggerExit2D` where one is (Touched.sensor). The handler is
// 3D's (Unity.Physics.Messages: TouchHanded, TouchTrigger, AsksContacts take the 2D names); what is 2D's own is here:
// the events they hear, a Collision2D as a value of the touch's (UnityCollision2D: the other's body, its collider and
// this one's, its velocity against this body's as the tick began, and the points where the two touch, asked of the
// package's world only in a handler that reads them), a ContactPoint2D, and what of theirs is refused with why.
//
// Unity's 2D names run the other way from 3D's: a Collision2D's `collider` is the other's (the "incoming" one), and its
// `otherCollider` this object's own; so are a ContactPoint2D's.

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
        // The event a 2D touch message hears, by its name (Unity.Physics.Messages, TouchEvent). Null for any other
        static string TouchEvent2D(string name) => name switch
        {
            "OnCollisionEnter2D" => "Box2D.Touched",
            "OnTriggerEnter2D" => "Box2D.Touched",
            "OnCollisionExit2D" => "Box2D.Parted",
            "OnTriggerExit2D" => "Box2D.Parted",
            "OnCollisionStay2D" => StayedEvent2D,
            "OnTriggerStay2D" => StayedEvent2D,
            _ => null,
        };

        // "2D" for a 2D touch message, as its types are named; nothing for 3D's
        static string Touch2D(string name) => TouchEvent2D(name) != null ? "2D" : "";

        static bool IsCollision2D(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "Collision2D" && IsUnity(n);

        static bool IsContactPoint2D(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "ContactPoint2D" && IsUnity(n);

        // The line a marked OnCollisionEnter2D or OnCollisionExit2D starts with that makes what it is handed (Unity.Physics
        // .Messages, TouchHanded): a value of the touch's, with its points where the handler reads them
        string Collision2DMade(IMethodSymbol method, MethodDeclarationSyntax syntax, string touch)
        {
            string contacts = AsksContacts(method, syntax, model)
                ? ", contacts = " + UnityContacts2D() + "(" + code.Physics2DName + ", " + code.WorldName + ", " + code.Own + ", " + touch + ".part, " + touch + ".other, " + touch + ".otherPart)"
                : "";
            return UnityCollision2DType() + " " + TouchParameter(method).Name + " = " + UnityCollision2DType() + " { self = " + code.Own + ", part = " + touch + ".part, other = "
                + touch + ".other, otherPart = " + touch + ".otherPart" + contacts + " };";
        }

        // A member of a Collision2D's or a ContactPoint2D's, as a method's facts are learned (Unity.Physics.Queries,
        // PhysicsFacts): `relativeVelocity` reads the World and the package's Physics. True for any of theirs: nothing
        // else of it is a fact
        bool TouchFacts2D(Facts f, ISymbol symbol)
        {
            var owner = symbol.ContainingType;
            if (!IsCollision2D(owner) && !IsContactPoint2D(owner))
                return false;
            if (symbol.Name == "relativeVelocity" && IsCollision2D(owner) && !(Has(f.Method, "On") && Has(f.Method, "Local")))
            {
                Raise(ref f.World, Access.Read);
                Raise(ref f.Physics2D, Access.Read);
            }
            return true;
        }

        // The type a Collision2D or a ContactPoint2D is in Purr (Unity.Physics2D.Queries, Physics2DTypeName). Null for any other
        string TouchType2D(ITypeSymbol type) =>
            IsCollision2D(type) ? UnityCollision2DType() : IsContactPoint2D(type) ? UnityContactPoint2DType() : null;

        // The other's body, as `collision.gameObject.GetComponent<Health>()` and `collision.transform.position` reach it
        // (Unity.Physics2D.Queries, Physics2DEntityText). Null for anything else
        string Collision2DEntityText(ExpressionSyntax e) =>
            IsCollision2D(model.GetTypeInfo(e).Type) && !(model.GetSymbolInfo(e).Symbol is ITypeSymbol) ? Operand(e) + ".other" : null;

        // `new Collision2D()`, refused: a collision message is handed the one its physics found; `new ContactPoint2D()`,
        // Unity's default one. Null for any other type
        string TouchCreation2D(BaseObjectCreationExpressionSyntax creation, INamedTypeSymbol type)
        {
            if (IsCollision2D(type))
                return RefuseAt(creation, "PCS0533", "`new Collision2D()` " + TouchRefused2D["Collision2D..ctor"]);
            if (IsContactPoint2D(type))
                return creation.Initializer != null
                    ? RefuseAt(creation.Initializer, "PCS0141", "A ContactPoint2D's fields are read-only. Store your own values instead.")
                    : UnityContactPoint2DType() + " { }";
            return null;
        }

        // What a member of a Collision2D or a ContactPoint2D is, read. Null for any other
        string TouchMember2D(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            var owner = symbol.ContainingType;
            if (!IsCollision2D(owner) && !IsContactPoint2D(owner))
                return null;
            string key = owner.Name + "." + symbol.Name;
            if (TouchRefused2D.TryGetValue(key, out var why))
                return RefuseAt(m, "PCS0533", $"`{key}` {why}");
            if (IsWritten(m))
                return RefuseAt(m, "PCS0533", $"`{key}` is read-only. Copy it to a local first.");
            if (localCode && TouchLocal(key) is string later)
                return RefuseAt(m, "PCS0533", later);
            string on = Operand(m.Expression);
            switch (key)
            {
                case "Collision2D.gameObject":
                case "Collision2D.transform":
                    return on + ".other";
                case "Collision2D.collider":
                    return on + ".otherPart";
                case "Collision2D.otherCollider":
                    return on + ".part";
                case "Collision2D.relativeVelocity":
                    if (code == null)
                        return RefuseAt(m, "PCS0521", $"`{key}` can't be read here. Read it inside a method, not in a property, operator or constant.");
                    return UnityRelativeVelocity2D() + "(" + code.Physics2DName + ", " + code.WorldName + ", " + on + ")";
                case "Collision2D.contactCount":
                    return on + ".contacts.count";
                case "Collision2D.contacts":
                    return on + ".contacts";
                case "Collision2D.enabled":
                    return UnityTouchOn2D(true) + "(" + on + ")";
                case "ContactPoint2D.enabled":
                    return UnityTouchOn2D(false) + "(" + on + ")";
                case "ContactPoint2D.point":
                case "ContactPoint2D.normal":
                case "ContactPoint2D.separation":
                case "ContactPoint2D.normalImpulse":
                case "ContactPoint2D.collider":
                case "ContactPoint2D.otherCollider":
                    return on + "." + symbol.Name;
            }
            return RefuseAt(m, "PCS0533", $"`{key}` has no simulated version.");
        }

        // A Collision2D's method. Null for any other
        string TouchCall2D(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var owner = method.ContainingType;
            if (!IsCollision2D(owner) && !IsContactPoint2D(owner))
                return null;
            string key = owner.Name + "." + method.Name;
            if (TouchRefused2D.TryGetValue(key, out var why))
                return RefuseAt(call, "PCS0533", $"`{key}` {why}");
            if (localCode && TouchLocal(key) is string later)
                return RefuseAt(call, "PCS0533", later);
            if (key == "Collision2D.GetContact" && call.ArgumentList.Arguments.Count == 1 && ReceiverOf(call) is ExpressionSyntax of)
                return Operand(of) + ".contacts[" + Expression(call.ArgumentList.Arguments[0].Expression) + "]";
            return RefuseAt(call, "PCS0533", $"`{key}` has no simulated version.");
        }

        const string ThisBody2D = "isn't supported in simulated code. Use `GetComponent<PurrRigidbody2D>()`.";

        // Each member of a Collision2D's and a ContactPoint2D's that the simulation has nothing for, with why
        static readonly Dictionary<string, string> TouchRefused2D = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["Collision2D.otherRigidbody"] = ThisBody2D,
            ["Collision2D.GetContacts"] = "isn't supported in simulated code. Use `collision.contacts`, or `collision.GetContact(i)` up to `collision.contactCount`.",
            ["Collision2D..ctor"] = "can't be created in simulated code. Use the one the collision message receives.",
            ["ContactPoint2D.otherRigidbody"] = ThisBody2D,
            ["ContactPoint2D.tangentImpulse"] = "isn't supported in simulated code. Only `normalImpulse` is available.",
            ["ContactPoint2D.relativeVelocity"] = "isn't supported in simulated code. Use `collision.relativeVelocity`.",
            ["ContactPoint2D.friction"] = "isn't supported in simulated code. Use each collider's own friction.",
            ["ContactPoint2D.bounciness"] = "isn't supported in simulated code. Use each collider's own bounciness.",
        };

        // ---- Helpers, written once into the output ----

        string UnityContactPoint2DType() => Use("UnityContactPoint2D",
            "// Unity's ContactPoint2D: where two colliders touch, the way this one is pushed there (from the other towards\n" +
            "// it), how far apart their surfaces are (negative where they overlap), how hard the step pushed the two apart\n" +
            "// there, and the colliders as Unity 2D names them: `collider` the other's, `otherCollider` this one's (each an\n" +
            "// entity: the body's own, or a part's).\n" +
            "struct UnityContactPoint2D\n" +
            "{\n" +
            "    float2 point;\n" +
            "    float2 normal;\n" +
            "    float separation;\n" +
            "    float normalImpulse;\n" +
            "    Entity collider;\n" +
            "    Entity otherCollider;\n" +
            "}\n");

        string UnityCollision2DType()
        {
            UnityContactPoint2DType();
            Said("UnityCollision2D.other", "Collision2D.gameObject");
            Said("UnityCollision2D.part", "Collision2D.otherCollider");
            Said("UnityCollision2D.otherPart", "Collision2D.collider");
            return Use("UnityCollision2D",
                "// Unity's Collision2D: what a 2D collision message is handed of a touch. `self` is the entity it is sent to\n" +
                "// and `part` its collider's (Unity's `otherCollider`), `other` the other body's entity (Unity's `gameObject`\n" +
                "// and `transform`) and `otherPart` its collider's (Unity's `collider`), each a part's or the body's own;\n" +
                "// `contacts` where the two touch, as the step left them, asked only of a handler that reads them.\n" +
                "struct UnityCollision2D\n" +
                "{\n" +
                "    Entity self;\n" +
                "    Entity part;\n" +
                "    Entity other;\n" +
                "    Entity otherPart;\n" +
                "    List<UnityContactPoint2D> contacts;\n" +
                "}\n");
        }

        string UnityContacts2D()
        {
            UnityContactPoint2DType();
            return Use("UnityContacts2D",
                "// Unity's Collision2D.contacts: where an entity's collider and another's touch, as the step left them, each as\n" +
                "// Unity's ContactPoint2D has it. The package gives the points of each pair of shapes its body touches with,\n" +
                "// and these are the pair's the touch was of.\n" +
                "List<UnityContactPoint2D> UnityContacts2D(Box2D.Physics physics, World world, Entity self, Entity part, Entity other, Entity otherPart)\n" +
                "{\n" +
                "    mut List<UnityContactPoint2D> contacts = [];\n" +
                "    if (!world.TryGet<Box2D.Body>(self, out mut var body))\n" +
                "    {\n" +
                "        // A part's, whose object's script hears its body's touches (the package's PartHears): its body's points\n" +
                "        if (!world.TryGet<Box2D.Part>(self, out var held) || !world.TryGet<Box2D.Body>(held.of, out body))\n" +
                "        {\n" +
                "            return contacts;\n" +
                "        }\n" +
                "    }\n" +
                "    if (!physics.Touching(body, out var points))\n" +
                "    {\n" +
                "        return contacts;\n" +
                "    }\n" +
                "    foreach (var point in points)\n" +
                "    {\n" +
                "        if (point.other == other && point.part == part && point.otherPart == otherPart)\n" +
                "        {\n" +
                "            contacts.Add(UnityContactPoint2D { point = point.point, normal = point.normal, separation = point.separation, normalImpulse = point.impulse, collider = otherPart, otherCollider = part });\n" +
                "        }\n" +
                "    }\n" +
                "    return contacts;\n" +
                "}\n");
        }

        string UnityRelativeVelocity2D()
        {
            UnityCollision2DType();
            return Use("UnityRelativeVelocity2D",
                "// Unity's Collision2D.relativeVelocity: how fast the other body came at this one, where their colliders first\n" +
                "// touch (the package's TouchVelocity).\n" +
                "float2 UnityRelativeVelocity2D(Box2D.Physics physics, World world, UnityCollision2D collision)\n" +
                "{\n" +
                "    return physics.TouchVelocity(world, collision.self, collision.part, collision.other, collision.otherPart);\n" +
                "}\n");
        }

        // Unity's Collision2D.enabled and ContactPoint2D.enabled: whether the touch pushes the two apart, which an effector
        // turns off in Unity, and every one of the simulation's does: it has no effectors yet
        string UnityTouchOn2D(bool collision)
        {
            if (collision)
            {
                UnityCollision2DType();
                return Use("UnityCollisionOn2D",
                    "// Unity's Collision2D.enabled: whether the touch pushes the two apart, which every one does here (the\n" +
                    "// simulation has no effectors that turn one off).\n" +
                    "bool UnityCollisionOn2D(UnityCollision2D collision)\n" +
                    "{\n" +
                    "    return true;\n" +
                    "}\n");
            }
            UnityContactPoint2DType();
            return Use("UnityContactOn2D",
                "// Unity's ContactPoint2D.enabled: whether the touch pushes the two apart there, which every one does here.\n" +
                "bool UnityContactOn2D(UnityContactPoint2D contact)\n" +
                "{\n" +
                "    return true;\n" +
                "}\n");
        }

        // Every public member of Collision2D and ContactPoint2D is mapped or refused with its reason (the coverage test,
        // Physics2DCoverage.cs): what the table here names that the types don't have is listed
        public static IReadOnlyList<string> Touch2DCoverage(Compilation compilation)
        {
            var problems = new List<string>();
            var named = new HashSet<string>(StringComparer.Ordinal);
            foreach (var typeName in new[] { "Collision2D", "ContactPoint2D" })
            {
                var type = compilation.GetTypeByMetadataName("UnityEngine." + typeName);
                if (type == null)
                {
                    problems.Add($"UnityEngine.{typeName} isn't referenced");
                    continue;
                }
                foreach (var member in type.GetMembers().Where(m => m.DeclaredAccessibility == Accessibility.Public && !m.IsImplicitlyDeclared))
                    named.Add(typeName + "." + member.Name);
            }
            foreach (var key in TouchRefused2D.Keys.Where(k => !named.Contains(k)).OrderBy(k => k, StringComparer.Ordinal))
                problems.Add($"{key} is in the lowering's table, and Unity's has none");
            return problems;
        }
    }
}
