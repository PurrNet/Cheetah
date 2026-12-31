// A body (the package's PurrRigidbody) the simulation's code keeps or is handed: a field, a local, a parameter, what
// another object or a collider is asked for. One a class keeps from its own object (`rb = GetComponent<PurrRigidbody>();`,
// in Awake or anywhere, and no other assignment) is the entity's own body: every use of the field is what
// `GetComponent<PurrRigidbody>()` would be there, handed to the method as a component is, and the field keeps nothing.
// Any other is a reference to the entity that has the body, an `Entity<Box3D.Body>`: a field the bake fills from the
// Inspector as it fills the other references, `x.GetComponent<PurrRigidbody>()` (of what touched,
// `collision.gameObject`; of what a ray met, `hit.transform`) and a collider's `GetComponentInParent<PurrRigidbody>()`
// the entity of that body, or none where it is scenery (whose body doesn't move, and which has no body in Unity). Its
// members are read through the World and changed in an Edit, as another entity's components are (Identity.References),
// and a test against null asks whether there is such an entity. The members of Unity's that hand back Unity's own
// Rigidbody (`collision.rigidbody`, `hit.rigidbody`, `other.attachedRigidbody`) are refused with those lines
// (Unity.Physics.Own).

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
        // The types of the bodies the code keeps and reaches as above, each its package's Body (ComponentName):
        // PurrRigidbody2D's member lowering asks BodyHeld where it asks BoundOf (Rigidbody2DOn, as RigidbodyOn does), and
        // its own members and helpers are Unity.Physics2D.Kept's. A PurrWheelCollider, a PurrAnimator, an engine's agent and a
        // CharacterController (Unity's or PurrCharacterController) are kept and reached the same way.
        static bool IsKeptBody(ITypeSymbol type) => IsMovedBody(type) || IsKeptAlone(type);

        // ...those of them that an entity has or hasn't, as it has an identity's class
        static bool IsKeptAlone(ITypeSymbol type) => IsWheel(type) || IsCar(type) || IsPurrAnimator(type) || IsCharacterController(type) || IsAgent(type);

        // What a message calls one
        static string KeptNoun(ITypeSymbol type) => IsWheel(type) ? "wheel" : IsCar(type) ? "car" : IsPurrAnimator(type) ? "animator" : IsCharacterController(type) || IsController2D(type) ? "character" : IsNavMeshObstacle(type) ? "obstacle" : IsLink(type) ? "link" : IsTilemap(type) ? "tilemap" : IsTiles(type) ? "grid" : IsAgent(type) ? "agent" : "body";

        // ...and the bodies among them, each asked for whether it moves (OtherBody): a wheel is there or it isn't, as an
        // identity is (Unity.Physics.Wheels)
        static bool IsMovedBody(ITypeSymbol type) => IsRigidbody(type) || IsRigidbody2D(type);

        // ---- A field a class keeps its own object's body in ----

        // What a field of an identity typed as a body is: the entity's own body, a reference, or refused with why
        sealed class KeptField
        {
            public bool Own;
            public string Refused;
        }

        readonly Dictionary<ISymbol, KeptField> keptFields = new Dictionary<ISymbol, KeptField>(SymbolEqualityComparer.Default);

        // A field is the entity's own body where every assignment the game's code makes to it is the class's own
        // object's GetComponent of it (anywhere: `rb = GetComponent<Rigidbody>();` in Awake, `if (rb == null) rb = ...`,
        // `rb ??= ...`), so it is that body or none, as a camera field only ever given `Camera.main` is that camera
        // (Identity.Screen, CameraFieldMain). One Unity's Inspector shows (public, [SerializeField]) may be given another
        // object's body there, which the code keeps unless its class's Awake or Start gives the field GetComponent as a
        // statement of its own: such a field is refused where the simulation's code names it, with what to write. A
        // field given anything else, handed on to be set, given a value where it's declared, or given nothing by the
        // code is a reference.
        bool IsOwnBody(ISymbol symbol) => KeptFieldOf(symbol)?.Own == true;

        string OwnBodyRefused(ISymbol symbol) => KeptFieldOf(symbol)?.Refused;

        KeptField KeptFieldOf(ISymbol symbol)
        {
            if (!(symbol is IFieldSymbol field) || field.IsStatic || !IsKeptBody(field.Type) || !IsIdentity(field.ContainingType))
                return null;
            field = field.OriginalDefinition;
            if (!keptFields.TryGetValue(field, out var known))
                keptFields[field] = known = KeptFieldNew(field);
            return known;
        }

        KeptField KeptFieldNew(IFieldSymbol field)
        {
            var reference = new KeptField();
            foreach (var declared in field.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<VariableDeclaratorSyntax>())
                if (declared.Initializer != null)
                    return reference;
            bool any = false, replaced = false; // An Inspector's body is replaced before the object's first frame
            foreach (var m in GameTreesOf(field).Select(ModelOf))
            {
                foreach (var name in m.Named(field.Name).OfType<IdentifierNameSyntax>())
                {
                    if (!Same(m.GetSymbolInfo(name).Symbol, field))
                        continue;
                    ExpressionSyntax place = name.Parent is MemberAccessExpressionSyntax through && through.Name == name ? through : (ExpressionSyntax)name;
                    var at = Up(place);
                    if (at is ArgumentSyntax argument && !argument.RefKindKeyword.IsKind(SyntaxKind.None) && !argument.RefKindKeyword.IsKind(SyntaxKind.InKeyword))
                        return reference;
                    if (!(at is AssignmentExpressionSyntax set) || Strip(set.Left) != place)
                        continue;
                    // Of this object (`rb`, `this.rb`) in the class's own code or a class's under it, its own GetComponent
                    bool mine = place is IdentifierNameSyntax || place is MemberAccessExpressionSyntax own && (Strip(own.Expression) is ThisExpressionSyntax || Strip(own.Expression) is BaseExpressionSyntax);
                    var inside = place.Ancestors().OfType<TypeDeclarationSyntax>().FirstOrDefault();
                    mine &= inside != null && m.GetDeclaredSymbol(inside) is INamedTypeSymbol owner && InheritsOrIs(owner, field.ContainingType);
                    if (!mine || !(set.IsKind(SyntaxKind.SimpleAssignmentExpression) || set.IsKind(SyntaxKind.CoalesceAssignmentExpression)) || !IsOwnGetComponent(set.Right, field.Type, m))
                        return reference;
                    any = true;
                    if (set.IsKind(SyntaxKind.SimpleAssignmentExpression) && StartGives(set, field, m))
                        replaced = true;
                }
            }
            if (!any)
                return reference;
            string type = field.Type.Name;
            if (Serialized(field, null) && !replaced)
                return new KeptField
                {
                    Refused = $"`{field.Name}` may be another object's {type}, because the Inspector can set it. Make it private or [NonSerialized], or set it in `Awake`, in its own statement: `{field.Name} = GetComponent<{type}>();`.",
                };
            return new KeptField { Own = true };
        }

        static bool InheritsOrIs(INamedTypeSymbol type, INamedTypeSymbol of)
        {
            for (var t = type; t != null; t = t.BaseType)
                if (SymbolEqualityComparer.Default.Equals(t.OriginalDefinition, of.OriginalDefinition))
                    return true;
            return false;
        }

        // `GetComponent<Rigidbody>()` of the code's own object: named alone, or through `this`, `gameObject` or
        // `transform` of it
        static bool IsOwnGetComponent(ExpressionSyntax e, ITypeSymbol type, CachedModel m)
        {
            if (!(Strip(e) is InvocationExpressionSyntax call) || !(m.GetSymbolInfo(call).Symbol is IMethodSymbol get)
                || get.TypeArguments.Length != 1 || !SymbolEqualityComparer.Default.Equals(get.TypeArguments[0], type))
                return false;
            bool isGodotPart = IsGodot(get.ContainingType) && (get.Name == "GetNode" || get.Name == "GetNodeOrNull") && (IsPurrAnimator(type) || IsAgent(type)); // A child node that is a part of its entity
            if (ApiOf(get) != Api.GetComponent && !isGodotPart)
                return false;
            for (var receiver = ReceiverOf(call); receiver != null;)
            {
                receiver = Strip(receiver);
                if (receiver is ThisExpressionSyntax || receiver is BaseExpressionSyntax)
                    return true;
                if (isGodotPart || !(m.GetSymbolInfo(receiver).Symbol is IPropertySymbol p) || !IsUnity(p.ContainingType) || p.Name != "gameObject" && p.Name != "transform")
                    return false;
                receiver = ReceiverOf(receiver);
            }
            return true;
        }

        // The line that keeps the body in its field, `rb = GetComponent<Rigidbody>();`: nothing to do in the simulation
        bool KeepsOwnBody(StatementSyntax statement, CachedModel m) =>
            statement is ExpressionStatementSyntax line && Strip(line.Expression) is AssignmentExpressionSyntax set
            && m.GetSymbolInfo(Strip(set.Left)).Symbol is IFieldSymbol field && IsOwnBody(field);

        // ...with the test that guards it and nothing else, `if (rb == null) rb = GetComponent<Rigidbody>();`
        static StatementSyntax KeepingStatement(StatementSyntax keeps)
        {
            for (StatementSyntax at = keeps; ;)
            {
                if (at.Parent is BlockSyntax block && block.Statements.Count == 1 && block.Parent is IfStatementSyntax)
                    at = block;
                else if (at.Parent is IfStatementSyntax test && test.Statement == at && test.Else == null)
                    at = test;
                else
                    return at;
            }
        }

        // Each use of such a field in a method's code: the component, as GetComponent<Rigidbody>() there would be, the
        // method handed it under the field's name; each line that keeps it, nothing (Facts.Consumed)
        void OwnBodies(Facts f)
        {
            if (f.Identity == null)
                return;
            foreach (var node in Seen(f))
            {
                if (node is StatementSyntax statement && KeepsOwnBody(statement, f.Model))
                {
                    var whole = KeepingStatement(statement);
                    f.Consumed.Add(whole);
                    f.KeptLines.Add(whole);
                    continue;
                }
                if (node is ArrowExpressionClauseSyntax arrow && arrow.Parent is MethodDeclarationSyntax
                    && Strip(arrow.Expression) is AssignmentExpressionSyntax keptSet
                    && f.Model.GetSymbolInfo(Strip(keptSet.Left)).Symbol is IFieldSymbol keptField && IsOwnBody(keptField))
                {
                    f.Consumed.Add(arrow);
                    f.KeptLines.Add(arrow);
                    continue;
                }
                ExpressionSyntax use = node is IdentifierNameSyntax id && !(id.Parent is MemberAccessExpressionSyntax named && named.Name == id) ? id
                    : node is MemberAccessExpressionSyntax access && (Strip(access.Expression) is ThisExpressionSyntax || Strip(access.Expression) is BaseExpressionSyntax) ? access : null;
                if (use == null || KeptBodyUse(f, use) || !(f.Model.GetSymbolInfo(use).Symbol is IFieldSymbol field) || !IsOwnBody(field))
                    continue;
                // `rb = ...` elsewhere than a line of its own: refused where it's written (KeptBodyAssigned)
                if (Up(use) is AssignmentExpressionSyntax set && Strip(set.Left) == use)
                    continue;
                var bound = f.Bind((INamedTypeSymbol)field.Type, true, use, f.Method);
                f.Inline[use] = bound;
                f.KeptNames[bound] = field.Name;
            }
        }

        // A use of a field that keeps the entity's own body, or the line that keeps it: what the facts of the
        // component, and not of the class's field, are taken from (Identity.Facts, Member and Written)
        static bool KeptBodyUse(Facts f, ExpressionSyntax e) =>
            !(e is InvocationExpressionSyntax) && f.Inline.ContainsKey(e) || f.KeptLines.Count > 0 && e.Ancestors().Any(f.KeptLines.Contains);

        // `rb = GetComponent<Rigidbody>()` inside a larger expression, of a field that keeps the entity's own body
        string KeptBodyAssigned(AssignmentExpressionSyntax a)
        {
            if (code == null || !(model.GetSymbolInfo(Strip(a.Left)).Symbol is IFieldSymbol field) || !IsOwnBody(field))
                return null;
            return RefuseAt(a, "PCS0533", $"Set `{field.Name}` in its own statement: `{field.Name} = GetComponent<{field.Type.Name}>();`. Or use `GetComponent<{field.Type.Name}>()` here.");
        }

        // ---- A field that is a reference to another entity's body ----

        // The fields of identities typed as a body that are no own body and that a line of the simulation's names:
        // each the simulation's, an `Entity<Box3D.Body>` the bake fills (Identity.Objects decides which, as it does
        // for a GameObject or a Transform)
        readonly HashSet<ISymbol> bodyFields = new HashSet<ISymbol>(SymbolEqualityComparer.Default);

        bool IsBodyReferenceField(ISymbol member, ITypeSymbol type) => IsKeptBody(type) && KeptFieldOf(member) is KeptField kept && !kept.Own && kept.Refused == null;

        // ...and a list or an array of bodies (`List<Rigidbody> bodies`, `Rigidbody[] wheels`): each element a reference,
        // the field a `List<Entity<Box3D.Body>>` of the simulation's, which code fills (one the Inspector shows is described
        // to the bake as a list of references, not yet run in Unity);
        // so one of colliders (`Collider[] doors`), each the entity of one, unless a NonAlloc query fills it (.Buffers)
        static bool HoldsKeptBodies(ITypeSymbol type) => type switch
        {
            IArrayTypeSymbol array => array.Rank == 1 && (IsKeptBody(array.ElementType) || IsColliderPart(array.ElementType)),
            INamedTypeSymbol named => IsCollection(named, "List") && (IsKeptBody(named.TypeArguments[0]) || IsColliderPart(named.TypeArguments[0])),
            _ => false,
        };

        // A search of the scene for its Rigidbodies (`FindObjectsOfType<Rigidbody>()`, `FindObjectOfType<Rigidbody>()`
        // and their newer names): the query of the entities that have a Box3D.Body, whose rows the search's function
        // reads to leave scenery out (a static body, which has no Rigidbody in Unity), each found a reference. It is a
        // value, a list made where it's asked for, and a loop over it goes over the list: not the rows themselves, as a
        // loop over FindObjectsOfType<Enemy>() does, whose rows are the class's own (Identity.Tags, SearchCall)
        static bool IsBodySearch(IMethodSymbol method) =>
            SearchOf(method) is Search search && (search == Search.All || search == Search.First) && method.TypeArguments.Length == 1
            && (IsRigidbody(method.TypeArguments[0]) || IsKeptAlone(method.TypeArguments[0]));

        // Such a search's value: every body that moves, in the order the simulation keeps its entities (a list made
        // where it's asked for), the first (none where there's none), or how many there are (`.Length`, no list made)
        string BodySearch(FoundQuery query, bool first, bool counted, SyntaxNode at)
        {
            string rows = "query (" + QueryComponent(query) + " " + query.Binding + ") rows";
            string moves = "row." + query.Binding + ".type != Box3D.BodyType.Static";
            string entity = SearchEntity(query, at);
            string label = QueryHelper(query) + InactiveLabel(query);
            string name = (counted ? "CountOf" : first ? "FirstOf" : "AllOf") + label;
            if (first)
                Said(name, at.ToString());
            if (IsKeptAlone(query.Type))
                return KeptAloneSearch(query, name, entity, first, counted);
            helpers[name] = counted
                ? "// Unity's FindObjectsOfType<Rigidbody>().Length: how many entities have a body that moves (scenery, a static body, has\n" +
                  "// no Rigidbody in Unity)\n" +
                  $"int {name}({rows})\n" +
                  "{\n" +
                  "    mut var count = 0;\n" +
                  "    foreach (var row in rows)\n" +
                  $"        if ({moves}) count += 1;\n" +
                  "    return count;\n" +
                  "}\n"
                : first
                ? "// Unity's FindObjectOfType<Rigidbody>(): the first entity whose body moves, in the order the simulation keeps its\n" +
                  "// entities; none where there is none\n" +
                  $"{entity} {name}({rows})\n" +
                  "{\n" +
                  $"    mut {entity} found = default;\n" +
                  "    foreach (var row in rows)\n" +
                  "    {\n" +
                  $"        if (row.{query.Binding}.type == Box3D.BodyType.Static) continue;\n" +
                  "        found = row.entity;\n" +
                  "        break;\n" +
                  "    }\n" +
                  "    return found;\n" +
                  "}\n"
                : "// Unity's FindObjectsOfType<Rigidbody>(): every entity whose body moves (scenery, a static body, has no Rigidbody in\n" +
                  "// Unity), in the order the simulation keeps its entities: a list made where it is asked for\n" +
                  $"List<{entity}> {name}({rows})\n" +
                  "{\n" +
                  $"    mut List<{entity}> found = [];\n" +
                  "    foreach (var row in rows)\n" +
                  $"        if ({moves}) found.Add(row.entity);\n" +
                  "    return found;\n" +
                  "}\n";
            return name + "(" + query.Name + ")";
        }

        // ---- Another entity's body ----

        // What a change of a body as the tick started (`target.Previous().mass = 2`) is told: the same change of the
        // body as it is now, which is a PurrRigidbody's or a PurrRigidbody2D's
        static string BodyBefore(ExpressionSyntax receiver, SyntaxNode at, string what = "body")
        {
            string now = Strip(receiver).ToString().Replace(".Previous()", "");
            var call = at as InvocationExpressionSyntax ?? (at.Parent is InvocationExpressionSyntax up && up.Expression == at ? up : null);
            string fix = call?.Expression is MemberAccessExpressionSyntax called ? $"Call `{now}.{called.Name}(...)`."
                : at is MemberAccessExpressionSyntax member ? $"Write to `{now}.{member.Name}`."
                : $"Change `{now}`.";
            return $"`{receiver}` is the {what} from the start of the tick, which can't be changed. {fix}";
        }

        // The Body a Rigidbody the code doesn't own names: the name an Edit's block has it under, or a copy read
        // through the World. A change outside an Edit is refused, as a change of another entity's field there is
        // (HeldField): one through a reference is a statement of its own. Null for one that is no reference, and for one
        // refused, which `refused` says.
        string BodyHeld(ExpressionSyntax receiver, SyntaxNode at, bool changes, out bool refused)
        {
            refused = false;
            if (code == null || receiver == null || !(HeldOf(receiver, code) is Held held) || !IsKeptBody(held.Type))
                return null;
            // The code's own, looked up where it's tested (`if (TryGetComponent(out PurrRigidbody rb)) rb.mass = 2;`): the
            // name its test has it under, a copy of it or an Edit's (Identity.Facts, Lookups)
            if (held.Kind == Hold.Lookup)
                return ComponentText(held, receiver);
            // ...or where a `?.` asks whether there is one (`GetComponent<PurrRigidbody>()?.mass ?? 0`): read through the World
            if (held.Kind == Hold.Own && held.Bound == null && !changes)
                return code.WorldName + ".Get<" + ComponentName(held.Type) + ">(" + OwnEntity(at) + ")";
            if (held.Kind != Hold.Reference)
                return null;
            var edit = EditingOf(held);
            if (changes && edit == null)
            {
                refused = true;
                RefuseAt(at, "PCS0528", held.Previous
                    ? BodyBefore(receiver, at, KeptNoun(held.Type))
                    : $"Change another entity's {held.Type.Name} in its own statement. Put the value in a local first.");
                return null;
            }
            return ReferenceComponent(held, at); // (at the member, which is where a `?.` or a test is seen from)
        }

        // Whether a call of a Rigidbody's changes it, which through a reference is an Edit of its own (WriteOf)
        static bool ChangesBody(IMethodSymbol method) => IsRigidbody(method.ContainingType) && RigidbodyMapped.Contains(method.Name) && !RigidbodyReads.Contains(method.Name)
                                                       && !RigidbodyMoves.Contains(method.Name) || ChangesBody2D(method) || ChangesWheel(method) || ChangesAnimator(method) || ChangesAgent(method);

        // ...and the facts of one: the World it is changed or read through
        void BodyReached(Facts f, InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!IsKeptBody(method.ContainingType) && !IsGridLayout(method.ContainingType) || BoundOf(ReceiverOf(call), f) != null || !(HeldOf(ReceiverOf(call), f) is Held held))
                return;
            // (one looked up is read wherever it's named: LookupsRead)
            if (held.Kind == Hold.Lookup && ChangesBody(method))
                f.Lookups[held.Variable].Written = true;
            if (held.Kind != Hold.Reference)
                return;
            Reached(f, held, ChangesBody(method) ? Access.Write : Access.Read);
        }

        // `collision.body`, which Unity types as a Component and is the Rigidbody of what touched: Unity's own, refused
        // with the line that gives the match's (Unity.Physics.Own, which refuses the members typed as a body before they
        // come here: `collision.rigidbody`, `hit.rigidbody`, `other.attachedRigidbody`). Null for any other member.
        string BodyMember(MemberAccessExpressionSyntax m, ISymbol symbol) =>
            symbol.Name == "body" && IsCollision(symbol.ContainingType) && UnitysOwnMember(m, symbol) is string handed ? OwnRefused(m, "PCS0533", handed) : null;

        // `x.GetComponent<PurrRigidbody>()` of another entity: that entity, where its body is one that moves
        string OtherBody(SyntaxNode at, ITypeSymbol type, string entity, bool previous = false) => BodyAsked(type, previous) + "(" + TheWorld(at) + ", " + entity + ")";

        // `other.TryGetComponent(out PurrRigidbody body)`: whether it has one, and the local that is its reference, looked up
        // once. The local is as `var body = other.GetComponent<PurrRigidbody>();` is
        string TriedBody(InvocationExpressionSyntax call, ITypeSymbol type, string entity, string world, bool previous)
        {
            var given = call.ArgumentList.Arguments.Last();
            if (GivesNothing(given))
                return world + (previous ? ".HasPrevious<" : ".Has<") + ComponentName(type) + ">(" + OtherBody(call, type, entity, previous) + ")";
            if (!(given.Expression is DeclarationExpressionSyntax))
                return RefuseAt(call, "PCS0504", $"Declare the body in the call: `TryGetComponent(out {type.Name} body)`");
            string on = BodyAsked(type, previous), component = ComponentName(type), unity = PhysicsName(type), name = "Unity" + unity + "Tried" + (previous ? "Before" : "");
            Use(name,
                $"// Unity's TryGetComponent(out {unity} body) of an object: whether it has a body {on} finds, and that body.\n" +
                $"bool {name}(World world, Entity entity, out Entity<{component}> body)\n" +
                "{\n" +
                $"    body = {on}(world, entity);\n" +
                "    return body != default;\n" +
                "}\n");
            return name + "(" + world + ", " + entity + ", " + Argument(given) + ")";
        }

        // `other.GetComponentInParent<PurrRigidbody>()` of a collider, and `<PurrRigidbody2D>()` of a 2D one: the body
        // the collider is on, as Unity's `attachedRigidbody` is of Unity's; and of a wheel, the body it holds up
        static bool IsColliderBody(IMethodSymbol method, ITypeSymbol receiver) =>
            method.Name == "GetComponentInParent" && method.TypeArguments.Length == 1 && method.Parameters.Length == 0 && receiver != null
            && (IsRigidbody(method.TypeArguments[0]) && (IsCollider(receiver) || IsWheel(receiver)) || IsRigidbody2D(method.TypeArguments[0]) && IsCollider2D(receiver));

        // ...the entity of that body: the collider's own, or the body's for a part (a collider on an object under the
        // body's); none where it is scenery. Null for any other call
        string ColliderBody(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var receiver = ReceiverOf(call);
            if (receiver == null || !IsColliderBody(method, model.GetTypeInfo(receiver).Type))
                return null;
            if (code == null)
                return RefuseAt(call, "PCS0521", $"`{call}` can't run here. Call it inside a method, not in a property, operator or constant.");
            var type = method.TypeArguments[0];
            if (IsWheel(model.GetTypeInfo(receiver).Type))
                return BodyOfCollider(type) + "(" + code.WorldName + ", " + WheelEntity(receiver) + ")";
            return (IsRigidbody2D(type) ? Rigidbody2DOfCollider(type) : BodyOfCollider(type)) + "(" + code.WorldName + ", " + Operand(receiver) + ")";
        }

        // ...whose facts are a read of the World
        bool ColliderBodyAsked(Facts f, InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var receiver = ReceiverOf(call);
            if (receiver == null || !IsColliderBody(method, f.Model.GetTypeInfo(receiver).Type))
                return false;
            Raise(ref f.World, Access.Read);
            f.Entity |= BoundOf(receiver, f) != null;
            return true;
        }

        // ---- Helpers, written once into the output ----

        // ...as the tick started, for `target.Previous().GetComponent<PurrRigidbody>()`, or now
        string BodyAsked(ITypeSymbol type, bool previous)
        {
            string on = BodyOf(type);
            if (!previous)
                return on;
            string component = ComponentName(type), before = on + "Before";
            bool flat = IsRigidbody2D(type);
            return Use(before,
                $"// ...as the tick started\n" +
                $"Entity<{component}> {before}(World world, Entity entity)\n" +
                "{\n" +
                $"    if (world.TryGetPrevious<{component}>(entity, out var body) && " +
                (flat ? "(body.type != Box2D.BodyType.Static || world.HasPrevious<Box2D.OwnBody>(entity))" : "body.type != Box3D.BodyType.Static && !world.HasPrevious<Box3D.CharacterController>(entity)") + ")\n" +
                $"        return Entity<{component}>(entity);\n" +
                "    return default;\n" +
                "}\n");
        }

        string BodyOf(ITypeSymbol type) => IsRigidbody2D(type) ? Rigidbody2DOf(type) : Use("UnityRigidbodyOn", said: "GetComponent<Purr" + PhysicsName(type) + ">()", code:
            "// Unity's GetComponent<Rigidbody>() of an object: its entity, where it has a body that moves (dynamic or kinematic,\n" +
            "// as a Rigidbody is), and none where it has none, is scenery or is a character (a CharacterController's own body).\n" +
            "Entity<Box3D.Body> UnityRigidbodyOn(World world, Entity entity)\n" +
            "{\n" +
            "    if (world.TryGet<Box3D.Body>(entity, out var body) && body.type != Box3D.BodyType.Static && !world.Has<Box3D.CharacterController>(entity))\n" +
            "        return Entity<Box3D.Body>(entity);\n" +
            "    return default;\n" +
            "}\n");

        // `GetComponentInParent<PurrRigidbody>()` of any other object: the nearest body that moves, from it up its parents
        // (Identity.Entities, InParent)
        string BodyAbove(ITypeSymbol type)
        {
            string on = BodyOf(type), component = ComponentName(type), unity = PhysicsName(type), name = "Unity" + unity + "Above";
            return Use(name, said: "GetComponentInParent<Purr" + unity + ">()", code:
                $"// Unity's GetComponentInParent<{unity}>(): the entity of the nearest body that moves, from `from` up its parents;\n" +
                "// none where there is none.\n" +
                $"Entity<{component}> {name}(World world, Entity from)\n" +
                "{\n" +
                "    Entity none = default;\n" +
                "    mut var at = from;\n" +
                $"    while (at != none && {on}(world, at) == default)\n" +
                "        at = world.Parent(at);\n" +
                $"    return Entity<{component}>(at);\n" +
                "}\n");
        }

        string BodyOfCollider(ITypeSymbol type)
        {
            BodyOf(type);
            return Use("UnityRigidbody", said: ".attachedRigidbody", code:
                "// Unity's Rigidbody of a collider (Collider.attachedRigidbody, Collision.rigidbody, RaycastHit.rigidbody): the\n" +
                "// entity of the body the collider is on, its own or, for a part, the body's, where that body moves; none for\n" +
                "// scenery, which has no Rigidbody.\n" +
                "Entity<Box3D.Body> UnityRigidbody(World world, Entity collider)\n" +
                "{\n" +
                "    if (world.TryGet<Box3D.Part>(collider, out var part)) return UnityRigidbodyOn(world, part.of);\n" +
                "    return UnityRigidbodyOn(world, collider);\n" +
                "}\n");
        }
    }
}
