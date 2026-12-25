// Unity's CharacterController in simulated code: the code's own entity's, which
// purr baked from the object's CharacterController into the Box3D package's (compiler/cli/unity_physics.inc,
// physics_controller_write), with the capsule and the filter written beside it. `GetComponent<CharacterController>()`
// is that component, handed to the method as a component is, and a field that keeps it is it (Unity.Physics.Kept).
//
// - `Move(motion)` takes the capsule from where the object's Transform is along the motion, through the world as the
//   last step left it (Box3D's Physics.Move, packages/box3d/mover.inc), and puts the Transform where it got to: what
//   comes after the line reads the new place, as in Unity. The body is sent there at the step (unity.json,
//   MoverAtTransform). It gives what the move touched, Unity's CollisionFlags, which the simulation keeps as Unity's
//   number for them, and the controller keeps it and the move's velocity.
// - `SimpleMove(speed)` is the package's: along the ground at `speed`, falling as the physics' gravity takes it, from
//   the Transform as Move; it gives whether it's on the ground.
// - `isGrounded`, `collisionFlags` and `velocity` are what the last Move left; `slopeLimit`, `stepOffset`, `skinWidth`,
//   `minMoveDistance`, `detectCollisions` and `enabled` (a Collider's member, which the controller's is) are the
//   controller's, read and set. Off, a move doesn't move it and nothing meets it; letting bodies through, its moves
//   still meet them: the package keeps its filter aside (ControllerApart), and its moves meet what the kept one does.
// - `height`, `radius` and `center` are the object's, as in Unity: its capsule's, which is as large as it is in the
//   world, by the scale the bake sized it by, kept in the controller (`scale`), so that neither asks the World.
// - The method that moves it runs before the step, as FixedUpdate runs before PhysX's.
// - Another object's (a field the Inspector or the code fills, `other.GetComponent<CharacterController>()`, a list of
//   them, what a search gives) is a reference to the entity that has it, an `Entity<Box3D.CharacterController>`, read
//   through the World and changed in an Edit, as a PurrRigidbody the code keeps is (Unity.Physics.Kept). Its size is
//   its entity's capsule's, and `Move` moves it at the call, as its own code's would.
// - The capsule and the filter are named, not looked into: where the build's C# has none yet, a stand-in of each name
//   is bound, as the Target is (Unity.Physics.Move).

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
        const string ControllerComponent = "Box3D.CharacterController";

        static bool IsCharacterController(ITypeSymbol type) => type is INamedTypeSymbol n && (n.Name == "CharacterController" && IsUnity(n)
            || n.Name == "PurrCharacterController" && NamespaceEquals(n.ContainingNamespace, "PurrNet.Cheetah"));

        // The package's own component of the two, through which plain C# reads the match's (PurrCharacterController.cs)
        static bool IsPurrController(ITypeSymbol type) => IsCharacterController(type) && type.Name == "PurrCharacterController";

        // The Box3D package's CharacterController as C# sees it (dev.purrnet.cheetah.generated's), which a Spawn makes
        // for Unity's
        static bool IsPackageController(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "CharacterController" && n.TypeKind == TypeKind.Struct && n.ContainingNamespace?.Name == "Box3D";

        // Unity's CollisionFlags: Unity's number for them, as the package keeps it (1 sides, 2 above, 4 below)
        static bool IsCollisionFlags(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "CollisionFlags" && n.TypeKind == TypeKind.Enum && IsUnity(n);

        // The package's capsule, filter and body, the build's C#'s, or where it has none yet, a stand-in of each name
        INamedTypeSymbol controllerCapsule, controllerFilter, controllerBody;

        INamedTypeSymbol ControllerCapsule => controllerCapsule ??= compilation.GetTypeByMetadataName(CapsuleName) ?? ControllerStandIns.Value.Capsule;

        INamedTypeSymbol ControllerFilter => controllerFilter ??= compilation.GetTypeByMetadataName(FilterName) ?? ControllerStandIns.Value.Filter;

        INamedTypeSymbol ControllerBody => controllerBody ??= compilation.GetTypeByMetadataName(ControllerBodyName) ?? ControllerStandIns.Value.Body;

        const string CapsuleName = "PurrNet.Cheetah.Game.Box3D.Capsule", FilterName = "PurrNet.Cheetah.Game.Box3D.CollisionFilter", ControllerBodyName = "PurrNet.Cheetah.Game.Box3D.Body";

        static readonly Lazy<(INamedTypeSymbol Capsule, INamedTypeSymbol Filter, INamedTypeSymbol Body)> ControllerStandIns = new Lazy<(INamedTypeSymbol, INamedTypeSymbol, INamedTypeSymbol)>(() =>
        {
            var made = CSharpCompilation.Create("PurrNet.Cheetah.Game.ControllerStandIn",
                new[] { CSharpSyntaxTree.ParseText("namespace PurrNet.Cheetah.Game.Box3D { public struct Capsule { } public struct CollisionFilter { } public struct Body { } }") });
            return (made.GetTypeByMetadataName(CapsuleName), made.GetTypeByMetadataName(FilterName), made.GetTypeByMetadataName(ControllerBodyName));
        });

        // The members that are a field of the controller, read (and the settings set) as it
        static readonly Dictionary<string, string> ControllerFields = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["slopeLimit"] = "slopeLimit", ["stepOffset"] = "stepOffset", ["skinWidth"] = "skinWidth", ["minMoveDistance"] = "minMoveDistance",
            ["velocity"] = "velocity", ["collisionFlags"] = "collisionFlags", ["detectCollisions"] = "detectCollisions",
        };

        // Collider's `enabled` reached through a CharacterController, or PurrCharacterController's: the controller's own switch, a field of it
        bool IsControllerEnabled(ISymbol symbol, ExpressionSyntax receiver, CachedModel m) =>
            symbol is IPropertySymbol p && p.Name == "enabled" && receiver != null
            && (IsCharacterController(p.ContainingType) || p.ContainingType?.Name == "Collider" && IsUnity(p.ContainingType) && IsCharacterController(m.GetTypeInfo(receiver).Type));

        // ...of its capsule's, sized by the object's scale
        static readonly Dictionary<string, string> ControllerShape = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["height"] = "height", ["radius"] = "radius", ["center"] = "offset",
        };

        // ...the rest that lower...
        static readonly HashSet<string> ControllerMapped = new HashSet<string>(StringComparer.Ordinal) { "Move", "SimpleMove", "isGrounded" };

        // What the last Move left, which code reads and doesn't set, as in Unity
        static readonly HashSet<string> ControllerLeft = new HashSet<string>(StringComparer.Ordinal) { "velocity", "collisionFlags", "isGrounded" };

        // ...and each that is refused, with why and what to write.
        static readonly Dictionary<string, string> ControllerRefused = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["enableOverlapRecovery"] = "is always on in simulated code. Remove this line.",
            [".ctor"] = "can't be created in simulated code. Add a CharacterController to the object in the Inspector.",
        };

        string ControllerRefusal(SyntaxNode at, string name, string why) =>
            RefuseAt(at, "PCS0533", $"`CharacterController.{name}` {why}");

        // The controller a CharacterController is: the code's own entity's, which it is handed (a local of
        // `GetComponent<CharacterController>()`, the call itself, a field that keeps it), or another's through a
        // reference, which `changes` changes; null, said, for any other
        string ControllerOn(ExpressionSyntax receiver, SyntaxNode at, bool changes = false)
        {
            if (code != null && receiver != null && BoundOf(receiver, code) is Bound bound && IsCharacterController(bound.Type))
                return Expression(receiver);
            if (BodyHeld(receiver, at, changes, out bool refused) is string held)
                return held;
            if (!refused)
                RefuseController(receiver, at);
            return null;
        }

        void RefuseController(ExpressionSyntax receiver, SyntaxNode at) =>
            RefuseAt(at, "PCS0533", receiver == null || code == null
                ? "Use `GetComponent<CharacterController>()` in a method that runs for its entity."
                : $"Simulated code can't use `{receiver}` here. Use `GetComponent<CharacterController>()` for this entity, or a reference for another, like a `public PurrCharacterController` field or `other.GetComponent<CharacterController>()`.");

        // ---- What is kept beside another entity's controller: its size in its capsule, `rewind` in its body ----

        // Whether a CharacterController's member is kept beside it, and in which component
        INamedTypeSymbol ControllerBeside(ISymbol symbol) =>
            !(symbol is IPropertySymbol p) || !IsCharacterController(p.ContainingType) ? null
            : ControllerShape.ContainsKey(p.Name) ? ControllerCapsule : p.Name == "rewind" ? ControllerBody : null;

        // That component of the entity a reference to a controller names, and of the own entity's beside a controller
        // the code looks up
        static Held BesideController(Held controller, INamedTypeSymbol type) =>
            new Held { Kind = Hold.Reference, Type = type, Of = controller.Kind == Hold.Reference ? controller.Type : null, Entity = controller.Entity, Variable = controller.Variable, Previous = controller.Previous, OfOwn = controller.Kind != Hold.Reference };

        // The controller a member is asked of, where it isn't one the method is handed. Null for any other
        Held ControllerHeld(ExpressionSyntax receiver, Facts f) =>
            receiver != null && BoundOf(receiver, f) == null && HeldOf(receiver, f) is Held held && IsCharacterController(held.Type)
            && (held.Kind is Hold.Reference or Hold.Lookup || held.Kind == Hold.Own && held.Bound == null) ? held : null;

        // The component an assignment of such a member through a reference changes, which its Edit is of
        // (Identity.References, WriteOf)
        Held ControllerTarget(ExpressionSyntax left) =>
            code != null && Strip(left) is MemberAccessExpressionSyntax m && ControllerBeside(model.GetSymbolInfo(m).Symbol) is INamedTypeSymbol type
            && ControllerHeld(m.Expression, code) is Held held && !held.Previous ? BesideController(held, type) : null;

        // ...as Purr names it: handed to the method, the name an Edit's block has it under, or a copy read through the
        // World. Null, said, for a change through a reference that isn't a statement of its own
        string ControllerBesideOf(ExpressionSyntax receiver, SyntaxNode at, INamedTypeSymbol type, string what, bool changes)
        {
            if (!(ControllerHeld(receiver, code) is Held controller))
                return code.Find(type)?.Name;
            var held = BesideController(controller, type);
            var edit = EditingOf(held);
            if (changes && edit == null)
            {
                RefuseAt(at, "PCS0528", held.Previous ? BodyBefore(receiver, at, "character")
                    : $"Change `{at}` of another entity in its own statement: `{at} = ...;`. Put the value in a local first.");
                return null;
            }
            int names = editNames;
            string text = ReferenceComponent(held, at);
            if (edit == null && names == editNames)
                text = Hoisted(text, receiver, (LastName(controller.Variable == null ? controller.Entity : NamedBy(receiver)) ?? "other") + what);
            return text;
        }

        // `controller.isGrounded`, `controller.slopeLimit`, `controller.height`: read, or a setting set as a field.
        // Null for what isn't a CharacterController's.
        string ControllerProperty(ExpressionSyntax m, ISymbol symbol)
        {
            if (IsControllerEnabled(symbol, ReceiverOf(m), model))
                return ControllerOn(ReceiverOf(m), m, IsWritten(m)) is string on ? on + ".enabled" : "default";
            if (!IsCharacterController(symbol.ContainingType))
                return ControllerAsCollider(m, symbol);
            string name = symbol.Name;
            if (ControllerRefused.TryGetValue(name, out var why))
                return ControllerRefusal(m, name, why);
            if (IsWritten(m) && ControllerLeft.Contains(name))
                return ControllerRefusal(m, name, "is read-only.");
            if (ControllerShape.ContainsKey(name) && IsWritten(m))
                return RefuseAt(m, "PCS0533", $"Set `{m}` in its own statement: `{m} = ...;`");
            if (name == "rewind")
            {
                if (code == null || ReceiverOf(m) == null || BoundOf(ReceiverOf(m), code) == null && ControllerHeld(ReceiverOf(m), code) == null)
                {
                    RefuseController(ReceiverOf(m), m);
                    return "default";
                }
                return ControllerBesideOf(ReceiverOf(m), m, ControllerBody, "Body", IsWritten(m)) is string body ? body + ".rewind" : "default";
            }
            string controller = ControllerOn(ReceiverOf(m), m, IsWritten(m));
            if (controller == null)
                return "default";
            if (ControllerFields.TryGetValue(name, out var field))
                return controller + "." + field;
            if (ControllerShape.TryGetValue(name, out var shape))
                return ControllerBesideOf(ReceiverOf(m), m, ControllerCapsule, "Capsule", false) is string capsule ? ControllerSize(name, controller, capsule + "." + shape) : "default";
            if (name == "isGrounded")
                return "((" + controller + ".collisionFlags & 4) != 0)";
            return ControllerRefusal(m, name, "has no simulated version.");
        }

        // The object's size of the capsule's, and the capsule's of the object's
        string ControllerSize(string name, string controller, string size) => name == "center"
            ? UnityControllerCenter() + "(" + size + ", " + controller + ".scale)"
            : UnityControllerUnscaled() + "(" + size + ", " + ControllerScale(name, controller) + ")";

        string ControllerScale(string name, string controller) => name == "center" ? controller + ".scale"
            : name == "height" ? "Math.Abs(" + controller + ".scale.y)" : UnityControllerAcross() + "(" + controller + ".scale)";

        // A Collider's member reached through a CharacterController (`controller.isTrigger`), which the simulation's
        // controller is no collider of: refused. Its Component's (`controller.transform`) are the object's, as any
        // component's are. Null for any other.
        string ControllerAsCollider(ExpressionSyntax m, ISymbol symbol)
        {
            if (symbol.ContainingType?.Name != "Collider" || !IsUnity(symbol.ContainingType) || !IsCharacterController(model.GetTypeInfo(ReceiverOf(m)).Type))
                return null;
            return RefuseAt(m, "PCS0533", ControllerAsColliderWords(symbol.Name));
        }

        static string ControllerAsColliderWords(string name) =>
            $"`CharacterController.{name}` isn't supported in simulated code. Only `height`, `radius` and `center` describe its shape.";

        // A CharacterController's method. Null for what isn't a CharacterController's.
        string ControllerCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!IsCharacterController(method.ContainingType))
            {
                if (method.ContainingType?.Name == "Collider" && IsUnity(method.ContainingType) && ReceiverOf(call) is ExpressionSyntax through && IsCharacterController(model.GetTypeInfo(through).Type))
                    return RefuseAt(call, "PCS0533", $"`CharacterController.{method.Name}` isn't supported in simulated code. A CharacterController can't be used as a Collider there.");
                return null;
            }
            string name = method.Name;
            if (ControllerRefused.TryGetValue(name, out var why))
                return ControllerRefusal(call, name, why);
            if (name != "Move" && name != "SimpleMove")
                return ControllerRefusal(call, name, "has no simulated version.");
            var arguments = call.ArgumentList.Arguments;
            if (arguments.Count != 1)
                return RefuseAt(call, "PCS0533", name == "Move" ? "Write `Move`'s motion without an argument name." : "Write `SimpleMove`'s speed without an argument name.");
            if (code != null && ControllerHeld(ReceiverOf(call), code) is Held other)
                return OtherMoved(call, other, arguments[0].Expression);
            string controller = ControllerOn(ReceiverOf(call), call);
            if (controller == null)
                return "default";
            string capsule = code.Find(ControllerCapsule)?.Name, filter = code.Find(ControllerFilter)?.Name;
            if (capsule == null || filter == null)
                return "default";
            return (name == "Move" ? UnityControllerMove() : UnityControllerSimpleMove()) + "(" + code.PhysicsName + ", " + controller + ", " + capsule + ", "
                + filter + ", " + code.TransformName + ", " + Expression(arguments[0].Expression) + ", " + code.TimeName + ".delta)";
        }

        // `other.Move(motion)` through a reference: that entity's controller, capsule, filter and Transform, reached
        // through the World at the call, so what comes after the line reads where it got to, as after its own Move. And
        // the own entity's controller looked up where it's tested, which the test names
        string OtherMoved(InvocationExpressionSyntax call, Held other, ExpressionSyntax motion)
        {
            string name = LastName(call.Expression);
            if (other.Previous)
                return RefuseAt(call, "PCS0528", BodyBefore(ReceiverOf(call), call, "character"));
            if (other.Kind == Hold.Lookup)
            {
                string own = OwnEntity(call), world = TheWorld(call);
                return (name == "Move" ? UnityControllerMove() : UnityControllerSimpleMove()) + "(" + code.PhysicsName + ", " + ComponentText(other, ReceiverOf(call)) + ", "
                    + world + ".Get<Box3D.Capsule>(" + own + "), " + world + ".Get<Box3D.CollisionFilter>(" + own + "), " + code.TransformName + ", " + Expression(motion) + ", " + code.TimeName + ".delta)";
            }
            if (other.Kind != Hold.Reference)
                return RefuseAt(call, "PCS0533", $"`{Brief(call)}` can't move a controller the entity may not have. Test it first: `if (TryGetComponent(out {other.Type.Name} controller)) controller.{name}(...);`");
            if (ParallelEditRefused(call, ComponentName(other.Type)))
                return "default";
            // (inside another entity's Edit, whose block has what this would change under a name of its own)
            if (editing.Count > 0)
                return RefuseAt(call, "PCS0528", $"Call `{Brief(call)}` in its own statement: `var moved = {Brief(call)};`. Then use `moved` here.");
            string entity = EntityOf(other, call);
            string enabled = TheWorld(call) + ".Get<" + ComponentName(other.Type) + ">(" + entity + ").enabled";
            return UnityControllerMoveOf(name) + "(" + TheWorld(call) + ", " + code.PhysicsName + ", " + entity + ", " + enabled + ", " + Expression(motion) + ", " + code.TimeName + ".delta)";
        }

        // `controller.slopeLimit = value`, `controller.height = value`: the controller's field, or its capsule's,
        // set. Null for any other assignment.
        string ControllerAssignment(AssignmentExpressionSyntax a)
        {
            if (!(Strip(a.Left) is MemberAccessExpressionSyntax m) || !(model.GetSymbolInfo(m).Symbol is IPropertySymbol property)
                || !IsCharacterController(property.ContainingType) && !IsControllerEnabled(property, m.Expression, model))
                return null;
            if (ControllerRefused.ContainsKey(property.Name) || ControllerLeft.Contains(property.Name))
                return null; // Refused where the member is lowered
            if (!IsStatementOfItsOwn(a))
                return RefuseAt(a, "PCS0533", $"Set `{m}` in its own statement: `{m} = ...;`");
            if (!ControllerShape.TryGetValue(property.Name, out var shape))
                return null; // ...and set as the field it is (ControllerProperty)
            string worked = CompoundOperator(a);
            if (worked == null && !a.IsKind(SyntaxKind.SimpleAssignmentExpression))
                return RefuseAt(a, "PCS0533", $"Set all of `{m}` at once: `{m} = ...;`");
            string capsule = ControllerBesideOf(m.Expression, m, ControllerCapsule, "Capsule", true), controller = capsule == null ? null : ControllerOn(m.Expression, m);
            if (controller == null)
                return "default";
            string size = capsule + "." + shape;
            return size + " = (" + (worked == null ? "" : ControllerSize(property.Name, controller, size) + " " + worked + " (") + Expression(a.Right) + (worked == null ? "" : ")")
                + ") * " + ControllerScale(property.Name, controller);
        }

        // What a method's facts take of a CharacterController: the controller it reads or changes, its capsule where
        // its size is read or set, and for a Move the capsule and the filter it's moved by, the Transform it moves, the
        // physics it asks and the tick's length (Identity.Facts, Call and Member)
        void ControllerFacts(Facts f, InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!IsCharacterController(method.ContainingType) || method.Name != "Move" && method.Name != "SimpleMove")
                return;
            var receiver = ReceiverOf(call);
            if (ControllerHeld(receiver, f) is Held other)
            {
                if (other.Kind == Hold.Lookup)
                {
                    f.Lookups[other.Variable].Written = true;
                    f.Entity = true;
                    f.Transform = Access.Write;
                    Raise(ref f.World, Access.Read);
                }
                else
                    Reached(f, other, Access.Write);
                Raise(ref f.Physics, Access.Read);
                f.UsesTick = true;
                return;
            }
            var bound = BoundOf(receiver, f);
            if (bound == null || !IsCharacterController(bound.Type))
                return;
            bound.Use = Access.Write;
            var capsule = f.Bind(ControllerCapsule, true, call, f.Method);
            capsule.Use = Max(capsule.Use, Access.Read);
            var filter = f.Bind(ControllerFilter, true, call, f.Method);
            filter.Use = Max(filter.Use, Access.Read);
            f.Transform = Access.Write;
            Raise(ref f.Physics, Access.Read);
            f.UsesTick = true;
        }

        // ...a member read or set: the controller, or its capsule for its size. True where it is one.
        bool ControllerMemberFacts(Facts f, ExpressionSyntax node, ISymbol symbol, ExpressionSyntax receiver)
        {
            if (symbol == null || symbol.IsStatic || !(symbol is IPropertySymbol)
                || !IsCharacterController(symbol.ContainingType) && !IsControllerEnabled(symbol, receiver, f.Model))
                return false;
            bool written = IsWritten(node);
            if (ControllerHeld(receiver, f) is Held other)
            {
                // (the controller itself is read or changed as any reference's: Identity.References)
                if (ControllerBeside(symbol) is INamedTypeSymbol beside)
                {
                    Reached(f, BesideController(other, beside), Access.Read);
                    f.Entity |= other.Kind != Hold.Reference;
                }
                f.ControllerSwitched |= written && IsControllerEnabled(symbol, receiver, f.Model);
                return false;
            }
            var bound = BoundOf(receiver, f);
            if (bound == null || !IsCharacterController(bound.Type))
                return true;
            if (ControllerShape.ContainsKey(symbol.Name))
            {
                bound.Use = Max(bound.Use, Access.Read); // (its scale)
                var capsule = f.Bind(ControllerCapsule, true, node, f.Method);
                capsule.Use = Max(capsule.Use, written ? Access.Write : Access.Read);
                return true;
            }
            if (symbol.Name == "rewind")
            {
                var body = f.Bind(ControllerBody, true, node, f.Method);
                body.Use = Max(body.Use, written ? Access.Write : Access.Read);
                return true;
            }
            bound.Use = Max(bound.Use, written ? Access.Write : Access.Read);
            f.ControllerSwitched |= written && IsControllerEnabled(symbol, receiver, f.Model);
            return true;
        }

        // ...and the place a member's set writes: the capsule's size is no field of the controller (Identity.Facts,
        // Written). True where the write is the capsule's.
        bool ControllerWritten(Facts f, ExpressionSyntax e)
        {
            if (!(e is MemberAccessExpressionSyntax m) || !(ControllerBeside(f.Model.GetSymbolInfo(m).Symbol) is INamedTypeSymbol beside))
                return false;
            if (ControllerHeld(m.Expression, f) is Held other)
                Reached(f, BesideController(other, beside), Access.Write);
            return true;
        }

        // ---- Unity's CollisionFlags ----

        // The type, which is Unity's number for them (Unity.cs, UnityTypeName)
        static string ControllerTypeName(INamedTypeSymbol type) => IsCollisionFlags(type) ? "int" : null;

        // ...and each, Unity's number for it
        static string CollisionFlagsMember(ISymbol symbol) =>
            symbol is IFieldSymbol flag && flag.HasConstantValue && IsCollisionFlags(flag.ContainingType)
                ? Convert.ToInt32(flag.ConstantValue).ToString(System.Globalization.CultureInfo.InvariantCulture) : null;

        // ---- Helpers, written once into the output ----

        string UnityControllerAcross() => Use("UnityControllerAcross",
            "// What Unity sizes a character's radius by: its object's scale, the larger of the two across it\n" +
            "float UnityControllerAcross(float3 scale)\n" +
            "{\n" +
            "    return Math.Max(Math.Abs(scale.x), Math.Abs(scale.z));\n" +
            "}\n");

        string UnityControllerUnscaled() => Use("UnityControllerUnscaled",
            "// A length of a character's, as its object has it\n" +
            "float UnityControllerUnscaled(float length, float scale)\n" +
            "{\n" +
            "    return scale == 0 ? 0 : length / scale;\n" +
            "}\n");

        string UnityControllerCenter()
        {
            UnityControllerUnscaled();
            return Use("UnityControllerCenter",
                "// A character's center, as its object has it\n" +
                "float3 UnityControllerCenter(float3 center, float3 scale)\n" +
                "{\n" +
                "    return float3(UnityControllerUnscaled(center.x, scale.x), UnityControllerUnscaled(center.y, scale.y), UnityControllerUnscaled(center.z, scale.z));\n" +
                "}\n");
        }

        string UnityControllerMove() => Use("UnityControllerMove",
            "// Unity's CharacterController.Move: the character's capsule taken from where its Transform is, along `motion`,\n" +
            "// through the world as the last step left it (Box3D's Physics.Move). The Transform is put where it got to, which\n" +
            "// its body is sent to at the step, and what it touched is Unity's CollisionFlags (1 sides, 2 above, 4 below).\n" +
            "// Off (`enabled`), it isn't moved and touches nothing, as Unity's.\n" +
            "int UnityControllerMove(Box3D.Physics physics, mut Box3D.CharacterController controller, Box3D.Capsule capsule, Box3D.CollisionFilter filter,\n" +
            "                        mut Transform transform, float3 motion, float dt)\n" +
            "{\n" +
            "    if (!controller.enabled)\n" +
            "    {\n" +
            "        return 0;\n" +
            "    }\n" +
            "    transform.position = physics.Move(controller, capsule, transform.position, motion, dt, " + UnityControllerMeets() + "(controller, filter));\n" +
            "    return controller.collisionFlags;\n" +
            "}\n");

        string UnityControllerSimpleMove() => Use("UnityControllerSimpleMove",
            "// Unity's CharacterController.SimpleMove: along `speed` over the ground, its y passed by, falling as gravity takes it\n" +
            "// (Box3D's Physics.SimpleMove), from where its Transform is, which is put where it got to. Whether it's on the ground.\n" +
            "bool UnityControllerSimpleMove(Box3D.Physics physics, mut Box3D.CharacterController controller, Box3D.Capsule capsule, Box3D.CollisionFilter filter,\n" +
            "                               mut Transform transform, float3 speed, float dt)\n" +
            "{\n" +
            "    if (!controller.enabled)\n" +
            "    {\n" +
            "        return false;\n" +
            "    }\n" +
            "    transform.position = physics.SimpleMove(controller, capsule, transform.position, speed, dt, " + UnityControllerMeets() + "(controller, filter));\n" +
            "    return (controller.collisionFlags & 4) != 0;\n" +
            "}\n");

        // `Move` or `SimpleMove` of another entity's controller
        string UnityControllerMoveOf(string name)
        {
            bool move = name == "Move";
            string own = move ? UnityControllerMove() : UnityControllerSimpleMove(), gives = move ? "int" : "bool", none = move ? "0" : "false", along = move ? "motion" : "speed";
            return Use(own + "Of",
                $"// Unity's CharacterController.{name} of another entity's controller: moved at the call, so what is read of it after is\n" +
                "// where it got to. Off (`enabled`), or where the entity has none, it isn't moved and touches nothing.\n" +
                $"{gives} {own}Of(mut World world, Box3D.Physics physics, Entity entity, bool enabled, float3 {along}, float dt)\n" +
                "{\n" +
                "    if (!enabled)\n" +
                "    {\n" +
                $"        return {none};\n" +
                "    }\n" +
                "    var capsule = world.Get<Box3D.Capsule>(entity);\n" +
                "    var filter = world.Get<Box3D.CollisionFilter>(entity);\n" +
                $"    mut {gives} met = {none};\n" +
                "    world.Edit<Box3D.CharacterController>(entity, controller), world.Edit<Transform>(entity, transform)\n" +
                "    {\n" +
                $"        met = {own}(physics, controller, capsule, filter, transform, {along}, dt);\n" +
                "    }\n" +
                "    return met;\n" +
                "}\n");
        }

        string UnityControllerMeets() => Use("UnityControllerMeets",
            "// What a character's move meets: what its filter does, or the filter the package keeps aside while bodies pass\n" +
            "// through it (ControllerApart)\n" +
            "Box3D.QueryFilter UnityControllerMeets(Box3D.CharacterController controller, Box3D.CollisionFilter filter)\n" +
            "{\n" +
            "    return controller.apart ? Box3D.QueryFilter { category = controller.kept.category, mask = controller.kept.mask }\n" +
            "                            : Box3D.QueryFilter { category = filter.category, mask = filter.mask };\n" +
            "}\n");

        // Every public member of Unity's CharacterController (the stand-in written from Unitys' own) is mapped or
        // refused with its reason: what a newer Unity adds, and what a table here names that it doesn't have, is listed.
        public static IReadOnlyList<string> ControllerCoverage(Compilation compilation)
        {
            var problems = new List<string>();
            var controller = compilation.GetTypeByMetadataName("UnityEngine.CharacterController");
            if (controller == null)
            {
                problems.Add("UnityEngine.CharacterController isn't referenced");
                return problems;
            }
            var members = new HashSet<string>(controller.GetMembers().Where(m => m.DeclaredAccessibility == Accessibility.Public && !m.IsImplicitlyDeclared
                && !(m is IMethodSymbol method && method.MethodKind != MethodKind.Ordinary && method.MethodKind != MethodKind.Constructor)).Select(m => m.Name), StringComparer.Ordinal);
            foreach (var name in members.OrderBy(n => n, StringComparer.Ordinal))
            {
                bool mapped = ControllerFields.ContainsKey(name) || ControllerShape.ContainsKey(name) || ControllerMapped.Contains(name);
                if (mapped == ControllerRefused.ContainsKey(name))
                    problems.Add(mapped ? $"CharacterController.{name} is both mapped and refused" : $"CharacterController.{name} is neither mapped nor refused with a reason");
            }
            foreach (var name in ControllerFields.Keys.Concat(ControllerShape.Keys).Concat(ControllerMapped).Concat(ControllerRefused.Keys).Where(n => !members.Contains(n)).OrderBy(n => n, StringComparer.Ordinal))
                problems.Add($"CharacterController.{name} is in the lowering's table, and Unity's CharacterController has none");
            return problems;
        }
    }
}
