// Unity's Collider2D in the simulation's code beside what a touch or a query gives (Unity.Physics2D.Queries, .Messages):
// `GetComponent<Collider2D>()` of the object's own or another's, the entity whose shapes it is (none where it has none);
// `enabled` and `isTrigger`, read and set of any; and `friction` and `bounciness`, read. A collider
// turned off is the Box2D package's `CollisionFilter.off`: it meets nothing and no query finds it until it is turned on
// again, on whatever layer it is then, as Unity's. A trigger is the shape's `sensor`, which the package makes the shape
// again for. The class that changes its own needs its object's CollisionFilter, which the build writes, and code that
// changes another object's has every collider of the game have one; the build makes each collider of such an object an
// entity of its own (Unity.Physics.Colliders, unity_physics2d.inc).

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
        // What a class's object needs where its code turns its own collider: the bake writes it after the shapes
        const string Collider2DFilter = "Box2D.CollisionFilter";

        // Unity's Collider2D itself, not one of its kinds (BoxCollider2D)
        static bool IsCollider2DItself(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "Collider2D" && IsUnity(n);

        // `x.enabled` of a collider (Unity's Behaviour.enabled, with a Collider2D before it)
        static bool IsCollider2DEnabled(MemberAccessExpressionSyntax m, CachedModel model) =>
            model.GetSymbolInfo(m).Symbol is IPropertySymbol p && p.Name == "enabled" && IsUnity(p.ContainingType)
            && model.GetTypeInfo(m.Expression).Type is ITypeSymbol of && IsCollider2D(of);

        // What the code reads of a collider's shape, each by a function written into the output: `isTrigger` (its
        // sensor), set of the object's own too, and the friction and bounciness it meets others with, which Unity's
        // Collider2D gives and doesn't take
        static readonly Dictionary<string, string> Collider2DShaped = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["isTrigger"] = "UnityCollider2DIsTrigger", ["friction"] = "UnityCollider2DFriction", ["bounciness"] = "UnityCollider2DBounciness",
        };

        // `x.isTrigger`, `x.friction` or `x.bounciness` of a collider (Unity's Collider2D's own): its name. Null for any
        // other member
        static string Collider2DShapedMember(MemberAccessExpressionSyntax m, CachedModel model) =>
            model.GetSymbolInfo(m).Symbol is IPropertySymbol p && Collider2DShaped.ContainsKey(p.Name) && IsCollider2DItself(p.ContainingType) ? p.Name : null;

        // ---- GetComponent<Collider2D>() ----

        // GetComponent, HasComponent and TryGetComponent of a collider, the object's own or another's: the entity with
        // its shapes, or none. Null for another type
        string Collider2DComponent(InvocationExpressionSyntax call, IMethodSymbol method, ExpressionSyntax receiver)
        {
            var api = ApiOf(method);
            if (api != Api.GetComponent && api != Api.HasComponent && api != Api.TryGetComponent || method.TypeArguments.Length != 1 || !IsCollider2D(method.TypeArguments[0]))
                return null;
            var type = method.TypeArguments[0];
            string entity = receiver == null || SelfEntity(receiver, code) ? OwnEntity(call) : EntityText(receiver);
            return PartAsked(call, method, Collider2DOf(type), entity);
        }

        // ---- enabled, isTrigger, friction, bounciness ----

        // `collider.enabled`, `isTrigger`, `friction` or `bounciness`, read: whether it is on, whether it is a trigger,
        // what its shape meets others with. Null for any other member
        string Collider2DMember(MemberAccessExpressionSyntax m)
        {
            string shaped = Collider2DShapedMember(m, model);
            if (shaped == null && !IsCollider2DEnabled(m, model))
                return null;
            // (one set as a statement of its own is Collider2DSwitch's)
            if (IsWritten(m))
                return RefuseAt(m, "PCS0533", $"Set `{m}` in its own statement: `{m} = ...;`");
            return (shaped == null ? Collider2DEnabled() : Collider2DShapedHelper(shaped)) + "(" + TheWorld(m) + ", " + Expression(m.Expression) + ")";
        }

        // `collider.enabled = on;` and `collider.isTrigger = trigger;`: the object's own collider turned off or on, or
        // made a trigger or solid, a statement of its own. Null for any other assignment
        string Collider2DSwitch(AssignmentExpressionSyntax a)
        {
            if (!(Strip(a.Left) is MemberAccessExpressionSyntax m))
                return null;
            bool trigger = Collider2DShapedMember(m, model) == "isTrigger";
            if (!trigger && !IsCollider2DEnabled(m, model))
                return null;
            return MemberSet(a, m, () => trigger ? Collider2DShapedHelper("isTrigger") : Collider2DEnabled(), () => trigger ? Collider2DTriggerHelper() : Collider2DSwitchHelper(), "bool");
        }

        // A local whose every value is the object's own collider or effector, given where it's declared and anywhere
        // after, and never handed on to be set
        static bool OwnColliderLocal(ILocalSymbol local, ITypeSymbol type, CachedModel model)
        {
            var declared = local.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<VariableDeclaratorSyntax>().FirstOrDefault();
            if (declared?.Initializer == null || !IsOwnGetComponent(declared.Initializer.Value, type, model))
                return false;
            var body = declared.Ancestors().FirstOrDefault(a => a is MemberDeclarationSyntax || a is LocalFunctionStatementSyntax || a is AnonymousFunctionExpressionSyntax);
            foreach (var name in (body ?? declared.Parent).Under<IdentifierNameSyntax>())
            {
                if (name.Identifier.ValueText != local.Name || !Same(model.GetSymbolInfo(name).Symbol, local))
                    continue;
                if (name.Parent is ArgumentSyntax argument && !argument.RefKindKeyword.IsKind(SyntaxKind.None) && !argument.RefKindKeyword.IsKind(SyntaxKind.InKeyword))
                    return false;
                if (name.Parent is AssignmentExpressionSyntax set && Strip(set.Left) == name
                    && !(set.IsKind(SyntaxKind.SimpleAssignmentExpression) || set.IsKind(SyntaxKind.CoalesceAssignmentExpression) ? IsOwnGetComponent(set.Right, type, model) : false))
                    return false;
            }
            return true;
        }

        // ---- A field a class keeps a collider in ----

        // A field of an identity typed as Unity's Collider2D, its 3D Collider or a kind of it, or its PlatformEffector2D, by
        // Unity.Physics.Kept's rules for a body's (KeptFieldNew): the object's own where every assignment to it is its own
        // GetComponent of that type, and then every use of it is what that call would be there and the line that keeps it
        // is nothing (OwnColliders), so a plain Awake keeps it; else a reference, an Entity the bake fills and the code sets
        // (Identity.Objects), its own collider too where the Inspector may give it another's. Null for any other field
        readonly Dictionary<ISymbol, KeptField> keptColliders = new Dictionary<ISymbol, KeptField>(SymbolEqualityComparer.Default);

        KeptField KeptColliderOf(ISymbol symbol)
        {
            if (!(symbol is IFieldSymbol field) || field.IsStatic || !IsCollider2D(field.Type) && !IsShapeCollider(field.Type) && !IsPlatformEffector2D(field.Type)
                || !IsIdentity(field.ContainingType))
                return null;
            field = field.OriginalDefinition;
            if (!keptColliders.TryGetValue(field, out var known))
                keptColliders[field] = known = KeptFieldNew(field) is { Own: true } own ? own : new KeptField();
            return known;
        }

        bool IsOwnCollider(ISymbol symbol) => KeptColliderOf(symbol)?.Own == true;

        bool IsColliderReferenceField(ISymbol symbol) => KeptColliderOf(symbol) is KeptField { Own: false };

        // Each line that keeps the object's own collider in its field, with the test that guards it: nothing to do in
        // the simulation (Facts.Consumed), and nothing of the class's read or written in it (KeptLines)
        void OwnColliders(Facts f)
        {
            if (f.Identity == null)
                return;
            foreach (var node in Seen(f))
                if (node is ExpressionStatementSyntax line && Strip(line.Expression) is AssignmentExpressionSyntax set
                    && f.Model.GetSymbolInfo(Strip(set.Left)).Symbol is IFieldSymbol field
                    && IsOwnCollider(field))
                {
                    var whole = KeepingStatement(line);
                    f.Consumed.Add(whole);
                    f.KeptLines.Add(whole);
                }
                // (`void Begin() => box = GetComponent<BoxCollider>();`)
                else if (node is ArrowExpressionClauseSyntax { Parent: MethodDeclarationSyntax } arrow && Strip(arrow.Expression) is AssignmentExpressionSyntax given
                    && IsStatementOfItsOwn(given) && f.Model.GetSymbolInfo(Strip(given.Left)).Symbol is IFieldSymbol kept && IsOwnCollider(kept))
                {
                    f.Consumed.Add(arrow);
                    f.KeptLines.Add(arrow);
                }
        }

        // A use of a field that keeps the object's own collider, which asks the World for the entity's shapes: no field
        // of the class's (Identity.Facts, Member). True for that, and for the line that keeps it
        bool KeptColliderUse(Facts f, ExpressionSyntax node, ISymbol symbol)
        {
            if (!IsOwnCollider(symbol))
                return false;
            if (!node.Ancestors().Any(f.KeptLines.Contains))
                Asks(f, Access.Read);
            return true;
        }

        // `col`, a field that keeps the object's own collider: its GetComponent there. Null for any other name
        string OwnColliderName(IdentifierNameSyntax id, ISymbol symbol)
        {
            if (!IsOwnCollider(symbol))
                return null;
            var kind = ((IFieldSymbol)symbol).Type;
            string type = kind.Name;
            if (IsWritten(id))
                return RefuseAt(id, "PCS0533", $"Set `{id}` in its own statement: `{id} = GetComponent<{type}>();`. Or use `GetComponent<{type}>()` here.");
            string find = IsCollider2D(kind) ? Collider2DOf(kind) : IsShapeCollider(kind) ? UnityColliderOf(type) : null;
            return find == null ? OwnEntity(id) : find + "(" + TheWorld(id) + ", " + OwnEntity(id) + ")";
        }

        // ---- What a method's facts take of it ----

        // GetComponent<Collider2D>() and <Collider>() of any object ask the World. True where the call is one
        bool Collider2DAsked(Facts f, IMethodSymbol method)
        {
            var api = ApiOf(method);
            if (api != Api.GetComponent && api != Api.HasComponent && api != Api.TryGetComponent || method.TypeArguments.Length != 1 || !IsCollider2D(method.TypeArguments[0]) && !IsShapeCollider(method.TypeArguments[0]))
                return false;
            Asks(f, Access.Read);
            return true;
        }

        // `collider.enabled` or `isTrigger` read asks the World, set changes it: the method then runs before Box2D's step,
        // and its class needs its object's CollisionFilter (Collider2DNeeds), or every collider one. `friction` and `bounciness` read ask it. True for those members
        bool Collider2DFacts(Facts f, ExpressionSyntax node)
        {
            if (Collider2DShapeFacts(f, node))
                return true;
            if (!(node is MemberAccessExpressionSyntax m) || !IsCollider2DEnabled(m, f.Model) && Collider2DShapedMember(m, f.Model) == null)
                return false;
            bool set = IsWritten(m);
            Asks(f, set ? Access.Write : Access.Read);
            // Another's, any object's: the game says it (Unity.Physics.Colliders). What is asked of a shape is of one collider's
            if (set)
                f.Switches2D |= PartNeeds(f, m.Expression, "switchesEveryCollider2D");
            else if (Collider2DShapedMember(m, f.Model) != null)
                everyBody.Add("collidersApart2D");
            return true;
        }

        // What a class's object needs for its code beside its components (identities.json's `requires`): its
        // CollisionFilter, where its code or the code of a class above it turns its own collider or makes it a trigger
        IEnumerable<string> Collider2DNeeds(INamedTypeSymbol identity)
        {
            bool switches = false, shapes = false, platforms = false, sizes3D = false, sizes2D = false;
            for (var t = identity; t != null && IsIdentity(t); t = t.BaseType)
            {
                switches |= facts.Values.Any(f => f.Switches2D && Same(f.Identity, t));
                shapes |= facts.Values.Any(f => f.Shapes2D && Same(f.Identity, t));
                platforms |= facts.Values.Any(f => f.Platforms2D && Same(f.Identity, t));
                sizes3D |= facts.Values.Any(f => f.Sizes3D && Same(f.Identity, t));
                sizes2D |= facts.Values.Any(f => f.Sizes2D && Same(f.Identity, t));
            }
            // ...and its UnityCollider2DShape where it moves its collider or gives it a material (Unity.Physics2D.Materials)
            var needs = new List<string>();
            if (switches)
                needs.Add(Collider2DFilter);
            if (shapes)
                needs.Add(Collider2DShapeNeed);
            // ...and its UnityPlatformEffector2D where it turns its PlatformEffector2D or reads its offset (Unity.Physics2D.Platform)
            if (platforms)
                needs.Add(PlatformNeed);
            // ...and its collider's size, in 3D or 2D, where it reads or sets it (Unity.Physics.Sizes)
            if (sizes3D)
                needs.Add(ColliderSizeNeed);
            if (sizes2D)
                needs.Add(Collider2DSizeNeed);
            return needs;
        }

        // ---- Helpers, written once into the output ----

        // The helper that finds the first collider of a type on an object: any (Collider2DOn), or one of a kind, which its
        // mark says, as the Box2D package's shapes tell a polygon's pieces from no edge's
        string Collider2DOf(ITypeSymbol type)
        {
            if (IsCollider2DItself(type) || !Collider2DKinds.TryGetValue(type.Name, out int kind))
                return Collider2DOn();
            UnityColliderPart();
            Use("UnityCollider2DKind",
                "// Which of Unity's kinds of Collider2D an entity's shape is, or is the first of: " + string.Join(", ", Collider2DKinds.Select(k => k.Value + " " + k.Key)) + "\n" +
                "component UnityCollider2DKind\n" +
                "{\n" +
                "    int kind;\n" +
                "}\n");
            return Use("Unity" + type.Name + "Of", said: "GetComponent<" + type.Name + ">()", code:
                "// Unity's GetComponent<" + type.Name + ">() of an object: its entity where its first collider is one, the first part of\n" +
                "// it that is, or none\n" +
                "Entity Unity" + type.Name + "Of(World world, Entity entity)\n" +
                "{\n" +
                "    if (world.TryGet<UnityCollider2DKind>(entity, out var own) && own.kind == " + kind + ") return entity;\n" +
                "    Entity none = default;\n" +
                "    for (mut var at = world.FirstChild(entity); at != none; at = world.NextSibling(at))\n" +
                "    {\n" +
                "        if (world.Has<UnityColliderPart>(at) && world.TryGet<UnityCollider2DKind>(at, out var part) && part.kind == " + kind + ") return at;\n" +
                "    }\n" +
                "    return none;\n" +
                "}\n");
        }

        // (the build's numbers: unity_physics2d.inc, physics2d_kind)
        static readonly Dictionary<string, int> Collider2DKinds = new Dictionary<string, int>(StringComparer.Ordinal)
        {
            ["BoxCollider2D"] = 1, ["CircleCollider2D"] = 2, ["CapsuleCollider2D"] = 3, ["PolygonCollider2D"] = 4, ["EdgeCollider2D"] = 5,
            ["TilemapCollider2D"] = 6, ["CompositeCollider2D"] = 7, ["CustomCollider2D"] = 8,
        };

        string Collider2DOn() => Use("UnityCollider2DOn", said: "GetComponent<Collider2D>()", code:
            "// Unity's GetComponent<Collider2D>(): the entity, where it has a shape of the Box2D package's (its colliders'), or none\n" +
            "Entity UnityCollider2DOn(World world, Entity entity)\n" +
            "{\n" +
            "    if (world.Has<Box2D.Box>(entity) || world.Has<Box2D.Circle>(entity) || world.Has<Box2D.Capsule>(entity) ||\n" +
            "        world.Has<Box2D.Polygon>(entity) || world.Has<Box2D.Segment>(entity) || world.Has<Box2D.Chain>(entity))\n" +
            "    {\n" +
            "        return entity;\n" +
            "    }\n" +
            OfShape2D("Pieces", "    if (world.Has<Box2D.Pieces>(entity)) return entity;\n") +
            "    return default;\n" +
            "}\n");

        string Collider2DEnabled()
        {
            Collider2DOn();
            return Use("UnityCollider2DEnabled", said: "Collider2D.enabled", code:
                "// Unity's Collider2D.enabled: whether the collider is on (Box2D.CollisionFilter.off); none's is false\n" +
                "bool UnityCollider2DEnabled(World world, Entity collider)\n" +
                "{\n" +
                "    Expected(collider);\n" +
                "    if (world.TryGet<Box2D.CollisionFilter>(collider, out var filter))\n" +
                "    {\n" +
                "        return !filter.off;\n" +
                "    }\n" +
                "    return UnityCollider2DOn(world, collider) != default;\n" +
                "}\n");
        }

        string Collider2DSwitchHelper() => EachColliderShape("UnityCollider2DSwitch", "Collider2D.enabled",
            "// Unity's Collider2D.enabled set: off, the collider meets nothing and no query finds it; on, it meets what its\n" +
            "// filter says again, which the build gives it (Box2D.CollisionFilter.off)\n",
            "bool on", "on",
            "    world.Edit<Box2D.CollisionFilter>(collider, filter)\n" +
            "    {\n" +
            "        filter.off = !on;\n" +
            "    }\n");

        // The Box2D package's shapes a Unity collider is baked as, in the order a read of one asks them (unity_physics2d.inc):
        // a Chain is none of Unity's, and has no `sensor`
        static readonly string[] Shapes2DBaked = { "Box", "Circle", "Capsule", "Polygon", "Segment", "Pieces" };

        // `code` where that's `shape`'s: the match has a Pieces only where it has Tilemaps, whose tiles' shapes that is
        static string OfShape2D(string shape, string code) => shape == "Pieces" ? "#if PACKAGE_TILES\n" + code + "#endif\n" : code;

        // A read of a collider's shape: `isTrigger`, `friction` or `bounciness`
        string Collider2DShapedHelper(string member)
        {
            string name = Collider2DShaped[member];
            Said(name, "Collider2D." + member);
            var (type, field, doc) = member == "isTrigger" ? ("bool", "sensor", "// Unity's Collider2D.isTrigger: whether the collider is a trigger, its shape a sensor of the Box2D package's; none's\n// is false\n")
                : member == "friction" ? ("float", "friction", "// Unity's Collider2D.friction: the friction its shape meets others with, as the build baked it from its Physics Material\n// 2D, its Rigidbody2D's or Unity's default; none's is 0\n")
                : ("float", "bounce", "// Unity's Collider2D.bounciness: the bounciness its shape meets others with, as the build baked it from its Physics\n// Material 2D, its Rigidbody2D's or Unity's default; none's is 0\n");
            var text = new System.Text.StringBuilder(doc);
            text.Append(type).Append(' ').Append(name).Append("(World world, Entity collider)\n{\n    Expected(collider);\n");
            foreach (var shape in Shapes2DBaked)
                text.Append(OfShape2D(shape, "    if (world.Has<Box2D." + shape + ">(collider)) return world.Get<Box2D." + shape + ">(collider)." + field + ";\n"));
            text.Append("    return ").Append(type == "bool" ? "false" : "0").Append(";\n}\n");
            return Use(name, text.ToString());
        }

        // `collider.isTrigger = trigger;`
        string Collider2DTriggerHelper()
        {
            var text = new System.Text.StringBuilder();
            foreach (var shape in Shapes2DBaked)
                text.Append(OfShape2D(shape, "    if (world.Has<Box2D." + shape + ">(collider))\n    {\n        world.Edit<Box2D." + shape +
                    ">(collider, shape)\n        {\n            shape.sensor = trigger;\n        }\n    }\n"));
            return EachColliderShape("UnityCollider2DTrigger", "Collider2D.isTrigger",
                "// Unity's Collider2D.isTrigger set: a trigger's shape is a sensor, which bodies pass through and which hears what\n" +
                "// comes in and goes out; else it's solid. The package makes the shape again, and a touch goes on through it as\n" +
                "// Unity's does: nothing is said at the switch, and its end is said as the new kind's.\n",
                "bool trigger", "trigger", text.ToString());
        }
    }
}
