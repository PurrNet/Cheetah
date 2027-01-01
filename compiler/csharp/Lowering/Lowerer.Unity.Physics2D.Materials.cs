// Unity's PhysicsMaterial2D and a 2D collider's own shape in the simulation's code. A
// material is a value of the simulation's, UnityPhysicsMaterial2D: the friction and bounciness a collider meets others
// with and how each combines with the other's, not Unity's object. A field of one is baked from the asset the Inspector names (its shape, Material2DShape:
// the bake reads the .physicsMaterial2D by its guid), `new PhysicsMaterial2D { ... }` is one made in code, and
// `collider.sharedMaterial = m;` writes a collider's shape with it, the object's own or another's. A material says which it
// is by a number, `which`, that `==` compares as Unity's compares two objects: an asset's is the build's, of its guid, and
// one made in code has the next of the match's own count (PhysicsMaterial2DStatics). None is of 0 (a null, a field the
// Inspector gives none, a collider that has none of its own), and a collider handed it has its Rigidbody2D's material, or
// Unity's default. An asset's member written is refused: Unity's would change every
// collider that has the asset, and the simulation's colliders hold the numbers they were handed. `collider.offset`, read and set, moves its shape on its body. A class that sets either
// of its own needs its object's UnityCollider2DShape, which the build writes beside its collider's one shape
// (unity_physics2d.inc); where the game's code sets another object's, every collider that has one shape has it.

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
        // What a class's object needs where its code changes its own collider's shape (its offset, its material): the
        // component the bake writes beside it (unity_physics2d.inc, PHYSICS2D_SHAPE_NEED)
        const string Collider2DShapeNeed = "UnityCollider2DShape";

        static bool IsPhysicsMaterial2D(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "PhysicsMaterial2D" && IsUnity(n);

        // Unity's PhysicsMaterialCombine2D, a number as Unity numbers its modes: Average 0, Mean 1, Multiply 2, Minimum 3 and
        // Maximum 4, by which the later of two materials' modes counts
        static bool IsMaterialCombine2D(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "PhysicsMaterialCombine2D" && n.TypeKind == TypeKind.Enum && IsUnity(n);

        static bool IsCombineMember(string name) => name == "frictionCombine" || name == "bounceCombine";

        // `x.sharedMaterial`, `x.offset`, or how its material combines (`x.frictionCombine`, `x.bounceCombine`), of a
        // Collider2D (Unity's Collider2D's own): its name. Null for any other member
        static string Collider2DShapeMember(MemberAccessExpressionSyntax m, CachedModel model) =>
            model.GetSymbolInfo(m).Symbol is IPropertySymbol p && (p.Name == "sharedMaterial" || p.Name == "offset" || IsCombineMember(p.Name)) && IsCollider2DItself(p.ContainingType) ? p.Name : null;

        // ---- A material: a value ----

        // `new PhysicsMaterial2D()`, `new PhysicsMaterial2D("Ice")` (its name isn't kept, here or as `name = "Ice"`), with
        // its parts set where it's made: `new PhysicsMaterial2D { friction = 0, bounciness = 1 }`. Null for any other type
        string Material2DCreation(BaseObjectCreationExpressionSyntax creation, INamedTypeSymbol type)
        {
            if (!IsPhysicsMaterial2D(type))
                return null;
            var parts = new List<string>();
            foreach (var each in creation.Initializer?.Expressions ?? default)
            {
                if (!(each is AssignmentExpressionSyntax set) || !(set.Left is IdentifierNameSyntax name) || !set.IsKind(SyntaxKind.SimpleAssignmentExpression))
                    return RefuseAt(each, "PCS0141", "Set a PhysicsMaterial2D's fields by name: `new PhysicsMaterial2D { friction = 0, bounciness = 1 }`.");
                string part = name.Identifier.ValueText;
                if (part == "friction" || part == "bounciness")
                    parts.Add(part + " = " + Material2DNumber(part, set.Right));
                else if (IsCombineMember(part))
                    parts.Add(part + " = " + Expression(set.Right));
                else if (part != "name")
                    return RefuseAt(set, "PCS0533", $"`PhysicsMaterial2D.{part}` has no simulated version. {Material2DMembersSaid}");
            }
            parts.Add("which = " + Material2DMade(creation, type));
            return Material2DType() + " { " + string.Join(", ", parts) + " }";
        }

        const string Material2DMembersSaid = "Use `friction`, `bounciness`, `frictionCombine` or `bounceCombine`.";

        // Which a material made in code is: another each time the line runs, as each `new` is an object of its own in Unity.
        // A field's default and a static's run no code of the match, so one there is by its place in the source
        string Material2DMade(BaseObjectCreationExpressionSyntax creation, INamedTypeSymbol type)
        {
            if (code == null || !code.StaticsNames.TryGetValue(type, out var statics))
            {
                ulong place = 14695981039346656037;
                foreach (char c in System.IO.Path.GetFileName(creation.SyntaxTree.FilePath) + ":" + creation.SpanStart)
                    place = (place ^ c) * 1099511628211;
                return "-0x" + (place >> 2 | 1UL << 61).ToString("x", System.Globalization.CultureInfo.InvariantCulture);
            }
            Material2DStatics();
            return Use("UnityMaterial2DMade",
                "// Which material `new PhysicsMaterial2D()` makes: each its own, below 0, where the project's assets are above\n" +
                "long UnityMaterial2DMade(mut UnityEngine.PhysicsMaterial2DStatics statics)\n" +
                "{\n" +
                "    statics.made -= 1;\n" +
                "    return statics.made;\n" +
                "}\n") + "(" + statics + ")";
        }

        string Material2DStatics() => Use("PhysicsMaterial2DStatics",
            "// How many materials the match's code made (UnityMaterial2DMade)\n" +
            "namespace UnityEngine\n{\n    singleton PhysicsMaterial2DStatics { long made; }\n}\n");

        // A method that makes a material counts it
        void Material2DFacts(Facts f, BaseObjectCreationExpressionSyntax made)
        {
            if (f.Model.GetTypeInfo(made).Type is INamedTypeSymbol type && IsPhysicsMaterial2D(type))
                f.Statics[type] = Access.Write;
        }

        // None: a `null` or a `default` where a material goes, or compared with one
        bool Material2DNull(ExpressionSyntax e) =>
            e.Parent is PostfixUnaryExpressionSyntax sure && sure.IsKind(SyntaxKind.SuppressNullableWarningExpression) ? Material2DNull(sure)
            : e.Parent is CastExpressionSyntax cast ? IsPhysicsMaterial2D(model.GetTypeInfo(cast).Type)
            : IsPhysicsMaterial2D(model.GetTypeInfo(e).ConvertedType)
            || e.Parent is BinaryExpressionSyntax compared && IsPhysicsMaterial2D(model.GetTypeInfo(compared.Left == e ? compared.Right : compared.Left).Type);

        // Whether a material is there, as Unity's `==` and its test of an object have it: `ice != null`, `ice == null`,
        // `ice is null`, `if (ice)`; whether two are one, `collider.sharedMaterial == ice`; and `ice ?? rubber`, the first
        // that is. Null for any other expression
        string Material2DTested(ExpressionSyntax e)
        {
            bool Is(ExpressionSyntax of) => IsPhysicsMaterial2D(model.GetTypeInfo(of).Type);
            string There(ExpressionSyntax of, bool there) => "(" + Primary(Expression(of)) + ".which " + (there ? "!=" : "==") + " 0)";
            switch (e)
            {
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression):
                    if (NamesNone(b.Right) && Is(b.Left))
                        return There(b.Left, b.IsKind(SyntaxKind.NotEqualsExpression));
                    if (NamesNone(b.Left) && Is(b.Right))
                        return There(b.Right, b.IsKind(SyntaxKind.NotEqualsExpression));
                    return Is(b.Left) && Is(b.Right)
                        ? "(" + Primary(Expression(b.Left)) + ".which " + b.OperatorToken.Text + " " + Primary(Expression(b.Right)) + ".which)"
                        : null;
                case IsPatternExpressionSyntax p when Is(p.Expression):
                    return AsksForOne(p.Pattern) is bool asked ? There(p.Expression, asked) : null;
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.CoalesceExpression) && Is(b.Left):
                    return Use("UnityMaterial2DOr",
                        "// The material that is there, or the other: `ice ?? rubber`\n" +
                        "UnityPhysicsMaterial2D UnityMaterial2DOr(UnityPhysicsMaterial2D material, UnityPhysicsMaterial2D other)\n" +
                        "{\n" +
                        "    return material.which != 0 ? material : other;\n" +
                        "}\n") + "(" + Expression(b.Left) + ", " + Expression(b.Right) + ")";
                case IdentifierNameSyntax _:
                case MemberAccessExpressionSyntax _:
                case InvocationExpressionSyntax _:
                    var info = model.GetTypeInfo(e);
                    return IsPhysicsMaterial2D(info.Type) && info.ConvertedType?.SpecialType == SpecialType.System_Boolean ? "(" + Primary(Plain(e)) + ".which != 0)" : null;
            }
            return null;
        }

        // `m.friction`, `m.bounciness` and how each combines, of a material, read. Written, an asset's member is refused: Unity's asset is every
        // collider's that has it, which a change would reach. Null for what isn't a PhysicsMaterial2D's
        string Material2DMember(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            if (!IsPhysicsMaterial2D(symbol.ContainingType))
                return null;
            if (IsWritten(m) || Through(m))
                return RefuseAt(m, "PCS0533", $"`{Brief(m)}` would change a shared asset. Assign a new material: `collider.sharedMaterial = new PhysicsMaterial2D {{ friction = 0, bounciness = {Strip(m.Expression)}.bounciness }};`.");
            switch (symbol.Name)
            {
                case "friction":
                case "bounciness":
                case "frictionCombine":
                case "bounceCombine":
                    return Primary(Expression(m.Expression)) + "." + symbol.Name;
            }
            return RefuseAt(m, "PCS0533", $"`PhysicsMaterial2D.{symbol.Name}` has no simulated version. {Material2DMembersSaid}");
        }

        // `ice = rubber;` of a simulated class's material field: its material is the asset the Inspector named, which
        // plain C# reads too (the weaver doesn't store over it), so no code of the match sets it. Null for any other
        string Material2DFieldSet(AssignmentExpressionSyntax a)
        {
            if (!(model.GetSymbolInfo(a.Left).Symbol is ISymbol field) || !(field is IFieldSymbol || field is IPropertySymbol) || field.IsStatic
                || !(field.ContainingType is INamedTypeSymbol owner && IsIdentity(owner)))
                return null;
            var type = (field as IFieldSymbol)?.Type ?? ((IPropertySymbol)field).Type;
            if (!IsPhysicsMaterial2D(type))
                return null;
            return RefuseAt(a, "PCS0533", $"`{field.Name}` can't change during a match. Keep each material in its own Inspector field and assign one to the collider: `collider.sharedMaterial = onIce ? ice : rubber;`.");
        }

        // ---- A collider's material and offset ----

        // `collider.sharedMaterial`, `collider.offset` and how its material combines, read: what its shape meets others with,
        // of any collider; where the object's own is on its body. Null for any other member
        string Collider2DShapeRead(MemberAccessExpressionSyntax m)
        {
            string member = Collider2DShapeMember(m, model);
            if (member == null)
                return null;
            // (one set as a statement of its own is Collider2DShapeSet's)
            if (IsWritten(m))
                return RefuseAt(m, "PCS0533", $"Set `{m}` in its own statement: `{m} = ...;`");
            if (IsCombineMember(member))
                return "(" + Collider2DCombinesHelper() + "(" + TheWorld(m) + ", " + Expression(m.Expression) + ")" + (member == "frictionCombine" ? " & 7)" : " >> 3)");
            return (member == "offset" ? Collider2DOffsetHelper() : Material2DNumberRead(m) ? Collider2DMaterialHelper() : Collider2DSharedMaterialHelper()) + "(" + TheWorld(m) + ", " + Expression(m.Expression) + ")";
        }

        // `collider.sharedMaterial.friction`: a number alone, which the shape has, and nothing of whether there is one
        static bool Material2DNumberRead(MemberAccessExpressionSyntax m) =>
            m.Parent is MemberAccessExpressionSyntax of && of.Expression == m && (of.Name.Identifier.ValueText == "friction" || of.Name.Identifier.ValueText == "bounciness");

        // `collider.sharedMaterial = m;` and `collider.offset = v;` of a collider, a statement of its own.
        // Null for any other assignment
        string Collider2DShapeSet(AssignmentExpressionSyntax a)
        {
            if (!(Strip(a.Left) is MemberAccessExpressionSyntax m) || !(Collider2DShapeMember(m, model) is string member))
                return null;
            return member == "offset" ? MemberSet(a, m, Collider2DOffsetHelper, Collider2DMoveHelper, "float2")
                : MemberSet(a, m, Collider2DSharedMaterialHelper, Collider2DSetMaterialHelper, "UnityPhysicsMaterial2D");
        }

        // ---- What a method's facts take of it ----

        // A number of `collider.sharedMaterial` read asks the World; set, or read whole, or `offset` read or set, changes it or asks the object's
        // UnityCollider2DShape: the class then needs it (Collider2DNeeds), or every collider has one, and a set runs before Box2D's step.
        // True for those members
        bool Collider2DShapeFacts(Facts f, ExpressionSyntax node)
        {
            if (!(node is MemberAccessExpressionSyntax m) || !(Collider2DShapeMember(m, f.Model) is string member))
                return false;
            bool set = IsWritten(m);
            Asks(f, set ? Access.Write : Access.Read);
            if (set || member == "offset" || !Material2DNumberRead(m))
                f.Shapes2D |= PartNeeds(f, m.Expression, "shapesEveryCollider2D");
            else
                everyBody.Add("collidersApart2D");
            return true;
        }

        // ---- What the bake reads ----

        // A field of a material, as Unity saves it: a reference to its asset, which the bake reads by its guid. Null for
        // any other type
        int? Material2DShape(ITypeSymbol type, List<Shape> shapes) =>
            IsPhysicsMaterial2D(type) ? AddShape(new Shape { Form = "material2d", Type = Material2DType() }, shapes) : (int?)null;

        // ---- Helpers, written once into the output ----

        string Material2DType() => Use("UnityPhysicsMaterial2D",
            "// Unity's PhysicsMaterial2D: the friction and bounciness a 2D collider meets others with, a value of the\n" +
            "// simulation's. A new one is Unity's default, a friction of 0.4 and no bounce; the build bakes an asset's from its\n" +
            "// file. How each combines with the other collider's is Unity's number for the mode: Mean (1) for the friction and\n" +
            "// Maximum (4) for the bounciness unless it says another. `which` says which material it is: an asset's number above\n" +
            "// 0, one made in code's below, and 0 for none, a null in the C#.\n" +
            "struct UnityPhysicsMaterial2D\n" +
            "{\n" +
            "    float friction = 0.4;\n" +
            "    float bounciness;\n" +
            "    int frictionCombine = 1;\n" +
            "    int bounceCombine = 4;\n" +
            "    long which;\n" +
            "}\n");

        // A friction or a bounciness given a material where it's made, as Unity's PhysicsMaterial2D takes one: a NaN or an
        // infinity keeps the number a new material has (Unity logs an error and keeps it; the match logs nothing), below
        // 0 is none, and past 100000 is 100000, Unity's most for a friction (measured in Unity 6000.0; its most for a
        // bounciness isn't, and is taken to be the same). A constant's is worked out here, which a field's default (it
        // calls nothing) takes, and `Mathf.Infinity` is an infinity in it, as in Unity's
        string Material2DNumber(string part, ExpressionSyntax value)
        {
            var constant = model.GetConstantValue(Strip(value));
            if (!constant.HasValue || !(constant.Value is IConvertible) || constant.Value is string || constant.Value is bool || constant.Value is char)
                return Material2DNumberHelper(part) + "(" + Expression(value) + ")";
            double x = Convert.ToDouble(constant.Value, System.Globalization.CultureInfo.InvariantCulture);
            double held = Math.Abs(x) <= float.MaxValue ? Math.Min(Math.Max(x, 0), 100000) : part == "friction" ? 0.4 : 0;
            return Number(held, true);
        }

        string Material2DNumberHelper(string part) => part == "friction"
            ? Use("UnityMaterialFriction2D",
                "// A PhysicsMaterial2D's friction as Unity's takes one: NaN or an infinity keeps a new material's, 0.4, below 0\n" +
                "// none, past 100000 100000\n" +
                "float UnityMaterialFriction2D(float x)\n" +
                "{\n" +
                "    return Math.Abs(x) <= 3.4028235E+38 ? Math.Min(Math.Max(x, 0), 100000) : 0.4;\n" +
                "}\n")
            : Use("UnityMaterialBounciness2D",
                "// A PhysicsMaterial2D's bounciness as Unity's takes one: NaN or an infinity keeps a new material's, none, below\n" +
                "// 0 none, past 100000 100000\n" +
                "float UnityMaterialBounciness2D(float x)\n" +
                "{\n" +
                "    return Math.Abs(x) <= 3.4028235E+38 ? Math.Min(Math.Max(x, 0), 100000) : 0;\n" +
                "}\n");

        string Collider2DMaterialHelper()
        {
            Material2DType();
            Collider2DShapedHelper("friction");
            Collider2DShapedHelper("bounciness");
            return Use("UnityCollider2DMaterial", said: "Collider2D.sharedMaterial", code:
                "// Unity's Collider2D.sharedMaterial: what its shape meets others with, as a material: as the build baked it from\n" +
                "// its Physics Material 2D, its Rigidbody2D's or Unity's default, or as code gave it one; none's is of no friction\n" +
                "UnityPhysicsMaterial2D UnityCollider2DMaterial(World world, Entity collider)\n" +
                "{\n" +
                "    return UnityPhysicsMaterial2D { friction = UnityCollider2DFriction(world, collider), bounciness = UnityCollider2DBounciness(world, collider) };\n" +
                "}\n");
        }

        string Collider2DSharedMaterialHelper()
        {
            Collider2DMaterialHelper();
            Collider2DShapeType();
            return Use("UnityCollider2DSharedMaterial", said: "Collider2D.sharedMaterial", code:
                "// ...and which it is, 0 where it has none of its own: Unity's is null then, and one handed on is none\n" +
                "UnityPhysicsMaterial2D UnityCollider2DSharedMaterial(World world, Entity collider)\n" +
                "{\n" +
                "    mut var material = UnityCollider2DMaterial(world, collider);\n" +
                "    if (world.TryGet<UnityCollider2DShape>(collider, out var shape))\n" +
                "    {\n" +
                "        material.which = shape.material;\n" +
                "        material.frictionCombine = shape.combines & 7;\n" +
                "        material.bounceCombine = shape.combines >> 3;\n" +
                "    }\n" +
                "    return material;\n" +
                "}\n");
        }

        string Collider2DCombinesHelper()
        {
            Collider2DShapeType();
            return Use("UnityCollider2DCombines", said: "Collider2D.frictionCombine", code:
                "// How a collider's material combines with the other's (Unity's Collider2D.frictionCombine and bounceCombine): Unity's\n" +
                "// number for the friction's mode, and 8 times the bounciness's\n" +
                "int UnityCollider2DCombines(World world, Entity collider)\n" +
                "{\n" +
                "    Expected(collider);\n" +
                "    return world.TryGet<UnityCollider2DShape>(collider, out var shape) ? shape.combines : 33;\n" +
                "}\n");
        }

        string Collider2DSetMaterialHelper()
        {
            Material2DType();
            Collider2DShapeType();
            Use("UnityMaterialNumber2D",
                "// A friction or a bounciness as a 2D shape holds one: NaN and below 0 none, past a million a million (the Box2D\n" +
                "// package drops a shape of one it can't take)\n" +
                "float UnityMaterialNumber2D(float x)\n" +
                "{\n" +
                "    return x >= 0 ? Math.Min(x, 1000000) : 0;\n" +
                "}\n");
            Use("UnityCombines2D",
                "// The modes a material combines its friction and its bounciness by, as one number (UnityCollider2DShape.combines): a\n" +
                "// number that's none of Unity's modes is its default\n" +
                "int UnityCombines2D(int friction, int bounce)\n" +
                "{\n" +
                "    return (friction >= 0 && friction <= 4 ? friction : 1) | (bounce >= 0 && bounce <= 4 ? bounce : 4) << 3;\n" +
                "}\n");
            Use("UnityMixing2D",
                "// ...and as the Box2D package's Mixing, whose Mix has Unity's modes one further on and Unity's defaults as Usual\n" +
                "Box2D.Mixing UnityMixing2D(int combines)\n" +
                "{\n" +
                "    return Box2D.Mixing\n" +
                "    {\n" +
                "        friction = (combines & 7) == 1 ? Box2D.Mix.Usual : Box2D.Mix((combines & 7) + 1),\n" +
                "        bounce = combines >> 3 == 4 ? Box2D.Mix.Usual : Box2D.Mix((combines >> 3) + 1)\n" +
                "    };\n" +
                "}\n");
            var text = new System.Text.StringBuilder(
                "    mut float friction = UnityMaterialNumber2D(material.friction);\n" +
                "    mut float bounce = UnityMaterialNumber2D(material.bounciness);\n" +
                "    mut int combines = UnityCombines2D(material.frictionCombine, material.bounceCombine);\n" +
                "    if (material.which == 0)\n" +
                "    {\n" +
                "        friction = 0.4;\n" +
                "        bounce = 0;\n" +
                "        combines = 33;\n" +
                "    }\n" +
                "    mut int had = world.Has<Box2D.Mixing>(collider) ? -1 : 33;\n" +
                "    if (world.TryGet<UnityCollider2DShape>(collider, out var shape))\n" +
                "    {\n" +
                "        if (material.which == 0)\n" +
                "        {\n" +
                "            friction = shape.friction;\n" +
                "            bounce = shape.bounce;\n" +
                "            combines = UnityCombines2D(shape.frictionCombine, shape.bounceCombine);\n" +
                "        }\n" +
                "        had = shape.combines;\n" +
                "        if (shape.material != material.which || had != combines)\n" +
                "        {\n" +
                "            world.Edit<UnityCollider2DShape>(collider, kept)\n" +
                "            {\n" +
                "                kept.material = material.which;\n" +
                "                kept.combines = combines;\n" +
                "            }\n" +
                "        }\n" +
                "    }\n" +
                "    if (combines != had)\n" +
                "    {\n" +
                "        Box2D.Mixing mixing = UnityMixing2D(combines);\n" +
                "        if (world.Has<Box2D.Mixing>(collider))\n" +
                "        {\n" +
                "            world.Edit<Box2D.Mixing>(collider, kept)\n" +
                "            {\n" +
                "                kept = mixing;\n" +
                "            }\n" +
                "        }\n" +
                "        else\n" +
                "        {\n" +
                "            collider.Add(mixing);\n" +
                "        }\n" +
                "    }\n");
            foreach (var shape in Shapes2DBaked)
            {
                string name = shape.ToLowerInvariant();
                text.Append(OfShape2D(shape, "    if (world.TryGet<Box2D." + shape + ">(collider, out var " + name + ") && (" + name + ".friction != friction || " + name + ".bounce != bounce))\n" +
                    "    {\n        world.Edit<Box2D." + shape + ">(collider, made)\n        {\n            made.friction = friction;\n            made.bounce = bounce;\n        }\n    }\n"));
            }
            return EachColliderShape("UnityCollider2DSetMaterial", "Collider2D.sharedMaterial",
                "// Unity's Collider2D.sharedMaterial set: the collider's shape meets others with the material's friction and\n" +
                "// bounciness, combined as it says, from the next step, as Unity's does; with none, its Rigidbody2D's, or Unity's default. A shape that\n" +
                "// has them already isn't written.\n",
                "UnityPhysicsMaterial2D material", "material", text.ToString());
        }

        string Collider2DShapeType() => Use(Collider2DShapeNeed,
            "// Unity's Collider2D some code changes the shape of (its offset, its material): its Offset as Unity has\n" +
            "// it, in the object's space, and the object's x and y axes on its body, by which a new Offset moves the shape there;\n" +
            "// which material of its own it has, 0 for none, and the friction and bounciness it has without one, and how they combine, its\n" +
            "// Rigidbody2D's material's or Unity's default; and how what it has now combines, Unity's number for the friction's mode and\n" +
            "// 8 times the bounciness's. The build writes it from the Inspector beside each of the collider's shapes.\n" +
            "component UnityCollider2DShape\n" +
            "{\n" +
            "    float2 offset;\n" +
            "    float2 x = float2(1, 0);\n" +
            "    float2 y = float2(0, 1);\n" +
            "    float friction = 0.4;\n" +
            "    float bounce;\n" +
            "    int frictionCombine = 1;\n" +
            "    int bounceCombine = 4;\n" +
            "    int combines = 33;\n" +
            "    long material;\n" +
            "}\n");

        string Collider2DOffsetHelper()
        {
            Collider2DShapeType();
            return Use("UnityCollider2DOffset", said: "Collider2D.offset", code:
                "// Unity's Collider2D.offset: where its shape is on its object, as the Inspector set it or code moved it since\n" +
                "float2 UnityCollider2DOffset(World world, Entity collider)\n" +
                "{\n" +
                "    Expected(collider);\n" +
                "    if (world.TryGet<UnityCollider2DShape>(collider, out var shape))\n" +
                "    {\n" +
                "        return shape.offset;\n" +
                "    }\n" +
                "    return float2(0, 0);\n" +
                "}\n");
        }

        string Collider2DMoveHelper()
        {
            Collider2DShapeType();
            Use("UnityOffsetNumber2D",
                "// A part of a collider's offset as a 2D shape holds one: NaN none, past a million either way a million\n" +
                "float UnityOffsetNumber2D(float x)\n" +
                "{\n" +
                "    return Math.Abs(x) <= 1000000 ? x : x > 0 ? 1000000 : x < 0 ? -1000000 : 0;\n" +
                "}\n");
            return EachColliderShape("UnityCollider2DMove", "Collider2D.offset",
                "// Unity's Collider2D.offset set: the collider's shape moves on its body from the next step, by where the new\n" +
                "// Offset is less where the old one was, each through the object's axes there. Box2D works out the body's center\n" +
                "// and its turning again, as Unity's does; its mass stays, the shape's area the same. The build gives each shape\n" +
                "// its UnityCollider2DShape.\n",
                "float2 offset", "offset",
                "    if (!world.TryGet<UnityCollider2DShape>(collider, out var shape))\n" +
                "    {\n" +
                "        return;\n" +
                "    }\n" +
                "    float2 to = float2(UnityOffsetNumber2D(offset.x), UnityOffsetNumber2D(offset.y));\n" +
                "    if (to.x == shape.offset.x && to.y == shape.offset.y)\n" +
                "    {\n" +
                "        return;\n" +
                "    }\n" +
                "    float2 by = (shape.x * to.x + shape.y * to.y) - (shape.x * shape.offset.x + shape.y * shape.offset.y);\n" +
                "    world.Edit<UnityCollider2DShape>(collider, kept)\n" +
                "    {\n" +
                "        kept.offset = to;\n" +
                "    }\n" +
                "    if (world.Has<Box2D.Box>(collider))\n" +
                "    {\n" +
                "        world.Edit<Box2D.Box>(collider, box)\n" +
                "        {\n" +
                "            box.offset += by;\n" +
                "        }\n" +
                "    }\n" +
                "    if (world.Has<Box2D.Circle>(collider))\n" +
                "    {\n" +
                "        world.Edit<Box2D.Circle>(collider, circle)\n" +
                "        {\n" +
                "            circle.offset += by;\n" +
                "        }\n" +
                "    }\n" +
                "    if (world.Has<Box2D.Capsule>(collider))\n" +
                "    {\n" +
                "        world.Edit<Box2D.Capsule>(collider, capsule)\n" +
                "        {\n" +
                "            capsule.a += by;\n" +
                "            capsule.b += by;\n" +
                "        }\n" +
                "    }\n" +
                "    if (world.Has<Box2D.Polygon>(collider))\n" +
                "    {\n" +
                "        world.Edit<Box2D.Polygon>(collider, polygon)\n" +
                "        {\n" +
                "            for (int i = 0; i < polygon.points.count; i++) polygon.points[i] += by;\n" +
                "        }\n" +
                "    }\n" +
                "    if (world.Has<Box2D.Segment>(collider))\n" +
                "    {\n" +
                "        world.Edit<Box2D.Segment>(collider, segment)\n" +
                "        {\n" +
                "            segment.a += by;\n" +
                "            segment.b += by;\n" +
                "        }\n" +
                "    }\n" +
                // (where its tiles are on it, by which the package makes their pieces again, and those of what a composite merges besides)
                OfShape2D("Pieces",
                    "    if (world.Has<Tiles.TileColliders>(collider))\n" +
                    "    {\n" +
                    "        world.Edit<Tiles.TileColliders>(collider, tiles)\n" +
                    "        {\n" +
                    "            for (int i = 0; i < tiles.all.count; i++) tiles.all[i].move += by;\n" +
                    "            tiles.made = 0;\n" +
                    "        }\n" +
                    "        world.Edit<Box2D.Pieces>(collider, pieces)\n" +
                    "        {\n" +
                    "            if (pieces.groups.count > 0)\n" +
                    "            {\n" +
                    "                mut var rest = pieces.groups[0];\n" +
                    "                for (int i = 0; i < rest.points.count; i++) rest.points[i] += by;\n" +
                    "                Box2D.SetPieces(pieces, 0, rest);\n" +
                    "            }\n" +
                    "        }\n" +
                    "    }\n"));
        }
    }
}
