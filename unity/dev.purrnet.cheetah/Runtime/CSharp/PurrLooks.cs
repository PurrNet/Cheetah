// What a PurrAnimator's clips change that the match doesn't have (a sprite, a colour, a light), on screen: each frame, the
// clips the match says it plays (the Animator package's Animated.shownClips), at their weights and times, by copies of them
// with nothing else in (PurrBuilt.LooksOf). Unity's own graph plays those, so they blend and swap as its Animator would
// have them, and a rollback is shown as soon as it's played. It's one graph for all characters, which costs a fraction of one
// each. Those whose clips have nothing of the kind aren't in it, and those that no camera sees cost nothing of it.

#if PURR_UNITY_ANIMATION
using System;
using System.Collections.Generic;
using UnityEngine;
using UnityEngine.Animations;
using UnityEngine.Playables;
using UnityEngine.Rendering;

namespace PurrNet.Cheetah.Unity
{
    sealed class PurrLooks
    {
        // One of the clips told, by its place among the controller's copies. A layer has its clips in a group or two: those
        // of the state it's in, and of the one it goes to
        internal struct Told
        {
            internal int Clip, Layer, Group;
            internal float Weight;
            internal double Time;
        }

        internal static Told[] Row = new Told[16]; // What a frame tells of the one it's at
        internal static bool Plays => PurrSeen.Screen || PurrRunner.ShowsUnseen;
        internal static int Shown, Joined; // How many the last frame showed, and how often one's clips were joined anew

        internal static void Reset()
        {
            foreach (var stage in stages.Values) stage.Graph.Destroy();
            stages.Clear();
        }

        // ---------------------------------------------------------------- a runner's

        static readonly Dictionary<PurrRunner, Stage> stages = new Dictionary<PurrRunner, Stage>();

        sealed class Stage
        {
            internal PurrRunner Runner;
            internal PlayableGraph Graph;
            internal int Count;
            internal readonly Dictionary<PurrLookClips, Clips> Clips = new Dictionary<PurrLookClips, Clips>();
        }

        // A controller's copies in a stage's graph, all of them joined to each of its characters at no weight, so that Unity
        // has what they change as it was at first whichever play
        internal sealed class Clips
        {
            internal PurrLookClips Of;
            internal AnimationMixerPlayable All;
            internal readonly Dictionary<long, int> Place = new Dictionary<long, int>();

            internal int Find(int layer, int hash) => Place.TryGetValue(Key(Of.sets > 0 ? layer % Of.sets : 0, hash), out var at) ? at : -1;
            internal static long Key(int set, int hash) => (long)set << 32 | (uint)hash;
        }

        static Stage StageOf(PurrRunner runner)
        {
            if (stages.TryGetValue(runner, out var stage)) return stage;
            stage = new Stage { Runner = runner, Graph = PlayableGraph.Create("PurrAnimator") };
            stage.Graph.SetTimeUpdateMode(DirectorUpdateMode.Manual);
            stage.Graph.Play();
            return stages[runner] = stage;
        }

        static Clips ClipsIn(Stage stage, PurrLookClips of)
        {
            if (stage.Clips.TryGetValue(of, out var clips)) return clips;
            clips = new Clips { Of = of, All = AnimationMixerPlayable.Create(stage.Graph, of.clips.Length) };
            clips.All.SetOutputCount(0);
            for (var i = 0; i < of.clips.Length; i++)
            {
                clips.Place[Clips.Key(of.clips[i].set, of.clips[i].hash)] = i;
                stage.Graph.Connect(Node(stage.Graph, of.clips[i]), 0, clips.All, i);
            }
            return stage.Clips[of] = clips;
        }

        static AnimationClipPlayable Node(PlayableGraph graph, PurrLookClip clip)
        {
            var node = AnimationClipPlayable.Create(graph, (AnimationClip)clip.copy);
            node.SetSpeed(0);
            return node;
        }

        // Every character of the runner's that's shown, as it was told this frame
        internal static void Evaluate(PurrRunner runner)
        {
            if (stages.TryGetValue(runner, out var stage)) stage.Graph.Evaluate(0);
        }

        // ---------------------------------------------------------------- a character's

        readonly Stage stage;
        internal readonly Clips Of;
        readonly Animator animator;
        readonly AnimationPlayableOutput output;
        readonly AnimationLayerMixerPlayable root;
        readonly AnimationMixerPlayable[] layers;
        readonly List<AnimationMixerPlayable> mixes = new List<AnimationMixerPlayable>(); // A group's of more clips than one
        readonly List<AnimationClipPlayable>[] nodes; // A clip's, one for each time it's played at once
        readonly int[] used;
        readonly List<(int layer, int group, int clip)> joined = new List<(int, int, int)>(); // What's joined now, and where each is
        readonly List<(AnimationMixerPlayable on, int input, AnimationClipPlayable clip)> places = new List<(AnimationMixerPlayable, int, AnimationClipPlayable)>();
        readonly List<int> groups = new List<int>(); // Each group's input of its layer

        internal PurrLooks(PurrRunner runner, PurrAnimator of, PurrLookClips clips)
        {
            stage = StageOf(runner);
            stage.Count++;
            Of = ClipsIn(stage, clips);
            var graph = stage.Graph;
            if (!of.TryGetComponent(out animator)) animator = of.gameObject.AddComponent<Animator>();
            animator.runtimeAnimatorController = null;
            animator.avatar = null; // (the bones are the match's)
            animator.applyRootMotion = false;
            animator.cullingMode = AnimatorCullingMode.AlwaysAnimate;
            animator.writeDefaultValuesOnDisable = true; // Turned off and on again, it takes what it finds for what was there at first
            animator.enabled = true;
            output = AnimationPlayableOutput.Create(graph, of.name, animator);
            layers = new AnimationMixerPlayable[clips.additive.Length];
            root = AnimationLayerMixerPlayable.Create(graph, layers.Length + 1);
            var port = Of.All.GetOutputCount();
            Of.All.SetOutputCount(port + 1);
            graph.Connect(Of.All, port, root, 0);
            root.SetInputWeight(0, 0);
            for (var i = 0; i < layers.Length; i++)
            {
                layers[i] = AnimationMixerPlayable.Create(graph, 2);
                graph.Connect(layers[i], 0, root, i + 1);
                root.SetInputWeight(i + 1, 0);
                if (clips.additive[i]) root.SetLayerAdditive((uint)(i + 1), true);
            }
            output.SetSourcePlayable(root);
            nodes = new List<AnimationClipPlayable>[clips.clips.Length];
            used = new int[clips.clips.Length];
        }

        // One that's out of sight isn't played, and is as the match has it a frame after it's back
        internal bool Seen(bool now)
        {
            if (now != animator.enabled) animator.enabled = now;
            return now;
        }

        // The first `count` of Row, which has a layer's clips one after another and a group's of those
        internal void Show(int count)
        {
            Shown++;
            var same = count == joined.Count;
            for (var i = 0; same && i < count; i++) same = joined[i].clip == Row[i].Clip && joined[i].group == Row[i].Group && joined[i].layer == Row[i].Layer;
            if (!same) Join(count);
            for (var i = 0; i < layers.Length; i++) root.SetInputWeight(i + 1, 0);
            var at = 0;
            for (var i = 0; i < count;)
            {
                var layer = Row[i].Layer;
                var whole = 0f;
                var end = i;
                while (end < count && Row[end].Layer == layer) whole += Row[end++].Weight;
                while (i < end)
                {
                    var first = i;
                    var part = 0f;
                    while (i < end && Row[i].Group == Row[first].Group) part += Row[i++].Weight;
                    for (var k = first; k < i; k++)
                    {
                        places[k].clip.SetTime(Row[k].Time);
                        if (i - first > 1) places[k].on.SetInputWeight(places[k].input, Row[k].Weight / part);
                    }
                    layers[layer].SetInputWeight(groups[at++], part / whole);
                }
                // The first layer shows whole, whichever part of it plays nothing, where the others let what's under them through
                root.SetInputWeight(layer + 1, layer == 0 && Of.Of.sets == 0 ? 1 : Mathf.Min(1, whole));
            }
        }

        void Join(int count)
        {
            Joined++;
            foreach (var layer in layers) Part(layer);
            foreach (var mix in mixes) Part(mix);
            Array.Clear(used, 0, used.Length);
            joined.Clear();
            places.Clear();
            groups.Clear();
            var mixed = 0;
            var input = 0;
            for (var i = 0; i < count;)
            {
                var (layer, group) = (Row[i].Layer, Row[i].Group);
                input = i > 0 && Row[i - 1].Layer == layer ? input + 1 : 0;
                groups.Add(input);
                var end = i;
                while (end < count && Row[end].Layer == layer && Row[end].Group == group) end++;
                var on = layers[layer];
                if (end - i > 1)
                {
                    if (mixed == mixes.Count) mixes.Add(AnimationMixerPlayable.Create(stage.Graph, end - i));
                    Put(mixes[mixed], on, input);
                    on = mixes[mixed++];
                }
                for (var first = i; i < end; i++)
                {
                    var (node, place) = (Take(Row[i].Clip), end - first > 1 ? i - first : input);
                    Put(node, on, place);
                    places.Add((on, place, node));
                    joined.Add((layer, group, Row[i].Clip));
                }
            }
        }

        void Put<T>(T node, AnimationMixerPlayable on, int input) where T : struct, IPlayable
        {
            if (on.GetInputCount() <= input) on.SetInputCount(input + 1);
            stage.Graph.Connect(node, 0, on, input);
        }

        void Part(AnimationMixerPlayable on)
        {
            for (var i = on.GetInputCount() - 1; i >= 0; i--)
            {
                if (!on.GetInput(i).IsValid()) continue;
                stage.Graph.Disconnect(on, i);
                on.SetInputWeight(i, 0);
            }
        }

        AnimationClipPlayable Take(int clip)
        {
            var all = nodes[clip] ??= new List<AnimationClipPlayable>();
            if (used[clip] == all.Count) all.Add(Node(stage.Graph, Of.Of.clips[clip]));
            return all[used[clip]++];
        }

        // `back`: what it changed is put as it was, for another's clips to start from
        internal void Remove(bool back)
        {
            if (back && animator != null)
            {
                animator.enabled = true;
                animator.WriteDefaultValues();
            }
            if (!stage.Graph.IsValid()) return;
            var graph = stage.Graph;
            if (--stage.Count == 0)
            {
                graph.Destroy();
                stages.Remove(stage.Runner);
                return;
            }
            graph.DestroyOutput(output);
            foreach (var clip in nodes)
            {
                if (clip == null) continue;
                foreach (var node in clip) graph.DestroyPlayable(node);
            }
            foreach (var mix in mixes) graph.DestroyPlayable(mix);
            foreach (var layer in layers) graph.DestroyPlayable(layer);
            graph.DestroyPlayable(root);
        }
    }
}
#endif
