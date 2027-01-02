// Animators: clips, transitions, blends, layers, root motion and events, and platforms Unity's own animator moves
using System;
using System.Linq;
using EngineAgainstMatch;
using UnityEditor;
using UnityEditor.Animations;
using UnityEngine;

public partial class Animators : CasesGame
{
        protected override void Make()
    {
        Clips();
        Transitions();
        Interrupted();
        Blends();
        Layers();
        Roots();
        Events();
        Bones();
        People();
        Plain();
        Plays();
        Fades();
    }

    // A scenario of one animated object. `drive` is what its Stepper is given; none has no Stepper
    static GameObject Shown(AnimatorController of, object[] drive = null, bool rootMotion = false, GameObject under = null, Vector3 at = default)
    {
        var it = Animated("Model", of, at, rootMotion, under);
        Watch(Under(it, "Arm"), "place turn");
        Watch(Under(it, "Arm/Hand"), "place");
        if (drive != null) Watch(Script(it, "Stepper", drive), "passing");
        return it;
    }

    void One(string name, string says, Action<AnimatorController, AnimatorState> set, Func<AnimationClip> clip = null, float seconds = 2.5f, object[] drive = null)
    {
        Scenario("clips/" + name, seconds, says, Place(0.1f), Turn(10)); // (Unity shows a clip's end at the tick it goes round, the match its beginning)
        var it = Controller();
        var a = State(it, "A", (clip ?? (() => Lifts()))());
        set(it, a);
        Shown(it, drive);
    }

    void Clips()
    {
        One("loops", "A clip of a second goes round.", (c, a) => { });
        One("once", "A clip that doesn't loop stays at its end.", (c, a) => { }, () => Lifts(1, false));
        One("speed_2", "Its state's Speed is 2.", (c, a) => a.speed = 2);
        One("speed_half", "...0.5.", (c, a) => a.speed = 0.5f);
        One("speed_backwards", "...-1.", (c, a) => a.speed = -1);
        One("speed_0", "...0, with a Cycle Offset of 0.3.", (c, a) => { a.speed = 0; a.cycleOffset = 0.3f; });
        One("cycle_offset", "A Cycle Offset of 0.3.", (c, a) => a.cycleOffset = 0.3f);
        One("speed_parameter", "Its speed is times a parameter that grows.", (c, a) => { a.speedParameterActive = true; a.speedParameter = "speed"; }, null, 2.5f, new object[] { "value", 0.5f, "change", 0.01f });
        One("time_parameter", "Its Motion Time is a parameter that grows.", (c, a) => { a.timeParameterActive = true; a.timeParameter = "speed"; }, null, 1.5f, new object[] { "change", 0.01f });
        One("speed_by_code", "Code sets the animator's speed to 2 at tick 20.", (c, a) => { }, null, 1.5f, new object[] { "speedAt", 20, "toSpeed", 2f });
        One("stopped_by_code", "...to 0.", (c, a) => { }, null, 1.5f, new object[] { "speedAt", 20, "toSpeed", 0f });
        One("eased", "Eased curves.", (c, a) => { }, () => Clip("Eased", true, ("Arm", "m_LocalPosition.x", AnimationCurve.EaseInOut(0, 0, 1, 2)), ("Arm", "m_LocalScale.y", AnimationCurve.EaseInOut(0, 1, 1, 2))));
        One("stepped", "Curves that jump.", (c, a) => { }, () => Clip("Jumps", true, ("Arm", "m_LocalPosition.x", AnimationCurve.Constant(0, 0.5f, 1)), ("Arm", "m_LocalPosition.y", new AnimationCurve(new Keyframe(0, 0, 0, float.PositiveInfinity), new Keyframe(0.33f, 1, float.PositiveInfinity, float.PositiveInfinity), new Keyframe(1, 2, float.PositiveInfinity, 0)))));
        One("turns_far", "Euler curves that turn 360 degrees.", (c, a) => { }, () => Clip("Turns", true, ("Arm", "localEulerAnglesRaw.z", Line(0, 360, 1)), ("Arm", "localEulerAnglesRaw.x", Line(0, 30, 1))), 0.9f);
        One("quaternions", "Curves of a quaternion.", (c, a) => { }, () => Clip("Turns", true, ("Arm", "m_LocalRotation.x", Line(0, 0, 1)), ("Arm", "m_LocalRotation.y", Line(0, 0.7071f, 1)), ("Arm", "m_LocalRotation.z", Line(0, 0, 1)), ("Arm", "m_LocalRotation.w", Line(1, 0.7071f, 1))));
        One("two_bones", "Curves of the arm and the hand.", (c, a) => { }, () => Clip("Two", true, ("Arm", "localEulerAnglesRaw.z", Line(0, 90, 1)), ("Arm/Hand", "m_LocalPosition.x", Line(0, 1, 0.5f))));
        One("odd_length", "A clip of 0.37 s.", (c, a) => { }, () => Lifts(0.37f));
        One("no_clip", "A state with no clip.", (c, a) => a.motion = null);
        One("loop_pose", "Loop Pose on: the clip's end goes over into its beginning.", (c, a) => LoopsPose(a));
        foreach (var kind in new[] { "tilted", "mirrored", "uneven", "turned_uneven" })
        {
            Scenario($"clips/under_{kind}", 1.2f, $"An animated object under a plain parent that is {kind.Replace('_', ' ')}.", Place(0.12f), Turn(5));
            var it = Controller();
            State(it, "A", Lifts());
            Shown(it, null, false, Parent(kind), V(1, 0, 0));
        }
        Scenario("clips/off_and_on", 1, "Its object is turned off and on: Unity begins it again.", Place(0.05f), Turn(3));
        var made = Controller();
        State(made, "A", Lifts());
        Script(Thing("Toggler"), "Toggler", "target", Script(Shown(made), "Life"), "how", 0);
        Scenario("clips/state_it_has_not", 1, "Its script asks whether it's in a state that its controller doesn't have, as one of several enemies' may.", Place(0.05f), Turn(3));
        made = Controller();
        State(made, "A", Lifts());
        Watch(Script(Shown(made), "StateStepper"), "inA inB");
        Scenario("clips/moving_object", 1.2f, "A script moves an animated object.", Place(0.12f), Turn(5));
        made = Controller();
        State(made, "A", Lifts());
        Script(Shown(made), "Mover", "move", V(2, 0, 0), "turn", V(0, 90, 0));
    }

    void Way(string name, string says, Action<AnimatorController, AnimatorState, AnimatorState> set, object[] drive, float seconds = 2, bool loops = true, object[] states = null)
    {
        Scenario("transitions/" + name, seconds, says, Place(0.06f), Turn(4));
        if (name != "first_tick") After(0.06f);
        var it = Controller();
        AnimatorState a = State(it, "A", Slides(1, loops)), b = State(it, "B", Lifts(0.8f, loops));
        set(it, a, b);
        Watch(Script(Shown(it, drive), "StateStepper", states ?? new object[0]), "inA inB toB");
    }

    void Transitions()
    {
        var go = new object[] { "goAt", 20 };
        Way("first_tick", "Its script asks which state it's in from the first tick on.", (c, a, b) => { }, new object[0], 0.5f);
        Way("fixed", "A trigger at tick 20, with 0.2 s to pass over.", (c, a, b) => To(a.AddTransition(b)), go);
        Way("at_once", "...none.", (c, a, b) => To(a.AddTransition(b), 0), go);
        Way("normalized", "...half of A's length.", (c, a, b) => To(a.AddTransition(b), 0.5f, false), go);
        Way("normalized_speed", "...half of A's length, whose Speed is 2.", (c, a, b) => { a.speed = 2; To(a.AddTransition(b), 0.5f, false); }, go);
        Way("fixed_speed", "0.4 s to pass over from a state whose Speed is 2.", (c, a, b) => { a.speed = 2; To(a.AddTransition(b), 0.4f); }, go);
        Way("offset", "B begins at its half.", (c, a, b) => To(a.AddTransition(b), 0.2f, true, 0.5f), go);
        Way("long", "1.5 s to pass over: longer than either clip.", (c, a, b) => To(a.AddTransition(b), 1.5f), go, 3);
        Way("exit_time", "At 0.75 of A, by no condition.", (c, a, b) => To(a.AddTransition(b), 0.2f, true, 0, 0.75f, null), new object[0], 1.4f);
        Way("exit_time_over", "At 1.5 of A.", (c, a, b) => To(a.AddTransition(b), 0.2f, true, 0, 1.5f, null), new object[0], 2.5f);
        Way("exit_time_once", "At 1 of an A that doesn't loop.", (c, a, b) => To(a.AddTransition(b), 0, true, 0, 1, null), new object[0], 2, false);
        Way("exit_time_and_trigger", "At 0.75 of A, once the trigger is set, which it is after that: in the next round.", (c, a, b) => To(a.AddTransition(b), 0.2f, true, 0, 0.75f), new object[] { "goAt", 42 }, 2.4f);
        Way("round", "A to B and back, each at its end.", (c, a, b) => { To(a.AddTransition(b), 0.1f, true, 0, 1, null); To(b.AddTransition(a), 0.1f, true, 0, 1, null); }, new object[0], 4);
        Way("round_at_once", "...with nothing to pass over.", (c, a, b) => { To(a.AddTransition(b), 0, true, 0, 1, null); To(b.AddTransition(a), 0, true, 0, 1, null); }, new object[0], 4);
        Way("bool", "A bool on at tick 15 and off at 50.", (c, a, b) => { To(a.AddTransition(b), 0.2f, true, 0, -1, "on"); To(b.AddTransition(a), 0.2f, true, 0, -1, null).AddCondition(AnimatorConditionMode.IfNot, 0, "on"); }, new object[] { "onAt", 15, "offAt", 50 });
        Way("greater", "As a float goes past 0.5.", (c, a, b) => To(a.AddTransition(b), 0.1f, true, 0, -1, null).AddCondition(AnimatorConditionMode.Greater, 0.5f, "speed"), new object[] { "change", 0.02f });
        Way("two_conditions", "A bool and a trigger, the trigger first: it waits.", (c, a, b) => To(a.AddTransition(b), 0.1f).AddCondition(AnimatorConditionMode.If, 0, "on"), new object[] { "goAt", 10, "onAt", 30 });
        Way("first_of_two", "Two that may go: the one above goes.", (c, a, b) => { To(a.AddTransition(b), 0.4f); To(a.AddTransition(State(c, "C", Clip("Back", true, ("Arm", "m_LocalPosition.z", Line(0, 1, 1))))), 0.1f); }, go);
        Way("any_state", "From Any State.", (c, a, b) => To(c.layers[0].stateMachine.AddAnyStateTransition(b), 0.2f).canTransitionToSelf = false, new object[] { "goAt", 20, "againAt", 45 });
        Way("any_state_self", "From Any State, itself too.", (c, a, b) => To(c.layers[0].stateMachine.AddAnyStateTransition(b), 0.2f).canTransitionToSelf = true, new object[] { "goAt", 20, "againAt", 45 });
        Way("self", "From A to itself.", (c, a, b) => To(a.AddTransition(a), 0.2f), go);
        Way("exit", "To Exit: back to the entry.", (c, a, b) => { To(a.AddTransition(b)); To(b.AddExitTransition(), 0.1f, true, 0, 1, null); }, go, 3);
        // Entry has a way to B, whose bool is on from the start. Unity 6.4 has a setting for what it did before: to begin in A
        foreach (var asked in new[] { false, true })
        {
#if !UNITY_6000_4_OR_NEWER
            if (asked) continue;
#endif
            Way(asked ? "entry_at_start" : "entry_later", asked ? "Evaluate Transitions On Start: Entry's way to B goes at the start." : "Entry's way to B goes as A goes to Exit, and not at the start.", (c, a, b) =>
            {
                var all = c.parameters;
                foreach (var p in all) p.defaultBool = p.name == "on";
                c.parameters = all;
                c.layers[0].stateMachine.AddEntryTransition(b).AddCondition(AnimatorConditionMode.If, 0, "on");
                To(a.AddExitTransition(), 0.2f);
#if UNITY_6000_4_OR_NEWER
                c.evaluateEntryTransitionsOnStart = asked;
#endif
            }, go);
        }
        Way("machine", "Into a state machine under this one, and out of it.", (c, a, b) =>
        {
            var under = c.layers[0].stateMachine.AddStateMachine("Under");
            var inner = under.AddState("C");
            inner.motion = Clip("Back", false, ("Arm", "m_LocalPosition.z", Line(0, 1, 0.5f)));
            To(a.AddTransition(under), 0.1f);
            To(inner.AddExitTransition(), 0.1f, true, 0, 1, null);
            c.layers[0].stateMachine.AddStateMachineTransition(under, b);
        }, go, 2.5f);
        Way("no_write_defaults", "Write Defaults off, of two states that move the same arm.", (c, a, b) => { a.writeDefaultValues = b.writeDefaultValues = false; To(a.AddTransition(b)); }, go);
        foreach (var on in new[] { true, false })
            Way(on ? "write_defaults_hand" : "no_write_defaults_hand", on ? "To a state that moves the hand alone: the arm goes back." : "...with Write Defaults off: the arm stays as A left it.", (c, a, b) =>
            {
                b.motion = Clip("Grabs", true, ("Arm/Hand", "m_LocalPosition.z", Line(0, 1, 1)));
                a.writeDefaultValues = b.writeDefaultValues = on;
                To(a.AddTransition(b));
            }, go);
        Way("play", "Play(B) from its quarter at tick 20.", (c, a, b) => { }, new object[0], 0.9f, true, new object[] { "playAt", 20 });
        Way("cross_fade", "CrossFade(B) of 0.3 of A at tick 20.", (c, a, b) => { }, new object[0], 1.1f, true, new object[] { "fadeAt", 20 });
        Way("trigger_twice", "The trigger is set twice before it's used: once is left.", (c, a, b) => { To(a.AddTransition(b), 0.4f); To(b.AddTransition(a), 0.2f); }, new object[] { "goAt", 20, "againAt", 25 });
        Way("mute", "One that is muted.", (c, a, b) => To(a.AddTransition(b)).mute = true, go);
    }

    void Interrupted()
    {
        foreach (var source in (TransitionInterruptionSource[])Enum.GetValues(typeof(TransitionInterruptionSource)))
        {
            foreach (var ordered in new[] { true, false })
            {
                Way($"interrupted_{source.ToString().ToLower()}{(ordered ? "" : "_unordered")}", $"A to B in 0.6 s, and a bool half way there that A and B each have a way to C by: Interruption Source {source}{(ordered ? "" : ", Ordered Interruption off")}.", (c, a, b) =>
                {
                    var other = State(c, "C", Clip("Back", true, ("Arm", "m_LocalPosition.z", Line(0, 1, 1))));
                    var way = To(a.AddTransition(b), 0.6f);
                    way.interruptionSource = source;
                    way.orderedInterruption = ordered;
                    To(a.AddTransition(other), 0.3f, true, 0, -1, "on");
                    To(b.AddTransition(other), 0.1f, true, 0.5f, -1, "on");
                }, new object[] { "goAt", 10, "onAt", 25 });
            }
        }
    }

    void Blend(string name, string says, Func<BlendTree> tree, object[] drive, float seconds = 2)
    {
        Scenario("blends/" + name, seconds, says, Place(0.04f), Turn(4));
        var it = Controller();
        var made = tree();
        made.name = "Blend";
        made.hideFlags = HideFlags.HideInHierarchy;
        AssetDatabase.AddObjectToAsset(made, it);
        State(it, "A", made);
        Shown(it, drive);
    }

    static AnimationClip Still(string name, float x, float y, float seconds = 1) => Clip(name, true, ("Arm", "m_LocalPosition.x", Line(x, x, seconds)), ("Arm", "m_LocalPosition.y", Line(y, y + 0.5f, seconds)));

    void Blends()
    {
        BlendTree Along(params (AnimationClip clip, float at)[] all)
        {
            var tree = new BlendTree { blendType = BlendTreeType.Simple1D, blendParameter = "speed", useAutomaticThresholds = false };
            foreach (var (clip, at) in all) tree.AddChild(clip, at);
            return tree;
        }

        BlendTree Over(BlendTreeType type, params (AnimationClip clip, Vector2 at)[] all)
        {
            var tree = new BlendTree { blendType = type, blendParameter = "speed", blendParameterY = "side" };
            foreach (var (clip, at) in all) tree.AddChild(clip, at);
            return tree;
        }

        Blend("along", "Two clips by a float of 0.3.", () => Along((Still("Low", 0, 0), 0), (Still("High", 1, 1), 1)), new object[] { "value", 0.3f });
        Blend("along_past_its_end", "...of 5.", () => Along((Still("Low", 0, 0), 0), (Still("High", 1, 1), 1)), new object[] { "value", 5f });
        Blend("along_moving", "Three clips by a float that grows.", () => Along((Still("Low", 0, 0), 0), (Still("Mid", 1, 0), 0.5f), (Still("High", 1, 1), 1)), new object[] { "change", 0.01f });
        Blend("along_lengths", "Two clips of 1 s and 0.4 s by 0.5: they go in step.", () => Along((Still("Slow", 0, 0, 1), 0), (Still("Fast", 1, 1, 0.4f), 1)), new object[] { "value", 0.5f });
        Blend("along_speeds", "A child's own speed of 2.", () =>
        {
            var tree = Along((Still("Slow", 0, 0, 1), 0), (Still("Fast", 1, 1, 1), 1));
            var its = tree.children;
            its[1].timeScale = 2;
            its[1].cycleOffset = 0.25f;
            tree.children = its;
            return tree;
        }, new object[] { "value", 0.5f });
        var five = new (Func<AnimationClip>, Vector2)[] { (() => Still("Idle", 0, 0), V(0, 0)), (() => Still("North", 0, 1), V(0, 1)), (() => Still("South", 0, -1), V(0, -1)), (() => Still("East", 1, 0), V(1, 0)), (() => Still("West", -1, 0), V(-1, 0)) };
        foreach (var type in new[] { BlendTreeType.SimpleDirectional2D, BlendTreeType.FreeformDirectional2D, BlendTreeType.FreeformCartesian2D })
        {
            foreach (var (x, y) in new[] { (0.3f, 0.4f), (1.5f, -0.5f) })
                Blend($"{type.ToString().ToLower()}_{(x < 1 ? "inside" : "outside")}", $"Five clips in a {type} by ({x}, {y}).", () => Over(type, Array.ConvertAll(five, f => (f.Item1(), f.Item2))), new object[] { "value", x, "side", y }, 1.2f);
        }
        Blend("direct", "A Direct tree of two, each by a parameter.", () =>
        {
            var tree = new BlendTree { blendType = BlendTreeType.Direct };
            tree.AddChild(Still("East", 1, 0));
            tree.AddChild(Still("North", 0, 1));
            var its = tree.children;
            its[0].directBlendParameter = "speed";
            its[1].directBlendParameter = "side";
            tree.children = its;
            return tree;
        }, new object[] { "value", 0.3f, "side", 0.7f }, 1.2f);
    }

    void Layered(string name, string says, Action<AnimatorControllerLayer> set, bool masked = false, bool weighed = false)
    {
        Scenario("layers/" + name, 1.5f, says, Place(0.05f), Turn(3));
        var it = Controller();
        State(it, "A", Clip("Base", true, ("Arm", "localEulerAnglesRaw.z", Line(0, 90, 1)), ("Arm/Hand", "m_LocalPosition.x", Line(0, 0, 1))));
        var machine = new AnimatorStateMachine { name = "Upper", hideFlags = HideFlags.HideInHierarchy };
        AssetDatabase.AddObjectToAsset(machine, it);
        var layer = new AnimatorControllerLayer { name = "Upper", defaultWeight = 1, stateMachine = machine };
        set(layer);
        if (masked)
        {
            var mask = new AvatarMask { transformCount = 3 };
            foreach (var (path, i) in new[] { ("", 0), ("Arm", 1), ("Arm/Hand", 2) })
            {
                mask.SetTransformPath(i, path);
                mask.SetTransformActive(i, i == 2);
            }
            layer.avatarMask = Saved(mask, "Mask", "mask");
        }
        it.AddLayer(layer);
        State(it, "A", Clip("Upper", true, ("Arm", "localEulerAnglesRaw.z", Line(0, -45, 1)), ("Arm/Hand", "m_LocalPosition.x", Line(0, 1, 1))), 1);
        var made = Shown(it, new object[0]);
        if (weighed) Script(made, "Weigher");
    }

    void Layers()
    {
        Layered("over", "A second layer over the first.", l => { });
        Layered("half", "...with a Weight of 0.5.", l => l.defaultWeight = 0.5f);
        Layered("none", "...of 0.", l => l.defaultWeight = 0);
        Layered("masked", "...masked to the hand.", l => { }, true);
        Layered("added", "An additive one.", l => l.blendingMode = AnimatorLayerBlendingMode.Additive);
        Layered("added_half", "An additive one with a Weight of 0.5.", l => { l.blendingMode = AnimatorLayerBlendingMode.Additive; l.defaultWeight = 0.5f; });
        Layered("weight_by_code", "Code gives it a weight of 1 at tick 25.", l => l.defaultWeight = 0, false, true);
    }

    void Root(string name, string says, (string, string, AnimationCurve)[] curves, Func<GameObject> under = null, Func<GameObject, GameObject> with = null, float seconds = 2.5f, bool rootMotion = true, params Allowed[] allow)
    {
        Scenario("root/" + name, seconds, says, allow.Length > 0 ? allow : new[] { Place(0.05f), Turn(3) });
        var it = Controller();
        State(it, "A", Clip("Walks", true, curves));
        var made = Animated("Model", it, V(1, 0, 0), rootMotion, under?.Invoke());
        Watch(with != null ? with(made) : made, "place turn");
    }

    static GameObject Stands(GameObject it, float turned)
    {
        it.transform.localEulerAngles = V(0, turned);
        return it;
    }

    static GameObject Tilts(GameObject it)
    {
        it.transform.localEulerAngles = V(10, 20, 30);
        return it;
    }

    // Turned about every axis and sized in one that's turned, flipped and uneven
    static GameObject Flipped(bool uneven)
    {
        var outer = Thing("Outer", V(1, 0), V(10, 40, -20));
        outer.transform.localScale = uneven ? V(-3, 1, 0.5f) : V(-1, 1, 1);
        var inner = Thing("Inner", V(1, 0), V(20, 60, -30), outer);
        if (uneven) inner.transform.localScale = V(1, 2, 0.75f);
        return inner;
    }

    void Roots()
    {
        var walks = new[] { ("", "m_LocalPosition.x", Line(0, 0, 1)), ("", "m_LocalPosition.y", Line(0, 0, 1)), ("", "m_LocalPosition.z", Line(0, 2, 1)) };
        var turns = new[] { ("", "m_LocalPosition.x", Line(0, 0, 1)), ("", "m_LocalPosition.y", Line(0, 0, 1)), ("", "m_LocalPosition.z", Line(0, 2, 1)), ("", "localEulerAnglesRaw.x", Line(0, 0, 1)), ("", "localEulerAnglesRaw.y", Line(0, 90, 1)), ("", "localEulerAnglesRaw.z", Line(0, 0, 1)) };
        Root("walks", "A clip with root motion walks 2 m a round.", walks);
        Root("turns", "...and turns a quarter a round.", turns);
        Root("off", "Apply Root Motion is off: the clip places the object itself.", walks, null, null, 2.5f, false);
        foreach (var kind in new[] { "tilted", "scaled", "mirrored", "uneven" }) Root($"under_{kind}", $"The same under a plain parent that is {kind}.", turns, () => Parent(kind));
        Root("scaled", "On an object scaled 2.", walks, null, it => { it.transform.localScale = V(2, 2, 2); return it; });
        Root("with_body", "On a body, on a floor.", walks, () => { Ground(); return null; }, it => Upright(it, 0.5f), 2, true, Place(0.15f, 2), Turn(4, 2));
        Root("into_a_wall", "On a body, into a wall.", walks, () => { Ground(); Box("Wall", V(1, 1, 3), V(4, 2, 1)); return null; }, it => Upright(it, 0.52f), 2.5f, true, Place(0.15f, 3), Turn(6, 3));
        // How far it goes under what has a scale of its own, an object that stands turned in there and one that turns as it goes
        Root("turned_under_uneven", "An object that stands a quarter turned under an uneven parent.", walks, () => Parent("uneven"), it => Stands(it, 90));
        Root("tilted_under_uneven", "...tilted.", turns, () => Parent("uneven"), it => { it.transform.localEulerAngles = V(20, 40, 10); return it; });
        Root("under_two", "...under a turned parent in an uneven one.", turns, () => Thing("Inner", V(1, 0), V(0, 60), Parent("uneven")));
        Root("sized_under_uneven", "...with a scale of its own.", turns, () => Parent("uneven"), it => { it.transform.localScale = V(0.5f, 1, 2); return it; });
        Root("body_under_scaled", "On a body under a parent scaled 2.", walks, () => Parent("scaled"), it => Body(it, 1, false), 2.5f, true, Place(0.15f, 2), Turn(4, 2));
        Root("body_under_uneven", "...under an uneven one.", turns, () => Parent("uneven"), it => Body(it, 1, false), 2.5f, true, Place(0.15f, 2), Turn(4, 2));
        Root("body_under_two", "...under a turned one in an uneven one.", turns, () => Thing("Inner", V(1, 0), V(0, 60), Parent("uneven")), it => Body(it, 1, false), 2.5f, true, Place(0.15f, 2), Turn(4, 2));
        Root("body_turned_under_uneven", "...that stands a quarter turned there.", walks, () => Parent("uneven"), it => Body(Stands(it, 90), 1, false), 2.5f, true, Place(0.15f, 2), Turn(4, 2));
        Root("kinematic_under_uneven", "On a kinematic body under an uneven parent.", turns, () => Parent("uneven"), it => Body(it, 1, false, true), 2.5f, true, Place(0.15f, 2), Turn(4, 2));
        Root("controller_under_two", "On a CharacterController under a turned parent in an uneven one.", turns, () => { Ground(-0.1875f); return Thing("Inner", V(1, 0), V(0, 60), Parent("uneven")); }, it => { it.AddComponent<CharacterController>().center = V(0, 1.08f); return it; }, 2, true, Place(0.1f, 2), Turn(4, 2));
        Root("body_under_flipped", "On a body that stands tilted under a flipped parent.", turns, () => Parent("mirrored"), it => Body(Tilts(it), 1, false), 2.5f, true, Place(0.15f, 2), Turn(4, 2));
        Root("kinematic_under_flipped", "...on a kinematic one.", turns, () => Parent("mirrored"), it => Body(Tilts(it), 1, false, true), 2.5f, true, Place(0.15f, 2), Turn(4, 2));
        Root("under_two_flipped", "Under a turned parent in a flipped one.", turns, () => Flipped(false));
        Root("under_two_flipped_uneven", "...that are both uneven.", turns, () => Flipped(true), Tilts);
        Root("kinematic_under_two_flipped", "On a kinematic body that stands tilted under a turned parent in a flipped one, both uneven.", turns, () => Flipped(true), it => Body(Tilts(it), 1, false, true), 2.5f, true, Place(0.15f, 2), Turn(4, 2));
        Root("controller_under_two_flipped", "On a CharacterController that stands turned under a turned parent in a flipped one.", turns, () => { Ground(); return Thing("Inner", V(1, 0), V(0, 60), Parent("mirrored")); }, it => { Stands(it, 30).AddComponent<CharacterController>().center = V(0, 1.08f); return it; }, 2, true, Place(0.1f, 2), Turn(4, 2));
        Root("controller_scaled", "On a CharacterController scaled 1.5.", walks, () => { Ground(); return null; }, it => { it.transform.localScale = V(1.5f, 1.5f, 1.5f); it.AddComponent<CharacterController>().center = V(0, 1.08f); return it; }, 2, true, Place(0.1f, 2), Turn(4, 2));
        Root("controller_under_scaled", "...under a parent scaled 2.", walks, () => { Ground(); return Parent("scaled"); }, it => { it.AddComponent<CharacterController>().center = V(0, 1.08f); return it; }, 2, true, Place(0.1f, 2), Turn(4, 2));
        Root("kinematic", "On a kinematic body.", walks, null, it => Body(it, 1, false, true));
        Root("with_controller", "On a CharacterController.", walks, () => { Ground(); return null; }, it => { it.AddComponent<CharacterController>().center = V(0, 1.08f); return it; }, 2, true, Place(0.1f, 2), Turn(4, 2));
    }

    // A body that doesn't fall over, its box this high
    static GameObject Upright(GameObject it, float high)
    {
        it.AddComponent<BoxCollider>().center = V(0, high);
        Body(it).GetComponent<Rigidbody>().constraints = RigidbodyConstraints.FreezeRotation;
        return it;
    }

    void Heard(string name, string says, Action<AnimatorController, AnimatorState> set, float[] at, object[] drive = null, float seconds = 2.6f)
    {
        Scenario("events/" + name, seconds, says, Place(0.06f), Count(1));
        var it = Controller();
        set(it, State(it, "A", Slides(1, true, at)));
        Watch(Script(Animated("Model", it), "Stepper", drive ?? new object[0]), "steps");
    }

    void Events()
    {
        Heard("middle", "An event at the clip's half, as it goes round.", (c, a) => { }, new[] { 0.5f });
        Heard("start", "...at its start.", (c, a) => { }, new[] { 0f });
        Heard("end", "...at its end.", (c, a) => { }, new[] { 1f });
        Heard("both_ends", "...at both.", (c, a) => { }, new[] { 0f, 1f });
        Heard("close", "Three within a tick, one of a tick's own time.", (c, a) => { }, new[] { 0.301f, 0.305f, 0.31f, 0.4f });
        Heard("speed_3", "At a Speed of 3.", (c, a) => a.speed = 3, new[] { 0.5f, 0.9f });
        Heard("backwards", "At a Speed of -1.", (c, a) => a.speed = -1, new[] { 0.3f });
        Heard("leaving", "Events of a clip that is passed over from, and of the next.", (c, a) => To(a.AddTransition(State(c, "B", Lifts(1, true, 0.1f, 0.2f, 0.3f))), 0.4f), new[] { 0.45f, 0.55f, 0.65f }, new object[] { "goAt", 20 });
        Heard("cut", "The same with nothing to pass over.", (c, a) => To(a.AddTransition(State(c, "B", Lifts(1, true, 0f, 0.21f, 0.31f))), 0), new[] { 0.39f, 0.41f, 0.55f }, new object[] { "goAt", 20 });
        Heard("cycle_offset", "With a Cycle Offset of 0.6.", (c, a) => a.cycleOffset = 0.6f, new[] { 0.5f, 0.6f });
        Heard("blended", "Events of two clips of a blend, one of no weight.", (c, a) =>
        {
            var tree = new BlendTree { name = "Blend", blendType = BlendTreeType.Simple1D, blendParameter = "speed", useAutomaticThresholds = false, hideFlags = HideFlags.HideInHierarchy };
            AssetDatabase.AddObjectToAsset(tree, c);
            tree.AddChild(Lifts(1, true, 0.2f), 0);
            tree.AddChild(a.motion, 1);
            a.motion = tree;
        }, new[] { 0.6f }, new object[] { "value", 0f });
        Heard("low_weight", "An event in the first ticks of a long way over, where its clip weighs little.", (c, a) => To(a.AddTransition(State(c, "B", Lifts(1, true, 0.05f))), 1), new float[0], new object[] { "goAt", 20 });
    }

    void Bones()
    {
        Scenario("bones/read", 0.9f, "A script reads where a hand is: the page says when.", Number(0.05f));
        var it = Controller();
        State(it, "A", Lifts());
        var model = Animated("Model", it);
        Watch(Script(Thing("Reader"), "BoneReader", "hand", Under(model, "Arm/Hand")), "at up");
        Scenario("bones/held", 1.2f, "A plain object under a hand goes with it.", Place(0.1f), Turn(5));
        it = Controller();
        State(it, "A", Lifts());
        Watch(Thing("Sword", V(0.5f, 0), V(0, 0, 45), Under(Animated("Model", it), "Arm/Hand")), "place turn");
        Scenario("bones/hitbox", 1.2f, "A trigger on a hand, a kinematic body, reaches a ball.", Count(2));
        it = Controller();
        State(it, "A", Lifts());
        var hand = Under(Animated("Model", it), "Arm/Hand");
        Script(Body(Trigger(Box("Hit", default, V(0.3f, 0.3f, 0.3f), default, hand)), 1, false, true), "Mover", "until", 0);
        Watch(Script(Body(Ball("Ball", V(-1, 0.6f), 0.2f), 1, false), "Listener"), "cameIn wentOut");
    }

    // A human of boxes: the bones a humanoid avatar must have
    static GameObject Human(string name)
    {
        var made = new GameObject(name);
        var hips = Thing("Hips", V(0, 1), default, made);
        var spine = Thing("Spine", V(0, 0.2f), default, hips);
        Thing("Head", V(0, 0.5f), default, spine);
        foreach (var (side, x) in new[] { ("Left", -1f), ("Right", 1f) })
        {
            Thing(side + "Foot", V(0, -0.45f), default, Thing(side + "LowerLeg", V(0, -0.45f), default, Thing(side + "UpperLeg", V(0.1f * x, 0), default, hips)));
            Thing(side + "Hand", V(0.25f * x, 0), default, Thing(side + "LowerArm", V(0.25f * x, 0), default, Thing(side + "UpperArm", V(0.2f * x, 0.4f), default, spine)));
        }
        return made;
    }

    static void LoopsPose(AnimatorState of)
    {
        var clip = (AnimationClip)of.motion;
        var settings = AnimationUtility.GetAnimationClipSettings(clip);
        settings.loopBlend = true;
        AnimationUtility.SetAnimationClipSettings(clip, settings);
        EditorUtility.SetDirty(clip);
    }

    void Person(string name, string says, Action<AnimatorState> set, bool rootMotion = false, params (string, string, AnimationCurve)[] curves) => Person(name, says, (c, a) => set(a), rootMotion, curves);

    void Person(string name, string says, Action<AnimatorController, AnimatorState> set, bool rootMotion, params (string, string, AnimationCurve)[] curves)
    {
        Scenario("people/" + name, 1.5f, says, Place(0.07f), Turn(5));
        var model = Human("PersonModel");
        var bones = new System.Collections.Generic.List<HumanBone>();
        var skeleton = new System.Collections.Generic.List<SkeletonBone>();
        foreach (var t in model.GetComponentsInChildren<Transform>())
        {
            skeleton.Add(new SkeletonBone { name = t.name, position = t.localPosition, rotation = t.localRotation, scale = t.localScale });
            if (t != model.transform) bones.Add(new HumanBone { boneName = t.name, humanName = t.name, limit = new HumanLimit { useDefaultValues = true } });
        }
        var avatar = AvatarBuilder.BuildHumanAvatar(model, new HumanDescription { human = bones.ToArray(), skeleton = skeleton.ToArray(), upperArmTwist = 0.5f, lowerArmTwist = 0.5f, upperLegTwist = 0.5f, lowerLegTwist = 0.5f, armStretch = 0.05f, legStretch = 0.05f });
        if (!avatar.isValid || !avatar.isHuman) throw new Exception("the avatar of boxes is no human's");
        avatar.name = "PersonAvatar";
        var path = Asset("PersonModel", "prefab");
        Rigged(model, avatar, path);
        var it = Controller();
        var a = State(it, "A", Clip("Waves", true, curves));
        set(it, a);
        var person = Played(Human("Person"), path, it, default, rootMotion, null);
        Watch(person, "place turn");
        foreach (var t in person.GetComponentsInChildren<Transform>()) if (t != person.transform) Watch(t.gameObject, "place");
    }

    void People()
    {
        var waves = new[] { ("", "Left Arm Down-Up", Line(-0.5f, 0.8f, 1)), ("", "Left Forearm Stretch", Line(1, 0, 1)), ("", "Right Upper Leg Front-Back", Line(0, 1, 1)), ("", "RootT.x", Line(0, 0, 1)), ("", "RootT.y", Line(1, 1, 1)), ("", "RootT.z", Line(0, 0, 1)), ("", "RootQ.x", Line(0, 0, 1)), ("", "RootQ.y", Line(0, 0, 1)), ("", "RootQ.z", Line(0, 0, 1)), ("", "RootQ.w", Line(1, 1, 1)) };
        Person("waves", "A humanoid lifts its left arm and right leg.", a => { }, false, waves);
        Person("mirrored", "The same state with Mirror on.", a => a.mirror = true, false, waves);
        Person("cycle_offset", "...with a Cycle Offset of 0.4.", a => a.cycleOffset = 0.4f, false, waves);
        Person("loop_pose", "...whose clip has Loop Pose on.", LoopsPose, false, waves);
        var steps = waves.Concat(new[] { ("", "LeftFootT.x", Line(-0.1f, -0.1f, 1)), ("", "LeftFootT.y", Line(-0.8f, -0.6f, 1)), ("", "LeftFootT.z", Line(0.1f, 0.4f, 1)), ("", "LeftFootQ.x", Line(0, 0, 1)), ("", "LeftFootQ.y", Line(0, 0, 1)), ("", "LeftFootQ.z", Line(0, 0, 1)), ("", "LeftFootQ.w", Line(1, 1, 1)) }).ToArray();
        Person("foot_goals", "...whose clip says where its left foot goes, which nothing asks for.", a => { }, false, steps);
        Person("foot_ik", "...with Foot IK on: the foot goes there.", a => a.iKOnFeet = true, false, steps);
        var walks = (( string, string, AnimationCurve)[])waves.Clone();
        walks[3] = ("", "RootT.x", Line(0, 0.5f, 1));
        walks[5] = ("", "RootT.z", Line(0, 2, 1));
        Person("walks", "...whose root goes ahead and to a side, Apply Root Motion on.", a => { }, true, walks);
        Person("walks_mirrored", "...with Mirror on.", a => a.mirror = true, true, walks);
        foreach (var root in new[] { false, true })
        {
            Person(root ? "upper_body_and_root" : "upper_body", root ? "...whose mask has the root too: the legs turn with it." : "A layer over the legs' bends the spine, by a mask without legs or root.", (c, a) =>
            {
                var mask = new AvatarMask();
                for (var part = AvatarMaskBodyPart.Root; part < AvatarMaskBodyPart.LastBodyPart; part++)
                    mask.SetHumanoidBodyPartActive(part, part == AvatarMaskBodyPart.Root ? root : part != AvatarMaskBodyPart.LeftLeg && part != AvatarMaskBodyPart.RightLeg);
                c.AddLayer("Upper");
                var layers = c.layers;
                layers[1].defaultWeight = 1;
                layers[1].avatarMask = Saved(mask, "Mask", "mask");
                c.layers = layers;
                State(c, "Bends", Clip("Bends", true, ("", "Spine Left-Right", Line(0, 0.8f, 1)), ("", "Right Arm Down-Up", Line(-0.5f, 0.5f, 1)), ("", "RootT.x", Line(0, 0, 1)), ("", "RootT.y", Line(1, 0.8f, 1)), ("", "RootT.z", Line(0, 0, 1)),
                    ("", "RootQ.x", Line(0.2f, 0.2f, 1)), ("", "RootQ.y", Line(0, 0, 1)), ("", "RootQ.z", Line(0, 0, 1)), ("", "RootQ.w", Line(0.98f, 0.98f, 1))), 1);
            }, false, waves);
        }
    }

    // Unity's own Animator, on an object no simulated code knows of
    void Plain()
    {
        AnimatorController Going(string member, float far, float seconds = 2)
        {
            var it = Controller();
            State(it, "A", Clip("Goes", true, ("", "m_LocalPosition." + member, new AnimationCurve(new Keyframe(0, 0), new Keyframe(seconds / 2, far), new Keyframe(seconds, 0)))));
            return it;
        }

        GameObject Moved(GameObject on, AnimatorController by)
        {
            var animator = on.AddComponent<Animator>();
            animator.runtimeAnimatorController = by;
            animator.cullingMode = AnimatorCullingMode.AlwaysAnimate;
            return Unitys(on);
        }

        Scenario("plain/lift", 2, "Unity's own Animator lifts a platform with a collider and no body, with a ball on it.", Place(0.25f, 3));
        Watch(Moved(Box("Platform", V(0, 0), V(3, 0.5f, 3)), Going("y", 2)), "place");
        Watch(Body(Ball("Ball", V(0, 0.76f))), "place");
        Scenario("plain/door", 1, "...slides a door out of a ball's way.", Place(0.25f, 3));
        Ground();
        Moved(Box("Door", V(0, 0), V(0.5f, 3, 3)), Going("z", 4, 1));
        Watch(Script(Body(Ball("Ball", V(-2.2f, 0.5f))), "Spinner", "speed", V(6, 0, 0)), "place");
        Scenario("plain/kinematic", 2, "...lifts a platform with a kinematic body, with a ball on it.", Place(0.25f, 3));
        Watch(Moved(Body(Box("Platform", V(0, 0), V(3, 0.5f, 3)), 1, false, true), Going("y", 2)), "place");
        Watch(Body(Ball("Ball", V(0, 0.76f))), "place");
        Scenario("plain/ray", 1, "...moves a target a ray looks for.", Number(0.1f), Flag(2));
        Moved(Box("Target", V(0, 0), V(1, 1, 1)), Going("y", 3, 1));
        Watch(Script(Thing("Asker", V(-5, 0)), "RayAsker"), "hit distance");
    }
}
