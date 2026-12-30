// Unity's messages under their own names, once marked. `[Simulate] void Update()` and `[Simulate] void FixedUpdate()`
// are systems like any other [Simulate] method: once a tick, on every machine. `[On<Events.EarlySpawned>] void Awake()`
// and `[On<Events.Enabled>] void OnEnable()` hear `EarlySpawned`, `[On<Events.Disabled>] void OnDisable()` and
// `[On<Events.Destroyed>] void OnDestroy()` hear `Destroyed`, and `[On<Events.Spawned>] void Start()` hears `Spawned`,
// which the engine sends each entity once every `EarlySpawned` of the entities made with it has run: after every `Awake` of
// those and what they recorded, and before any of their first ticks. The event is read from the method's name only where
// the mark is there: an unmarked message stays plain C#, which Unity runs.
// Unity itself never calls a marked one: the package's post-processor renames it in the built assembly
// (unity/dev.purrnet.cheetah/Editor/CodeGen/IdentityWeaver.cs), and outside Unity nothing calls anything by its
// name.

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // The events a turn starts a class's objects with (`Starts`): a class has one, whichever of its parts declares `Start`.
        readonly Dictionary<INamedTypeSymbol, string> startEvents = new Dictionary<INamedTypeSymbol, string>(SymbolEqualityComparer.Default);

        // ...and the classes whose event and senders are written: once, where a `Start` is written once for each class
        // region it runs in (Identity.Inherit), each of whose copies hears the one event.
        readonly HashSet<INamedTypeSymbol> startsWritten = new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default);

        // Whether a marked method of an identity that has a message's name is the simulation's under that name: said
        // where it isn't (PCS0519), with the mark the name goes with where it has one.
        bool MessageKept(MethodDeclarationSyntax method, IMethodSymbol m, string mark)
        {
            string goes = MessageMark(m.Name);
            if (goes == mark)
                return true;
            string marked = mark == "On" ? "On<T>" : mark;
            if (TouchNotSent(m.Name, mark) is string stay) // A Stay's mark is the touch's (Unity.Physics.Stays)
                Report(method.Identifier, "PCS0519", stay);
            else if (goes == "Simulate")
                Report(method.Identifier, "PCS0519", $"`{m.Name}` is a Unity message that runs every {(m.Name == "Update" ? "frame" : m.Name == "LateUpdate" ? "frame, after every Update" : "physics step")}, so it can't be marked [{marked}]. Mark it [Simulate] (`[Simulate] void {m.Name}()`), or rename it.");
            else if (goes == "On")
                Report(method.Identifier, "PCS0519", $"`{m.Name}` is a Unity message, so it can't be marked [{marked}]. Write `[On<Events.{EventWord(FormEvent(m.Name))}>] void {HandlerName(FormEvent(m.Name))}({FormParamsFor(FormEvent(m.Name))})`, or rename it{(mark == "Simulate" ? " (like `OnTick`)" : "")}.");
            else
                Report(method.Identifier, "PCS0519", $"`{m.Name}` is a Unity message that runs only on this machine, so it can't be marked [{marked}]. Rename the simulated method, like `Simulated{m.Name}`.");
            return false;
        }

        // The message an [On<T>] method of an identity is named for: `Awake`, `Start`, `OnEnable`, `OnDisable`, `OnDestroy`
        // (or a touch's). Under a name of its own, the one whose moment its event is: `[On<Events.EarlySpawned>]` is
        // `Awake`, `[On<Events.Enabled>]` `OnEnable`, `[On<Events.Spawned>]` `Start`, `[On<Events.Disabled>]` `OnDisable`,
        // `[On<Events.Destroyed>]` `OnDestroy`. What a turn does to an object's messages, it does so to their forms: an
        // object made off runs its `EarlySpawned` and `Spawned` as it is first turned on, as Unity runs `Awake` and
        // `Start` (Identity.Active)
        static string MessageOf(IMethodSymbol method)
        {
            if (method.IsStatic || method.MethodKind != MethodKind.Ordinary || !IsIdentity(method.ContainingType))
                return null;
            if (MessageEvent(method.Name) != null)
                return method.Name;
            if (!Has(method, "On") || Has(method, "Local"))
                return null;
            return OnEventType(method) is INamedTypeSymbol heard && IsPurrApi(heard)
                ? LifecycleMessage(heard.Name) : null;
        }

        // What such a method hears, as its trigger is written: the event its message lowers to (MessageEvent).
        // Null where it is refused.
        string MessageTrigger(MethodDeclarationSyntax syntax, IMethodSymbol method, IParameterSymbol handled)
        {
            if (IsTouchMessage(method.Name))
                return TouchTrigger(syntax, method, handled);
            if (IsJointMessage(method.Name))
                return JointTrigger(syntax, method, handled); // Unity.Physics.Joints
            string message = MessageOf(method);
            string said = MessageEvent(message);
            var attrEvent = OnEventType(method);
            if (method.Name == message && attrEvent != null && !(IsPurrApi(attrEvent) && (attrEvent.Name == said || attrEvent.Name == FormEvent(message))))
            {
                Report(syntax.Identifier, "PCS0519", $"`{method.Name}` can only hear `Events.{FormEvent(method.Name)}`, and this one is `[On<{EventDisplay(attrEvent)}>]`. Rename it to `On{attrEvent.Name}`, or write `[On<Events.{FormEvent(method.Name)}>] void {method.Name}()`.");
                return null;
            }
            if (handled == null || !Reads(syntax, handled))
                return said;
            // What it reads is bound where the event it lowers to is the one it takes. `Enabled` and `Disabled` are
            // written as `OnEnable`'s and `OnDisable`'s, which hear more than one event, and `Spawned` as `Start`'s,
            // which a class whose objects can start by a turn runs for an event of its own (StartTurns): theirs hold
            // nothing to read
            if (handled.Type.Name == said && (message != "Start" || method.Name != "Start" && !StartTurns(method.ContainingType)))
                return said + " " + handled.Name;
            Report(handled.DeclaringSyntaxReferences[0].GetSyntax(), "PCS0519", method.Name == "Start"
                ? $"`Start` can't take a parameter. Remove `{handled.Name}`: `[On<Events.Spawned>] void OnSpawned()`."
                : $"`{EventDisplay(handled.Type)}` has no data, so `{handled.Name}` isn't needed. Remove the parameter.");
            return null;
        }

        // A name of the class's that none of its members lowers to: `Health_Started`.
        static string MessageName(INamedTypeSymbol type, string word)
        {
            string name = word;
            for (int n = 2; type.GetMembers(name).Any(); n++)
                name = word + n;
            return type.Name + "_" + name;
        }

        string StartEvent(INamedTypeSymbol type)
        {
            if (!startEvents.TryGetValue(type, out var name))
                startEvents[type] = name = MessageName(type, "Started");
            return name;
        }

        // ...and the mark of an entity a turn has sent it
        static string StartSentMark(INamedTypeSymbol type) => MessageName(type, "StartSent");

        // The handlers that send a class's entities their start as a turn starts them, as the identities file names them
        static string StartSender(IMethodSymbol start)
        {
            var of = SpaceOf(start);
            string name = MessageName(start.ContainingType, "Starts");
            return of.Length == 0 ? name : of + "." + name;
        }

        // Whether a class's objects can start by a turn as well as as they are made: turned on never woken (saved off, or
        // made off at once), or a script of theirs first enabled (Identity.Active, ActiveStarts)
        bool StartTurns(INamedTypeSymbol type) =>
            switchable && EnablingHeard || SwitchedRoot(type) is INamedTypeSymbol root && scriptsOn.Contains(root);

        // Before a class's `Start`, where its objects can start by a turn: the event the turn sends the entity, after
        // the turn's `Awake` and `OnEnable`, and the handlers that send it. The `Start` itself hears `Spawned`, which the
        // engine sends an entity as it is made, and its copy hears this event (Identity.Active, ActiveCopies). An object
        // saved off and turned on as it is made gets both, as `Spawned` comes once what the tick asked for is done, and
        // finds it on: the mark the turn leaves is what the `Start` of `Spawned` leaves out (StartsFilters).
        void Starts(IMethodSymbol method)
        {
            var type = method.ContainingType;
            if (!StartTurns(type) || !startsWritten.Add(type))
                return;
            string started = StartEvent(type);
            identityNames.Add(started);
            identityNames.Add(StartSentMark(type));
            Line(0, "event " + started + " { }");
            Line(0, "[Sparse, TickEnd] component " + StartSentMark(type) + " { }");
            output.Append('\n');
            // A class under this one with a `Start` of its own sends its entities its own event
            string below = string.Concat(OwnBelow(method).Select(c => ", without " + ComponentName(c)));
            ActiveStarts(type, MessageName(type, "Starts"), started, below);
        }

        // The order Unity gives one object's messages, where a class has both: `OnEnable` after `Awake`, and
        // `OnDestroy` after `OnDisable`, under their names or as their forms (MessageOf). Null where the method waits
        // for none.
        string MessageOrder(IMethodSymbol method) => MessageOf(method) switch
        {
            "OnEnable" => After(method.ContainingType, "Awake"),
            "OnDestroy" => After(method.ContainingType, "OnDisable"),
            _ => null,
        };

        // The handlers of those messages that may run for an entity of `type`: its own class's, and where classes derive
        // from others (Identity.Inherit), those of the classes above it, which it is too, and of the classes under it,
        // whose entities run its code, each under every name it is written with for a class region. Waiting for one
        // that never runs for the entity is waiting for nothing. `Ordered("Before", ...)` is the same list run after.
        string After(INamedTypeSymbol type, params string[] messages) => Ordered("After", type, messages);

        string Ordered(string attribute, INamedTypeSymbol type, params string[] messages)
        {
            var names = new List<string>();
            foreach (var name in messages)
                foreach (var c in Inherits ? Lineage(type).Reverse().Concat(Subtree(type).Skip(1)) : new[] { type })
                    // One that only keeps a registry leaves no handler to wait for (Identity.Statics)
                    foreach (var m in c.GetMembers().OfType<IMethodSymbol>())
                        if (!m.IsAbstract && MessageOf(m) == name && Has(m, "On") && Entries.Count(k => Has(m, k)) == 1 && !LeavesNothing(m))
                            names.AddRange(Regions(m) is List<ClassRegion> regions ? regions.Select(r => ViewNameFor(m, r.Root)) : new[] { PurrName(m) });
            names = names.Distinct().ToList();
            return names.Count == 0 ? null : "[" + attribute + "(" + string.Join(", ", names) + ")]";
        }
    }
}
