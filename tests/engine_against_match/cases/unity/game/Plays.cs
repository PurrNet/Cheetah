// States that code plays and fades into, held to the tick: none may be one sooner or later than in Unity.
// No clip ends and no event is at a tick's very edge, where rounding says which of two ticks it comes in
using System;
using EngineAgainstMatch;
using UnityEditor;
using UnityEditor.Animations;
using UnityEngine;

public partial class Animators
{
    // `player` is what its StatePlayer is given, which plays B at tick 20, and `drive` its Stepper
    void Coded(string name, string says, object[] player, Action<AnimatorController, AnimatorState, AnimatorState> set = null, object[] drive = null, float seconds = 1, float[] steps = null, bool rootMotion = false)
    {
        Scenario("plays/" + name, seconds, says, Place(0.002f, 0), Turn(0.2f, 0), Number(0.002f, 0), Flag(0), Count(0));
        After(0.06f);
        var it = Controller();
        AnimatorState a = State(it, "A", Slides(0.89f)), b = State(it, "B", Lifts(0.79f, true, steps ?? new[] { 0f, 0.105f, 0.305f }));
        set?.Invoke(it, a, b);
        var made = Animated("Model", it, default, rootMotion);
        if (rootMotion) Watch(made, "place turn");
        Watch(Under(made, "Arm"), "place turn");
        Watch(Script(made, "Stepper", drive ?? new object[0]), "steps");
        Watch(Script(made, "StatePlayer", player), "inA inB toB fading through next part");
    }

    static AnimatorState Other(AnimatorController of, float[] steps = null, int layer = 0) => State(of, "C", Clip("Back", true, steps, ("Arm", "m_LocalPosition.z", Line(0, 1, 0.99f))), layer);

    static AnimationClip Walks(float[] steps = null) => Clip("Walks", true, steps, ("", "m_LocalPosition.x", Line(0, 0, 0.99f)), ("", "m_LocalPosition.y", Line(0, 0, 0.99f)), ("", "m_LocalPosition.z", Line(0, 2, 0.99f)), ("Arm", "m_LocalPosition.y", Line(0, 1, 0.99f)));

    // It goes 1 m in its first half and 3 m in its second
    static AnimationClip Bends(bool loops = true) => Clip("Bends", loops, ("", "m_LocalPosition.x", Line(0, 0, 0.99f)), ("", "m_LocalPosition.y", Line(0, 0, 0.99f)), ("", "m_LocalPosition.z", new AnimationCurve(new Keyframe(0, 0, 0, 1 / 0.495f), new Keyframe(0.495f, 1, 1 / 0.495f, 3 / 0.495f), new Keyframe(0.99f, 4, 3 / 0.495f, 0))), ("Arm", "m_LocalPosition.y", Line(0, 1, 0.99f)));

    static object[] P(params object[] all) => all;

    // By "speed", from a clip of 0.49 s to one of 1.49 s
    static BlendTree Between(AnimatorController of)
    {
        var tree = new BlendTree { name = "Between", hideFlags = HideFlags.HideInHierarchy, blendType = BlendTreeType.Simple1D, blendParameter = "speed", useAutomaticThresholds = false };
        AssetDatabase.AddObjectToAsset(tree, of);
        tree.AddChild(Clip("Short", true, ("Arm", "m_LocalPosition.x", Line(0, 1, 0.49f))), 0);
        tree.AddChild(Clip("Long", true, ("Arm", "m_LocalPosition.x", Line(0, 1, 1.49f))), 1);
        return tree;
    }

    void Plays()
    {
        Coded("start", "Play(B) at tick 20: its start is shown for a tick, and then it goes on.", P());
        Coded("quarter", "...from its quarter.", P("from", 0.25f));
        Coded("in_seconds", "PlayInFixedTime(B) from 0.2 s.", P("from", 0.2f, "seconds", true));
        Coded("marker_there", "Play(B) from 0.5, where it has an event.", P("from", 0.5f), null, null, 1, new[] { 0.305f, 0.395f, 0.505f });
        Coded("marker_just_before", "...just after an event.", P("from", 0.5f), null, null, 1, new[] { 0.39f, 0.6f });
        Coded("marker_at_end", "Play(B) from its start, with an event just before its end.", P(), null, null, 1, new[] { 0.78f });
        Coded("marker_from_one", "...from 1, which is its start again.", P("from", 1f), null, null, 1, new[] { 0.78f });
        Coded("marker_left", "Play(B) as A comes to an event.", P(), (c, a, b) => a.motion = Slides(0.89f, true, 0.37f, 0.39f, 0.41f), null, 1, new float[0]);
        Coded("marker_left_first_tick", "...in the first tick, where A has one at its start and one in its first step.", P("at", 1), (c, a, b) => a.motion = Slides(0.89f, true, 0, 0.01f), null, 1, new float[0]);
        Coded("marker_left_from", "...of a CrossFade(B) of 0.", P("fade", 0f), (c, a, b) => a.motion = Slides(0.89f, true, 0.37f, 0.39f, 0.41f), null, 1, new float[0]);
        Coded("marker_left_a", "Play(B) in the middle of A to C, as A comes to an event.", P(), (c, a, b) => { a.motion = Slides(0.89f, true, 0.39f); To(a.AddTransition(Other(c)), 0.4f); }, P("goAt", 10), 1, new float[0]);
        Coded("marker_left_c", "...as C does.", P(), (c, a, b) => To(a.AddTransition(Other(c, new[] { 0.19f })), 0.4f), P("goAt", 10), 1, new float[0]);
        Coded("marker_left_c_later", "...a tick after.", P(), (c, a, b) => To(a.AddTransition(Other(c, new[] { 0.21f })), 0.4f), P("goAt", 10), 1, new float[0]);
        Coded("marker_left_held", "Play(B) as a CrossFade(C) goes from a pose that's held, as A and C come to an event.", P("state", "C", "fade", 0.3f, "at", 15, "again", 20, "other", "B"), (c, a, b) => { a.motion = Slides(0.89f, true, 0.29f, 0.31f, 0.33f, 0.35f, 0.37f, 0.39f); var it = Other(c, new[] { 0.09f }); To(a.AddTransition(it), 0.4f); }, P("goAt", 10), 1, new float[0]);
        Coded("to_nothing", "Play(B), which has no clip, as A walks.", P(), (c, a, b) => { a.motion = Walks(); b.motion = null; }, null, 1, null, true);
        Coded("fade_to_nothing", "CrossFade(B) of 0.1 s.", P("fade", 0.1f, "seconds", true), (c, a, b) => { a.motion = Walks(); b.motion = null; }, null, 1, null, true);
        Coded("goes_on", "Play(A) as A plays, with no time: it goes on.", P("state", "A"), (c, a, b) => a.motion = Slides(0.89f, true, 0, 0.105f));
        Coded("again", "Play(A) as A plays, from its start.", P("state", "A", "from", 0f), (c, a, b) => a.motion = Slides(0.89f, true, 0, 0.105f));
        Coded("two_ticks", "Play(B) from its start in two ticks one after the other.", P("from", 0f, "again", 21));
        Coded("two_ticks_no_time", "...with no time given: B goes on in the second.", P("again", 21));
        Coded("first_tick", "Play(B) in the first tick.", P("at", 1));
        Coded("second_tick", "...in the second.", P("at", 2));
        Coded("speed", "B's Speed is 2.", P(), (c, a, b) => b.speed = 2);
        Coded("backwards", "...-1, from its half.", P("from", 0.5f), (c, a, b) => b.speed = -1, null, 1, new float[0]);
        Coded("slow_animator", "The animator's own speed is 0.5 from tick 10 on.", P(), null, P("speedAt", 10, "toSpeed", 0.5f));
        Coded("stopped_animator", "...0.", P("from", 0.25f), null, P("speedAt", 10, "toSpeed", 0f));
        Coded("stopped_in_it", "...0 from the tick of the Play.", P("from", 0.25f), null, P("speedAt", 20, "toSpeed", 0f));
        Coded("offset", "B has a Cycle Offset of 0.3.", P(), (c, a, b) => b.cycleOffset = 0.3f);
        Coded("offset_from", "...and it's played from a quarter.", P("from", 0.25f), (c, a, b) => b.cycleOffset = 0.3f);
        Coded("motion_time", "B's Motion Time is a parameter that grows.", P(), (c, a, b) => { b.timeParameterActive = true; b.timeParameter = "speed"; }, P("change", 0.01f), 1, new float[0]);
        Coded("no_loop_end", "From the end of a B that doesn't loop.", P("from", 1f), (c, a, b) => b.motion = Lifts(0.79f, false));
        Coded("while_passing", "Play(B) in the middle of A to C.", P(), (c, a, b) => To(a.AddTransition(Other(c)), 0.4f), P("goAt", 10));
        Coded("back_while_passing", "Play(A) in the middle of A to B, with no time.", P("state", "A"), (c, a, b) => To(a.AddTransition(b), 0.4f), P("goAt", 10));
        Coded("next_while_passing", "Play(B) in the middle of A to B, with no time.", P(), (c, a, b) => To(a.AddTransition(b), 0.4f), P("goAt", 10));
        Coded("then_leaves", "B has a way to C, whose bool is on.", P(), (c, a, b) => To(b.AddTransition(Other(c, new[] { 0f })), 0.1f, true, 0, -1, "on"), P("onAt", 10));
        Coded("then_leaves_at_once", "...with nothing to pass over.", P(), (c, a, b) => To(b.AddTransition(Other(c, new[] { 0f })), 0, true, 0, -1, "on"), P("onAt", 10));
        Coded("then_exits", "B goes to C at 0.05 of its time.", P(), (c, a, b) => To(b.AddTransition(Other(c)), 0, true, 0, 0.05f, null));
        Coded("with_trigger", "The trigger of A's way to C is set in the same tick.", P(), (c, a, b) => To(a.AddTransition(Other(c)), 0.1f), P("goAt", 20));
        Coded("any_state", "...of Any State's way to C.", P(), (c, a, b) => To(c.layers[0].stateMachine.AddAnyStateTransition(Other(c)), 0.1f), P("goAt", 20));
        Coded("walks", "Play(B) with root motion, from its half.", P("from", 0.5f), (c, a, b) => { a.motion = null; b.motion = Walks(); }, null, 1, null, true);
        Coded("walks_bend", "...of a clip that is faster from there on.", P("from", 0.5f), (c, a, b) => { a.motion = null; b.motion = Bends(); }, null, 1, null, true);
        Coded("walks_bend_start", "...from its start: its end is as fast as that.", P(), (c, a, b) => { a.motion = null; b.motion = Bends(); }, null, 1, null, true);
        Coded("walks_bend_once", "...of one that doesn't loop.", P(), (c, a, b) => { a.motion = null; b.motion = Bends(false); }, null, 1, null, true);
        Coded("walks_first_tick", "...in the first tick.", P("at", 1, "from", 0.5f), (c, a, b) => { a.motion = null; b.motion = Bends(); }, null, 1, null, true);
        Coded("walks_again", "Play(A) again as A walks.", P("state", "A", "from", 0f), (c, a, b) => a.motion = Walks(), null, 1, null, true);
        foreach (var on in new[] { 0, 1 })
        {
            Coded(on == 0 ? "under_layer" : "upper_layer", on == 0 ? "Play(B) on the first of two layers." : "...on the second.", P("layer", on), (c, a, b) =>
            {
                var machine = new AnimatorStateMachine { name = "Upper", hideFlags = HideFlags.HideInHierarchy };
                AssetDatabase.AddObjectToAsset(machine, c);
                c.AddLayer(new AnimatorControllerLayer { name = "Upper", defaultWeight = 1, stateMachine = machine });
                b.motion = Clip("Lifts", true, new[] { 0f, 0.105f, 0.305f }, ("Arm", "m_LocalPosition.y", Line(0, 1, 0.79f)));
                State(c, "A", Clip("Upper", true, ("Arm", "m_LocalPosition.z", Line(0, 1, 0.99f))), 1);
                if (on == 1) State(c, "B", Clip("UpperB", true, new[] { 0f, 0.105f }, ("Arm", "m_LocalPosition.z", Line(1, 0, 0.69f))), 1);
            });
        }
    }

    void Fades()
    {
        Coded("fade", "CrossFade(B) of 0.3 of A: B's start is shown for a tick, and then it goes on.", P("fade", 0.3f));
        Coded("fade_in_seconds", "CrossFadeInFixedTime(B) of 0.2 s, from 0.1 s.", P("fade", 0.2f, "from", 0.1f, "seconds", true));
        Coded("fade_from_quarter", "CrossFade(B) from its quarter.", P("fade", 0.3f, "from", 0.25f));
        Coded("fade_marker_there", "...from 0.5, where it has an event.", P("fade", 0.3f, "from", 0.5f), null, null, 1, new[] { 0.305f, 0.395f, 0.505f });
        Coded("fade_marker_just_before", "...just after an event.", P("fade", 0.3f, "from", 0.5f), null, null, 1, new[] { 0.39f, 0.6f });
        Coded("fade_self", "CrossFade(A) as A plays.", P("state", "A", "fade", 0.3f), (c, a, b) => a.motion = Slides(0.89f, true, 0, 0.105f));
        Coded("fade_first_tick", "CrossFade(B) in the first tick.", P("at", 1, "fade", 0.3f));
        Coded("fade_no_time", "CrossFade(B) of 0.", P("fade", 0f));
        Coded("fade_one_tick", "CrossFadeInFixedTime(B) of a tick.", P("fade", 0.02f, "seconds", true));
        Coded("fade_half_a_tick", "...of half a tick.", P("fade", 0.01f, "seconds", true));
        Coded("fade_tick_and_half", "...of one and a half.", P("fade", 0.03f, "seconds", true));
        Coded("fade_speed", "CrossFade(B), whose Speed is 2.", P("fade", 0.3f), (c, a, b) => b.speed = 2);
        Coded("fade_offset", "CrossFade(B) from its quarter, with a Cycle Offset of 0.3.", P("fade", 0.3f, "from", 0.25f), (c, a, b) => b.cycleOffset = 0.3f);
        Coded("fade_offset_no_time", "...of 0.", P("fade", 0f, "from", 0.25f), (c, a, b) => b.cycleOffset = 0.3f);
        Coded("fade_offset_none", "...of 0, from no time.", P("fade", 0f), (c, a, b) => b.cycleOffset = 0.3f);
        Coded("fade_speeds", "...of 0.2 s, from an A whose Speed is 2.", P("fade", 0.2f, "seconds", true), (c, a, b) => a.speed = 2);
        Coded("fade_from_fast", "CrossFade(B) of 0.3 of an A whose Speed is 2.", P("fade", 0.3f), (c, a, b) => a.speed = 2);
        Coded("fade_from_slow", "...is 0.5.", P("fade", 0.3f), (c, a, b) => a.speed = 0.5f);
        Coded("fade_from_backwards", "...is -2.", P("fade", 0.3f), (c, a, b) => a.speed = -2, null, 1, new float[0]);
        Coded("fade_from_stopped", "...is 0.", P("fade", 0.3f), (c, a, b) => a.speed = 0);
        Coded("fade_from_multiplied", "...is 2 by its Multiplier.", P("fade", 0.3f), (c, a, b) => { a.speedParameterActive = true; a.speedParameter = "speed"; }, P("value", 2f));
        Coded("fade_from_growing", "...grows.", P("fade", 0.3f), (c, a, b) => { a.speedParameterActive = true; a.speedParameter = "speed"; }, P("value", 0.5f, "change", 0.05f));
        Coded("fade_from_blend", "...of a blend of two clips, which goes from the short to the long one.", P("fade", 0.3f), (c, a, b) => a.motion = Between(c), P("change", 0.02f));
        Coded("fade_from_stopped_at_once", "CrossFade(B) of 0 from an A whose Speed is 0.", P("fade", 0f), (c, a, b) => a.speed = 0);
        Coded("fade_from_stopped_in_seconds", "...of 0.2 s.", P("fade", 0.2f, "seconds", true), (c, a, b) => a.speed = 0);
        Coded("fade_to_stopped", "CrossFade(B) of 0.3, whose Speed is 0.", P("fade", 0.3f), (c, a, b) => b.speed = 0);
        Coded("fade_slowed", "The animator's own speed is 0.5 from tick 10 on, for a CrossFade of 0.3 of A.", P("fade", 0.3f), null, P("speedAt", 10, "toSpeed", 0.5f));
        Coded("fade_over_to_fast", "CrossFade(B) again as it passes over to it, whose Speed is 2.", P("fade", 0.3f, "again", 25, "otherFade", 0.3f), (c, a, b) => b.speed = 2);
        Coded("fade_over_from_fast", "...from an A whose Speed is 2.", P("fade", 0.5f, "again", 23, "otherFade", 0.3f), (c, a, b) => a.speed = 2);
        Coded("fade_on_from_fast", "CrossFade(C) as it passes over from such an A to a B whose Speed is 0.5.", P("fade", 0.5f, "again", 23, "other", "C", "otherFade", 0.3f), (c, a, b) => { a.speed = 2; b.speed = 0.5f; Other(c); });
        Coded("fade_on_to_blend", "CrossFade(C) as it passes over from A to B, where C is a blend that goes from a short to a long clip.", P("fade", 0.5f, "again", 25, "other", "C", "otherFade", 0.3f), (c, a, b) => State(c, "C", null).motion = Between(c), P("change", 0.02f));
        Coded("fade_slow_animator", "The animator's own speed is 0.5 from tick 10 on.", P("fade", 0.2f, "seconds", true), null, P("speedAt", 10, "toSpeed", 0.5f));
        Coded("fade_twice", "CrossFade(B) again as it passes over to it.", P("fade", 0.3f, "again", 25, "otherFade", 0.3f));
        Coded("fade_back", "CrossFade(A) as it passes over from A to B.", P("fade", 0.3f, "again", 25, "other", "A", "otherFade", 0.3f));
        Coded("fade_on", "CrossFade(C) as it passes over from A to B, which a script began.", P("fade", 0.3f, "again", 25, "other", "C", "otherFade", 0.3f), (c, a, b) => Other(c));
        Coded("fade_while_passing", "CrossFade(B) in the middle of A to C.", P("fade", 0.3f), (c, a, b) => To(a.AddTransition(Other(c)), 0.4f), P("goAt", 10));
        Coded("fade_while_passing_in_seconds", "...of 0.2 s, and A and C have events in it.", P("fade", 0.2f, "seconds", true), (c, a, b) => { a.motion = Slides(0.89f, true, 0.51f); To(a.AddTransition(Other(c, new[] { 0.25f })), 0.4f); }, P("goAt", 10), 1, new float[0]);
        Coded("fade_while_passing_walks", "...with root motion.", P("fade", 0.3f), (c, a, b) => { a.motion = null; b.motion = Walks(); To(a.AddTransition(Other(c)), 0.4f); }, P("goAt", 10), 1, null, true);
        Coded("play_then_fade", "Play(B) and CrossFade(C) in one tick: the last goes.", P("again", 20, "other", "C", "otherFade", 0.3f), (c, a, b) => Other(c));
        Coded("fade_then_play", "CrossFade(B) and Play(C).", P("fade", 0.3f, "again", 20, "other", "C"), (c, a, b) => Other(c));
        Coded("fade_then_fade", "CrossFade(B) and CrossFade(C).", P("fade", 0.3f, "again", 20, "other", "C", "otherFade", 0.2f), (c, a, b) => Other(c));
        Coded("play_then_play", "Play(B) and Play(A), with no time.", P("again", 20, "other", "A"));
        Coded("fade_then_leaves", "B has a way to C, whose bool is on.", P("fade", 0.1f), (c, a, b) => To(b.AddTransition(Other(c)), 0.1f, true, 0, -1, "on"), P("onAt", 10));
        Coded("fade_then_exits", "B goes to C at 0.05 of its time, and the way there is longer.", P("fade", 0.3f), (c, a, b) => To(b.AddTransition(Other(c)), 0, true, 0, 0.05f, null));
        Coded("fade_with_trigger", "The trigger of A's way to C is set in the same tick.", P("fade", 0.3f), (c, a, b) => To(a.AddTransition(Other(c)), 0.1f), P("goAt", 20));
        Coded("fade_walks", "CrossFade(B) with root motion, from its half.", P("fade", 0.3f, "from", 0.5f), (c, a, b) => { a.motion = null; b.motion = Walks(); }, null, 1, null, true);
        Coded("fade_walks_over", "...from a clip that walks.", P("fade", 0.3f), (c, a, b) => { a.motion = Walks(); b.motion = Walks(); }, null, 1, null, true);
        // What a trigger starts, beside it
        Coded("way_at_once", "No Play: a way of no time that a trigger sets off at tick 20.", P("at", -1), (c, a, b) => To(a.AddTransition(b), 0), P("goAt", 20));
        Coded("way", "...of 0.3 s.", P("at", -1), (c, a, b) => To(a.AddTransition(b), 0.3f), P("goAt", 20));
        Coded("way_walks_at_once", "...of no time, into a clip that is faster from there on.", P("at", -1), (c, a, b) => { a.motion = null; b.motion = Bends(); To(a.AddTransition(b), 0, true, 0.5f); }, P("goAt", 20), 1, null, true);
        Coded("way_marker_left", "...of no time, as A comes to an event.", P("at", -1), (c, a, b) => { a.motion = Slides(0.89f, true, 0.37f, 0.39f, 0.41f); To(a.AddTransition(b), 0); }, P("goAt", 20), 1, new float[0]);
        Coded("way_interrupted_at_once", "...of 0.4 s, which another of no time interrupts as both states come to an event.", P("at", -1), (c, a, b) => { a.motion = Slides(0.89f, true, 0.39f); b.motion = Lifts(0.79f, true, 0.09f); var way = To(a.AddTransition(b), 0.4f); way.interruptionSource = TransitionInterruptionSource.Source; way.orderedInterruption = false; To(a.AddTransition(Other(c)), 0, true, 0, -1, "on"); }, P("goAt", 15, "onAt", 20), 1, new float[0]);
        Coded("way_walks_on_at_once", "...of no time, from a clip that walks to one that does.", P("at", -1), (c, a, b) => { a.motion = Bends(); b.motion = Walks(); To(a.AddTransition(b), 0, true, 0.5f); }, P("goAt", 20), 1, null, true);
        Coded("way_walks_off_at_once", "...to one that doesn't.", P("at", -1), (c, a, b) => { a.motion = Walks(); b.motion = null; To(a.AddTransition(b), 0); }, P("goAt", 20), 1, null, true);
        Coded("way_walks", "...of 0.3 s, from a clip that walks too.", P("at", -1), (c, a, b) => { a.motion = Walks(); b.motion = Bends(); To(a.AddTransition(b), 0.3f, true, 0.5f); }, P("goAt", 20), 1, null, true);
        Coded("fade_bend", "CrossFade(B) of 0.3 s, from a clip that walks to where the other is faster from there on.", P("fade", 0.3f, "from", 0.5f, "seconds", true), (c, a, b) => { a.motion = Walks(); b.motion = Bends(); }, null, 1, null, true);
        Coded("way_marker_just_before", "...of no time, to just after an event.", P("at", -1), (c, a, b) => To(a.AddTransition(b), 0, true, 0.5f), P("goAt", 20), 1, new[] { 0.39f, 0.6f });
        Coded("way_marker_near", "...of 0.3 s, to between two events.", P("at", -1), (c, a, b) => To(a.AddTransition(b), 0.3f, true, 0.5f), P("goAt", 20), 1, new[] { 0.39f, 0.41f });
        Coded("way_interrupted", "...of 0.4 s, which another of 0.3 of A interrupts.", P("at", -1), (c, a, b) => { var way = To(a.AddTransition(b), 0.4f); way.interruptionSource = TransitionInterruptionSource.Source; way.orderedInterruption = false; To(a.AddTransition(Other(c)), 0.3f, false, 0, -1, "on"); }, P("goAt", 15, "onAt", 20));
        Coded("way_interrupted_next", "...which B's own of 0.3 of it interrupts.", P("at", -1), (c, a, b) => { var way = To(a.AddTransition(b), 0.4f); way.interruptionSource = TransitionInterruptionSource.Destination; To(b.AddTransition(Other(c)), 0.3f, false, 0, -1, "on"); }, P("goAt", 15, "onAt", 20));
        Coded("way_interrupted_fast", "...of 0.4 s from an A whose Speed is 2, which another of 0.3 of it interrupts.", P("at", -1), (c, a, b) => { a.speed = 2; var way = To(a.AddTransition(b), 0.4f); way.interruptionSource = TransitionInterruptionSource.Source; way.orderedInterruption = false; To(a.AddTransition(Other(c)), 0.3f, false, 0, -1, "on"); }, P("goAt", 15, "onAt", 20));
        Coded("way_interrupted_next_fast", "...of 0.4 s to a B whose Speed is 2, which B's own of 0.3 of it interrupts.", P("at", -1), (c, a, b) => { b.speed = 2; var way = To(a.AddTransition(b), 0.4f); way.interruptionSource = TransitionInterruptionSource.Destination; To(b.AddTransition(Other(c)), 0.3f, false, 0, -1, "on"); }, P("goAt", 15, "onAt", 20));
        Coded("way_growing", "...of 0.3 of an A whose Speed grows.", P("at", -1), (c, a, b) => { a.speedParameterActive = true; a.speedParameter = "speed"; To(a.AddTransition(b), 0.3f, false); }, P("goAt", 20, "value", 0.5f, "change", 0.05f));
        Coded("way_interrupted_markers", "...as both states come to an event.", P("at", -1), (c, a, b) => { a.motion = Slides(0.89f, true, 0.39f); b.motion = Lifts(0.79f, true, 0.09f); var way = To(a.AddTransition(b), 0.4f); way.interruptionSource = TransitionInterruptionSource.Source; way.orderedInterruption = false; To(a.AddTransition(Other(c)), 0.3f, false, 0, -1, "on"); }, P("goAt", 15, "onAt", 20), 1, new float[0]);
        Coded("exit", "...of no time, by A's Exit Time in the middle of a tick.", P("at", -1), (c, a, b) => To(a.AddTransition(b), 0, true, 0.5f, 0.5f, null), null, 1, new[] { 0.3925f, 0.405f });
        Coded("exit_walks", "...into a clip that is faster from there on.", P("at", -1), (c, a, b) => { b.motion = Bends(); To(a.AddTransition(b), 0, true, 0.5f, 0.5f, null); }, null, 1, null, true);
        Coded("exit_walks_on", "...from a clip that walks.", P("at", -1), (c, a, b) => { a.motion = Bends(); b.motion = Walks(); To(a.AddTransition(b), 0, true, 0.5f, 0.5f, null); }, null, 1, null, true);
        Coded("exit_fades", "...of 0.1 s.", P("at", -1), (c, a, b) => { b.motion = Bends(); To(a.AddTransition(b), 0.1f, true, 0.5f, 0.5f, null); }, null, 1, null, true);
        Coded("exit_offset", "...of no time, by the Exit Time of an A with a Cycle Offset of 0.3.", P("at", -1), (c, a, b) => { a.cycleOffset = 0.3f; To(a.AddTransition(b), 0, true, 0, 0.5f, null); });
        Coded("way_one_tick", "...of a tick.", P("at", -1), (c, a, b) => To(a.AddTransition(b), 0.02f), P("goAt", 20));
    }
}
