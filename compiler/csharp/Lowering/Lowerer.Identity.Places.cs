// Places: Unity's Transform, member by member, for the code's own entity (`transform.forward`) and for one it holds a
// reference to (`target.transform.position`). Purr's Transform keeps an entity's own place (`localPosition`,
// `localRotation`, `localScale`) and gives its `position` in the world; its World gives the matrix of an entity and of
// what is above it, and each entity's parent. What Unity says in the world's space is worked out of those: a place
// through the matrix, a rotation by going up the parents (Unity's `rotation` is the localRotations multiplied, which
// a matrix with a scale in it doesn't give back). The Transform the code holds (its own entity's, which it is handed;
// another's inside the Edit that changes it) is read where it is, and only what is above it through the World; another
// entity's is read through the World whole.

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
        // What Unity's Transform has that lowers...
        static readonly HashSet<string> TransformMapped = new HashSet<string>(StringComparer.Ordinal)
        {
            "position", "localPosition", "localRotation", "localScale", "localEulerAngles", "rotation", "eulerAngles",
            "right", "up", "forward", "lossyScale", "localToWorldMatrix", "worldToLocalMatrix",
            "Translate", "Rotate", "RotateAround", "LookAt",
            "SetLocalPositionAndRotation", "GetLocalPositionAndRotation", "SetPositionAndRotation", "GetPositionAndRotation",
            "TransformPoint", "InverseTransformPoint", "TransformDirection", "InverseTransformDirection", "TransformVector", "InverseTransformVector",
            // What is above the entity (Identity.Hierarchy)
            "parent", "root", "SetParent", "IsChildOf",
            // ...and under it (Identity.Children)
            "childCount", "GetChild", "DetachChildren", "GetEnumerator", "Find", "GetSiblingIndex", "SetAsLastSibling",
        };

        const string Spans = "isn't supported in simulated code, because it works on a Span. Loop over the values and call";

        // ...and each member it refuses, with why and what to write.
        static readonly Dictionary<string, string> TransformRefused = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["TransformDirections"] = Spans + " `TransformDirection` for each",
            ["InverseTransformDirections"] = Spans + " `InverseTransformDirection` for each",
            ["TransformVectors"] = Spans + " `TransformVector` for each",
            ["InverseTransformVectors"] = Spans + " `InverseTransformVector` for each",
            ["TransformPoints"] = Spans + " `TransformPoint` for each",
            ["InverseTransformPoints"] = Spans + " `InverseTransformPoint` for each",
            ["SetAsFirstSibling"] = Siblings,
            ["SetSiblingIndex"] = Siblings,
            ["hasChanged"] = "isn't available in simulated code. Compare with a value kept in a field",
            ["hierarchyCapacity"] = "isn't available in simulated code",
            ["hierarchyCount"] = "isn't available in simulated code",
        };

        // The calls that change the Transform they are made on: a statement of its own, in an Edit for another entity's.
        static readonly HashSet<string> TransformWrites = new HashSet<string>(StringComparer.Ordinal)
        {
            "Translate", "Rotate", "RotateAround", "LookAt", "SetPositionAndRotation", "SetLocalPositionAndRotation",
        };

        // The calls that are more than one line of Purr, or none as an expression.
        static readonly HashSet<string> TransformStatements = new HashSet<string>(StringComparer.Ordinal)
        {
            "SetLocalPositionAndRotation", "GetLocalPositionAndRotation", "SetPositionAndRotation", "GetPositionAndRotation", "RotateAround",
        };

        // The members that are set whole and stored as the entity's own rotation.
        static readonly HashSet<string> RotationSet = new HashSet<string>(StringComparer.Ordinal)
        {
            "rotation", "eulerAngles", "localEulerAngles", "forward", "up", "right",
        };

        // Every public member of UnityEngine.Transform itself is mapped or refused with its reason: what a newer Unity
        // adds, and what a table here names that Transform doesn't have, is listed. Empty where both agree.
        public static IReadOnlyList<string> TransformCoverage(Compilation compilation)
        {
            var problems = new List<string>();
            var transform = compilation.GetTypeByMetadataName("UnityEngine.Transform");
            if (transform == null)
            {
                problems.Add("UnityEngine.Transform isn't referenced");
                return problems;
            }
            var members = new HashSet<string>(StringComparer.Ordinal);
            foreach (var member in transform.GetMembers().Where(m => m.DeclaredAccessibility == Accessibility.Public && !m.IsImplicitlyDeclared))
            {
                if (member is IMethodSymbol method && method.MethodKind != MethodKind.Ordinary)
                    continue;
                members.Add(member.Name);
            }
            foreach (var name in members.OrderBy(n => n, StringComparer.Ordinal))
            {
                if (TransformMapped.Contains(name) == TransformRefused.ContainsKey(name))
                    problems.Add(TransformMapped.Contains(name) ? $"Transform.{name} is both mapped and refused" : $"Transform.{name} is neither mapped nor refused with a reason");
            }
            foreach (var name in TransformMapped.Concat(TransformRefused.Keys).Where(n => !members.Contains(n)).OrderBy(n => n, StringComparer.Ordinal))
                problems.Add($"Transform.{name} is in the lowering's table, and Unity's Transform has none");
            return problems;
        }

        string TransformRefusal(SyntaxNode at, string name) =>
            RefuseAt(at, "PCS0515", TransformRefused.TryGetValue(name, out var why) ? Sentence($"`transform.{name}` {why}") : $"`transform.{name}` isn't supported in simulated code.");

            static string Sentence(string text) => text.EndsWith(".", StringComparison.Ordinal) ? text : text + ".";

        // ---- Which entity's Transform ----

        // An entity's Transform where a member of it is lowered: the one the code holds, under `Held` (its own entity's,
        // which it is handed; another's inside the Edit that changes it), or another entity's, read through the World.
        sealed class Spot
        {
            public string Held;
            public Held Other;          // Another entity's; null for the code's own
            public string Entity;       // The entity as Purr, once it was asked for
            public bool Answer2D;       // What a 2D query met: where it has no Transform, its body places it (UnityPlace2D)
            public bool Answer3D;       // ...and what a 3D query or touch met (UnityPlace3D)
        }

        Spot PlaceOf(ExpressionSyntax transform)
        {
            if (transform == null || code == null)
                return null;
            if (IsSelfTransform(transform, code))
                return new Spot { Held = code.TransformName };
            var other = TransformOf(transform, code);
            if (other == null)
                return null;
            var edit = EditingOf(other);
            return new Spot { Held = edit?.Name, Other = other, Answer2D = edit == null && IsAnswer2D(other), Answer3D = edit == null && IsAnswer3D(other) };
        }

        // `hit.transform`, `collider.transform` and `collision.transform` of Unity's 2D physics: an entity a query met or
        // a body touched, which may be scenery the build gave no Transform (unity_physics2d.inc, physics2d_no_transform)
        bool IsAnswer2D(Held other)
        {
            if (other.Kind != Hold.Reference || other.Entity == null)
                return false;
            var type = ModelFor(code).GetTypeInfo(Strip(other.Entity)).Type;
            return IsRaycastHit2D(type) || IsCollider2D(type) || IsCollision2D(type);
        }

        // ...and of its 3D physics (unity_physics.inc, physics_no_transform)
        bool IsAnswer3D(Held other)
        {
            if (other.Kind != Hold.Reference || other.Entity == null)
                return false;
            var type = ModelFor(code).GetTypeInfo(Strip(other.Entity)).Type;
            return IsRaycastHit(type) || IsCollider(type) || IsCollision(type);
        }

        string EntityAt(Spot place, SyntaxNode at) =>
            place.Entity ??= place.Other == null ? OwnEntity(at) : EntityOf(place.Other, at);

        string KeptAsValue(SyntaxNode at, ExpressionSyntax transform)
        {
            // What a member Transform has none of gives (`transform.GetChild(0)`, `transform.Find("Muzzle")`): its reason
            var from = model.GetSymbolInfo(Strip(transform)).Symbol;
            if (from != null && IsUnity(from.ContainingType) && from.ContainingType.Name == "Transform" && TransformRefused.ContainsKey(from.Name))
                return TransformRefusal(at, from.Name);
            return RefuseAt(at, "PCS0515", $"`{transform}` is a Transform stored as a value. Use it through its entity instead: `transform.localPosition`, `target.transform.position`.");
        }

        // ---- Helpers, written once into the output ----

        // None takes the World: what is above an entity is read where the code is, `world.ParentToWorld(this)`, so
        // purrc sees whose it is (a handle passed to a function could be any entity's, which keeps every Transform
        // of the match), and a function of values is pure, whose
        // equal calls purrc makes one.

        // Unity keeps a rotation apart from the scales around it. One below zero (a character turned around by
        // `localScale = new Vector3(-1, 1, 1)`) mirrors what is under it, which so is turned the other way in the world, and
        // an uneven one changes nothing of how what is under it is turned. A matrix says neither, so what is above an entity
        // is its rotation (world.ParentTurn) and the axes its scales flip (world.ParentFlips) too.
        // Measured in Unity: unity/Identities, UnityFlipsTests.cs.
        string UnityFlipped() => Use("UnityFlipped",
            "// A turn of what is under scales that flip these axes, as the world has it, and the other way around.\n" +
            "quaternion UnityFlipped(float3 flips, quaternion turn)\n" +
            "{\n" +
            "    return quaternion(turn.value.x * flips.y * flips.z, turn.value.y * flips.x * flips.z, turn.value.z * flips.x * flips.y, turn.value.w);\n" +
            "}\n");

        string UnityTurn()
        {
            UnityFlipped();
            return Use("UnityTurn",
                "// Unity's transform.rotation of an entity with this localRotation, by what is above it: its parents' rotation\n" +
                "// (world.ParentTurn) and the axes their scales flip (world.ParentFlips, 1 or -1 for each).\n" +
                "quaternion UnityTurn(quaternion parents, float3 flips, quaternion rotation)\n" +
                "{\n" +
                "    return Math.Mul(parents, UnityFlipped(flips, rotation));\n" +
                "}\n");
        }

        string UnityTurnUnder()
        {
            UnityFlipped();
            return Use("UnityTurnUnder",
                "// The localRotation that gives an entity this rotation in the world, by what is above it.\n" +
                "quaternion UnityTurnUnder(quaternion parents, float3 flips, quaternion rotation)\n" +
                "{\n" +
                "    return UnityFlipped(flips, Math.Mul(Math.Inverse(parents), rotation));\n" +
                "}\n");
        }

        // The axes the scales down to an entity's children flip: those above it, and its own
        string UnityFlips() => Use("UnityFlips",
            "// The axes an entity flips for what is under it: those its parents do, and those of its own localScale.\n" +
            "float3 UnityFlips(float3 flips, float3 scale)\n" +
            "{\n" +
            "    return float3(scale.x < 0 ? -flips.x : flips.x, scale.y < 0 ? -flips.y : flips.y, scale.z < 0 ? -flips.z : flips.z);\n" +
            "}\n");

        string UnityDirection() => Use("UnityDirection",
            "// Unity's transform.TransformDirection: turned as the entity is in the world (`turn`), and flipped as its parents are.\n" +
            "float3 UnityDirection(quaternion turn, float3 flips, float3 direction)\n" +
            "{\n" +
            "    return Math.Rotate(turn, flips * direction);\n" +
            "}\n");

        string UnityDirectionUnder() => Use("UnityDirectionUnder",
            "// Unity's transform.InverseTransformDirection: the direction that UnityDirection makes this one of.\n" +
            "float3 UnityDirectionUnder(quaternion turn, float3 flips, float3 direction)\n" +
            "{\n" +
            "    return flips * Math.Rotate(Math.Inverse(turn), direction);\n" +
            "}\n");

        string UnityTurnAbout() => Use("UnityTurnAbout",
            "// The turn of Unity's transform.Rotate(axis, angle) about an axis of the entity's own: the other way where its\n" +
            "// parents mirror it.\n" +
            "quaternion UnityTurnAbout(float3 flips, quaternion turn)\n" +
            "{\n" +
            "    var way = flips.x * flips.y * flips.z;\n" +
            "    return quaternion(turn.value.x * way, turn.value.y * way, turn.value.z * way, turn.value.w);\n" +
            "}\n");

        string UnityTurned()
        {
            UnityFlipped();
            return Use("UnityTurned",
                "// What Unity keeps after turning an entity about the world's axes: `rotation`, its localRotation, with `turn`\n" +
                "// before it as what is above the entity (`parents`, world.ParentTurn, and `flips`, world.ParentFlips) sees the turn.\n" +
                "quaternion UnityTurned(quaternion parents, float3 flips, quaternion rotation, quaternion turn)\n" +
                "{\n" +
                "    return Math.Mul(UnityFlipped(flips, Math.Mul(Math.Inverse(parents), Math.Mul(turn, parents))), rotation);\n" +
                "}\n");
        }

        string UnityLossyScale() => Use("UnityLossyScale",
            "// Unity's transform.lossyScale: an entity's matrix in the world with its rotation there (`turn`) taken out, of which\n" +
            "// Unity keeps the three numbers along the axes. `above` is what is above the entity (world.ParentToWorld).\n" +
            "float3 UnityLossyScale(float4x4 above, quaternion turn, quaternion rotation, float3 scale)\n" +
            "{\n" +
            "    var matrix = Math.Mul(above, float4x4.TRS(float3(0, 0, 0), rotation, scale));\n" +
            "    var turned = float3x3(turn);\n" +
            "    return float3(Math.Dot(turned.c0, matrix.c0.xyz), Math.Dot(turned.c1, matrix.c1.xyz), Math.Dot(turned.c2, matrix.c2.xyz));\n" +
            "}\n");

        // ---- A place's values in the world, as Purr ----

        // What is above the place's entity: its parents' matrix, the identity for an entity with none.
        // (purrc hands a method that asks it of its own entity the matrix, where it can)
        string PlaceAbove(Spot place, SyntaxNode at) =>
            TheWorld(at) + ".ParentToWorld(" + EntityAt(place, at) + ")";

        // Those parents' rotation in the world, and which axes their scales flip: 1 or -1 for each.
        string PlaceParents(Spot place, SyntaxNode at) =>
            TheWorld(at) + ".ParentTurn(" + EntityAt(place, at) + ")";

        string PlaceFlips(Spot place, SyntaxNode at) =>
            TheWorld(at) + ".ParentFlips(" + EntityAt(place, at) + ")";

        // The entity's own Transform: the one the code holds, or another entity's read through the World.
        string PlaceOwn(Spot place, SyntaxNode at) =>
            place.Held ?? TheWorld(at) + ".Get<Transform>(" + EntityAt(place, at) + ")";

        // Another entity's matrix in the world, read through the World. What a query met is placed by its body where it
        // has no Transform.
        string PlaceWorldMatrix(Spot place, SyntaxNode at) =>
            (place.Answer2D ? UnityPlace2D() + "(" + TheWorld(at) + ", " : place.Answer3D ? UnityPlace3D() + "(" + TheWorld(at) + ", " : TheWorld(at) + ".LocalToWorld(") + EntityAt(place, at) + ")";

        string PlacePosition(Spot place, SyntaxNode at) => place.Held != null
            ? place.Held + ".position"
            : PlaceWorldMatrix(place, at) + ".c3.xyz";

        string PlaceRotation(Spot place, SyntaxNode at) => place.Answer2D || place.Answer3D
            ? (place.Answer2D ? UnityRotation2D() : UnityRotation3D()) + "(" + TheWorld(at) + ", " + EntityAt(place, at) + ")"
            : UnityTurn() + "(" + PlaceParents(place, at) + ", " + PlaceFlips(place, at) + ", " + PlaceOwn(place, at) + ".localRotation)";

        // A direction of the place's own as the world has it, and one of the world's as the place has it.
        string PlaceDirection(Spot place, SyntaxNode at, string direction) =>
            UnityDirection() + "(" + PlaceRotation(place, at) + ", " + PlaceFlips(place, at) + ", " + direction + ")";

        string PlaceDirectionUnder(Spot place, SyntaxNode at, string direction) =>
            UnityDirectionUnder() + "(" + PlaceRotation(place, at) + ", " + PlaceFlips(place, at) + ", " + direction + ")";

        string PlaceMatrix(Spot place, SyntaxNode at) => place.Held != null
            ? "Math.Mul(" + PlaceAbove(place, at) + ", float4x4.TRS(" + place.Held + ".localPosition, " + place.Held + ".localRotation, " + place.Held + ".localScale))"
            : PlaceWorldMatrix(place, at);

        string PlaceScale(Spot place, SyntaxNode at) => place.Answer2D || place.Answer3D
            ? (place.Answer2D ? UnityScale2D() : UnityScale3D()) + "(" + TheWorld(at) + ", " + EntityAt(place, at) + ")"
            : UnityLossyScale() + "(" + PlaceAbove(place, at) + ", " + PlaceRotation(place, at) + ", " + PlaceOwn(place, at) + ".localRotation, " + PlaceOwn(place, at) + ".localScale)";

        // The localRotation that gives the place's entity `rotation` in the world.
        string PlaceLocalRotation(Spot place, SyntaxNode at, string rotation) =>
            UnityTurnUnder() + "(" + PlaceParents(place, at) + ", " + PlaceFlips(place, at) + ", " + rotation + ")";

        // The localRotation of the place's entity after `turn` about the world's axes.
        string PlaceTurned(Spot place, SyntaxNode at, string turn) =>
            UnityTurned() + "(" + PlaceParents(place, at) + ", " + PlaceFlips(place, at) + ", " + place.Held + ".localRotation, " + turn + ")";

        // What the entity's own values give for an entity with no parent, said in a hint: the same, on every thread.
        static readonly Dictionary<string, string> WithNoParent = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["rotation"] = "`transform.localRotation`",
            ["eulerAngles"] = "`transform.localEulerAngles = angles`",
            ["forward"] = "`transform.localRotation * Vector3.forward`",
            ["up"] = "`transform.localRotation * Vector3.up`",
            ["right"] = "`transform.localRotation * Vector3.right`",
            ["lossyScale"] = "`transform.localScale`",
            ["TransformDirection"] = "`transform.localRotation * direction`",
            ["InverseTransformDirection"] = "`Quaternion.Inverse(transform.localRotation) * direction`",
            ["TransformVector"] = "`transform.localRotation * Vector3.Scale(transform.localScale, vector)`",
            ["TransformPoint"] = "`transform.localPosition + transform.localRotation * Vector3.Scale(transform.localScale, point)`",
            ["LookAt"] = "`transform.localRotation = Quaternion.LookRotation(target - transform.localPosition);`",
            ["Translate"] = "`transform.localPosition += transform.localRotation * move;`",
            ["Rotate"] = "`transform.localRotation = Quaternion.Euler(angles) * transform.localRotation;`",
            ["SetPositionAndRotation"] = "`transform.SetLocalPositionAndRotation(position, rotation);`",
            ["GetPositionAndRotation"] = "`transform.GetLocalPositionAndRotation(out var position, out var rotation);`",
        };

        // A member in the world's space of the code's own entity, in a method that changes its own `transform`: what is
        // above the entity is read through the World (`world.ParentToWorld(this)`), and purrc keeps the method on one
        // thread where an entity it runs for can be under another it runs for, which purrc knows from the whole game.
        // So the hint is held to
        // purrc's schedule as PCS0900 is (asks), and said where purrc's reason is that one.
        const string AboveKeeps = "it changes Transform, and its entities can be under one another";

        void ReadsParents(SyntaxNode at, string member)
        {
            if (!Threaded || !MovesItself)
                return;
            string alone = WithNoParent.TryGetValue(member, out var local)
                ? $"For an entity with no parent, use {local} instead."
                : "For an entity with no parent, use `transform.localPosition`, `transform.localRotation` and `transform.localScale` instead.";
            ReportThread(at, "PCS0908", $"`transform.{member}` reads the entity's parents, and `{code.Said}` changes its own `transform`, so it runs on one thread. {alone}", asks: AboveKeeps);
        }

        // Said of what runs across threads: a handler and a view run once at a time. And only where the schedule
        // agrees (asks): `position` is the entity's own `localPosition`, written on every thread, wherever nothing
        // can put an entity of the method's under a parent, which purrc knows from the whole game
        //
        // purrc's two reasons for a method its own write of the place keeps on one thread both begin so: "it changes
        // Transform and reads other entities' through its World or a query", "it changes Transform, and its
        // entities can be under one another, where position of the one below reads it". A method that changes
        // another entity's Transform is told that (PCS0903), and purrc's reason is then "it edits Transform through
        // its World".
        const string PositionKeeps = "it changes Transform";

        void WritesPosition(SyntaxNode at)
        {
            if (!Threaded)
                return;
            // A function a method calls is not what the schedule names: its callers are
            string kept = code.Entry ? $"`{code.Said}`" : $"the methods that call `{code.Said}`";
            ReportThread(at, "PCS0900", $"Writing `transform.position` keeps {kept} on one thread, because the entity can have a parent. Write `transform.localPosition` to run on every thread. It's the same place for an entity with no parent.", asks: PositionKeeps);
        }

        // A read in the world's space: of another entity through the World, with what a read through a reference
        // says of its cost; of the code's own with what is above it. Read before an Edit's block where it can be,
        // but an Edit of a Transform, which may be one of the parents the value takes.
        string InWorld(Spot place, ExpressionSyntax read, string member, Func<string> text)
        {
            if (place.Other != null && place.Held == null)
            {
                if (!ChangedRow(read, place.Other))
                    ReadsWhatItChanges(read, place.Other, false, inWorld: true);
            }
            else if (place.Other == null)
            {
                ReadsParents(read, member);
            }
            return text();
        }

        string AsTickStarted(SyntaxNode at, ExpressionSyntax transform, string member) =>
            RefuseAt(at, "PCS0515", $"`{transform}` only has `localPosition`, `localRotation` and `localScale`, not `{member}`. For the current value, drop `.Previous()`.");

        // ---- Properties ----

        string TransformProperty(ExpressionSyntax m, ISymbol symbol)
        {
            string name = symbol.Name;
            if (name == "parent" || name == "root")
                return AboveValue(m);
            if (name == "childCount")
                return ChildCountValue(m);
            if (LocalMembers.Contains(name))
                NoteAsked(placesAsked, ReceiverOf(m));
            var place = PlaceOf(ReceiverOf(m));
            if (place == null)
                return KeptAsValue(m, ReceiverOf(m));
            if (!TransformMapped.Contains(name))
                return TransformRefusal(m, name);
            if (place.Other != null && place.Held == null && IsChanged(m))
                return RefuseAt(m, "PCS0528", place.Other.Previous
                    ? $"`{ReceiverOf(m)}` is the Transform from the start of the tick, which can't be changed. Drop `.Previous()` to change it."
                    : $"Change another entity's `transform` in its own statement: `{m} = ...;`.");
            if (name == "localEulerAngles" || name == "eulerAngles")
            {
                // (Set whole, and refused where changed in place, by IdentityAssignment, before this is reached.)
                // Read, they are the angles of the rotation, as `transform.localRotation.eulerAngles` and
                // `transform.rotation.eulerAngles` are (Lowerer.Unity.Math.cs, UnityQuaternionEulerAngles)
                string angles(string rotation) => Unity("UnityQuaternionEulerAngles") + "(" + rotation + ")";
                if (name == "localEulerAngles")
                    return angles((place.Held ?? ReferenceComponent(place.Other, m)) + ".localRotation");
                if (place.Other != null && place.Other.Previous)
                    return AsTickStarted(m, ReceiverOf(m), name);
                return InWorld(place, m, name, () => angles(PlaceRotation(place, m)));
            }
            bool own = name == "localPosition" || name == "localRotation" || name == "localScale";
            if (!own && name != "position" && IsWritten(m))
                return RefuseAt(m, "PCS0515", $"Set the whole value: `{m} = ...;`. Compute the new value first.");
            if (own || name == "position" && place.Held != null)
            {
                if (place.Held != null)
                {
                    if (name == "position" && place.Other == null && IsWritten(m))
                        WritesPosition(m);
                    return place.Held + "." + name;
                }
                return ReferenceComponent(place.Other, m) + "." + name;
            }
            if (place.Other != null && place.Other.Previous)
                return AsTickStarted(m, ReceiverOf(m), name);
            switch (name)
            {
                case "position": return InWorld(place, m, name, () => PlacePosition(place, m));
                case "rotation": return InWorld(place, m, name, () => PlaceRotation(place, m));
                case "forward": return InWorld(place, m, name, () => "Math.Forward(" + PlaceRotation(place, m) + ")");
                case "up": return InWorld(place, m, name, () => "Math.Up(" + PlaceRotation(place, m) + ")");
                case "right": return InWorld(place, m, name, () => "Math.Right(" + PlaceRotation(place, m) + ")");
                case "lossyScale": return InWorld(place, m, name, () => PlaceScale(place, m));
                case "localToWorldMatrix": return InWorld(place, m, name, () => PlaceMatrix(place, m));
                case "worldToLocalMatrix": return InWorld(place, m, name, () => "Math.Inverse(" + PlaceMatrix(place, m) + ")");
            }
            return TransformRefusal(m, name);
        }

        // `transform.rotation = value` and the other members that are set whole: each is the entity's own rotation,
        // which is what is kept. Null for any other assignment.
        string IdentityAssignment(AssignmentExpressionSyntax a)
        {
            if (GodotPlainAssignment(a) is string there)
                return there;
            if (GodotFlatPlaceAssignment(a) is string put)
                return put;
            if (GodotVehicleAssignment(a) is string told)
                return told;
            if (GodotShapeAssignment(a) is string shape)
                return shape;
            if (GodotRotationAssignment(a) is string turned)
                return turned;
            if (LayerAssignment(a) is string layer)
                return layer;
            if (ColliderEnabledAssignment(a) is string switched)
                return switched;
            if (ColliderSizeSet(a) is string sized)
                return sized;
            if (ControllerAssignment(a) is string controller)
                return controller;
            if (AgentAssignment(a) is string sent)
                return sent;
            if (BlockAssignment(a) is string block) // (Unity.Tilemaps)
                return block;
            if (WheelAssignment(a) is string wheel)
                return wheel;
            if (Rigidbody2DAssignment(a) is string rigidbody2d)
                return rigidbody2d;
            if (RigidbodyAssignment(a) is string rigidbody)
                return rigidbody;
            if (Strip(a.Left) is MemberAccessExpressionSyntax up && IsAbove(model.GetSymbolInfo(up).Symbol))
                return ParentSet(a, up);
            if (!(Strip(a.Left) is MemberAccessExpressionSyntax m) || !(model.GetSymbolInfo(m).Symbol is IPropertySymbol property)
                || !IsUnity(property.ContainingType) || property.ContainingType.Name != "Transform" || !RotationSet.Contains(property.Name))
                return null;
            var place = PlaceOf(m.Expression);
            // No Transform, or another entity's outside the Edit that changes it: refused where the member is lowered
            if (place == null || place.Held == null)
                return null;
            string name = property.Name, t = place.Held;
            bool simple = a.IsKind(SyntaxKind.SimpleAssignmentExpression);
            if (!simple && !(name == "rotation" && a.IsKind(SyntaxKind.MultiplyAssignmentExpression)))
                return RefuseAt(a, "PCS0515", $"Set the whole value: `{m} = ...;`. Compute the new value first.");
            if (name == "localEulerAngles")
            {
                NoteAsked(placesAsked, m.Expression);
                return t + ".localRotation = quaternion.Euler(" + Operand(a.Right) + " * 0.017453292)";
            }
            // A turn after the rotation in the world is the same turn after the entity's own, but where its parents flip it
            // (which asks for their scales alone, as Rotate about an axis does)
            if (name == "rotation" && !simple)
                return t + ".localRotation = Math.Mul(" + t + ".localRotation, " + UnityFlipped() + "(" + PlaceFlips(place, a) + ", " + Expression(a.Right) + "))";
            string rotation;
            switch (name)
            {
                case "rotation":
                    rotation = Expression(a.Right);
                    break;
                case "eulerAngles":
                    rotation = "quaternion.Euler(" + Operand(a.Right) + " * 0.017453292)";
                    break;
                case "forward":
                    rotation = "quaternion.LookRotation(" + Expression(a.Right) + ", float3(0, 1, 0))";
                    break;
                default:
                    rotation = "quaternion.FromToRotation(float3(" + (name == "up" ? "0, 1, 0" : "1, 0, 0") + "), " + Expression(a.Right) + ")";
                    break;
            }
            if (place.Other == null)
                ReadsParents(a, name);
            return t + ".localRotation = " + PlaceLocalRotation(place, a, rotation);
        }

        // ---- Calls ----

        // Space.World or Space.Self, said where the call is written; null where it isn't a constant.
        string SpaceArgument(ExpressionSyntax e)
        {
            var symbol = model.GetSymbolInfo(Strip(e)).Symbol as IFieldSymbol;
            return symbol != null && symbol.ContainingType.Name == "Space" && IsUnity(symbol.ContainingType) ? symbol.Name : null;
        }

        string TransformCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var receiver = ReceiverOf(call);
            string name = method.Name;
            if (name == "SetParent" || name == "IsChildOf")
                return AboveCall(call, method);
            if (TransformUnder.Contains(name))
                return ChildCall(call, method);
            var place = PlaceOf(receiver);
            if (place == null)
                return KeptAsValue(call, receiver);
            if (!TransformMapped.Contains(name))
                return TransformRefusal(call, name);
            var arguments = call.ArgumentList.Arguments;
            var parameters = method.Parameters;
            if (arguments.Any(a => a.NameColon != null) || arguments.Count != parameters.Length)
                return RefuseAt(call, "PCS0515", $"Pass `transform.{name}`'s arguments in order, without names.");
            // A vector as its three numbers (`Translate(0, 1, 0)`), or the first argument
            bool parts = parameters.Length > 0 && parameters[0].Type.SpecialType == SpecialType.System_Single;
            string Vector() => parts ? "float3(" + string.Join(", ", arguments.Take(3).Select(a => Expression(a.Expression))) + ")" : Expression(arguments[0].Expression);

            if (!TransformWrites.Contains(name) && !TransformStatements.Contains(name))
            {
                if (place.Other != null && place.Other.Previous)
                    return AsTickStarted(call, receiver, name);
                switch (name)
                {
                    case "TransformPoint": return InWorld(place, call, name, () => "Math.Transform(" + PlaceMatrix(place, call) + ", " + Vector() + ")");
                    case "InverseTransformPoint": return InWorld(place, call, name, () => "Math.Transform(Math.Inverse(" + PlaceMatrix(place, call) + "), " + Vector() + ")");
                    case "TransformVector": return InWorld(place, call, name, () => "Math.Rotate(" + PlaceMatrix(place, call) + ", " + Vector() + ")");
                    case "InverseTransformVector": return InWorld(place, call, name, () => "Math.Rotate(Math.Inverse(" + PlaceMatrix(place, call) + "), " + Vector() + ")");
                    case "TransformDirection": return InWorld(place, call, name, () => PlaceDirection(place, call, Vector()));
                    case "InverseTransformDirection": return InWorld(place, call, name, () => PlaceDirectionUnder(place, call, Vector()));
                }
                return TransformRefusal(call, name);
            }

            // The rest change the Transform: the code's own, or another entity's inside the Edit that is the statement
            if (place.Held == null)
                return RefuseAt(call, "PCS0528", place.Other.Previous
                    ? $"`{receiver}` is the Transform from the start of the tick, which can't be changed. Drop `.Previous()` to change it."
                    : $"Change another entity's `transform` in its own statement: `{receiver}.{name}(...);`.");
            string t = place.Held;
            var last = parameters[parameters.Length - 1].Type;
            switch (name)
            {
                case "LookAt":
                {
                    string target;
                    bool told = false;
                    if (parameters[0].Type.Name == "Transform")
                    {
                        var seen = PlaceOf(arguments[0].Expression);
                        if (seen == null)
                            return RefuseAt(arguments[0], "PCS0515", $"`{arguments[0].Expression}` is a Transform stored as a value. Look at an entity's (`transform.LookAt(target.transform)`) or at a point (`transform.LookAt(point)`).");
                        if (seen.Other != null && seen.Other.Previous)
                            return AsTickStarted(arguments[0], arguments[0].Expression, "position");
                        target = seen.Held != null ? seen.Held + ".position" : InWorld(seen, arguments[0].Expression, "position", () => PlacePosition(seen, call));
                        // What reading another entity's place costs is said there: one hint a line
                        told = seen.Held == null;
                    }
                    else
                    {
                        target = Operand(arguments[0].Expression);
                    }
                    if (place.Other == null && !told)
                        ReadsParents(call, name);
                    string up = arguments.Count == 2 ? Expression(arguments[1].Expression) : "float3(0, 1, 0)";
                    return t + ".localRotation = " + PlaceLocalRotation(place, call, "quaternion.LookRotation(" + target + " - " + t + ".position, " + up + ")");
                }
                case "Translate":
                {
                    if (last.Name == "Transform")
                    {
                        // Along another Transform's axes; the world's where there is none
                        var relative = arguments[arguments.Count - 1].Expression;
                        if (IsNull(relative))
                        {
                            if (place.Other == null)
                                WritesPosition(call);
                            return t + ".position += " + Vector();
                        }
                        var along = PlaceOf(relative);
                        if (along == null)
                            return RefuseAt(relative, "PCS0515", $"`{relative}` is a Transform stored as a value. Move along an entity's axes (`transform.Translate(move, target.transform)`) or the world's (`transform.Translate(move, Space.World)`).");
                        if (along.Other != null && along.Other.Previous)
                            return AsTickStarted(relative, relative, "rotation");
                        if (place.Other == null && along.Held != null)
                            ReadsParents(call, name);
                        string way = along.Held == null ? InWorld(along, relative, "rotation", () => PlaceDirection(along, call, Vector())) : PlaceDirection(along, call, Vector());
                        return t + ".position += " + way;
                    }
                    string space = last.Name == "Space" ? SpaceArgument(arguments[arguments.Count - 1].Expression) : "Self";
                    if (space == null)
                        return RefuseAt(call, "PCS0515", $"`{name}` needs a constant space. Write `Space.Self` or `Space.World` in the call.");
                    if (space == "World")
                    {
                        if (place.Other == null)
                            WritesPosition(call);
                        return t + ".position += " + Vector();
                    }
                    // Unity's default: along the entity's own axes as they are in the world
                    if (place.Other == null)
                        ReadsParents(call, name);
                    return t + ".position += " + PlaceDirection(place, call, Vector());
                }
                case "Rotate":
                {
                    bool spaced = last.Name == "Space";
                    string space = spaced ? SpaceArgument(arguments[arguments.Count - 1].Expression) : "Self";
                    if (space == null)
                        return RefuseAt(call, "PCS0515", $"`{name}` needs a constant space. Write `Space.Self` or `Space.World` in the call.");
                    int count = arguments.Count - (spaced ? 1 : 0);
                    string turn = !parts && count == 2
                        ? "quaternion.AxisAngle(Math.Normalize(" + Expression(arguments[0].Expression) + "), " + Operand(arguments[1].Expression) + " * 0.017453292)"
                        : "quaternion.Euler(" + (parts ? Vector() : Operand(arguments[0].Expression)) + " * 0.017453292)";
                    // Unity's Rotate in the entity's own space: localRotation * the turn. About an axis Unity goes by the
                    // world's, where an odd number of flips above turns the angle around: that asks for the scales above
                    // alone, which the method leaves as they are, so it runs across threads all the same
                    if (space == "Self" && !parts && count == 2)
                        turn = UnityTurnAbout() + "(" + PlaceFlips(place, call) + ", " + turn + ")";
                    if (space == "Self")
                        return t + ".localRotation = Math.Mul(" + t + ".localRotation, " + turn + ")";
                    // About the world's axes: the turn after the rotation in the world
                    if (place.Other == null)
                        ReadsParents(call, name);
                    return t + ".localRotation = " + PlaceTurned(place, call, turn);
                }
            }
            return RefuseAt(call, "PCS0515", $"`transform.{name}` must be its own statement: `transform.{name}(...);`.");
        }

        // ---- Calls that are statements ----

        bool IsIdentityStatement(ExpressionSyntax e)
        {
            if (code == null || !(e is InvocationExpressionSyntax call) || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                return false;
            // Cross-entity `Brain.Reset(other)` and `other.GetComponent<PurrMeshCollider>().Set(mesh)` emit block `world.Edit<...>` statements.
            if (IsBehaviorTreeType(method.ContainingType) && method.Name == "Reset" && call.ArgumentList.Arguments.Count == 1
                && !SelfEntity(Strip(call.ArgumentList.Arguments[0].Expression), code))
                return true;
            if (IsPurrMeshCollider(method.ContainingType) && (method.Name is "Set" or "Clear")
                && call.Expression is MemberAccessExpressionSyntax mcOn && HeldOf(mcOn.Expression, code) is Held mcHeld && mcHeld.Kind == Hold.Reference)
                return true;
            if (!IsUnity(method.ContainingType) || method.ContainingType.Name != "Transform" || !TransformStatements.Contains(method.Name))
                return false;
            var receiver = ReceiverOf(call);
            if (IsSelfTransform(receiver, code))
                return true;
            // Another entity's: read where it is called; changed inside the Edit that is the statement
            var other = TransformOf(receiver, code);
            return other != null && (method.Name.StartsWith("Get", StringComparison.Ordinal) || EditingOf(other) != null);
        }

        // An argument of a call that is lowered to several lines, where a line before it is read changes the
        // Transform: C# works every argument out before the call, so one that reads a Transform or calls the game's
        // code is worked out first, into a local.
        string Before(ExpressionSyntax argument, string wanted, int depth)
        {
            bool reads = argument.DescendantNodesAndSelf().Any(n =>
                n is ExpressionSyntax part && !(part.Parent is MemberAccessExpressionSyntax of && of.Name == part) && model.GetTypeInfo(part).Type is INamedTypeSymbol type && IsUnity(type) && type.Name == "Transform"
                || n is InvocationExpressionSyntax made && !(model.GetSymbolInfo(made).Symbol is IMethodSymbol called && IsQuiet(called)));
            if (!reads)
                return Expression(argument);
            string name = Fresh(wanted);
            code.Taken.Add(name);
            Line(depth, "var " + name + " = " + Expression(argument) + ";");
            return name;
        }

        bool IdentityExpressionStatement(ExpressionSyntax e, int depth)
        {
            if (!IsIdentityStatement(e))
                return false;
            if (MeshColliderStatement(e, depth) || BehaviorTreeResetStatement(e, depth)) // `=> Brain.Reset(other);`
                return true;
            var call = (InvocationExpressionSyntax)e;
            var method = (IMethodSymbol)model.GetSymbolInfo(call).Symbol;
            var arguments = call.ArgumentList.Arguments;
            var receiver = ReceiverOf(call);
            string name = method.Name;
            var place = PlaceOf(receiver);
            if (arguments.Any(a => a.NameColon != null) || arguments.Count != method.Parameters.Length)
            {
                RefuseAt(call, "PCS0515", $"Pass `transform.{name}`'s arguments in order, without names.");
                return true;
            }
            if (LocalMembers.Contains(name))
                NoteAsked(placesAsked, receiver);
            string t = place.Held;
            switch (name)
            {
                case "SetLocalPositionAndRotation":
                {
                    string position = Calm(arguments[1].Expression) ? null : Before(arguments[0].Expression, "position", depth);
                    string rotation = Before(arguments[1].Expression, "rotation", depth);
                    Line(depth, t + ".localPosition = " + (position ?? Expression(arguments[0].Expression)) + ";");
                    Line(depth, t + ".localRotation = " + rotation + ";");
                    return true;
                }
                case "SetPositionAndRotation":
                {
                    if (place.Other == null)
                        ReadsParents(call, name);
                    string position = Calm(arguments[1].Expression) ? null : Before(arguments[0].Expression, "position", depth);
                    string rotation = Before(arguments[1].Expression, "rotation", depth);
                    Line(depth, t + ".position = " + (position ?? Expression(arguments[0].Expression)) + ";");
                    Line(depth, t + ".localRotation = " + PlaceLocalRotation(place, call, rotation) + ";");
                    return true;
                }
                case "RotateAround":
                {
                    // Unity's: the place turned about the point, then the rotation turned about the same axis
                    if (place.Other == null)
                        ReadsParents(call, name);
                    string turn = Fresh("turn");
                    code.Taken.Add(turn);
                    string point = Operand(arguments[0].Expression);
                    if (RepeatsWork(arguments[0].Expression))
                    {
                        string about = Fresh("about");
                        code.Taken.Add(about);
                        Line(depth, "var " + about + " = " + Expression(arguments[0].Expression) + ";");
                        point = about;
                    }
                    Line(depth, "var " + turn + " = quaternion.AxisAngle(Math.Normalize(" + Expression(arguments[1].Expression) + "), " + Operand(arguments[2].Expression) + " * 0.017453292);");
                    Line(depth, t + ".position = " + point + " + Math.Rotate(" + turn + ", " + t + ".position - " + point + ");");
                    Line(depth, t + ".localRotation = " + PlaceTurned(place, call, turn) + ";");
                    return true;
                }
            }
            // GetLocalPositionAndRotation, GetPositionAndRotation
            bool world = name == "GetPositionAndRotation";
            if (place.Other != null && place.Other.Previous && world)
            {
                AsTickStarted(call, receiver, name);
                return true;
            }
            string[] values;
            if (!world)
                values = place.Held != null
                    ? new[] { t + ".localPosition", t + ".localRotation" }
                    : new[] { ReferenceComponent(place.Other, call) + ".localPosition", ReferenceComponent(place.Other, call) + ".localRotation" };
            else
                values = new[]
                {
                    place.Held != null ? t + ".position" : InWorld(place, call, "position", () => PlacePosition(place, call)),
                    InWorld(place, call, name, () => PlaceRotation(place, call)),
                };
            for (int i = 0; i < 2; i++)
            {
                var given = arguments[i].Expression;
                if (given is DeclarationExpressionSyntax declaration && declaration.Designation is SingleVariableDesignationSyntax single)
                    Line(depth, (model.GetDeclaredSymbol(single) is ILocalSymbol local && mutableLocals.Contains(local) ? "mut var " : "var ") + single.Identifier.ValueText + " = " + values[i] + ";");
                else if (!(given is DeclarationExpressionSyntax))
                    Line(depth, Expression(given) + " = " + values[i] + ";");
            }
            return true;
        }
    }
}
