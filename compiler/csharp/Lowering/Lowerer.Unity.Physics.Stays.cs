// Unity's Stay messages in simulated code: `[On<Events.Touched>] void OnCollisionStay(Collision collision)`, `OnTriggerStay(Collider
// other)` and their 2D forms, run every tick a pair of colliders touches, as Unity's physics sends them (measured on
// 6000.3.27f1, unity/Physics' StaysMeasured and unity/Physics2D's Stays2DMeasured): a collision's from the tick after
// its Enter, while one of the two bodies is awake; a 3D trigger's from the tick of its Enter, asleep or not, and a 2D
// trigger's as a 2D collision's; never on the tick of its Exit; once a pair of colliders, so a body touching with two
// of its colliders hears two. The packages say a touch starts (Touched) and ends (Parted), and nothing while it goes
// on, so the lowering keeps the pairs of the entities whose scripts hear a Stay, in a singleton of the game's own
// (UnityStays), and sends each its own event every tick after the package's step (UnityStaysSent): UnityStayed, with
// the Touched's fields and where the pair is kept, which the handler asks first (a pair that parted this tick is gone
// there by then: the Parted that says so is handled before, as it was sent before). A game with no Stay has none of it.

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // The event a Stay handler hears, 3D's and 2D's (Unity.Physics.Messages, TouchEvent)
        const string StayedEvent = "UnityStayed";
        const string StayedEvent2D = "UnityStayed2D";

        // The name a Stay handler is handed the kept pairs under
        const string StaysName = "unityStays";

        static bool IsStay2D(string name) => name == "OnCollisionStay2D" || name == "OnTriggerStay2D";

        // A Stay's mark: the touch it goes on with, `[On<Events.Touched>]` (`Touched2D` in 2D), as an Exit's is the
        // touch's end: the API has no event of a touch that goes on
        static string StayMark(string name) => "On<Events.Touched" + (IsStay2D(name) ? "2D" : "") + ">";

        // A Stay marked [On<..., Local>], of another event, or handed an event: said, with what to write. True where it is
        bool StayRefused(MethodDeclarationSyntax syntax, IMethodSymbol method, IParameterSymbol handled)
        {
            string mark = StayMark(method.Name);
            if (Has(method, "Local"))
            {
                Report(syntax.Identifier, "PCS0519", $"`{method.Name}` can't be Local. Remove `Local`, set a field and read it in a [View] method: `[{mark}] void {MessageSignature(method.Name)} {{ touching = true; }}`.");
                return true;
            }
            var on = OnEventType(method);
            string expected = "Touched" + (IsStay2D(method.Name) ? "2D" : "");
            if (on != null && !(IsPurrApi(on) && on.Name == expected) || handled != null)
            {
                var heard = handled?.Type ?? on;
                Report(syntax.Identifier, "PCS0519", $"`{method.Name}` can't use `{EventDisplay(heard)}`. Write `[{mark}] void {MessageSignature(method.Name)}`, or rename the method to `On{heard.Name}`.");
                return true;
            }
            return false;
        }

        // The kept pairs, as a Stay handler is handed them (Identity, Bindings). Null for any other method
        static string StaysParameter(Facts f) =>
            f.TouchName != null && IsStayMessage(f.Method.Name) ? (IsStay2D(f.Method.Name) ? "UnityStays2D " : "UnityStays ") + StaysName : null;

        // A Stay handler's line after the trigger's or the collision's (Unity.Physics.Messages, TouchHanded): nothing for
        // a pair that parted this tick
        static string StayGoneLine(IMethodSymbol method, string touch) => "if (" + StaysName + ".pairs[" + touch + ".pair].gone) return;";

        // The event a Stay hears, its class's keepers and the game's sender written (Unity.Physics.Messages,
        // TouchTrigger): the pairs of the class's entities kept as the package's Touched and Parted say they start
        // and end, those of a collision's, a trigger's or both, as its methods hear
        string StaysKept(IMethodSymbol method)
        {
            bool d2 = IsStay2D(method.Name);
            string d = d2 ? "2D" : "", box = d2 ? "Box2D" : "Box3D";
            var type = method.ContainingType;
            bool Heard(string name) => type.GetMembers(name + d).OfType<IMethodSymbol>().Any(m => !m.IsStatic && Has(m, "On") && !Has(m, "Local"));
            bool collisions = Heard("OnCollisionStay"), triggers = Heard("OnTriggerStay");
            string stayed = StaysHelpers(d2);
            // The bake marks a child collider's part that a class on its object hears touches of (Touches, `touches`)
            NoteTouchHeard(type, box + ".Touched", method.Name);
            NoteTouchHeard(type, box + ".Parted", method.Name);
            // The keepers are written with the helpers, in no namespace: the class's component named from there, and the
            // keepers' names with its namespace's, so that two classes of one name in two namespaces keep apart
            string space = SpaceOf(type);
            string component = (space == "" ? "" : space + ".") + ComponentName(type);
            string prefix = space == "" ? "" : space.Replace('.', '_') + "_";
            string kept = prefix + MessageName(type, "StaysKept" + d), parted = prefix + MessageName(type, "StaysParted" + d);
            string only = collisions && triggers ? "" : collisions ? "    if ({0}.sensor) return;\n" : "    if (!{0}.sensor) return;\n";
            string said = (collisions ? "OnCollisionStay" + d : "") + (collisions && triggers ? " and " : "") + (triggers ? "OnTriggerStay" + d : "");
            string trigger3D = !d2 && triggers
                ? "    if (pair >= 0 && touched.sensor)\n" +
                  "    {\n" +
                  "        // PhysX sends OnTriggerStay from the step a collider comes in, after its OnTriggerEnter\n" +
                  "        this.Send(" + stayed + " { other = touched.other, part = touched.part, otherPart = touched.otherPart, sensor = true, pair = pair });\n" +
                  "    }\n"
                : "";
            Use(kept,
                "// " + type.Name + "'s " + said + ": the pairs of colliders its entities touch, kept as the physics says they start and end\n" +
                "event(" + box + ".Touched touched) " + kept + "(with " + component + ", mut UnityStays" + d + " " + StaysName + ")\n" +
                "{\n" +
                string.Format(only, "touched") +
                "    " + (trigger3D != "" ? "int pair = " : "") + "UnityStayKept" + d + "(" + StaysName + ", this, touched.other, touched.part, touched.otherPart, touched.sensor);\n" +
                trigger3D +
                "}\n\n" +
                "event(" + box + ".Parted parted) " + parted + "(with " + component + ", mut UnityStays" + d + " " + StaysName + ", World world)\n" +
                "{\n" +
                string.Format(only, "parted") +
                "    UnityStayParted" + d + "(" + StaysName + ", world, this, parted.other, parted.part, parted.otherPart, parted.sensor);\n" +
                "}\n");
            identityNames.Add(kept);
            identityNames.Add(parted);
            return stayed;
        }

        // The game's own of the Stays, once a dimension: the event, the pairs, keeping one, letting one go, and the sender
        string StaysHelpers(bool d2)
        {
            string d = d2 ? "2D" : "", box = d2 ? "Box2D" : "Box3D", stayed = d2 ? StayedEvent2D : StayedEvent;
            Use("UnityStays" + d,
                "// Unity's OnCollisionStay" + d + " and OnTriggerStay" + d + ": a pair of colliders that touch, sent to the entity whose\n" +
                "// script hears it every tick they do (UnityStaysSent" + d + "), with the Touched's fields and where the pair is\n" +
                "// kept, which the handler asks first: a pair that parted this tick is gone there by then.\n" +
                "[FixedStep]\nevent " + stayed + "\n" +
                "{\n" +
                "    Entity other;\n" +
                "    Entity part;\n" +
                "    Entity otherPart;\n" +
                "    bool sensor;\n" +
                "    int pair;\n" +
                "}\n\n" +
                "// A pair of colliders that touch, of an entity whose script hears a Stay" + d + ": kept as the physics' Touched says\n" +
                "// they start, gone as its Parted says they end, and let go of at the next tick's sending.\n" +
                "struct UnityStay" + d + "\n" +
                "{\n" +
                "    Entity self;\n" +
                "    Entity other;\n" +
                "    Entity part;\n" +
                "    Entity otherPart;\n" +
                "    bool sensor;\n" +
                "    bool gone;\n" +
                "}\n\n" +
                "singleton UnityStays" + d + "\n" +
                "{\n" +
                "    List<UnityStay" + d + "> pairs;\n" +
                "}\n\n" +
                "// A pair kept: where it is, or -1 where it is kept already (an entity two of whose classes hear a Stay" + d + ")\n" +
                "int UnityStayKept" + d + "(mut UnityStays" + d + " stays, Entity self, Entity other, Entity part, Entity otherPart, bool sensor)\n" +
                "{\n" +
                "    for (int i = 0; i < stays.pairs.count; i++)\n" +
                "    {\n" +
                "        UnityStay" + d + " pair = stays.pairs[i];\n" +
                "        if (!pair.gone && pair.self == self && pair.other == other && pair.part == part && pair.otherPart == otherPart && pair.sensor == sensor)\n" +
                "        {\n" +
                "            return -1;\n" +
                "        }\n" +
                "    }\n" +
                "    stays.pairs.Add(UnityStay" + d + " { self = self, other = other, part = part, otherPart = otherPart, sensor = sensor });\n" +
                "    return stays.pairs.count - 1;\n" +
                "}\n\n" +
                "// A pair that parted, gone. The other's entity, or a part, that went while they touched is the null one in the\n" +
                "// Parted: then the pair of that part whose other has no body any more\n" +
                "void UnityStayParted" + d + "(mut UnityStays" + d + " stays, World world, Entity self, Entity other, Entity part, Entity otherPart, bool sensor)\n" +
                "{\n" +
                "    for (int i = 0; i < stays.pairs.count; i++)\n" +
                "    {\n" +
                "        mut UnityStay" + d + " pair = stays.pairs[i];\n" +
                "        if (pair.gone || pair.self != self || pair.sensor != sensor)\n" +
                "        {\n" +
                "            continue;\n" +
                "        }\n" +
                "        bool same = pair.other == other || other == default && !world.Has<" + box + ".Body>(pair.other);\n" +
                "        if (same && (pair.part == part || part == default) && (pair.otherPart == otherPart || otherPart == default))\n" +
                "        {\n" +
                "            pair.gone = true;\n" +
                "            stays.pairs[i] = pair;\n" +
                "        }\n" +
                "    }\n" +
                "}\n\n" +
                "// Whether a body is awake: a dynamic or kinematic one the step left awake; an entity's own body, or a part's\n" +
                "bool UnityStayAwake" + d + "(World world, Entity entity)\n" +
                "{\n" +
                "    if (world.TryGet<" + box + ".Body>(entity, out var body))\n" +
                "    {\n" +
                "        return body.type != " + box + ".BodyType.Static && !body.asleep;\n" +
                "    }\n" +
                "    if (world.TryGet<" + box + ".Part>(entity, out var held) && world.TryGet<" + box + ".Body>(held.of, out var whole))\n" +
                "    {\n" +
                "        return whole.type != " + box + ".BodyType.Static && !whole.asleep;\n" +
                "    }\n" +
                "    return false;\n" +
                "}\n\n" +
                "// Each kept pair sent its Stay" + d + " after the step, once the pairs that parted last tick are let go of: a\n" +
                "// collision's while one of the two bodies is awake, " + (d2 ? "a trigger's too" : "a trigger's every tick, as PhysX sends them") + "\n" +
                "[FixedStep, After(" + box + ".PhysicsStages.Step)]\n" +
                "system UnityStaysSent" + d + "(mut UnityStays" + d + " stays, World world)\n" +
                "{\n" +
                "    mut int kept = 0;\n" +
                "    for (int i = 0; i < stays.pairs.count; i++)\n" +
                "    {\n" +
                "        if (stays.pairs[i].gone)\n" +
                "        {\n" +
                "            continue;\n" +
                "        }\n" +
                "        stays.pairs[kept] = stays.pairs[i];\n" +
                "        kept += 1;\n" +
                "    }\n" +
                "    stays.pairs.Resize(kept);\n" +
                "    for (int i = 0; i < stays.pairs.count; i++)\n" +
                "    {\n" +
                "        UnityStay" + d + " pair = stays.pairs[i];\n" +
                "        if (!world.TryGet<" + box + ".Body>(pair.other, out var other))\n" +
                "        {\n" +
                "            continue;\n" +
                "        }\n" +
                "        if (" + (d2 ? "" : "pair.sensor || ") + "UnityStayAwake" + d + "(world, pair.self) || other.type != " + box + ".BodyType.Static && !other.asleep)\n" +
                "        {\n" +
                "            pair.self.Send(" + stayed + " { other = pair.other, part = pair.part, otherPart = pair.otherPart, sensor = pair.sensor, pair = i });\n" +
                "        }\n" +
                "    }\n" +
                "}\n");
            identityNames.Add("UnityStaysSent" + d);
            return stayed;
        }
    }
}
