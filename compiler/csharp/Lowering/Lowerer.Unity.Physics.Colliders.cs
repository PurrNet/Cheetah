// Which entity a collider is, in simulated code. An
// object's first collider is on its own entity; where code tells an object's colliders apart (one is turned off, made a
// trigger, moved, or asked whether it is a trigger), the build makes each other one an entity of its own under it
// (unity_physics.inc, unity_physics2d.inc, "apart"), marked `UnityColliderPart` with which of the object's colliders it
// is of. A 2D collider of several shapes (a polygon's convex pieces, an edge's segments, a tilemap's tiles) is the entity
// of its first; the others are parts of the same number, and what changes the collider changes them all.
//
// - The code's own object's collider: its class says so (the facts' `switchesColliders`, a `requires` in 2D), and the
//   build does it to that class's objects alone.
// - Another object's, which the build can't name: the facts say it of the game (`everyBody`), and every object with
//   more than one collider is baked so, in such a game alone.
//
// `GetComponent<Collider>()` and its kinds, of any object, are the entity of that collider here, or none.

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
        // The Box3D package's shapes the build makes of each of Unity's kinds of collider (unity_physics.inc)
        static readonly Dictionary<string, string[]> ColliderShapes = new Dictionary<string, string[]>(StringComparer.Ordinal)
        {
            ["Collider"] = new[] { "Box", "Sphere", "Capsule", "HullCollider", "MeshCollider", "HeightFieldCollider" },
            ["BoxCollider"] = new[] { "Box" }, ["SphereCollider"] = new[] { "Sphere" }, ["CapsuleCollider"] = new[] { "Capsule" },
            ["MeshCollider"] = new[] { "HullCollider", "MeshCollider" }, ["TerrainCollider"] = new[] { "HeightFieldCollider" },
        };

        // Unity's Collider or a kind of it an object's own shape is (a CharacterController and a wheel are none)
        static bool IsShapeCollider(ITypeSymbol type) => type is INamedTypeSymbol n && IsUnity(n) && ColliderShapes.ContainsKey(n.Name);

        static bool IsColliderItself(ITypeSymbol type) => IsShapeCollider(type) && type.Name == "Collider";

        // What code may keep and hand on as the entity of an object's part: a collider, or a PlatformEffector2D
        static bool IsColliderPart(ITypeSymbol type) => IsAnyCollider(type) || IsPlatformEffector2D(type);

        // Whether `e` is a collider (or an effector) of the code's own object: its own GetComponent, a field of its class
        // that is only ever that, or a local that is
        bool IsOwnPart(ExpressionSyntax e, CachedModel m)
        {
            e = Strip(e);
            var type = m.GetTypeInfo(e).Type;
            if (type == null || IsOwnGetComponent(e, type, m))
                return type != null;
            switch (m.GetSymbolInfo(e).Symbol)
            {
                case IFieldSymbol field:
                    return (e is IdentifierNameSyntax || e is MemberAccessExpressionSyntax own && IsThisOrBase(own.Expression)) && IsOwnCollider(field);
                case ILocalSymbol local:
                    return OwnColliderLocal(local, type, m);
            }
            return false;
        }

        // Says, of the game or of the class, what a use of `collider` at `f` needs of the build. True where it is the
        // object's own, which its class then says
        bool PartNeeds(Facts f, ExpressionSyntax collider, string every)
        {
            var identity = f.Identity ?? f.Method?.ContainingType;
            if (identity != null && IsIdentity(identity) && IsOwnPart(collider, f.Model))
                return true;
            everyBody.Add(every);
            return false;
        }

        // The facts file's `"namesColliderParts": true` where the text has the mark: the build then writes it
        // ...and `"namesCollider2DKinds": true`, where it has that of Unity's kinds of Collider2D
        string ColliderPartFacts() => (helpers.ContainsKey("UnityColliderPart") ? ",\n  \"namesColliderParts\": true" : "")
            + (helpers.ContainsKey("UnityCollider2DKind") ? ",\n  \"namesCollider2DKinds\": true" : "")
            // ...and `"givesMaterials2D": true`, where it gives a Collider2D a material: the build then has each it can be a
            // Mixing of its own to change (Unity.Physics2D.Materials)
            + (helpers.ContainsKey("UnityCollider2DSetMaterial") ? ",\n  \"givesMaterials2D\": true" : "");

        string UnityColliderPart() => Use("UnityColliderPart",
            "// A shape of one of Unity's colliders that isn't the first of its object: an entity under the object's, which the\n" +
            "// build makes and marks with which of the object's colliders it is of, in the Inspector's order from 0. One of 0 is a\n" +
            "// further shape of the first.\n" +
            "component UnityColliderPart\n" +
            "{\n" +
            "    int collider;\n" +
            "    int piece; // Which of its collider's shapes, from 0\n" +
            "}\n");

        // The object a collider's entity is of, by its mark
        string UnityPartObject()
        {
            UnityColliderPart();
            return Use("UnityPartObject",
                "// The object a collider is on: its own entity, or the one above it for one the build made a part of its own\n" +
                "Entity UnityPartObject(World world, Entity collider)\n" +
                "{\n" +
                "    return world.Has<UnityColliderPart>(collider) ? world.Parent(collider) : collider;\n" +
                "}\n");
        }

        // `body` of a change of one shape's entity, `shape`, as a change of a whole collider's: each of its shapes'
        string EachColliderShape(string name, string said, string doc, string parameters, string arguments, string body)
        {
            UnityPartObject();
            Use(name + "Shape", "// ...of one of its shapes\nvoid " + name + "Shape(mut World world, Entity collider, " + parameters + ")\n{\n" + body + "}\n");
            return Use(name, said: said, code: doc +
                "void " + name + "(mut World world, Entity collider, " + parameters + ")\n" +
                "{\n" +
                "    Expected(collider);\n" +
                "    int of = world.TryGet<UnityColliderPart>(collider, out var part) ? part.collider : 0;\n" +
                "    " + name + "Shape(world, collider, " + arguments + ");\n" +
                "    Entity none = default;\n" +
                "    for (mut var at = world.FirstChild(UnityPartObject(world, collider)); at != none; at = world.NextSibling(at))\n" +
                "    {\n" +
                "        if (at != collider && world.TryGet<UnityColliderPart>(at, out var other) && other.collider == of) " + name + "Shape(world, at, " + arguments + ");\n" +
                "    }\n" +
                "}\n");
        }

        // ---- GetComponent<Collider>() ----

        // GetComponent, HasComponent and TryGetComponent of a 3D collider, the object's own or another's: the entity of
        // the first of its kind there, or none. Null for another type
        string ColliderComponent(InvocationExpressionSyntax call, IMethodSymbol method, ExpressionSyntax receiver)
        {
            if (method.TypeArguments.Length != 1 || !IsShapeCollider(method.TypeArguments[0]))
                return null;
            string entity = receiver == null || SelfEntity(receiver, code) ? OwnEntity(call) : EntityText(receiver);
            return PartAsked(call, method, UnityColliderOf(method.TypeArguments[0].Name), entity);
        }

        // ...by `find`, the helper that finds it on an entity
        string PartAsked(InvocationExpressionSyntax call, IMethodSymbol method, string find, string entity)
        {
            string found = find + "(" + TheWorld(call) + ", " + entity + ")";
            var api = ApiOf(method);
            if (api == Api.GetComponent)
                return found;
            if (api == Api.HasComponent || GivesNothing(call.ArgumentList.Arguments.Last()))
                return "(" + found + " != default)";
            string name = find + "Tried";
            Use(name,
                "// ...and whether there is one, for TryGetComponent\n" +
                "bool " + name + "(World world, Entity entity, out Entity found)\n" +
                "{\n" +
                "    found = " + find + "(world, entity);\n" +
                "    return found != default;\n" +
                "}\n");
            return name + "(" + TheWorld(call) + ", " + entity + ", " + Argument(call.ArgumentList.Arguments.Last()) + ")";
        }

        // What a search under an object or above it (Identity.Children) finds beside the identities and the bodies
        static bool IsPartAsked(ITypeSymbol type) => IsShapeCollider(type) || IsCollider2D(type) || IsPlatformEffector2D(type);

        // Whether the entity `at` is such a collider: the first of its shapes, on an object's own entity or a part's
        string PartAt(ITypeSymbol type, string at = "at")
        {
            if (IsPlatformEffector2D(type))
            {
                PlatformType();
                return "world.Has<" + PlatformNeed + ">(" + at + ")";
            }
            UnityColliderPart();
            if (IsShapeCollider(type))
                return "(" + string.Join(" || ", ColliderShapes[type.Name].Select(shape => "world.Has<Box3D." + shape + ">(" + at + ")")) + ")";
            return Collider2DOf(type) + "(world, " + at + ") == " + at + (IsCollider2DItself(type) ? " && !(world.TryGet<UnityColliderPart>(" + at + ", out var mark) && mark.piece != 0)" : "");
        }

        // ...of a walk up, which passes each object and none of its parts: its parts looked at beside it
        string PartsAt(ITypeSymbol type, bool every, string skip) =>
            "        for (mut var part = world.FirstChild(at); part != none; part = world.NextSibling(part))\n        {\n" +
            $"            if ({(skip != null ? "!" + skip + " && " : "")}world.Has<UnityColliderPart>(part) && {PartAt(type, "part")})\n" +
            (every ? "                found.Add(part);\n" : "                return part;\n") + "        }\n";

        // The helper that finds the first collider of a kind on an object
        string UnityColliderOf(string kind)
        {
            UnityColliderPart();
            string has(string entity) => string.Join(" || ", ColliderShapes[kind].Select(shape => "world.Has<Box3D." + shape + ">(" + entity + ")"));
            return Use("Unity" + kind + "Of", said: "GetComponent<" + kind + ">()", code:
                "// Unity's GetComponent<" + kind + ">() of an object: its entity where the shape is there, the first part of it that is\n" +
                "// such a collider, or none\n" +
                "Entity Unity" + kind + "Of(World world, Entity entity)\n" +
                "{\n" +
                "    if (" + has("entity") + ") return entity;\n" +
                "    Entity none = default;\n" +
                "    for (mut var at = world.FirstChild(entity); at != none; at = world.NextSibling(at))\n" +
                "    {\n" +
                "        if (world.Has<UnityColliderPart>(at) && (" + has("at") + ")) return at;\n" +
                "    }\n" +
                "    return none;\n" +
                "}\n");
        }

        // The entity of the collider `e` reaches, for a member of it: the code's own object where that is what
        // `GetComponent<Collider>()` gives it, with nothing asked
        string ColliderEntity(ExpressionSyntax e, SyntaxNode at)
        {
            bool field = model.GetSymbolInfo(Strip(e)).Symbol is IFieldSymbol;
            return IsColliderItself(model.GetTypeInfo(e).Type) && (IsOwnGetComponent(e, model.GetTypeInfo(e).Type, model) || field && IsOwnPart(e, model)) ? OwnEntity(at) : Expression(e);
        }
    }
}
