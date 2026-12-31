// The physics' events in Unity's words (Runtime/Api/PurrNet.Cheetah.Touches.cs): `[On<Events.Touched>] void OnTouched(Events.Touched t)`
// hears the Box3D package's Touched, and so `Parted`, `Hit` and `JointBroke`, and 2D's `Touched2D`, `Parted2D` and
// `Hit2D` Box2D's. A member is the package's field under its own word (`t.collider` is `t.otherPart`, `t.trigger`
// `t.sensor`). `t.other` is a GameObject and `t.collider` a Collider, which the code reads as it reads any object
// it names, an entity (Identity.References, EntityText; Unity.Physics.Queries, PhysicsEntityText). What the package's
// event doesn't carry is worked out where it is read, as a Collision's is (Unity.Physics.Messages), by
// the package: `relativeVelocity` (Physics.TouchVelocity), and `contacts`, once in the handler that reads them. The event
// is no Unity message: nothing here is filtered or kept by name.

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // The package's event each of the API's touch structs is, by its name: Unity's suffix for 2D (the owner's, 13g)
        static readonly Dictionary<string, string> TouchStructs = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["Touched"] = "Box3D.Touched",
            ["Parted"] = "Box3D.Parted",
            ["Hit"] = "Box3D.Hit",
            ["JointBroke"] = "Box3D.JointBroke",
            ["Touched2D"] = "Box2D.Touched",
            ["Parted2D"] = "Box2D.Parted",
            ["Hit2D"] = "Box2D.Hit",
            // ...and what an agent of Godot's is told on its way, which are its signals (Unity.Agents)
            ["PathChanged"] = "Navigation.PathChanged",
            ["WaypointReached"] = "Navigation.WaypointReached",
            ["LinkReached"] = "Navigation.LinkReached",
            ["TargetReached"] = "Navigation.TargetReached",
            ["VelocityComputed"] = VelocityComputed, // (which is no event of the match's: HearsVelocity)
            ["NavigationFinished"] = "Navigation.PathFinished",
        };

        // ...of a type. Null for any other
        static string TouchHeard(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.DeclaringSyntaxReferences.Length == 0 && IsApiSpace(n.ContainingNamespace)
            && TouchStructs.TryGetValue(n.Name, out var heard) ? heard : null;

        // ...and the struct a package's event is heard by: "Touched2D" for "Box2D.Touched" (a form's name, Lowerer.Asked).
        // Null for any other event
        static string TouchStruct(string heard) => heard == null ? null : TouchStructs.FirstOrDefault(p => p.Value == heard).Key;

        // The package's field a member's word is: Unity's words for the package's, as Unity's Collision has them,
        // `collider` the other's and `thisCollider` this one's.
        // Godot C#'s are the same in its casing
        static string TouchField(string word) => (char.ToLowerInvariant(word[0]) + word.Substring(1)) switch
        {
            "collider" => "otherPart",
            "thisCollider" => "part",
            "trigger" => "sensor",
            var same => same,
        };

        // What an agent's event says of the link it comes to: Godot's words, of what the package's carries (`on`). A corner
        // where none begins has no ends to read, which the match says (Godot.Begun). Null for any other
        static string LinkTold(string heard, string word, string on) => !(heard is "Navigation.LinkReached" or "Navigation.WaypointReached") ? null : word switch
        {
            "Type" => heard == "Navigation.LinkReached" ? "1" : "(" + on + ".overLink.any ? 1 : 0)",
            "Owner" => on + ".overLink.link",
            "LinkEntryPosition" or "LinkExitPosition" => (heard == "Navigation.LinkReached" ? on + ".overLink" : "Godot.Begun(" + on + ".overLink)") + (word == "LinkEntryPosition" ? ".entry" : ".exit"),
            _ => null,
        };

        // A touch struct's member the package's event doesn't carry, worked out where it is read
        static bool TouchWorkedOut(ISymbol symbol) =>
            symbol is IFieldSymbol f && TouchHeard(f.ContainingType) != null && (f.Name == "relativeVelocity" || f.Name == "contacts");

        // A touch struct's object, `other`, `collider`, `thisCollider`, a JointBroke's `joint` or a link's `Owner`: an entity of the simulation's, which code
        // reads as it reads any it keeps (Identity.Objects, IsEntityValue; Unity.Physics.Queries, IsPhysicsAnswer)
        static bool TouchedObject(ISymbol symbol) =>
            symbol is IFieldSymbol f && TouchHeard(f.ContainingType) != null && (f.Name == "other" || f.Name == "Other" || f.Name == "collider" || f.Name == "thisCollider" || f.Name == "joint" || f.Name == "Joint" || f.Name == "Owner");

        static bool IsTouch2D(ITypeSymbol type) => TouchHeard(type)?.StartsWith("Box2D.", StringComparison.Ordinal) == true;

        // ---- Heard by a class: the facts' `touches` ----

        // The package's events of a touch that a collider's part is sent where its object's script hears them: the bake
        // marks such a part (unity_physics.inc, physics_part_hears) from the facts' `touches`, the events each identity's
        // handlers hear, and its body sends it each of its shapes' (the package's "partsSource" in unity.json): in 3D a
        // trigger's alone, as Unity's PhysX sends a collision to the Rigidbody's object alone. So Unity's 3D collision
        // messages are the facts' `collisions` instead, which the bake says never run on such an object
        static readonly string[] PartTouches = { "Box3D.Touched", "Box3D.Parted", "Box3D.Hit", "Box2D.Touched", "Box2D.Parted", "Box2D.Hit" };
        static readonly string[] Collisions3D = { "OnCollisionEnter", "OnCollisionExit", "OnCollisionStay" };
        readonly Dictionary<INamedTypeSymbol, SortedSet<string>> touchesHeard = new Dictionary<INamedTypeSymbol, SortedSet<string>>(SymbolEqualityComparer.Default);
        readonly Dictionary<INamedTypeSymbol, SortedSet<string>> collisionsHeard = new Dictionary<INamedTypeSymbol, SortedSet<string>>(SymbolEqualityComparer.Default);

        // Noted as a handler's head is written (Lowerer.Code.cs, from its trigger and its method's name) and as a plain
        // [On<T>, Local] is taken (PlainTouch): the event `heard`, by the package's name, where it is a touch's
        void NoteTouchHeard(INamedTypeSymbol identity, string heard, string message = null)
        {
            asksForAgents |= heard?.StartsWith("Navigation.", StringComparison.Ordinal) == true;
            if (identity == null || heard == null)
                return;
            int at = heard.IndexOf(' ');
            heard = at < 0 ? heard : heard.Substring(0, at);
            if (Array.IndexOf(PartTouches, heard) < 0)
                return;
            var noted = Array.IndexOf(Collisions3D, message) >= 0 ? collisionsHeard : touchesHeard;
            if (!noted.TryGetValue(identity, out var set))
                noted[identity] = set = new SortedSet<string>(StringComparer.Ordinal);
            set.Add(noted == collisionsHeard ? message : heard);
        }

        // An identity's (Identity.cs, beside `finds`)
        string TouchesKey(INamedTypeSymbol identity) =>
            (touchesHeard.TryGetValue(identity, out var heard) ? "      \"touches\": [" + string.Join(", ", heard.Select(Json)) + "],\n" : "")
            + (collisionsHeard.TryGetValue(identity, out var collisions) ? "      \"collisions\": [" + string.Join(", ", collisions.Select(Json)) + "],\n" : "");

        // What a member of one is, read as a method's facts are learned (Unity.Physics.Queries, PhysicsFacts):
        // `relativeVelocity` and `contacts` read the World and the package's world. True for any of theirs
        bool TouchedFacts(Facts f, ISymbol symbol)
        {
            if (!(symbol is IFieldSymbol field) || TouchHeard(field.ContainingType) == null)
                return false;
            if (Has(f.Method, "On") && Has(f.Method, "Local"))
                return true; // Said there (TouchedMember)
            if (field.Name == "relativeVelocity" || field.Name == "contacts")
            {
                Asks(f, Access.Read);
                f.Entity = true; // ...of its own entity's body: a helper is handed the entity
                if (IsTouch2D(field.ContainingType))
                    Raise(ref f.Physics2D, Access.Read);
                else
                    Raise(ref f.Physics, Access.Read);
            }
            return true;
        }

        // The contacts a handler reads, asked once (TouchedHanded): the handled touch's parameter, the local they are
        // kept in, which every read in the handler names, and the line that asks, written before the first statement
        // of the body that reads them (so after the handler's `if (t.trigger) return;`). Null where it reads none
        IParameterSymbol touchedContactsOf;
        string touchedContacts, touchedAsk;
        StatementSyntax touchedBefore;

        // A handler of 3D's `Events.Parted` where the code turns objects off: the parting of an object that is off, or
        // of one with an object that is, is none of Unity's, whose 3D physics sends neither side one as an object goes
        // off (2D's sends both, as Box2D does), as of a Unity message's (Identity.Active.Physics, OffDropsExit). The
        // binding name for the event (its parameter's, or a fresh one where the handler takes none); null otherwise.
        string OffDropsPartedName(IMethodSymbol method, IParameterSymbol handled) =>
            switchable && turnsOff && !Has(method, "Local") && TouchNamed(method) == null && TouchHeard(OnEventType(method)) == "Box3D.Parted"
                ? handled?.Name ?? Fresh("parted")
                : null;

        // A handler of a touch struct, as its head is written (Lowerer.Code.cs, Entry)
        void TouchedHanded(MethodDeclarationSyntax syntax, IMethodSymbol method, IParameterSymbol handled, string partedName = null)
        {
            touchedContactsOf = null;
            touchedContacts = touchedAsk = null;
            touchedBefore = null;
            if (localCode || code == null)
                return;
            if (partedName != null)
            {
                var first = touchPrelude ?? new List<string>();
                first.Insert(0, "if (" + OffTouched(partedName) + ") return;");
                touchPrelude = first;
            }
            if (handled == null || TouchHeard(handled.Type) == null)
                return;
            bool Reads(SyntaxNode node) => node.DescendantNodesAndSelf().OfType<MemberAccessExpressionSyntax>().Any(m =>
                m.Name.Identifier.ValueText == "contacts" && model.GetSymbolInfo(m.Expression).Symbol is IParameterSymbol p && Same(p, handled));
            if (!Reads(syntax))
                return;
            touchedContactsOf = handled;
            touchedContacts = Fresh(handled.Name + "Contacts");
            code.Taken.Add(touchedContacts);
            touchedAsk = "List<" + (IsTouch2D(handled.Type) ? UnityContactPoint2DType() : UnityContactPointType()) + "> " + touchedContacts + " = " + TouchedContacts(handled.Type, handled.Name) + ";";
            touchedBefore = syntax.Body?.Statements.FirstOrDefault(Reads);
            if (touchedBefore == null)
            {
                // An expression's body: as it begins
                var lines = touchPrelude ?? new List<string>();
                lines.Add(touchedAsk);
                touchPrelude = lines;
            }
        }

        // Before a statement (Lowerer.Statements.cs, Statement): the line that asks for the contacts, where it is the
        // first of the handler's body that reads them
        void TouchedAsk(StatementSyntax s, int depth)
        {
            if (touchedBefore == null || s != touchedBefore)
                return;
            touchedBefore = null;
            Line(depth, touchedAsk);
        }

        // The points of the touch `on` (a value of `type`), asked of the package's world
        string TouchedContacts(ITypeSymbol type, string on) =>
            (IsTouch2D(type) ? UnityContacts2D() + "(" + code.Physics2DName : UnityContacts() + "(" + code.PhysicsName) + ", " + code.WorldName + ", " + code.Own + ", "
            + on + ".part, " + on + ".other, " + on + ".otherPart)";

        // A member of a touch struct, read. Null for any other
        string TouchedMember(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            if (!(symbol is IFieldSymbol field) || TouchHeard(field.ContainingType) is not string heard)
                return null;
            string key = field.ContainingType.Name + "." + field.Name;
            if (IsWritten(m))
                return RefuseAt(m, "PCS0533", $"`{key}` is read-only. Copy it to your own variable to change it.");
            if (!TouchWorkedOut(field))
                return LinkTold(heard, field.Name, Operand(m.Expression)) ?? Operand(m.Expression) + "." + TouchField(field.Name);
            string example = $"`[On<Events.{field.ContainingType.Name}>] void On{field.ContainingType.Name}(Events.{field.ContainingType.Name} t) {{ hitSpeed = t.relativeVelocity.magnitude; }}`";
            if (localCode)
                return RefuseAt(m, "PCS0533", $"`{key}` can't be read in an [On<T>, Local] method. Store it in a field from a simulated method, then read that field: {example}");
            if (code == null)
                return RefuseAt(m, "PCS0521", $"`{key}` can only be read in a method, not in a property, an operator or a constant.");
            if (field.Name == "contacts")
            {
                if (touchedContacts != null && model.GetSymbolInfo(m.Expression).Symbol is IParameterSymbol p && Same(p, touchedContactsOf))
                    return touchedContacts;
                return TouchedContacts(field.ContainingType, Operand(m.Expression));
            }
            string on = Operand(m.Expression);
            return IsTouch2D(field.ContainingType)
                ? code.Physics2DName + ".TouchVelocity(" + code.WorldName + ", " + code.Own + ", " + on + ".part, " + on + ".other, " + on + ".otherPart)"
                : code.PhysicsName + ".TouchVelocity(" + code.WorldName + ", " + code.Own + ", " + on + ".other)";
        }

        // `new Events.Touched()`: a touch is what the physics found. Null for any other type
        string TouchedCreation(BaseObjectCreationExpressionSyntax creation, INamedTypeSymbol type) =>
            TouchHeard(type) != null
                ? RefuseAt(creation, "PCS0533", $"`new Events.{type.Name}()` isn't allowed, because only {(TouchHeard(type).StartsWith("Navigation.", StringComparison.Ordinal) ? "an agent" : "the physics")} creates it. Receive it in `[On<Events.{type.Name}>] void On{type.Name}(Events.{type.Name} t)`.")
                : null;

        // ---- Heard on this machine, as plain C# (an instance's [On<T>, Local]: Identity.Views, PlainEntry) ----

        // What the runtime reads of the package's event for a plain [On<T>, Local] (Runtime/CSharp/PurrTouches.cs): its objects
        // Unity's own, `other` the GameObject showing the entity and a collider the Collider showing the part, each null
        // where this machine shows none. What only the step had, `relativeVelocity` and `contacts`, is said (PCS0533), as
        // in the simulation's local code (TouchedMember), and so is a JointBroke's `joint`, whose entity the break
        // destroyed. True for a method that hears one, said or not; false for any other event
        bool PlainTouch(MethodDeclarationSyntax syntax, IMethodSymbol m, ITypeSymbol heard)
        {
            if (TouchHeard(heard) == null)
                return false;
            NoteTouchHeard(m.ContainingType, TouchHeard(heard));
            PlainTouchReads(syntax, m);
            return true;
        }


        void PlainTouchReads(MethodDeclarationSyntax syntax, IMethodSymbol m)
        {
            var model = ModelOf(syntax.SyntaxTree);
            foreach (var read in syntax.Under<MemberAccessExpressionSyntax>())
            {
                if (!(model.GetSymbolInfo(read).Symbol is IFieldSymbol field) || TouchHeard(field.ContainingType) is not string heard)
                    continue;
                string key = field.ContainingType.Name + "." + field.Name;
                if (heard == "Box3D.JointBroke" && (field.Name == "joint" || field.Name == "Joint"))
                {
                    Report(read, "PCS0533", $"`{key}` can't be read in `{m.Name}`, because the joint is already gone. Store what you need in a field from an [On<Events.JointBroke>] method, then read that field.");
                    return;
                }
                if (!TouchWorkedOut(field))
                    continue;
                Report(read, "PCS0533", $"`{key}` can't be read in `{m.Name}`. Store it in a field from a simulated method, then read that field: "
                    + $"`[{HandlerAttribute(heard)}] void {HandlerName(heard)}({HandlerParameters(heard)}) {{ hitSpeed = {HandlerParameters(heard).Split(' ').Last()}.relativeVelocity.magnitude; }}`");
                return;
            }
        }
    }
}
