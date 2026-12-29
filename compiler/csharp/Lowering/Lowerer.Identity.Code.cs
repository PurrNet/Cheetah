// What an identity's code says, as Purr: its own fields and the other components of its entity (bindings), tests of
// whether the entity has a component (a lookup through the World where the test isn't the method's filter), `transform`
// (the entity's Purr Transform, member by member), Unity's `Time` (the tick's clock), what it does to its entity
// (AddComponent, RemoveComponent, Destroy) and Unity's own objects, which the simulation's code is refused.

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
        string RefuseAt(SyntaxNode at, string id, string message, string summary = null)
        {
            refusing = true;
            Report(at, id, message, summary);
            refusing = false;
            return "default";
        }

        const string PlainWords = "Use it in a [View] method, an [On<T>, Local] method, or `View(() => ...)`.";

        // ...where the code is a [View, Native], which is this machine's already but compiled with the simulation
        string PlainInstead => code?.Method is IMethodSymbol method && Has(method, "View") && Has(method, "Native")
            ? $"`{method.Name}` is [View, Native], so use it in a plain [View] method instead."
            : PlainWords;

        // The game's plain class a type is or holds (`Shape`, `Queue<Shape>`, `Shape[]`): a class that is no data the
        // simulation keeps as a value (Lowerer.Data.cs says why of each), or an interface, and no object of Unity's. A
        // field of one is no part of the component, as a Unity object is none, and it is said as what it is: plain
        // C#'s own, never "Unity's own". Null for Unity's own objects, what holds one, and what the simulation keeps
        // (a class that is data among it).
        INamedTypeSymbol PlainHeld(ITypeSymbol type)
        {
            if (type == null || IsUnityOwn(type))
                return null;
            switch (type)
            {
                case IArrayTypeSymbol array:
                    return PlainHeld(array.ElementType);
                case INamedTypeSymbol named:
                    return named.TypeArguments.Select(PlainHeld).FirstOrDefault(found => found != null) ?? (IsPlainOwn(named) ? named : null);
            }
            return null;
        }

        // Whose object a field that is no part of the component holds, in a few words
        string OwnObject(ITypeSymbol type) => PlainHeld(type) is INamedTypeSymbol plain
            ? "a plain C# object"
            : (IsGodotHost ? "a Godot object" : "a Unity object");

        // What to do about a thing asked of a plain object where the simulation would read the answer (PCS0542, whose
        // words are Identity.Shown's): it is the game's own class, and no answer of Unity's
        static string PlainObjectAdvice(INamedTypeSymbol plain) => plain.TypeKind == TypeKind.Interface
            ? $"`{plain.Name}` is an interface, so simulated code can't read the object behind it. Keep what it needs in a field of the identity, and read the object from plain C#."
            : ClassRefused(plain) + " Or keep what the simulation needs of it in a field of the identity.";

        // A field set where an identity is made (`new Tower { option = ... }`) that is no part of its component
        string NotMade(string name, ISymbol member)
        {
            var type = member is IFieldSymbol f ? f.Type : (member as IPropertySymbol)?.Type;
            return PlainHeld(type) is INamedTypeSymbol plain
                    ? $"A Spawn can't set `{name}`, which holds {OwnObject(type)}. Set it from plain C#." + (plain.TypeKind == TypeKind.Interface ? "" : " " + ClassRefused(plain))
                    : $"A Spawn can't set `{name}`, which holds {OwnObject(type)}. Set it in the scene, in the prefab or from plain C#.";
        }

        // What to write where the simulation's code reaches a plain object: why its class is no data the simulation
        // keeps (step 3b's words, Lowerer.Data.cs), which says what would make it one
        static string PlainAdvice(INamedTypeSymbol plain) => plain.TypeKind == TypeKind.Interface
            ? PlainWords
            : ClassRefused(plain) + " To keep it as it is, use it in a [View] method or an [On<T>, Local] method.";

        // ---- Names ----

        string IsOwnerRefused(SyntaxNode at) =>
            RefuseAt(at, "PCS0587",
                    "`isOwner` differs between machines, so simulated code can't read it. Check it in a [View] method, or limit a [Command] to the owner with `[WithOwnership]`.");

        // A component looked up, read once something else may have changed it: as the World has it now. Null for any other
        string LookedAgain(ISymbol local) =>
            code.Lookups.TryGetValue(local, out var looked) && looked.Again && !looked.Written ? code.WorldName + ".Get<" + ComponentName(looked.Type) + ">(" + code.Own + ")" : null;

        // A name alone that is the code's entity's: a local or a parameter that is one of its components, a field of
        // the identity, `transform`, `entity`. Null for any other name.
        string IdentityName(IdentifierNameSyntax id, ISymbol symbol)
        {
            if (symbol is ILocalSymbol || symbol is IParameterSymbol)
            {
                if (code.Aliases.TryGetValue(symbol, out var bound))
                    return bound.Name;
                if (LookedAgain(symbol) is string again)
                    return again;
                // TryGetComponent's `out` of an interface (or Godot `is Player p` / `is RigidBody3D rb`) is the entity it was asked of
                if (code.Given.TryGetValue(symbol, out var given) && !testedKept.ContainsKey(symbol) && symbol is ILocalSymbol asked
                    && (IsSimulatedInterface(asked.Type) || IsGodotHost && (IsIdentity(asked.Type) || IsGodotEntityNode(asked.Type))))
                    return EntityText(given);
                if (code.TransformAliases.Contains(symbol))
                    return RefuseAt(id, "PCS0515", $"`{id.Identifier.ValueText}` holds the entity's `transform`, which can't be used as a value in simulated code. Use a member, like `{id.Identifier.ValueText}.localPosition`.");
                return null;
            }
            if (!(symbol is IFieldSymbol || symbol is IPropertySymbol) || symbol.IsStatic)
                return null;
            // A field the class keeps its own body in: the body the method is handed (Unity.Physics.Kept)
            if (code.Inline.TryGetValue(id, out var kept))
                return kept.Name;
            if (OwnBodyRefused(symbol) is string mayBeAnothers)
                return RefuseAt(id, "PCS0533", mayBeAnothers);
            // ...and its own collider: the entity's shapes (Unity.Physics2D.Colliders)
            if (OwnColliderName(id, symbol) is string collider)
                return collider;
            var owner = symbol.ContainingType;
            if (IsIdentityBase(owner) && symbol.Name == "entity")
                return code.Own ?? RefuseAt(id, "PCS0513", "`entity` only works in an identity's own method, and this code isn't in one.");
            if (IsIdentityBase(owner) && symbol.Name == "owner")
                return TheWorld(id) + ".Get<Owner>(" + OwnEntity(id) + ").player";
            if (IsIdentityBase(owner) && symbol.Name == "isOwner")
                return IsOwnerRefused(id);
            if (IsTagProperty(symbol))
                return TagRead(id, null);
            if (EnabledProperty(id) is string enabled) // `enabled` (Identity.Enabled)
                return enabled;
            if (GodotNodeName(id, symbol) is string godotName)
                return godotName;
            if (GodotProcessRead(id, symbol) is string turned)
                return turned;
            if (IsUnityObject(owner))
            {
                if (symbol.Name == "transform" && id.Parent is ForEachStatementSyntax over && over.Expression == id)
                    return TransformRefusal(id, "GetEnumerator");
                if (symbol.Name == "transform")
                    return RefuseAt(id, "PCS0515", "`transform` can't be used as a value in simulated code. Use a member, like `transform.localPosition`.");
                if (symbol.Name == "gameObject")
                    return RefuseAt(id, "PCS0518", "`gameObject` can't be used as a value in simulated code. Use `entity`.");
                return RefuseAt(id, "PCS0510", $"`{owner.Name}.{symbol.Name}` is a {(IsGodotHost ? "Godot" : "Unity")} API and isn't available in simulated code. {PlainInstead}");
            }
            // A field of a class above the code's own is that class's component of the entity (Identity.Inherit)
            if (IsIdentity(owner) && code.Self != null)
                return InheritedProperty(id, symbol, null, null) ?? IdentityField(id, symbol, OwnerName(owner));
            return null;
        }

        // A field of an identity, on the component named `on`.
        string IdentityField(SyntaxNode at, ISymbol symbol, string on)
        {
            // A property that hands on a field of the class as it is: the field (Identity.Properties)
            if (HandedField(symbol) is IFieldSymbol handed)
                return IdentityField(at, handed, on);
            if (symbol is IPropertySymbol property && !IsAutoProperty(property))
                return PropertyWithCode(at, property, on);
            var kind = FieldKind(symbol);
            if (kind == null)
                return "default"; // Refused where it's declared
            // A [Local] field on a line the match runs: this machine's (Identity.LocalFields)
            if (LocalFieldNamed(at, symbol) is string local)
                return local;
            if (kind == "unity")
            {
                var type = symbol is IFieldSymbol f ? f.Type : ((IPropertySymbol)symbol).Type;
                if (GamesObject(type) is INamedTypeSymbol games)
                    return RefuseAt(at, "PCS0510", $"`{symbol.Name}` can't be used in simulated code. " + GamesObjectAdvice(games));
                if (InputActionWords(type, $"`{symbol.Name}`, {An(Describe(type))}, is part of") is string actions)
                    return RefuseAt(at, "PCS0510", actions);
                if (PlainHeld(type) is INamedTypeSymbol plain)
                    return RefuseAt(at, "PCS0510", $"`{symbol.Name}` is a {Describe(type)}, which isn't available in simulated code. {PlainAdvice(plain)}");
                return RefuseAt(at, "PCS0510", NavigationWords(type, $"`{symbol.Name}`, a {Describe(type)},")
                        ?? $"`{symbol.Name}` is a {Describe(type)}, which isn't available in simulated code. {PlainInstead}");
            }
            return on + "." + symbol.Name;
        }

        // `a.b` that is the code's entity's. Null for any other member.
        string IdentityMember(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            var owner = symbol.ContainingType;
            if (IsMatchClock(symbol))
                return MatchClockMember(m, symbol.Name);
            if (IsUnityTime(owner) && symbol.IsStatic)
                return UnityTimeMember(m, symbol.Name);
            if (GodotNodeMember(m, symbol) is string godotMember)
                return godotMember;
            if (symbol.IsStatic || symbol is IMethodSymbol)
                return null;
            // `this.rb`, a field the class keeps its own body in: the body the method is handed (Unity.Physics.Kept)
            if (code != null && code.Inline.TryGetValue(m, out var kept))
                return kept.Name;
            if (OwnBodyRefused(symbol) is string mayBeAnothers)
                return RefuseAt(m, "PCS0533", mayBeAnothers);
            // A prefab is no entity: nothing of it is read (Identity.Prefabs)
            if (prefabs.Count > 0 && IsPrefabValue(m.Expression, model))
                return NotAnEntity(m, m.Expression);
            // A property through an interface classes of the simulation implement: the entity's class's (Identity.Interfaces)
            if (symbol is IPropertySymbol through && IsSimulatedInterface(owner))
                return InterfaceProperty(m, through);
            // In no method (a struct's property, an operator): a reference still names its entity, and reaches
            // nothing of it, which goes through the World a method is handed
            if (code == null)
            {
                if (!(symbol is IFieldSymbol || symbol is IPropertySymbol) || HeldOf(m.Expression, null) == null)
                    return null;
                if (IsIdentityBase(owner) && symbol.Name == "isOwner")
                    return IsOwnerRefused(m);
                return IsIdentityBase(owner) && symbol.Name == "entity" ? EntityText(m.Expression) : IsIdentity(owner) || IsIdentityBase(owner) && symbol.Name == "owner" ? TheWorld(m) : null;
            }
            // A reference's `entity` is the entity it names
            if (IsIdentityBase(owner) && symbol.Name == "entity")
                return EntityText(m.Expression);
            if (BoneMember(m, symbol) is string bone) // A bone of the match's animator (Unity.Animator)
                return bone;
            if (IsIdentityBase(owner) && symbol.Name == "owner")
                return TheWorld(m) + (PreviousOf(m.Expression, code) ? ".GetPrevious<Owner>(" : ".Get<Owner>(")
                    + (SelfEntity(m.Expression, code) ? OwnEntity(m) : EntityText(m.Expression)) + ").player";
            if (IsIdentityBase(owner) && symbol.Name == "isOwner")
                return IsOwnerRefused(m);
            if (IsUnity(owner) && owner.Name == "Transform" && symbol is IPropertySymbol)
                return TransformProperty(m, symbol);
            if (AnimatorProperty(m, symbol) is string animator)
                return animator;
            if (ControllerProperty(m, symbol) is string controller)
                return controller;
            if (WheelProperty(m, symbol) is string wheel) // The match's wheel, and its values (Unity.Physics.Wheels)
                return wheel;
            if (CarProperty(m, symbol) is string car) // (Unity.Physics.Cars)
                return car;
            if (Rigidbody2DProperty(m, symbol) is string body2d)
                return body2d;
            if (RigidbodyProperty(m, symbol) is string body)
                return body;
            if (LayerProperty(m, symbol) is string layer)
                return layer;
            if (ActiveProperty(m, symbol) is string active) // `activeSelf`, `activeInHierarchy` (Identity.Active)
                return active;
            if (ChunksMember(m, symbol) is string chunkMember)
                return chunkMember;
            if (GameObjectRefusal(m, symbol) is string off)
                return off;
            if (IsUnityObject(owner))
            {
                if (symbol.Name == "transform")
                    return RefuseAt(m, "PCS0515", "A `transform` can't be used as a value in simulated code. Use a member, like `target.transform.localPosition`.");
                // ...and its GameObject is that entity too
                if (symbol.Name == "gameObject" && HeldOf(m.Expression, code) is Held on && on.Kind != Hold.Own && on.Kind != Hold.Lookup)
                    return EntityText(m.Expression);
                if (symbol.Name == "gameObject")
                    return RefuseAt(m, "PCS0518", "`gameObject` can't be used as a value in simulated code. Use `entity`.");
                if (ColliderKindRefused(m, symbol) is string kind) // (Unity.Physics.Sizes)
                    return kind;
                if (GamesObject(owner) is INamedTypeSymbol games)
                    return RefuseAt(m, "PCS0510", $"`{owner.Name}.{symbol.Name}` can't be read here. " + GamesObjectAdvice(games));
                return RefuseAt(m, "PCS0510", NavigationWords(owner, $"`{owner.Name}.{symbol.Name}`")
                    ?? InputActionWords(owner, $"`{owner.Name}.{symbol.Name}` is part of")
                        ?? $"`{owner.Name}.{symbol.Name}` is a {(IsGodotHost ? "Godot" : "Unity")} API and isn't available in simulated code. {PlainInstead}");
            }
            if (IsIdentity(owner) && (symbol is IFieldSymbol || symbol is IPropertySymbol))
            {
                // `AddComponent<T>().field`: there is no component yet, which the call says
                if (Strip(m.Expression) is InvocationExpressionSyntax made && ApiOf(model.GetSymbolInfo(made).Symbol as IMethodSymbol) == Api.AddComponent)
                    return Expression(made);
                // A component the code is handed, one it looked up, a row's of a query, or another entity's, read
                // through the World
                if (HeldOf(m.Expression, code) is Held held)
                    return InheritedProperty(m, symbol, m.Expression, held) ?? HeldField(m, symbol, Rebase(held, owner, code) ?? NotOnRow(m, held, owner));
                return RefuseAt(m, "PCS0513", $"`{m.Expression}` isn't a `{owner.Name}` the simulation can find. Use a field, a local, a parameter or `x.GetComponent<{owner.Name}>()`.");
            }
            return null;
        }

        // ---- Tests of whether the entity has a component ----

        static bool MayTest(ExpressionSyntax e) =>
            e is InvocationExpressionSyntax || e is IdentifierNameSyntax || e is IsPatternExpressionSyntax
            || e is PrefixUnaryExpressionSyntax not && not.IsKind(SyntaxKind.LogicalNotExpression)
            || e is BinaryExpressionSyntax b && (b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression));

        // A test that is not the method's filter: whether the entity has the component, asked of the World for each
        // entity the method runs for.
        string PresenceText(Presence p, bool whole = false)
        {
            // Tested at the method's top already: it runs for the entities that have one
            if (p.Variable != null && code.Aliases.ContainsKey(p.Variable))
                return p.Present ? "true" : "false";
            NotAFilter(p.Call, p.Type);
            string has;
            if (p.Variable != null && code.Lookups.TryGetValue(p.Variable, out var lookup))
            {
                if (lookup.Refused != null)
                    WriteRefused(lookup);
                if (lookup.Declarator == null && IsOwnBodyType(p.Type))
                    return OwnBodyThere(p.Type, lookup.Named ? p.Variable.Name : null, p.Present, whole);
                has = lookup.Declarator != null ? lookup.Has
                    : lookup.Named ? code.WorldName + ".TryGet<" + ComponentName(p.Type) + ">(" + code.Own + ", out var " + p.Variable.Name + ")"
                    : code.WorldName + ".Has<" + ComponentName(p.Type) + ">(" + code.Own + ")"; // (what it is called on isn't handed it: Identity.Facts, Reach)
            }
            else
            {
                if (IsOwnBodyType(p.Type))
                    return OwnBodyThere(p.Type, null, p.Present, whole);
                has = code.WorldName + ".Has<" + ComponentName(p.Type) + ">(" + code.Own + ")";
            }
            return p.Present ? has : "!" + has;
        }

        void NotAFilter(SyntaxNode at, INamedTypeSymbol type, bool written = false)
        {
            string name = type.Name;
            string variable = char.ToLowerInvariant(name[0]) + name.Substring(1);
            // The scheduler can defer these edits and keep the system parallel.
            if (written && IsSent(at))
            {
                ReportThread(at, "PCS0901", $"This message looks up the entity's `{name}` to change it, which keeps `{code.Said}` on one thread. Test for it at the top of {(code.Entry ? "the" : "a [Simulate]")} method (`if (!TryGetComponent(out {name} {variable})) return;`), and make the call on `{variable}`.",
                    $"it edits {ComponentName(type)} through its World");
                return;
            }
            if (written && !IsPurrChunkViewer(type) && !IsPurrMeshCollider(type))
            {
                ReportThread(at, "PCS0901", $"This looks up the entity's `{name}` to change it, which keeps `{code.Said}` on one thread. Test for it at the top of {(code.Entry ? "the" : "a [Simulate]")} method instead: `if (!TryGetComponent(out {name} {variable})) return;`",
                    $"it edits {ComponentName(type)} through its World");
                return;
            }
            string looks = IsSent(at) ? "This message looks up" : "This looks up"; // (`SendMessage`, read as its calls: Identity.Sent)
            Report(at, "PCS0901", code.Entry
                ? $"{looks} a `{name}` for every entity. To avoid it, test at the top of the method: `if (!HasComponent<{name}>()) return;`"
                : $"{looks} a `{name}` every time `{code.Said}` is called. To avoid it, test at the top of a [Simulate] method (`if (!HasComponent<{name}>()) return;`), and {(code.Accessor != null ? $"make `{code.Said}` a method that takes" : $"have `{code.Said}` take")} what it needs.");
        }

        void WriteRefused(Lookup lookup)
        {
            string name = lookup.Type.Name, variable = lookup.Variable.Name;
            string extra = lookup.Call?.Ancestors().OfType<IfStatementSyntax>().FirstOrDefault()?.Else != null ? " and no `else`" : "";
            string advice = code.Method?.ReturnsVoid == true
                ? $", or return first: `if (!TryGetComponent(out {name} {variable})) return;`"
                : ". A guard that returns a value does not allow this write.";
            Report(lookup.Refused, "PCS0511", $"The entity may have no `{name}`. Change it inside `if (TryGetComponent(out {name} {variable})) {{ ... }}`, with nothing else in the condition{extra}{advice}");
        }

        // ---- Statements ----

        // A statement the identity spelling writes its own way. False for any other.
        bool IdentityStatement(StatementSyntax s, int depth)
        {
            // A test at the top that returns is the method's filter, written with its parameters
            if (code.Consumed.Contains(s))
            {
                BodyTestLine(s, depth);
                return true;
            }
            // A joint made, and the lines right after it that set it (Unity.Physics.Joints.Code)
            if (JointStatement(s, depth))
                return true;
            if (s is ExpressionStatementSyntax changes && (MeshColliderStatement(changes.Expression, depth) || BehaviorTreeResetStatement(changes.Expression, depth)))
                return true;
            switch (s)
            {
                case LocalDeclarationStatementSyntax d when d.Declaration.Variables.Count == 1 && model.GetDeclaredSymbol(d.Declaration.Variables[0]) is ILocalSymbol local:
                    // `var body = GetComponent<Body>();` names a component the method is handed, and `var t = transform;` its Transform
                    if (code.Aliases.ContainsKey(local) || code.TransformAliases.Contains(local))
                        return true;
                    if (code.Lookups.TryGetValue(local, out var declared) && declared.Declarator != null)
                    {
                        // One the code changes is edited where its test is; one it reads is looked up here
                        if (declared.EditIf != null || declared.EditRest != null)
                            return true;
                        if (declared.Refused != null)
                            WriteRefused(declared);
                        NotAFilter(declared.Call, declared.Type);
                        if (IsOwnBodyType(declared.Type))
                        {
                            Line(depth, "var " + declared.Has + " = " + OwnBodyThere(declared.Type, declared.Named ? local.Name : null, true, whole: true) + ";");
                            return true;
                        }
                        Line(depth, "var " + declared.Has + " = " + code.WorldName + (declared.Named
                            ? ".TryGet<" + ComponentName(declared.Type) + ">(" + code.Own + ", out var " + local.Name + ");"
                            : ".Has<" + ComponentName(declared.Type) + ">(" + code.Own + ");"));
                        return true;
                    }
                    return false;
                case IfStatementSyntax test:
                    var edited = code.Lookups.Values.FirstOrDefault(l => l.EditIf == test);
                    if (edited == null)
                        return false;
                    NotAFilter(edited.Call, edited.Type, written: true);
                    EditHead(edited, depth);
                    if (test.Statement is BlockSyntax block)
                    {
                        Statement(block, depth);
                    }
                    else
                    {
                        Line(depth, "{");
                        Statement(test.Statement, depth + 1);
                        Line(depth, "}");
                    }
                    return true;
            }
            return false;
        }

        // `world.Edit<Body>(this, body)`: the block after it runs where the entity has one, on the component itself; an
        // object's own body, where it is no scenery's (Unity.Physics.OwnBody).
        void EditHead(Lookup lookup, int depth) =>
            Line(depth, (IsOwnBodyType(lookup.Type) ? "if (!" + OwnColliderOnly(lookup.Type) + ") " : "") + code.WorldName + ".Edit<" + ComponentName(lookup.Type) + ">(" + code.Own + ", " + lookup.Variable.Name + ")");

        // A list of statements (`leave`: "return" for a method's own, "continue" for a loop's body, null for any other).
        // `if (!TryGetComponent(out Body body)) return;` past the top,
        // where the rest changes `body`, is an Edit of the rest; what a Spawn's next lines set of the new entity is set
        // where it is made; and statements that only change one reference's component are one Edit of it.
        void Statements(IReadOnlyList<StatementSyntax> statements, int depth, string leave)
        {
            if (code == null)
            {
                StatementsAsWritten(statements, depth, leave, null);
                return;
            }
            // The statements' reads of other entities are settled once all are lowered (Identity.Shared): the lines
            // are held until then, in the list an Edit's block is held in or in one of the method's own
            bool outermost = capture == null && kept == null;
            if (outermost)
                kept = new List<Captured>();
            var region = OpenRegion(depth);
            try
            {
                StatementsAsWritten(statements, depth, leave, region);
            }
            finally
            {
                regions.Remove(region);
                if (outermost)
                {
                    var lines = kept;
                    kept = null;
                    if (region.Current == null)
                        CloseRegion(region);
                    // A read kept under a test of the same reference is the test's own (Identity.Tested)
                    TestedBlocks(lines);
                    var at = here;
                    Replay(lines, 0);
                    here = at;
                }
                else if (region.Current == null)
                    CloseRegion(region);
            }
        }

        void StatementsAsWritten(IReadOnlyList<StatementSyntax> statements, int depth, string leave, Region region)
        {
            for (int i = 0; i < statements.Count; i++)
            {
                // A shown line is no statement of the simulation's (Identity.Shown)
                if (IsShown(statements[i]))
                {
                    Statement(statements[i], depth);
                    continue;
                }
                var rest = code == null ? null : code.Lookups.Values.FirstOrDefault(l => l.EditRest == statements[i]);
                var step = region == null ? null : OpenStep(region, statements[i], rest == null && QuietStatement(statements[i]));
                if (rest == null)
                {
                    int written = code == null ? 0 : Made(statements, i, depth);
                    if (written == 0 && code != null)
                        written = GodotSpawnStatements(statements, i, depth);
                    if (written == 0 && code != null)
                        written = GodotPhysicsQueryStatement(statements, i, depth);
                    if (written == 0)
                        written = Fold(statements, i, depth, leave);
                    if (written > 0)
                    {
                        // Several statements written as one thing (a Spawn's lines, an Edit): they change an entity
                        if (step != null)
                            step.Quiet = false;
                        i += written - 1;
                    }
                    else
                    {
                        var held = capture ?? kept;
                        int from = held?.Count ?? 0;
                        Statement(statements[i], depth);
                        // One line that only reads: a test right before it hands it what it reads (Identity.Tested)
                        if (held != null && step != null && step.Quiet && held.Count == from + 1)
                            quiet.Add(held[from]);
                    }
                    if (step != null)
                        CloseStep(region, step);
                    continue;
                }
                From(statements[i]);
                NotAFilter(rest.Call, rest.Type, written: true);
                EditHead(rest, depth);
                Line(depth, "{");
                for (int k = i + 1; k < statements.Count; k++)
                    Statement(statements[k], depth + 1);
                Line(depth, "}");
                if (step != null)
                    CloseStep(region, step);
                return;
            }
        }

        // ---- Calls ----

        // A call the identity spelling writes its own way. Null for any other.
        string IdentityCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (Has(method, "Command") && Has(method, "Local"))
                return RefuseAt(call, "PCS0106", $"Local command {method.Name} runs on this machine. Call it from local code or the development console.");
            var api = ApiOf(method);
            var receiver = ReceiverOf(call);
            var arguments = call.ArgumentList.Arguments;
            // A prefab is no entity: nothing is asked of it (Identity.Prefabs); what is made from one is
            if (prefabs.Count > 0 && receiver != null && IsPrefabValue(receiver, model))
                return NotAnEntity(call, receiver);
            if (IsMaking(method) && MadeAs(call) is string made) // Made under a test of the maker's (Identity.Entities)
                return made;
            if (IsMaking(method) && TakesPrefab(call, method))
                return PrefabSpawn(call, method);
            if (IsMaking(method) && MadeOffSpawn(call, method) is string madeOff) // Made off at once (Identity.Active.Pool)
                return madeOff;
            if (api != Api.None && code == null)
                return RefuseAt(call, "PCS0521", $"`{method.Name}` needs an entity. Call it from a method, not from a property, an operator or a constant.");
            switch (api)
            {
                case Api.FindAll:
                {
                    string said = "FindAll<" + method.TypeArguments[0].Name + ">", found = method.TypeArguments[0].Name;
                    return RefuseAt(call, "PCS0525", $"`{said}()` can't be stored. Loop over it (`foreach (var found in {said}())`), or make a list: `{said}().ToList()`.");
                }
                case Api.Previous:
                    return RefuseAt(call, "PCS0513", $"`.Previous()` only works on a reference, and `{receiver}` is a component. For this entity's values as the tick started, take a parameter: `[Previous] {model.GetTypeInfo(call).Type?.Name} before`.");
                case Api.GetComponent:
                case Api.TryGetComponent:
                case Api.HasComponent:
                {
                    var type = method.TypeArguments[0];
                    // A collider, the object's own or another's: the entity with its shapes (Unity.Physics2D.Colliders)
                    if (Collider2DComponent(call, method, receiver) is string collider)
                        return collider;
                    // ...a 3D one (Unity.Physics.Colliders)
                    if (ColliderComponent(call, method, receiver) is string collider3D)
                        return collider3D;
                    // ...and a one-way platform's effector (Unity.Physics2D.Platform)
                    if (PlatformComponent(call, method, receiver) is string platform)
                        return platform;
                    // ...and a joint, the entity under the object's (Unity.Physics.Joints.Code)
                    if (JointComponent(call, method, receiver) is string joint)
                        return joint;
                    // ...and a 2D joint (Unity.Physics2D.Joints)
                    if (Joint2DComponent(call, method, receiver) is string joint2D)
                        return joint2D;
                    // Another entity's: read through the World, by the entity the receiver names
                    if (!SelfEntity(receiver, code))
                        return OtherComponent(call, method, api, receiver, type);
                    if (IsSimulatedInterface(type))
                        return OwnInterface(call, (INamedTypeSymbol)type, method.Name);
                    if (!IsComponentType(type))
                        return NotAComponent(call, type, method.Name);
                    if (api == Api.GetComponent && code.Inline.TryGetValue(call, out var inline))
                        return inline.Name;
                    if (api == Api.TryGetComponent)
                        return RefuseAt(call, "PCS0504", $"Declare the component in the call: `TryGetComponent(out {type.Name} {char.ToLowerInvariant(type.Name[0]) + type.Name.Substring(1)})`. To only test for it, use `HasComponent<{type.Name}>()`.");
                    return RefuseAt(call, "PCS0504", $"Store the result first: `var {char.ToLowerInvariant(type.Name[0]) + type.Name.Substring(1)} = {method.Name}<{type.Name}>();`");
                }
                case Api.AddComponent:
                {
                    var type = method.TypeArguments[0];
                    if (JointAdded(call, method, receiver) is string joint)
                        return joint;
                    if (Joint2DAdded(call, method) is string joint2D)
                        return joint2D;
                    if (!IsComponentType(type))
                        return NotAComponent(call, type, "AddComponent");
                    if (!IsStatementCall(call))
                        return RefuseAt(call, "PCS0512", $"`AddComponent<{type.Name}>()` adds it at the end of the tick, so it can't be used yet. Set its values with `AddComponent(new {type.Name} {{ ... }})`, and do the rest in its own [Simulate] method.");
                    if (type is INamedTypeSymbol gained)
                        madeInCode.Add(gained);
                    return Added(call, receiver, type, ComponentName(type) + AddedAbove(type));
                }
                case Api.AddComponentValue:
                    return Added(call, receiver, model.GetTypeInfo(arguments[0].Expression).Type, Expression(arguments[0].Expression));
                case Api.RemoveComponent:
                {
                    var type = method.TypeArguments[0];
                    if (!IsComponentType(type))
                        return NotAComponent(call, type, "RemoveComponent");
                    if (TreeRemoved(call, type) is string refused)
                        return refused;
                    return On(receiver) + ".Remove(" + ComponentName(type) + RemovedWith(type) + ")";
                }
                case Api.GiveOwnership:
                    return Owned(receiver) + ".Add(Owner { player = " + Expression(arguments[0].Expression) + " })";
                case Api.RemoveOwnership:
                    return Owned(receiver) + ".Remove(Owner)";
                case Api.Send:
                    return On(receiver) + ".Send(" + Expression(arguments[0].Expression) + ")";
                case Api.DestroyEntity:
                    return OrNone(arguments[0].Expression, Expression(arguments[0].Expression)) + ".Destroy()";
                case Api.DestroyObject:
                    return DestroyObject(call);
            }

            // Spawn(new Body { ... }, new Ball())
            if (IsPurrApi(method) && method.Name == "Spawn" && code != null)
            {
                var spawn = IdentitySpawn(call, method);
                if (spawn != null)
                    return spawn;
            }
            var owner = method.ContainingType;
            if (AnimatorCall(call, method) is string animated) // The match's animator, and its infos (Unity.Animator)
                return animated;
            if (ControllerCall(call, method) is string moved)
                return moved;
            if (WheelCall(call, method) is string rolled)
                return rolled;
            if (Rigidbody2DCall(call, method) is string pushed2d)
                return pushed2d;
            if (RigidbodyCall(call, method) is string pushed)
                return pushed;
            // A 2D joint's method (Unity.Physics2D.Joints)
            if (Joint2DCall(call, method) is string called2D)
                return called2D;
            if (GodotNodeCall(call, method) is string godotCall)
                return godotCall;
            if (IsUnity(owner))
                return UnityObjectCall(call, method);

            var original = (method.ReducedFrom ?? method).OriginalDefinition;
            // Through an interface classes of the simulation implement: the method of the entity's class (Identity.Interfaces)
            if (!original.IsStatic && original.MethodKind == MethodKind.Ordinary && IsSimulatedInterface(owner))
                return InterfaceCall(call, method, original, receiver);
            if (original.DeclaringSyntaxReferences.Length == 0 || IsGenerated(original) || original.MethodKind != MethodKind.Ordinary || !IsIdentity(owner) || original.IsStatic)
                return null;

            // An identity's own methods. One the simulation runs isn't called; its command is, for this entity or
            // the one a reference names
            if (Has(original, "Command"))
            {
                if (code == null)
                    return RefuseAt(call, "PCS0521", $"`{original.Name}` is a command of `{owner.Name}`, sent for an entity. Call it from a method that runs for one.");
                var payload = arguments.Where(a => ParameterOf(a, method) is IParameterSymbol p && IsPayload(original.Parameters.FirstOrDefault(q => q.Name == p.Name) ?? p)).Select(Argument);
                string sent = "(" + string.Join(", ", payload) + ")";
                return SelfEntity(receiver, code) && code.HasThis ? Reference(original) + sent
                    : (SelfEntity(receiver, code) ? code.Own : EntityText(receiver)) + "." + Reference(original) + sent;
            }
            // Where a class is under another, what runs (Identity.Inherit)
            if (InheritedCall(call, method, original, receiver) is string inherited)
                return inherited;
            if (Entries.Any(k => Has(original, k)))
                return null; // Said where calls of what Purr runs are
            if (code == null)
                return RefuseAt(call, "PCS0521", $"`{original.Name}` is a method of `{owner.Name}`, which runs for an entity. Call it from a method that runs for one.");
            // One that is virtual is refused where it's declared
            var known = Known(original);
            var bound = receiver == null || Strip(receiver) is ThisExpressionSyntax ? code.Self : BoundOf(receiver, code);
            // On a component the code is handed: its entity is handed beside it (Identity.Entities, Handed)
            if (receiver != null && HandedComponent(code, bound))
            {
                if (HandedRefused(call, original, known, bound, receiver) is string refused)
                    return refused;
                Reach(original);
                Gives(known, call);
                string passed = Reference(original) + "(" + string.Join(", ", CallArguments(call, method)) + ")";
                return bound.EntityName == null ? Standing(call, passed + " with " + bound.Name) : CalledAt(passed, bound.EntityName, call, bound.Name);
            }
            string looked = null;
            if (bound == null && receiver != null)
            {
                var held = HeldOf(receiver, code);
                if (held == null)
                    return RefuseAt(call, "PCS0513", $"`{receiver}` isn't a `{owner.Name}` the simulation can find. Call `{original.Name}` on a field, a local, a parameter or `x.GetComponent<{owner.Name}>()`.");
                // A component of this entity looked up through the World is the one the code has; another entity's is asked
                // of the World at the call
                if (held.Kind != Hold.Own && held.Kind != Hold.Lookup)
                    return ThroughCall(call, method, original, known, held, receiver);
                if (held.Kind == Hold.Lookup && known?.Self != null && known.Self.Use != Access.None)
                    looked = ComponentText(held, receiver);
            }
            Reach(original);
            // (one that may have changed since: the World's, as for another entity)
            if (looked != null && receiver != null && model.GetSymbolInfo(Strip(receiver)).Symbol is ISymbol local && LookedAgain(local) != null)
                return CalledAt(Reference(original) + "(" + string.Join(", ", CallArguments(call, method)) + ")", code.Own, call);
            return Called(Reference(original), known, CallArguments(call, method), call, looked);
        }

        string NotAComponent(SyntaxNode at, ITypeSymbol type, string call)
        {
            if (GamesObject(type) is INamedTypeSymbol games)
                return RefuseAt(at, "PCS0510", GamesObjectAdvice(games));
            if (TwinJoint2DWords(type) is string joint2D)
                return RefuseAt(at, "PCS0510", joint2D);
            // Unity's own body or joint, which the match has none of (Unity.Physics.Own)
            if (UnitysOwn(type) is INamedTypeSymbol unitys)
                return OwnRefused(at, "PCS0510", UnitysOwnWords(unitys));
            if (IsUnityObject(type) && !IsIdentity(type) && !IsIdentityBase(type))
                return RefuseAt(at, "PCS0510", NavigationWords(type, $"`{type.Name}`") ?? InputActionWords(type, $"`{type.Name}` is part of") ?? $"`{type.Name}` is a {(IsGodotHost ? "Godot" : "Unity")} component and isn't available in simulated code. {PlainInstead}");
            return RefuseAt(at, "PCS0504", $"`{call}<{type.Name}>()` needs a specific component, like `{call}<Health>()`. `{type.Name}` is {(type.TypeKind == TypeKind.Interface ? "an interface" : IsIdentityBase(type) || type.IsAbstract ? "a base class" : "not a component")}.");
        }

        // The call is a statement of its own: its value goes nowhere.
        static bool IsStatementCall(InvocationExpressionSyntax call) =>
            call.Parent is ExpressionStatementSyntax || call.Parent is ArrowExpressionClauseSyntax || call.Parent is LambdaExpressionSyntax;

        // Unity's Destroy: of the GameObject, the entity; of a component, that component.
        string DestroyObject(InvocationExpressionSyntax call)
        {
            var arguments = call.ArgumentList.Arguments;
            var target = Strip(arguments[0].Expression);
            // A joint: its entity (Unity.Physics.Joints.Code)
            if (JointDestroyed(call) is string joint)
                return joint;
            if (Joint2DDestroyed(call) is string joint2D)
                return joint2D;
            // `Destroy(gameObject, seconds)`: in the match's time, by a task of the world's (Lowerer.Identity.Clock.cs)
            var seconds = arguments.Count == 2 ? arguments[1].Expression : null;
            string component(string entity, INamedTypeSymbol type) => seconds == null ? (target is InvocationExpressionSyntax ? entity : OrNone(target, entity)) + ".Remove(" + ComponentName(type) + RemovedWith(type) + ")"
                : RefuseAt(call, "PCS0512", $"`Destroy` can't remove a component later. Use a coroutine: `IEnumerator Shed() {{ yield return new WaitForSeconds(seconds); Destroy({arguments[0].Expression}); }}`, started with `StartCoroutine(Shed());`.");
            if (IsSelfGameObject(target, code))
                return seconds != null ? DestroyedLater(code.Own, seconds) : code.Own + ".Destroy()";
            if (target is ThisExpressionSyntax && code.Self != null)
                return component(code.Own, code.Self.Type);
            // A reference's GameObject is its entity, and the reference itself that entity's component
            if (model.GetSymbolInfo(target).Symbol is IPropertySymbol of && of.Name == "gameObject" && IsUnity(of.ContainingType) && HeldOf(ReceiverOf(target), code) != null)
                return seconds != null ? DestroyedLater("Expected(" + EntityText(target) + ")", seconds) : EntityText(target) + ".Destroy()";
            // A GameObject the code keeps (a field, a local, a parameter) is the entity it is of
            if (model.GetTypeInfo(target).Type is INamedTypeSymbol kept && kept.Name == "GameObject" && IsEntityObject(kept))
                return seconds != null ? DestroyedLater(ObjectEntity(target), seconds) : OrNone(target, ObjectEntity(target)) + ".Destroy()";
            if (HeldOf(target, code) is Held other && other.Kind != Hold.Own && other.Kind != Hold.Lookup)
                return component(EntityOf(other, target), other.Type);
            INamedTypeSymbol removed = null;
            if (target is InvocationExpressionSyntax get && model.GetSymbolInfo(get).Symbol is IMethodSymbol m && ApiOf(m) == Api.GetComponent && SelfEntity(ReceiverOf(get), code))
                removed = m.TypeArguments[0] as INamedTypeSymbol;
            else if (model.GetSymbolInfo(target).Symbol is ISymbol symbol && (symbol is ILocalSymbol || symbol is IParameterSymbol))
                removed = code.Aliases.TryGetValue(symbol, out var bound) ? bound.Type : code.Lookups.TryGetValue(symbol, out var lookup) ? lookup.Type : null;
            if (removed != null && IsComponentType(removed))
                return component(code.Own, removed);
            // ...and a SimulatedIdentity an entity whose class isn't known, where Unity removes that one component
            if (IsIdentityBase(model.GetTypeInfo(target).Type))
                return RefuseAt(call, "PCS0512", $"`{target}` is a SimulatedIdentity, so which component to remove isn't known. To destroy the entity, use `Destroy({target}.gameObject)`.");
            if (IsSelfTransform(target, code) || model.GetTypeInfo(target).Type is INamedTypeSymbol placed && placed.Name == "Transform" && IsEntityObject(placed))
                return RefuseAt(call, "PCS0512", $"A Transform can't be destroyed. Use `Destroy({(IsSelfTransform(target, code) ? "gameObject" : target + ".gameObject")})` to destroy the entity.");
            return RefuseAt(call, "PCS0510", $"`{Brief(arguments[0].Expression)}` is a {(IsGodotHost ? "Godot" : "Unity")} object, which simulated code can't destroy. {PlainInstead} To destroy the entity, use `Destroy(gameObject)`.");
        }

        // A call of Unity's own, on an object or one of its services. Null for what Lowerer.Unity maps (math, colors, Debug).
        string UnityObjectCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var owner = method.ContainingType;
            string name = method.Name;
            // A tag asked, and a search of the scene (Identity.Tags)
            if (TagCall(call, method) is string tagged)
                return tagged;
            if (SearchCall(call, method) is string searched)
                return searched;
            if (owner.Name == "Transform" && code != null)
                return TransformCall(call, method);
            if (ActiveCall(call, method) is string active)
                return active;
            if (GameObjectRefusal(call, method) is string off)
                return off;
            if (owner.Name.StartsWith("Physics", StringComparison.Ordinal))
                return RefuseAt(call, "PCS0510", $"`{owner.Name}.{name}` isn't available in simulated code. Use a `Physics` query in a [Simulate] method, like `Physics.Raycast`.");
            if (IsPurrMeshCollider(owner) || IsPurrChunkViewer(owner))
                return null;
            if (!IsUnityObject(owner))
                return null;
            switch (name)
            {
                // What runs later runs in the match's time, as a task the match holds (Lowerer.Identity.Clock.cs)
                case "Invoke": case "InvokeRepeating":
                    return InvokedLater(call, method);
                case "StartCoroutine":
                    return Started(call) ?? "default";
                case "StopCoroutine":
                    return Stopped(call);
                case "StopAllCoroutines":
                    return StoppedAll(call);
                case "CancelInvoke":
                    return Cancelled(call);
                case "IsInvoking":
                    return Invoking(call);
                // What Identity.Tags didn't take: a search by a `Type` or a name worked out at run time
                case "FindObjectOfType": case "FindObjectsOfType": case "FindFirstObjectByType": case "FindAnyObjectByType": case "FindObjectsByType":
                {
                    // `FindObjectOfType(typeof(Enemy))`, the form older Unity code has: the class is in the line already
                    var asked = call.ArgumentList.Arguments.Select(a => a.Expression).OfType<TypeOfExpressionSyntax>().FirstOrDefault();
                    if (asked != null)
                        return RefuseAt(call, "PCS0509", $"`{name}(typeof({asked.Type}))` isn't supported in simulated code. Use `{name}<{asked.Type}>()`.");
                    return RefuseAt(call, "PCS0509", $"`{name}` needs a class known when the code compiles. Use `{name}<Health>()`.");
                }
                case "GetComponent": case "TryGetComponent": case "GetComponents":
                case "GetComponentInChildren": case "GetComponentsInChildren": case "GetComponentInParent": case "GetComponentsInParent":
                case "SendMessage": case "BroadcastMessage": case "SendMessageUpwards":
                    if (name == "GetComponentInParent" && method.TypeParameters.Length == 1 && call.ArgumentList.Arguments.Count == 0 && code != null)
                        return InParent(call, method);
                    if ((name.Contains("Children") || name.Contains("Parent")) && ComponentsAround(call, method) is string around) // Identity.Children
                        return around;
                    if (name == "GetComponents" && method.TypeArguments.Length == 1 && method.TypeArguments[0] is INamedTypeSymbol asks)
                        return RefuseAt(call, "PCS0504", $"`GetComponents<{asks.Name}>()` isn't supported in simulated code. Give each its own field (`public {asks.Name} first, second;`) and set them in the Inspector, or use `GetComponentsInChildren<{asks.Name}>()`, which finds this object's and its children's.");
                    // What is left of them asks by a `Type`, or for every one of a kind on the entity itself
                    return RefuseAt(call, "PCS0504", name.Contains("Message")
                        ? MessageAdvice(call, name)
                        : $"`{name}` needs a component type known when the code compiles. Use " + (name.Contains("Children") || name.Contains("Parent") ? $"`{name}<Health>()`." : "`GetComponent<Health>()` or `TryGetComponent(out Health health)`."));
                case "DestroyImmediate":
                    return RefuseAt(call, "PCS0512", "`DestroyImmediate` isn't supported in simulated code. Use `Destroy(gameObject)`, which destroys it at the end of the tick.");
                case "print" when call.ArgumentList.Arguments.Count == 1:
                {
                    var said = call.ArgumentList.Arguments[0].Expression;
                    string text = Expression(said);
                    return "Debug.Log(" + (model.GetTypeInfo(said).Type?.SpecialType == SpecialType.System_String ? text : Logged(said, text)) + ")";
                }
            }
            if (GamesObject(owner) is INamedTypeSymbol games)
                return RefuseAt(call, "PCS0510", $"`{owner.Name}.{name}` can't be called here. " + GamesObjectAdvice(games));
            return RefuseAt(call, "PCS0510", NavigationWords(owner, $"`{owner.Name}.{name}`") ?? InputActionWords(owner, $"`{owner.Name}.{name}` reads") ?? $"`{owner.Name}.{name}` is a {(IsGodotHost ? "Godot" : "Unity")} API and isn't available in simulated code. {PlainInstead}");
        }

        // ---- The match's clock (`Match.*`) and Unity's frame clock (`Time.*`) ----

        static readonly HashSet<string> MatchTimeCounterparts = new HashSet<string>(StringComparer.Ordinal)
        {
            "deltaTime", "fixedDeltaTime", "time", "fixedTime", "unscaledDeltaTime", "unscaledTime", "timeScale", "timeSinceLevelLoad",
        };

        // `Match.deltaTime`, `Match.fixedDeltaTime`, `Match.time`, `Match.tick`, `Match.timeScale`, ...: the match's
        // clock (Purr's `Time`), which the method is handed with no parameter written. What a time scale changes is
        // `delta`, `now` and `stepNow`, which are the plain `dt` and `t` in a match that has none (Identity.TimeScale).
        string MatchClockMember(SyntaxNode at, string name)
        {
            string norm = name.Length > 0 ? char.ToLowerInvariant(name[0]) + name.Substring(1) : name;
            if (norm == "timeScale")
                return TimeScaleRead(at);
            // The match's time since the active scene was loaded alone, or Godot's since the match last changed scene: its
            // time then, which SceneLoads keeps, taken from its time now (Identity.Scenes)
            if (norm == "timeSinceLevelLoad")
            {
                string now = MatchClockMember(at, "time");
                return now == "default" ? now : "(" + now + " - " + ScenesName(at) + ".loadedAt)";
            }
            if (code == null)
                return RefuseAt(at, "PCS0516", $"`Match.{name}` can only be read in a method, not in a property, an operator or a constant.");
            switch (norm)
            {
                case "deltaTime":
                    return code.TimeName + ".delta";
                case "time":
                    return code.TimeName + ".now";
                case "fixedTime":
                    return code.TimeName + ".stepNow";
                case "fixedDeltaTime":
                case "unscaledDeltaTime":
                case "dt":
                    return code.TimeName + ".dt";
                case "unscaledTime":
                case "t":
                    return code.TimeName + ".t";
                case "tick":
                    return code.TimeName + ".tick";
            }
            return RefuseAt(at, "PCS0516", $"`Match.{name}` doesn't exist. Use `Match.deltaTime`, `Match.time` or `Match.tick`.");
        }

        // Unity's `UnityEngine.Time.*` or Godot's `Godot.Time.*`: this machine's frame/wall clock.
        string UnityTimeMember(SyntaxNode at, string name)
        {
            if (IsGodotHost)
                return RefuseAt(at, "PCS0588", $"`Time.{name}` reads this machine's clock. Use `Match.DeltaTime`, `Match.Time` or `Match.Tick`.");
            bool localOnly = code == null ? localCode : code.Local && !code.Match;
            if (localOnly && (name == "deltaTime" || name == "unscaledDeltaTime"))
                return "Frame.dt";
            if (name == "timeScale")
                return RefuseAt(at, "PCS0588", "`Time.timeScale` only changes this machine. For the simulation, write `Match.timeScale`.");
            if (MatchTimeCounterparts.Contains(name))
                return RefuseAt(at, "PCS0588", $"`Time.{name}` reads this machine's clock. For the simulation, write `Match.{name}`.");
            if (name == "frameCount")
                return RefuseAt(at, "PCS0588", "`Time.frameCount` counts this machine's frames. For the simulation's ticks, write `Match.tick`.");
            return RefuseAt(at, "PCS0588", $"`Time.{name}` reads this machine's clock. Use `Match.deltaTime`, `Match.time` or `Match.tick`.");
        }

        static bool IsWritten(ExpressionSyntax e)
        {
            SyntaxNode at = e;
            // `(Rewind, hits) = (true, 0);` writes each part of its left side
            while (at.Parent is ParenthesizedExpressionSyntax || at.Parent is ArgumentSyntax { Parent: TupleExpressionSyntax _ })
                at = at.Parent is ArgumentSyntax part ? part.Parent : at.Parent;
            switch (at.Parent)
            {
                case AssignmentExpressionSyntax a: return a.Left == at;
                case PrefixUnaryExpressionSyntax u: return u.IsKind(SyntaxKind.PreIncrementExpression) || u.IsKind(SyntaxKind.PreDecrementExpression);
                case PostfixUnaryExpressionSyntax u: return u.IsKind(SyntaxKind.PostIncrementExpression) || u.IsKind(SyntaxKind.PostDecrementExpression);
                // `in` hands a value over to be read (`Vector3.Dot(in a, in b)`): `ref` and `out` are what write
                case ArgumentSyntax argument: return !argument.RefKindKeyword.IsKind(SyntaxKind.None) && !argument.RefKindKeyword.IsKind(SyntaxKind.InKeyword);
            }
            return false;
        }

        // An expression as one side of an operator the lowering writes (`Quaternion.Euler(a + b)` is
        // `quaternion.Euler((a + b) * 0.017453292)`): in parentheses, but a name, a member, a call, an element or a
        // literal, which bind tighter than any operator.
        string Operand(ExpressionSyntax e) => Operand(Strip(e), Expression(Strip(e)));

        // ...where `text` is what `e` lowered to
        static string Operand(ExpressionSyntax e, string text)
        {
            if (e is ParenthesizedExpressionSyntax)
                return text;
            var stripped = Strip(e);
            bool primary = stripped is IdentifierNameSyntax || stripped is GenericNameSyntax || stripped is MemberAccessExpressionSyntax || stripped is InvocationExpressionSyntax
                || stripped is ElementAccessExpressionSyntax || stripped is LiteralExpressionSyntax || stripped is ThisExpressionSyntax || stripped is BaseObjectCreationExpressionSyntax
                || stripped is DefaultExpressionSyntax;
            return primary ? text : "(" + text + ")";
        }
    }
}
