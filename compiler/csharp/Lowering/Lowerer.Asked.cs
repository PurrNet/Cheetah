// What a tool asks the lowering, in the lowering's own words: the porter (compiler/csharp/Porter) marks Unity's
// messages by what an unmarked one is told (MessageMark, MarkIt), so a message the lowering learns to run later is
// ported with no change there. Nothing here is a table of its own.

using System.Collections.Generic;
using System.Linq;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // The mark a method of a simulated class under a message's name is the simulation's by: "Simulate" (`Update`,
        // `FixedUpdate`, `LateUpdate`), "On" (`Awake`, `Start`, the collision and trigger messages it sends...), or null
        // for a message it has nothing for (`OnMouseDown`, `OnGUI`) and for any other name
        public static string MarkFor(string message) => MessageMark(message);

        // The C# attribute text for a Unity message: `"Simulate"` or `"On<Events.Spawned>"`, or null.
        public static string MarkAttributeFor(string message) =>
            MessageMark(message) is string mark ? (mark == "Simulate" ? "Simulate" : OnMarkFor(message)) : null;

        // ...and what marking it does, for the port's report. Null where MarkFor is
        public static string MarkSaid(string message) => MessageMark(message) is string mark
            ? mark == "Simulate" ? "it runs every tick on every machine." : $"it runs on every machine {MessageSent(message)}." : null;

        // The messages Unity sends a MonoBehaviour by name
        public static IReadOnlyCollection<string> MessageNames => UnityMessages;

        // A message as a marked one is declared: `Awake()`, `OnTriggerEnter(Collider other)`
        public static string MessageDeclared(string message) => MessageSignature(message);

        // The event a marked message's form takes, the moment Unity's name says: "EarlySpawned" for `Awake`, "Enabled"
        // for `OnEnable`, "Spawned" for `Start`, "Disabled" for `OnDisable`, "Destroyed" for `OnDestroy`, a package's for
        // a touch or a joint ("Box3D.Touched"). Null for a tick and any other name
        public static string MessageHeard(string message) => FormEvent(message);

        // Whether the message is a touch's or a joint's, whose handler reads what Unity hands it
        public static bool MessageOfPhysics(string message) => IsTouchMessage(message) || IsJointMessage(message);

        // ...and whether it is one of the Stays, which keep Unity's name under the touch's mark (Unity.Physics.Stays)
        public static bool IsStay(string message) => IsStayMessage(message);

        // What a tool writes for a handler of `heard` in the simulation's own form (the porter, the fix over a marked
        // Unity message): its name (`OnSpawned`, `OnJointBroke`), its event attribute (`On<Events.Spawned>`), and its
        // parameters (empty for lifecycle moments that hold no data; `Events.JointBroke j` for physics events).
        public static string HandlerName(string heard) => "On" + EventWord(heard);
        public static string HandlerAttribute(string heard) => "On<Events." + EventWord(heard) + ">";
        public static string HandlerParameters(string heard) =>
            TouchStruct(heard) is string physics ? "Events." + physics + " " + char.ToLowerInvariant(physics[0]) : "";

        static string FormParamsFor(string heard) => HandlerParameters(heard);

        static string EventWord(string heard) => TouchStruct(heard) ?? heard.Substring(heard.LastIndexOf('.') + 1);

        // What a form's body starts with where Unity handed the message a value its body reads: `OnJointBreak`'s force,
        // `float breakForce = j.force.magnitude;`, the length of the force the joint held (Unity.Physics.Joints)
        public static string JointFirstLine(string force) => $"float {force} = {HandlerParameters(JointEvent("OnJointBreak")).Split(' ').Last()}.force.magnitude;";

        // Whether a physics message has a form the porter writes (the joint's; a touch's is the owner's, 13g)
        public static bool PhysicsFormBuilt(string message) => IsJointMessage(message);

        // ...and for a tick: `[Simulate] void OnTick()` (Time.deltaTime is the tick's length)
        public const string TickName = "OnTick";
    }
}
