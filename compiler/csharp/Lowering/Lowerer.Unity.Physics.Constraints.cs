// A Rigidbody's constraints in simulated code: `rb.constraints` and `rb.freezeRotation`,
// read and set, kept in the Box3D package's BodySettings locks of the world's axes, as the bake
// bakes the Inspector's Constraints (compiler/cli/unity_physics.inc). A RigidbodyConstraints is Unity's number for it
// (FreezePositionX 2 up to FreezeRotationZ 64), so `|`, `&`, `~` and `HasFlag` are as written.
//
// - The class needs the BodySettings on its object (identities.json's `requires`), which the bake writes after its body
//   with the Inspector's locks, none where it has none: it's there from the object's start, so a set lands in the tick
//   it's made, and an object of a class whose code names neither has none and pays nothing (no ConfigureBodies for it).
// - The method that sets them runs before the step: the package gives Box3D the locks at the step's
//   stage (ConfigureBodies), and its solver keeps the body from moving and turning along a locked axis from that step.
// - Another object's body (a kept reference, `hit.rigidbody`), and the own one looked up in the middle of a method: its
//   BodySettings, read through the World and set in an Edit (Unity.Physics.Beside), which a game whose code does it to
//   another gives every body.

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
        // The Rigidbody's members kept in its BodySettings
        static readonly HashSet<string> RigidbodyLocks = new HashSet<string>(StringComparer.Ordinal) { "constraints", "freezeRotation" };

        static bool IsRigidbodyLock(ISymbol symbol) => symbol is IPropertySymbol p && IsRigidbody(p.ContainingType) && RigidbodyLocks.Contains(p.Name);

        // Unity's RigidbodyConstraints, kept as Unity's number for it
        static bool IsRigidbodyConstraints(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "RigidbodyConstraints" && n.TypeKind == TypeKind.Enum && IsUnity(n);

        // The Box3D package's BodySettings: the build's C#'s, or where it has none yet, the stand-in (as Target's)
        INamedTypeSymbol bodySettings;

        INamedTypeSymbol BodySettings => bodySettings ??= compilation.GetTypeByMetadataName(BodySettingsName) ?? BodySettingsStandIn.Value;

        const string BodySettingsName = "PurrNet.Cheetah.Game.Box3D.BodySettings";

        static readonly Lazy<INamedTypeSymbol> BodySettingsStandIn = new Lazy<INamedTypeSymbol>(() =>
            CSharpCompilation.Create("PurrNet.Cheetah.Game.SettingsStandIn",
                    new[] { CSharpSyntaxTree.ParseText("namespace PurrNet.Cheetah.Game.Box3D { public struct BodySettings { } }") })
                .GetTypeByMetadataName(BodySettingsName));

        static bool IsBodySettings(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.Name == "BodySettings" && n.ContainingNamespace?.ToDisplayString() == "PurrNet.Cheetah.Game.Box3D";

        // ---- What a method's facts take of it ----

        // `rb.constraints`, `rb.freezeRotation`, read or set: the own body's BodySettings, needed by the class and handed
        // to the method; another's, read through the World (set: ConstraintsWritten). True for either member
        bool ConstraintsFacts(Facts f, ExpressionSyntax node, ISymbol symbol)
        {
            if (!IsRigidbodyLock(symbol))
                return false;
            if (BoundOf(ReceiverOf(node), f) is Bound own && IsRigidbody(own.Type))
            {
                var settings = f.Bind(BodySettings, true, node, f.Method);
                settings.Use = Max(settings.Use, IsWritten(node) ? Access.Write : Access.Read);
            }
            else if (!(node.Parent is AssignmentExpressionSyntax a && a.Left == node && a.IsKind(SyntaxKind.SimpleAssignmentExpression)))
                BesideBodyFacts(f, ReceiverOf(node), BodySettings, Access.Read, "locksEveryBody");
            return true;
        }

        // ...and where one is set, the BodySettings is written, and nothing of the body: another's, in an Edit of its own.
        // True for either member
        bool ConstraintsWritten(Facts f, ExpressionSyntax target)
        {
            if (!(Strip(target) is MemberAccessExpressionSyntax m) || !IsRigidbodyLock(f.Model.GetSymbolInfo(m).Symbol))
                return false;
            BesideBodyFacts(f, m.Expression, BodySettings, Access.Write, "locksEveryBody");
            return true;
        }

        // ---- Lowering ----

        // The BodySettings a body's locks are kept in. Null, said, for what has none
        string BodySettingsOf(ExpressionSyntax m, bool changes) => BesideOf(ReceiverOf(m), m, BodySettings, changes, "Settings");

        // `rb.constraints`, `rb.freezeRotation` read
        string ConstraintsRead(ExpressionSyntax m, string name)
        {
            if (IsWritten(m))
                return RefuseAt(m, "PCS0533", $"Set `{m}` in its own statement, with `=`{(name == "constraints" ? ", `|=`, `&=` or `^=`" : "")}: `{m} = ...;`");
            string settings = BodySettingsOf(m, false);
            if (settings == null)
                return "default";
            return name == "constraints"
                ? UnityConstraints() + "(" + settings + ")"
                : "(" + settings + ".lockRotationX && " + settings + ".lockRotationY && " + settings + ".lockRotationZ)";
        }

        // `rb.constraints = value`, `|=`, `&=`, `^=`; `rb.freezeRotation = value`: the locks set, a statement of its own.
        // Null for any other assignment
        string ConstraintsAssignment(AssignmentExpressionSyntax a)
        {
            if (!(Strip(a.Left) is MemberAccessExpressionSyntax m) || !(model.GetSymbolInfo(m).Symbol is IPropertySymbol property) || !IsRigidbodyLock(property))
                return null;
            if (!IsStatementOfItsOwn(a))
                return RefuseAt(a, "PCS0533", $"Set `{m}` in its own statement: `{m} = ...;`");
            if (property.Name == "freezeRotation" && !a.IsKind(SyntaxKind.SimpleAssignmentExpression))
                return RefuseAt(a, "PCS0533", $"Set all of `{m}` at once: `{m} = ...;`");
            bool bits = a.IsKind(SyntaxKind.OrAssignmentExpression) || a.IsKind(SyntaxKind.AndAssignmentExpression) || a.IsKind(SyntaxKind.ExclusiveOrAssignmentExpression);
            if (!a.IsKind(SyntaxKind.SimpleAssignmentExpression) && !bits)
                return RefuseAt(a, "PCS0533", $"Set `{m}` with `=`, `|=`, `&=` or `^=`: `{m} = ...;`");
            string settings = BodySettingsOf(m, true);
            if (settings == null)
                return "default";
            string value = Expression(a.Right);
            if (property.Name == "freezeRotation")
                return UnityFreezeRotation() + "(" + settings + ", " + value + ")";
            if (bits)
                value = UnityConstraints() + "(" + settings + ") " + a.OperatorToken.Text.TrimEnd('=') + " (" + value + ")";
            return UnityConstrain() + "(" + settings + ", " + value + ")";
        }

        // ---- Helpers, written once into the output ----

        string UnityConstrain() => Use("UnityConstrain",
            "// Unity's Rigidbody.constraints, set: the body's locks of the world's axes, Freeze Position X (2), Y (4) and Z (8),\n" +
            "// and Freeze Rotation X (16), Y (32) and Z (64), as the build bakes the Inspector's. Any other bit is none of them.\n" +
            "void UnityConstrain(mut Box3D.BodySettings settings, int constraints)\n" +
            "{\n" +
            "    settings.lockPositionX = (constraints & 2) != 0;\n" +
            "    settings.lockPositionY = (constraints & 4) != 0;\n" +
            "    settings.lockPositionZ = (constraints & 8) != 0;\n" +
            "    settings.lockRotationX = (constraints & 16) != 0;\n" +
            "    settings.lockRotationY = (constraints & 32) != 0;\n" +
            "    settings.lockRotationZ = (constraints & 64) != 0;\n" +
            "}\n");

        string UnityConstraints() => Use("UnityConstraints",
            "// ...and the body's locks as Unity's Rigidbody.constraints.\n" +
            "int UnityConstraints(Box3D.BodySettings settings)\n" +
            "{\n" +
            "    mut int constraints = 0;\n" +
            "    if (settings.lockPositionX) constraints |= 2;\n" +
            "    if (settings.lockPositionY) constraints |= 4;\n" +
            "    if (settings.lockPositionZ) constraints |= 8;\n" +
            "    if (settings.lockRotationX) constraints |= 16;\n" +
            "    if (settings.lockRotationY) constraints |= 32;\n" +
            "    if (settings.lockRotationZ) constraints |= 64;\n" +
            "    return constraints;\n" +
            "}\n");

        string UnityFreezeRotation() => Use("UnityFreezeRotation",
            "// Unity's Rigidbody.freezeRotation, set: Freeze Rotation on each axis, or off on each, the position's locks as\n" +
            "// they were.\n" +
            "void UnityFreezeRotation(mut Box3D.BodySettings settings, bool frozen)\n" +
            "{\n" +
            "    settings.lockRotationX = frozen;\n" +
            "    settings.lockRotationY = frozen;\n" +
            "    settings.lockRotationZ = frozen;\n" +
            "}\n");
    }
}
