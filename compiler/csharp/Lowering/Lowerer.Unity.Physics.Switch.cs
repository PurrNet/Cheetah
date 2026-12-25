// A collider's `enabled` and `isTrigger` in simulated code. A collider is a shape of
// the Box3D package's, and every baked 3D collider has its object's layer as its filter (unity_physics.inc,
// unity_layer_filter), so off is a filter of no category and no mask: nothing meets it, no query finds it, and no
// layer's filter is that (a layer's category is its bit). On, it's its object's layer's again. The filter is the
// state, so a game that never turns a collider off pays nothing, a layer set from code while it's off leaves it off
// (UnityEngine.LayerColliders keeps a filter of no category as it is) and it comes back on the new layer, and taking
// the object out of the physics and back (SetActive, the body's) leaves it as it was. A trigger is the shape's
// `sensor`, which the package makes the shape again for where it changes.
//
// - `collider.enabled = on;` of any collider the code reaches, in a statement of its own: `UnityColliderEnabled(world,
//   entity, on)`. The own object's (`GetComponent<Collider>()`, or a field or local only ever given that): its class
//   says so (`switchesColliders`) and the build makes each collider of its objects an entity with a filter of its own;
//   another's (`gate.enabled`, `hit.collider.enabled`): the game says so (`switchesEveryCollider`) and the build does it
//   to every object, which costs one with a single collider nothing (Unity.Physics.Colliders).
// - `isTrigger` of any, read or set: the sensor of the entity's one shape (UnityColliderTrigger,
//   UnityColliderIsTrigger). A read needs the colliders apart too (`collidersApart`), as a sensor is a shape's.
// - `collider.enabled` read, of any collider: whether its filter meets anything.
//
// Physics 2D's Collider2D is the 2D worker's (Unity.Physics2D.Colliders), by the Box2D package's own switch,
// `CollisionFilter.off`.

using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // Unity's Collider.enabled (a 3D collider's: Collider2D's is Physics 2D's)
        static bool IsColliderEnabled(ISymbol symbol) =>
            symbol is IPropertySymbol p && p.Name == "enabled" && p.ContainingType != null && p.ContainingType.Name == "Collider" && IsUnity(p.ContainingType);

        // ...and its isTrigger
        static bool IsColliderTrigger(ISymbol symbol) =>
            symbol is IPropertySymbol p && p.Name == "isTrigger" && p.ContainingType != null && p.ContainingType.Name == "Collider" && IsUnity(p.ContainingType);

        // `GetComponent<Collider>().enabled = on;` and `.isTrigger = trigger;`: UnityColliderEnabled or
        // UnityColliderTrigger, in the step of the tick that sets it, with the object's layer and the
        // matrix declared to turn it back on. The identity's facts say its class does it (`switchesColliders`). Null
        // for any other assignment
        string ColliderEnabledAssignment(AssignmentExpressionSyntax a)
        {
            if (!(Strip(a.Left) is MemberAccessExpressionSyntax m))
                return null;
            var symbol = model.GetSymbolInfo(m).Symbol;
            bool trigger = IsColliderTrigger(symbol);
            if (!trigger && !IsColliderEnabled(symbol))
                return null;
            // A CharacterController's is its own switch, a field of it, and it's no trigger (Unity.Controller)
            if (IsControllerEnabled(symbol, m.Expression, model) || trigger && IsCharacterController(model.GetTypeInfo(m.Expression).Type))
                return null;
            string value = trigger ? "true" : "false";
            if (code == null)
                return RefuseAt(m, "PCS0521", trigger
                    ? "A collider can't be made a trigger here. Do it inside a method, not in a property, operator or constant."
                    : "A collider can't be turned off here. Do it inside a method, not in a property, operator or constant.");
            if (!a.IsKind(SyntaxKind.SimpleAssignmentExpression) || !IsStatementOfItsOwn(a))
                return RefuseAt(a, "PCS0533", $"Set `{m}` in its own statement: `{m} = {value};`");
            string helper = trigger ? UnityColliderTrigger() : UnityColliderEnabled();
            objectLayers |= !trigger;
            layerMatrix |= !trigger;
            return helper + "(" + TheWorld(m) + ", " + ColliderEntity(m.Expression, m) + ", " + Expression(a.Right) + ")";
        }

        // `collider.enabled`, read: whether its filter meets anything. `collider.isTrigger`: whether its shape is a sensor. Set any other way than in a statement of its own, said. Null for any other member
        string ColliderEnabledMember(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            bool trigger = IsColliderTrigger(symbol);
            if (!trigger && !IsColliderEnabled(symbol))
                return null;
            if (IsWritten(m))
                return RefuseAt(m, "PCS0533", $"Set `{m}` in its own statement: `{m} = {(trigger ? "true" : "false")};`");
            if (code == null)
                return RefuseAt(m, "PCS0521", (trigger ? "Is Trigger" : "Whether a collider is enabled") + " can't be read here. Read it inside a method, not in a property, operator or constant.");
            return (trigger ? UnityColliderIsTrigger() : UnityColliderOn()) + "(" + code.WorldName + ", " + ColliderEntity(m.Expression, m) + ")";
        }

        string UnityColliderEnabled()
        {
            UnityPartObject();
            return Use("UnityColliderEnabled", said: "Collider.enabled", code:
            "// Unity's collider.enabled, set: off, its filter meets nothing and no query finds it (no category and no mask,\n" +
            "// which no layer's filter is); on, it's its object's layer's again, as the build bakes one.\n" +
            "void UnityColliderEnabled(mut World world, Entity entity, bool on)\n" +
            "{\n" +
            "    Expected(entity);\n" +
            "    if (!world.TryGet<Box3D.CollisionFilter>(entity, out var filter) || (filter.category != 0) == on)\n" +
            "    {\n" +
            "        return;\n" +
            "    }\n" +
            "    int layer = " + UnityLayer() + "(world, UnityPartObject(world, entity));\n" +
            "    world.Edit<Box3D.CollisionFilter>(entity, changed)\n" +
            "    {\n" +
            "        changed.category = on ? 1L << layer : 0;\n" +
            "        changed.mask = on ? (long(UnityEngine.LayerMatrix.COLLIDES[layer]) & 0xFFFFFFFFL) | 0x100000000L : 0;\n" +
            "    }\n" +
            "}\n");
        }

        string UnityColliderOn() => Use("UnityColliderOn", said: "Collider.enabled", code:
            "// Unity's collider.enabled, read: whether its filter meets anything (UnityColliderEnabled turns it off).\n" +
            "bool UnityColliderOn(World world, Entity entity)\n" +
            "{\n" +
            "    Expected(entity);\n" +
            "    return !world.TryGet<Box3D.CollisionFilter>(entity, out var filter) || filter.category != 0;\n" +
            "}\n");

        // The kinds of shape that can be a sensor, as the bake makes a collider one: a MeshCollider that isn't convex is
        // none, as Unity's can't be a trigger
        static readonly string[] SensorShapes = { "Box", "Sphere", "Capsule", "HullCollider" };

        string UnityColliderTrigger() => Use("UnityColliderTrigger", said: "Collider.isTrigger", code:
            "// Unity's collider.isTrigger, set: its shape a sensor, which bodies pass through and which hears what comes in and\n" +
            "// goes out, or solid again. The package makes a shape whose sensor changes again at its next step.\n" +
            "void UnityColliderTrigger(mut World world, Entity entity, bool trigger)\n" +
            "{\n" +
            "    Expected(entity);\n" +
            string.Concat(SensorShapes.Select(shape =>
            "    if (world.TryGet<Box3D." + shape + ">(entity, out var " + char.ToLowerInvariant(shape[0]) + shape.Substring(1) + ") && " + char.ToLowerInvariant(shape[0]) + shape.Substring(1) + ".sensor != trigger)\n" +
            "    {\n" +
            "        world.Edit<Box3D." + shape + ">(entity, changed)\n" +
            "        {\n" +
            "            changed.sensor = trigger;\n" +
            "        }\n" +
            "    }\n")) +
            "}\n");

        string UnityColliderIsTrigger() => Use("UnityColliderIsTrigger", said: "Collider.isTrigger", code:
            "// Unity's collider.isTrigger, read: whether its shape is a sensor (UnityColliderTrigger makes it one).\n" +
            "bool UnityColliderIsTrigger(World world, Entity entity)\n" +
            "{\n" +
            "    Expected(entity);\n" +
            string.Concat(SensorShapes.Select(shape =>
            "    if (world.TryGet<Box3D." + shape + ">(entity, out var " + char.ToLowerInvariant(shape[0]) + shape.Substring(1) + "))\n" +
            "    {\n" +
            "        return " + char.ToLowerInvariant(shape[0]) + shape.Substring(1) + ".sensor;\n" +
            "    }\n")) +
            "    return false;\n" +
            "}\n");
    }
}
