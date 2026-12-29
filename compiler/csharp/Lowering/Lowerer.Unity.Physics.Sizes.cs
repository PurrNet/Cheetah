// A collider's own size in simulated code, in 3D and 2D: `BoxCollider.size`, `SphereCollider.radius`,
// `CapsuleCollider2D.direction` and the like, read and set of any collider the code reaches, in every form C# sets one
// (`box.size = v;`, `box.size *= 0.5f;`, `ball.radius++;`). What the code reads and sets is a component of the
// simulation's beside the collider's shape, with Unity's own members in the object's space (`UnityBoxColliderShape`),
// so a rollback has it back and one read gives what was set. The packages' glue makes the shape of it in the next step,
// through the Transforms the collider's object is sized by (packages/box3d/unity.json and box2d's, "partsSizedSource").
//
// - The own object's collider: its class says so (`UnityColliderSized` or `UnityColliderSized2D` in the facts' `requires`),
//   and the build writes the component beside its colliders' shapes (compiler/cli/unity_moved.inc, part_sizes).
// - Another object's: the game says so (`sizesEveryCollider`, `sizesEveryCollider2D`), and every collider has it.
//
// The members of a kind of collider that aren't here are refused by ColliderKindRefused, with how to change Unity's own.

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
        // What a class's object needs where its code reads or sets its own collider's size: a mark for the bake, which
        // writes the component of the collider's kind
        const string ColliderSizeNeed = "UnityColliderSized", Collider2DSizeNeed = "UnityColliderSized2D";

        // Each member, with its type in Purr and what a new collider has (the component's default, which the bake leaves out)
        static readonly (string Kind, string Member, string Type, string New)[] ColliderSizes =
        {
            ("BoxCollider", "center", "float3", null), ("BoxCollider", "size", "float3", "float3(1, 1, 1)"),
            ("SphereCollider", "center", "float3", null), ("SphereCollider", "radius", "float", "0.5"),
            ("CapsuleCollider", "center", "float3", null), ("CapsuleCollider", "radius", "float", "0.5"),
            ("CapsuleCollider", "height", "float", "2"), ("CapsuleCollider", "direction", "int", "1"),
            ("BoxCollider2D", "size", "float2", "float2(1, 1)"), ("BoxCollider2D", "edgeRadius", "float", null),
            ("CircleCollider2D", "radius", "float", "0.5"),
            ("CapsuleCollider2D", "size", "float2", "float2(0.5, 1)"), ("CapsuleCollider2D", "direction", "int", null),
        };

        // The member of ColliderSizes that `m` is, by its place there; -1 for any other
        static int ColliderSizeOf(MemberAccessExpressionSyntax m, CachedModel model) =>
            model.GetSymbolInfo(m).Symbol is IPropertySymbol p && IsUnity(p.ContainingType)
                ? Array.FindIndex(ColliderSizes, s => s.Member == p.Name && s.Kind == p.ContainingType.Name) : -1;

        // `box.size`, read. Null for any other member
        string ColliderSizeRead(MemberAccessExpressionSyntax m)
        {
            int at = ColliderSizeOf(m, model);
            if (at < 0)
                return null;
            // (one set as a statement of its own is ColliderSizeSet's)
            if (IsWritten(m))
                return RefuseAt(m, "PCS0533", $"Set `{m}` in its own statement: `{m} = ...;`");
            return ColliderSizeGetter(at) + "(" + TheWorld(m) + ", " + Expression(m.Expression) + ")";
        }

        // `box.size = v;`, `box.size += v;`, a statement of its own. Null for any other assignment
        string ColliderSizeSet(AssignmentExpressionSyntax a) =>
            Strip(a.Left) is MemberAccessExpressionSyntax m && ColliderSizeOf(m, model) is int at && at >= 0
                ? MemberSet(a, m, () => ColliderSizeGetter(at), () => ColliderSizeSetter(at), ColliderSizes[at].Type) : null;

        // ---- A property a helper reads and another sets, in the forms C# has ----

        // `x.member = v;`: `set(world, x, v)`. `x.member += v;` and its like, and `x.member++;`: a helper that reads it,
        // works the new value out and sets it, so that `x` is named, and asked for, once. Only as a statement of its own
        string MemberSet(ExpressionSyntax written, MemberAccessExpressionSyntax m, Func<string> get, Func<string> set, string type, string entity = null)
        {
            var a = written as AssignmentExpressionSyntax;
            if (a != null ? !IsStatementOfItsOwn(a) : !IsStepOfItsOwn(written))
                return RefuseAt(written, "PCS0533", $"Set `{m}` in its own statement: `{m} = ...;`");
            string world = TheWorld(m), of = entity ?? ColliderEntity(m.Expression, m);
            if (a != null && a.IsKind(SyntaxKind.SimpleAssignmentExpression))
                return set() + "(" + world + ", " + of + ", " + Expression(a.Right) + ")";
            string op = a != null ? a.OperatorToken.Text.TrimEnd('=')
                : written.IsKind(SyntaxKind.PostIncrementExpression) || written.IsKind(SyntaxKind.PreIncrementExpression) ? "+" : "-";
            if (op == "%" && type == "float")
                return RefuseAt(written, "PCS0533", FloatingRemainder);
            if (type == "bool")
                op = op == "^" ? "!=" : op == "&" ? "&&" : "||";
            if (!StepNames.TryGetValue(op, out string named))
                return RefuseAt(written, "PCS0533", $"Set all of `{m}` at once: `{m} = ...;`");
            // What the operator takes: a Vector3 or a float of `size *= v`, and the member's own type of a number's
            var takes = a != null && model.GetSymbolInfo(a).Symbol is IMethodSymbol { Parameters: { Length: 2 } } by
                && by.ContainingType?.TypeKind == TypeKind.Struct && (IsUnity(by.ContainingType) || IsGodot(by.ContainingType)) ? TypeName(by.Parameters[1].Type, a) : type;
            string getter = get(), setter = set();
            string name = setter.Substring(setter.LastIndexOf('.') + 1) + named + (takes == type ? "" : char.ToUpperInvariant(takes[0]) + takes.Substring(1));
            Use(name,
                "// ...by what it was: `" + op + "`\n" +
                "void " + name + "(mut World world, Entity collider, " + takes + " by)\n" +
                "{\n" +
                "    " + setter + "(world, collider, " + getter + "(world, collider) " + op + " by);\n" +
                "}\n");
            return name + "(" + world + ", " + of + ", " + (a != null ? Expression(a.Right) : "1") + ")";
        }

        static readonly Dictionary<string, string> StepNames = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["+"] = "Add", ["-"] = "Take", ["*"] = "Times", ["/"] = "Over", ["%"] = "Rest", ["|"] = "Or", ["&"] = "And", ["^"] = "Xor",
            ["<<"] = "Up", [">>"] = "Down", ["!="] = "Flip", ["&&"] = "Both", ["||"] = "Either",
        };

        // `x++` or `--x` as a statement, or in a `for`'s step
        static bool IsStepOfItsOwn(ExpressionSyntax step) => step.Parent is ExpressionStatementSyntax || step.Parent is ForStatementSyntax loop && loop.Incrementors.Contains(step)
            || step.Parent is ArrowExpressionClauseSyntax { Parent: MethodDeclarationSyntax { ReturnType: PredefinedTypeSyntax returned } } && returned.Keyword.IsKind(SyntaxKind.VoidKeyword);

        // `ball.radius++;`. Null for any other expression
        string ColliderStep(ExpressionSyntax step)
        {
            if (GodotShapeSizeSet(step) is string sized)
                return sized;
            var operand = step is PostfixUnaryExpressionSyntax post && (post.IsKind(SyntaxKind.PostIncrementExpression) || post.IsKind(SyntaxKind.PostDecrementExpression)) ? post.Operand
                : step is PrefixUnaryExpressionSyntax pre && (pre.IsKind(SyntaxKind.PreIncrementExpression) || pre.IsKind(SyntaxKind.PreDecrementExpression)) ? pre.Operand : null;
            if (operand == null || !(Strip(operand) is MemberAccessExpressionSyntax m) || !(ColliderSizeOf(m, model) is int at) || at < 0)
                return null;
            return MemberSet(step, m, () => ColliderSizeGetter(at), () => ColliderSizeSetter(at), ColliderSizes[at].Type);
        }

        // ---- What a method's facts take of it ----

        // A size read asks the World, set changes it, before the physics' step: its class needs it of its object's collider,
        // or every collider has it. True for those members
        bool ColliderSizeFacts(Facts f, ExpressionSyntax node)
        {
            if (!(node is MemberAccessExpressionSyntax m) || !(ColliderSizeOf(m, f.Model) is int at) || at < 0)
                return false;
            Asks(f, IsWritten(m) ? Access.Write : Access.Read);
            if (ColliderSizes[at].Kind.EndsWith("2D", StringComparison.Ordinal))
                f.Sizes2D |= PartNeeds(f, m.Expression, "sizesEveryCollider2D");
            else
                f.Sizes3D |= PartNeeds(f, m.Expression, "sizesEveryCollider");
            return true;
        }

        // ---- What the match can't change of a kind of collider ----

        // `polygon.points = p;`, `box.autoTiling`: a member a kind of collider has and the match hasn't. Set, only Unity's
        // own collider can be, on this machine, as a [Local] field is (Identity.LocalFields). Null for any other
        string ColliderKindRefused(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            var owner = symbol.ContainingType;
            if (owner == null || !IsUnity(owner) || !IsAnyCollider(owner) || IsCharacterController(owner))
                return null;
            string name = code?.Method?.Name ?? "simulated code";
            if (code?.Method != null)
                name = "`" + name + "`";
            if (!IsWritten(m))
                return RefuseAt(m, "PCS0510", $"`{Brief(m)}` isn't part of the match, so {name} can't read it. Keep the value in a field of your class and read that.");
            // A View has the object's own collider by its GetComponent or the field that keeps it, and another's only by a
            // field no code of the match uses (PCS0544)
            string set = "= ...", kind = model.GetTypeInfo(m.Expression).Type?.Name ?? owner.Name;
            if (m.Ancestors().OfType<AssignmentExpressionSyntax>().FirstOrDefault() is AssignmentExpressionSyntax a && Strip(a.Left) == m)
                set = a.OperatorToken.Text + " " + Brief(a.Right);
            string said = $"`{Brief(m)}` isn't part of the match, so {name} can't set it. ";
            if (!IsOwnPart(m.Expression, model))
                return RefuseAt(m, "PCS0510", said + $"To change only Unity's own collider, set it from a [View] method, through a `{kind}` field that only Views use.");
            string own = model.GetSymbolInfo(Strip(m.Expression)).Symbol is IFieldSymbol ? Brief(m.Expression) : $"GetComponent<{kind}>()";
            return RefuseAt(m, "PCS0510", said + $"To change only Unity's own collider, wrap the line: `View(() => {own}.{m.Name} {set});`, or move it to a [View] method.");
        }

        // ---- Helpers, written once into the output ----

        // The components of a dimension's kinds: all of them, as the bake writes whichever its object's collider is
        void ColliderSizeTypes(bool flat)
        {
            UnityColliderPart(); // (by which the runner tells an object's colliders apart too: PurrRunner.Colliders.cs)
            foreach (var kind in ColliderSizes.Where(s => s.Kind.EndsWith("2D", StringComparison.Ordinal) == flat).GroupBy(s => s.Kind))
                Use("Unity" + kind.Key + "Shape",
                    "// Unity's " + kind.Key + " as code sizes it: its members in its object's space, before any scale. The build writes it from\n" +
                    "// the Inspector beside the collider's shape, which is made of it at each step\n" +
                    "component Unity" + kind.Key + "Shape\n{\n" +
                    string.Concat(kind.Select(s => "    " + s.Type + " " + s.Member + (s.New == null ? "" : " = " + s.New) + ";\n")) + "}\n");
        }

        static string ColliderSizeName(int at, string verb) =>
            "Unity" + ColliderSizes[at].Kind + verb + char.ToUpperInvariant(ColliderSizes[at].Member[0]) + ColliderSizes[at].Member.Substring(1);

        string ColliderSizeGetter(int at)
        {
            var (kind, member, type, _) = ColliderSizes[at];
            ColliderSizeTypes(kind.EndsWith("2D", StringComparison.Ordinal));
            string name = ColliderSizeName(at, "");
            return Use(name, said: kind + "." + member, code:
                "// Unity's " + kind + "." + member + ": as the Inspector set it, or code since\n" +
                type + " " + name + "(World world, Entity collider)\n" +
                "{\n" +
                "    Expected(collider);\n" +
                "    return world.TryGet<Unity" + kind + "Shape>(collider, out var shape) ? shape." + member + " : default;\n" +
                "}\n");
        }

        string ColliderSizeSetter(int at)
        {
            var (kind, member, type, _) = ColliderSizes[at];
            ColliderSizeTypes(kind.EndsWith("2D", StringComparison.Ordinal));
            string name = ColliderSizeName(at, "Set");
            string taken = ColliderSizeTaken(kind, member, type);
            return Use(name, said: kind + "." + member, code:
                "// ...set: the collider's shape is so from the next step." + (type == "int" ? "" : " NaN or an infinity changes nothing, as in Unity") + "\n" +
                "void " + name + "(mut World world, Entity collider, " + type + " " + member + ")\n" +
                "{\n" +
                "    Expected(collider);\n" +
                (type == "int" ? "" :
                "    if (!(" + string.Join(" && ", Parts(member, type).Select(x => "Math.Abs(" + x + ") <= 3.4028235E+38")) + "))\n" +
                "    {\n" +
                "        return;\n" +
                "    }\n") +
                "    var to = " + taken + ";\n" +
                "    if (!world.TryGet<Unity" + kind + "Shape>(collider, out var shape) || shape." + member + " == to)\n" +
                "    {\n" +
                "        return;\n" +
                "    }\n" +
                "    world.Edit<Unity" + kind + "Shape>(collider, kept)\n" +
                "    {\n" +
                "        kept." + member + " = to;\n" +
                "    }\n" +
                "}\n");
        }

        // What Unity's collider keeps of a value it's given (measured in Unity 6000.0.85f2): a 3D one all of it, a negative
        // size too, which its shape has as Unity's does (the package's glue); a 2D one no size below 0.0001, no Edge Radius
        // below 0, and none of either radius past a million
        static string ColliderSizeTaken(string kind, string member, string type)
        {
            if (!kind.EndsWith("2D", StringComparison.Ordinal) || type == "int")
                return member;
            return member == "size" ? "float2(Math.Max(size.x, 0.0001), Math.Max(size.y, 0.0001))"
                : "Math.Min(Math.Max(" + member + ", " + (member == "edgeRadius" ? "0" : "0.0001") + "), 1000000)";
        }

        static IEnumerable<string> Parts(string name, string type) =>
            type == "float" ? new[] { name } : (type == "float2" ? new[] { ".x", ".y" } : new[] { ".x", ".y", ".z" }).Select(part => name + part);
    }
}
