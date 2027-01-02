#if PURR_UNITY_ANIMATION
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.Animations;
using UnityEngine;
using UnityEngine.Animations;
using UnityEngine.Playables;

namespace PurrNet.Cheetah.Editor
{
    // The AnimatorControllers of the game's PurrAnimators, exported for the match's animator (packages/animator).
    // A build lists each controller on an avatar a PurrAnimator of its
    // scenes and prefabs has (Library/Purr/meshes/wanted.txt, `<controller guid> <fileID> animator <avatar guid>
    // <fileID>`), and this writes, in Library/Purr/animators/, the pair's controller as purr's baker reads every
    // engine's (<pair>.json, compiler/src/bake_animators.h) with what it was exported from and the clips it plays
    // (<pair>.txt, and what of it the match makes nothing of), and each clip sampled on the avatar's model (<clip>.clip,
    // PURRCLIP) with what's said of it (<clip>.json). As PurrMeshes: before a build what is missing or stale, after one
    // what the build listed that wasn't, and the game is built again with it.
    // Nothing is said of it: the Console is for what needs fixing.
    static partial class PurrAnimators
    {
        const uint Version = 7; // Of the exports: purr reads this one alone (unity_animators.inc)
        const uint SamplesVersion = 1; // ...and of a .clip's samples (animator_bridge.c)
        const string AvatarFix = "In the model's Rig tab select Generic or Humanoid, choose Create From This Model and Apply. " +
            "Assign the Avatar under that model to PurrAnimator, keeping the model separate from the gameplay prefab.";

        // Each clip sampled this often a second at least, or at its own rate where that is higher: a
        // fighting game's 60 ticks a second each read a sample of their own
        internal const float LeastRate = 60;

        static string Folder => Path.Combine(PurrLibrary.BuildFolder, "animators");

        // A Unity object's ID in its file as a name has it: a negative one as `n` and its digits
        internal static string Id(long id) => id < 0 ? "n" + (-id).ToString(CultureInfo.InvariantCulture) : id.ToString(CultureInfo.InvariantCulture);

        internal static string PairName(string controllerGuid, long controllerId, string avatarGuid, long avatarId) =>
            $"{controllerGuid}_{Id(controllerId)}_{avatarGuid}_{Id(avatarId)}";

        static string ObjectName(UnityEngine.Object o) =>
            AssetDatabase.TryGetGUIDAndLocalFileIdentifier(o, out string guid, out long id) ? guid + "_" + Id(id) : null;

        /// <summary>
        /// Exports the pair of a line of the build's list where its export is missing or stale; `done` has the clips
        /// exported in this pass, which another pair that plays them doesn't export again. Whether it exported.
        /// </summary>
        internal static bool Export(string controllerGuid, long controllerId, string avatarGuid, long avatarId, HashSet<string> done)
        {
            var controllerPath = AssetDatabase.GUIDToAssetPath(controllerGuid);
            var avatarPath = AssetDatabase.GUIDToAssetPath(avatarGuid);
            if (string.IsNullOrEmpty(controllerPath)) return false; // Not in the project: the build says so at its PurrAnimator
            var pair = PairName(controllerGuid, controllerId, avatarGuid, avatarId);
            if (!string.IsNullOrEmpty(avatarPath) && FastCurrent(pair, controllerPath, avatarPath)) return false;
            var controller = Find<RuntimeAnimatorController>(controllerPath, controllerId);
            var avatar = string.IsNullOrEmpty(avatarPath) ? null : Find<Avatar>(avatarPath, avatarId);
            if (controller == null)
            {
                Cant($"the controller {Id(controllerId)} of {controllerPath}", "the AnimatorController isn't there anymore",
                    "Set the PurrAnimator's Controller again.");
                return false;
            }
            if (avatar == null)
            {
                // wanted.txt can still name yesterday's Avatar after a prefab is regenerated.
                // Retire that export. Only the bake knows whether anything still references it.
                if (Directory.Exists(Folder))
                {
                    File.Delete(Path.Combine(Folder, pair + ".txt"));
                    File.Delete(Path.Combine(Folder, pair + ".json"));
                }
                return false;
            }
            var model = AssetDatabase.LoadMainAssetAtPath(avatarPath) as GameObject;
            if (model == null)
            {
                Cant($"{controller.name} ({controllerPath})", $"its Avatar {avatar.name} is in {avatarPath}, which has no model",
                    AvatarFix);
                return false;
            }
            var from = $"PURRANIM {Version} " + Dependencies(controller, avatarPath, out var depFiles);
            if (Current(pair, from, depFiles)) return false;
            try
            {
                Directory.CreateDirectory(Folder);
                var written = Write(controller, avatar, model, pair, avatarGuid, avatarId, done, out var clips, out var ignored);
                File.WriteAllText(Path.Combine(Folder, pair + ".json"), written);
                File.WriteAllText(Path.Combine(Folder, pair + ".txt"), $"{from}\nclips {string.Join(" ", clips)}\n{string.Concat(ignored.ConvertAll(l => l + "\n"))}");
                File.WriteAllText(Path.Combine(Folder, pair + ".deps"), string.Join("\n", depFiles) + "\n");
            }
            catch (UnboundClipException e)
            {
                // Without the manifest the bake cannot reuse an earlier export of this pair.
                File.Delete(Path.Combine(Folder, pair + ".txt"));
                Debug.LogFormat(LogType.Error, LogOption.NoStacktrace, null, "{0}",
                    $"purr: can't export {controller.name} ({controllerPath}). {e.Message}");
                return false;
            }
            catch (Exception e)
            {
                Cant($"{controller.name} ({controllerPath})", e.Message, "Fix the reported problem and save.");
                return false;
            }
            return true;
        }

        static T Find<T>(string path, long id) where T : UnityEngine.Object
        {
            foreach (var o in AssetDatabase.LoadAllAssetsAtPath(path))
            {
                if (o is T t && AssetDatabase.TryGetGUIDAndLocalFileIdentifier(t, out string _, out long local) && local == id) return t;
            }
            return null;
        }

        static void Cant(string what, string why, string fix)
        {
            Debug.LogFormat(LogType.Warning, LogOption.NoStacktrace, null, "{0}",
                $"purr: can't export {what} ({why}). Its PurrAnimators won't play in the match. {fix}");
        }

        // Only the editor can see the clip Functions of a controller the bake couldn't read, so the warnings that follow
        // from it, of this build's omitted controllers, go
        internal static void RemoveCascadeWarnings(List<PurrSaid> messages)
        {
            const string marker = ". Omitted controller: ";
            HashSet<string> controllers = null;
            HashSet<string> scripts = null;
            HashSet<string> functions = null;
            foreach (var message in messages)
            {
                var at = message.text.IndexOf(marker, StringComparison.Ordinal);
                if (at < 0 || message.Error || !message.text.Contains(" has a PurrAnimator ")) continue;
                controllers ??= new HashSet<string>();
                scripts ??= new HashSet<string>();
                functions ??= new HashSet<string>();
                var omitted = message.text.Substring(at);
                var parts = omitted.Substring(marker.Length).Split(new[] { " | " }, StringSplitOptions.None);
                message.text = message.text.Substring(0, at);
                message.shown = message.shown.Replace(omitted, "");
                for (var k = 1; k < parts.Length; k++) scripts.Add(parts[k]);
                if (!controllers.Add(parts[0]) || (!parts[0].StartsWith("Assets/", StringComparison.Ordinal) && !PurrBuild.Packaged(parts[0]))) continue;
                var controller = AssetDatabase.LoadAssetAtPath<RuntimeAnimatorController>(parts[0]);
                if (controller == null) continue;
                foreach (var clip in controller.animationClips)
                {
                    if (clip == null) continue;
                    foreach (var e in AnimationUtility.GetAnimationEvents(clip)) functions.Add(e.functionName);
                }
            }
            if (controllers == null) return;
            messages.RemoveAll(message =>
            {
                if (message.Error) return false;
                const string unsent = "nothing sends '";
                if (message.text.StartsWith(unsent, StringComparison.Ordinal))
                {
                    var end = message.text.IndexOf("', so ", unsent.Length, StringComparison.Ordinal);
                    return end > unsent.Length && functions.Contains(message.text.Substring(unsent.Length, end - unsent.Length));
                }
                if (!message.text.Contains(" never runs: no GameObject in a scene or prefab has ") || !message.text.Contains("PurrAnimator")) return false;
                foreach (var script in scripts)
                    if (message.text.StartsWith("`" + script + ".", StringComparison.Ordinal)) return true;
                return false;
            });
        }

        static string HashFiles(IEnumerable<string> files)
        {
            var hash = new Hash128();
            hash.Append("whole-frame-durations"); // Resample clips baked with an extra interval.
            foreach (var file in files)
            {
                if (string.IsNullOrEmpty(file)) continue;
                hash.Append(file);
                var h = AssetDatabase.GetAssetDependencyHash(file);
                hash.Append(ref h);
            }
            return hash.ToString();
        }

        // Fast freshness check before loading the controller, avatar or FBX model: reads the recorded dependency
        // asset paths from `<pair>.deps` and verifies their Unity dependency hashes and exported clip files.
        static bool FastCurrent(string pair, string controllerPath, string avatarPath)
        {
            try
            {
                var beside = Path.Combine(Folder, pair + ".txt");
                var depsFile = Path.Combine(Folder, pair + ".deps");
                if (!File.Exists(Path.Combine(Folder, pair + ".json")) || !File.Exists(beside) || !File.Exists(depsFile)) return false;
                var lines = File.ReadAllLines(beside);
                if (lines.Length < 2 || !lines[1].StartsWith("clips", StringComparison.Ordinal)) return false;
                var deps = File.ReadAllLines(depsFile);
                if (Array.IndexOf(deps, controllerPath) < 0 || Array.IndexOf(deps, avatarPath) < 0) return false;
                if (lines[0] != $"PURRANIM {Version} " + HashFiles(deps) || !HasClips(lines[1])) return false;
                Redate(pair, lines[1], deps);
                return true;
            }
            catch (IOException)
            {
                return false;
            }
        }

        // What the export is of: the controller's file (and an override's base's), the avatar's and each clip's, by
        // Unity's dependency hash of each
        static string Dependencies(RuntimeAnimatorController controller, string avatarPath, out SortedSet<string> files)
        {
            files = new SortedSet<string>(StringComparer.Ordinal) { avatarPath };
            for (var c = controller; c != null; c = (c as AnimatorOverrideController)?.runtimeAnimatorController)
            {
                files.Add(AssetDatabase.GetAssetPath(c));
                if (!(c is AnimatorOverrideController)) break;
            }
            foreach (var clip in controller.animationClips)
            {
                if (clip != null) files.Add(AssetDatabase.GetAssetPath(clip));
            }
            return HashFiles(files);
        }

        // Whether the pair's export says it is of what it is now, and each clip it plays is there
        static bool Current(string pair, string from, IEnumerable<string> deps)
        {
            try
            {
                var beside = Path.Combine(Folder, pair + ".txt");
                if (!File.Exists(Path.Combine(Folder, pair + ".json")) || !File.Exists(beside)) return false;
                var lines = File.ReadAllLines(beside);
                if (lines.Length < 2 || lines[0] != from || !lines[1].StartsWith("clips", StringComparison.Ordinal) || !HasClips(lines[1])) return false;
                Redate(pair, lines[1], deps);
                return true;
            }
            catch (IOException)
            {
                return false;
            }
        }

        // The names of a pair's clips, from the line of its export that lists them ("clips a b")
        static IEnumerable<string> ClipsOf(string line)
        {
            var names = line.Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries);
            for (var i = 1; i < names.Length; i++) yield return names[i];
        }

        static bool HasClips(string line)
        {
            foreach (var clip in ClipsOf(line))
            {
                if (!File.Exists(Path.Combine(Folder, clip + ".clip")) || !File.Exists(Path.Combine(Folder, clip + ".json"))) return false;
            }
            return true;
        }

        // The bake can't ask Unity for an asset's hash: it calls an export stale that is older than what it's of
        // (animator_newer, compiler/cli/unity_animators.inc). A checkout or a copy gives a file a new date and the same
        // content, so an export that is right as it is gets a date after its files', or every build would warn of it
        static void Redate(string pair, string clips, IEnumerable<string> deps)
        {
            var newest = DateTime.MinValue;
            foreach (var file in deps)
            {
                if (string.IsNullOrEmpty(file)) continue;
                var at = FileUtil.GetPhysicalPath(file);
                foreach (var one in new[] { at, at + ".meta" })
                {
                    if (!File.Exists(one)) continue;
                    var date = File.GetLastWriteTimeUtc(one);
                    if (date > newest) newest = date;
                }
            }
            var now = DateTime.UtcNow;
            if (newest > now) now = newest; // (a file dated ahead of this machine's clock)
            void Date(string name)
            {
                var file = Path.Combine(Folder, name + ".json");
                if (File.GetLastWriteTimeUtc(file) < newest) File.SetLastWriteTimeUtc(file, now);
            }
            Date(pair);
            foreach (var clip in ClipsOf(clips)) Date(clip);
        }

        // ---------------------------------------------------------------------------------------------------- text

        // The exports are JSON, a row's fields named as the package's (compiler/src/bake_animators.h). One left out is the
        // package's default

        // A float as it's read back to the same bits: the fewest digits that do (no NaN or infinity, which no row holds)
        internal static string Num(float v)
        {
            if (float.IsNaN(v) || float.IsInfinity(v) || v == 0) return "0";
            var s = v.ToString("R", CultureInfo.InvariantCulture);
            if (float.Parse(s, CultureInfo.InvariantCulture) != v) s = v.ToString("G9", CultureInfo.InvariantCulture);
            return s.Replace('E', 'e');
        }

        static string Int(int v) => v.ToString(CultureInfo.InvariantCulture);

        static string Bool(bool v) => v ? "true" : "false";

        static string Text(string s)
        {
            var b = new StringBuilder("\"");
            foreach (var ch in s ?? "")
            {
                if (ch == '"' || ch == '\\') b.Append('\\').Append(ch);
                else if (ch < ' ') b.Append("\\u").Append(((int)ch).ToString("x4", CultureInfo.InvariantCulture));
                else b.Append(ch);
            }
            return b.Append('"').ToString();
        }

        static string V2(Vector2 v) => $"[{Num(v.x)}, {Num(v.y)}]";

        static string V3(Vector3 v) => $"[{Num(v.x)}, {Num(v.y)}, {Num(v.z)}]";

        static string Q(Quaternion q) => $"[{Num(q.x)}, {Num(q.y)}, {Num(q.z)}, {Num(q.w)}]";

        static string List(IEnumerable<string> items) => "[" + string.Join(", ", items) + "]";

        // A list of rows, each on a line of its own
        static string Rows(List<string> rows) => rows.Count == 0 ? "[]" : "[\n    " + string.Join(",\n    ", rows) + "\n  ]";

        // An object of the fields that have a value
        static string Row(params (string key, string value)[] fields)
        {
            var b = new StringBuilder("{");
            foreach (var (key, value) in fields)
            {
                if (value != null) b.Append(b.Length > 1 ? ", \"" : " \"").Append(key).Append("\": ").Append(value);
            }
            return b.Append(" }").ToString();
        }

        // ---------------------------------------------------------------------------------------------------- the controller

        // Each part of the controller by its place in its list, which the others name it by; a parameter and a clip by name
        sealed class Numbers
        {
            internal readonly HashSet<string> parameters = new HashSet<string>();
            internal readonly Dictionary<AnimatorStateMachine, int> machines = new Dictionary<AnimatorStateMachine, int>();
            internal readonly List<(AnimatorStateMachine machine, int layer, string path)> machineList = new List<(AnimatorStateMachine, int, string)>();
            internal readonly Dictionary<AnimatorState, int> states = new Dictionary<AnimatorState, int>();
            internal readonly List<(AnimatorState state, int machine, int layer, string path)> stateList = new List<(AnimatorState, int, int, string)>();
            internal readonly Dictionary<(Motion, bool feet), int> motions = new Dictionary<(Motion, bool), int>();
            internal readonly List<string> motionRows = new List<string>();
            internal readonly Dictionary<AnimationClip, AnimationClip> overrides = new Dictionary<AnimationClip, AnimationClip>();
            internal readonly List<(AnimationClip clip, bool feet)> clips = new List<(AnimationClip, bool)>(); // `feet`: with its state's Foot IK
            internal Func<AnimationClip, bool, string> nameOf; // A clip's on this avatar
        }

        // The controller as the baker reads it, and the clips it plays by their names; each clip sampled and written once a
        // pass
        static string Write(RuntimeAnimatorController runtime, Avatar avatar, GameObject model, string pair, string avatarGuid, long avatarId, HashSet<string> done, out List<string> clipNames, out List<string> ignored)
        {
            var n = new Numbers { nameOf = (clip, feet) => ClipName(clip, avatarGuid, avatarId) + (feet ? "_feet" : "") };
            var controller = Resolve(runtime, n.overrides);
            if (controller == null) throw new InvalidOperationException($"{runtime.name} isn't an AnimatorController or an AnimatorOverrideController");
            var skeleton = Skeleton.Of(model, avatar);
            // Parameters
            var parameters = new List<string>();
            foreach (var p in controller.parameters)
            {
                var value = p.type switch
                {
                    AnimatorControllerParameterType.Float => p.defaultFloat,
                    AnimatorControllerParameterType.Int => p.defaultInt,
                    _ => p.defaultBool ? 1f : 0f,
                };
                n.parameters.Add(p.name);
                parameters.Add(Row(("name", Text(p.name)), ("kind", Text(p.type.ToString())), ("value", Num(value))));
            }
            // Every layer's state machines and states numbered first, as transitions name them
            var layers = controller.layers;
            for (var i = 0; i < layers.Length; i++)
            {
                if (layers[i].syncedLayerIndex >= 0 || layers[i].stateMachine == null) continue;
                Number(layers[i].stateMachine, -1, i, layers[i].name, n);
            }
            // Machines: their parents, default states, Entry and the way out of their node in their parent
            var machines = new List<string>();
            foreach (var (machine, _, _) in n.machineList)
            {
                var parent = -1;
                foreach (var (other, _, _) in n.machineList)
                {
                    foreach (var child in other.stateMachines)
                    {
                        if (child.stateMachine == machine) parent = n.machines[other];
                    }
                }
                var defaultState = machine.defaultState != null && n.states.TryGetValue(machine.defaultState, out var d) ? d : -1;
                machines.Add(Row(("parent", Int(parent)), ("defaultState", Int(defaultState)),
                    ("entries", List(Transitions(machine.entryTransitions, n))),
                    ("outs", parent >= 0 ? List(Transitions(n.machineList[parent].machine.GetStateMachineTransitions(machine), n)) : null)));
            }
            // States
            var states = new List<string>();
            foreach (var (state, machine, _, path) in n.stateList)
            {
                states.Add(Row(("name", Text(state.name)), ("path", Text(path)), ("tag", Text(state.tag)), ("machine", Int(machine)),
                    ("motion", Int(StateMotion(state.motion, skeleton.humanoid && state.iKOnFeet, n))), ("speed", Num(state.speed)),
                    ("speedParameter", Parameter(state.speedParameterActive, state.speedParameter, n)),
                    ("cycleOffset", Num(state.cycleOffset)),
                    ("cycleOffsetParameter", Parameter(state.cycleOffsetParameterActive, state.cycleOffsetParameter, n)),
                    ("mirror", Bool(state.mirror)), ("mirrorParameter", Parameter(state.mirrorParameterActive, state.mirrorParameter, n)),
                    ("timeParameter", Parameter(state.timeParameterActive, state.timeParameter, n)),
                    ("leaves", state.writeDefaultValues ? null : "true"),
                    ("transitions", List(Transitions(state.transitions, n)))));
            }
            // Layers: Any State's transitions (its machines' all, the root's first), a mask, a synced layer's motions
            var layerRows = new List<string>();
            for (var i = 0; i < layers.Length; i++)
            {
                var l = layers[i];
                var synced = l.syncedLayerIndex >= 0 && l.syncedLayerIndex < layers.Length && layers[l.syncedLayerIndex].stateMachine != null ? l.syncedLayerIndex : -1;
                var root = synced >= 0 ? layers[synced].stateMachine : l.stateMachine;
                var machine = root != null && n.machines.TryGetValue(root, out var m) ? m : -1;
                var anys = new List<string>();
                var motions = synced >= 0 ? new List<string>() : null;
                foreach (var (sm, layer, _) in n.machineList)
                {
                    if (synced < 0 && layer == i) anys.AddRange(Transitions(sm.anyStateTransitions, n));
                }
                foreach (var (state, _, layer, _) in n.stateList)
                    motions?.Add(Int(layer == synced ? StateMotion(l.GetOverrideMotion(state), skeleton.humanoid && state.iKOnFeet, n) : -1));
                layerRows.Add(Row(("name", Text(l.name)), ("weight", Num(i == 0 ? 1f : l.defaultWeight)), ("blending", Text(l.blendingMode.ToString())),
                    ("machine", Int(machine)), ("anys", List(anys)), ("mask", l.avatarMask != null ? List(skeleton.Mask(l.avatarMask)) : null),
                    ("synced", Int(synced)), ("syncedTiming", Bool(synced >= 0 && l.syncedLayerAffectsTiming)),
                    ("motions", motions != null ? List(motions) : null)));
            }
            // The clips, each sampled on the model once a pass
            clipNames = new List<string>();
            foreach (var (clip, feet) in n.clips)
            {
                var name = n.nameOf(clip, feet);
                if (!clipNames.Contains(name)) clipNames.Add(name);
                if (done.Contains(name)) continue;
                WriteClip(clip, name, skeleton, feet);
                done.Add(name);
            }
            ignored = Ignored(controller, layers, n);
            foreach (var clip in n.clips.Select(c => c.Item1).Distinct()) Curves(clip, n.nameOf(clip, false), ignored);
            // Unity before 6.4, and a controller with Evaluate Transitions On Start off, begins in the default state
#if UNITY_6000_4_OR_NEWER
            var asks = controller.evaluateEntryTransitionsOnStart;
#else
            const bool asks = false;
#endif
            var inDefault = !asks && layers.Any(l => l.syncedLayerIndex < 0 && l.stateMachine != null && l.stateMachine.entryTransitions.Length > 0);
            return "{\n  \"name\": " + Text("K_" + pair) + ",\n  \"called\": " + Text(AssetDatabase.GetAssetPath(runtime)) +
                   ",\n  \"parameters\": " + Rows(parameters) + ",\n  \"machines\": " + Rows(machines) + ",\n  \"layers\": " + Rows(layerRows) +
                   ",\n  \"states\": " + Rows(states) + ",\n  \"motions\": " + Rows(n.motionRows) + ",\n  \"bones\": " + Rows(skeleton.Bones()) +
                   ",\n  \"human\": " + List(skeleton.Human()) + (inDefault ? ",\n  \"startsInDefault\": true" : "") + ",\n  \"unityStates\": true\n}\n";
        }

        // What the controller has that the match makes nothing of, a line each, which the bake says at the controller's file:
        // the states whose Write Defaults is off and that leave what another state of their layer moves, the layers with an
        // IK Pass, the behaviours of states and machines, and the clips an Additive layer takes from another pose than their first
        static List<string> Ignored(AnimatorController controller, AnimatorControllerLayer[] layers, Numbers n)
        {
            var lines = new List<string> { "in " + AssetDatabase.GetAssetPath(controller) };
            void Say(string line)
            {
                line = line.Replace('\n', ' ');
                if (!lines.Contains(line)) lines.Add(line);
            }
            void Runs(StateMachineBehaviour[] behaviours, string on)
            {
                foreach (var b in behaviours ?? Array.Empty<StateMachineBehaviour>())
                    if (b != null) Say($"behaviour {b.GetType().Name} on {on}");
            }
            // (Unity 7's GetOverrideBehaviours finds none)
            var saved = new SerializedObject(controller).FindProperty("m_AnimatorLayers");
            var below = new HashSet<string>(); // What the layers under this one move, which shows where a state of this one doesn't
            for (var i = 0; i < layers.Length; i++)
            {
                var l = layers[i];
                if (l.iKPass) Say("ikPass " + l.name);
                var of = l.syncedLayerIndex >= 0 ? l.syncedLayerIndex : i;
                var moved = new List<(AnimatorState state, HashSet<string> by)>();
                var all = new HashSet<string>();
                foreach (var (state, _, layer, _) in n.stateList)
                {
                    if (layer != of) continue;
                    var by = new HashSet<string>();
                    Moves(of == i ? state.motion : l.GetOverrideMotion(state), n, by);
                    moved.Add((state, by));
                    if (l.blendingMode == AnimatorLayerBlendingMode.Additive) Referred(of == i ? state.motion : l.GetOverrideMotion(state), n, Say);
                    all.UnionWith(by);
                    if (of == i) Runs(state.behaviours, state.name);
                }
                var own = saved.GetArrayElementAtIndex(i).FindPropertyRelative("m_Behaviours");
                for (var k = 0; of != i && k < own.arraySize; k++)
                {
                    var on = own.GetArrayElementAtIndex(k).FindPropertyRelative("m_State").objectReferenceValue;
                    var with = own.GetArrayElementAtIndex(k).FindPropertyRelative("m_StateMachineBehaviours");
                    if (on != null) Runs(Enumerable.Range(0, with.arraySize).Select(b => with.GetArrayElementAtIndex(b).objectReferenceValue as StateMachineBehaviour).ToArray(), on.name);
                }
                foreach (var (machine, layer, _) in n.machineList)
                    if (layer == i) Runs(machine.behaviours, machine.name);
                all.ExceptWith(below);
                foreach (var (state, by) in moved)
                    if (!state.writeDefaultValues && !all.IsSubsetOf(by)) Say("writeDefaults " + state.name);
                below.UnionWith(all);
            }
            return lines;
        }

        // The clip's curves that aren't a place, a turn, a size or a muscle, a line each: purr knows which of them are the match's,
        // and lists the others for each machine to play itself (unity_clip_sets.inc). One of things with nothing between them (an
        // enum's, or a sprite or a material, which goes from 0 to 1) says so: a blend shows one of the two. One that may be the
        // match's has its keys too (Keys)
        static void Curves(AnimationClip clip, string row, List<string> lines)
        {
            void Say(EditorCurveBinding b, float least, float most, bool swaps, string keys = "")
            {
                var parts = new[] { "curve", clip.name, AssetDatabase.GetAssetPath(clip), TypeName(b.type), b.propertyName, Num(least), Num(most), b.path, row, swaps ? "1" : "0", keys };
                lines.Add(string.Join("\t", parts.Select(p => p.Replace('\t', ' ').Replace('\n', ' '))));
            }
            string KeysOf(EditorCurveBinding b, AnimationCurve curve) => InMatch(b.type) ? Keys(clip, curve, b.isDiscreteCurve) : "";
            foreach (var b in AnimationUtility.GetCurveBindings(clip))
            {
                if (b.type == null || typeof(Transform).IsAssignableFrom(b.type) || b.type == typeof(Animator)) continue; // (none: its script is gone)
                if (b.type == typeof(GameObject) && b.propertyName != "m_IsActive") continue;
                var curve = AnimationUtility.GetEditorCurve(clip, b);
#if !UNITY_7000_0_OR_NEWER
                // (an enum's numbers, which are the bits of its keys' values)
                if (curve != null && b.isDiscreteCurve) curve = new AnimationCurve(curve.keys.Select(k => new Keyframe(k.time, BitConverter.SingleToInt32Bits(k.value), float.PositiveInfinity, float.PositiveInfinity)).ToArray());
#endif
                if (curve != null && curve.length > 0) Say(b, curve.keys.Min(k => k.value), curve.keys.Max(k => k.value), b.isDiscreteCurve, KeysOf(b, curve));
            }
#if UNITY_7000_0_OR_NEWER
            foreach (var b in Steps(clip))
            {
                if (b.type == null || (b.type == typeof(GameObject) && b.propertyName != "m_IsActive")) continue;
                var keys = AnimationUtility.GetDiscreteCurve(clip, b);
                if (keys == null || keys.Length == 0) continue;
                var steps = new AnimationCurve(keys.Select(k => new Keyframe(k.time, k.value, float.PositiveInfinity, float.PositiveInfinity)).ToArray());
                Say(b, keys.Min(k => k.value), keys.Max(k => k.value), true, KeysOf(b, steps));
            }
#endif
            foreach (var b in AnimationUtility.GetObjectReferenceCurveBindings(clip))
                if (b.type != null) Say(b, 0, 1, true);
        }

        // Whether the match may have a value of a type's
        static bool InMatch(Type type)
        {
#if PURR_UNITY_PHYSICS // (a project without the module has no Collider)
            if (typeof(Collider).IsAssignableFrom(type)) return true;
#endif
#if PURR_UNITY_PHYSICS2D
            if (typeof(Collider2D).IsAssignableFrom(type)) return true;
#endif
            return type == typeof(GameObject) || typeof(MonoBehaviour).IsAssignableFrom(type);
        }

        const float KeysRate = 60; // How often a second a curve that isn't straight between two keys is sampled

        // A curve's keys over the part of it the clip plays, each `<time>:<value>:<whether it holds that until the next>` with a space
        // between: those of a stepped or a straight stretch as they are, and any other sampled
        static string Keys(AnimationClip clip, AnimationCurve curve, bool steps)
        {
            var settings = AnimationUtility.GetAnimationClipSettings(clip);
            float from = settings.startTime, length = clip.length;
            var keys = curve.keys;
            bool Holds(int k) => steps || k + 1 >= keys.Length || float.IsInfinity(keys[k].outTangent) || float.IsInfinity(keys[k + 1].inTangent);
            bool Straight(int k)
            {
                float time = keys[k + 1].time - keys[k].time, slope = (keys[k + 1].value - keys[k].value) / time, near = 0.0001f * Mathf.Max(1, Mathf.Abs(slope));
                return keys[k].weightedMode == WeightedMode.None && keys[k + 1].weightedMode == WeightedMode.None
                    && Mathf.Abs(keys[k].outTangent - slope) <= near && Mathf.Abs(keys[k + 1].inTangent - slope) <= near;
            }
            var said = new List<(float time, float value, bool holds)>();
            void Put(float time, float value, bool holds)
            {
                if (said.Count > 0 && said[said.Count - 1].time >= time) said.RemoveAt(said.Count - 1);
                said.Add((time, value, holds));
            }
            // (which key's stretch the clip starts in: before the first, that one's value)
            var first = 0;
            while (first + 1 < keys.Length && keys[first + 1].time <= from) first++;
            Put(0, curve.Evaluate(from), keys[first].time > from || Holds(first));
            for (var k = first; k < keys.Length; k++)
            {
                var time = keys[k].time - from;
                if (time > length) break;
                if (time > 0) Put(time, keys[k].value, Holds(k));
                if (Holds(k)) continue;
                var end = Mathf.Min(keys[k + 1].time - from, length);
                if (!Straight(k))
                    for (var at = Mathf.Floor(Mathf.Max(time, 0) * KeysRate) + 1; at / KeysRate < end; at++)
                        if (at / KeysRate > time) Put(at / KeysRate, curve.Evaluate(from + at / KeysRate), false);
                if (end < keys[k + 1].time - from) Put(end, curve.Evaluate(from + end), true);
            }
            // (a loop's Cycle Offset starts it later on its way around)
            if (settings.loopTime && settings.cycleOffset != 0 && length > 0) said = Shifted(said, length, Mathf.Repeat(settings.cycleOffset, 1) * length);
            return string.Join(" ", said.Select(k => Num(k.time) + ":" + Num(k.value) + (k.holds ? ":1" : ":0")));
        }

        static List<(float time, float value, bool holds)> Shifted(List<(float time, float value, bool holds)> keys, float length, float by)
        {
            var at = keys.FindLastIndex(k => k.time <= by);
            var from = keys[at];
            var value = from.value;
            if (!from.holds && at + 1 < keys.Count) value = Mathf.Lerp(from.value, keys[at + 1].value, (by - from.time) / (keys[at + 1].time - from.time));
            var shifted = new List<(float time, float value, bool holds)> { (0, value, from.holds) };
            for (var i = at + 1; i < keys.Count; i++) shifted.Add((keys[i].time - by, keys[i].value, keys[i].holds));
            for (var i = 0; i <= at; i++) shifted.Add((keys[i].time + length - by, keys[i].value, keys[i].holds));
            shifted.Add((length, value, true));
            return shifted;
        }

#if UNITY_7000_0_OR_NEWER
        // Its curves of values with nothing between them (an enum, an object turned on), which Unity 7 doesn't list with the others
        static IEnumerable<EditorCurveBinding> Steps(AnimationClip clip)
        {
            var others = new HashSet<(string, Type, string)>(AnimationUtility.GetCurveBindings(clip).Select(b => (b.path, b.type, b.propertyName)));
            return AnimationUtility.GetDiscreteCurveBindings(clip).Where(b => !others.Contains((b.path, b.type, b.propertyName)));
        }
#endif

        static string TypeName(Type of) =>
            of.Namespace == null || (of.Namespace != "UnityEngine" && !of.Namespace.StartsWith("PurrNet.Cheetah", StringComparison.Ordinal)) ? of.FullName : of.Name;

        static void Referred(Motion motion, Numbers n, Action<string> say)
        {
            if (motion is BlendTree tree)
                foreach (var child in tree.children) Referred(child.motion, n, say);
            if (!(motion is AnimationClip clip)) return;
            if (n.overrides.TryGetValue(clip, out var over)) clip = over;
            var settings = AnimationUtility.GetAnimationClipSettings(clip);
            if (settings.hasAdditiveReferencePose && settings.additiveReferencePoseClip != null &&
                (settings.additiveReferencePoseClip != clip || settings.additiveReferencePoseTime > settings.startTime)) say("additiveReference " + clip.name);
        }

        // What a motion moves: each bone's place, turn or size, and a humanoid's whole body
        static void Moves(Motion motion, Numbers n, HashSet<string> into)
        {
            if (motion is BlendTree tree)
                foreach (var child in tree.children) Moves(child.motion, n, into);
            if (!(motion is AnimationClip clip)) return;
            if (n.overrides.TryGetValue(clip, out var over)) clip = over;
            if (clip.humanMotion) into.Add("");
            foreach (var b in AnimationUtility.GetCurveBindings(clip))
                if (b.type == typeof(Transform)) into.Add((b.propertyName.Contains("Position") ? "p " : b.propertyName.Contains("Scale") ? "s " : "r ") + b.path);
        }

        static string ClipName(AnimationClip clip, string avatarGuid, long avatarId) =>
            (ObjectName(clip) ?? throw new InvalidOperationException($"the clip {clip.name} isn't an asset in the project")) + "_" + avatarGuid + "_" + Id(avatarId);

        // The AnimatorController a controller plays, an override's clips put in `overrides`
        static AnimatorController Resolve(RuntimeAnimatorController runtime, Dictionary<AnimationClip, AnimationClip> overrides)
        {
            var chain = new List<AnimatorOverrideController>();
            var c = runtime;
            for (var depth = 0; depth < 16 && c is AnimatorOverrideController o; depth++)
            {
                chain.Add(o);
                c = o.runtimeAnimatorController;
            }
            // The base's clip, through each override from the innermost out
            for (var i = chain.Count - 1; i >= 0; i--)
            {
                var list = new List<KeyValuePair<AnimationClip, AnimationClip>>();
                chain[i].GetOverrides(list);
                foreach (var pair in list)
                {
                    if (pair.Key == null || pair.Value == null) continue;
                    var key = pair.Key;
                    foreach (var had in new List<AnimationClip>(overrides.Keys))
                    {
                        if (overrides[had] == key) overrides[had] = pair.Value;
                    }
                    overrides[key] = pair.Value;
                }
            }
            return c as AnimatorController;
        }

        // A machine, its states and the machines in it, numbered, with their full paths ("Base Layer.Air.Rise")
        static void Number(AnimatorStateMachine machine, int parent, int layer, string path, Numbers n)
        {
            if (machine == null || n.machines.ContainsKey(machine)) return;
            var index = n.machineList.Count;
            n.machines[machine] = index;
            n.machineList.Add((machine, layer, path));
            foreach (var child in machine.states)
            {
                if (child.state == null || n.states.ContainsKey(child.state)) continue;
                n.states[child.state] = n.stateList.Count;
                n.stateList.Add((child.state, index, layer, path + "." + child.state.name));
            }
            foreach (var child in machine.stateMachines)
                Number(child.stateMachine, index, layer, path + "." + child.stateMachine.name, n);
        }

        static string Parameter(bool active, string name, Numbers n) => active && name != null && n.parameters.Contains(name) ? Text(name) : null;

        // A list of transitions, as Unity takes them: a muted one is left out, and where any is solo only the solo ones
        // are kept
        static List<string> Transitions(AnimatorTransitionBase[] list, Numbers n)
        {
            var kept = new List<string>();
            if (list == null) return kept;
            var solo = false;
            foreach (var tr in list) solo |= tr != null && tr.solo;
            foreach (var tr in list)
            {
                if (tr == null || tr.mute || (solo && !tr.solo)) continue;
                var destination = tr.destinationState != null && n.states.TryGetValue(tr.destinationState, out var s) ? s : -1;
                var destinationMachine = tr.destinationStateMachine != null && n.machines.TryGetValue(tr.destinationStateMachine, out var m) ? m : -1;
                if (destination < 0 && destinationMachine < 0 && !tr.isExit) continue; // Goes nowhere the controller has
                var conditions = new List<string>();
                foreach (var c in tr.conditions)
                {
                    if (!n.parameters.Contains(c.parameter ?? "")) break;
                    conditions.Add(Row(("mode", Text(c.mode.ToString())), ("parameter", Text(c.parameter)), ("threshold", Num(c.threshold))));
                }
                if (conditions.Count < tr.conditions.Length) continue; // A condition on a parameter the controller hasn't: Unity takes it never
                var st = tr as AnimatorStateTransition;
                kept.Add(Row(("name", string.IsNullOrEmpty(tr.name) ? null : Text(tr.name)), ("destination", Int(destination)),
                    ("destinationMachine", Int(destination >= 0 ? -1 : destinationMachine)),
                    ("exit", Bool(destination < 0 && destinationMachine < 0 && tr.isExit)), ("conditions", List(conditions)),
                    ("hasExitTime", st != null ? Bool(st.hasExitTime) : null), ("exitTime", st != null ? Num(st.exitTime) : null),
                    ("fixedDuration", st != null ? Bool(st.hasFixedDuration) : null), ("duration", st != null ? Num(st.duration) : null),
                    ("offset", st != null ? Num(st.offset) : null), ("interruption", st != null ? Text(st.interruptionSource.ToString()) : null),
                    ("orderedInterruption", st != null ? Bool(st.orderedInterruption) : null),
                    ("canTransitionToSelf", st != null ? Bool(st.canTransitionToSelf) : null)));
            }
            return kept;
        }

        // A state's motion: one whose tree has nothing in it plays as one with none
        static int StateMotion(Motion motion, bool feet, Numbers n) =>
            motion is BlendTree tree && tree.children.All(k => k.motion == null) ? -1 : MotionIndex(motion, feet, n);

        // A motion's place in the list, written the first time it's met: a clip (an override's in its place), or a tree
        // and its children after it. -1 for none. `feet`: of a state with Foot IK, which a humanoid's clip is sampled with
        static int MotionIndex(Motion motion, bool feet, Numbers n)
        {
            if (motion == null) return -1;
            if (n.motions.TryGetValue((motion, feet), out var had)) return had;
            var index = n.motionRows.Count;
            n.motions[(motion, feet)] = index;
            if (motion is AnimationClip clip)
            {
                if (n.overrides.TryGetValue(clip, out var over)) clip = over;
                feet &= clip.humanMotion;
                if (!n.clips.Contains((clip, feet))) n.clips.Add((clip, feet));
                n.motionRows.Add(Row(("clip", Text("C_" + n.nameOf(clip, feet)))));
                return index;
            }
            n.motionRows.Add(Row()); // A tree's place, filled once its children are
            if (!(motion is BlendTree tree)) return index;
            var one = tree.blendType == BlendTreeType.Simple1D;
            var direct = tree.blendType == BlendTreeType.Direct;
            var children = new List<string>();
            foreach (var k in tree.children)
            {
                // (Unity leaves out a child with no motion, and takes a speed of 0 as a hundredth)
                if (k.motion == null) continue;
                children.Add(Row(("motion", Int(MotionIndex(k.motion, feet, n))), ("position", V2(one ? new Vector2(k.threshold, 0) : k.position)),
                    ("timeScale", Num(k.timeScale == 0 ? 0.01f : k.timeScale)), ("cycleOffset", Num(k.cycleOffset)),
                    ("directParameter", Parameter(direct, k.directBlendParameter, n)), ("mirror", Bool(k.mirror))));
            }
            var normalized = new SerializedObject(tree).FindProperty("m_NormalizedBlendValues")?.boolValue ?? false;
            n.motionRows[index] = Row(("kind", Text(one ? "Blend1D" : tree.blendType.ToString())),
                ("parameterX", Parameter(!direct, tree.blendParameter, n)), ("parameterY", Parameter(!direct && !one, tree.blendParameterY, n)),
                ("children", List(children)), ("normalized", Bool(direct && normalized)));
            return index;
        }

        // ---------------------------------------------------------------------------------------------------- bones

        // The avatar's model's Transforms under its root, parents first, each named by its path from the root; a
        // humanoid avatar's HumanBodyBones, each a bone's mirror and its correction (animator.purr's Bone)
        sealed class Skeleton
        {
            internal readonly List<string> paths = new List<string>();
            internal readonly HashSet<string> pathSet = new HashSet<string>(StringComparer.Ordinal);
            internal readonly List<int> parents = new List<int>();
            internal readonly List<Vector3> positions = new List<Vector3>(), scales = new List<Vector3>();
            internal readonly List<Quaternion> rotations = new List<Quaternion>();
            internal readonly int[] human = new int[(int)HumanBodyBones.LastBone];
            internal bool humanoid;
            internal Avatar avatar;
            internal GameObject model;

            internal static Skeleton Of(GameObject model, Avatar avatar)
            {
                var s = new Skeleton { model = model, avatar = avatar, humanoid = avatar.isHuman };
                for (var i = 0; i < s.human.Length; i++) s.human[i] = -1;
                Walk(model.transform, "", -1, s);
                if (s.humanoid)
                {
                    var names = HumanTrait.BoneName;
                    foreach (var h in avatar.humanDescription.human)
                    {
                        var which = Array.IndexOf(names, h.humanName);
                        if (which < 0 || which >= s.human.Length) continue;
                        for (var b = 0; b < s.paths.Count; b++)
                        {
                            if (Leaf(s.paths[b]) != h.boneName) continue;
                            s.human[which] = b;
                            break;
                        }
                    }
                }
                return s;
            }

            static string Leaf(string path) => path.Substring(path.LastIndexOf('/') + 1);

            static void Walk(Transform t, string path, int parent, Skeleton s)
            {
                for (var i = 0; i < t.childCount; i++)
                {
                    var c = t.GetChild(i);
                    var at = s.paths.Count;
                    var p = path.Length == 0 ? c.name : path + "/" + c.name;
                    s.paths.Add(p);
                    s.pathSet.Add(p);
                    s.parents.Add(parent);
                    s.positions.Add(c.localPosition);
                    s.rotations.Add(c.localRotation);
                    s.scales.Add(c.localScale);
                    Walk(c, p, at, s);
                }
            }

            // A bone's rotation in the model's space at rest
            Quaternion ModelRotation(int bone)
            {
                var q = Quaternion.identity;
                for (var b = bone; b >= 0; b = parents[b]) q = rotations[b] * q;
                return q;
            }

            static Quaternion Reflected(Quaternion q) => new Quaternion(q.x, -q.y, -q.z, q.w);

            // The HumanBodyBones on the other side: itself for one in the middle
            static int Other(int humanBone)
            {
                var name = ((HumanBodyBones)humanBone).ToString();
                var other = name.StartsWith("Left", StringComparison.Ordinal) ? "Right" + name.Substring(4)
                    : name.StartsWith("Right", StringComparison.Ordinal) ? "Left" + name.Substring(5) : name;
                return Enum.TryParse(other, out HumanBodyBones h) ? (int)h : humanBone;
            }

            internal List<string> Bones()
            {
                var rows = new List<string>();
                var mirror = new int[paths.Count];
                for (var b = 0; b < mirror.Length; b++) mirror[b] = -1;
                if (humanoid)
                {
                    for (var h = 0; h < human.Length; h++)
                    {
                        var other = human[Other(h)];
                        if (human[h] >= 0 && other >= 0) mirror[human[h]] = other;
                    }
                }
                for (var b = 0; b < paths.Count; b++)
                {
                    // The other side's rest, reflected, to its own, in the model's space: a mirrored pose is the other
                    // side's, reflected and set on this one's axes (animator.purr's SampleMirrored)
                    var fix = Quaternion.identity;
                    if (mirror[b] >= 0) fix = Normalized(Quaternion.Inverse(Reflected(ModelRotation(mirror[b]))) * ModelRotation(b));
                    rows.Add(Row(("name", Text(paths[b])), ("parent", Int(parents[b])), ("position", V3(positions[b])),
                        ("rotation", Q(rotations[b])), ("scale", V3(scales[b])), ("mirror", Int(mirror[b])), ("mirrorFix", Q(fix))));
                }
                return rows;
            }

            // Each HumanBodyBones' bone, -1 for one it hasn't; none where the avatar isn't a human's
            internal List<string> Human()
            {
                var bones = new List<string>();
                foreach (var h in human)
                {
                    if (humanoid) bones.Add(Int(h));
                }
                return bones;
            }

            static Quaternion Normalized(Quaternion q)
            {
                var length = Mathf.Sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
                return length > 0 ? new Quaternion(q.x / length, q.y / length, q.z / length, q.w / length) : Quaternion.identity;
            }

            // An avatar mask as a bool a bone: a human bone by its body part, any other by its path where the mask
            // lists transforms (one it doesn't list is off), and every one where it lists none
            internal List<string> Mask(AvatarMask mask)
            {
                var into = new List<string>();
                var part = new int[paths.Count];
                for (var b = 0; b < part.Length; b++) part[b] = -1;
                if (humanoid)
                {
                    for (var h = 0; h < human.Length; h++)
                    {
                        if (human[h] >= 0) part[human[h]] = (int)BodyPart((HumanBodyBones)h);
                    }
                }
                var listed = new Dictionary<string, bool>();
                for (var i = 0; i < mask.transformCount; i++) listed[mask.GetTransformPath(i)] = mask.GetTransformActive(i);
                for (var b = 0; b < paths.Count; b++)
                {
                    bool on;
                    if (part[b] >= 0) on = mask.GetHumanoidBodyPartActive((AvatarMaskBodyPart)part[b]);
                    else if (mask.transformCount == 0) on = true;
                    else on = listed.TryGetValue(paths[b], out var active) && active;
                    into.Add(Bool(on));
                }
                return into;
            }

            static AvatarMaskBodyPart BodyPart(HumanBodyBones h)
            {
                var name = h.ToString();
                switch (h)
                {
                    case HumanBodyBones.Hips: // (no muscle of the body's moves them: they're where the clip's root has them)
                        return AvatarMaskBodyPart.Root;
                    case HumanBodyBones.Spine:
                    case HumanBodyBones.Chest:
                    case HumanBodyBones.UpperChest:
                        return AvatarMaskBodyPart.Body;
                    case HumanBodyBones.Neck:
                    case HumanBodyBones.Head:
                    case HumanBodyBones.LeftEye:
                    case HumanBodyBones.RightEye:
                    case HumanBodyBones.Jaw:
                        return AvatarMaskBodyPart.Head;
                    case HumanBodyBones.LeftUpperLeg:
                    case HumanBodyBones.LeftLowerLeg:
                    case HumanBodyBones.LeftFoot:
                    case HumanBodyBones.LeftToes:
                        return AvatarMaskBodyPart.LeftLeg;
                    case HumanBodyBones.RightUpperLeg:
                    case HumanBodyBones.RightLowerLeg:
                    case HumanBodyBones.RightFoot:
                    case HumanBodyBones.RightToes:
                        return AvatarMaskBodyPart.RightLeg;
                    case HumanBodyBones.LeftShoulder:
                    case HumanBodyBones.LeftUpperArm:
                    case HumanBodyBones.LeftLowerArm:
                    case HumanBodyBones.LeftHand:
                        return AvatarMaskBodyPart.LeftArm;
                    case HumanBodyBones.RightShoulder:
                    case HumanBodyBones.RightUpperArm:
                    case HumanBodyBones.RightLowerArm:
                    case HumanBodyBones.RightHand:
                        return AvatarMaskBodyPart.RightArm;
                }
                return name.StartsWith("Left", StringComparison.Ordinal) ? AvatarMaskBodyPart.LeftFingers : AvatarMaskBodyPart.RightFingers;
            }
        }

        // ---------------------------------------------------------------------------------------------------- clips

        [System.Runtime.InteropServices.StructLayout(System.Runtime.InteropServices.LayoutKind.Explicit)]
        struct Bits
        {
            [System.Runtime.InteropServices.FieldOffset(0)] public float value;
            [System.Runtime.InteropServices.FieldOffset(0)] public int bits;
        }

        static int BitsOf(float value) => new Bits { value = value }.bits;

        static bool Same(Vector3 a, Vector3 b) => BitsOf(a.x) == BitsOf(b.x) && BitsOf(a.y) == BitsOf(b.y) && BitsOf(a.z) == BitsOf(b.z);

        static bool Same(Quaternion a, Quaternion b) => BitsOf(a.x) == BitsOf(b.x) && BitsOf(a.y) == BitsOf(b.y) && BitsOf(a.z) == BitsOf(b.z) && BitsOf(a.w) == BitsOf(b.w);

        // How long it plays: one with nothing in it is a second long by its `length`, and nothing in a blend
        static float Length(AnimationClip clip) => clip.empty ? 0 : clip.length;

        // How many samples a clip has and how many a second: the last at its length, at least LeastRate a second
        internal static void Frames(AnimationClip clip, out int frames, out float rate)
        {
            var least = Mathf.Max(LeastRate, clip.frameRate);
            var length = Length(clip);
            if (!(length > 0))
            {
                frames = 1;
                rate = least;
                return;
            }
            // Only discard a fractional interval if the whole-frame duration rounds to this exact float.
            var intervals = length * (double)least;
            var whole = Math.Floor(intervals);
            var steps = Math.Max(1, (int)((float)(whole / least) == length ? whole : Math.Ceiling(intervals)));
            frames = steps + 1;
            rate = (float)(steps / (double)length);
        }

        sealed class UnboundClipException : Exception
        {
            internal UnboundClipException(string message) : base(message) { }
        }

        // A clip at rest can have no tracks even when every curve binds. The empty path is the model itself.
        static void CheckTransformPaths(AnimationClip clip, Skeleton skeleton)
        {
            SortedSet<string> missing = null;
            foreach (var binding in AnimationUtility.GetCurveBindings(clip))
            {
                if (binding.type != typeof(Transform) || string.IsNullOrEmpty(binding.path)) continue;
                if (skeleton.pathSet.Contains(binding.path)) continue;
                missing ??= new SortedSet<string>(StringComparer.Ordinal);
                missing.Add(binding.path);
            }
            if (missing == null) return;
            throw new UnboundClipException(
                $"Clip '{clip.name}' ({AssetDatabase.GetAssetPath(clip)}) can't bind Transform paths " +
                $"'{string.Join("', '", missing)}' under imported root '{skeleton.model.name}' ({AssetDatabase.GetAssetPath(skeleton.model)}). " +
                $"Use the Avatar of the model the clip was authored for, or adjust the hierarchy or clip paths to match that root.");
        }

        // The clip played on an instance of the avatar's model, sampled each frame by Unity's own Animator (a
        // PlayableGraph of the clip): each bone's local pose, and the root's way from where it started as Unity moves
        // it by root motion. Written as `<name>.clip`, and what's said of it as `<name>.json`
        static void WriteClip(AnimationClip clip, string name, Skeleton skeleton, bool feet)
        {
            if (!clip.humanMotion) CheckTransformPaths(clip, skeleton);
            Frames(clip, out var frames, out _);
            var bones = skeleton.paths.Count;
            var poses = new (Vector3 p, Quaternion r, Vector3 s)[frames, bones];
            var roots = new (Vector3 p, Quaternion r)[frames];
            var instance = UnityEngine.Object.Instantiate(skeleton.model);
            instance.hideFlags = HideFlags.HideAndDontSave;
            var graph = PlayableGraph.Create("purr: " + clip.name);
            try
            {
                instance.transform.SetPositionAndRotation(Vector3.zero, Quaternion.identity);
                instance.transform.localScale = Vector3.one;
                var transforms = new Transform[bones];
                for (var b = 0; b < bones; b++) transforms[b] = instance.transform.Find(skeleton.paths[b]);
                var animator = instance.GetComponent<Animator>();
                if (animator == null) animator = instance.AddComponent<Animator>();
                animator.runtimeAnimatorController = null;
                animator.avatar = skeleton.avatar;
                animator.applyRootMotion = true;
                // Sampling plays the clip: its events would call on a model with nothing to hear them, and Unity says so
                animator.fireEvents = false;
                animator.cullingMode = AnimatorCullingMode.AlwaysAnimate;
                animator.enabled = true;
                animator.Rebind();
                graph.SetTimeUpdateMode(DirectorUpdateMode.Manual);
                var output = AnimationPlayableOutput.Create(graph, "purr", animator);
                var playable = AnimationClipPlayable.Create(graph, clip);
                playable.SetApplyFootIK(feet);
                output.SetSourcePlayable(playable);
                graph.Play();
                playable.SetTime(0);
                var at = Vector3.zero;
                var turned = Quaternion.identity;
                var step = frames > 1 ? clip.length / (double)(frames - 1) : 0;
                for (var f = 0; f < frames; f++)
                {
                    graph.Evaluate(f == 0 ? 0 : (float)step);
                    // Root motion: this step's, from where the root was, and the root put back there
                    if (f > 0)
                    {
                        at += turned * animator.deltaPosition;
                        turned = Normalized(turned * animator.deltaRotation);
                    }
                    // (A loop's very end plays as its start: the pose it comes to is the one just before)
                    if (f > 0 && f == frames - 1 && clip.isLooping)
                    {
                        playable.SetTime(clip.length * (1 - 1e-6));
                        graph.Evaluate(0);
                    }
                    instance.transform.SetPositionAndRotation(Vector3.zero, Quaternion.identity);
                    roots[f] = (at, turned);
                    for (var b = 0; b < bones; b++)
                    {
                        var t = transforms[b];
                        poses[f, b] = t != null ? (t.localPosition, t.localRotation, t.localScale) : (skeleton.positions[b], skeleton.rotations[b], skeleton.scales[b]);
                    }
                }
            }
            finally
            {
                graph.Destroy();
                UnityEngine.Object.DestroyImmediate(instance);
            }
            // A bone gets a track where any sample isn't its rest, bit for bit
            var trackOf = new int[bones];
            var tracks = 0;
            for (var b = 0; b < bones; b++)
            {
                var moves = false;
                for (var f = 0; f < frames && !moves; f++)
                {
                    var (p, r, s) = poses[f, b];
                    moves = !Same(p, skeleton.positions[b]) || !Same(r, skeleton.rotations[b]) || !Same(s, skeleton.scales[b]);
                }
                trackOf[b] = moves ? tracks++ : -1;
            }
            var rooted = false;
            foreach (var (p, r) in roots) rooted |= !Same(p, Vector3.zero) || !Same(r, Quaternion.identity);
            Directory.CreateDirectory(Folder);
            var file = Path.Combine(Folder, name + ".clip");
            var written = file + ".tmp";
            using (var stream = new FileStream(written, FileMode.Create, FileAccess.Write))
            using (var writer = new BinaryWriter(stream))
            {
                writer.Write(Encoding.ASCII.GetBytes("PURRCLIP"));
                writer.Write(SamplesVersion);
                writer.Write((uint)tracks);
                writer.Write((uint)frames);
                writer.Write(rooted ? 1u : 0u);
                for (var f = 0; f < frames; f++)
                {
                    for (var b = 0; b < bones; b++)
                    {
                        if (trackOf[b] < 0) continue;
                        var (p, r, s) = poses[f, b];
                        writer.Write(p.x); writer.Write(p.y); writer.Write(p.z);
                        writer.Write(r.x); writer.Write(r.y); writer.Write(r.z); writer.Write(r.w);
                        writer.Write(s.x); writer.Write(s.y); writer.Write(s.z);
                    }
                }
                if (rooted)
                {
                    foreach (var (p, r) in roots)
                    {
                        writer.Write(p.x); writer.Write(p.y); writer.Write(p.z);
                        writer.Write(r.x); writer.Write(r.y); writer.Write(r.z); writer.Write(r.w);
                    }
                }
            }
            if (File.Exists(file)) File.Delete(file);
            File.Move(written, file);
            var events = new List<string>();
            var objectOn = (string)null;
            foreach (var ev in AnimationUtility.GetAnimationEvents(clip))
            {
                if (ev.objectReferenceParameter != null && objectOn == null) objectOn = ev.functionName ?? "";
                events.Add(Row(("time", Num(ev.time)), ("function", Text(ev.functionName)), ("float", Num(ev.floatParameter)),
                    ("int", Int(ev.intParameter)), ("string", Text(ev.stringParameter))));
            }
            // An event's Object parameter isn't carried (the match has no Unity objects, and the bake can't see it)
            if (objectOn != null)
                Debug.LogFormat(LogType.Warning, LogOption.NoStacktrace, clip, "{0}",
                    $"purr: event \"{objectOn}\" of the clip {clip.name} ({AssetDatabase.GetAssetPath(clip)}) has an Object parameter, which isn't supported. Only its Float, Int and String are sent. Clear the Object, or pass its name or path as a String.");
            File.WriteAllText(Path.Combine(Folder, name + ".json"), Row(("name", Text("C_" + name)), ("called", Text(ObjectName(clip))), // (its hash finds its copy, PurrLooks)
                ("file", Text($"animators/{name}.clip")), ("length", Num(Length(clip))), ("loop", Bool(clip.isLooping)), ("frames", Int(frames)),
                ("tracks", Int(tracks)), ("trackOf", List(Array.ConvertAll(trackOf, Int))), ("rooted", Bool(rooted)), ("events", List(events))) + "\n");
        }

        static Quaternion Normalized(Quaternion q)
        {
            var length = Mathf.Sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
            return length > 0 ? new Quaternion(q.x / length, q.y / length, q.z / length, q.w / length) : Quaternion.identity;
        }
    }
}
#endif
