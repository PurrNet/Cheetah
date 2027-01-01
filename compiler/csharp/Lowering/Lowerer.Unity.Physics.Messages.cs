// Unity's collision and trigger messages in simulated code, once marked: `[On<Events.Touched>] void
// OnCollisionEnter(Collision collision)` and `OnCollisionExit` hear the Box3D package's Touched and Parted where neither shape is a sensor, and
// `[On<Events.Touched>] void OnTriggerEnter(Collider other)` and `OnTriggerExit` where one is (Touched.sensor), as Unity sends them to
// the object of a body and to the object of a trigger. The package sends them to each body's entity once for each pair
// of shapes, as Unity sends a message for each pair of colliders. The Collider a trigger message is handed is the
// entity of the other's collider (a Collider is an entity: Unity.Physics.Queries); the Collision a collision message is
// handed is a value of the touch's (UnityCollision): the other's body (`gameObject`, `transform`), its collider and
// this one's, how fast it came at this one (`relativeVelocity`, Physics.TouchVelocity), and the points where the two
// touch, asked of the package's world (Physics.Touching) only in a handler that reads them. Unity never calls a marked
// one: the post-processor renames every marked method (Editor/CodeGen/IdentityMessages.cs). The Stay messages are
// refused with what to write. The 2D ones go through the same functions, with the Box2D package's events and 2D's
// types (Unity.Physics2D.Messages).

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
        // Unity's messages of a touch that the simulation sends, by name: the event each hears (Identity, MessageEvent)
        static string TouchEvent(string name) => name switch
        {
            "OnCollisionEnter" => "Box3D.Touched",
            "OnTriggerEnter" => "Box3D.Touched",
            "OnCollisionExit" => "Box3D.Parted",
            "OnTriggerExit" => "Box3D.Parted",
            "OnCollisionStay" => StayedEvent,
            "OnTriggerStay" => StayedEvent,
            _ => TouchEvent2D(name),
        };

        static bool IsTouchMessage(string name) => TouchEvent(name) != null;

        static bool IsTriggerMessage(string name) => name.StartsWith("OnTrigger", StringComparison.Ordinal);

        static bool IsCollision(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "Collision" && IsUnity(n);

        static bool IsContactPoint(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "ContactPoint" && IsUnity(n);

        // When Unity sends a message the simulation runs for the entity once it is marked [On<T>], as words say it
        static string MessageSent(string name) => name switch
        {
            "OnCollisionEnter" or "OnCollisionEnter2D" => "when its collider starts touching another",
            "OnCollisionExit" or "OnCollisionExit2D" => "when its collider stops touching another",
            "OnTriggerEnter" or "OnTriggerEnter2D" => "when its trigger overlap starts",
            "OnTriggerExit" or "OnTriggerExit2D" => "when its trigger overlap ends",
            "OnCollisionStay" or "OnCollisionStay2D" => "each tick its collider keeps touching another, while one of them is awake",
            "OnTriggerStay" => "each tick of a trigger overlap",
            "OnTriggerStay2D" => "each tick of a trigger overlap, while one of them is awake",
            "OnJointBreak" => "when one of its joints breaks",
            "OnEnable" => "when it or the script is enabled",
            "OnDisable" => "when it or the script is disabled",
            _ => MessageEvent(name) is "EarlySpawned" or "Spawned" ? "when its entity spawns" : "when its entity is destroyed",
        };

        // What a touch message is handed, as Unity hands it
        static string TouchGiven(string name) => IsTriggerMessage(name) ? "Collider" + Touch2D(name) + " other" : "Collision" + Touch2D(name) + " collision";

        // What plain C# in a message of Unity's is, as a refusal says it (PCS0506, PCS0532)
        string MessageSaid(string name) =>
            IsGodotHost ? "a Godot callback that runs only on this machine"
            : IsTouchMessage(name) ? "a Unity physics message, which a simulated body never gets"
            : IsJointMessage(name) ? "a Unity physics message, which a simulated joint never sends" : "a Unity message that runs only on this machine";

        // A Collider or a Collision handed to a handler of a touch event under a name of its own (`[On<Events.Touched2D>]
        // void Touch(Collider2D other)`), which is handed the event and nothing of Unity's: what to write, Unity's
        // message's name or the event (PCS0017). Null for any other parameter.
        static string TouchHandedOff(IParameterSymbol p)
        {
            if (!(p.ContainingSymbol is IMethodSymbol method) || IsTouchMessage(method.Name) || !(IsAnyCollider(p.Type) || IsAnyCollision(p.Type))
                || !(OnEventType(method) is INamedTypeSymbol heard) || !(heard.ContainingType?.Name == "Events" && IsPurrApi(heard.ContainingType)))
                return null;
            bool twoD = heard.Name.EndsWith("2D", StringComparison.Ordinal);
            string kind = twoD ? heard.Name.Substring(0, heard.Name.Length - 2) : heard.Name;
            string given = p.Type.Name, said = EventDisplay(heard);
            bool trigger = IsAnyCollider(p.Type);
            string read = trigger ? "collider" : "other";
            string message = kind switch
            {
                "Touched" => trigger ? "OnTriggerEnter" : "OnCollisionEnter",
                "Parted" => trigger ? "OnTriggerExit" : "OnCollisionExit",
                _ => null,
            };
            if (message == null)
                return $"`{method.Name}` hears `{said}`, not a `{given}`: take `{said} e` instead.";
            message += twoD ? "2D" : "";
            return $"`{method.Name}` hears `{said}`, not a `{given}`: name it `{message}`, or take `{said} e` and read `e.{read}`.";
        }

        // A message as a marked one is declared: `OnEnable()`, `OnTriggerEnter(Collider other)`
        static string MessageSignature(string name) => name + "(" + (IsTouchMessage(name) ? TouchGiven(name) : IsJointMessage(name) ? "float breakForce" : "") + ")";

        // An unmarked touch message of an identity (PCS0909): Unity's physics doesn't move the entity's body, the
        // simulation's does, and Unity never sends it. Null for Unity's other physics messages
        string TouchUnmarked(IMethodSymbol method)
        {
            string name = method.Name;
            if (IsStayMessage(name))
                return $"`{name}` never runs here as plain C#, because the simulation moves this object. "
                    + MarkIt(name, "On").TrimEnd('.') + ". " + StayShown(name);
            if (IsTouchMessage(name))
                return $"`{name}` never runs here as plain C#, because the simulation moves this object. "
                    + MarkIt(name, "On").TrimEnd('.') + $". For effects only, use `[{OnMarkFor(name)}, Local] void {MessageSignature(name)}`.";
            if (IsJointMessage(name))
                return JointUnmarked(method); // Unity.Physics.Joints
            return null;
        }

        // The Stay messages: sent every tick a pair of colliders touches, which the package's events don't say (they say
        // a touch starts and ends), so the lowering keeps the pairs of the entities whose scripts hear one and sends its
        // own event, UnityStayed, of each (Unity.Physics.Stays). Their mark is the touch's, `[On<Events.Touched>]` (StayMark)
        static bool IsStayMessage(string name) => name == "OnCollisionStay" || name == "OnTriggerStay" || name == "OnCollisionStay2D" || name == "OnTriggerStay2D";

        // What only shows a Stay is a field the marked one keeps, as no local handler is sent one: it would run at this
        // machine's frame, many ticks' Stays at once
        static string StayShown(string name) =>
            $"To show it on screen, set a field and read it in a [View] method: `[{StayMark(name)}] void {MessageSignature(name)} {{ touching = true; }}`.";

        // A Stay message marked [Simulate] or [View], said (Identity.Messages, MessageKept): what it is and its mark.
        // Null for any other message
        static string TouchNotSent(string name, string mark)
        {
            if (IsStayMessage(name))
                return $"`{name}` can't be marked [{mark}]. Write `[{StayMark(name)}] void {MessageSignature(name)}`, or rename the method.";
            return null;
        }

        // The name of the event a marked touch message hears, as its handler has it (Identity.Facts, Name): `touched`,
        // `parted`, `stayed`. Null for any other method
        static string TouchNamed(IMethodSymbol method) =>
            !method.IsStatic && IsIdentity(method.ContainingType) && Has(method, "On") && TouchEvent(method.Name) is string heard
                ? (heard.EndsWith(".Touched", StringComparison.Ordinal) ? "touched" : IsStayMessage(method.Name) ? "stayed" : "parted") : null;

        // The parameter a touch message is handed Unity's value in: `Collision collision`, `Collider other`, and 2D's
        static IParameterSymbol TouchParameter(IMethodSymbol method) =>
            method.Parameters.FirstOrDefault(p => IsAnyCollision(p.Type) || IsAnyCollider(p.Type));

        static bool IsAnyCollision(ITypeSymbol type) => IsCollision(type) || IsCollision2D(type);

        // Whether a collision message asks where the two touch: it reads the Collision's contacts or impulse, or hands
        // the Collision on (to a method that might): an Enter's or a Stay's. An Exit has none to ask for, as Unity's has none, and a local one
        // can't (TouchLocal)
        bool AsksContacts(IMethodSymbol method, SyntaxNode syntax, CachedModel m)
        {
            if (!(method.Name is "OnCollisionEnter" or "OnCollisionEnter2D" or "OnCollisionStay" or "OnCollisionStay2D") || Has(method, "Local") || !(TouchParameter(method) is IParameterSymbol given) || !IsAnyCollision(given.Type))
                return false;
            foreach (var node in syntax.DescendantNodes())
            {
                if (node is MemberAccessExpressionSyntax access && m.GetSymbolInfo(access).Symbol is ISymbol member && IsAnyCollision(member.ContainingType)
                    && (member.Name == "contacts" || member.Name == "contactCount" || member.Name == "impulse" || member.Name == "GetContact" || member.Name == "GetContacts"))
                    return true;
                if (node is IdentifierNameSyntax name && name.Identifier.ValueText == given.Name && Same(m.GetSymbolInfo(name).Symbol, given)
                    && !(name.Parent is MemberAccessExpressionSyntax of && of.Expression == name))
                    return true;
            }
            return false;
        }

        // What a marked touch message needs beyond what its body names: the World and the package's Physics, to ask
        // where the two touch (Identity.Facts, as a method's facts are begun)
        void TouchFacts(Facts f)
        {
            OffTouchFacts(f); // A 3D exit of an object that is off (Identity.Active.Physics)
            if (TouchNamed(f.Method) == null || !AsksContacts(f.Method, f.Syntax, f.Model))
                return;
            Raise(ref f.World, Access.Read);
            if (Touch2D(f.Method.Name) != "")
                Raise(ref f.Physics2D, Access.Read);
            else
                Raise(ref f.Physics, Access.Read);
        }

        // A member of a Collision's or a ContactPoint's, as a method's facts are learned (Unity.Physics.Queries,
        // PhysicsFacts): `relativeVelocity` reads the World and the package's Physics. True for any of theirs: nothing
        // else of it is a fact
        bool TouchFacts(Facts f, ISymbol symbol)
        {
            var owner = symbol.ContainingType;
            if (!IsCollision(owner) && !IsContactPoint(owner))
                return false;
            if (symbol.Name == "relativeVelocity" && !(Has(f.Method, "On") && Has(f.Method, "Local")))
            {
                Raise(ref f.World, Access.Read);
                Raise(ref f.Physics, Access.Read);
            }
            return true;
        }

        // What of a Collision an [On<T>, Local] method can't read, with why: where the two touched and how fast is what
        // the step that found the touch had, and a local handler runs at this machine's frame, after the ticks,
        // when the physics has gone on. Null where it can
        static string TouchLocal(string key) => key switch
        {
            "Collision.relativeVelocity" or "Collision.impulse" or "Collision.contacts" or "Collision.contactCount" or "Collision.GetContact" or "Collision.GetEnumerator" =>
                $"`{key}` isn't available in an [On<T>, Local] method. Remove `Local`, set a field and read it in a [View] method: `[On<Events.Touched>] void OnCollisionEnter(Collision collision) {{ hitSpeed = collision.relativeVelocity.magnitude; }}`.",
            "Collision2D.relativeVelocity" or "Collision2D.contacts" or "Collision2D.contactCount" or "Collision2D.GetContact" =>
                $"`{key}` isn't available in an [On<T>, Local] method. Remove `Local`, set a field and read it in a [View] method: `[On<Events.Touched2D>] void OnCollisionEnter2D(Collision2D collision) {{ hitSpeed = collision.relativeVelocity.magnitude; }}`.",
            _ => null,
        };

        // ---- The handler ----

        // What a marked touch message hears, as its trigger is written (Identity.Messages, MessageTrigger): Touched or
        // Parted, by the name its handler reads it under. Null, said, where it is handed what Unity doesn't hand it.
        string TouchTrigger(MethodDeclarationSyntax syntax, IMethodSymbol method, IParameterSymbol handled)
        {
            string heard = TouchEvent(method.Name), given = TouchGiven(method.Name);
            if (IsStayMessage(method.Name) && StayRefused(syntax, method, handled))
                return null;
            if (handled != null)
            {
                Report(handled.DeclaringSyntaxReferences[0].GetSyntax(), "PCS0519", $"`{method.Name}` can't take `{EventDisplay(handled.Type)}`. Write `[{OnMarkFor(method.Name)}] void {method.Name}({given})`, or rename the method to `On{handled.Type.Name}`.");
                return null;
            }
            var wrong = method.Parameters.FirstOrDefault(p => IsTriggerMessage(method.Name) ? IsAnyCollision(p.Type) : IsAnyCollider(p.Type))
                ?? method.Parameters.FirstOrDefault(p => (IsAnyCollision(p.Type) || IsAnyCollider(p.Type)) && !given.StartsWith(p.Type.Name + " ", StringComparison.Ordinal));
            if (wrong != null)
            {
                Report(wrong.DeclaringSyntaxReferences[0].GetSyntax(), "PCS0519", $"`{method.Name}` can't take `{wrong.Type.Name}`. Write `[{OnMarkFor(method.Name)}] void {method.Name}({given})`.");
                return null;
            }
            if (IsStayMessage(method.Name))
                heard = StaysKept(method); // The pairs kept and sent (Unity.Physics.Stays)
            return heard + " " + code.TouchName;
        }

        // The lines a marked touch message's handler starts with (Lowerer.Code.cs, Body), set as its head is written
        List<string> touchPrelude;

        // A marked touch message's handler: what Unity hands it is no parameter of the handler but a value the handler
        // makes first, and a trigger message runs for a sensor's touches, a collision message for the others'
        // (Lowerer.Code.cs, Entry).
        void TouchHanded(MethodDeclarationSyntax syntax, IMethodSymbol method, List<IParameterSymbol> parameters)
        {
            touchPrelude = null;
            if (code?.TouchName == null)
                return;
            if (IsJointMessage(method.Name))
            {
                touchPrelude = JointHanded(syntax, method, parameters); // Unity.Physics.Joints
                return;
            }
            string touch = code.TouchName;
            // A local one that reads another object of the match (its components, its tag, its place) asks the World,
            // which a local handler isn't handed: purrc would refuse the handler, so it is said here, with what to write
            if (localCode && code.WorldParameter == null && RunsAny(f => f.World != Access.None && f.WorldParameter == null, handed: true))
                Report(syntax.Identifier, "PCS0533", $"`{method.Name}` is Local, so it can't read another object of the match. Remove `Local`, set a field and read it in a [View] method: "
                    + (IsTriggerMessage(method.Name)
                        ? $"`[{OnMarkFor(method.Name)}] void {MessageSignature(method.Name)} {{ byPlayer = other.CompareTag(\"Player\"); }}`"
                        : $"`[{OnMarkFor(method.Name)}] void {MessageSignature(method.Name)} {{ hitEnemy = collision.gameObject.CompareTag(\"Enemy\"); }}`"));
            var lines = new List<string> { IsTriggerMessage(method.Name) ? "if (!" + touch + ".sensor) return;" : "if (" + touch + ".sensor) return;" };
            if (IsStayMessage(method.Name))
                lines.Add(StayGoneLine(method, touch)); // A pair that parted this tick (Unity.Physics.Stays)
            lines.AddRange(OffTouchLines(method, touch)); // A 3D exit of an object that is off (Identity.Active.Physics)
            var given = TouchParameter(method);
            if (given != null)
            {
                parameters.Remove(given);
                if (Reads(syntax, given))
                {
                    string kept = Writes(syntax).Any(w => Same(model.GetSymbolInfo(Root(w)).Symbol, given)) ? "mut " : "";
                    if (IsAnyCollider(given.Type))
                        lines.Add(kept + "Entity " + given.Name + " = " + touch + ".otherPart;");
                    else if (IsCollision2D(given.Type))
                        lines.Add(kept + Collision2DMade(method, syntax, touch));
                    else
                    {
                        string contacts = AsksContacts(method, syntax, model)
                            ? ", contacts = " + UnityContacts() + "(" + code.PhysicsName + ", " + code.WorldName + ", " + code.Own + ", " + touch + ".part, " + touch + ".other, " + touch + ".otherPart)"
                            : "";
                        lines.Add(kept + UnityCollisionType() + " " + given.Name + " = " + UnityCollisionType() + " { self = " + code.Own + ", part = " + touch + ".part, other = "
                            + touch + ".other, otherPart = " + touch + ".otherPart" + contacts + " };");
                    }
                }
            }
            touchPrelude = lines;
        }

        // Written as the handler's body begins (Lowerer.Code.cs, Body)
        void TouchPrelude(int depth)
        {
            if (touchPrelude == null)
                return;
            foreach (var line in touchPrelude)
                Line(depth, line);
            touchPrelude = null;
        }

        // ---- What a Collision and a ContactPoint are ----

        // The other's body, as `collision.gameObject.GetComponent<Health>()` and `collision.transform.position` reach it
        // (Unity.Physics.Queries, PhysicsEntityText). Null for anything else
        string CollisionEntityText(ExpressionSyntax e) =>
            IsCollision(model.GetTypeInfo(e).Type) && !(model.GetSymbolInfo(e).Symbol is ITypeSymbol) ? Operand(e) + ".other" : null;

        // `foreach (ContactPoint contact in collision)`, which Unity 6000.0's Collision.GetEnumerator goes through: its
        // contacts (Lowerer.Statements.cs). Nothing for any other loop
        string TouchLoop(ExpressionSyntax source)
        {
            if (!IsCollision(model.GetTypeInfo(source).Type))
                return "";
            if (localCode)
                Report(source, "PCS0533", TouchLocal("Collision.GetEnumerator"));
            return ".contacts";
        }

        // What a member of a Collision or a ContactPoint is, read. Null for any other
        string TouchMember(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            var owner = symbol.ContainingType;
            if (!IsCollision(owner) && !IsContactPoint(owner))
                return null;
            string key = owner.Name + "." + symbol.Name;
            if (TouchRefused.TryGetValue(key, out var why))
                return RefuseAt(m, "PCS0533", $"`{key}` {why}");
            if (IsWritten(m))
                return RefuseAt(m, "PCS0533", $"`{key}` is read-only. Copy it to a local first.");
            if (localCode && TouchLocal(key) is string later)
                return RefuseAt(m, "PCS0533", later);
            string on = Operand(m.Expression);
            switch (key)
            {
                case "Collision.gameObject":
                case "Collision.transform":
                    return on + ".other";
                case "Collision.collider":
                    return on + ".otherPart";
                case "Collision.thisCollider":
                    return on + ".part";
                case "Collision.thisGameObject":
                case "Collision.thisTransform":
                    return on + ".self";
                case "Collision.relativeVelocity":
                    if (code == null)
                        return RefuseAt(m, "PCS0521", $"`{key}` can't be read here. Read it inside a method, not in a property, operator or constant.");
                    return UnityRelativeVelocity() + "(" + code.PhysicsName + ", " + code.WorldName + ", " + on + ")";
                case "Collision.impulse":
                    return UnityImpulse() + "(" + on + ".contacts)";
                case "Collision.contactCount":
                    return on + ".contacts.count";
                case "Collision.contacts":
                    return CopiedWhereKept(on + ".contacts", m);
                case "ContactPoint.point":
                case "ContactPoint.normal":
                case "ContactPoint.separation":
                case "ContactPoint.impulse":
                case "ContactPoint.thisCollider":
                case "ContactPoint.otherCollider":
                    return on + "." + symbol.Name;
            }
            return RefuseAt(m, "PCS0533", $"`{key}` has no simulated version.");
        }

        // A Collision's method. Null for any other
        string TouchCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var owner = method.ContainingType;
            if (!IsCollision(owner) && !IsContactPoint(owner))
                return null;
            string key = owner.Name + "." + method.Name;
            if (TouchRefused.TryGetValue(key, out var why))
                return RefuseAt(call, "PCS0533", $"`{key}` {why}");
            if (localCode && TouchLocal(key) is string later)
                return RefuseAt(call, "PCS0533", later);
            if (key == "Collision.GetContact" && call.ArgumentList.Arguments.Count == 1 && ReceiverOf(call) is ExpressionSyntax of)
                return Operand(of) + ".contacts[" + Expression(call.ArgumentList.Arguments[0].Expression) + "]";
            return RefuseAt(call, "PCS0533", $"`{key}` has no simulated version.");
        }

        // `new Collision()`, refused: a collision message is handed the one its physics found; `new ContactPoint()`,
        // Unity's default one. Null for any other type
        string TouchCreation(BaseObjectCreationExpressionSyntax creation, INamedTypeSymbol type)
        {
            if (IsCollision(type))
                return RefuseAt(creation, "PCS0533", "`new Collision()` " + TouchRefused["Collision..ctor"]);
            if (IsContactPoint(type))
                return creation.Initializer != null
                    ? RefuseAt(creation.Initializer, "PCS0141", "A ContactPoint's fields are read-only. Store your own values instead.")
                    : UnityContactPointType() + " { }";
            return null;
        }

        const string ThisBody = "isn't supported in simulated code. Use `GetComponent<PurrRigidbody>()`.";

        // Each member of a Collision's and a ContactPoint's that the simulation has nothing for, with why
        static readonly Dictionary<string, string> TouchRefused = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["Collision.thisRigidbody"] = ThisBody,
            ["Collision.thisBody"] = ThisBody,
            ["Collision.linearVelocity"] = "isn't supported in simulated code. Use `collision.relativeVelocity`.",
            ["Collision.angularVelocity"] = "isn't supported in simulated code. Use `collision.gameObject.GetComponent<PurrRigidbody>().angularVelocity`.",
            ["Collision.thisLinearVelocity"] = ThisBody + " Read its `linearVelocity`.",
            ["Collision.thisAngularVelocity"] = ThisBody + " Read its `angularVelocity`.",
            ["Collision.other"] = "isn't supported in simulated code. Use `collision.gameObject` or `collision.collider`.",
            ["Collision.impactForceSum"] = "isn't supported in simulated code. Use `collision.relativeVelocity`.",
            ["Collision.GetEnumerator"] = "isn't supported in simulated code. Loop over `collision.contacts`, or use `collision.GetContact(i)` up to `collision.contactCount`.",
            ["Collision.GetContacts"] = "isn't supported in simulated code. Use `collision.contacts`, or `collision.GetContact(i)` up to `collision.contactCount`.",
            ["Collision..ctor"] = "can't be created in simulated code. Use the one the collision message receives.",
        };

        // ---- Helpers, written once into the output ----

        string UnityContactPointType() => Use("UnityContactPoint",
            "// Unity's ContactPoint: where two colliders touch, the way this one is pushed there (from the other towards\n" +
            "// it), how far apart their surfaces are (negative where they overlap), the push the step gave this one there,\n" +
            "// and each one's collider (its entity: the body's own, or a part's).\n" +
            "struct UnityContactPoint\n" +
            "{\n" +
            "    float3 point;\n" +
            "    float3 normal;\n" +
            "    float separation;\n" +
            "    float3 impulse;\n" +
            "    Entity thisCollider;\n" +
            "    Entity otherCollider;\n" +
            "}\n");

        string UnityCollisionType()
        {
            UnityContactPointType();
            Said("UnityCollision.other", "Collision.gameObject");
            Said("UnityCollision.otherPart", "Collision.collider");
            return Use("UnityCollision",
                "// Unity's Collision: what a collision message is handed of a touch. `self` is the entity it is sent to and\n" +
                "// `part` its collider's, `other` the other body's entity (Unity's `gameObject` and `transform`) and\n" +
                "// `otherPart` its collider's, each a part's or the body's own; `contacts` where the two touch, as the step\n" +
                "// left them, asked only of a handler that reads them.\n" +
                "struct UnityCollision\n" +
                "{\n" +
                "    Entity self;\n" +
                "    Entity part;\n" +
                "    Entity other;\n" +
                "    Entity otherPart;\n" +
                "    List<UnityContactPoint> contacts;\n" +
                "}\n");
        }

        string UnityContacts()
        {
            UnityContactPointType();
            return Use("UnityContacts",
                "// Unity's Collision.contacts: where an entity's collider and another's touch, as the step left them, each as\n" +
                "// Unity's ContactPoint has it. The package gives the points of each pair of shapes its body touches with, and\n" +
                "// these are the pair's the touch was of.\n" +
                "List<UnityContactPoint> UnityContacts(Box3D.Physics physics, World world, Entity self, Entity part, Entity other, Entity otherPart)\n" +
                "{\n" +
                "    mut List<UnityContactPoint> contacts = [];\n" +
                "    if (!world.TryGet<Box3D.Body>(self, out mut var body))\n" +
                "    {\n" +
                "        // A part's, whose object's script hears its body's touches (the package's PartHears): its body's points\n" +
                "        if (!world.TryGet<Box3D.Part>(self, out var held) || !world.TryGet<Box3D.Body>(held.of, out body))\n" +
                "        {\n" +
                "            return contacts;\n" +
                "        }\n" +
                "    }\n" +
                "    if (!physics.Touching(body, out var points))\n" +
                "    {\n" +
                "        return contacts;\n" +
                "    }\n" +
                "    foreach (var point in points)\n" +
                "    {\n" +
                "        if (point.other == other && point.part == part && point.otherPart == otherPart)\n" +
                "        {\n" +
                "            contacts.Add(UnityContactPoint { point = point.point, normal = point.normal, separation = point.separation, impulse = point.normal * point.impulse, thisCollider = part, otherCollider = otherPart });\n" +
                "        }\n" +
                "    }\n" +
                "    return contacts;\n" +
                "}\n");
        }

        string UnityRelativeVelocity()
        {
            UnityCollisionType();
            return Use("UnityRelativeVelocity",
                "// Unity's Collision.relativeVelocity: how fast the other body came at this one (the package's TouchVelocity).\n" +
                "float3 UnityRelativeVelocity(Box3D.Physics physics, World world, UnityCollision collision)\n" +
                "{\n" +
                "    return physics.TouchVelocity(world, collision.self, collision.other);\n" +
                "}\n");
        }

        string UnityImpulse()
        {
            UnityContactPointType();
            return Use("UnityImpulse",
                "// Unity's Collision.impulse: the push the step gave this collider where it touches the other, all its points'.\n" +
                "float3 UnityImpulse(List<UnityContactPoint> contacts)\n" +
                "{\n" +
                "    mut float3 sum = float3(0, 0, 0);\n" +
                "    foreach (var contact in contacts)\n" +
                "    {\n" +
                "        sum += contact.impulse;\n" +
                "    }\n" +
                "    return sum;\n" +
                "}\n");
        }

        // Every public member of Collision and ContactPoint is mapped or refused with its reason (the coverage test,
        // PhysicsCoverage.cs): what the table here names that the types don't have is listed
        public static IReadOnlyList<string> TouchCoverage(Compilation compilation)
        {
            var problems = new List<string>();
            var named = new HashSet<string>(StringComparer.Ordinal);
            foreach (var typeName in new[] { "Collision", "ContactPoint" })
            {
                var type = compilation.GetTypeByMetadataName("UnityEngine." + typeName);
                if (type == null)
                {
                    problems.Add($"UnityEngine.{typeName} isn't referenced");
                    continue;
                }
                foreach (var member in type.GetMembers().Where(m => m.DeclaredAccessibility == Accessibility.Public && !m.IsImplicitlyDeclared))
                    named.Add(typeName + "." + member.Name);
            }
            foreach (var key in TouchRefused.Keys.Where(k => !named.Contains(k)).OrderBy(k => k, StringComparer.Ordinal))
                problems.Add($"{key} is in the lowering's table, and Unity's has none");
            return problems;
        }
    }
}
